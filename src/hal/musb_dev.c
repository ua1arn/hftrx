/*
 * musb_dev.c
 * Ядро драйвера Allwinner MUSB Device
 */

#include "hardware.h"

#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && ! (WITHTINYUSB && CFG_TUD_ENABLED)

#include "src/usb/usbch9.h"
#include "formats.h"
#include "buffers.h"
#include "clocks.h"
#include "audio.h"
#include "usbd_def.h"

#include "musb_dev.h"

#if WITHUSBDFU
#include "musb_dfu.h"
#endif
#if WITHUSBCDCACM
#include "musb_cdc.h"
#endif
#if WITHUSBDMSC
#include "musb_msc.h"
#endif
#if WITHUSBUAC && WITHUAC2
#include "musb_uac2.h"
static uac2_inst_t uac2_voice;
static uac2_inst_t uac2_rts;
#endif
#if WITHUSBUAC && !WITHUAC2
#include "musb_uac1.h"
static uac1_inst_t uac1_voice;
static uac1_inst_t uac1_rts;
#endif

#include <string.h>

/* Побайтовый доступ к USB_GCS (0x040) */
#define MUSB_POWER      (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 0)))
#define MUSB_DEVCTL     (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 1)))
#define MUSB_EPINDEX    (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 2)))
#define MUSB_VEND0      (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 3)))

#define MUSB_CSR0       (WITHUSBHW_DEVICE->USB_TXCSRHI)

/* Биты CSR0 */
#define CSR0_RXPKTRDY           (1U << 0)
#define CSR0_TXPKTRDY           (1U << 1)
#define CSR0_SENTSTALL          (1U << 2)
#define CSR0_DATAEND            (1U << 3)
#define CSR0_SETUPEND           (1U << 4)
#define CSR0_SENDSTALL          (1U << 5)
#define CSR0_SERVICED_RXPKTRDY  (1U << 6)
#define CSR0_SERVICED_SETUPEND  (1U << 7)

/* Биты POWER */
#define POWER_SUSPENDM      (1U << 0)
#define POWER_SUSPEND       (1U << 1)
#define POWER_RESUME        (1U << 2)
#define POWER_RESET         (1U << 3)
#define POWER_HSMODE        (1U << 4)
#define POWER_HSENAB        (1U << 5)
#define POWER_SOFTCONN      (1U << 6)
#define POWER_ISOUPDATE     (1U << 7)

/* Биты USB_INTUSB / USB_INTUSBE */
#define INTUSB_SUSPEND      (1U << 0)
#define INTUSB_RESUME       (1U << 1)
#define INTUSB_RESET        (1U << 2)
#define INTUSB_SOF          (1U << 3)

/* Биты TXCSR */
#define TXCSR_TXPKTRDY      (1U << 0)
#define TXCSR_UNDERRUN      (1U << 2)
#define TXCSR_FLUSHFIFO     (1U << 3)
#define TXCSR_SENDSTALL     (1U << 4)
#define TXCSR_SENTSTALL     (1U << 5)
#define TXCSR_CLRDATATOG    (1U << 6)
#define TXCSR_DMAREQENAB    (1U << 12)
#define TXCSR_MODE          (1U << 13)
#define TXCSR_ISO           (1U << 14)
#define TXCSR_AUTOSET       (1U << 15)

/* Биты RXCSR */
#define RXCSR_RXPKTRDY      (1U << 0)
#define RXCSR_OVERRUN       (1U << 2)
#define RXCSR_DATAERROR     (1U << 3)
#define RXCSR_FLUSHFIFO     (1U << 4)
#define RXCSR_SENDSTALL     (1U << 5)
#define RXCSR_SENTSTALL     (1U << 6)
#define RXCSR_CLRDATATOG    (1U << 7)
#define RXCSR_DMAREQENAB    (1U << 13)
#define RXCSR_ISO           (1U << 14)
#define RXCSR_AUTOCLEAR     (1U << 15)

typedef enum
{
	EP0_STATE_IDLE = 0, EP0_STATE_TX, EP0_STATE_RX, EP0_STATE_STATUS
} ep0_state_t;

typedef struct
{
	const uint8_t *ptr;
	uint32_t rem_len;
	uint32_t total_len;
	uint16_t mps;
	bool need_zlp;
	volatile bool busy;
	usb_bulk_tx_cb_t done_cb;
	void *done_ctx;
} bulk_tx_state_t;

typedef struct
{
	uint8_t *buf;
	uint32_t max_len;
	uint32_t received;
	uint16_t mps;
	volatile bool busy;
	usb_bulk_rx_cb_t done_cb;
	void *done_ctx;
} bulk_rx_state_t;

/* Состояние ядра и EP0 */
static uint8_t ep0_ctrl_buf[8];
static uint8_t current_config = 0;
static uint8_t alt_settings[INTERFACE_count];
static ep0_state_t ep0_state = EP0_STATE_IDLE;
static const uint8_t *ep0_tx_ptr = NULL;
static uint8_t *ep0_rx_ptr = NULL;
static uint16_t ep0_xfer_len = 0;
static uint8_t pending_dev_addr = 0;
static int connect_hs = 0;

static ep0_rx_done_cb_t ep0_rx_done_cb = NULL;
static void *ep0_rx_done_ctx = NULL;
static uint16_t ep0_rx_total = 0;

static bulk_tx_state_t bulk_tx[MUSB_MAX_EPS];
static bulk_rx_state_t bulk_rx[MUSB_MAX_EPS];
static uint8_t ep_tx_type[MUSB_MAX_EPS];
static uint8_t ep_rx_type[MUSB_MAX_EPS];

/* Экземпляры классов */
#if WITHUSBDFU
static dfu_inst_t dfu_inst;
#endif
#if WITHUSBCDCACM
static cdc_acm_inst_t cdc_instances[WITHUSBCDCACM_N];
#endif
#if WITHUSBDMSC
static msc_inst_t msc_inst;
#endif

static void alt_settings_reset(void)
{
	memset(alt_settings, 0, sizeof(alt_settings));
}

uint8_t musb_get_current_config(void)
{
	return current_config;
}

bool musb_is_high_speed(void)
{
	return connect_hs != 0;
}

uint8_t musb_get_alt_setting(uint8_t iface_num)
{
	return (iface_num < INTERFACE_count) ? alt_settings[iface_num] : 0;
}

static uint32_t make_fifo_cfg(uint32_t addr_bytes, uint32_t sz_code,
		uint32_t double_buf)
{
	return ((((uint32_t) (addr_bytes) >> 3) << 16)
			| ((double_buf) ? (1U << 4) : 0U) | ((sz_code) & 0x0FU));
}

static void usb_select_ep(uint8_t ep_num)
{
	MUSB_EPINDEX = ep_num;
	while (MUSB_EPINDEX != ep_num)
		;
}

static uint8_t usb_get_ep(void)
{
	return MUSB_EPINDEX & 0x0F;
}

static uint32_t aw_log2(uint32_t x)
{
	uint32_t input = x;
	uint32_t val = 0;
	while (input > 1)
	{
		input >>= 1;
		val++;
	}
	return (x > (UINT32_C(1) << val)) + val;
}

uint16_t musb_fifo_alloc_next(uint16_t current_addr, uint16_t max_pkt_size, bool is_dpb) {
	const uint32_t GRANULATION = 8;
    const uint32_t fifosize = GRANULATION << aw_log2((max_pkt_size + (GRANULATION - 1)) / GRANULATION);
    return (uint16_t)(current_addr + (is_dpb ? 2U : 1U) * fifosize);
}

void usb_ep_in_open_dma(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso, bool is_dpb) {
    usb_select_ep(ep_num);

    ep_tx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
    WITHUSBHW_DEVICE->USB_TXMAXP = max_pkt_size;
    WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code, is_dpb ? 1U : 0U);

    /* Маскируем прерывание EP — точку обслуживает внешний DMAC */
    WITHUSBHW_DEVICE->USB_EPINTE &= ~(1U << ep_num);
    WITHUSBHW_DEVICE->USB_EPINTF  =  (1U << ep_num);

    volatile uint8_t *txcsrh = (volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_TXCSRHI + 1);
    *txcsrh = 0x20U | (is_iso ? 0x40U : 0x00U); // MODE + ISO

    /* Двойной сброс FIFO обязателен при включении Double Packet Buffering */
    uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO | (is_iso ? TXCSR_ISO : 0U);
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;

    /* Включаем аппаратную генерацию DRQ в DMAC и автоустановку TXPKTRDY */
    csr = TXCSR_MODE | (is_iso ? TXCSR_ISO : 0U) | TXCSR_AUTOSET | TXCSR_DMAREQENAB;
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
}

void usb_ep_out_open_dma(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso, bool is_dpb) {
    usb_select_ep(ep_num);

    ep_rx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
    WITHUSBHW_DEVICE->USB_RXMAXP = max_pkt_size;
    WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code, is_dpb ? 1U : 0U);

    /* Маскируем прерывание EP — точку обслуживает внешний DMAC */
    WITHUSBHW_DEVICE->USB_EPINTE &= ~(1U << (ep_num + 16));
    WITHUSBHW_DEVICE->USB_EPINTF  =  (1U << (ep_num + 16));

    /* Двойной сброс FIFO обязателен при включении Double Packet Buffering */
    uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO | (is_iso ? RXCSR_ISO : 0U);
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

    /* Включаем аппаратную генерацию DRQ в DMAC и автоочистку RXPKTRDY */
    csr = (is_iso ? RXCSR_ISO : 0U) | RXCSR_AUTOCLEAR | RXCSR_DMAREQENAB;
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
}

void usb_ep_in_open(uint8_t ep_num, uint16_t max_pkt_size,
		uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso)
{
	usb_select_ep(ep_num);

	ep_tx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
	WITHUSBHW_DEVICE->USB_TXMAXP = max_pkt_size;
	WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code,
			false);

	volatile uint8_t *txcsrh =
			(volatile uint8_t*) ((uintptr_t) &WITHUSBHW_DEVICE->USB_TXCSRHI + 1);
	*txcsrh = 0x20U | (is_iso ? 0x40U : 0x00U);

	uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO
			| (is_iso ? TXCSR_ISO : 0U);
	WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
	WITHUSBHW_DEVICE->USB_TXCSRHI = csr;

	WITHUSBHW_DEVICE->USB_EPINTE |= (1U << ep_num);
	WITHUSBHW_DEVICE->USB_EPINTF = (1U << ep_num);
}

void usb_ep_out_open(uint8_t ep_num, uint16_t max_pkt_size,
		uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso)
{
	usb_select_ep(ep_num);

	ep_rx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
	WITHUSBHW_DEVICE->USB_RXMAXP = max_pkt_size;
	WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code,
			false);

	uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO;
	if (is_iso)
	{
		csr |= RXCSR_ISO;
	}
	WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
	WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

	WITHUSBHW_DEVICE->USB_EPINTE |= (1U << (ep_num + 16));
	WITHUSBHW_DEVICE->USB_EPINTF = (1U << (ep_num + 16));
}

bool ep0_start_rx(const usb_setup_t *setup, void *buf, uint16_t max_len,
		ep0_rx_done_cb_t cb, void *ctx)
{
	if (setup->wLength > max_len)
	{
		return false;
	}
	ep0_rx_ptr = (uint8_t*) buf;
	ep0_xfer_len = setup->wLength;
	ep0_rx_total = setup->wLength;
	ep0_rx_done_cb = cb;
	ep0_rx_done_ctx = ctx;
	return true;
}

static bool ep0_need_zlp = false;

bool ep0_start_tx(const usb_setup_t *setup, const void *data, uint16_t len) {
    ep0_tx_ptr   = (const uint8_t *)data;
    ep0_xfer_len = ulmin16(setup->wLength, len);
    ep0_need_zlp = (ep0_xfer_len < setup->wLength) && ((ep0_xfer_len % EP0_MAX_PACKET_SIZE) == 0);
    return true;
}

bool ep0_send_u8(const usb_setup_t *setup, uint8_t val)
{
	ep0_ctrl_buf[0] = val;
	return ep0_start_tx(setup, ep0_ctrl_buf, 1);
}

static void usb_fifo_read(uint8_t ep_num, void *buf, uint16_t len)
{
	uint8_t *dst = (uint8_t*) buf;
	volatile uint32_t *const fifo = &WITHUSBHW_DEVICE->USB_EPFIFO[ep_num];
	volatile uint8_t *const fifo8 = (volatile uint8_t*) fifo;

	while (len >= 4)
	{
		uint32_t word = *fifo;
		dst[0] = (uint8_t) (word >> 0);
		dst[1] = (uint8_t) (word >> 8);
		dst[2] = (uint8_t) (word >> 16);
		dst[3] = (uint8_t) (word >> 24);
		dst += 4;
		len -= 4;
	}
	while (len > 0)
	{
		*dst++ = *fifo8;
		--len;
	}
}

static void usb_fifo_write(uint8_t ep_num, const void *buf, uint16_t len)
{
	const uint8_t *src = (const uint8_t*) buf;
	volatile uint32_t *const fifo = &WITHUSBHW_DEVICE->USB_EPFIFO[ep_num];
	volatile uint8_t *const fifo8 = (volatile uint8_t*) fifo;

	while (len >= 4)
	{
		*fifo = (uint32_t) src[0] | ((uint32_t) src[1] << 8)
				| ((uint32_t) src[2] << 16) | ((uint32_t) src[3] << 24);
		src += 4;
		len -= 4;
	}
	while (len > 0)
	{
		*fifo8 = *src++;
		--len;
	}
}

static void on_usb_ep_in_complete(uint8_t ep_num)
{
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS)
		return;
	bulk_tx_state_t *tx = &bulk_tx[ep_num];

	if (!tx->busy)
		return;

	usb_select_ep(ep_num);

	if (tx->rem_len > 0)
	{
		uint16_t chunk =
				(tx->rem_len > tx->mps) ? tx->mps : (uint16_t) tx->rem_len;
		usb_fifo_write(ep_num, tx->ptr, chunk);
		tx->ptr += chunk;
		tx->rem_len -= chunk;

		uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
		csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
		csr |= TXCSR_TXPKTRDY;
		WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
		return;
	}

	if (tx->need_zlp)
	{
		tx->need_zlp = false;
		uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
		csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
		csr |= TXCSR_TXPKTRDY;
		WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
		return;
	}

	tx->busy = false;
	if (tx->done_cb != NULL)
	{
		tx->done_cb(ep_num, tx->total_len, tx->done_ctx);
	}
}

static void on_usb_ep_out_ready(uint8_t ep_num)
{
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS)
		return;
	bulk_rx_state_t *rx = &bulk_rx[ep_num];

	if (!rx->busy || rx->buf == NULL)
	{
		return;
	}

	usb_select_ep(ep_num);
	uint16_t csr = WITHUSBHW_DEVICE->USB_RXCSRHI;
	if ((csr & RXCSR_RXPKTRDY) == 0)
	{
		return;
	}

	uint16_t count = (uint16_t) (WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
	uint32_t space = rx->max_len - rx->received;
	uint16_t to_read = (count > space) ? (uint16_t) space : count;
	if (to_read > 0)
	{
		usb_fifo_read(ep_num, rx->buf + rx->received, to_read);
		rx->received += to_read;
	}
	bool is_iso = (ep_rx_type[ep_num] == USBD_EP_TYPE_ISOC);
	csr &=
			~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
	WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
	if (is_iso || count < rx->mps || rx->received >= rx->max_len)
	{
		rx->busy = false;
		if (rx->done_cb != NULL)
		{
			rx->done_cb(ep_num, rx->buf, rx->received, rx->done_ctx);
		}
	}
}
bool usb_bulk_transmit(uint8_t ep_num, const void *data, uint32_t len,
		bool auto_zlp, usb_bulk_tx_cb_t cb, void *ctx)
{
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || bulk_tx[ep_num].busy)
	{
		return false;
	}
	usb_select_ep(ep_num);
	uint16_t mps = WITHUSBHW_DEVICE->USB_TXMAXP;
	if (mps == 0)
	{
		return false;
	}
	bulk_tx_state_t *tx = &bulk_tx[ep_num];
	uint16_t raw_mps = mps & 0x07FFU;
	tx->ptr = (const uint8_t*) data;
	tx->rem_len = len;
	tx->total_len = len;
	tx->mps = raw_mps;
	tx->need_zlp = auto_zlp && (len > 0) && ((len % raw_mps) == 0);
	tx->done_cb = cb;
	tx->done_ctx = ctx;
	tx->busy = true;
	uint16_t chunk = (len > raw_mps) ? raw_mps : (uint16_t) len;
	if (chunk > 0)
	{
		usb_fifo_write(ep_num, tx->ptr, chunk);
		tx->ptr += chunk;
		tx->rem_len -= chunk;
	}
	uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
	csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
	csr |= TXCSR_TXPKTRDY;
	WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
	return true;
}
bool usb_bulk_receive(uint8_t ep_num, void *buf, uint32_t max_len,
		usb_bulk_rx_cb_t cb, void *ctx)
{
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || bulk_rx[ep_num].busy)
	{
		return false;
	}
	usb_select_ep(ep_num);
	uint16_t mps = WITHUSBHW_DEVICE->USB_RXMAXP;
	if (mps == 0)
	{
		return false;
	}
	bulk_rx_state_t *rx = &bulk_rx[ep_num];
	rx->buf = (uint8_t*) buf;
	rx->max_len = max_len;
	rx->received = 0;
	rx->mps = mps;
	rx->done_cb = cb;
	rx->done_ctx = ctx;
	rx->busy = true;
	if (WITHUSBHW_DEVICE->USB_RXCSRHI & RXCSR_RXPKTRDY)
	{
		on_usb_ep_out_ready(ep_num);
	}
	return true;
}
bool usb_bulk_tx_busy(uint8_t ep_num)
{
	return (ep_num < MUSB_MAX_EPS) ? bulk_tx[ep_num].busy : false;
}
bool usb_bulk_rx_busy(uint8_t ep_num)
{
	return (ep_num < MUSB_MAX_EPS) ? bulk_rx[ep_num].busy : false;
}
bool usb_ep_send_packet(uint8_t ep_num, const void *data, uint16_t len)
{
	usb_select_ep(ep_num);
	if (WITHUSBHW_DEVICE->USB_TXCSRHI & TXCSR_TXPKTRDY)
	{
		return false;
	}
	if (len > 0 && data != NULL)
	{
		usb_fifo_write(ep_num, data, len);
	}
	uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
	csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
	csr |= TXCSR_TXPKTRDY;
	WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
	return true;
}
uint16_t usb_ep_recv_packet(uint8_t ep_num, void *buf, uint16_t max_len)
{
	usb_select_ep(ep_num);
	uint16_t csr = WITHUSBHW_DEVICE->USB_RXCSRHI;
	if ((csr & RXCSR_RXPKTRDY) == 0)
	{
		return 0;
	}
	uint16_t count = (uint16_t) (WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
	uint16_t read_len = (count > max_len) ? max_len : count;
	if (read_len > 0 && buf != NULL)
	{
		usb_fifo_read(ep_num, buf, read_len);
	}
	csr &=
			~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
	WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
	return read_len;
}

static void usb_configure_all_endpoints(void)
{
	uint16_t addr = 64;
#if WITHUSBCDCACM
	for (unsigned offset = 0; offset < WITHUSBCDCACM_N; ++offset)
	{
		cdc_configure_endpoints(&addr, &cdc_instances[offset]);
	}
#endif
#if WITHUSBDMSC
	msc_configure_endpoints(&addr, &msc_inst);
#endif
#if WITHUSBUAC && WITHUAC2
	uac2_configure_endpoints(&addr, &uac2_voice);
#if WITHUSBUACIN2
	uac2_configure_endpoints(&addr, &uac2_rts);
#endif
#endif
#if WITHUSBUAC && !WITHUAC2
	uac1_configure_endpoints(&addr, &uac1_voice);
#if WITHUSBUACIN2
	uac1_configure_endpoints(&addr, &uac1_rts);
#endif
#endif
}

static bool handle_setup_request(const usb_setup_t *setup)
{
	uint8_t req_type = setup->bmRequestType & 0x60;
	uint8_t recipient = setup->bmRequestType & 0x1F;
	if (req_type == 0x00)
	{
		switch (setup->bRequest)
		{
		case 0x00: /* GET_STATUS */
			ep0_ctrl_buf[0] = 0x00;
			ep0_ctrl_buf[1] = 0x00;
			return ep0_start_tx(setup, ep0_ctrl_buf, 2);
		case 0x01: /* CLEAR_FEATURE */
		case 0x03: /* SET_FEATURE */
			if (recipient == 2 && setup->wValue == 0)
			{
				uint8_t ep_num = setup->wIndex & 0x0F;
				bool is_in = (setup->wIndex & 0x80) != 0;
				if (ep_num > 0 && ep_num <= 7)
				{
					usb_select_ep(ep_num);
					if (is_in)
					{
						WITHUSBHW_DEVICE->USB_TXCSRHI &= ~TXCSR_SENDSTALL;
						WITHUSBHW_DEVICE->USB_TXCSRHI |= TXCSR_CLRDATATOG;
					}
					else
					{
						WITHUSBHW_DEVICE->USB_RXCSRHI &= ~RXCSR_SENDSTALL;
						WITHUSBHW_DEVICE->USB_RXCSRHI |= RXCSR_CLRDATATOG;
					}
					usb_select_ep(0);
				}
			}
			return true;
		case 0x05: /* SET_ADDRESS */
			pending_dev_addr = (uint8_t) (setup->wValue & 0x7F);
			return true;
		case 0x06: /* GET_DESCRIPTOR */
		{
			const uint8_t desc_type = (uint8_t) (setup->wValue >> 8);
			const uint8_t desc_index = (uint8_t) (setup->wValue & 0xFF);
			switch (desc_type)
			{
			case 0x01:
				return ep0_start_tx(setup, DeviceDescrTbl[0].data,
						DeviceDescrTbl[0].size);
			case 0x02:
				if (desc_index < USBD_CONFIGCOUNT)
				{
					return ep0_start_tx(setup, ConfigDescrTbl[desc_index].data,
							ConfigDescrTbl[desc_index].size);
				}
				return false;
			case 0x03:
				if (desc_index == 0xEE && MsftStringDescr[0].size != 0)
				{
					return ep0_start_tx(setup, MsftStringDescr[0].data,
							MsftStringDescr[0].size);
				}
				else if (desc_index < usbd_get_stringsdesc_count())
				{
					return ep0_start_tx(setup, StringDescrTbl[desc_index].data,
							StringDescrTbl[desc_index].size);
				}
				return false;
			case 0x06:
				return ep0_start_tx(setup, DeviceQualifierTbl[0].data,
						DeviceQualifierTbl[0].size);
			case 0x0F:
				if (BinaryDeviceObjectStoreTbl[0].size != 0)
				{
					return ep0_start_tx(setup,
							BinaryDeviceObjectStoreTbl[0].data,
							BinaryDeviceObjectStoreTbl[0].size);
				}
				return false;
			default:
				return false;
			}
		}
		case 0x08: /* GET_CONFIGURATION */
			return ep0_send_u8(setup, current_config);
		case 0x09: /* SET_CONFIGURATION */
			current_config = (uint8_t) (setup->wValue & 0xFF);
			WITHUSBHW_DEVICE->USB_EPINTE = (1U << 0);
			for (uint8_t i = 1; i < MUSB_MAX_EPS; i++)
			{
				bulk_tx[i].busy = false;
				bulk_rx[i].busy = false;
			}
			if (current_config == 1)
			{
				usb_configure_all_endpoints();
			}
			usb_select_ep(0);
			alt_settings_reset();
			return true;
		case 0x0A: /* GET_INTERFACE */
		{
			const unsigned ifc = setup->wIndex & 0xFF;
			return ep0_send_u8(setup,
					(ifc < INTERFACE_count) ? alt_settings[ifc] : 0);
		}
		case 0x0B: /* SET_INTERFACE */
		{
			const unsigned ifc = setup->wIndex & 0xFF;
			const uint8_t alt_setting = (uint8_t) (setup->wValue & 0xFF);
			if (ifc < INTERFACE_count)
			{
				alt_settings[ifc] = alt_setting;
			}
#if WITHUSBDFU
			if (ifc == dfu_inst.iface_num)
			{
				dfu_set_interface(&dfu_inst, alt_setting);
			}
#endif
#if WITHUSBUAC && WITHUAC2
			uac2_set_interface(&uac2_voice, (uint8_t)ifc, alt_setting);
#if WITHUSBUACIN2
			uac2_set_interface(&uac2_rts, (uint8_t)ifc, alt_setting);
#endif
#endif
#if WITHUSBUAC && !WITHUAC2
			uac1_set_interface(&uac1_voice, (uint8_t)ifc, alt_setting);
#if WITHUSBUACIN2
			uac1_set_interface(&uac1_rts, (uint8_t)ifc, alt_setting);
#endif
#endif
			switch (ifc)
			{
			case INTERFACE_AUDIO_RTS: buffers_set_uacinrtsalt(alt_setting, USBD_EP_RTS_IN & 0x0F); break;
			case INTERFACE_AUDIO_MIKE: buffers_set_uacinalt(alt_setting, USBD_EP_AUDIO_IN & 0x0F); break;
			case INTERFACE_AUDIO_SPK: buffers_set_uacoutalt(alt_setting, USBD_EP_AUDIO_OUT & 0x0F); break;
			}
			return true;
		}
		} /* switch */
	}
	if (req_type == 0x20)
	{
		const uint8_t ifc = (uint8_t) (setup->wIndex & 0xFF);
#if WITHUSBDFU
		if (ifc == dfu_inst.iface_num)
		{
			return dfu_handle_class_request(setup, &dfu_inst);
		}
#endif
#if WITHUSBCDCACM
		for (unsigned offset = 0; offset < WITHUSBCDCACM_N; ++offset)
		{
			if (ifc == cdc_instances[offset].ctrl_iface
					|| ifc == cdc_instances[offset].data_iface)
			{
				return cdc_handle_class_request(setup, &cdc_instances[offset]);
			}
		}
#endif
#if WITHUSBDMSC
		if (ifc == msc_inst.iface_num)
		{
			return msc_handle_class_request(setup, &msc_inst);
		}
#endif
#if WITHUSBUAC && WITHUAC2
		if (uac2_handle_class_request(setup, &uac2_voice)) {
		    return true;
		}
#if WITHUSBUACIN2
		if (uac2_handle_class_request(setup, &uac2_rts)) {
		    return true;
		}
#endif
#endif
#if WITHUSBUAC && !WITHUAC2
		if (uac1_handle_class_request(setup, &uac1_voice)) {
		    return true;
		}
#if WITHUSBUACIN2
		if (uac1_handle_class_request(setup, &uac1_rts)) {
		    return true;
		}
#endif
#endif
		return false;
	}
	if (req_type == 0x40 && MsftStringDescr[0].size >= 18)
	{
		uint8_t vendor_code = MsftStringDescr[0].data[16];
		if (setup->bRequest == vendor_code)
		{
			if (setup->wIndex == 0x0004 && MsftCompFeatureDescr[0].size != 0)
			{
				return ep0_start_tx(setup, MsftCompFeatureDescr[0].data,
						MsftCompFeatureDescr[0].size);
			}
			if (setup->wIndex == 0x0005 && ExtOsPropDescTbl[0].size != 0)
			{
				return ep0_start_tx(setup, ExtOsPropDescTbl[0].data,
						ExtOsPropDescTbl[0].size);
			}
		}
	}
	if (req_type == 0x40 && setup->bRequest == 0x20)
	{
		if (setup->wIndex == 0x0004)
		{
			return ep0_start_tx(setup, MsftCompFeatureDescr[0].data,
					MsftCompFeatureDescr[0].size);
		}
		if (setup->wIndex == 0x0005)
		{
			const uint_fast8_t ifc = setup->wValue & 0xFF;
			if (ifc < ARRAY_SIZE(ExtOsPropDescTbl)
					&& ExtOsPropDescTbl[ifc].size != 0)
			{
				return ep0_start_tx(setup, ExtOsPropDescTbl[ifc].data,
						ExtOsPropDescTbl[ifc].size);
			}
			return false;
		}
	}
	return false;
}

static uint16_t ep0_prepare_tx_csr(void) {
    uint16_t chunk = (ep0_xfer_len > EP0_MAX_PACKET_SIZE) ? EP0_MAX_PACKET_SIZE : ep0_xfer_len;

    if (chunk > 0) {
        usb_fifo_write(0, ep0_tx_ptr, chunk);
        ep0_tx_ptr   += chunk;
        ep0_xfer_len -= chunk;
    }

    if (ep0_xfer_len == 0 && !ep0_need_zlp) {
        /* Все запрошенные данные загружены, ZLP не требуется -> завершаем DATA IN сразу */
        ep0_state = EP0_STATE_IDLE;
        return (CSR0_TXPKTRDY | CSR0_DATAEND);
    }

    ep0_state = EP0_STATE_TX;
    return CSR0_TXPKTRDY;
}

static void usb_ep0_irq_handler(void)
{
	usb_select_ep(0);
	uint16_t csr0 = MUSB_CSR0;
	if (csr0 & CSR0_SENTSTALL)
	{
		MUSB_CSR0 = 0;
		ep0_state = EP0_STATE_IDLE;
		return;
	}
	if (csr0 & CSR0_SETUPEND)
	{
		MUSB_CSR0 = CSR0_SERVICED_SETUPEND;
		ep0_state = EP0_STATE_IDLE;
		csr0 = MUSB_CSR0;
	}
	switch (ep0_state)
	{
	case EP0_STATE_IDLE:
		if (csr0 & CSR0_RXPKTRDY)
		{
			uint16_t count = (uint16_t) (WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
			if (count != 8)
			{
				MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_SENDSTALL;
				break;
			}
			usb_setup_t setup;
            usb_fifo_read(0, &setup, 8);

            bool handled = handle_setup_request(&setup);
            usb_select_ep(0); // ОБЯЗАТЕЛЬНО: handle_setup_request мог переключить EPINDEX (например, в uac1_set_interface)!

            if (!handled) {
                MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_SENDSTALL;
                ep0_state = EP0_STATE_IDLE;
                break;
            }
			if (setup.wLength == 0)
			{
				ep0_state = EP0_STATE_STATUS;
				MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_DATAEND;
			}
			else if (setup.bmRequestType & 0x80)
			{
				MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY;
				__DSB();
				uint16_t tx_flags = ep0_prepare_tx_csr();
				MUSB_CSR0 = tx_flags;
			}
			else
			{
				ep0_state = EP0_STATE_RX;
				MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY;
			}
		}
		break;
	case EP0_STATE_TX:
		if ((csr0 & CSR0_TXPKTRDY) == 0)
		{
			MUSB_CSR0 = ep0_prepare_tx_csr();
		}
		break;
	case EP0_STATE_RX:
		if (csr0 & CSR0_RXPKTRDY)
		{
			uint16_t count = (uint16_t) (WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
			if (count > ep0_xfer_len)
			{
				count = ep0_xfer_len;
			}
			if (ep0_rx_ptr != NULL && count > 0)
			{
				usb_fifo_read(0, ep0_rx_ptr, count);
				ep0_rx_ptr += count;
			}
			ep0_xfer_len -= count;
			if (ep0_xfer_len == 0 || count < EP0_MAX_PACKET_SIZE)
			{
				if (ep0_rx_done_cb != NULL)
				{
					ep0_rx_done_cb(ep0_rx_ptr - ep0_rx_total, ep0_rx_total,
							ep0_rx_done_ctx);
					ep0_rx_done_cb = NULL;
					ep0_rx_done_ctx = NULL;
				}
				ep0_state = EP0_STATE_STATUS;
				MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_DATAEND;
			}
			else
			{
				MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY;
			}
		}
		break;
	case EP0_STATE_STATUS:
		if (pending_dev_addr != 0)
		{
			WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = pending_dev_addr & 0x7F;
			__DSB();
			pending_dev_addr = 0;
		}
		ep0_state = EP0_STATE_IDLE;
		if (MUSB_CSR0 & CSR0_RXPKTRDY)
		{
			usb_ep0_irq_handler();
		}
		break;
	}
}

static uint32_t get_sr_audio48_in(void)  { return (uint32_t)dsp_get_samplerateuacin_audio48(); }
static uint32_t get_sr_audio48_out(void) { return (uint32_t)dsp_get_samplerateuacout(); }
static uint32_t get_sr_rts_in(void)      { return (uint32_t)dsp_get_samplerateuacin_rts(); }

void musb_device_init(void)
{
	MUSB_VEND0 = 0x00;
	WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = 0;
	usb_select_ep(0);
	WITHUSBHW_DEVICE->USB_TXMAXP = 64;
	WITHUSBHW_DEVICE->USB_RXMAXP = 64;
	WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
	WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
	MUSB_POWER = POWER_HSENAB | POWER_SOFTCONN;
	WITHUSBHW_DEVICE->USB_INTUSB = 0xFF;
	WITHUSBHW_DEVICE->USB_INTUSBE = INTUSB_RESET | INTUSB_SUSPEND
			| INTUSB_RESUME;
	WITHUSBHW_DEVICE->USB_EPINTF = 0xFFFFFFFF;
	WITHUSBHW_DEVICE->USB_EPINTE = (1U << 0);
#if WITHUSBDFU
	dfu_init_instance(&dfu_inst, INTERFACE_DFU_CONTROL);
#endif
#if WITHUSBCDCACM
	for (unsigned offset = 0; offset < WITHUSBCDCACM_N; ++offset)
	{
		cdc_init_instance(&cdc_instances[offset], offset);
	}
#endif
#if WITHUSBDMSC
	msc_init_instance(&msc_inst, INTERFACE_MSC_CONTROL, USBD_EP_MSC_IN,
			USBD_EP_MSC_OUT);
#endif
#if WITHUSBUAC && WITHUAC2
	uac2_init_instance(&uac2_voice,
	                   INTERFACE_AUDIO_CONTROL_MIKE,
	                   INTERFACE_AUDIO_MIKE, USBD_EP_AUDIO_IN,  UACIN_AUDIO48_DATASIZE_DMAC,  get_sr_audio48_in,  DMAC_USB_TX_initialize_UACIN48,
	                   INTERFACE_AUDIO_SPK,  USBD_EP_AUDIO_OUT, UACOUT_AUDIO48_DATASIZE_DMAC, get_sr_audio48_out, DMAC_USB_RX_initialize_UACOUT48);

	#if WITHUSBUACIN2
	uac2_init_instance(&uac2_rts,
	                   INTERFACE_AUDIO_CONTROL_RTS,
	                   INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS96_DATASIZE_DMAC,
	#if WITHRTS96
	                   get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS96,
	#elif WITHRTS192
	                   get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS192,
	#else
	                   get_sr_rts_in, NULL,
	#endif
	                   UAC2_IFACE_NONE, UAC2_EP_NONE, 0, NULL, NULL);
	#endif
#endif

#if WITHUSBUAC && !WITHUAC2
	uac1_init_instance(&uac1_voice,
	                   INTERFACE_AUDIO_CONTROL_MIKE,
	                   INTERFACE_AUDIO_MIKE, USBD_EP_AUDIO_IN,  UACIN_AUDIO48_DATASIZE_DMAC,  get_sr_audio48_in,  DMAC_USB_TX_initialize_UACIN48,
	                   INTERFACE_AUDIO_SPK,  USBD_EP_AUDIO_OUT, UACOUT_AUDIO48_DATASIZE_DMAC, get_sr_audio48_out, DMAC_USB_RX_initialize_UACOUT48);

	#if WITHUSBUACIN2
	uac1_init_instance(&uac1_rts,
	                   INTERFACE_AUDIO_CONTROL_RTS,
	                   INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS96_DATASIZE_DMAC,
	#if WITHRTS96
	                   get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS96,
	#elif WITHRTS192
	                   get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS192,
	#else
	                   get_sr_rts_in, NULL,
	#endif
	                   UAC1_IFACE_NONE, UAC1_EP_NONE, 0, NULL, NULL);
	#endif
#endif
}

void HAL_PCD_IRQHandler(PCD_HandleTypeDef *hpcd)
{
	uint8_t saved_epindex = usb_get_ep();
	uint32_t int_usb = WITHUSBHW_DEVICE->USB_INTUSB;
	uint32_t ep_intf = WITHUSBHW_DEVICE->USB_EPINTF;
	WITHUSBHW_DEVICE->USB_INTUSB = int_usb;
	WITHUSBHW_DEVICE->USB_EPINTF = ep_intf;
	if (int_usb & INTUSB_RESET)
	{
		WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = 0;
		WITHUSBHW_DEVICE->USB_EPINTE = (1U << 0);
		WITHUSBHW_DEVICE->USB_EPINTF = 0xFFFFFFFF;
		ep0_state = EP0_STATE_IDLE;
		pending_dev_addr = 0;
		usb_select_ep(0);
		WITHUSBHW_DEVICE->USB_TXMAXP = 64;
		WITHUSBHW_DEVICE->USB_RXMAXP = 64;
		WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
		WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
		for (uint8_t i = 0; i < MUSB_MAX_EPS; i++)
		{
			bulk_tx[i].busy = false;
			bulk_rx[i].busy = false;
		}
		alt_settings_reset();
		connect_hs = (POWER_HSMODE & MUSB_POWER);
#if WITHUSBUAC && WITHUAC2
		uac2_reset_state(&uac2_voice);
#if WITHUSBUACIN2
		uac2_reset_state(&uac2_rts);
#endif
#endif
#if WITHUSBUAC && !WITHUAC2
		uac1_reset_state(&uac1_voice);
#if WITHUSBUACIN2
		uac1_reset_state(&uac1_rts);
#endif
#endif
	}
	if (ep_intf & (1U << 0))
	{
		usb_ep0_irq_handler();
	}
	for (uint8_t ep = 1; ep <= 7; ep++)
	{
		if (ep_intf & (1U << ep))
		{
			usb_select_ep(ep);
			uint16_t txcsr = WITHUSBHW_DEVICE->USB_TXCSRHI;
			if (txcsr & TXCSR_SENTSTALL)
			{
				WITHUSBHW_DEVICE->USB_TXCSRHI = txcsr & ~TXCSR_SENTSTALL;
			}
			else
			{
				on_usb_ep_in_complete(ep);
			}
		}
	}
	for (uint8_t ep = 1; ep <= 7; ep++)
	{
		if (ep_intf & (1U << (ep + 16)))
		{
			usb_select_ep(ep);
			uint16_t rxcsr = WITHUSBHW_DEVICE->USB_RXCSRHI;
			if (rxcsr & RXCSR_SENTSTALL)
			{
				WITHUSBHW_DEVICE->USB_RXCSRHI = rxcsr & ~RXCSR_SENTSTALL;
			}
			else if (rxcsr & RXCSR_RXPKTRDY)
			{
				on_usb_ep_out_ready(ep);
			}
		}
	}
	usb_select_ep(saved_epindex);
}
void usbd_pipes_initialize(USBD_HandleTypeDef * pdev)
{
}

#if 0
HAL_StatusTypeDef HAL_PCD_Init(PCD_HandleTypeDef *hpcd)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_Start(PCD_HandleTypeDef *hpcd)
{
	return HAL_OK;
}
uint32_t HAL_PCD_EP_GetRxCount(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	return 0;
}
HAL_StatusTypeDef HAL_PCD_EP_Transmit(PCD_HandleTypeDef *hpcd, uint8_t ep_addr, const uint8_t *pBuf, uint32_t len)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_EP_Receive(PCD_HandleTypeDef *hpcd, uint8_t ep_addr, uint8_t *pBuf, uint32_t len)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_DevConnect(PCD_HandleTypeDef *hpcd)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_DevDisconnect(PCD_HandleTypeDef *hpcd)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_SetAddress(PCD_HandleTypeDef *hpcd, uint8_t address)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_EP_Open(PCD_HandleTypeDef *hpcd, uint8_t ep_addr,
                                  uint16_t ep_mps, uint8_t ep_type)
{
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_Close(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_EP_SetStall(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	return HAL_OK;
}
HAL_StatusTypeDef HAL_PCD_EP_ClrStall(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	return HAL_OK;
}
#endif



#if 0//CPUSTYLE_A64 || CPUSTYLE_T507


static uint32_t readl(uintptr_t addr)
{
	return * (volatile uint32_t *) addr;
}

static void writel(uint32_t value, uintptr_t addr)
{
	* (volatile uint32_t *) addr = value;
}

// https://github.com/bigtreetech/CB1-Kernel/blob/244c0fd1a2a8e7f2748b2a9ae3a84b8670465351/u-boot/drivers/usb/musb-new/sunxi.c#L178C1-L189C1

static void USBC_ConfigFIFO_Base(void)
{
	uint32_t reg_value;

    /* config usb fifo, 8kb mode */
    reg_value = readl(SYS_CFG_BASE + 0x04);
    reg_value &= ~(0x03 << 0);
    reg_value |= 0x01;
    writel(reg_value, SYS_CFG_BASE + 0x04);
}

#endif /* CPUSTYLE_A64 || CPUSTYLE_T507 */


/**
  * @brief  Set a STALL condition over an endpoint
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_SetStall(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{

  return HAL_OK;
}


/**
  * @brief  Clear a STALL condition over in an endpoint
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_ClrStall(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
  return HAL_OK;
}


/**
  * @brief  Flush an endpoint
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_Flush(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
  return HAL_OK;
}

// https://github.com/abmwine/FreeBSD-src/blob/86cb59de6f4c60abd0ea3695ebe8fac26ff0af44/sys/dev/usb/controller/musb_otg_allwinner.c
// https://github.com/abmwine/FreeBSD-src/blob/86cb59de6f4c60abd0ea3695ebe8fac26ff0af44/sys/dev/usb/controller/musb_otg.c


/**
  * @brief  USB_DevConnect : Connect the USB device by enabling Rpu
  * @param  USBx  Selected device
  * @retval HAL status
  */
HAL_StatusTypeDef  USB_DevConnect(USBOTG_TypeDef *USBx)
{
	//PRINTF("USB_DevConnect\n");

    /* Enable pullup on D+ */
	USBx->USB_GCS |= USB_GCS_SOFTC;

    return HAL_OK;
}

/**
  * @brief  USB_DevDisconnect : Disconnect the USB device by disabling Rpu
  * @param  USBx  Selected device
  * @retval HAL status
  */
HAL_StatusTypeDef  USB_DevDisconnect(USBOTG_TypeDef *USBx)
{
	//PRINTF("USB_DevDisconnect\n");

	/* Disable pullup on D+ */
	USBx->USB_GCS &= ~ USB_GCS_SOFTC;

	return HAL_OK;
}

/**
  * @brief  Initializes the PCD according to the specified
  *         parameters in the PCD_InitTypeDef and create the associated handle.
  * @param  hpcd: PCD handle
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_Init(PCD_HandleTypeDef *hpcd)
{
	//usb_struct * const pusb = & hpcd->awxx_usb;
	  USBOTG_TypeDef *USBx;
	  uint8_t i;

	  /* Check the PCD handle allocation */
	  if (hpcd == NULL)
	  {
	    return HAL_ERROR;
	  }

	  USBx = hpcd->Instance;

	  if (hpcd->State == HAL_PCD_STATE_RESET)
	  {
	    /* Allocate lock resource and initialize it */
	    hpcd->Lock = HAL_UNLOCKED;

	#if (USE_HAL_PCD_REGISTER_CALLBACKS == 1U)
	    hpcd->SOFCallback = HAL_PCD_SOFCallback;
	    hpcd->SetupStageCallback = HAL_PCD_SetupStageCallback;
	    hpcd->ResetCallback = HAL_PCD_ResetCallback;
	    hpcd->SuspendCallback = HAL_PCD_SuspendCallback;
	    hpcd->ResumeCallback = HAL_PCD_ResumeCallback;
	    hpcd->ConnectCallback = HAL_PCD_ConnectCallback;
	    hpcd->DisconnectCallback = HAL_PCD_DisconnectCallback;
	    hpcd->DataOutStageCallback = HAL_PCD_DataOutStageCallback;
	    hpcd->DataInStageCallback = HAL_PCD_DataInStageCallback;
	    hpcd->ISOOUTIncompleteCallback = HAL_PCD_ISOOUTIncompleteCallback;
	    hpcd->ISOINIncompleteCallback = HAL_PCD_ISOINIncompleteCallback;
	    hpcd->LPMCallback = HAL_PCDEx_LPM_Callback;
	    hpcd->BCDCallback = HAL_PCDEx_BCD_Callback;

	    if (hpcd->MspInitCallback == NULL)
	    {
	      hpcd->MspInitCallback = HAL_PCD_MspInit;
	    }

	    /* Init the low level hardware */
	    hpcd->MspInitCallback(hpcd);
	#else
	    /* Init the low level hardware : GPIO, CLOCK, NVIC... */
	    HAL_PCD_MspInit(hpcd);
	#endif /* (USE_HAL_PCD_REGISTER_CALLBACKS) */
	  }
	  musb_device_init();
	  hpcd->State = HAL_PCD_STATE_BUSY;

	  /* Disable DMA mode for FS instance */
//	  if ((USBx->CID & (0x1U << 8)) == 0U)
//	  {
//	    hpcd->Init.dma_enable = 0U;
//	  }

	  /* Disable the Interrupts */
	  __HAL_PCD_DISABLE(hpcd);

	  /*Init the Core (common init.) */
//	  if (USB_CoreInit(USBx, hpcd->Init) != HAL_OK)
//	  {
//	    hpcd->State = HAL_PCD_STATE_ERROR;
//	    return HAL_ERROR;
//	  }
#if 0
		if (1)
		{
			// Endpoints configuration test
			usb_set_eprx_interrupt_enable(pusb, 0xFFFF);
			usb_set_eptx_interrupt_enable(pusb, 0xFFFF);
			const unsigned epn = aw_log2(usb_get_eptx_interrupt_enable(pusb));
			pusb->lastepn = epn - 1;	// последний номер EP, который можно использовать
			PRINTF("USB device: %u endpoints, IN/OUT EP%u..EP%u and EP0\n", epn, epn - 1, 1);
			usb_clear_eprx_interrupt_enable(pusb, 0xFFFF);
			usb_clear_eptx_interrupt_enable(pusb, 0xFFFF);
		}
		if (1)
		{
			// USB embeddded DMA configuration test
			usb_set_dma_interrupt_enable(pusb, UINT32_C(0xFFFFFFFF));
			WITHUSBHW_DEVICE->USB_DMA_INTE |= UINT32_C(0xFFFFFFFF);
			const unsigned dman = aw_log2(WITHUSBHW_DEVICE->USB_DMA_INTE & 0xFFFF);
			PRINTF("USB device DMA: %u channels (USB_DMA_INTE=%08X)\n", dman, (unsigned) WITHUSBHW_DEVICE->USB_DMA_INTE);
			usb_clear_dma_interrupt_enable(pusb, UINT32_C(0xFFFFFFFF));
			WITHUSBHW_DEVICE->USB_DMA_INTE = 0;
//			memset32(WITHUSBHW_DEVICE->USB_DMA, ~0, sizeof WITHUSBHW_DEVICE->USB_DMA);
//			printhex32(0, WITHUSBHW_DEVICE->USB_DMA, sizeof WITHUSBHW_DEVICE->USB_DMA);
			ASSERT(dmapipes_count <= dman);
		}
#endif
	  /* Force Device Mode*/
//	  (void)USB_SetCurrentMode(USBx, USB_DEVICE_MODE);
//
//	  /* Init endpoints structures */
//	  for (i = 0U; i < (pusb->lastepn + 1); ++ i)
//	  {
//	    /* Init ep structure */
//	    hpcd->IN_ep[i].is_in = 1U;
//	    hpcd->IN_ep[i].num = i;
//	    //hpcd->IN_ep[i].tx_fifo_num = i;
//	    /* Control until ep is activated */
//	    hpcd->IN_ep[i].type = EP_TYPE_CTRL;
//	    hpcd->IN_ep[i].maxpacket = 0U;
//	    hpcd->IN_ep[i].xfer_buff = 0U;
//	    hpcd->IN_ep[i].xfer_len = 0U;
//	  }
//
//	  for (i = 0U; i < (pusb->lastepn + 1); ++ i)
//	  {
//	    hpcd->OUT_ep[i].is_in = 0U;
//	    hpcd->OUT_ep[i].num = i;
//	    /* Control until ep is activated */
//	    hpcd->OUT_ep[i].type = EP_TYPE_CTRL;
//	    hpcd->OUT_ep[i].maxpacket = 0U;
//	    hpcd->OUT_ep[i].xfer_buff = 0U;
//	    hpcd->OUT_ep[i].xfer_len = 0U;
//	  }

	  /* Init Device */
//	  if (USB_DevInit(USBx, hpcd->Init) != HAL_OK)
//	  {
//	    hpcd->State = HAL_PCD_STATE_ERROR;
//	    return HAL_ERROR;
//	  }

	  hpcd->USB_Address = 0U;
	  hpcd->State = HAL_PCD_STATE_READY;

	  /* Activate LPM */
//	  if (hpcd->Init.lpm_enable == 1U)
//	  {
//	    (void)HAL_PCDEx_ActivateLPM(hpcd);
//	  }

	  (void)USB_DevDisconnect(USBx);

	  return HAL_OK;
}

/**
  * @brief  DeInitializes the PCD peripheral.
  * @param  hpcd: PCD handle
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_DeInit(PCD_HandleTypeDef *hpcd)
{
	  return HAL_OK;
}

/**
  * @}
  */
#define USB_SPEED_UNK        0
#define USB_SPEED_HS        1
#define USB_SPEED_FS        2
#define USB_SPEED_LS        3

#if WITHUSBDEV_HSDESC
	#define USB0_SPEED 				USB_SPEED_HS
#else /* WITHUSBDEV_HSDESC */
	#define USB0_SPEED 				USB_SPEED_FS
#endif /* WITHUSBDEV_HSDESC */


static void usb_high_speed_enable(void)
{
	WITHUSBHW_DEVICE->USB_GCS |= (UINT32_C(1) << 5);	// HSEN;
}

static void usb_high_speed_disable(void)
{
	WITHUSBHW_DEVICE->USB_GCS &= ~ (UINT32_C(1) << 5);	// HSEN;
}

/**
  * @brief  Start The USB OTG Device.
  * @param  hpcd: PCD handle
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_Start(PCD_HandleTypeDef *hpcd)
{
//  __HAL_LOCK(hpcd);
	//pusb_struct pusb = & hpcd->awxx_usb;

	//usb_struct_init(pusb);

	if (USB0_SPEED==USB_SPEED_FS)
		usb_high_speed_disable();
	else
		usb_high_speed_enable();

	USB_DevConnect (hpcd->Instance);
//  __HAL_PCD_ENABLE(hpcd);
//  __HAL_UNLOCK(hpcd);
  return HAL_OK;
}

/**
  * @brief  Stop The USB OTG Device.
  * @param  hpcd: PCD handle
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_Stop(PCD_HandleTypeDef *hpcd)
{
////  __HAL_LOCK(hpcd);
////  __HAL_PCD_DISABLE(hpcd);
//  USB_StopDevice(hpcd->Instance);
//  USB_DevDisconnect (hpcd->Instance);
//	//musb2_stop(& hpcd->awxx_usb);
////  __HAL_UNLOCK(hpcd);
  return HAL_OK;
}

/**
  * @brief  Open and configure an endpoint.
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @param  ep_mps endpoint max packet size
  * @param  ep_type endpoint type
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_Open(PCD_HandleTypeDef *hpcd, uint8_t ep_addr,
                                  uint16_t ep_mps, uint8_t ep_type)
{
	  return HAL_OK;
}

/**
  * @brief  Deactivate an endpoint.
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_Close(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
  return HAL_OK;
}


/**
  * @brief  Receive an amount of data.
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @param  pBuf pointer to the reception buffer
  * @param  len amount of data to be received
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_Receive(PCD_HandleTypeDef *hpcd, uint8_t ep_addr, uint8_t *pBuf, uint32_t len)
{
  return HAL_OK;
}

/**
  * @brief  Send an amount of data
  * @param  hpcd PCD handle
  * @param  ep_addr endpoint address
  * @param  pBuf pointer to the transmission buffer
  * @param  len amount of data to be sent
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_EP_Transmit(PCD_HandleTypeDef *hpcd, uint8_t ep_addr, const uint8_t *pBuf, uint32_t len)
{
	  return HAL_OK;
}

uint32_t HAL_PCD_EP_GetRxCount(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	return 0;//hpcd->OUT_ep [ep_addr & EP_ADDR_MSK].xfer_count;
}


/**
  * @brief  Set the USB Device address.
  * @param  hpcd PCD handle
  * @param  address new device address
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_PCD_SetAddress(PCD_HandleTypeDef *hpcd, uint8_t address)
{
//  //__HAL_LOCK(hpcd);
//  hpcd->USB_Address = address;
//  //(void)USB_SetDevAddress(hpcd->Instance, address);
//  usb_set_dev_addr(& hpcd->awxx_usb, address);
//  //__HAL_UNLOCK(hpcd);
//
  return HAL_OK;
}

#endif

