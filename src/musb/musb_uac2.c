/*
 * musb_uac2.c
 * USB Audio Class 2.0 (UAC2) implementation with hardware DMAC transfers
 */

#include "hardware.h"
#if CPUSTYLE_ALLWINNER

#if WITHUSBUAC && WITHUAC2
#include "formats.h"
#include "src/usb/usbch9.h"
#include "buffers.h"
#include "audio.h"

#include "musb_uac2.h"
#include "musb_uac2_topo.h"
#include <string.h>

#define UAC2_MAX_INSTANCES 2U
static uac2_inst_t g_uac2_instances[UAC2_MAX_INSTANCES];
static unsigned    g_uac2_inst_count = 0;

static uint8_t uac2_mps_to_fifo_sz(uint16_t mps) {
    const uint16_t raw = mps & 0x07FFU;
    if (raw <= 8)   return FIFO_SZ_8;
    if (raw <= 16)  return FIFO_SZ_16;
    if (raw <= 32)  return FIFO_SZ_32;
    if (raw <= 64)  return FIFO_SZ_64;
    if (raw <= 128) return FIFO_SZ_128;
    if (raw <= 256) return FIFO_SZ_256;
    if (raw <= 512) return FIFO_SZ_512;
    return FIFO_SZ_1024;
}

static bool uac2_owns_interface(const uac2_inst_t *uac, uint8_t iface_num) {
    if (iface_num == UAC2_IFACE_NONE) return false;
    if (iface_num == uac->ac_iface) return true;
    if (uac->as_in_iface != UAC2_IFACE_NONE && iface_num == uac->as_in_iface) return true;
    if (uac->as_out_iface != UAC2_IFACE_NONE && iface_num == uac->as_out_iface) return true;
    return false;
}

bool uac2_handle_class_request(const usb_setup_t *setup, void *ctx) {
    uac2_inst_t * const uac = (uac2_inst_t *)ctx;
    if (uac == NULL || setup == NULL) return false;

    const uint8_t ifc = (uint8_t)(setup->wIndex & 0xFF);
    if (!uac2_owns_interface(uac, ifc)) return false;

    return uac2_topology_class_request(uac, setup);
}

void uac2_set_interface(uac2_inst_t *uac, uint8_t iface_num, uint8_t alt_setting) {
    if (uac == NULL || iface_num == UAC2_IFACE_NONE) return;

    if (uac->as_in_iface != UAC2_IFACE_NONE && iface_num == uac->as_in_iface) {
        const bool active = (alt_setting > 0);
        uac->in_streaming = active;

        if (uac->ep_in != UAC2_EP_NONE && uac->dma_in_ctrl != NULL) {
            uac->dma_in_ctrl(uac->ep_in, active ? 1 : 0);
        }
#if (WITHRTS96 || WITHRTS192) && WITHUSBUACIN2
        if (iface_num == INTERFACE_AUDIO_RTS) {
            buffers_set_uacinrtsalt(alt_setting, uac->ep_in);
        } else
#endif
        {
#if WITHUSBUACIN
            buffers_set_uacinalt(alt_setting, uac->ep_in);
#endif
        }
    } else if (uac->as_out_iface != UAC2_IFACE_NONE && iface_num == uac->as_out_iface) {
        const bool active = (alt_setting > 0);
        uac->out_streaming = active;

        if (uac->ep_out != UAC2_EP_NONE && uac->dma_out_ctrl != NULL) {
            uac->dma_out_ctrl(uac->ep_out, active ? 1 : 0);
        }
#if WITHUSBUACOUT
        buffers_set_uacoutalt(alt_setting, uac->ep_out);
#endif
    }
}

void uac2_reset_state(void *ctx) {
    uac2_inst_t * const uac = (uac2_inst_t *)ctx;
    if (uac == NULL) return;

    if (uac->in_streaming) {
        if (uac->ep_in != UAC2_EP_NONE && uac->dma_in_ctrl != NULL) {
            uac->dma_in_ctrl(uac->ep_in, 0);
        }
#if (WITHRTS96 || WITHRTS192) && WITHUSBUACIN2
        if (uac->as_in_iface == INTERFACE_AUDIO_RTS) {
            buffers_set_uacinrtsalt(0, uac->ep_in);
        } else
#endif
        {
#if WITHUSBUACIN
            buffers_set_uacinalt(0, uac->ep_in);
#endif
        }
    }

    if (uac->out_streaming) {
        if (uac->ep_out != UAC2_EP_NONE && uac->dma_out_ctrl != NULL) {
            uac->dma_out_ctrl(uac->ep_out, 0);
        }
#if WITHUSBUACOUT
        buffers_set_uacoutalt(0, uac->ep_out);
#endif
    }

    uac->in_streaming  = false;
    uac->out_streaming = false;
}

void uac2_init_instance(uac2_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uac2_get_samplerate_cb_t get_in_sr,  uac2_dma_ctrl_cb_t dma_in_ctrl,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                        uac2_get_samplerate_cb_t get_out_sr, uac2_dma_ctrl_cb_t dma_out_ctrl) {
    memset(uac, 0, sizeof(*uac));
    uac->ac_iface           = ac_iface;
    uac->as_in_iface        = as_in_iface;
    uac->as_out_iface       = as_out_iface;
    uac->ep_in              = ep_in  & 0x0F;
    uac->ep_out             = ep_out & 0x0F;
    uac->ep_in_mps          = ep_in_mps;
    uac->ep_out_mps         = ep_out_mps;
    uac->get_in_samplerate  = get_in_sr;
    uac->get_out_samplerate = get_out_sr;
    uac->dma_in_ctrl        = dma_in_ctrl;
    uac->dma_out_ctrl       = dma_out_ctrl;
}

void uac2_configure_endpoints(uint16_t *addr, void *ctx) {
    uac2_inst_t * const uac = (uac2_inst_t *)ctx;
    if (uac == NULL) return;

    uac2_reset_state(uac);

    if (uac->ep_in != UAC2_EP_NONE && uac->ep_in_mps > 0) {
        const uint8_t sz_in = uac2_mps_to_fifo_sz(uac->ep_in_mps);
        usb_ep_in_open_dma(uac->ep_in, uac->ep_in_mps, *addr, sz_in, true, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_in_mps & 0x07FFU, true);
    }

    if (uac->ep_out != UAC2_EP_NONE && uac->ep_out_mps > 0) {
        const uint8_t sz_out = uac2_mps_to_fifo_sz(uac->ep_out_mps);
        usb_ep_out_open_dma(uac->ep_out, uac->ep_out_mps, *addr, sz_out, true, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_out_mps & 0x07FFU, true);
    }
}

static void uac2_set_interface_cb(uint8_t iface_num, uint8_t alt_setting, void *ctx) {
    uac2_set_interface((uac2_inst_t *)ctx, iface_num, alt_setting);
}

static const musb_func_vtable_t g_uac2_vtable = {
    .name                 = "UAC2",
    .configure_endpoints  = uac2_configure_endpoints,
    .handle_class_request = uac2_handle_class_request,
    .set_interface        = uac2_set_interface_cb,
    .reset                = uac2_reset_state,
};

void uac2_register(musb_dev_t *dev,
                   uint8_t ac_iface,
                   uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                   uac2_get_samplerate_cb_t get_in_sr,  uac2_dma_ctrl_cb_t dma_in_ctrl,
                   uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                   uac2_get_samplerate_cb_t get_out_sr, uac2_dma_ctrl_cb_t dma_out_ctrl) {
    ASSERT(g_uac2_inst_count < UAC2_MAX_INSTANCES);
    uac2_inst_t * const uac = &g_uac2_instances[g_uac2_inst_count++];
    uac2_init_instance(uac,
                       ac_iface,
                       as_in_iface,  ep_in,  ep_in_mps,  get_in_sr,  dma_in_ctrl,
                       as_out_iface, ep_out, ep_out_mps, get_out_sr, dma_out_ctrl);
    musb_register_function(dev, &uac->node, &g_uac2_vtable, uac);
}
static uint32_t uac2_get_sr_audio48_in(void)
{
    return (uint32_t)dsp_get_samplerateuacin_audio48();
}

static uint32_t uac2_get_sr_audio48_out(void)
{
    return (uint32_t)dsp_get_samplerateuacout();
}

#if WITHUSBUACIN2
static uint32_t uac2_get_sr_rts_in(void)
{
    return (uint32_t)dsp_get_samplerateuacin_rts();
}
#endif

void uac2_register_all(musb_dev_t *dev)
{
    g_uac2_inst_count = 0;

    uac2_inst_t * const voice = &g_uac2_instances[g_uac2_inst_count++];
    uac2_init_instance(voice,
                       INTERFACE_AUDIO_CONTROL_MIKE,
                       INTERFACE_AUDIO_MIKE, USBD_EP_AUDIO_IN,  UACIN_AUDIO48_DATASIZE_DMAC,  uac2_get_sr_audio48_in,  DMAC_USB_TX_initialize_UACIN48,
                       INTERFACE_AUDIO_SPK,  USBD_EP_AUDIO_OUT, UACOUT_AUDIO48_DATASIZE_DMAC, uac2_get_sr_audio48_out, DMAC_USB_RX_initialize_UACOUT48);
    musb_register_function(dev, &voice->node, &g_uac2_vtable, voice);

#if WITHUSBUACIN2
    uac2_inst_t * const rts = &g_uac2_instances[g_uac2_inst_count++];
    uac2_init_instance(rts,
                       INTERFACE_AUDIO_CONTROL_RTS,
                       INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS96_DATASIZE_DMAC,
#if WITHRTS96
                       uac2_get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS96,
#elif WITHRTS192
                       uac2_get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS192,
#else
                       uac2_get_sr_rts_in, NULL,
#endif
                       UAC2_IFACE_NONE, UAC2_EP_NONE, 0, NULL, NULL);
    musb_register_function(dev, &rts->node, &g_uac2_vtable, rts);
#endif
}

#endif /* WITHUSBUAC && WITHUAC2 */

#endif
