/*
 * musb_uac1.h
 * USB Audio Class 1.0 (UAC1) module for MUSB with external DMAC streaming
 */

#ifndef MUSB_UAC1_H_
#define MUSB_UAC1_H_

#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UAC1_EP0_BUF_SIZE       64U
#define UAC1_IFACE_NONE         0xFFU
#define UAC1_EP_NONE            0x00U

typedef uint32_t (*uac1_get_samplerate_cb_t)(void);
typedef void     (*uac1_dma_ctrl_cb_t)(uint_fast8_t ep_no, int start);

typedef struct uac1_inst {
    musb_func_node_t         node;

    /* Interface numbers */
    uint8_t                  ac_iface;
    uint8_t                  as_in_iface;
    uint8_t                  as_out_iface;

    /* Endpoint parameters */
    uint8_t                  ep_in;
    uint8_t                  ep_out;
    uint16_t                 ep_in_mps;
    uint16_t                 ep_out_mps;

    /* Sample rate and DMAC channel control callbacks */
    uac1_get_samplerate_cb_t get_in_samplerate;
    uac1_get_samplerate_cb_t get_out_samplerate;
    uac1_dma_ctrl_cb_t       dma_in_ctrl;
    uac1_dma_ctrl_cb_t       dma_out_ctrl;

    /* Streaming states */
    bool                     in_streaming;
    bool                     out_streaming;

    /* Context and buffer for EP0 topology and sampling frequency requests */
    usb_setup_t              pending_out_setup;
    uint8_t                  ep0_buf[UAC1_EP0_BUF_SIZE];
} uac1_inst_t;

void uac1_register(musb_dev_t *dev,
                   uint8_t ac_iface,
                   uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                   uac1_get_samplerate_cb_t get_in_sr,  uac1_dma_ctrl_cb_t dma_in_ctrl,
                   uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                   uac1_get_samplerate_cb_t get_out_sr, uac1_dma_ctrl_cb_t dma_out_ctrl);

void uac1_init_instance(uac1_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uac1_get_samplerate_cb_t get_in_sr,  uac1_dma_ctrl_cb_t dma_in_ctrl,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                        uac1_get_samplerate_cb_t get_out_sr, uac1_dma_ctrl_cb_t dma_out_ctrl);

void uac1_configure_endpoints(uint16_t *addr, void *ctx);
void uac1_set_interface(uac1_inst_t *uac, uint8_t iface_num, uint8_t alt_setting);
void uac1_reset_state(void *ctx);
bool uac1_handle_class_request(const usb_setup_t *setup, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC1_H_ */

