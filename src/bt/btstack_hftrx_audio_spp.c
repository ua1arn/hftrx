/**
 * @file btstack_hftrx_audio_spp.c
 * @brief Bluetooth Classic HSP Headset (8 kHz 16-bit mono PCM over SCO) + SPP (CAT/Serial)
 *        for ua1arn/hftrx (branch develop) using BlueKitchen BTstack.
 *
 * Audio DMA integration (buffers.h):
 *  - g_bt_sco_out8k_vt : transceiver RX audio -> Bluetooth SCO TX (earpiece/speaker)
 *  - g_bt_sco_in8k_vt  : Bluetooth SCO RX (mic) -> transceiver TX modulator
 *
 * Serial / CAT integration (serial.h / btstack_hftrx_audio_spp.h):
 *  - Non-blocking TX ring buffer + RX byte/chunk weak hooks for hftrx CAT/UART dispatcher.
 *
 * Non-Volatile Link Key storage (btstack_hftrx_link_key_db.c):
 *  - Registers hftrx_bt_link_key_db_instance() via hci_set_link_key_db() so pairings
 *    persist across reboots when hftrx_bt_nvm_read/write() are bound to NVRAM/FRAM.
 *
 * Role & Controls:
 *  - Strictly passive peripheral: waits for incoming ACL, RFCOMM, and SCO connections.
 *  - No button or display controls required (SSP Just Works, have_remote_audio_control = 0).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware.h"
#include "buffers.h"
#include "serial.h"
#include "btstack.h"
#include "btstack_hftrx_audio_spp.h"

/* Provided by btstack_hftrx_link_key_db.c */
extern const btstack_link_key_db_t *hftrx_bt_link_key_db_instance(void);

/* ============================================================================
 * CONFIGURATION
 * ============================================================================ */

#define RFCOMM_SERVER_CHANNEL_HSP   1
#define RFCOMM_SERVER_CHANNEL_SPP   2

#define DEVICE_LOCAL_NAME           "HFTRX_BT"
/* Class of Device: Audio Service (0x200000) | Audio/Video (0x0400) | Wearable Headset (0x0004) */
#define DEVICE_CLASS_OF_DEVICE      0x200404

/* TX ring buffer size for CAT/UART -> SPP stream (power of 2) */
#define BT_SPP_TX_FIFO_SIZE         1024u
#define BT_SPP_TX_FIFO_MASK         (BT_SPP_TX_FIFO_SIZE - 1u)

/* ============================================================================
 * ZERO-COPY DMA POOL STREAM ADAPTERS (g_bt_sco_out8k_vt / g_bt_sco_in8k_vt)
 * ============================================================================ */

static uintptr_t sco_out_cur_addr   = 0; /* Buffer fetched from g_bt_sco_out8k_vt */
static uint32_t  sco_out_cur_offset = 0; /* Byte offset already sent to BT SCO */

static uintptr_t sco_in_cur_addr    = 0; /* Buffer allocated from g_bt_sco_in8k_vt */
static uint32_t  sco_in_cur_offset  = 0; /* Byte offset already filled from BT SCO */

static volatile uint8_t bt_sco_active = 0;

static void bt_sco_dma_reset(void) {
    if (sco_out_cur_addr != 0) {
        g_bt_sco_out8k_vt.release(sco_out_cur_addr);
        sco_out_cur_addr   = 0;
        sco_out_cur_offset = 0;
    }

    if (sco_in_cur_addr != 0) {
        g_bt_sco_in8k_vt.release(sco_in_cur_addr);
        sco_in_cur_addr   = 0;
        sco_in_cur_offset = 0;
    }

    uintptr_t addr;
    while ((addr = g_bt_sco_out8k_vt.getfilled()) != 0) {
        g_bt_sco_out8k_vt.release(addr);
    }
}

static void bt_sco_pull_from_out8k_vt(uint8_t *dst, uint32_t bytes_needed) {
    const uint32_t buf_datasize = (uint32_t)g_bt_sco_out8k_vt.datasize();
    uint32_t dst_offset = 0;

    if (buf_datasize == 0) {
        memset(dst, 0, bytes_needed);
        return;
    }

    while (dst_offset < bytes_needed) {
        if (sco_out_cur_addr == 0) {
            sco_out_cur_addr   = g_bt_sco_out8k_vt.getfilled();
            sco_out_cur_offset = 0;
            if (sco_out_cur_addr == 0) {
                memset(&dst[dst_offset], 0, bytes_needed - dst_offset);
                break;
            }
        }

        uint32_t avail_in_buf = buf_datasize - sco_out_cur_offset;
        uint32_t to_copy      = bytes_needed - dst_offset;
        if (to_copy > avail_in_buf) {
            to_copy = avail_in_buf;
        }

        memcpy(&dst[dst_offset], (const uint8_t *)sco_out_cur_addr + sco_out_cur_offset, to_copy);
        dst_offset         += to_copy;
        sco_out_cur_offset += to_copy;

        if (sco_out_cur_offset >= buf_datasize) {
            g_bt_sco_out8k_vt.release(sco_out_cur_addr);
            sco_out_cur_addr   = 0;
            sco_out_cur_offset = 0;
        }
    }
}

static void bt_sco_push_to_in8k_vt(const uint8_t *src, uint32_t bytes_avail) {
    const uint32_t buf_datasize = (uint32_t)g_bt_sco_in8k_vt.datasize();
    uint32_t src_offset = 0;

    if (buf_datasize == 0) {
        return;
    }

    while (src_offset < bytes_avail) {
        if (sco_in_cur_addr == 0) {
            sco_in_cur_addr   = g_bt_sco_in8k_vt.allocate();
            sco_in_cur_offset = 0;
            if (sco_in_cur_addr == 0) {
                break;
            }
        }

        uint32_t space_in_buf = buf_datasize - sco_in_cur_offset;
        uint32_t to_copy      = bytes_avail - src_offset;
        if (to_copy > space_in_buf) {
            to_copy = space_in_buf;
        }

        memcpy((uint8_t *)sco_in_cur_addr + sco_in_cur_offset, &src[src_offset], to_copy);
        src_offset        += to_copy;
        sco_in_cur_offset += to_copy;

        if (sco_in_cur_offset >= buf_datasize) {
            g_bt_sco_in8k_vt.save(sco_in_cur_addr);
            sco_in_cur_addr   = 0;
            sco_in_cur_offset = 0;
        }
    }
}

uint8_t bt_audio_is_connected(void) {
    return bt_sco_active;
}

/* ============================================================================
 * CAT / UART SERIAL BRIDGE OVER SPP (BUFFERED TX + BYTE/BLOCK RX)
 * ============================================================================ */

static uint16_t          spp_rfcomm_cid = 0;
static uint8_t           spp_tx_fifo[BT_SPP_TX_FIFO_SIZE];
static volatile uint16_t spp_tx_head = 0;
static volatile uint16_t spp_tx_tail = 0;
static uint8_t           spp_tx_chunk_buf[256];

static inline uint16_t spp_tx_count(void) {
    return (uint16_t)((spp_tx_head - spp_tx_tail) & BT_SPP_TX_FIFO_MASK);
}

static inline uint16_t spp_tx_free(void) {
    return (uint16_t)(BT_SPP_TX_FIFO_SIZE - 1u - spp_tx_count());
}

static void spp_tx_reset(void) {
    spp_tx_head = 0;
    spp_tx_tail = 0;
}

__attribute__((weak)) void hftrx_bt_cat_rx_char(uint8_t ch) {
    (void)ch;
}

__attribute__((weak)) void hftrx_bt_cat_rx_buffer(const uint8_t *data, uint16_t len) {
    for (uint16_t i = 0; i < len; ++i) {
        hftrx_bt_cat_rx_char(data[i]);
    }
}

uint8_t hftrx_bt_spp_is_connected(void) {
    return (spp_rfcomm_cid != 0) ? 1u : 0u;
}

uint16_t hftrx_bt_cat_tx_buffer(const uint8_t *data, uint16_t len) {
    if ((spp_rfcomm_cid == 0) || (data == NULL) || (len == 0)) {
        return 0;
    }

    uint16_t free_space = spp_tx_free();
    if (len > free_space) {
        len = free_space;
    }

    uint16_t h = spp_tx_head;
    for (uint16_t i = 0; i < len; ++i) {
        spp_tx_fifo[h] = data[i];
        h = (uint16_t)((h + 1u) & BT_SPP_TX_FIFO_MASK);
    }
    spp_tx_head = h;

    if (len > 0) {
        rfcomm_request_can_send_now_event(spp_rfcomm_cid);
    }
    return len;
}

uint8_t hftrx_bt_cat_tx_char(uint8_t ch) {
    return (hftrx_bt_cat_tx_buffer(&ch, 1u) == 1u) ? 1u : 0u;
}

/* ============================================================================
 * BTSTACK INTERNAL STATE & SCO PACKET HANDLERS
 * ============================================================================ */

static uint8_t hsp_hs_service_buffer[150];
static uint8_t spp_service_buffer[150];

static btstack_packet_callback_registration_t hci_event_callback_registration;

static hci_con_handle_t sco_con_handle = HCI_CON_HANDLE_INVALID;
static uint16_t         hsp_rfcomm_cid = 0;

static void sco_send_next_pcm_packet(void) {
    if (sco_con_handle == HCI_CON_HANDLE_INVALID) {
        return;
    }

    int sco_packet_len = hci_get_sco_packet_length();
    if (sco_packet_len <= 3) {
        return;
    }

    hci_reserve_packet_buffer();
    uint8_t *sco_packet = hci_get_outgoing_packet_buffer();

    uint16_t payload_bytes = (uint16_t)(sco_packet_len - 3);

    little_endian_store_16(sco_packet, 0, sco_con_handle);
    sco_packet[2] = (uint8_t)payload_bytes;

    bt_sco_pull_from_out8k_vt(&sco_packet[3], payload_bytes);

    hci_send_sco_packet_buffer(sco_packet_len);
    hci_request_sco_can_send_now_event();
}

static void sco_handle_incoming_packet(uint8_t *packet, uint16_t size) {
    if (size <= 3) {
        return;
    }

    uint8_t  packet_status_flag = (packet[1] >> 4) & 0x03u;
    uint16_t payload_bytes      = packet[2];

    if ((uint16_t)(payload_bytes + 3u) > size) {
        return;
    }

    uint8_t *pcm_bytes = &packet[3];
    if (packet_status_flag != 0u) {
        memset(pcm_bytes, 0, payload_bytes);
    }

    bt_sco_push_to_in8k_vt(pcm_bytes, payload_bytes);
}

/* ============================================================================
 * PROFILE & HCI EVENT HANDLERS (PASSIVE / ACCEPT-ONLY)
 * ============================================================================ */

static void hsp_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
    (void)channel;
    (void)size;

    if ((packet_type != HCI_EVENT_PACKET) || (hci_event_packet_get_type(packet) != HCI_EVENT_HSP_META)) {
        return;
    }

    switch (hci_event_hsp_meta_get_subevent_code(packet)) {
        case HSP_SUBEVENT_RFCOMM_CONNECTION_COMPLETE:
            if (hsp_subevent_rfcomm_connection_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
                hsp_rfcomm_cid = hsp_subevent_rfcomm_connection_complete_get_rfcomm_cid(packet);
            }
            break;

        case HSP_SUBEVENT_RFCOMM_DISCONNECTION_COMPLETE:
            hsp_rfcomm_cid = 0;
            break;

        case HSP_SUBEVENT_AUDIO_CONNECTION_COMPLETE:
            if (hsp_subevent_audio_connection_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
                bt_sco_dma_reset();
                sco_con_handle = hsp_subevent_audio_connection_complete_get_handle(packet);
                bt_sco_active  = 1u;
                hci_request_sco_can_send_now_event();
            }
            break;

        case HSP_SUBEVENT_AUDIO_DISCONNECTION_COMPLETE:
            bt_sco_active  = 0u;
            sco_con_handle = HCI_CON_HANDLE_INVALID;
            bt_sco_dma_reset();
            break;

        default:
            break;
    }
}

static void spp_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
    (void)channel;

    switch (packet_type) {
        case RFCOMM_DATA_PACKET:
            hftrx_bt_cat_rx_buffer(packet, size);
            break;

        case HCI_EVENT_PACKET:
            switch (hci_event_packet_get_type(packet)) {
                case RFCOMM_EVENT_INCOMING_CONNECTION: {
                    uint16_t cid = rfcomm_event_incoming_connection_get_rfcomm_cid(packet);
                    if (spp_rfcomm_cid == 0) {
                        spp_rfcomm_cid = cid;
                        rfcomm_accept_connection(cid);
                    } else {
                        rfcomm_decline_connection(cid);
                    }
                    break;
                }

                case RFCOMM_EVENT_CHANNEL_OPENED:
                    if (rfcomm_event_channel_opened_get_status(packet) == ERROR_CODE_SUCCESS) {
                        spp_rfcomm_cid = rfcomm_event_channel_opened_get_rfcomm_cid(packet);
                        spp_tx_reset();
                    } else {
                        spp_rfcomm_cid = 0;
                    }
                    break;

                case RFCOMM_EVENT_CAN_SEND_NOW:
                    if (spp_rfcomm_cid != 0) {
                        uint16_t avail = spp_tx_count();
                        if (avail > 0) {
                            uint16_t mtu   = rfcomm_get_max_frame_size(spp_rfcomm_cid);
                            uint16_t chunk = avail;
                            if (chunk > mtu) {
                                chunk = mtu;
                            }
                            if (chunk > sizeof(spp_tx_chunk_buf)) {
                                chunk = sizeof(spp_tx_chunk_buf);
                            }

                            uint16_t t = spp_tx_tail;
                            for (uint16_t i = 0; i < chunk; ++i) {
                                spp_tx_chunk_buf[i] = spp_tx_fifo[t];
                                t = (uint16_t)((t + 1u) & BT_SPP_TX_FIFO_MASK);
                            }
                            spp_tx_tail = t;

                            rfcomm_send(spp_rfcomm_cid, spp_tx_chunk_buf, chunk);

                            if (spp_tx_count() > 0) {
                                rfcomm_request_can_send_now_event(spp_rfcomm_cid);
                            }
                        }
                    }
                    break;

                case RFCOMM_EVENT_CHANNEL_CLOSED:
                    spp_rfcomm_cid = 0;
                    spp_tx_reset();
                    break;

                default:
                    break;
            }
            break;

        default:
            break;
    }
}

static void hci_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
    (void)channel;

    switch (packet_type) {
        case HCI_SCO_DATA_PACKET:
            sco_handle_incoming_packet(packet, size);
            break;

        case HCI_EVENT_PACKET:
            switch (hci_event_packet_get_type(packet)) {
                case BTSTACK_EVENT_STATE:
                    if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
                        gap_discoverable_control(1);
                        gap_connectable_control(1);
                    }
                    break;

                case HCI_EVENT_DISCONNECTION_COMPLETE:
                    gap_discoverable_control(1);
                    gap_connectable_control(1);
                    break;

                case HCI_EVENT_PIN_CODE_REQUEST: {
                    bd_addr_t addr;
                    hci_event_pin_code_request_get_bd_addr(packet, addr);
                    gap_pin_code_response(addr, "0000");
                    break;
                }

                case HCI_EVENT_USER_CONFIRMATION_REQUEST: {
                    bd_addr_t addr;
                    hci_event_user_confirmation_request_get_bd_addr(packet, addr);
                    gap_ssp_confirmation_response(addr);
                    break;
                }

                case HCI_EVENT_SCO_CAN_SEND_NOW:
                    sco_send_next_pcm_packet();
                    break;

                default:
                    break;
            }
            break;

        default:
            break;
    }
}

/* ============================================================================
 * INITIALIZATION ENTRY POINT
 * ============================================================================ */

void btstack_hftrx_app_init(void) {
    bt_sco_dma_reset();
    spp_tx_reset();

    /* 1. HCI & SCO handlers + Non-Volatile Link Key DB */
    hci_event_callback_registration.callback = &hci_packet_handler;
    hci_add_event_handler(&hci_event_callback_registration);
    hci_register_sco_packet_handler(&hci_packet_handler);
    hci_set_link_key_db(hftrx_bt_link_key_db_instance());

    /* 16-bit linear PCM over HCI, CVSD 8 kHz mono air coding */
    hci_set_sco_voice_setting(0x0060);

    /* 2. Core protocols */
    l2cap_init();
    rfcomm_init();
    sdp_init();

    /* 3. HSP Headset service (passive server, no remote button controls) */
    hsp_hs_init(RFCOMM_SERVER_CHANNEL_HSP);
    hsp_hs_register_packet_handler(&hsp_packet_handler);

    memset(hsp_hs_service_buffer, 0, sizeof(hsp_hs_service_buffer));
    hsp_hs_create_sdp_record(
        hsp_hs_service_buffer,
        sdp_create_service_record_handle(),
        RFCOMM_SERVER_CHANNEL_HSP,
        "HFTRX Audio 8kHz",
        0 /* have_remote_audio_control = 0 */
    );
    btstack_assert(de_get_len(hsp_hs_service_buffer) <= sizeof(hsp_hs_service_buffer));
    sdp_register_service(hsp_hs_service_buffer);

    /* 4. SPP Serial Port service (passive server on separate RFCOMM channel) */
    rfcomm_register_service(&spp_packet_handler, RFCOMM_SERVER_CHANNEL_SPP, 0xffff);

    memset(spp_service_buffer, 0, sizeof(spp_service_buffer));
    spp_create_sdp_record(
        spp_service_buffer,
        sdp_create_service_record_handle(),
        RFCOMM_SERVER_CHANNEL_SPP,
        "HFTRX CAT Serial"
    );
    btstack_assert(de_get_len(spp_service_buffer) <= sizeof(spp_service_buffer));
    sdp_register_service(spp_service_buffer);

    /* 5. GAP passive peripheral configuration (no buttons/display) */
    gap_set_local_name(DEVICE_LOCAL_NAME);
    gap_set_class_of_device(DEVICE_CLASS_OF_DEVICE);
    gap_discoverable_control(1);
    gap_connectable_control(1);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_NO_INPUT_NO_OUTPUT);

    /* 6. Power on Bluetooth controller */
    hci_power_control(HCI_POWER_ON);
}

int btstack_main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    btstack_hftrx_app_init();
    return 0;
}
