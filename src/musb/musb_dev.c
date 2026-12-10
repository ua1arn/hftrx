/*
 * musb_dev.c
 * Allwinner MUSB Device core driver (context musb_dev_t + HAL_PCD)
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
#include "musb_dev.h"

#if WITHUSBCDCACM
#include "musb_cdc.h"
#endif
#if WITHUSBDMSC
#include "musb_msc.h"
#endif
#if WITHUSBDFU
#include "musb_dfu.h"
#endif
#if WITHUSBUAC && !WITHUAC2
#include "musb_uac1.h"
#endif
#if WITHUSBUAC && WITHUAC2
#include "musb_uac2.h"
#endif
#if WITHUSBCDCNCM
#include "musb_ncm.h"
#endif


#include <string.h>

/* Byte-level access to USB_GCS (0x040) via instance register pointer */
#define MUSB_POWER(regs)    (*((volatile uint8_t *)((uintptr_t)&(regs)->USB_GCS + 0)))
#define MUSB_DEVCTL(regs)   (*((volatile uint8_t *)((uintptr_t)&(regs)->USB_GCS + 1)))
#define MUSB_EPINDEX(regs)  (*((volatile uint8_t *)((uintptr_t)&(regs)->USB_GCS + 2)))
#define MUSB_VEND0(regs)    (*((volatile uint8_t *)((uintptr_t)&(regs)->USB_GCS + 3)))

#define MUSB_CSR0(regs)     ((regs)->USB_TXCSRHI)

/* CSR0 bits */
#define CSR0_RXPKTRDY           (1U << 0)
#define CSR0_TXPKTRDY           (1U << 1)
#define CSR0_SENTSTALL          (1U << 2)
#define CSR0_DATAEND            (1U << 3)
#define CSR0_SETUPEND           (1U << 4)
#define CSR0_SENDSTALL          (1U << 5)
#define CSR0_SERVICED_RXPKTRDY  (1U << 6)
#define CSR0_SERVICED_SETUPEND  (1U << 7)

/* POWER bits */
#define POWER_SUSPENDM      (1U << 0)
#define POWER_SUSPEND       (1U << 1)
#define POWER_RESUME        (1U << 2)
#define POWER_RESET         (1U << 3)
#define POWER_HSMODE        (1U << 4)
#define POWER_HSENAB        (1U << 5)
#define POWER_SOFTCONN      (1U << 6)
#define POWER_ISOUPDATE     (1U << 7)

// USB_GCS bits
//#define	MUSB2_REG_POWER 0x0001		/* power register */
#define	USB_GCS_SUSPM_ENA 	(UINT32_C(1) << 0)	// 0 SuspendMEn
#define	USB_GCS_SUSPMODE 	(UINT32_C(1) << 1)	// 1 SuspendM
#define	USB_GCS_RESUME 		(UINT32_C(1) << 2)	// 2 Resume
#define	USB_GCS_RESET 		(UINT32_C(1) << 3)	// 3 Reset
#define	USB_GCS_HSMODE 		(UINT32_C(1) << 4)	// 4 HSFLAG
#define	USB_GCS_HSENAB 		(UINT32_C(1) << 5)	// 5 HSEN
#define	USB_GCS_SOFTC 		(UINT32_C(1) << 6)	// 6 SoftConn
#define	USB_GCS_ISOUPD 		(UINT32_C(1) << 7)	// 7 IsoUpdateEn

/* USB_INTUSB / USB_INTUSBE bits */
#define INTUSB_SUSPEND      (1U << 0)
#define INTUSB_RESUME       (1U << 1)
#define INTUSB_RESET        (1U << 2)
#define INTUSB_SOF          (1U << 3)

/* TXCSR bits */
#define TXCSR_TXPKTRDY      (1U << 0)
#define TXCSR_FIFONOTEMP    (1U << 1)
#define TXCSR_UNDERRUN      (1U << 2)
#define TXCSR_FLUSHFIFO     (1U << 3)
#define TXCSR_SENDSTALL     (1U << 4)
#define TXCSR_SENTSTALL     (1U << 5)
#define TXCSR_CLRDATATOG    (1U << 6)
#define TXCSR_DMAREQMODE    (1U << 10)
#define TXCSR_DMAREQENAB    (1U << 12)
#define TXCSR_MODE          (1U << 13)
#define TXCSR_ISO           (1U << 14)
#define TXCSR_AUTOSET       (1U << 15)

/* RXCSR bits */
#define RXCSR_RXPKTRDY      (1U << 0)
#define RXCSR_OVERRUN       (1U << 2)
#define RXCSR_DATAERROR     (1U << 3)
#define RXCSR_FLUSHFIFO     (1U << 4)
#define RXCSR_SENDSTALL     (1U << 5)
#define RXCSR_SENTSTALL     (1U << 6)
#define RXCSR_CLRDATATOG    (1U << 7)
#define RXCSR_DMAREQMODE    (1U << 11)
#define RXCSR_DMAREQENAB    (1U << 13)
#define RXCSR_ISO           (1U << 14)
#define RXCSR_AUTOCLEAR     (1U << 15)

typedef enum
{
	EP0_STATE_IDLE = 0, EP0_STATE_TX, EP0_STATE_TX_DEFERRED, EP0_STATE_RX, EP0_STATE_STATUS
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
	usb_ep_unstall_cb_t unstall_cb;
	void *unstall_ctx;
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

/* Unified USB Device controller context structure */
struct musb_dev {
    USBOTG_TypeDef   *regs;
    uint8_t           pending_dev_addr;
    uint8_t           current_config;
    uint8_t           connect_hs;
    uint8_t           alt_settings[INTERFACE_count];

    /* EP0 state machine */
    ep0_state_t       ep0_state;
    const uint8_t    *ep0_tx_ptr;
    uint8_t          *ep0_rx_ptr;
    uint16_t          ep0_xfer_len;
    uint16_t          ep0_rx_total;
    uint16_t          ep0_deferred_wlength;
    bool              ep0_need_zlp;
    ep0_rx_done_cb_t  ep0_rx_done_cb;
    void             *ep0_rx_done_ctx;
    uint8_t           ep0_ctrl_buf[64];

    /* Endpoints state */
    bulk_tx_state_t   bulk_tx[MUSB_MAX_EPS];
    bulk_rx_state_t   bulk_rx[MUSB_MAX_EPS];
    uint8_t           ep_tx_type[MUSB_MAX_EPS];
    uint8_t           ep_rx_type[MUSB_MAX_EPS];
    uint8_t           ep_tx_dma_ch[MUSB_MAX_EPS];
    uint8_t           ep_rx_dma_ch[MUSB_MAX_EPS];

    /* Intrusive linked list of registered USB functions */
    musb_func_node_t *func_list_head;
    musb_func_node_t *func_list_tail;
};

/* Default static instance and active context pointer */
static musb_dev_t g_musb_dev0;
static musb_dev_t *volatile g_active_dev = &g_musb_dev0;

musb_dev_t *musb_get_default_dev(void)
{
	return g_active_dev;
}

static void alt_settings_reset(musb_dev_t *dev)
{
	memset(dev->alt_settings, 0, sizeof(dev->alt_settings));
}

uint8_t musb_get_current_config(void)
{
	return g_active_dev->current_config;
}

bool musb_is_high_speed(void)
{
	return g_active_dev->connect_hs != 0;
}

void musb_register_function(musb_dev_t *dev, musb_func_node_t *node,
                            const musb_func_vtable_t *vtable, void *ctx)
{
    if (dev == NULL || node == NULL || vtable == NULL)
    {
        return;
    }

    /* Prevent duplicate insertion if re-initialized */
    for (const musb_func_node_t *cur = dev->func_list_head; cur != NULL; cur = cur->next)
    {
        if (cur == node)
        {
            node->vtable = vtable;
            node->ctx    = ctx;
            return;
        }
    }

    node->vtable = vtable;
    node->ctx    = ctx;
    node->next   = NULL;

    if (dev->func_list_tail != NULL)
    {
        dev->func_list_tail->next = node;
    }
    else
    {
        dev->func_list_head = node;
    }
    dev->func_list_tail = node;
}

static void usb_configure_all_endpoints(musb_dev_t *dev)
{
    uint16_t fifo_addr = EP0_MAX_PACKET_SIZE; /* Start after EP0 FIFO (64 bytes) */

    for (musb_func_node_t *node = dev->func_list_head; node != NULL; node = node->next)
    {
        if (node->vtable != NULL && node->vtable->configure_endpoints != NULL)
        {
            node->vtable->configure_endpoints(&fifo_addr, node->ctx);
        }
    }
    PRINTF("usb_configure_all_endpoints: total fifo_addr = %u\n", (unsigned)fifo_addr);
}

static void usb_notify_all_set_interface(musb_dev_t *dev, uint8_t iface_num, uint8_t alt_setting)
{
    for (musb_func_node_t *node = dev->func_list_head; node != NULL; node = node->next)
    {
        if (node->vtable != NULL && node->vtable->set_interface != NULL)
        {
            node->vtable->set_interface(iface_num, alt_setting, node->ctx);
        }
    }
}

static bool usb_dispatch_class_request(musb_dev_t *dev, const usb_setup_t *setup)
{
    for (musb_func_node_t *node = dev->func_list_head; node != NULL; node = node->next)
    {
        if (node->vtable != NULL && node->vtable->handle_class_request != NULL)
        {
            if (node->vtable->handle_class_request(setup, node->ctx))
            {
                return true;
            }
        }
    }
    return false;
}

static void usb_reset_all_functions(musb_dev_t *dev)
{
    for (musb_func_node_t *node = dev->func_list_head; node != NULL; node = node->next)
    {
        if (node->vtable != NULL && node->vtable->reset != NULL)
        {
            node->vtable->reset(node->ctx);
        }
    }
}

uint8_t musb_get_alt_setting(uint8_t iface_num)
{
	musb_dev_t * const dev = g_active_dev;
	return (iface_num < INTERFACE_count) ? dev->alt_settings[iface_num] : 0;
}

static uint32_t make_fifo_cfg(uint32_t addr_bytes, uint32_t sz_code,
		uint32_t double_buf)
{
	return ((((uint32_t)(addr_bytes) >> 3) << 16)

			| ((double_buf) ? (1U << 4) : 0U) | ((sz_code) & 0x0FU));
}

static void usb_select_ep(musb_dev_t *dev, uint8_t ep_num)
{
	MUSB_EPINDEX(dev->regs) = ep_num;
	if (MUSB_EPINDEX(dev->regs) == ep_num)
	{
		return;
	}

	const hwtimcountfast_t t0 = timestamp_get_delta(0);
	const hwtimcountfast_t dt = timestamp_get_ms(1);
	do
	{
		if (MUSB_EPINDEX(dev->regs) == ep_num)
		{
			break;
		}
	} while (timestamp_get_delta(t0) < dt);
}
void usb_ep_set_embedded_dma(uint8_t ep_num, uint8_t tx_dma_ch, uint8_t rx_dma_ch)
{
	musb_dev_t * const dev = g_active_dev;
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS)
	{
		return;
	}

	dev->ep_tx_dma_ch[ep_num] = tx_dma_ch;
	dev->ep_rx_dma_ch[ep_num] = rx_dma_ch;
}

static void usb_fifo_read(musb_dev_t *dev, uint8_t ep_num, void *buf, uint16_t len)
{
	const uint32_t saved_gcs = dev->regs->USB_GCS;
	if (saved_gcs & (1U << 24))
	{
		dev->regs->USB_GCS = saved_gcs & ~(1U << 24);
	}

	uint8_t *dst = (uint8_t *)buf;
	volatile uint32_t * const fifo  = &dev->regs->USB_EPFIFO[ep_num];
	volatile uint8_t  * const fifo8 = (volatile uint8_t *)fifo;

	while (len >= 4)
	{
		const uint32_t word = *fifo;
		dst[0] = (uint8_t)(word >> 0);
		dst[1] = (uint8_t)(word >> 8);
		dst[2] = (uint8_t)(word >> 16);
		dst[3] = (uint8_t)(word >> 24);
		dst += 4;
		len -= 4;
	}
	while (len > 0)
	{
		*dst++ = *fifo8;
		--len;
	}

	if (saved_gcs & (1U << 24))
	{
		dev->regs->USB_GCS |= (1U << 24);
	}
}

static void usb_fifo_write(musb_dev_t *dev, uint8_t ep_num, const void *buf, uint16_t len)
{
	const uint32_t saved_gcs = dev->regs->USB_GCS;
	if (saved_gcs & (1U << 24))
	{
		dev->regs->USB_GCS = saved_gcs & ~(1U << 24);
	}

	const uint8_t *src = (const uint8_t *)buf;
	volatile uint32_t * const fifo  = &dev->regs->USB_EPFIFO[ep_num];
	volatile uint8_t  * const fifo8 = (volatile uint8_t *)fifo;

	while (len >= 4)
	{
		*fifo = (uint32_t)src[0] | ((uint32_t)src[1] << 8)

		      | ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
		src += 4;
		len -= 4;
	}
	while (len > 0)
	{
		*fifo8 = *src++;
		--len;
	}

	if (saved_gcs & (1U << 24))
	{
		dev->regs->USB_GCS |= (1U << 24);
	}
}

static uint8_t usb_get_ep(musb_dev_t *dev)
{
	return MUSB_EPINDEX(dev->regs) & 0x0F;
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

uint16_t musb_fifo_alloc_next(uint16_t current_addr, uint16_t max_pkt_size,
		bool is_dpb)
{
	const uint32_t GRANULATION = 8;
	const uint32_t fifosize = GRANULATION
			<< aw_log2((max_pkt_size + (GRANULATION - 1)) / GRANULATION);
	return (uint16_t)(current_addr + (is_dpb ? 2U : 1U) * fifosize);
}

void usb_ep_in_open_dma(uint8_t ep_num, uint16_t max_pkt_size,
		uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso,
		bool is_dpb)
{
	musb_dev_t * const dev = g_active_dev;
	USBOTG_TypeDef * const regs = dev->regs;

	usb_select_ep(dev, ep_num);

	dev->ep_tx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
	regs->USB_TXMAXP = max_pkt_size;
	regs->USB_TXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code,
			is_dpb ? 1U : 0U);

	regs->USB_EPINTE &= ~(1U << ep_num);
	regs->USB_EPINTF = (1U << ep_num);

	volatile uint8_t * const txcsrh =
			(volatile uint8_t *)((uintptr_t)&regs->USB_TXCSRHI + 1);
	*txcsrh = 0x20U | (is_iso ? 0x40U : 0x00U);

	uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO
			| (is_iso ? TXCSR_ISO : 0U);
	regs->USB_TXCSRHI = csr;
	regs->USB_TXCSRHI = csr;

	csr = TXCSR_MODE | (is_iso ? TXCSR_ISO : 0U) | TXCSR_AUTOSET
			| TXCSR_DMAREQENAB;
	regs->USB_TXCSRHI = csr;
}

void usb_ep_out_open_dma(uint8_t ep_num, uint16_t max_pkt_size,
		uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso,
		bool is_dpb)
{
	musb_dev_t * const dev = g_active_dev;
	USBOTG_TypeDef * const regs = dev->regs;

	usb_select_ep(dev, ep_num);

	dev->ep_rx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
	regs->USB_RXMAXP = max_pkt_size;
	regs->USB_RXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code,
			is_dpb ? 1U : 0U);

	regs->USB_EPINTE &= ~(1U << (ep_num + 16));
	regs->USB_EPINTF = (1U << (ep_num + 16));

	uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO
			| (is_iso ? RXCSR_ISO : 0U);
	regs->USB_RXCSRHI = csr;
	regs->USB_RXCSRHI = csr;

	csr = (is_iso ? RXCSR_ISO : 0U) | RXCSR_AUTOCLEAR | RXCSR_DMAREQENAB;
	regs->USB_RXCSRHI = csr;
}

void usb_ep_in_open(uint8_t ep_num, uint16_t max_pkt_size,
		uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso)
{
	musb_dev_t * const dev = g_active_dev;
	USBOTG_TypeDef * const regs = dev->regs;

	usb_select_ep(dev, ep_num);

	dev->ep_tx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
	regs->USB_TXMAXP = max_pkt_size;
	regs->USB_TXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code, false);

	volatile uint8_t * const txcsrh =
			(volatile uint8_t *)((uintptr_t)&regs->USB_TXCSRHI + 1);
	*txcsrh = 0x20U | (is_iso ? 0x40U : 0x00U);

	const uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO
			| (is_iso ? TXCSR_ISO : 0U);
	regs->USB_TXCSRHI = csr;
	regs->USB_TXCSRHI = csr;

	regs->USB_EPINTE |= (1U << ep_num);
	regs->USB_EPINTF = (1U << ep_num);
}

void usb_ep_out_open(uint8_t ep_num, uint16_t max_pkt_size,
		uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso)
{
	musb_dev_t * const dev = g_active_dev;
	USBOTG_TypeDef * const regs = dev->regs;

	usb_select_ep(dev, ep_num);

	dev->ep_rx_type[ep_num] = is_iso ? USBD_EP_TYPE_ISOC : USBD_EP_TYPE_BULK;
	regs->USB_RXMAXP = max_pkt_size;
	regs->USB_RXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code, false);

	uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO;
	if (is_iso)
	{
		csr |= RXCSR_ISO;
	}
	regs->USB_RXCSRHI = csr;
	regs->USB_RXCSRHI = csr;

	regs->USB_EPINTE |= (1U << (ep_num + 16));
	regs->USB_EPINTF = (1U << (ep_num + 16));
}

bool ep0_start_rx(const usb_setup_t *setup, void *buf, uint16_t max_len,
		ep0_rx_done_cb_t cb, void *ctx)
{
	musb_dev_t * const dev = g_active_dev;
	if (setup->wLength > max_len)
	{
		return false;
	}
	dev->ep0_rx_ptr = (uint8_t *)buf;
	dev->ep0_xfer_len = setup->wLength;
	dev->ep0_rx_total = setup->wLength;
	dev->ep0_rx_done_cb = cb;
	dev->ep0_rx_done_ctx = ctx;
	return true;
}

bool ep0_start_tx(const usb_setup_t *setup, const void *data, uint16_t len)
{
	musb_dev_t * const dev = g_active_dev;
	dev->ep0_tx_ptr = (const uint8_t *)data;
	dev->ep0_xfer_len = ulmin16(setup->wLength, len);
	dev->ep0_need_zlp = (dev->ep0_xfer_len < setup->wLength)
			&& ((dev->ep0_xfer_len % EP0_MAX_PACKET_SIZE) == 0);
	return true;
}

bool ep0_start_tx_deferred(const usb_setup_t *setup)
{
	musb_dev_t * const dev = g_active_dev;
	dev->ep0_deferred_wlength = setup->wLength;
	dev->ep0_state            = EP0_STATE_TX_DEFERRED;
	return true;
}

static uint16_t ep0_prepare_tx_csr(musb_dev_t *dev)
{
	const uint16_t chunk = (dev->ep0_xfer_len > EP0_MAX_PACKET_SIZE)
	                     ? EP0_MAX_PACKET_SIZE
	                     : dev->ep0_xfer_len;
	if (chunk > 0)
	{
		usb_fifo_write(dev, 0, dev->ep0_tx_ptr, chunk);
		dev->ep0_tx_ptr   += chunk;
		dev->ep0_xfer_len -= chunk;
	}
	if (dev->ep0_xfer_len == 0 && !dev->ep0_need_zlp)
	{
		dev->ep0_state = EP0_STATE_IDLE;
		return (CSR0_TXPKTRDY | CSR0_DATAEND);
	}
	dev->ep0_state = EP0_STATE_TX;
	return CSR0_TXPKTRDY;
}

static LCLSPINLOCK_t ep0_lock = IRQLSPINLOCK_INIT;

void ep0_complete_deferred_tx(const void *data, uint16_t len)
{
	musb_dev_t * const dev = g_active_dev;
	if (dev == NULL)
	{
		return;
	}

	/* Protect EP0 registers against concurrent USB IRQ */
    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&ep0_lock, &oldIrql, CATSYS_IRQL);
	if (dev->ep0_state == EP0_STATE_TX_DEFERRED)
	{
		USBOTG_TypeDef * const regs = dev->regs;
		const uint8_t saved_ep = usb_get_ep(dev);

		dev->ep0_tx_ptr   = (const uint8_t *)data;
		dev->ep0_xfer_len = ulmin16(dev->ep0_deferred_wlength, len);
		dev->ep0_need_zlp = (dev->ep0_xfer_len < dev->ep0_deferred_wlength)
		                    && ((dev->ep0_xfer_len % EP0_MAX_PACKET_SIZE) == 0);

		usb_select_ep(dev, 0);
		const uint16_t tx_flags = ep0_prepare_tx_csr(dev);
		MUSB_CSR0(regs) = tx_flags;

		usb_select_ep(dev, saved_ep);
	}
    IRQLSPIN_UNLOCK(&ep0_lock, oldIrql);
}

bool ep0_send_u8(const usb_setup_t *setup, uint8_t val)
{
	musb_dev_t * const dev = g_active_dev;
	dev->ep0_ctrl_buf[0] = val;
	return ep0_start_tx(setup, dev->ep0_ctrl_buf, 1);
}

void usb_ep_in_halt(uint8_t ep_num, usb_ep_unstall_cb_t cb, void *ctx)
{
	musb_dev_t * const dev = g_active_dev;
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS)
	{
		return;
	}

	USBOTG_TypeDef * const regs = dev->regs;
	const uint8_t saved_ep = usb_get_ep(dev);

	bulk_tx_state_t * const tx = &dev->bulk_tx[ep_num];
	tx->busy        = false;
	tx->rem_len     = 0;
	tx->need_zlp    = false;
	tx->unstall_cb  = cb;
	tx->unstall_ctx = ctx;

	usb_select_ep(dev, ep_num);
	regs->USB_TXCSRHI |= TXCSR_SENDSTALL;

	usb_select_ep(dev, saved_ep);
}

static void on_usb_ep_in_complete(musb_dev_t *dev, uint8_t ep_num)
{
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS)
	{
		return;
	}
	bulk_tx_state_t * const tx = &dev->bulk_tx[ep_num];

	if (!tx->busy)
	{
		return;
	}

	USBOTG_TypeDef * const regs = dev->regs;
	usb_select_ep(dev, ep_num);

	if (regs->USB_TXCSRHI & TXCSR_TXPKTRDY)
	{
		return;
	}

	if (tx->rem_len > 0)
	{
		const uint16_t chunk = (tx->rem_len > tx->mps) ? tx->mps : (uint16_t)tx->rem_len;
		usb_fifo_write(dev, ep_num, tx->ptr, chunk);
		tx->ptr     += chunk;
		tx->rem_len -= chunk;

		uint16_t csr = regs->USB_TXCSRHI;
		csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
		csr |= TXCSR_MODE | TXCSR_TXPKTRDY;
		regs->USB_TXCSRHI = csr;
		return;
	}

	if (tx->need_zlp)
	{
		tx->need_zlp = false;
		uint16_t csr = regs->USB_TXCSRHI;
		csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
		csr |= TXCSR_MODE | TXCSR_TXPKTRDY;
		regs->USB_TXCSRHI = csr;
		return;
	}

	tx->busy = false;
	if (tx->done_cb != NULL)
	{
		tx->done_cb(ep_num, tx->total_len, tx->done_ctx);
	}
}

static void on_usb_ep_out_ready(musb_dev_t *dev, uint8_t ep_num)
{
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS)
	{
		return;
	}
	bulk_rx_state_t * const rx = &dev->bulk_rx[ep_num];

	if (!rx->busy || rx->buf == NULL)
	{
		return;
	}

	USBOTG_TypeDef * const regs = dev->regs;
	usb_select_ep(dev, ep_num);
	uint16_t csr = regs->USB_RXCSRHI;
	if ((csr & RXCSR_RXPKTRDY) == 0)
	{
		return;
	}

	const uint8_t dma_ch = dev->ep_rx_dma_ch[ep_num];
	if (dma_ch != MUSB_USB_DMA_NONE && (regs->USB_DMA[dma_ch].CHAN_CFG & (1U << 31)))
	{
		const uint16_t count = (uint16_t)(regs->USB_RXCOUNT & 0x1FFFU);
		if (count >= rx->mps)
		{
			return;
		}

		const hwtimcountfast_t t0 = timestamp_get_delta(0);
		const hwtimcountfast_t dt = timestamp_get_ms(1);
		do
		{
			if (!(regs->USB_DMA[dma_ch].CHAN_CFG & (1U << 31)))
			{
				break;
			}
			if ((regs->USB_RXCOUNT & 0x1FFFU) == 0)
			{
				break;
			}
		} while (timestamp_get_delta(t0) < dt);

		regs->USB_DMA[dma_ch].CHAN_CFG = 0;
		regs->USB_DMA_INTE &= ~(1U << dma_ch);
		regs->USB_DMA_INTS  =  (1U << dma_ch);

		const uint32_t rem = regs->USB_DMA[dma_ch].RESIDUAL_BC & 0x3FFFFU;
		rx->received = (rem <= rx->max_len) ? (rx->max_len - rem) : 0;

		csr &= ~(RXCSR_RXPKTRDY | RXCSR_AUTOCLEAR | RXCSR_DMAREQENAB | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
		regs->USB_RXCSRHI = csr;

		if (rx->received > 0)
		{
			dcache_invalidate((uintptr_t)rx->buf, rx->received);
		}
		rx->busy = false;
		if (rx->done_cb != NULL)
		{
			rx->done_cb(ep_num, rx->buf, rx->received, rx->done_ctx);
		}
		return;
	}

	const uint16_t count   = (uint16_t)(regs->USB_RXCOUNT & 0x1FFFU);
	const uint32_t space   = rx->max_len - rx->received;
	const uint16_t to_read = (count > space) ? (uint16_t)space : count;
	if (to_read > 0)
	{
		usb_fifo_read(dev, ep_num, rx->buf + rx->received, to_read);
		rx->received += to_read;
	}

	const bool is_iso = (dev->ep_rx_type[ep_num] == USBD_EP_TYPE_ISOC);
	csr &= ~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
	regs->USB_RXCSRHI = csr;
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
	musb_dev_t * const dev = g_active_dev;
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || dev->bulk_tx[ep_num].busy)
	{
		return false;
	}

	USBOTG_TypeDef * const regs = dev->regs;
	const uint8_t saved_ep = usb_get_ep(dev);

	usb_select_ep(dev, ep_num);
	const uint16_t mps = regs->USB_TXMAXP;
	if (mps == 0)
	{
		usb_select_ep(dev, saved_ep);
		return false;
	}

	bulk_tx_state_t * const tx = &dev->bulk_tx[ep_num];
	const uint16_t raw_mps = mps & 0x07FFU;

	tx->ptr       = (const uint8_t *)data;
	tx->rem_len   = len;
	tx->total_len = len;
	tx->mps       = raw_mps;
	tx->need_zlp  = auto_zlp && (len > 0) && ((len % raw_mps) == 0);
	tx->done_cb   = cb;
	tx->done_ctx  = ctx;
	tx->busy      = true;

	const uint8_t dma_ch = dev->ep_tx_dma_ch[ep_num];
	if (dma_ch != MUSB_USB_DMA_NONE && len >= 64U && (len % 4U) == 0)
	{
		dcache_clean((uintptr_t)data, len);

		regs->USB_EPINTE &= ~(1U << ep_num);
		regs->USB_EPINTF  =  (1U << ep_num);
		regs->USB_GCS     = (regs->USB_GCS & ~(0x1FU << 24)) | (1U << 24);

		const uint16_t burst = 4U;
		regs->USB_DMA[dma_ch].CHAN_CFG  = 0;
		regs->USB_DMA[dma_ch].BC        = len;
		regs->USB_DMA[dma_ch].SDRAM_ADD = (uint32_t)(uintptr_t)data;
		regs->USB_DMA_INTS              = (1U << dma_ch);
		regs->USB_DMA_INTE             |= (1U << dma_ch);

		regs->USB_DMA[dma_ch].CHAN_CFG  = ((uint32_t)(burst & 0x07FFU) << 16)
		                                | (0U << 4)
		                                | ((uint32_t)(ep_num & 0x0FU) << 0);
		regs->USB_DMA[dma_ch].CHAN_CFG |= (1U << 31);

		uint16_t csr = regs->USB_TXCSRHI;
		csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL | TXCSR_ISO);
		csr |= TXCSR_MODE | TXCSR_AUTOSET | TXCSR_DMAREQENAB | TXCSR_DMAREQMODE;
		regs->USB_TXCSRHI = csr;

		usb_select_ep(dev, saved_ep);
		return true;
	}

	regs->USB_EPINTE |= (1U << ep_num);

	const uint16_t chunk = (len > raw_mps) ? raw_mps : (uint16_t)len;
	if (chunk > 0)
	{
		usb_fifo_write(dev, ep_num, tx->ptr, chunk);
		tx->ptr     += chunk;
		tx->rem_len -= chunk;
	}

	uint16_t csr = regs->USB_TXCSRHI;
	csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL | TXCSR_AUTOSET | TXCSR_DMAREQENAB | TXCSR_DMAREQMODE);
	csr |= TXCSR_MODE | TXCSR_TXPKTRDY;
	regs->USB_TXCSRHI = csr;

	usb_select_ep(dev, saved_ep);
	return true;
}

bool usb_bulk_receive(uint8_t ep_num, void *buf, uint32_t max_len,
		usb_bulk_rx_cb_t cb, void *ctx)
{
	musb_dev_t * const dev = g_active_dev;
	if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || dev->bulk_rx[ep_num].busy)
	{
		return false;
	}

	USBOTG_TypeDef * const regs = dev->regs;
	const uint8_t saved_ep = usb_get_ep(dev);

	usb_select_ep(dev, ep_num);
	const uint16_t mps = regs->USB_RXMAXP;
	if (mps == 0)
	{
		usb_select_ep(dev, saved_ep);
		return false;
	}

	bulk_rx_state_t * const rx = &dev->bulk_rx[ep_num];
	rx->buf      = (uint8_t *)buf;
	rx->max_len  = max_len;
	rx->received = 0;
	rx->mps      = mps & 0x07FFU;
	rx->done_cb  = cb;
	rx->done_ctx = ctx;
	rx->busy     = true;

	regs->USB_EPINTE |= (1U << (ep_num + 16));

	const uint8_t dma_ch = dev->ep_rx_dma_ch[ep_num];
	if (dma_ch != MUSB_USB_DMA_NONE && max_len >= 64U && (max_len % 4U) == 0)
	{
		if (regs->USB_RXCSRHI & RXCSR_RXPKTRDY)
		{
			on_usb_ep_out_ready(dev, ep_num);
			usb_select_ep(dev, saved_ep);
			return true;
		}

		dcache_clean_invalidate((uintptr_t)buf, max_len);
		regs->USB_GCS = (regs->USB_GCS & ~(0x1FU << 24)) | (1U << 24);

		const uint16_t burst = (max_len <= 512U) ? (uint16_t)max_len : 4U;
		regs->USB_DMA[dma_ch].CHAN_CFG  = 0;
		regs->USB_DMA[dma_ch].BC        = max_len;
		regs->USB_DMA[dma_ch].SDRAM_ADD = (uint32_t)(uintptr_t)buf;
		regs->USB_DMA_INTS              = (1U << dma_ch);
		regs->USB_DMA_INTE             |= (1U << dma_ch);

		regs->USB_DMA[dma_ch].CHAN_CFG  = ((uint32_t)(burst & 0x07FFU) << 16)
		                                | (1U << 4)
		                                | ((uint32_t)(ep_num & 0x0FU) << 0);
		regs->USB_DMA[dma_ch].CHAN_CFG |= (1U << 31);

		uint16_t csr = regs->USB_RXCSRHI;
		csr &= ~(RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL | RXCSR_ISO | RXCSR_DMAREQMODE);
		csr |= RXCSR_AUTOCLEAR | RXCSR_DMAREQENAB;
		regs->USB_RXCSRHI = csr;

		usb_select_ep(dev, saved_ep);
		return true;
	}

	if (regs->USB_RXCSRHI & RXCSR_RXPKTRDY)
	{
		on_usb_ep_out_ready(dev, ep_num);
	}

	usb_select_ep(dev, saved_ep);
	return true;
}

bool usb_bulk_tx_busy(uint8_t ep_num)
{
    musb_dev_t * const dev = g_active_dev;
    const uint8_t ep = ep_num & 0x0FU;
    if (dev == NULL || ep == 0 || ep >= MUSB_MAX_EPS)
    {
        return false;
    }
    return dev->bulk_tx[ep].busy;
}

bool usb_bulk_rx_busy(uint8_t ep_num)
{
    musb_dev_t * const dev = g_active_dev;
    const uint8_t ep = ep_num & 0x0FU;
    if (dev == NULL || ep == 0 || ep >= MUSB_MAX_EPS)
    {
        return false;
    }
    return dev->bulk_rx[ep].busy;
}

bool usb_ep_send_packet(uint8_t ep_num, const void *data, uint16_t len)
{
	musb_dev_t * const dev = g_active_dev;
	USBOTG_TypeDef * const regs = dev->regs;
	const uint8_t saved_ep = usb_get_ep(dev);

	usb_select_ep(dev, ep_num);
	if (regs->USB_TXCSRHI & TXCSR_TXPKTRDY)
	{
		usb_select_ep(dev, saved_ep);
		return false;
	}
	if (len > 0 && data != NULL)
	{
		usb_fifo_write(dev, ep_num, data, len);
	}
	uint16_t csr = regs->USB_TXCSRHI;
	csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
	csr |= TXCSR_TXPKTRDY;
	regs->USB_TXCSRHI = csr;

	usb_select_ep(dev, saved_ep);
	return true;
}

uint16_t usb_ep_recv_packet(uint8_t ep_num, void *buf, uint16_t max_len)
{
	musb_dev_t * const dev = g_active_dev;
	USBOTG_TypeDef * const regs = dev->regs;
	const uint8_t saved_ep = usb_get_ep(dev);

	usb_select_ep(dev, ep_num);
	uint16_t csr = regs->USB_RXCSRHI;
	if ((csr & RXCSR_RXPKTRDY) == 0)
	{
		usb_select_ep(dev, saved_ep);
		return 0;
	}
	const uint16_t count    = (uint16_t)(regs->USB_RXCOUNT & 0x1FFFU);
	const uint16_t read_len = (count > max_len) ? max_len : count;
	if (read_len > 0 && buf != NULL)
	{
		usb_fifo_read(dev, ep_num, buf, read_len);
	}
	csr &= ~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
	regs->USB_RXCSRHI = csr;

	usb_select_ep(dev, saved_ep);
	return read_len;
}
static bool handle_setup_request(musb_dev_t *dev, const usb_setup_t *setup)
{
    const uint8_t req_type  = setup->bmRequestType & 0x60U;
    const uint8_t recipient = setup->bmRequestType & 0x1FU;
    const bool    dir_in    = (setup->bmRequestType & 0x80U) != 0;

    /* 1. Standard Device / Interface / Endpoint Requests */
    if (req_type == 0x00U)
    {
        switch (setup->bRequest)
        {
            case USB_REQ_GET_STATUS:
            {
                static uint16_t status_resp;
                status_resp = 0x0001U; /* Self-powered */
                if (recipient == 0x02U) /* Endpoint */
                {
                    const uint8_t ep_addr = (uint8_t)(setup->wIndex & 0xFFU);
                    const uint8_t ep_num  = ep_addr & 0x0FU;
                    if (ep_num > 0 && ep_num < MUSB_MAX_EPS)
                    {
                        USBOTG_TypeDef * const regs = dev->regs;
                        const uint8_t saved_ep = usb_get_ep(dev);
                        usb_select_ep(dev, ep_num);
                        const bool halted = (ep_addr & 0x80U)
                                          ? ((regs->USB_TXCSRHI & TXCSR_SENDSTALL) != 0)
                                          : ((regs->USB_RXCSRHI & RXCSR_SENDSTALL) != 0);
                        usb_select_ep(dev, saved_ep);
                        status_resp = halted ? 0x0001U : 0x0000U;
                    }
                }
                return ep0_start_tx(setup, &status_resp, 2U);
            }

            case USB_REQ_CLEAR_FEATURE:
                if (recipient == 0x02U && setup->wValue == 0x0000U) /* ENDPOINT_HALT */
                {
                    const uint8_t ep_addr = (uint8_t)(setup->wIndex & 0xFFU);
                    const uint8_t ep_num  = ep_addr & 0x0FU;
                    if (ep_num > 0 && ep_num < MUSB_MAX_EPS)
                    {
                        USBOTG_TypeDef * const regs = dev->regs;
                        const uint8_t saved_ep = usb_get_ep(dev);
                        usb_select_ep(dev, ep_num);
                        if (ep_addr & 0x80U)
                        {
                            regs->USB_TXCSRHI = (regs->USB_TXCSRHI & ~(TXCSR_SENDSTALL | TXCSR_SENTSTALL)) | TXCSR_CLRDATATOG;
                            bulk_tx_state_t * const tx = &dev->bulk_tx[ep_num];
                            if (tx->unstall_cb != NULL)
                            {
                                const usb_ep_unstall_cb_t cb  = tx->unstall_cb;
                                void * const              ctx = tx->unstall_ctx;
                                tx->unstall_cb  = NULL;
                                tx->unstall_ctx = NULL;
                                cb(ep_num, ctx);
                            }
                        }
                        else
                        {
                            regs->USB_RXCSRHI = (regs->USB_RXCSRHI & ~(RXCSR_SENDSTALL | RXCSR_SENTSTALL)) | RXCSR_CLRDATATOG;
                        }
                        usb_select_ep(dev, saved_ep);
                        return true;
                    }
                }
                return false;

            case USB_REQ_SET_FEATURE:
                if (recipient == 0x02U && setup->wValue == 0x0000U) /* ENDPOINT_HALT */
                {
                    const uint8_t ep_addr = (uint8_t)(setup->wIndex & 0xFFU);
                    const uint8_t ep_num  = ep_addr & 0x0FU;
                    if (ep_num > 0 && ep_num < MUSB_MAX_EPS)
                    {
                        USBOTG_TypeDef * const regs = dev->regs;
                        const uint8_t saved_ep = usb_get_ep(dev);
                        usb_select_ep(dev, ep_num);
                        if (ep_addr & 0x80U)
                        {
                            regs->USB_TXCSRHI |= TXCSR_SENDSTALL;
                        }
                        else
                        {
                            regs->USB_RXCSRHI |= RXCSR_SENDSTALL;
                        }
                        usb_select_ep(dev, saved_ep);
                        return true;
                    }
                }
                return false;

            case USB_REQ_SET_ADDRESS:
                dev->pending_dev_addr = (uint8_t)(setup->wValue & 0x7FU);
                return true;

            case USB_REQ_GET_DESCRIPTOR:
            {
                const uint8_t desc_type = (uint8_t)(setup->wValue >> 8);
                const uint8_t desc_idx  = (uint8_t)(setup->wValue & 0xFFU);

                switch (desc_type)
                {
                    case USB_DESC_TYPE_DEVICE:
                        return ep0_start_tx(setup, DeviceDescrTbl[0].data, DeviceDescrTbl[0].size);

                    case USB_DESC_TYPE_CONFIGURATION:
                        if (desc_idx < USBD_CONFIGCOUNT && ConfigDescrTbl[desc_idx].data != NULL)
                        {
                            return ep0_start_tx(setup, ConfigDescrTbl[desc_idx].data, ConfigDescrTbl[desc_idx].size);
                        }
                        return false;

                    case USB_DESC_TYPE_STRING:
                        if (desc_idx == 0xEEU && MsftStringDescr[0].data != NULL)
                        {
                            return ep0_start_tx(setup, MsftStringDescr[0].data, MsftStringDescr[0].size);
                        }
                        if (desc_idx < usbd_get_stringsdesc_count() && StringDescrTbl[desc_idx].data != NULL)
                        {
                            return ep0_start_tx(setup, StringDescrTbl[desc_idx].data, StringDescrTbl[desc_idx].size);
                        }
                        return false;

                    case USB_DESC_TYPE_DEVICE_QUALIFIER:
                        if (DeviceQualifierTbl[0].data != NULL && DeviceQualifierTbl[0].size > 0)
                        {
                            return ep0_start_tx(setup, DeviceQualifierTbl[0].data, DeviceQualifierTbl[0].size);
                        }
                        return false;

                    case USB_DESC_TYPE_BOS:
                        if (BinaryDeviceObjectStoreTbl[0].data != NULL && BinaryDeviceObjectStoreTbl[0].size > 0)
                        {
                            return ep0_start_tx(setup, BinaryDeviceObjectStoreTbl[0].data, BinaryDeviceObjectStoreTbl[0].size);
                        }
                        return false;

                    case 0x22U: /* HID Report Descriptor */
                        if (HIDReportDescrTbl[0].data != NULL && HIDReportDescrTbl[0].size > 0)
                        {
                            return ep0_start_tx(setup, HIDReportDescrTbl[0].data, HIDReportDescrTbl[0].size);
                        }
                        return false;

                    default:
                        return false;
                }
            }

            case USB_REQ_GET_CONFIGURATION:
                return ep0_start_tx(setup, &dev->current_config, 1U);

            case USB_REQ_SET_CONFIGURATION:
            {
                const uint8_t cfg = (uint8_t)(setup->wValue & 0xFFU);
                dev->current_config = cfg;
                alt_settings_reset(dev);

                if (cfg == 0)
                {
                    usb_reset_all_functions(dev);
                }
                else
                {
                    usb_configure_all_endpoints(dev);
                }
                return true;
            }

            case USB_REQ_GET_INTERFACE:
            {
                const uint16_t ifc = setup->wIndex;
                if (ifc < INTERFACE_count)
                {
                    return ep0_start_tx(setup, &dev->alt_settings[ifc], 1U);
                }
                return false;
            }

            case USB_REQ_SET_INTERFACE:
            {
                const uint16_t ifc = setup->wIndex;
                const uint8_t  alt = (uint8_t)(setup->wValue & 0xFFU);
                if (ifc < INTERFACE_count)
                {
                    dev->alt_settings[ifc] = alt;
                    usb_notify_all_set_interface(dev, (uint8_t)ifc, alt);
                    return true;
                }
                return false;
            }

            default:
                return false;
        }
    }

    /* 2. Class-Specific Requests (dispatched across registered functions) */
    if (req_type == 0x20U)
    {
        return usb_dispatch_class_request(dev, setup);
    }

    /* 3. Vendor Requests (Microsoft WCID OS Descriptors) */
    if (req_type == 0x40U && dir_in && setup->bRequest == USBD_WCID_VENDOR_CODE)
    {
        if (setup->wIndex == 0x0004U && MsftCompFeatureDescr[0].data != NULL)
        {
            return ep0_start_tx(setup, MsftCompFeatureDescr[0].data, MsftCompFeatureDescr[0].size);
        }
        if (setup->wIndex == 0x0005U)
        {
            const uint8_t ifc = (uint8_t)(setup->wValue & 0xFFU);
            if (ifc < 32U && ExtOsPropDescTbl[ifc].data != NULL)
            {
                return ep0_start_tx(setup, ExtOsPropDescTbl[ifc].data, ExtOsPropDescTbl[ifc].size);
            }
        }
    }

    return false;
}

static void usb_ep0_irq_handler(musb_dev_t *dev)
{
	USBOTG_TypeDef * const regs = dev->regs;
	usb_select_ep(dev, 0);
	uint16_t csr0 = MUSB_CSR0(regs);
	if (csr0 & CSR0_SENTSTALL)
	{
		MUSB_CSR0(regs) = 0;
		dev->ep0_state = EP0_STATE_IDLE;
		return;
	}
	if (csr0 & CSR0_SETUPEND)
	{
		MUSB_CSR0(regs) = CSR0_SERVICED_SETUPEND;
		dev->ep0_state = EP0_STATE_IDLE;
		csr0 = MUSB_CSR0(regs);
	}
	switch (dev->ep0_state)
	{
	case EP0_STATE_IDLE:
		if (csr0 & CSR0_RXPKTRDY)
		{
			const uint16_t count = (uint16_t)(regs->USB_RXCOUNT & 0x1FFF);
			if (count != 8)
			{
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY | CSR0_SENDSTALL;
				break;
			}
			usb_setup_t setup;
			usb_fifo_read(dev, 0, &setup, 8);
			const bool handled = handle_setup_request(dev, &setup);
			usb_select_ep(dev, 0);
			if (!handled)
			{
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY | CSR0_SENDSTALL;
				dev->ep0_state = EP0_STATE_IDLE;
				break;
			}
			if (setup.wLength == 0)
			{
				dev->ep0_state = EP0_STATE_STATUS;
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY | CSR0_DATAEND;
			}
			else if (setup.bmRequestType & 0x80)
			{
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY;
				__DSB();
				if (dev->ep0_state != EP0_STATE_TX_DEFERRED)
				{
					const uint16_t tx_flags = ep0_prepare_tx_csr(dev);
					MUSB_CSR0(regs) = tx_flags;
				}
			}
			else
			{
				dev->ep0_state = EP0_STATE_RX;
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY;
			}
		}
		break;
	case EP0_STATE_TX_DEFERRED:
		break;
	case EP0_STATE_TX:
		if ((csr0 & CSR0_TXPKTRDY) == 0)
		{
			MUSB_CSR0(regs) = ep0_prepare_tx_csr(dev);
		}
		break;

	case EP0_STATE_RX:
		if (csr0 & CSR0_RXPKTRDY)
		{
			uint16_t count = (uint16_t)(regs->USB_RXCOUNT & 0x1FFF);
			if (count > dev->ep0_xfer_len)
			{
				count = dev->ep0_xfer_len;
			}
			if (dev->ep0_rx_ptr != NULL && count > 0)
			{
				usb_fifo_read(dev, 0, dev->ep0_rx_ptr, count);
				dev->ep0_rx_ptr += count;
			}
			dev->ep0_xfer_len -= count;
			if (dev->ep0_xfer_len == 0 || count < EP0_MAX_PACKET_SIZE)
			{
				if (dev->ep0_rx_done_cb != NULL)
				{
					dev->ep0_rx_done_cb(dev->ep0_rx_ptr - dev->ep0_rx_total,
							dev->ep0_rx_total, dev->ep0_rx_done_ctx);
					dev->ep0_rx_done_cb  = NULL;
					dev->ep0_rx_done_ctx = NULL;
				}
				dev->ep0_state = EP0_STATE_STATUS;
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY | CSR0_DATAEND;
			}
			else
			{
				MUSB_CSR0(regs) = CSR0_SERVICED_RXPKTRDY;
			}
		}
		break;

	case EP0_STATE_STATUS:
		if (dev->pending_dev_addr != 0)
		{
			regs->FIFO[0].USB_TXFADDR = dev->pending_dev_addr & 0x7F;
			__DSB();
			dev->pending_dev_addr = 0;
		}
		dev->ep0_state = EP0_STATE_IDLE;
		if (MUSB_CSR0(regs) & CSR0_RXPKTRDY)
		{
			usb_ep0_irq_handler(dev);
		}
		break;
	}
}

#if WITHUSBUAC
static uint32_t get_sr_audio48_in(void)
{
	return (uint32_t)dsp_get_samplerateuacin_audio48();
}

static uint32_t get_sr_audio48_out(void)
{
	return (uint32_t)dsp_get_samplerateuacout();
}

#if WITHUSBUACIN2
static uint32_t get_sr_rts_in(void)
{
	return (uint32_t)dsp_get_samplerateuacin_rts();
}
#endif

static void musb_device_init_instance(musb_dev_t *dev, USBOTG_TypeDef *regs)
{
	memset(dev, 0, sizeof(*dev));
	dev->regs = regs;
	g_active_dev = dev;

	MUSB_VEND0(regs) = 0x00;
	regs->FIFO[0].USB_TXFADDR = 0;
	usb_select_ep(dev, 0);
	regs->USB_TXMAXP = 64;
	regs->USB_RXMAXP = 64;
	regs->USB_TXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
	regs->USB_RXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
	MUSB_POWER(regs) = POWER_HSENAB | POWER_SOFTCONN;
	regs->USB_INTUSB = 0xFF;
	regs->USB_INTUSBE = INTUSB_RESET | INTUSB_SUSPEND | INTUSB_RESUME;
	regs->USB_EPINTF = 0xFFFFFFFF;
	regs->USB_EPINTE = (1U << 0);
	memset(dev->ep_tx_dma_ch, MUSB_USB_DMA_NONE, sizeof(dev->ep_tx_dma_ch));
	memset(dev->ep_rx_dma_ch, MUSB_USB_DMA_NONE, sizeof(dev->ep_rx_dma_ch));
	regs->USB_DMA_INTE = 0;
	regs->USB_DMA_INTS = 0xFFFFFFFF;

#if WITHUSBDFU
	dfu_register(dev, INTERFACE_DFU_CONTROL);
#endif
#if WITHUSBCDCACM
	cdc_register_all(dev);
#endif
#if WITHUSBDMSC
	msc_register(dev, INTERFACE_MSC_CONTROL, USBD_EP_MSC_IN, USBD_EP_MSC_OUT);
#endif
#if WITHUSBUAC && WITHUAC2
	uac2_register(dev,
	              INTERFACE_AUDIO_CONTROL_MIKE,
	              INTERFACE_AUDIO_MIKE,    USBD_EP_AUDIO_IN,  UACIN_AUDIO48_DATASIZE, get_sr_audio48_in,  DMAC_USB_TX_initialize_UACIN48,
	              INTERFACE_AUDIO_SPEAKER, USBD_EP_AUDIO_OUT, UACOUT_AUDIO48_DATASIZE, get_sr_audio48_out, DMAC_USB_RX_initialize_UACOUT48);
#if WITHUSBUACIN2
#if WITHRTS192
	uac2_register(dev,
	              INTERFACE_AUDIO_CONTROL_RTS,
	              INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS192_DATASIZE, get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS192,
	              UAC2_IFACE_NONE,     UAC2_EP_NONE,   0,                     NULL,          NULL);
#elif WITHRTS96
	uac2_register(dev,
	              INTERFACE_AUDIO_CONTROL_RTS,
	              INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS96_DATASIZE,  get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS96,
	              UAC2_IFACE_NONE,     UAC2_EP_NONE,   0,                     NULL,          NULL);
#endif
#endif /* WITHUSBUACIN2 */
#endif /* WITHUSBUAC && WITHUAC2 */

#if WITHUSBUAC && !WITHUAC2
	uac1_register(dev,
	              INTERFACE_AUDIO_CONTROL_MIKE,
	              INTERFACE_AUDIO_MIKE,    USBD_EP_AUDIO_IN,  UACIN_AUDIO48_DATASIZE, get_sr_audio48_in,  DMAC_USB_TX_initialize_UACIN48,
	              INTERFACE_AUDIO_SPK, USBD_EP_AUDIO_OUT, UACOUT_AUDIO48_DATASIZE, get_sr_audio48_out, DMAC_USB_RX_initialize_UACOUT48);
#if WITHUSBUACIN2
#if WITHRTS192
	uac1_register(dev,
	              INTERFACE_AUDIO_CONTROL_RTS,
	              INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS192_DATASIZE, get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS192,
	              UAC1_IFACE_NONE,     UAC1_EP_NONE,   0,                     NULL,          NULL);
#elif WITHRTS96
	uac1_register(dev,
	              INTERFACE_AUDIO_CONTROL_RTS,
	              INTERFACE_AUDIO_RTS, USBD_EP_RTS_IN, UACIN_RTS96_DATASIZE,  get_sr_rts_in, DMAC_USB_TX_initialize_UACINRTS96,
	              UAC1_IFACE_NONE,     UAC1_EP_NONE,   0,                     NULL,          NULL);
#endif
#endif /* WITHUSBUACIN2 */
#endif /* WITHUSBUAC && !WITHUAC2 */
#endif
#if WITHUSBCDCNCM
	ncm_register(dev, INTERFACE_CDCNCM_CONTROL, INTERFACE_CDCNCM_DATA,
	             USBD_EP_CDCNCM_IN, USBD_EP_CDCNCM_OUT, USBD_EP_CDCNCM_NOTIFY);
#endif
}

void HAL_PCD_IRQHandler(PCD_HandleTypeDef *hpcd)
{
	musb_dev_t * const dev =
			(hpcd != NULL && hpcd->pData != NULL) ?
					(musb_dev_t *)hpcd->pData : g_active_dev;
	g_active_dev = dev;
	USBOTG_TypeDef * const regs = dev->regs;
	const uint8_t  saved_epindex = usb_get_ep(dev);
	const uint32_t int_usb = regs->USB_INTUSB;
	const uint32_t ep_intf = regs->USB_EPINTF;
	regs->USB_INTUSB = int_usb;
	regs->USB_EPINTF = ep_intf;

	if (int_usb & INTUSB_RESET)
	{
		regs->FIFO[0].USB_TXFADDR = 0;
		regs->USB_EPINTE = (1U << 0);
		regs->USB_EPINTF = 0xFFFFFFFF;
		dev->ep0_state = EP0_STATE_IDLE;
		dev->pending_dev_addr = 0;
		usb_select_ep(dev, 0);
		regs->USB_TXMAXP = 64;
		regs->USB_RXMAXP = 64;
		regs->USB_TXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
		regs->USB_RXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false);
		for (uint8_t i = 0; i < MUSB_MAX_EPS; i++)
		{
			dev->bulk_tx[i].busy       = false;
			dev->bulk_tx[i].unstall_cb = NULL;
			dev->bulk_rx[i].busy       = false;
		}
		memset(dev->ep_tx_dma_ch, MUSB_USB_DMA_NONE, sizeof(dev->ep_tx_dma_ch));
		memset(dev->ep_rx_dma_ch, MUSB_USB_DMA_NONE, sizeof(dev->ep_rx_dma_ch));
		regs->USB_DMA_INTE = 0;
		regs->USB_DMA_INTS = 0xFFFFFFFF;
		for (uint8_t ch = 0; ch < 8; ch++)
		{
			regs->USB_DMA[ch].CHAN_CFG = 0;
		}

		alt_settings_reset(dev);
		dev->connect_hs = (POWER_HSMODE & MUSB_POWER(regs));
		usb_reset_all_functions(dev);
	}

	/* Handle embedded USB DMA interrupts (0x504) */
	const uint32_t dma_ints = regs->USB_DMA_INTS & regs->USB_DMA_INTE;
	if (dma_ints != 0)
	{
		regs->USB_DMA_INTS = dma_ints;
		for (uint8_t ch = 0; ch < 8; ch++)
		{
			if (dma_ints & (1U << ch))
			{
				const uint32_t cfg    = regs->USB_DMA[ch].CHAN_CFG;
				const uint8_t  ep_num = (uint8_t)(cfg & 0x0FU);
				const bool     is_rx  = ((cfg >> 4) & 0x01U) != 0;

				regs->USB_DMA_INTE &= ~(1U << ch);
				regs->USB_DMA[ch].CHAN_CFG = 0;

				if (ep_num > 0 && ep_num < MUSB_MAX_EPS)
				{
					usb_select_ep(dev, ep_num);
					if (is_rx)
					{
						uint16_t csr = regs->USB_RXCSRHI;
						csr &= ~(RXCSR_RXPKTRDY | RXCSR_AUTOCLEAR | RXCSR_DMAREQENAB);
						regs->USB_RXCSRHI = csr;
						regs->USB_EPINTE |= (1U << (ep_num + 16));

						bulk_rx_state_t * const rx = &dev->bulk_rx[ep_num];
						if (rx->busy)
						{
							const uint32_t rem = regs->USB_DMA[ch].RESIDUAL_BC & 0x3FFFFU;
							rx->received = (rem <= rx->max_len) ? (rx->max_len - rem) : 0;
							rx->busy = false;
							if (rx->received > 0)
							{
								dcache_invalidate((uintptr_t)rx->buf, rx->received);
							}
							if (rx->done_cb != NULL)
							{
								rx->done_cb(ep_num, rx->buf, rx->received, rx->done_ctx);
							}
						}
					}
					else
					{
						uint16_t csr = regs->USB_TXCSRHI;
						csr &= ~(TXCSR_AUTOSET | TXCSR_DMAREQENAB | TXCSR_DMAREQMODE | TXCSR_UNDERRUN | TXCSR_SENTSTALL);
						regs->USB_TXCSRHI = csr;

						bulk_tx_state_t * const tx = &dev->bulk_tx[ep_num];
						if (tx->busy)
						{
							tx->rem_len = 0;

							const uint16_t cur_csr = regs->USB_TXCSRHI;
							if ((cur_csr & TXCSR_FIFONOTEMP) != 0 && (cur_csr & TXCSR_TXPKTRDY) == 0)
							{
								regs->USB_TXCSRHI = cur_csr | TXCSR_TXPKTRDY;
							}

							regs->USB_EPINTE |= (1U << ep_num);

							if ((regs->USB_TXCSRHI & TXCSR_TXPKTRDY) == 0 && !(regs->USB_EPINTF & (1U << ep_num)))
							{
								on_usb_ep_in_complete(dev, ep_num);
							}
						}
					}
				}
			}
		}
	}

	if (ep_intf & (1U << 0))
	{
		usb_ep0_irq_handler(dev);
	}
	for (uint8_t ep = 1; ep <= 7; ep++)
	{
		if (ep_intf & (1U << ep))
		{
			usb_select_ep(dev, ep);
			const uint16_t txcsr = regs->USB_TXCSRHI;
			if (txcsr & TXCSR_SENTSTALL)
			{
				regs->USB_TXCSRHI = txcsr & ~TXCSR_SENTSTALL;
			}
			else
			{
				on_usb_ep_in_complete(dev, ep);
			}
		}
	}
	for (uint8_t ep = 1; ep <= 7; ep++)
	{
		if (ep_intf & (1U << (ep + 16)))
		{
			usb_select_ep(dev, ep);
			const uint16_t rxcsr = regs->USB_RXCSRHI;
			if (rxcsr & RXCSR_SENTSTALL)
			{
				regs->USB_RXCSRHI = rxcsr & ~RXCSR_SENTSTALL;
			}
			else if (rxcsr & RXCSR_RXPKTRDY)
			{
				on_usb_ep_out_ready(dev, ep);
			}
		}
	}
	usb_select_ep(dev, saved_epindex);
}

void usbd_pipes_initialize(USBD_HandleTypeDef *pdev)
{
	musb_dev_t * const dev = (musb_dev_t *)pdev;
}

HAL_StatusTypeDef HAL_PCD_EP_SetStall(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void)ep_addr;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_ClrStall(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void)ep_addr;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_Flush(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void)ep_addr;
	return HAL_OK;
}

HAL_StatusTypeDef USB_DevConnect(USBOTG_TypeDef *USBx)
{
	USBx->USB_GCS |= USB_GCS_SOFTC;
	return HAL_OK;
}

HAL_StatusTypeDef USB_DevDisconnect(USBOTG_TypeDef *USBx)
{
	USBx->USB_GCS &= ~USB_GCS_SOFTC;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_Init(PCD_HandleTypeDef *hpcd)
{
	if (hpcd == NULL)
	{
		return HAL_ERROR;
	}
	USBOTG_TypeDef * const USBx = hpcd->Instance;
	if (hpcd->State == HAL_PCD_STATE_RESET)
	{
		hpcd->Lock = HAL_UNLOCKED;
#if (USE_HAL_PCD_REGISTER_CALLBACKS == 1U)
		if (hpcd->MspInitCallback == NULL)
		{
			hpcd->MspInitCallback = HAL_PCD_MspInit;
		}
		hpcd->MspInitCallback(hpcd);
#else
		HAL_PCD_MspInit(hpcd);
#endif
	}
	hpcd->pData = &g_musb_dev0;
	musb_device_init_instance(&g_musb_dev0, (USBx != NULL) ? USBx : WITHUSBHW_DEVICE);
	hpcd->State = HAL_PCD_STATE_BUSY;
	__HAL_PCD_DISABLE(hpcd);
	hpcd->USB_Address = 0U;
	hpcd->State = HAL_PCD_STATE_READY;
	(void)USB_DevDisconnect(g_musb_dev0.regs);
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_DeInit(PCD_HandleTypeDef *hpcd)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_Start(PCD_HandleTypeDef *hpcd)
{
	musb_dev_t * const dev =
			(hpcd != NULL && hpcd->pData != NULL) ?
					(musb_dev_t *)hpcd->pData : g_active_dev;
	USBOTG_TypeDef * const USBx = dev->regs;
#if WITHUSBDEV_HSDESC
	USBx->USB_GCS |= POWER_HSENAB;
#else
	USBx->USB_GCS &= ~ POWER_HSENAB;
#endif
	USB_DevConnect(USBx);
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_Stop(PCD_HandleTypeDef *hpcd)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_Open(PCD_HandleTypeDef *hpcd, uint8_t ep_addr,
		uint16_t ep_mps, uint8_t ep_type)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void)ep_addr;
	(void)ep_mps;
	(void)ep_type;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_Close(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void)ep_addr;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_Receive(PCD_HandleTypeDef *hpcd, uint8_t ep_addr,
		uint8_t *pBuf, uint32_t len)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void)ep_addr;
	(void)pBuf;
	(void)len;
	return HAL_OK;
}

HAL_StatusTypeDef HAL_PCD_EP_Transmit(PCD_HandleTypeDef *hpcd, uint8_t ep_addr,
		const uint8_t *pBuf, uint32_t len)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void) ep_addr;
	(void) pBuf;
	(void) len;
	return HAL_OK;
}
uint32_t HAL_PCD_EP_GetRxCount(PCD_HandleTypeDef *hpcd, uint8_t ep_addr)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void) ep_addr;
	return 0;
}
HAL_StatusTypeDef HAL_PCD_SetAddress(PCD_HandleTypeDef *hpcd, uint8_t address)
{
	musb_dev_t * const dev = (musb_dev_t *)hpcd->pData;
	(void) address;
	return HAL_OK;
}
#endif


