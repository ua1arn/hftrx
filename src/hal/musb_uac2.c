/*
 * musb_uac2.c
 * Реализация USB Audio Class 2.0 (UAC2) с контекстом uac2_inst_t
 */

#include "hardware.h"
#include "musb_uac2.h"
#include <string.h>

#if WITHUAC2

/* Коды Class-запросов UAC 2.0 */
#define UAC2_REQ_CUR                0x01U
#define UAC2_REQ_RANGE              0x02U

/* Селекторы управления (wValue >> 8) */
#define UAC2_CS_SAM_FREQ_CONTROL    0x01U
#define UAC2_CS_CLOCK_VALID_CONTROL 0x02U
#define UAC2_FU_MUTE_CONTROL        0x01U
#define UAC2_FU_VOLUME_CONTROL      0x02U

/* Прикладные слабые (weak) хуки для связи с аудио-движком трансивера */
__attribute__((weak)) uint16_t uac2_on_tx_fill(uac2_inst_t *uac, uint8_t *buf, uint16_t max_len) {
    /* По умолчанию отправляем тишину (размер пакета = bytes_per_sample * channels * samples_per_microframe) */
    uint16_t pkt_len = (uac->sample_rate >= 96000U) ? 72U : 36U; // 12 или 6 сэмплов * 1 кан * 3 байта (24-bit)
    if (pkt_len > max_len) {
        pkt_len = max_len;
    }
    memset(buf, 0, pkt_len);
    return pkt_len;
}

__attribute__((weak)) void uac2_on_rx_samples(uac2_inst_t *uac, const uint8_t *buf, uint16_t len) {
    (void)uac;
    (void)buf;
    (void)len;
}

__attribute__((weak)) void uac2_on_sample_rate_changed(uac2_inst_t *uac, uint32_t new_rate) {
    (void)uac;
    (void)new_rate;
}

/* Вспомогательный подбор кода размера FIFO под wMaxPacketSize */
static uint8_t uac2_mps_to_fifo_sz(uint16_t mps) {
    uint16_t raw = mps & 0x07FFU;
    if (raw <= 8)   return FIFO_SZ_8;
    if (raw <= 16)  return FIFO_SZ_16;
    if (raw <= 32)  return FIFO_SZ_32;
    if (raw <= 64)  return FIFO_SZ_64;
    if (raw <= 128) return FIFO_SZ_128;
    if (raw <= 256) return FIFO_SZ_256;
    if (raw <= 512) return FIFO_SZ_512;
    return FIFO_SZ_1024;
}

/* Коллбэк завершения передачи очередного пакета Isochronous IN (RX Voice -> ПК) */
static void uac2_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void *ctx) {
    (void)ep_num;
    (void)sent_len;
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL || !uac->in_streaming || musb_get_current_config() == 0) {
        return;
    }

    uint16_t len = uac2_on_tx_fill(uac, uac->in_pkt_buf, uac->ep_in_mps);
    if (len > 0) {
        usb_bulk_transmit(uac->ep_in, uac->in_pkt_buf, len, false, uac2_ep_in_cb, uac);
    }
}

/* Коллбэк приёма очередного пакета Isochronous OUT (ПК -> TX Voice) */
static void uac2_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx) {
    (void)ep_num;
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL) return;

    if (recv_len > 0 && uac->out_streaming) {
        uac2_on_rx_samples(uac, buf, (uint16_t)recv_len);
    }

    if (uac->out_streaming && musb_get_current_config() != 0) {
        usb_bulk_receive(uac->ep_out, uac->out_pkt_buf, uac->ep_out_mps, uac2_ep_out_cb, uac);
    }
}

/* Коллбэк завершения приёма параметра управления UAC2 на EP0 (например, установка частоты 4 байта) */
typedef struct {
    uac2_inst_t *uac;
    uint8_t      cs;
    uint8_t      entity_id;
} uac2_ep0_ctx_t;

static uac2_ep0_ctx_t uac2_ep0_pending;

static void uac2_on_ep0_ctrl_rx(uint8_t *buf, uint16_t len, void *ctx) {
    uac2_ep0_ctx_t *p = (uac2_ep0_ctx_t *)ctx;
    if (p == NULL || p->uac == NULL) return;

    if (p->cs == UAC2_CS_SAM_FREQ_CONTROL && len >= 4) {
        uint32_t new_rate = (uint32_t)buf[0]
                          | ((uint32_t)buf[1] << 8)
                          | ((uint32_t)buf[2] << 16)
                          | ((uint32_t)buf[3] << 24);
        p->uac->sample_rate = new_rate;
        uac2_on_sample_rate_changed(p->uac, new_rate);
    } else if (p->cs == UAC2_FU_MUTE_CONTROL && len >= 1) {
        p->uac->mute_in  = buf[0];
        p->uac->mute_out = buf[0];
    } else if (p->cs == UAC2_FU_VOLUME_CONTROL && len >= 2) {
        int16_t vol = (int16_t)((uint16_t)buf[0] | ((uint16_t)buf[1] << 8));
        p->uac->vol_in  = vol;
        p->uac->vol_out = vol;
    }
}

bool uac2_handle_class_request(const usb_setup_t *setup, void *ctx) {
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL) return false;

    const uint8_t ifc       = (uint8_t)(setup->wIndex & 0xFF);
    const uint8_t entity_id = (uint8_t)(setup->wIndex >> 8);
    const uint8_t cs        = (uint8_t)(setup->wValue >> 8);
    const bool    is_get    = (setup->bmRequestType & 0x80U) != 0;

    if (ifc != uac->ac_iface && ifc != uac->as_in_iface && ifc != uac->as_out_iface) {
        return false;
    }

    /* 1. Запросы к Clock Source (Sample Rate / Clock Valid) */
    if (cs == UAC2_CS_SAM_FREQ_CONTROL) {
        if (setup->bRequest == UAC2_REQ_CUR) {
            if (is_get) {
                return ep0_start_tx(setup, &uac->sample_rate, 4);
            } else {
                uac2_ep0_pending.uac       = uac;
                uac2_ep0_pending.cs        = cs;
                uac2_ep0_pending.entity_id = entity_id;
                return ep0_start_rx(setup, uac->ctrl_rx_buf, sizeof(uac->ctrl_rx_buf), uac2_on_ep0_ctrl_rx, &uac2_ep0_pending);
            }
        }
        if (setup->bRequest == UAC2_REQ_RANGE && is_get) {
            /* Список поддерживаемых частот UAC2 (2 субдиапазона: 48000 Гц и 96000 Гц) */
            static const struct __attribute__((packed)) {
                uint16_t wNumSubRanges;
                uint32_t dMIN1, dMAX1, dRES1;
                uint32_t dMIN2, dMAX2, dRES2;
            } freq_range = {
                .wNumSubRanges = 2,
                .dMIN1 = 48000, .dMAX1 = 48000, .dRES1 = 0,
                .dMIN2 = 96000, .dMAX2 = 96000, .dRES2 = 0
            };
            return ep0_start_tx(setup, &freq_range, sizeof(freq_range));
        }
    }

    if (cs == UAC2_CS_CLOCK_VALID_CONTROL && setup->bRequest == UAC2_REQ_CUR && is_get) {
        return ep0_send_u8(setup, uac->clock_valid);
    }

    /* 2. Запросы к Feature Unit (Mute / Volume) */
    if (cs == UAC2_FU_MUTE_CONTROL) {
        if (setup->bRequest == UAC2_REQ_CUR) {
            if (is_get) {
                return ep0_send_u8(setup, uac->mute_in);
            } else {
                uac2_ep0_pending.uac       = uac;
                uac2_ep0_pending.cs        = cs;
                uac2_ep0_pending.entity_id = entity_id;
                return ep0_start_rx(setup, uac->ctrl_rx_buf, sizeof(uac->ctrl_rx_buf), uac2_on_ep0_ctrl_rx, &uac2_ep0_pending);
            }
        }
    }

    if (cs == UAC2_FU_VOLUME_CONTROL) {
        if (setup->bRequest == UAC2_REQ_CUR) {
            if (is_get) {
                return ep0_start_tx(setup, &uac->vol_in, 2);
            } else {
                uac2_ep0_pending.uac       = uac;
                uac2_ep0_pending.cs        = cs;
                uac2_ep0_pending.entity_id = entity_id;
                return ep0_start_rx(setup, uac->ctrl_rx_buf, sizeof(uac->ctrl_rx_buf), uac2_on_ep0_ctrl_rx, &uac2_ep0_pending);
            }
        }
        if (setup->bRequest == UAC2_REQ_RANGE && is_get) {
            static const struct __attribute__((packed)) {
                uint16_t wNumSubRanges;
                int16_t  wMIN;
                int16_t  wMAX;
                int16_t  wRES;
            } vol_range = {
                .wNumSubRanges = 1,
                .wMIN = -12800, // -50.0 дБ
                .wMAX = 0,      //   0.0 дБ
                .wRES = 256     //   1.0 дБ
            };
            return ep0_start_tx(setup, &vol_range, sizeof(vol_range));
        }
    }

    return false;
}

void uac2_set_interface(uac2_inst_t *uac, uint8_t iface_num, uint8_t alt_setting) {
    if (uac == NULL) return;

    if (iface_num == uac->as_in_iface) {
        uac->in_streaming = (alt_setting > 0);
        if (uac->in_streaming && musb_get_current_config() != 0) {
            uint16_t len = uac2_on_tx_fill(uac, uac->in_pkt_buf, uac->ep_in_mps);
            if (len > 0) {
                usb_bulk_transmit(uac->ep_in, uac->in_pkt_buf, len, false, uac2_ep_in_cb, uac);
            }
        }
    } else if (iface_num == uac->as_out_iface) {
        uac->out_streaming = (alt_setting > 0);
        if (uac->out_streaming && musb_get_current_config() != 0) {
            usb_bulk_receive(uac->ep_out, uac->out_pkt_buf, uac->ep_out_mps, uac2_ep_out_cb, uac);
        }
    }
}

void uac2_init_instance(uac2_inst_t *uac,
                        uint8_t ac_iface, uint8_t as_in_iface, uint8_t as_out_iface,
                        uint8_t ep_in, uint16_t ep_in_mps,
                        uint8_t ep_out, uint16_t ep_out_mps,
                        uint32_t default_sample_rate) {
    memset(uac, 0, sizeof(*uac));
    uac->ac_iface     = ac_iface;
    uac->as_in_iface  = as_in_iface;
    uac->as_out_iface = as_out_iface;
    uac->ep_in        = ep_in  & 0x0F;
    uac->ep_out       = ep_out & 0x0F;
    uac->ep_in_mps    = ep_in_mps;
    uac->ep_out_mps   = ep_out_mps;
    uac->sample_rate  = default_sample_rate;
    uac->clock_valid  = 1;
}

void uac2_configure_endpoints(uint16_t *addr, void *ctx) {
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL) return;

    uac->in_streaming  = false;
    uac->out_streaming = false;

    if (uac->ep_in > 0 && uac->ep_in_mps > 0) {
        uint8_t sz_in = uac2_mps_to_fifo_sz(uac->ep_in_mps);
        usb_ep_in_open(uac->ep_in, uac->ep_in_mps, *addr, sz_in, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_in_mps & 0x07FFU);
    }

    if (uac->ep_out > 0 && uac->ep_out_mps > 0) {
        uint8_t sz_out = uac2_mps_to_fifo_sz(uac->ep_out_mps);
        usb_ep_out_open(uac->ep_out, uac->ep_out_mps, *addr, sz_out, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_out_mps & 0x07FFU);
    }
}

#endif /* WITHUAC2 */
