/*
 * musb_cdc.h
 * Модуль USB CDC-ACM для MUSB и интерфейсные функции CAT / UART
 */

#ifndef MUSB_CDC_H_
#define MUSB_CDC_H_

#include "musb_dev.h"
#include "usbd_def.h"
#include <stddef.h>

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
    unsigned          offset;
    uint8_t           ctrl_iface;
    uint8_t           data_iface;
    uint8_t           ep_out;
    uint8_t           ep_in;
    uint8_t           ep_int;
    uint16_t          data_mps;
    uint16_t          int_mps;

    cdc_line_coding_t line_coding;
    cdc_line_coding_t rx_line_coding_tmp;
    volatile uint8_t  ctrl_line_state;     // Bit 0: DTR, Bit 1: RTS
    volatile bool     port_open;

    volatile uint8_t  rx_enabled;          // Разрешение приёма символов (HARDWARE_CDC_ONRXCHAR)
    volatile uint8_t  tx_enabled;          // Разрешение передачи символов (HARDWARE_CDC_ONTXCHAR)

    uint8_t           rx_pkt_buf[VIRTUAL_COM_PORT_OUT_DATA_SIZE];
    uint8_t           tx_pkt_buf[VIRTUAL_COM_PORT_IN_DATA_SIZE];
    uint16_t          tx_level;

    uint8_t           serial_state_notif[10];
} cdc_acm_inst_t;

/* API для ядра musb_dev.c */
void cdc_init_instance(cdc_acm_inst_t *cdc, unsigned offset);
void cdc_configure_endpoints(uint16_t *addr, void *ctx);
bool cdc_handle_class_request(const usb_setup_t *setup, void *ctx);

/* Низкоуровневая отправка по экземпляру */
bool cdc_send_data(const void *data, uint32_t len, usb_bulk_tx_cb_t cb, void *ctx);
bool cdc_send_serial_state(uint16_t serial_state_bitmap, void *ctx);

/* Прикладной интерфейс проекта (CAT / виртуальные COM-порты) */
uint_fast8_t usbd_cdc1_getrts(void);
uint_fast8_t usbd_cdc1_getdtr(void);
uint_fast8_t usbd_cdc2_getrts(void);
uint_fast8_t usbd_cdc2_getdtr(void);

void         usbd_cdc_send(const void *buff, size_t length);
uint_fast8_t usbd_cdc_ready(void);
void         usbd_cdc_enabletx(uint_fast8_t state);
void         usbd_cdc_enablerx(uint_fast8_t state);
void         usbd_cdc_tx(void *ctx, uint_fast8_t c);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_CDC_H_ */
