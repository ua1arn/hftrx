/*
 * musb_uac2.h
 * Модуль USB Audio Class 2.0 (UAC2) для MUSB с передачей аудиопотока через внешний DMAC
 */

#ifndef MUSB_UAC2_H_
#define MUSB_UAC2_H_

#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UAC2_EP0_BUF_SIZE       64U
#define UAC2_IFACE_NONE         0xFFU
#define UAC2_EP_NONE            0x00U

typedef uint32_t (*uac2_get_samplerate_cb_t)(void);
typedef void     (*uac2_dma_ctrl_cb_t)(uint_fast8_t ep_no, int start);

typedef struct uac2_inst {
    /* Номера интерфейсов */
    uint8_t                  ac_iface;
    uint8_t                  as_in_iface;
    uint8_t                  as_out_iface;

    /* Параметры конечных точек */
    uint8_t                  ep_in;
    uint8_t                  ep_out;
    uint16_t                 ep_in_mps;
    uint16_t                 ep_out_mps;

    /* Коллбэки частоты дискретизации и управления каналами DMAC */
    uac2_get_samplerate_cb_t get_in_samplerate;
    uac2_get_samplerate_cb_t get_out_samplerate;
    uac2_dma_ctrl_cb_t       dma_in_ctrl;
    uac2_dma_ctrl_cb_t       dma_out_ctrl;

    /* Состояние потоков */
    bool                     in_streaming;
    bool                     out_streaming;

    /* Контекст и буфер для Class-запросов топологии на EP0 */
    usb_setup_t              pending_out_setup;
    uint8_t                  ep0_buf[UAC2_EP0_BUF_SIZE];
} uac2_inst_t;

void uac2_init_instance(uac2_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uac2_get_samplerate_cb_t get_in_sr,  uac2_dma_ctrl_cb_t dma_in_ctrl,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                        uac2_get_samplerate_cb_t get_out_sr, uac2_dma_ctrl_cb_t dma_out_ctrl);

void uac2_configure_endpoints(uint16_t *addr, void *ctx);
void uac2_set_interface(uac2_inst_t *uac, uint8_t iface_num, uint8_t alt_setting);
void uac2_reset_state(uac2_inst_t *uac);
bool uac2_handle_class_request(const usb_setup_t *setup, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC2_H_ */
