/*
 * musb_uac1_topo.c
 * Обработчики запросов к узлам топологии (Feature Unit, Selector Unit)
 * и управления частотой конечных точек (SAMPLING_FREQ_CONTROL) для UAC 1.0.
 */

#include "hardware.h"
#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && ! (WITHTINYUSB && CFG_TUD_ENABLED)
#include "audio.h"
#include "formats.h"
#include "usbd_def.h"
#include "src/usb/usb200.h"
#include "src/usb/usbch9.h"

#include "musb_uac1_topo.h"
#include <string.h>

#if WITHUSBUAC && !WITHUAC2

#define VOLMAX      100
#define VOLMIN      0
#define VOLGRAN     1

enum {
    VolMin       = VOLMIN,
    VolMax       = VOLMAX,
    VolResoluion = VOLGRAN,
    VolCurr      = VOLMAX
};

/* UAC1: Запросы к Feature Unit (Mute / Volume) */
static unsigned USBD_UAC1_FeatureUnit_req(uac1_inst_t *uac, const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    (void)uac;
    (void)count;
    const uint_fast8_t CS = HI_BYTE(req->wValue);

    if (CS == AUDIO_MUTE_CONTROL) {
        if (req->bRequest == AUDIO_REQUEST_GET_CUR) {
            return ulmin16(USBD_poke_u8(buff, 0), req->wLength);
        }
        /* AUDIO_REQUEST_SET_CUR: принимаем значение Mute */
        return 0;
    }

    if (CS == AUDIO_VOLUME_CONTROL) {
        switch (req->bRequest) {
            case AUDIO_REQUEST_GET_CUR:
                return ulmin16(USBD_poke_u16(buff, VolCurr), req->wLength);

            case AUDIO_REQUEST_SET_CUR:
                return 0;

            case AUDIO_REQUEST_GET_MIN:
                return ulmin16(USBD_poke_u16(buff, VolMin), req->wLength);

            case AUDIO_REQUEST_GET_MAX:
                return ulmin16(USBD_poke_u16(buff, VolMax), req->wLength);

            case AUDIO_REQUEST_GET_RES:
                return ulmin16(USBD_poke_u16(buff, VolResoluion), req->wLength);

            default:
                return 0;
        }
    }

    return 0;
}

/* UAC1: Запросы к Selector Unit */
static unsigned USBD_UAC1_Selector_req(uac1_inst_t *uac, const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    (void)uac;
    (void)count;
    switch (req->bRequest) {
        case AUDIO_REQUEST_SET_CUR:
            return 0;

        case AUDIO_REQUEST_GET_CUR:
        case AUDIO_REQUEST_GET_MIN:
        case AUDIO_REQUEST_GET_RES:
            return ulmin16(USBD_poke_u8(buff, 1), req->wLength);

        case AUDIO_REQUEST_GET_MAX:
            return ulmin16(USBD_poke_u8(buff, TERMINAL_ID_SELECTOR_6_INPUTS), req->wLength);

        default:
            return 0;
    }
}

/* UAC1: Запросы к конечной точке (SAMPLING_FREQ_CONTROL, 3 байта) */
static unsigned USBD_UAC1_Endpoint_req(uac1_inst_t *uac, const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    (void)count;
    const uint_fast8_t cs    = HI_BYTE(req->wValue);
    const bool         is_in = (req->wIndex & 0x80U) != 0;

    if (cs != 0x01U) { /* SAMPLING_FREQ_CONTROL == 0x01 */
        return 0;
    }

    if (req->bmRequestType & USB_REQ_TYPE_DIR) {
        uac1_get_samplerate_cb_t sr_cb = is_in ? uac->get_in_samplerate : uac->get_out_samplerate;
        uint32_t freq = (sr_cb != NULL) ? sr_cb() : 48000U;
        return ulmin16(USBD_poke_u24(buff, freq), req->wLength);
    }

    return 0;
}

/* Маршрутизация запросов UAC1 по получателю (Interface / Endpoint) и terminalID */
static unsigned uac1_dispatch_request(uac1_inst_t *uac, const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    const uint8_t recipient = req->bmRequestType & 0x1F;

    /* 1. Запрос к конечной точке (bmRequestType = 0x22 / 0xA2) */
    if (recipient == 2) {
        return USBD_UAC1_Endpoint_req(uac, req, buff, count);
    }

    /* 2. Запрос к узлу топологии внутри Audio Control Interface (recipient == 1) */
    const uint_fast8_t terminalID = HI_BYTE(req->wIndex);

    switch (terminalID) {
        case UACTEix(TERMINAL_ID_FU1a_IN, UACOFFS_IN48):
        case UACTEix(TERMINAL_ID_FU1a_IN, UACOFFS_OUT48):
        case UACTEix(TERMINAL_ID_FU1a_IN, UACOFFS_IN48_OUT48):
        case UACTEix(TERMINAL_ID_FU1a_IN, UACOFFS_IN48_INRTS):
        case UACTEix(TERMINAL_ID_FU1a_IN, UACOFFS_INRTS):
        case UACTEix(TERMINAL_ID_FU1a_OUT, UACOFFS_IN48):
        case UACTEix(TERMINAL_ID_FU1a_OUT, UACOFFS_OUT48):
        case UACTEix(TERMINAL_ID_FU1a_OUT, UACOFFS_IN48_OUT48):
        case UACTEix(TERMINAL_ID_FU1a_OUT, UACOFFS_IN48_INRTS):
        case UACTEix(TERMINAL_ID_FU1a_OUT, UACOFFS_INRTS):
            return USBD_UAC1_FeatureUnit_req(uac, req, buff, count);

        case TERMINAL_ID_SELECTOR_6:
            return USBD_UAC1_Selector_req(uac, req, buff, count);

        default:
            PRINTF(PSTR("USBD_UAC1_Setup: unhandled terminalID=%02X, ifc=%02X, bReq=%02X\n"),
                   terminalID, LO_BYTE(req->wIndex), req->bRequest);
            return 0;
    }
}

static void uac1_ep0_out_done_cb(uint8_t *buf, uint16_t len, void *ctx) {
    uac1_inst_t *uac = (uac1_inst_t *)ctx;
    if (uac == NULL) {
        return;
    }
    uac1_dispatch_request(uac, &uac->pending_out_setup, buf, len);
}

bool uac1_topology_class_request(uac1_inst_t *uac, const usb_setup_t *setup) {
    if (uac == NULL || setup == NULL) {
        return false;
    }

    if (setup->bmRequestType & USB_REQ_TYPE_DIR) {
        /* Device-to-Host (GET_CUR / GET_MIN / GET_MAX / GET_RES) */
        unsigned len = uac1_dispatch_request(uac, setup, uac->ep0_buf, sizeof(uac->ep0_buf));
        if (len == 0 || setup->wLength == 0) {
            return false;
        }
        return ep0_start_tx(setup, uac->ep0_buf, ulmin16((uint16_t)len, setup->wLength));
    } else {
        /* Host-to-Device (SET_CUR) */
        if (setup->wLength == 0) {
            uac1_dispatch_request(uac, setup, uac->ep0_buf, 0);
            return true;
        }
        uac->pending_out_setup = *setup;
        return ep0_start_rx(setup, uac->ep0_buf, sizeof(uac->ep0_buf), uac1_ep0_out_done_cb, uac);
    }
}

#endif /* WITHUSBUAC && !WITHUAC2 */
#endif
