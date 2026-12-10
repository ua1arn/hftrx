/*
 * musb_cdc.c
 * USB CDC-ACM implementation with cdc_acm_inst_t context and CAT / UART integration
 */

#include "hardware.h"
#if CPUSTYLE_ALLWINNER

#if WITHUSBCDCACM
#include "board.h"
#include "formats.h"
#include "usbd_def.h"
#include "buffers.h"
#include "src/usb/usbch9.h"
#include "musb_cdc.h"
#include <string.h>

#define CDC_SET_LINE_CODING         0x20U
#define CDC_GET_LINE_CODING         0x21U
#define CDC_SET_CONTROL_LINE_STATE  0x22U
#define CDC_SEND_BREAK              0x23U

#define CDC_DTE_PRESENT             (1U << 0)
#define CDC_ACTIVATE_CARRIER        (1U << 1)

#define MAIN_CDC_OFFSET             0U
#if WITHUSBCDCACM_N > 1
    #define SECOND_CDC_OFFSET       1U
#endif

static LCLSPINLOCK_t catlock = IRQLSPINLOCK_INIT;
static cdc_acm_inst_t g_cdc_instances[WITHUSBCDCACM_N];
static cdc_acm_inst_t *cdc_inst_table[WITHUSBCDCACM_N];

static void on_cdc_line_coding_received(uint8_t *buf, uint16_t len, void *ctx)
{
	cdc_acm_inst_t *const cdc = (cdc_acm_inst_t*) ctx;
	if (cdc != NULL && len == sizeof(cdc_line_coding_t))
	{
		memcpy(&cdc->line_coding, buf, sizeof(cdc_line_coding_t));
	}
}

bool cdc_handle_class_request(const usb_setup_t *setup, void *ctx)
{
	cdc_acm_inst_t *const cdc = (cdc_acm_inst_t*) ctx;
	if (cdc == NULL)
		return false;

	const uint8_t ifc = (uint8_t) (setup->wIndex & 0xFF);
	if (ifc != cdc->ctrl_iface && ifc != cdc->data_iface)
	{
		return false;
	}

	switch (setup->bRequest)
	{
	case CDC_SET_LINE_CODING:
		return ep0_start_rx(setup, &cdc->rx_line_coding_tmp,
				sizeof(cdc->rx_line_coding_tmp), on_cdc_line_coding_received,
				cdc);

	case CDC_GET_LINE_CODING:
		return ep0_start_tx(setup, &cdc->line_coding, sizeof(cdc->line_coding));

	case CDC_SET_CONTROL_LINE_STATE:
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
		cdc->ctrl_line_state = (uint8_t) (setup->wValue & 0xFF);
		cdc->port_open = (cdc->ctrl_line_state & CDC_DTE_PRESENT) != 0;
		IRQLSPIN_UNLOCK(&catlock, oldIrql);
		return true;
	}

	case CDC_SEND_BREAK:
		return true;

	default:
		return false;
	}
}

/* Bulk OUT packet reception complete callback -> forward bytes to CAT system */
static void cdc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len,
		void *ctx)
{
	(void) ep_num;
	cdc_acm_inst_t *const cdc = (cdc_acm_inst_t*) ctx;
	if (cdc == NULL)
		return;

	for (uint32_t i = 0; cdc->rx_enabled && i < recv_len; ++i)
	{
		HARDWARE_CDC_ONRXCHAR(cdc->offset, buf[i]);
	}

	usb_bulk_receive(cdc->ep_out, cdc->rx_pkt_buf, sizeof(cdc->rx_pkt_buf),
			cdc_ep_out_cb, cdc);
}

/* Bulk IN transmission complete callback -> fetch next characters from HARDWARE_CDC_ONTXCHAR */
static void cdc_ep_in_tx_done_cb(uint8_t ep_num, uint32_t sent_len, void *ctx)
{
	(void) ep_num;
	(void) sent_len;
	cdc_acm_inst_t *const cdc = (cdc_acm_inst_t*) ctx;
	if (cdc == NULL)
		return;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	while (cdc->tx_enabled && cdc->tx_level < VIRTUAL_COM_PORT_IN_DATA_SIZE)
	{
		IRQLSPIN_UNLOCK(&catlock, oldIrql);
		HARDWARE_CDC_ONTXCHAR(cdc->offset, cdc);
		IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	}
	if (cdc->tx_level > 0 && musb_get_current_config() != 0
			&& !usb_bulk_tx_busy(cdc->ep_in))
	{
		const uint16_t len = cdc->tx_level;
		cdc->tx_level = 0;
		IRQLSPIN_UNLOCK(&catlock, oldIrql);
		usb_bulk_transmit(cdc->ep_in, cdc->tx_pkt_buf, len, true,
				cdc_ep_in_tx_done_cb, cdc);
		return;
	}
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
}

void cdc_init_instance(cdc_acm_inst_t *cdc, unsigned offset)
{
	memset(cdc, 0, sizeof(*cdc));
	cdc->offset = offset;
	cdc->ctrl_iface = USBD_CDCACM_IFC(INTERFACE_CDC_CONTROL, offset);
	cdc->data_iface = USBD_CDCACM_IFC(INTERFACE_CDC_DATA, offset);
	cdc->ep_out = USBD_CDCACM_OUT_EP(USBD_EP_CDCACM_OUT, offset) & 0x0F;
	cdc->ep_in = USBD_CDCACM_IN_EP(USBD_EP_CDCACM_IN, offset) & 0x0F;
	cdc->ep_int = USBD_CDCACM_NOTIFY_EP(USBD_EP_CDCACM_NOTIFY, offset) & 0x0F;
	cdc->data_mps = VIRTUAL_COM_PORT_IN_DATA_SIZE;
	cdc->int_mps = VIRTUAL_COM_PORT_NOTIFY_SIZE;

	cdc->line_coding.dwDTERate = 115200;
	cdc->line_coding.bCharFormat = 0;
	cdc->line_coding.bParityType = 0;
	cdc->line_coding.bDataBits = 8;

	cdc->serial_state_notif[0] = 0xA1;
	cdc->serial_state_notif[1] = 0x20;
	cdc->serial_state_notif[4] = cdc->ctrl_iface;
	cdc->serial_state_notif[6] = 0x02;

	if (offset < WITHUSBCDCACM_N)
	{
		cdc_inst_table[offset] = cdc;
	}
}

void cdc_configure_endpoints(uint16_t *addr, void *ctx)
{
	cdc_acm_inst_t *const cdc = (cdc_acm_inst_t*) ctx;
	if (cdc == NULL)
		return;

	const uint8_t data_sz = (cdc->data_mps == 512) ? FIFO_SZ_512 : FIFO_SZ_64;

	usb_ep_out_open(cdc->ep_out, VIRTUAL_COM_PORT_OUT_DATA_SIZE, *addr, data_sz,
			false);
	*addr = musb_fifo_alloc_next(*addr, VIRTUAL_COM_PORT_OUT_DATA_SIZE, false);

	usb_ep_in_open(cdc->ep_in, cdc->data_mps, *addr, data_sz, false);
	*addr = musb_fifo_alloc_next(*addr, cdc->data_mps, false);

	usb_ep_in_open(cdc->ep_int, cdc->int_mps, *addr, FIFO_SZ_16, false);
	*addr = musb_fifo_alloc_next(*addr, cdc->int_mps, false);

	cdc->tx_level = 0;
	usb_bulk_receive(cdc->ep_out, cdc->rx_pkt_buf, sizeof(cdc->rx_pkt_buf),
			cdc_ep_out_cb, cdc);
}

void cdc_reset_state(void *ctx)
{
	cdc_acm_inst_t *const cdc = (cdc_acm_inst_t*) ctx;
	if (cdc == NULL)
		return;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	cdc->ctrl_line_state = 0;
	cdc->port_open = false;
	cdc->tx_level = 0;
	cdc->line_coding.dwDTERate = 115200;
	cdc->line_coding.bCharFormat = 0;
	cdc->line_coding.bParityType = 0;
	cdc->line_coding.bDataBits = 8;
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
}

static const musb_func_vtable_t g_cdc_vtable =
{ .name = "CDC-ACM", .configure_endpoints = cdc_configure_endpoints,
		.handle_class_request = cdc_handle_class_request, .set_interface = NULL,
		.reset = cdc_reset_state, };

void cdc_register_all(musb_dev_t *dev)
{
	for (unsigned offset = 0; offset < WITHUSBCDCACM_N; ++offset)
	{
		cdc_acm_inst_t *const cdc = &g_cdc_instances[offset];
		cdc_init_instance(cdc, offset);
		musb_register_function(dev, &cdc->node, &g_cdc_vtable, cdc);
	}
}

bool cdc_send_data(const void *data, uint32_t len, usb_bulk_tx_cb_t cb,
		void *ctx)
{
	cdc_acm_inst_t *const cdc =
			(ctx != NULL) ?
					(cdc_acm_inst_t*) ctx : cdc_inst_table[MAIN_CDC_OFFSET];
	if (musb_get_current_config() == 0 || cdc == NULL)
	{
		return false;
	}
	return usb_bulk_transmit(cdc->ep_in, data, len, true, cb, cdc);
}

bool cdc_send_serial_state(uint16_t serial_state_bitmap, void *ctx)
{
	cdc_acm_inst_t *const cdc =
			(ctx != NULL) ?
					(cdc_acm_inst_t*) ctx : cdc_inst_table[MAIN_CDC_OFFSET];
	if (musb_get_current_config() == 0 || cdc == NULL)
	{
		return false;
	}
	cdc->serial_state_notif[8] = (uint8_t) (serial_state_bitmap & 0xFF);
	cdc->serial_state_notif[9] = (uint8_t) (serial_state_bitmap >> 8);
	return usb_ep_send_packet(cdc->ep_int, cdc->serial_state_notif,
			sizeof(cdc->serial_state_notif));
}

/* ============================================================================
 * Project application interface (CAT / virtual COM ports)
 * ============================================================================ */

uint_fast8_t usbd_cdc1_getrts(void)
{
	cdc_acm_inst_t *const cdc = cdc_inst_table[MAIN_CDC_OFFSET];
	if (cdc == NULL)
		return 0;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	const uint_fast8_t state = ((cdc->ctrl_line_state & CDC_ACTIVATE_CARRIER)
			!= 0);
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
	return state;
}

uint_fast8_t usbd_cdc1_getdtr(void)
{
	cdc_acm_inst_t *const cdc = cdc_inst_table[MAIN_CDC_OFFSET];
	if (cdc == NULL)
		return 0;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	const uint_fast8_t state = ((cdc->ctrl_line_state & CDC_DTE_PRESENT) != 0);
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
	return state;
}

uint_fast8_t usbd_cdc2_getrts(void)
{
#if WITHUSBCDCACM_N > 1
    cdc_acm_inst_t * const cdc = cdc_inst_table[SECOND_CDC_OFFSET];
    if (cdc == NULL) return 0;

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
    const uint_fast8_t state = ((cdc->ctrl_line_state & CDC_ACTIVATE_CARRIER) != 0);
    IRQLSPIN_UNLOCK(&catlock, oldIrql);
    return state;
#else
	return 0;
#endif
}

uint_fast8_t usbd_cdc2_getdtr(void)
{
#if WITHUSBCDCACM_N > 1
    cdc_acm_inst_t * const cdc = cdc_inst_table[SECOND_CDC_OFFSET];
    if (cdc == NULL) return 0;

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
    const uint_fast8_t state = ((cdc->ctrl_line_state & CDC_DTE_PRESENT) != 0);
    IRQLSPIN_UNLOCK(&catlock, oldIrql);
    return state;
#else
	return 0;
#endif
}

void usbd_cdc_send(const void *buff, size_t length)
{
	cdc_acm_inst_t *const cdc = cdc_inst_table[MAIN_CDC_OFFSET];
	if (length == 0 || cdc == NULL || musb_get_current_config() == 0)
	{
		return;
	}

	if (usb_bulk_tx_busy(cdc->ep_in))
	{
		return;
	}

	const size_t n = ulmin(length, VIRTUAL_COM_PORT_IN_DATA_SIZE);
	memcpy(cdc->tx_pkt_buf, buff, n);
	usb_bulk_transmit(cdc->ep_in, cdc->tx_pkt_buf, (uint32_t) n, true, NULL,
			cdc);
}

uint_fast8_t usbd_cdc_ready(void)
{
	cdc_acm_inst_t *const cdc = cdc_inst_table[MAIN_CDC_OFFSET];
	if (cdc == NULL || musb_get_current_config() == 0)
	{
		return 0;
	}
	return usb_bulk_tx_busy(cdc->ep_in) ? 0 : 1;
}

void usbd_cdc_enabletx(uint_fast8_t state)
{
	cdc_acm_inst_t *const cdc = cdc_inst_table[MAIN_CDC_OFFSET];
	if (cdc == NULL)
		return;
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	cdc->tx_enabled = state;
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
	if (state && musb_get_current_config() != 0
			&& !usb_bulk_tx_busy(cdc->ep_in))
	{
		cdc_ep_in_tx_done_cb(cdc->ep_in, 0, cdc);
	}
}
void usbd_cdc_enablerx(uint_fast8_t state)
{
	cdc_acm_inst_t *const cdc = cdc_inst_table[MAIN_CDC_OFFSET];
	if (cdc == NULL)
		return;
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	cdc->rx_enabled = state;
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
}
void usbd_cdc_tx(void *ctx, uint_fast8_t c)
{
	cdc_acm_inst_t *const cdc =
			(ctx != NULL) ?
					(cdc_acm_inst_t*) ctx : cdc_inst_table[MAIN_CDC_OFFSET];
	if (cdc == NULL)
		return;
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&catlock, &oldIrql, CATSYS_IRQL);
	ASSERT(cdc->tx_level < VIRTUAL_COM_PORT_IN_DATA_SIZE);
	cdc->tx_pkt_buf[cdc->tx_level++] = (uint8_t) c;
	IRQLSPIN_UNLOCK(&catlock, oldIrql);
}
#endif /* WITHUSBCDCACM */
#endif
