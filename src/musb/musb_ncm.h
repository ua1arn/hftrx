/*
 * musb_ncm.h
 * USB CDC-NCM (Network Control Model) module for MUSB
 */

#ifndef MUSB_NCM_H_
#define MUSB_NCM_H_

#include "musb_dev.h"
#include "usbd_def.h"
#include "hardware.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUSB_NCM_IN_NTB_MAX_SIZE    2048U
#define MUSB_NCM_OUT_NTB_MAX_SIZE   2048U
#define MUSB_NCM_EP0_BUF_SIZE       32U

typedef void (*cdcncm_rxproc_t)(const uint8_t *data, int size);

typedef struct __attribute__((packed)) {
    uint16_t wLength;
    uint16_t bmNtbFormatsSupported;
    uint32_t dwNtbInMaxSize;
    uint16_t wNdbInDivisor;
    uint16_t wNdbInPayloadRemainder;
    uint16_t wNdbInAlignment;
    uint16_t wReserved;
    uint32_t dwNtbOutMaxSize;
    uint16_t wNdbOutDivisor;
    uint16_t wNdbOutPayloadRemainder;
    uint16_t wNdbOutAlignment;
    uint16_t wNtbOutMaxDatagrams;
} ncm_ntb_params_t;

typedef struct {
    musb_func_node_t node;
    __ALIGNED(DCACHEROWSIZE) uint8_t rx_buffer[MUSB_NCM_OUT_NTB_MAX_SIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t tx_buffer[MUSB_NCM_IN_NTB_MAX_SIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t ep0_buf[MUSB_NCM_EP0_BUF_SIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t notify_buf[16];

    ncm_ntb_params_t ntb_params;

    uint8_t          ctrl_iface;
    uint8_t          data_iface;
    uint8_t          ep_in;
    uint8_t          ep_out;
    uint8_t          ep_notify;

    uint16_t         tx_seq_num;
    uint32_t         max_in_ntb_size;
    uint16_t         max_datagram_size;
    uint16_t         packet_filter;
    uint8_t          data_alt_setting;
    uint8_t          notify_step;
    volatile bool    can_xmit;
    volatile bool    endpoints_ready;

    cdcncm_rxproc_t  rx_proc;
} ncm_inst_t;

void ncm_register(musb_dev_t *dev, uint8_t ctrl_iface, uint8_t data_iface,
                  uint8_t ep_in, uint8_t ep_out, uint8_t ep_notify);

/* Core API for musb_dev.c */
void ncm_init_instance(ncm_inst_t *ncm, uint8_t ctrl_iface, uint8_t data_iface,
                       uint8_t ep_in, uint8_t ep_out, uint8_t ep_notify);
void ncm_configure_endpoints(uint16_t *addr, void *ctx);
void ncm_set_interface(ncm_inst_t *ncm, uint8_t iface_num, uint8_t alt_setting);
void ncm_reset_state(void *ctx);
bool ncm_handle_class_request(const usb_setup_t *setup, void *ctx);

/* Network interface API (LwIP / NIC bridge) */
struct netif;
void nic_initialize(struct netif *netif);
int  nic_can_send(void);
void nic_send(const uint8_t *data, int size);
extern void nic_on_packet(const uint8_t *data, int size);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_NCM_H_ */

