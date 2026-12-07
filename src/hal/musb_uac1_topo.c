/*
 * musb_uac1_topo.c
 * Обработчики запросов к узлам топологии USB Audio Class 1.0 (UAC1):
 * Feature Unit, Selector Unit.
 */

#include "hardware.h"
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

static uint8_t uac1_ep0_buf[64];

/* UAC1: Выполнение запроса к FeatureUnit UAC1 */
static unsigned USBD_UAC1_FeatureUnit_req(const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    (void)count;
    const uint_fast8_t interfacev = LO_BYTE(req->wIndex);
    const uint_fast8_t terminalID = HI_BYTE(req->wIndex);
    const uint_fast8_t CS         = HI_BYTE(req->wValue);
    const uint_fast8_t CN         = LO_BYTE(req->wValue);
    const uint_fast8_t val8       = (req->wLength == 1) ? buff[0] : UINT8_MAX;
    (void)CN;

    if (CS == AUDIO_MUTE_CONTROL) {
        if (req->bRequest == AUDIO_REQUEST_GET_CUR) {
            return ulmin16(USBD_poke_u8(buff, 0), req->wLength);
        }
        return 0;
    } else if (CS == AUDIO_VOLUME_CONTROL) {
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
                TP();
                return 0;
        }
    } else {
        PRINTF(PSTR("X USBD_UAC1_FeatureUnit_req: interfacev=%u, terminal=%u, CS=%d, CN=%d, value=%d\n"),
               interfacev, terminalID, CS, CN, val8);
        TP();
    }
    return 0;
}

/* UAC1: Выполнение запроса к Selector UAC1 */
static unsigned USBD_UAC1_Selector_req(const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    (void)count;
    switch (req->bRequest) {
        default:
            TP();
            return 0;

        case AUDIO_REQUEST_SET_CUR:
            return 0;

        case AUDIO_REQUEST_GET_CUR:
            return ulmin16(USBD_poke_u8(buff, 1), req->wLength);

        case AUDIO_REQUEST_GET_MIN:
            return ulmin16(USBD_poke_u8(buff, 1), req->wLength);

        case AUDIO_REQUEST_GET_MAX:
            return ulmin16(USBD_poke_u8(buff, TERMINAL_ID_SELECTOR_6_INPUTS), req->wLength);

        case AUDIO_REQUEST_GET_RES:
            return ulmin16(USBD_poke_u8(buff, 1), req->wLength);
    }
}

/* Внутренняя маршрутизация по terminalID для UAC1 */
static unsigned uac1_dispatch_terminal(const usb_setup_t *req, uint8_t *buff, uint32_t count) {
    const uint_fast8_t interfacev = LO_BYTE(req->wIndex);
    const uint_fast8_t terminalID = HI_BYTE(req->wIndex);

    switch (terminalID) {
        default:
            TP();
            PRINTF(PSTR("USBD_UAC1_Setup: default: terminalID=%02X: interfacev=%02X\n"), terminalID, interfacev);
            return 0;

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
            return USBD_UAC1_FeatureUnit_req(req, buff, count);

        case TERMINAL_ID_SELECTOR_6:
            return USBD_UAC1_Selector_req(req, buff, count);
    }
}

static usb_setup_t uac1_pending_out_setup;

static void uac1_ep0_out_done_cb(uint8_t *buf, uint16_t len, void *ctx) {
    (void)ctx;
    uac1_dispatch_terminal(&uac1_pending_out_setup, buf, len);
}

bool uac1_topology_class_request(const usb_setup_t *setup) {
    const uint8_t ifc = LO_BYTE(setup->wIndex);
    bool is_uac1_ctrl = false;

#if WITHUSBUACIN
    if (ifc == INTERFACE_AUDIO_CONTROL_MIKE) is_uac1_ctrl = true;
#if WITHUSBUACIN2
    if (ifc == INTERFACE_AUDIO_CONTROL_RTS)  is_uac1_ctrl = true;
#endif
#endif
#if WITHUSBUACOUT
    if (ifc == INTERFACE_AUDIO_CONTROL_SPK)  is_uac1_ctrl = true;
#endif

    if (!is_uac1_ctrl) {
        return false;
    }

    if (setup->bmRequestType & USB_REQ_TYPE_DIR) {
        unsigned len = uac1_dispatch_terminal(setup, uac1_ep0_buf, sizeof(uac1_ep0_buf));
        if (len == 0 || setup->wLength == 0) {
            return false;
        }
        return ep0_start_tx(setup, uac1_ep0_buf, ulmin16((uint16_t)len, setup->wLength));
    } else {
        if (setup->wLength == 0) {
            uac1_dispatch_terminal(setup, uac1_ep0_buf, 0);
            return true;
        }
        uac1_pending_out_setup = *setup;
        return ep0_start_rx(setup, uac1_ep0_buf, sizeof(uac1_ep0_buf), uac1_ep0_out_done_cb, NULL);
    }
}

#endif /* WITHUSBUAC && !WITHUAC2 */
