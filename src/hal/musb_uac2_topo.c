/*
 * musb_uac2_topo.c
 * Обработчики запросов к узлам топологии USB Audio Class 2.0 (UAC2):
 * Clock Source, Clock Multiplier, Feature Unit (без глобальных буферов).
 */

#include "hardware.h"
#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && ! (WITHTINYUSB && CFG_TUD_ENABLED)
#include "audio.h"
#include "formats.h"
#include "usbd_def.h"
#include "src/usb/usb200.h"
#include "src/usb/usbch9.h"

#include "musb_uac2_topo.h"
#include <string.h>

#if WITHUSBUAC && WITHUAC2

#define VOLMAX      100
#define VOLMIN      0
#define VOLGRAN     1

enum
{
	VolMin = VOLMIN, VolMax = VOLMAX, VolResoluion = VOLGRAN, VolCurr = VOLMAX
};

/* Fill Layout 1 Parameter Block */
static unsigned USBD_fill_range_lay1pb(uint8_t *b, uint_fast8_t vmin,
		uint_fast8_t vmax, uint_fast8_t vres)
{
	unsigned n = 0;
	n += USBD_poke_u16(b + n, 1);
	n += USBD_poke_u8(b + n, vmin);
	n += USBD_poke_u8(b + n, vmax);
	n += USBD_poke_u8(b + n, vres);
	return n;
}

/* Fill Layout 2 Parameter Block */
static unsigned USBD_fill_range_lay2pb(uint8_t *b, uint_fast16_t vmin,
		uint_fast16_t vmax, uint_fast16_t vres)
{
	unsigned n = 0;
	n += USBD_poke_u16(b + n, 1);
	n += USBD_poke_u16(b + n, vmin);
	n += USBD_poke_u16(b + n, vmax);
	n += USBD_poke_u16(b + n, vres);
	return n;
}

/* Fill Layout 3 Parameter Block */
static unsigned USBD_fill_range_lay3pb(uint8_t *b, uint_fast32_t vmin,
		uint_fast32_t vmax, uint_fast32_t vres)
{
	unsigned n = 0;
	n += USBD_poke_u16(b + n, 1);
	n += USBD_poke_u32(b + n, vmin);
	n += USBD_poke_u32(b + n, vmax);
	n += USBD_poke_u32(b + n, vres);
	return n;
}

/* UAC2: FeatureUnit */
static unsigned USBD_UAC2_FeatureUnit_req(uac2_inst_t *uac,
		const usb_setup_t *req, uint8_t *buff, uint32_t count)
{
	(void) uac;
	(void) count;
	const uint_fast8_t controlID = HI_BYTE(req->wValue);

	if (req->bmRequestType & USB_REQ_TYPE_DIR)
	{
		switch (req->bRequest)
		{
		default:
			TP();
			return 0;

		case 0x01: /* CURR */
			switch (controlID)
			{
			case 1: /* MUTE */
				return USBD_poke_u8(buff, 0);
			case 2: /* VOLUME */
				return USBD_poke_u16(buff, VolCurr);
			default:
				TP();
				return 0;
			}

		case 0x02: /* RANGE */
			switch (controlID)
			{
			case 1: /* MUTE */
				return USBD_fill_range_lay1pb(buff, 0, 1, 1);
			case 2: /* VOLUME */
				return USBD_fill_range_lay2pb(buff, VolMin, VolMax,
						VolResoluion);
			default:
				TP();
				return 0;
			}
		}
	}
	return 0;
}

/* UAC2: ClockMultiplier 48k */
static unsigned USBD_UAC2_CloclMultiplier_req_48k(uac2_inst_t *uac,
		const usb_setup_t *req, uint8_t *buff, uint32_t count)
{
	(void) uac;
	(void) count;
	const uint_fast8_t controlID = HI_BYTE(req->wValue);
	const uint_fast32_t denominator = 1;
	const uint_fast32_t numerator = 1;

	if (req->bmRequestType & USB_REQ_TYPE_DIR)
	{
		switch (req->bRequest)
		{
		default:
			TP();
			return 0;
		case 0x01: /* CURR */
			switch (controlID)
			{
			default:
				TP();
				return 0;
			case 1: /* CM_NUMERATOR_CONTROL */
				return USBD_poke_u16(buff + 0, numerator);
			case 2: /* CM_DENOMINATOR_CONTROL */
				return USBD_poke_u16(buff + 0, denominator);
			}
		}
	}
	return 0;
}

/* UAC2: ClockMultiplier 96k */
static unsigned USBD_UAC2_CloclMultiplier_req_96k(uac2_inst_t *uac,
		const usb_setup_t *req, uint8_t *buff, uint32_t count)
{
	(void) uac;
	(void) count;
	const uint_fast8_t controlID = HI_BYTE(req->wValue);
	const uint_fast32_t denominator = 1;
	const uint_fast32_t numerator = 1;

	if (req->bmRequestType & USB_REQ_TYPE_DIR)
	{
		switch (req->bRequest)
		{
		default:
			TP();
			return 0;
		case 0x01: /* CURR */
			switch (controlID)
			{
			default:
				TP();
				return 0;
			case 1: /* CM_NUMERATOR_CONTROL */
				return USBD_poke_u16(buff + 0, numerator);
			case 2: /* CM_DENOMINATOR_CONTROL */
				return USBD_poke_u16(buff + 0, denominator);
			}
		}
	}
	return 0;
}

/* UAC2: ClockSource 48k */
static unsigned USBD_UAC2_ClockSource_req_48k(uac2_inst_t *uac,
		const usb_setup_t *req, uint8_t *buff, uint32_t count)
{
	(void) uac;
	const uint_fast8_t controlID = HI_BYTE(req->wValue);
	const uint_fast32_t freq = dsp_get_samplerateuacin_audio48();

	if (req->bmRequestType & USB_REQ_TYPE_DIR)
	{
		switch (req->bRequest)
		{
		default:
			TP();
			return 0;
		case 0x01: /* CURR */
			switch (controlID)
			{
			default:
				TP();
				return 0;
			case 1: /* FREQ */
				return USBD_poke_u32(buff + 0, freq);
			case 2: /* VALID */
				return USBD_poke_u8(buff + 0, 1);
			}
		case 0x02: /* RANGE */
			switch (controlID)
			{
			default:
				TP();
				return 0;
			case 1: /* FREQ */
				return USBD_fill_range_lay3pb(buff, freq, freq, 0);
			}
		}
	}
	else
	{
		printhex(0, buff, count);
	}
	return 0;
}

/* UAC2: ClockSource RTS */
static unsigned USBD_UAC2_ClockSource_req_rts(uac2_inst_t *uac,
		const usb_setup_t *req, uint8_t *buff, uint32_t count)
{
	(void) uac;
	const uint_fast8_t controlID = HI_BYTE(req->wValue);
	const uint_fast32_t freq = dsp_get_samplerateuacin_rts();

	if (req->bmRequestType & USB_REQ_TYPE_DIR)
	{
		switch (req->bRequest)
		{
		default:
			TP();
			return 0;
		case 0x01: /* CURR */
			switch (controlID)
			{
			default:
				TP();
				return 0;
			case 1: /* FREQ */
				return USBD_poke_u32(buff + 0, freq);
			case 2: /* VALID */
				return USBD_poke_u8(buff + 0, 1);
			}
		case 0x02: /* RANGE */
			switch (controlID)
			{
			default:
				TP();
				return 0;
			case 1: /* FREQ */
				return USBD_fill_range_lay3pb(buff, freq, freq, 0);
			}
		}
	}
	else
	{
		printhex(0, buff, count);
	}
	return 0;
}

/* Внутренняя маршрутизация по terminalID с передачей контекста uac */
static unsigned uac2_dispatch_terminal(uac2_inst_t *uac, const usb_setup_t *req,
		uint8_t *buff, uint32_t count)
{
	const uint_fast8_t interfacev = LO_BYTE(req->wIndex);
	const uint_fast8_t terminalID = HI_BYTE(req->wIndex);

	switch (terminalID)
	{
	default:
		TP();
		PRINTF(
				PSTR(
						"USBD_UAC2_Setup: default: terminalID=%02X: interfacev=%02X\n"),
				terminalID, interfacev);
		return 0;

	case UACTEix(TERMINAL_ID_CLKMULTIPLIER, UACOFFS_IN48_INRTS):
	case UACTEix(TERMINAL_ID_CLKMULTIPLIER, UACOFFS_IN48):
	case UACTEix(TERMINAL_ID_CLKMULTIPLIER, UACOFFS_OUT48):
	case UACTEix(TERMINAL_ID_CLKMULTIPLIER, UACOFFS_IN48_OUT48):
		return USBD_UAC2_CloclMultiplier_req_48k(uac, req, buff, count);

	case UACTEix(TERMINAL_ID_CLKMULTIPLIER, UACOFFS_INRTS):
		return USBD_UAC2_CloclMultiplier_req_96k(uac, req, buff, count);

	case UACTEix(TERMINAL_ID_CLKSOURCE, UACOFFS_IN48):
	case UACTEix(TERMINAL_ID_CLKSOURCE, UACOFFS_OUT48):
	case UACTEix(TERMINAL_ID_CLKSOURCE, UACOFFS_IN48_OUT48):
		return USBD_UAC2_ClockSource_req_48k(uac, req, buff, count);

	case UACTEix(TERMINAL_ID_CLKSOURCE, UACOFFS_IN48_INRTS):
	case UACTEix(TERMINAL_ID_CLKSOURCE, UACOFFS_INRTS):
		return USBD_UAC2_ClockSource_req_rts(uac, req, buff, count);

	case UACTEix(TERMINAL_ID_FU2a_IN, UACOFFS_IN48):
	case UACTEix(TERMINAL_ID_FU2a_IN, UACOFFS_OUT48):
	case UACTEix(TERMINAL_ID_FU2a_IN, UACOFFS_IN48_OUT48):
	case UACTEix(TERMINAL_ID_FU2a_IN, UACOFFS_IN48_INRTS):
	case UACTEix(TERMINAL_ID_FU2a_IN, UACOFFS_INRTS):
	case UACTEix(TERMINAL_ID_FU2a_OUT, UACOFFS_IN48):
	case UACTEix(TERMINAL_ID_FU2a_OUT, UACOFFS_OUT48):
	case UACTEix(TERMINAL_ID_FU2a_OUT, UACOFFS_IN48_OUT48):
	case UACTEix(TERMINAL_ID_FU2a_OUT, UACOFFS_IN48_INRTS):
	case UACTEix(TERMINAL_ID_FU2a_OUT, UACOFFS_INRTS):
		return USBD_UAC2_FeatureUnit_req(uac, req, buff, count);
	}
}

/* Коллбэк завершения приёма данных EP0 DATA OUT для конкретного экземпляра uac */
static void uac2_ep0_out_done_cb(uint8_t *buf, uint16_t len, void *ctx)
{
	uac2_inst_t *uac = (uac2_inst_t*) ctx;
	if (uac == NULL)
	{
		return;
	}
	uac2_dispatch_terminal(uac, &uac->pending_out_setup, buf, len);
}

bool uac2_topology_class_request(uac2_inst_t *uac, const usb_setup_t *setup)
{
	if (uac == NULL || setup == NULL)
	{
		return false;
	}

	if (setup->bmRequestType & USB_REQ_TYPE_DIR)
	{
		/* Device-to-Host (GET_CUR / GET_RANGE) */
		unsigned len = uac2_dispatch_terminal(uac, setup, uac->ep0_buf,
				sizeof(uac->ep0_buf));
		if (len == 0 || setup->wLength == 0)
		{
			return false;
		}
		return ep0_start_tx(setup, uac->ep0_buf,
				ulmin16((uint16_t) len, setup->wLength));
	}
	else
	{
		/* Host-to-Device (SET_CUR) */
		if (setup->wLength == 0)
		{
			uac2_dispatch_terminal(uac, setup, uac->ep0_buf, 0);
			return true;
		}
		uac->pending_out_setup = *setup;
		return ep0_start_rx(setup, uac->ep0_buf, sizeof(uac->ep0_buf),
				uac2_ep0_out_done_cb, uac);
	}
}
#endif /* WITHUSBUAC && WITHUAC2 */
#endif
