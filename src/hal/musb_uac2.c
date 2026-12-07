/*
 * musb_uac2.c
 * Реализация USB Audio Class 2.0 (UAC2) с поддержкой двунаправленных и однонаправленных конфигураций
 */

#include "hardware.h"
#include "musb_uac2.h"
#include <string.h>

#if WITHUAC2

/* Внешний обработчик Class-запросов к узлам топологии UAC2 из вашего проекта.
   Должен вернуть true, если запрос принят (и вызван ep0_start_tx / ep0_start_rx / возвращён статус). */
extern bool uac2_topology_class_request(uac2_inst_t *uac, const usb_setup_t *setup);

/* Подбор кода размера FIFO под wMaxPacketSize (с учётом маски [10:0]) */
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

/* Проверка, принадлежит ли номер интерфейса данному экземпляру UAC2 */
static bool uac2_owns_interface(const uac2_inst_t *uac, uint8_t iface_num) {
    if (iface_num == UAC2_IFACE_NONE) {
        return false;
    }
    if (iface_num == uac->ac_iface) {
        return true;
    }
    if (uac->as_in_iface != UAC2_IFACE_NONE && iface_num == uac->as_in_iface) {
        return true;
    }
    if (uac->as_out_iface != UAC2_IFACE_NONE && iface_num == uac->as_out_iface) {
        return true;
    }
    return false;
}

/* Коллбэк завершения отправки микрокадра Isochronous IN */
static void uac2_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void *ctx) {
    (void)ep_num;
    (void)sent_len;
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL || !uac->in_streaming || musb_get_current_config() == 0) {
        return;
    }

    uint16_t max_len = (uac->ep_in_mps > UAC2_MAX_PACKET_SIZE) ? UAC2_MAX_PACKET_SIZE : uac->ep_in_mps;
    uint16_t len = 0;

    if (uac->cb.on_tx_fill != NULL) {
        len = uac->cb.on_tx_fill(uac, uac->in_pkt_buf, max_len);
    }

    /* В Isochronous IN поддерживаем непрерывный поток микрокадров (при len == 0 уходит пустой пакет) */
    usb_bulk_transmit(uac->ep_in, uac->in_pkt_buf, len, false, uac2_ep_in_cb, uac);
}

/* Коллбэк приёма микрокадра Isochronous OUT */
static void uac2_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx) {
    (void)ep_num;
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL) {
        return;
    }

    if (recv_len > 0 && uac->out_streaming && uac->cb.on_rx_samples != NULL) {
        uac->cb.on_rx_samples(uac, buf, (uint16_t)recv_len);
    }

    if (uac->out_streaming && musb_get_current_config() != 0) {
        uint16_t max_len = (uac->ep_out_mps > UAC2_MAX_PACKET_SIZE) ? UAC2_MAX_PACKET_SIZE : uac->ep_out_mps;
        usb_bulk_receive(uac->ep_out, uac->out_pkt_buf, max_len, uac2_ep_out_cb, uac);
    }
}

/* Передача Class-запросов топологии в ваш внешний обработчик */
bool uac2_handle_class_request(const usb_setup_t *setup, void *ctx) {
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL) {
        return false;
    }

    const uint8_t ifc = (uint8_t)(setup->wIndex & 0xFF);
    if (!uac2_owns_interface(uac, ifc)) {
        return false;
    }

    return uac2_topology_class_request(uac, setup);
}

/* Старт/остановка аудиопотоков по SET_INTERFACE (AltSetting 0 <-> 1) */
void uac2_set_interface(uac2_inst_t *uac, uint8_t iface_num, uint8_t alt_setting) {
    if (uac == NULL || iface_num == UAC2_IFACE_NONE) {
        return;
    }

    if (uac->as_in_iface != UAC2_IFACE_NONE && iface_num == uac->as_in_iface) {
        bool active = (alt_setting > 0);
        uac->in_streaming = active;

        if (uac->cb.on_stream_state != NULL) {
            uac->cb.on_stream_state(uac, true, active);
        }

        if (active && musb_get_current_config() != 0 && uac->ep_in != UAC2_EP_NONE) {
            uint16_t max_len = (uac->ep_in_mps > UAC2_MAX_PACKET_SIZE) ? UAC2_MAX_PACKET_SIZE : uac->ep_in_mps;
            uint16_t len = 0;
            if (uac->cb.on_tx_fill != NULL) {
                len = uac->cb.on_tx_fill(uac, uac->in_pkt_buf, max_len);
            }
            usb_bulk_transmit(uac->ep_in, uac->in_pkt_buf, len, false, uac2_ep_in_cb, uac);
        }
    } else if (uac->as_out_iface != UAC2_IFACE_NONE && iface_num == uac->as_out_iface) {
        bool active = (alt_setting > 0);
        uac->out_streaming = active;

        if (uac->cb.on_stream_state != NULL) {
            uac->cb.on_stream_state(uac, false, active);
        }

        if (active && musb_get_current_config() != 0 && uac->ep_out != UAC2_EP_NONE) {
            uint16_t max_len = (uac->ep_out_mps > UAC2_MAX_PACKET_SIZE) ? UAC2_MAX_PACKET_SIZE : uac->ep_out_mps;
            usb_bulk_receive(uac->ep_out, uac->out_pkt_buf, max_len, uac2_ep_out_cb, uac);
        }
    }
}

void uac2_reset_state(uac2_inst_t *uac) {
    if (uac == NULL) {
        return;
    }
    uac->in_streaming  = false;
    uac->out_streaming = false;
}

void uac2_init_instance(uac2_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps) {
    memset(uac, 0, sizeof(*uac));
    uac->ac_iface     = ac_iface;
    uac->as_in_iface  = as_in_iface;
    uac->as_out_iface = as_out_iface;
    uac->ep_in        = ep_in  & 0x0F;
    uac->ep_out       = ep_out & 0x0F;
    uac->ep_in_mps    = ep_in_mps;
    uac->ep_out_mps   = ep_out_mps;
}

void uac2_configure_endpoints(uint16_t *addr, void *ctx) {
    uac2_inst_t *uac = (uac2_inst_t *)ctx;
    if (uac == NULL) {
        return;
    }

    uac2_reset_state(uac);

    /* Открываем Isochronous IN, только если задан номер EP и ненулевой MPS */
    if (uac->ep_in != UAC2_EP_NONE && uac->ep_in_mps > 0) {
        uint8_t sz_in = uac2_mps_to_fifo_sz(uac->ep_in_mps);
        usb_ep_in_open(uac->ep_in, uac->ep_in_mps, *addr, sz_in, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_in_mps & 0x07FFU);
    }

    /* Открываем Isochronous OUT, только если задан номер EP и ненулевой MPS */
    if (uac->ep_out != UAC2_EP_NONE && uac->ep_out_mps > 0) {
        uint8_t sz_out = uac2_mps_to_fifo_sz(uac->ep_out_mps);
        usb_ep_out_open(uac->ep_out, uac->ep_out_mps, *addr, sz_out, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_out_mps & 0x07FFU);
    }
}

#endif /* WITHUAC2 */
