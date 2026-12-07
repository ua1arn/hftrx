/*
 * musb_cdc.c
 * Реализация USB CDC-ACM с контекстом cdc_acm_inst_t
 */

#include "hardware.h"
#include "usbd_def.h"
#include "musb_cdc.h"
#include "buffers.h"
#include "src/usb/usbch9.h"
#include <string.h>

#if WITHUSBCDCACM

#define CDC_SET_LINE_CODING         0x20U
#define CDC_GET_LINE_CODING         0x21U
#define CDC_SET_CONTROL_LINE_STATE  0x22U
#define CDC_SEND_BREAK              0x23U

extern void on_cdc_data_received(const uint8_t *data, uint32_t len, void *ctx);

static void on_cdc_line_coding_received(uint8_t *buf, uint16_t len, void *ctx) {
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (cdc != NULL && len == sizeof(cdc_line_coding_t)) {
        memcpy(&cdc->line_coding, buf, sizeof(cdc_line_coding_t));
    }
}

bool cdc_handle_class_request(const usb_setup_t *setup, void *ctx) {
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (cdc == NULL) return false;

    const uint8_t ifc = (uint8_t)(setup->wIndex & 0xFF);
    if (ifc != cdc->ctrl_iface && ifc != cdc->data_iface) {
        return false;
    }

    switch (setup->bRequest) {
        case CDC_SET_LINE_CODING:
            return ep0_start_rx(setup, &cdc->rx_line_coding_tmp, sizeof(cdc->rx_line_coding_tmp), on_cdc_line_coding_received, cdc);

        case CDC_GET_LINE_CODING:
            return ep0_start_tx(setup, &cdc->line_coding, sizeof(cdc->line_coding));

        case CDC_SET_CONTROL_LINE_STATE:
            cdc->ctrl_line_state = (uint8_t)(setup->wValue & 0xFF);
            cdc->port_open       = (cdc->ctrl_line_state & 0x01) != 0;
            return true;

        case CDC_SEND_BREAK:
            return true;

        default:
            return false;
    }
}

static void cdc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx) {
    (void)ep_num;
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (cdc == NULL) return;

    if (recv_len > 0) {
        on_cdc_data_received(buf, recv_len, cdc);
    }
    usb_bulk_receive(cdc->ep_out, cdc->rx_pkt_buf, sizeof(cdc->rx_pkt_buf), cdc_ep_out_cb, cdc);
}

void cdc_init_instance(cdc_acm_inst_t *cdc, unsigned offset) {
    memset(cdc, 0, sizeof(*cdc));
    cdc->ctrl_iface = USBD_CDCACM_IFC(INTERFACE_CDC_CONTROL, offset);
    cdc->data_iface = USBD_CDCACM_IFC(INTERFACE_CDC_DATA, offset);
    cdc->ep_out     = USBD_CDCACM_OUT_EP(USBD_EP_CDCACM_OUT, offset) & 0x0F;
    cdc->ep_in      = USBD_CDCACM_IN_EP(USBD_EP_CDCACM_IN, offset) & 0x0F;
    cdc->ep_int     = USBD_CDCACM_NOTIFY_EP(USBD_EP_CDCACM_NOTIFY, offset) & 0x0F;
    cdc->data_mps   = VIRTUAL_COM_PORT_IN_DATA_SIZE;
    cdc->int_mps    = VIRTUAL_COM_PORT_NOTIFY_SIZE;

    cdc->line_coding.dwDTERate   = 115200;
    cdc->line_coding.bCharFormat = 0;
    cdc->line_coding.bParityType = 0;
    cdc->line_coding.bDataBits   = 8;

    cdc->serial_state_notif[0] = 0xA1;
    cdc->serial_state_notif[1] = 0x20;
    cdc->serial_state_notif[4] = cdc->ctrl_iface;
    cdc->serial_state_notif[6] = 0x02;
}

void cdc_configure_endpoints(uint16_t *addr, void *ctx) {
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (cdc == NULL) return;

    const uint8_t data_sz = (cdc->data_mps == 512) ? FIFO_SZ_512 : FIFO_SZ_64;

    usb_ep_out_open(cdc->ep_out, VIRTUAL_COM_PORT_OUT_DATA_SIZE, *addr, data_sz, false);
    *addr = musb_fifo_alloc_next(*addr, VIRTUAL_COM_PORT_OUT_DATA_SIZE, false);

    usb_ep_in_open(cdc->ep_in, cdc->data_mps, *addr, data_sz, false);
    *addr = musb_fifo_alloc_next(*addr, cdc->data_mps, false);

    usb_ep_in_open(cdc->ep_int, cdc->int_mps, *addr, FIFO_SZ_16, false);
    *addr = musb_fifo_alloc_next(*addr, cdc->int_mps, false);

    usb_bulk_receive(cdc->ep_out, cdc->rx_pkt_buf, sizeof(cdc->rx_pkt_buf), cdc_ep_out_cb, cdc);
}

bool cdc_send_data(const void *data, uint32_t len, usb_bulk_tx_cb_t cb, void *ctx) {
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (musb_get_current_config() == 0 || cdc == NULL) {
        return false;
    }
    return usb_bulk_transmit(cdc->ep_in, data, len, true, cb, cdc);
}

bool cdc_send_serial_state(uint16_t serial_state_bitmap, void *ctx) {
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (musb_get_current_config() == 0 || cdc == NULL) {
        return false;
    }
    cdc->serial_state_notif[8] = (uint8_t)(serial_state_bitmap & 0xFF);
    cdc->serial_state_notif[9] = (uint8_t)(serial_state_bitmap >> 8);
    return usb_ep_send_packet(cdc->ep_int, cdc->serial_state_notif, sizeof(cdc->serial_state_notif));
}

void on_cdc_data_received(const uint8_t *data, uint32_t len, void *ctx) {
    cdc_acm_inst_t *cdc = (cdc_acm_inst_t *)ctx;
    if (cdc == NULL) return;

    if (!usb_bulk_tx_busy(cdc->ep_in) && len <= sizeof(cdc->echo_buf)) {
        memcpy(cdc->echo_buf, data, len);
        cdc_send_data(cdc->echo_buf, len, NULL, cdc);
    }
}

#endif /* WITHUSBCDCACM */
