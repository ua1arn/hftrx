/*
 * musb_uac1.c
 * USB Audio Class 1.0 (UAC1) implementation with hardware DMAC transfers
 */

#include "hardware.h"
#if CPUSTYLE_ALLWINNER

#if WITHUSBUAC && !WITHUAC2
#include "formats.h"
#include "src/usb/usbch9.h"
#include "buffers.h"
#include "audio.h"

#include "musb_uac1.h"
#include "musb_uac1_topo.h"
#include <string.h>

#define UAC1_MAX_INSTANCES 2U
static uac1_inst_t g_uac1_instances[UAC1_MAX_INSTANCES];
static unsigned    g_uac1_inst_count = 0;

static uint8_t uac1_mps_to_fifo_sz(uint16_t mps) {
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

static bool uac1_owns_interface(const uac1_inst_t *uac, uint8_t iface_num) {
    if (iface_num == UAC1_IFACE_NONE) return false;
    if (iface_num == uac->ac_iface) return true;
    if (uac->as_in_iface != UAC1_IFACE_NONE && iface_num == uac->as_in_iface) return true;
    if (uac->as_out_iface != UAC1_IFACE_NONE && iface_num == uac->as_out_iface) return true;
    return false;
}

bool uac1_handle_class_request(const usb_setup_t *setup, void *ctx) {
    uac1_inst_t * const uac = (uac1_inst_t *)ctx;
    if (uac == NULL || setup == NULL) return false;

    const uint8_t recipient = setup->bmRequestType & 0x1F;
    if (recipient == 1) {
        const uint8_t ifc = (uint8_t)(setup->wIndex & 0xFF);
        if (!uac1_owns_interface(uac, ifc)) return false;
        return uac1_topology_class_request(uac, setup);
    }

    if (recipient == 2) {
        const uint8_t ep_num = (uint8_t)(setup->wIndex & 0x0F);
        const bool    is_in  = (setup->wIndex & 0x80U) != 0;
        if ((is_in && ep_num != uac->ep_in) || (!is_in && ep_num != uac->ep_out)) return false;
        return uac1_topology_class_request(uac, setup);
    }

    return false;
}

void uac1_set_interface(uac1_inst_t *uac, uint8_t iface_num, uint8_t alt_setting) {
    if (uac == NULL || iface_num == UAC1_IFACE_NONE) return;

    if (uac->as_in_iface != UAC1_IFACE_NONE && iface_num == uac->as_in_iface) {
        const bool active = (alt_setting > 0);
        uac->in_streaming = active;

        if (uac->ep_in != UAC1_EP_NONE && uac->dma_in_ctrl != NULL) {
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
    } else if (uac->as_out_iface != UAC1_IFACE_NONE && iface_num == uac->as_out_iface) {
        const bool active = (alt_setting > 0);
        uac->out_streaming = active;

        if (uac->ep_out != UAC1_EP_NONE && uac->dma_out_ctrl != NULL) {
            uac->dma_out_ctrl(uac->ep_out, active ? 1 : 0);
        }
#if WITHUSBUACOUT
        buffers_set_uacoutalt(alt_setting, uac->ep_out);
#endif
    }
}

void uac1_reset_state(void *ctx) {
    uac1_inst_t * const uac = (uac1_inst_t *)ctx;
    if (uac == NULL) return;

    if (uac->in_streaming) {
        if (uac->ep_in != UAC1_EP_NONE && uac->dma_in_ctrl != NULL) {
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
        if (uac->ep_out != UAC1_EP_NONE && uac->dma_out_ctrl != NULL) {
            uac->dma_out_ctrl(uac->ep_out, 0);
        }
#if WITHUSBUACOUT
        buffers_set_uacoutalt(0, uac->ep_out);
#endif
    }

    uac->in_streaming  = false;
    uac->out_streaming = false;
}

void uac1_init_instance(uac1_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uac1_get_samplerate_cb_t get_in_sr,  uac1_dma_ctrl_cb_t dma_in_ctrl,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                        uac1_get_samplerate_cb_t get_out_sr, uac1_dma_ctrl_cb_t dma_out_ctrl) {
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

void uac1_configure_endpoints(uint16_t *addr, void *ctx) {
    uac1_inst_t * const uac = (uac1_inst_t *)ctx;
    if (uac == NULL) return;

    uac1_reset_state(uac);

    if (uac->ep_in != UAC1_EP_NONE && uac->ep_in_mps > 0) {
        const uint8_t sz_in = uac1_mps_to_fifo_sz(uac->ep_in_mps);
        usb_ep_in_open_dma(uac->ep_in, uac->ep_in_mps, *addr, sz_in, true, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_in_mps & 0x07FFU, true);
    }

    if (uac->ep_out != UAC1_EP_NONE && uac->ep_out_mps > 0) {
        const uint8_t sz_out = uac1_mps_to_fifo_sz(uac->ep_out_mps);
        usb_ep_out_open_dma(uac->ep_out, uac->ep_out_mps, *addr, sz_out, true, true);
        *addr = musb_fifo_alloc_next(*addr, uac->ep_out_mps & 0x07FFU, true);
    }
}

static void uac1_set_interface_cb(uint8_t iface_num, uint8_t alt_setting, void *ctx) {
    uac1_set_interface((uac1_inst_t *)ctx, iface_num, alt_setting);
}

static const musb_func_vtable_t g_uac1_vtable = {
    .name                 = "UAC1",
    .configure_endpoints  = uac1_configure_endpoints,
    .handle_class_request = uac1_handle_class_request,
    .set_interface        = uac1_set_interface_cb,
    .reset                = uac1_reset_state,
};

void uac1_register(musb_dev_t *dev,
                   uint8_t ac_iface,
                   uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                   uac1_get_samplerate_cb_t get_in_sr,  uac1_dma_ctrl_cb_t dma_in_ctrl,
                   uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps,
                   uac1_get_samplerate_cb_t get_out_sr, uac1_dma_ctrl_cb_t dma_out_ctrl) {
    ASSERT(g_uac1_inst_count < UAC1_MAX_INSTANCES);
    uac1_inst_t * const uac = &g_uac1_instances[g_uac1_inst_count++];
    uac1_init_instance(uac,
                       ac_iface,
                       as_in_iface,  ep_in,  ep_in_mps,  get_in_sr,  dma_in_ctrl,
                       as_out_iface, ep_out, ep_out_mps, get_out_sr, dma_out_ctrl);
    musb_register_function(dev, &uac->node, &g_uac1_vtable, uac);
}
static uint32_t uac1_get_sr_audio48_in(void)
{
    return (uint32_t)dsp_get_samplerateuacin_audio48();
}

static uint32_t uac1_get_sr_audio48_out(void)
{
    return (uint32_t)dsp_get_samplerateuacout();
}

#if WITHUSBUACIN2
static uint32_t uac1_get_sr_rts_in(void)
{
    return (uint32_t)dsp_get_samplerateuacin_rts();
}
#endif

void uac1_register_all(musb_dev_t *dev)
{
    g_uac1_inst_count = 0;

    uac1_inst_t * const voice = &g_uac1_instances[g_uac1_inst_count++];
    uac1_init_instance(voice,
                       INTERFACE_AUDIO_CONTROL_MIKE,
                       INTERFACE_AUDIO_MIKE, USBD_EP_AUDIO_IN,  UACIN_AUDIO48_DATASIZE_DMAC,  uac1_get_sr_audio48_in,  DMAC_USB_TX_initialize_UACIN48,
                       INTERFACE_AUDIO_SPK,  USBD_EP_AUDIO_OUT, UACOUT_AUDIO48_DATASIZE_DMAC, uac1_get_sr_audio48_out, DMAC_USB_RX_initialize_UACOUT48);
    musb_register_function(dev, &voice->node, &g_uac1_vtable, voice);

#if WITHUSBUACIN2
    uac1_inst_t * const rts = &g_uac1_instances[g_uac1_inst_count++];
    uac1_init_instance(rts,
                       INTERFACE_AUDIO_CONTROL_RTS,
                       INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS96_DATASIZE_DMAC,
#if WITHRTS96
                       uac1_get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS96,
#elif WITHRTS192
                       uac1_get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS192,
#else
                       uac1_get_sr_rts_in, NULL,
#endif
                       UAC1_IFACE_NONE, UAC1_EP_NONE, 0, NULL, NULL);
    musb_register_function(dev, &rts->node, &g_uac1_vtable, rts);
#endif
}

#endif /* WITHUSBUAC && !WITHUAC2 */

#endif
