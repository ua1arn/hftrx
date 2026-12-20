/**
 * @file btstack_hftrx_audio_spp.c
 * @brief Bluetooth Classic HSP Headset & HFP Hands-Free (8 kHz 16-bit mono PCM via zero-copy USBH SCO DMA)
 *        + SPP (CAT/Serial) for ua1arn/hftrx (branch develop) using BlueKitchen BTstack.
 *
 * Audio DMA integration:
 *  - Handled directly at the USBH EHCI/OHCI transport level (hci_transport_h2_usbh.c ->
 *    usbh_bt_configure_sco) upon HCI_EVENT_SYNCHRONOUS_CONNECTION_COMPLETE.
 *  - HSP/HFP profiles in this module provide SDP records and RFCOMM/SCO signaling so
 *    Windows/Linux/Android hosts establish the 8 kHz CVSD SCO audio link automatically.
 *
 * Serial / CAT integration (serial.h / btstack_hftrx_audio_spp.h):
 *  - Non-blocking TX ring buffer + RX byte/chunk weak hooks for hftrx CAT/UART dispatcher.
 *
 * Non-Volatile Link Key storage (btstack_hftrx_link_key_db.c):
 *  - Registers hftrx_bt_link_key_db_instance() via hci_set_link_key_db() so pairings
 *    persist across reboots when hftrx_bt_nvm_read/write() are bound to NVRAM/FRAM.
 *
 * Auto-Reconnection:
 *  - Upon reaching HCI_STATE_WORKING, queries the last paired device from Link Key DB
 *    and initiates outgoing HFP Service Level Connection for automatic reconnection.
 */
#include "formats.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware.h"
#if WITHUSEUSBBT
#include "buffers.h"
#include "serial.h"
#include "btstack.h"
#include "classic/hfp_hf.h"
#include "classic/device_id_server.h"
#include "hci_transport_h2_usbh.h"
#include "btstack_run_loop_embedded.h"
#include "btstack_hftrx_audio_spp.h"

/* Provided by btstack_hftrx_link_key_db.c */
extern const btstack_link_key_db_t *hftrx_bt_link_key_db_instance(void);
extern int hftrx_bt_get_last_paired_addr(bd_addr_t out_addr);

/* ============================================================================
 * CONFIGURATION
 * ============================================================================ */

#define RFCOMM_SERVER_CHANNEL_HSP   1
#define RFCOMM_SERVER_CHANNEL_SPP   2
#define RFCOMM_SERVER_CHANNEL_HFP   3

#define DEVICE_LOCAL_NAME           WITHBRANDSTR " BTx"
/* Rendering + Audio + Wearable Headset */
#define DEVICE_CLASS_OF_DEVICE      0x240404

/* TX ring buffer size for CAT/UART -> SPP stream (power of 2) */
#define BT_SPP_TX_FIFO_SIZE         1024u
#define BT_SPP_TX_FIFO_MASK         (BT_SPP_TX_FIFO_SIZE - 1u)

/* ============================================================================
 * SCO & PROFILE CONNECTION STATUS
 * ============================================================================ */

static volatile uint8_t bt_sco_active  = 0;
static volatile uint8_t bt_hsp_active  = 0;
static volatile uint8_t bt_hfp_active  = 0;
static hci_con_handle_t sco_con_handle = HCI_CON_HANDLE_INVALID;

static bd_addr_t        reconnect_addr;
static volatile uint8_t reconnect_pending = 0;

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
 * BTSTACK INTERNAL STATE & SDP BUFFERS
 * ============================================================================ */

static uint8_t hsp_hs_service_buffer[150];
static uint8_t hfp_hf_service_buffer[150];
static uint8_t spp_service_buffer[150];
static uint8_t device_id_service_buffer[100];

static btstack_packet_callback_registration_t hci_event_callback_registration;

/* ============================================================================
 * PROFILE & HCI EVENT HANDLERS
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
                bt_hsp_active = 1u;
            }
            break;

        case HSP_SUBEVENT_RFCOMM_DISCONNECTION_COMPLETE:
            bt_hsp_active = 0u;
            break;

        case HSP_SUBEVENT_AUDIO_CONNECTION_COMPLETE:
            if (hsp_subevent_audio_connection_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
                sco_con_handle = hsp_subevent_audio_connection_complete_get_sco_handle(packet);
                bt_sco_active  = 1u;
            }
            break;

        case HSP_SUBEVENT_AUDIO_DISCONNECTION_COMPLETE:
            bt_sco_active  = 0u;
            sco_con_handle = HCI_CON_HANDLE_INVALID;
            break;

        default:
            break;
    }
}

static void hfp_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
    (void)channel;
    (void)size;

    if ((packet_type != HCI_EVENT_PACKET) || (hci_event_packet_get_type(packet) != HCI_EVENT_HFP_META)) {
        return;
    }

    switch (hci_event_hfp_meta_get_subevent_code(packet)) {
        case HFP_SUBEVENT_SERVICE_LEVEL_CONNECTION_ESTABLISHED: {
            uint8_t status = hfp_subevent_service_level_connection_established_get_status(packet);
            PRINTF("BT HFP: SLC established status=0x%02X\n", status);
            reconnect_pending = 0u;
            if (status == ERROR_CODE_SUCCESS) {
                bt_hfp_active = 1u;
            }
            break;
        }

        case HFP_SUBEVENT_SERVICE_LEVEL_CONNECTION_RELEASED:
            PRINTF("BT HFP: SLC released\n");
            bt_hfp_active  = 0u;
            bt_sco_active  = 0u;
            sco_con_handle = HCI_CON_HANDLE_INVALID;
            break;

        case HFP_SUBEVENT_AUDIO_CONNECTION_ESTABLISHED:
            if (hfp_subevent_audio_connection_established_get_status(packet) == ERROR_CODE_SUCCESS) {
                sco_con_handle = hfp_subevent_audio_connection_established_get_sco_handle(packet);
                bt_sco_active  = 1u;
            }
            break;

        case HFP_SUBEVENT_AUDIO_CONNECTION_RELEASED:
            bt_sco_active  = 0u;
            sco_con_handle = HCI_CON_HANDLE_INVALID;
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
    (void)size;

    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    switch (hci_event_packet_get_type(packet)) {
        case BTSTACK_EVENT_STATE:
            if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
                gap_discoverable_control(1);
                gap_connectable_control(1);

                /* Initiate outgoing HFP connection to the last paired device on startup */
                if (hftrx_bt_get_last_paired_addr(reconnect_addr)) {
                    PRINTF("BT: Reconnecting HFP to %s\n", bd_addr_to_str(reconnect_addr));
                    reconnect_pending = 1u;
                    hfp_hf_establish_service_level_connection(reconnect_addr);
                }
            }
            break;

        case HCI_EVENT_CONNECTION_COMPLETE: {
            uint8_t status = hci_event_connection_complete_get_status(packet);
            PRINTF("BT HCI: Conn complete status=0x%02X\n", status);
            if (status != ERROR_CODE_SUCCESS) {
                reconnect_pending = 0u;
            }
            break;
        }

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

        case HCI_EVENT_DISCONNECTION_COMPLETE:
            PRINTF("BT HCI: Disconnected reason=0x%02X\n", hci_event_disconnection_complete_get_reason(packet));
            reconnect_pending = 0u;
            bt_hfp_active     = 0u;
            bt_hsp_active     = 0u;
            bt_sco_active     = 0u;
            sco_con_handle    = HCI_CON_HANDLE_INVALID;
            gap_discoverable_control(1);
            gap_connectable_control(1);
            break;

        case HCI_EVENT_SIMPLE_PAIRING_COMPLETE:
            PRINTF("BT HCI: SSP complete status=0x%02X\n", hci_event_simple_pairing_complete_get_status(packet));
            break;

        default:
            break;
    }
}

/* ============================================================================
 * INITIALIZATION ENTRY POINTS
 * ============================================================================ */

void btstack_hftrx_app_init(void) {
    bt_sco_active     = 0u;
    bt_hsp_active     = 0u;
    bt_hfp_active     = 0u;
    reconnect_pending = 0u;
    sco_con_handle    = HCI_CON_HANDLE_INVALID;
    spp_tx_reset();

    /* 1. HCI event handler + Non-Volatile Link Key DB */
    hci_event_callback_registration.callback = &hci_packet_handler;
    hci_add_event_handler(&hci_event_callback_registration);
    hci_set_link_key_db(hftrx_bt_link_key_db_instance());

    /* 16-bit linear PCM host format, CVSD 8 kHz mono air coding */
    hci_set_sco_voice_setting(0x0060);

    /* 2. Core protocols */
    l2cap_init();
    rfcomm_init();
    sdp_init();

    /* 3. HSP Headset service */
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

    /* 3b. HFP Hands-Free service (primary audio profile for Android and Windows) */
    static const uint8_t hfp_codecs[] = { HFP_CODEC_CVSD };
    uint16_t hfp_features = HFP_HFSF_ESCO_S4 | HFP_HFSF_REMOTE_VOLUME_CONTROL | HFP_HFSF_CLI_PRESENTATION_CAPABILITY;

    hfp_hf_init(RFCOMM_SERVER_CHANNEL_HFP);
    hfp_hf_init_codecs(sizeof(hfp_codecs), hfp_codecs);
    hfp_hf_init_supported_features(hfp_features);
    hfp_hf_init_hf_indicators(0, NULL);
    hfp_hf_register_packet_handler(&hfp_packet_handler);

    memset(hfp_hf_service_buffer, 0, sizeof(hfp_hf_service_buffer));
    hfp_hf_create_sdp_record(
        hfp_hf_service_buffer,
        sdp_create_service_record_handle(),
        RFCOMM_SERVER_CHANNEL_HFP,
        "HFTRX Hands-Free",
        hfp_features,
        0  /* wide_band_speech = 0 (8 kHz CVSD only) */
    );
    btstack_assert(de_get_len(hfp_hf_service_buffer) <= sizeof(hfp_hf_service_buffer));
    sdp_register_service(hfp_hf_service_buffer);

    /* 3c. Device ID (PNP Information) SDP record */
    memset(device_id_service_buffer, 0, sizeof(device_id_service_buffer));
    device_id_create_sdp_record(
        device_id_service_buffer,
        sdp_create_service_record_handle(),
        DEVICE_ID_VENDOR_ID_SOURCE_BLUETOOTH,
        0x000A, /* Vendor ID (CSR/Qualcomm) */
        0x0001, /* Product ID */
        0x0100  /* Version */
    );
    btstack_assert(de_get_len(device_id_service_buffer) <= sizeof(device_id_service_buffer));
    sdp_register_service(device_id_service_buffer);

    /* 4. SPP Serial Port service */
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

    /* 5. GAP peripheral configuration */
    gap_set_local_name(DEVICE_LOCAL_NAME);
    gap_set_class_of_device(DEVICE_CLASS_OF_DEVICE);
    gap_set_bondable_mode(1);
    gap_discoverable_control(1);
    gap_connectable_control(1);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_NO_INPUT_NO_OUTPUT);

    /* 6. Power on Bluetooth controller */
    hci_power_control(HCI_POWER_ON);
}

static volatile uint8_t btstack_initialized = 0u;

void btstack_baremetal_deinit(void) {
    if (!btstack_initialized) {
        return;
    }

    /* 1. Reset application-level connection states immediately */
    bt_sco_active     = 0u;
    bt_hsp_active     = 0u;
    bt_hfp_active     = 0u;
    reconnect_pending = 0u;
    sco_con_handle    = HCI_CON_HANDLE_INVALID;
    spp_rfcomm_cid    = 0u;
    spp_tx_reset();

    /* 2. Close USBH transport (removes run_loop data source) */
    hci_close();

    /* 3. Deinitialize protocol layers */
    sdp_deinit();
    rfcomm_deinit();
    l2cap_deinit();
    hci_deinit();

    btstack_initialized = 0u;
}

void btstack_baremetal_init(void) {
    if (btstack_initialized) {
        btstack_baremetal_deinit();
    }

    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_embedded_get_instance());

    /* Attach zero-copy EHCI/OHCI USB Host HCI transport */
    hci_init(hci_transport_h2_usbh_instance(), NULL);

    btstack_hftrx_app_init();
    btstack_initialized = 1u;
}
#endif
