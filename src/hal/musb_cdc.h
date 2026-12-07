/*
 * musb_cdc.h
 * Модуль USB CDC-ACM для MUSB (поддержка нескольких экземпляров)
 */

#ifndef MUSB_CDC_H_
#define MUSB_CDC_H_

#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct __attribute__((packed)) {
    uint32_t dwDTERate;
    uint8_t  bCharFormat;
    uint8_t  bParityType;
    uint8_t  bDataBits;
} cdc_line_coding_t;

typedef struct {
    uint8_t           ctrl_iface;
    uint8_t           data_iface;
    uint8_t           ep_out;
    uint8_t           ep_in;
    uint8_t           ep_int;
    uint16_t          data_mps;
    uint16_t          int_mps;
    cdc_line_coding_t line_coding;
    cdc_line_coding_t rx_line_coding_tmp;
    uint8_t           ctrl_line_state;
    bool              port_open;
    uint8_t           rx_pkt_buf[64];
    uint8_t           echo_buf[64];
    uint8_t           serial_state_notif[10];
} cdc_acm_inst_t;

void cdc_init_instance(cdc_acm_inst_t *cdc, unsigned offset);
void cdc_configure_endpoints(uint16_t *addr, void *ctx);
bool cdc_handle_class_request(const usb_setup_t *setup, void *ctx);

bool cdc_send_data(const void *data, uint32_t len, usb_bulk_tx_cb_t cb, void *ctx);
bool cdc_send_serial_state(uint16_t serial_state_bitmap, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_CDC_H_ */
