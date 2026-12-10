/*
 * usbh_ehci.c
 * EHCI Host Controller Driver for Allwinner T507-H
 * Full 64-byte D-Cache line coherency (Cortex-A53) & explicit registers.
 */

#include "hardware.h"
#include "clocks.h"
#include "usbh_hcd_priv.h"
#include "formats.h"
#include <string.h>

#define EHCI_DMA_ALIGN          64U

#define EHCI_CMD_RUN            (1U << 0)
#define EHCI_CMD_HCRESET        (1U << 1)
#define EHCI_CMD_FLS_1024       (0U << 2)
#define EHCI_CMD_PSE            (1U << 4)
#define EHCI_CMD_ASE            (1U << 5)
#define EHCI_CMD_IAAD           (1U << 6)
#define EHCI_CMD_ITC_1MF        (1U << 16)

#define EHCI_STS_USBINT         (1U << 0)
#define EHCI_STS_USBERRINT      (1U << 1)
#define EHCI_STS_PCD            (1U << 2)
#define EHCI_STS_FLR            (1U << 3)
#define EHCI_STS_HSE            (1U << 4)
#define EHCI_STS_IAA            (1U << 5)
#define EHCI_STS_HCHALTED       (1U << 12)

#define EHCI_PORTSC_CCS         (1U << 0)
#define EHCI_PORTSC_CSC         (1U << 1)
#define EHCI_PORTSC_PE          (1U << 2)
#define EHCI_PORTSC_PEC         (1U << 3)
#define EHCI_PORTSC_OCA         (1U << 4)
#define EHCI_PORTSC_OCC         (1U << 5)
#define EHCI_PORTSC_FPR         (1U << 6)
#define EHCI_PORTSC_SUSP        (1U << 7)
#define EHCI_PORTSC_PR          (1U << 8)
#define EHCI_PORTSC_LS_MASK     (3U << 10)
#define EHCI_PORTSC_LS_KSTATE   (1U << 10)
#define EHCI_PORTSC_PP          (1U << 12)
#define EHCI_PORTSC_PO          (1U << 13)
#define EHCI_PORTSC_W1C_MASK    (EHCI_PORTSC_CSC | EHCI_PORTSC_PEC | EHCI_PORTSC_OCC)

#define EHCI_LINK_TERMINATE     (1U << 0)
#define EHCI_LINK_TYPE_ITD      (0U << 1)
#define EHCI_LINK_TYPE_QH       (1U << 1)
#define EHCI_LINK_TYPE_SITD     (2U << 1)

#define QTD_STS_ACTIVE          (1U << 7)
#define QTD_STS_HALTED          (1U << 6)
#define QTD_STS_BUFERR          (1U << 5)
#define QTD_STS_BABBLE          (1U << 4)
#define QTD_STS_XACTERR         (1U << 3)
#define QTD_PID_OUT             (0U << 8)
#define QTD_PID_IN              (1U << 8)
#define QTD_PID_SETUP           (2U << 8)
#define QTD_IOC                 (1U << 15)
#define QTD_TOGGLE              (1U << 31)

#define ITD_XACT_ACTIVE         (1U << 31)
#define ITD_XACT_IOC            (1U << 15)

#define SITD_STS_ACTIVE         (1U << 7)
#define SITD_IOC                (1U << 31)

#define EHCI_FRAME_LIST_SIZE    1024U
#define EHCI_MAX_QHS            16U
#define EHCI_MAX_QTDS           32U
#define EHCI_MAX_ISOC_STREAMS   4U
#define EHCI_MAX_ISOC_DESCS     16U

typedef struct __attribute__((aligned(EHCI_DMA_ALIGN)))
{
	volatile uint32_t next_qtd;
	volatile uint32_t alt_next_qtd;
	volatile uint32_t token;
	volatile uint32_t buf_ptr[5];
	uint32_t pad[8]; /* 64 bytes */
} ehci_qtd_t;

typedef struct __attribute__((aligned(EHCI_DMA_ALIGN)))
{
	volatile uint32_t horiz_link;
	volatile uint32_t ep_char;
	volatile uint32_t ep_cap;
	volatile uint32_t cur_qtd;
	volatile uint32_t next_qtd;
	volatile uint32_t alt_next_qtd;
	volatile uint32_t token;
	volatile uint32_t buf_ptr[5];
	/* Software metadata on a separate 64-byte cache line */
	bool in_use __attribute__((aligned(EHCI_DMA_ALIGN)));
	usbh_dev_t *dev;
	uint8_t ep_addr;
	uint32_t total_len;
	ehci_qtd_t *first_qtd;
	ehci_qtd_t *last_qtd;
	usbh_xfer_cb_t cb;
	void *ctx;
} ehci_qh_t;

typedef struct __attribute__((aligned(EHCI_DMA_ALIGN)))
{
	volatile uint32_t next_link;
	volatile uint32_t xact[8];
	volatile uint32_t buf_ptr[7];
} ehci_itd_t;

typedef struct __attribute__((aligned(EHCI_DMA_ALIGN)))
{
	volatile uint32_t next_link;
	volatile uint32_t ep_char;
	volatile uint32_t schedule;
	volatile uint32_t state;
	volatile uint32_t buf_ptr[2];
	volatile uint32_t back_link;
	uint32_t pad[9]; /* 64 bytes */
} ehci_sitd_t;

typedef struct __attribute__((aligned(EHCI_DMA_ALIGN)))
{
	bool active;
	bool is_split;
	usbh_dev_t *dev;
	uint8_t ep_addr;
	uint16_t mps;
	uint8_t *ring_buf;
	uint16_t pkt_stride;
	uint8_t num_pkts;
	uint8_t tail_idx;
	uint32_t next_frame;
	uint16_t frame_idx[EHCI_MAX_ISOC_DESCS];
	usbh_isoc_cb_t cb;
	void *ctx;
	ehci_itd_t itd[EHCI_MAX_ISOC_DESCS];
	ehci_sitd_t sitd[EHCI_MAX_ISOC_DESCS];
} ehci_isoc_stream_t;

typedef struct __attribute__((aligned(4096)))
{
	uint32_t periodic_list[EHCI_FRAME_LIST_SIZE];
	ehci_qh_t async_head;
	ehci_qh_t intr_head;
	ehci_qh_t qhs[EHCI_MAX_QHS];
	ehci_qtd_t qtds[EHCI_MAX_QTDS];
	ehci_isoc_stream_t isoc[EHCI_MAX_ISOC_STREAMS];
	bool port_reset_pending;
	hwtimcountfast_t reset_start_ts;
} ehci_priv_t;

static ehci_priv_t g_ehci_priv_pool[4];

void usbh_ehci_port_power(usbh_host_t *host, bool on)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	uint32_t portsc = op->PORTSC[0] & ~EHCI_PORTSC_W1C_MASK;
	if (on)
		portsc |= EHCI_PORTSC_PP;
	else
		portsc &= ~EHCI_PORTSC_PP;
	op->PORTSC[0] = portsc;
}

void usbh_ehci_set_port_owner_ohci(usbh_host_t *host, bool to_ohci)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	uint32_t portsc = op->PORTSC[0] & ~EHCI_PORTSC_W1C_MASK;
	if (to_ohci)
		portsc |= EHCI_PORTSC_PO;
	else
		portsc &= ~EHCI_PORTSC_PO;
	op->PORTSC[0] = portsc;
}

void usbh_ehci_init(usbh_host_t *host)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	ehci_priv_t *const priv = &g_ehci_priv_pool[host->port_idx & 3U];
	memset(priv, 0, sizeof(*priv));
	host->ehci_priv = priv;
	PRINTF("EHCI init: priv=%p async_head=%p\n", (void*) priv,
			(void*) &priv->async_head);

	op->USBCMD &= ~EHCI_CMD_RUN;
	const hwtimcountfast_t t0 = timestamp_get_delta(0);
	const hwtimcountfast_t dt = timestamp_get_ms(10);
	while (!(op->USBSTS & EHCI_STS_HCHALTED))
	{
		if (timestamp_get_delta(t0) >= dt)
			break;
	}

	op->USBCMD |= EHCI_CMD_HCRESET;
	const hwtimcountfast_t t1 = timestamp_get_delta(0);
	while (op->USBCMD & EHCI_CMD_HCRESET)
	{
		if (timestamp_get_delta(t1) >= dt)
			break;
	}

	priv->intr_head.horiz_link = EHCI_LINK_TERMINATE;
	priv->intr_head.token = QTD_STS_HALTED;
	dcache_clean_invalidate((uintptr_t) &priv->intr_head,
			sizeof(priv->intr_head));

	for (uint32_t i = 0; i < EHCI_FRAME_LIST_SIZE; i++)
	{
		priv->periodic_list[i] = ((uint32_t) (uintptr_t) &priv->intr_head)
				| EHCI_LINK_TYPE_QH;
	}
	dcache_clean_invalidate((uintptr_t) priv->periodic_list,
			sizeof(priv->periodic_list));

	priv->async_head.horiz_link = ((uint32_t) (uintptr_t) &priv->async_head)
			| EHCI_LINK_TYPE_QH;
	priv->async_head.ep_char = (1U << 15) | (2U << 12);
	priv->async_head.ep_cap = (1U << 30);
	priv->async_head.next_qtd = EHCI_LINK_TERMINATE;
	priv->async_head.token = QTD_STS_HALTED;
	dcache_clean_invalidate((uintptr_t) &priv->async_head,
			sizeof(priv->async_head));

	op->CTRLDSSEGMENT = 0;
	op->PERIODICLISTBASE = (uint32_t) (uintptr_t) priv->periodic_list;
	op->ASYNCLISTADDR = (uint32_t) (uintptr_t) &priv->async_head;
	op->USBSTS = 0x3FU;
	op->USBINTR = EHCI_STS_USBINT | EHCI_STS_USBERRINT | EHCI_STS_PCD
			| EHCI_STS_HSE;
	op->USBCMD = EHCI_CMD_ITC_1MF | EHCI_CMD_FLS_1024 | EHCI_CMD_PSE
			| EHCI_CMD_ASE | EHCI_CMD_RUN;
	op->CONFIGFLAG = 1U;
}
static ehci_qh_t* ehci_alloc_qh(ehci_priv_t *priv)
{
	for (uint32_t i = 0; i < EHCI_MAX_QHS; i++)
	{
		if (!priv->qhs[i].in_use)
		{
			memset(&priv->qhs[i], 0, sizeof(ehci_qh_t));
			priv->qhs[i].in_use = true;
			return &priv->qhs[i];
		}
	}
	return NULL;
}

static void ehci_free_qh(ehci_qh_t *qh)
{
	if (qh != NULL)
	{
		qh->in_use = false;
	}
}

static ehci_qtd_t* ehci_alloc_qtd(ehci_priv_t *priv)
{
	for (uint32_t i = 0; i < EHCI_MAX_QTDS; i++)
	{
		if (priv->qtds[i].next_qtd == 0)
		{
			memset(&priv->qtds[i], 0, sizeof(ehci_qtd_t));
			priv->qtds[i].next_qtd = EHCI_LINK_TERMINATE;
			priv->qtds[i].alt_next_qtd = EHCI_LINK_TERMINATE;
			return &priv->qtds[i];
		}
	}
	return NULL;
}

static void ehci_free_qtd_chain(ehci_qtd_t *first)
{
	ehci_qtd_t *cur = first;
	while (cur != NULL)
	{
		const uint32_t next_link = cur->next_qtd;
		cur->next_qtd = 0;
		if (next_link & EHCI_LINK_TERMINATE)
		{
			break;
		}
		cur = (ehci_qtd_t*) (uintptr_t) (next_link & ~0x1FU);
	}
}

static void ehci_fill_qtd_buffers(ehci_qtd_t *qtd, void *buf, uint32_t len)
{
	if (buf == NULL || len == 0)
	{
		return;
	}
	uintptr_t addr = (uintptr_t) buf;
	qtd->buf_ptr[0] = (uint32_t) addr;
	addr = (addr + 0x1000U) & ~0xFFFU;
	for (uint32_t i = 1; i < 5; i++)
	{
		qtd->buf_ptr[i] = (uint32_t) addr;
		addr += 0x1000U;
	}
}

static void ehci_setup_qh_hw(ehci_qh_t *qh, usbh_dev_t *dev, uint8_t ep_addr,
		uint16_t mps, bool is_ctrl, bool is_intr)
{
	const uint8_t ep_num = ep_addr & 0x0FU;
	const uint32_t eps =
			(dev->speed == USBH_SPEED_HIGH) ?
					2U : ((dev->speed == USBH_SPEED_FULL) ? 0U : 1U);
	const uint32_t dtc = (1U << 14); /* Always take Data Toggle from qTD */
	const uint32_t c_bit =
			(is_ctrl && dev->speed != USBH_SPEED_HIGH) ? (1U << 27) : 0U;

	qh->ep_char = (uint32_t) dev->dev_addr | ((uint32_t) ep_num << 8)
			| (eps << 12) | dtc | ((uint32_t) (mps & 0x07FFU) << 16) | c_bit;

	uint32_t cap = (1U << 30); /* Mult = 1 */
	if (dev->hub_addr != 0 && dev->speed != USBH_SPEED_HIGH)
	{
		cap |= ((uint32_t) (dev->hub_addr & 0x7FU) << 16)
				| ((uint32_t) (dev->hub_port & 0x7FU) << 23);
		if (is_intr)
		{
			/* Schedule FS/LS Interrupt Split in uFrame 4 (S-mask=0x10) and complete in uFrames 6,7 (C-mask=0xC0) */
			cap |= (0xC0U << 8) | 0x10U;
		}
	}
	else if (is_intr)
	{
		cap |= 0x01U; /* High-Speed Interrupt S-mask: microframe 0 */
	}
	qh->ep_cap = cap;
}

static void ehci_link_async_qh(ehci_priv_t *priv, ehci_qh_t *qh)
{
	qh->horiz_link = priv->async_head.horiz_link;
	dcache_clean_invalidate((uintptr_t) qh, EHCI_DMA_ALIGN);
	priv->async_head.horiz_link = ((uint32_t) (uintptr_t) qh)
			| EHCI_LINK_TYPE_QH;
	dcache_clean_invalidate((uintptr_t) &priv->async_head, EHCI_DMA_ALIGN);
}

static void ehci_link_periodic_qh(ehci_priv_t *priv, ehci_qh_t *qh)
{
	qh->horiz_link = priv->intr_head.horiz_link;
	dcache_clean_invalidate((uintptr_t) qh, EHCI_DMA_ALIGN);
	priv->intr_head.horiz_link =
			((uint32_t) (uintptr_t) qh) | EHCI_LINK_TYPE_QH;
	dcache_clean_invalidate((uintptr_t) &priv->intr_head, EHCI_DMA_ALIGN);
}

bool usbh_ehci_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup,
		void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx)
{
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;
	ehci_qh_t *const qh = ehci_alloc_qh(priv);
	if (qh == NULL)
		return false;

	ehci_qtd_t *const setup_qtd = ehci_alloc_qtd(priv);
	ehci_qtd_t *const status_qtd = ehci_alloc_qtd(priv);
	ehci_qtd_t *const data_qtd = (len > 0) ? ehci_alloc_qtd(priv) : NULL;

	if (setup_qtd == NULL || status_qtd == NULL
			|| (len > 0 && data_qtd == NULL))
	{
		ehci_free_qtd_chain(setup_qtd);
		ehci_free_qtd_chain(data_qtd);
		ehci_free_qtd_chain(status_qtd);
		ehci_free_qh(qh);
		return false;
	}

	const bool is_in = (setup->bmRequestType & 0x80U) != 0;

	setup_qtd->token = QTD_STS_ACTIVE | QTD_PID_SETUP | (3U << 10) | (8U << 16);
	ehci_fill_qtd_buffers(setup_qtd, (void*) setup, 8U);
	dcache_clean_invalidate((uintptr_t) setup, EHCI_DMA_ALIGN);

	if (data_qtd != NULL)
	{
		setup_qtd->next_qtd = (uint32_t) (uintptr_t) data_qtd;
		data_qtd->next_qtd = (uint32_t) (uintptr_t) status_qtd;
		data_qtd->token = QTD_STS_ACTIVE | (is_in ? QTD_PID_IN : QTD_PID_OUT)

		| (3U << 10) | ((uint32_t) len << 16) | QTD_TOGGLE;
		ehci_fill_qtd_buffers(data_qtd, data, len);
		dcache_clean_invalidate((uintptr_t) data, len);
		dcache_clean_invalidate((uintptr_t) data_qtd, sizeof(*data_qtd));
	}
	else
	{
		setup_qtd->next_qtd = (uint32_t) (uintptr_t) status_qtd;
	}

	status_qtd->next_qtd = EHCI_LINK_TERMINATE;
	status_qtd->token = QTD_STS_ACTIVE | (is_in ? QTD_PID_OUT : QTD_PID_IN)

	| (3U << 10) | QTD_IOC | QTD_TOGGLE;

	dcache_clean_invalidate((uintptr_t) setup_qtd, sizeof(*setup_qtd));
	dcache_clean_invalidate((uintptr_t) status_qtd, sizeof(*status_qtd));

	qh->dev = dev;
	qh->ep_addr = 0;
	qh->total_len = len;
	qh->first_qtd = setup_qtd;
	qh->last_qtd = status_qtd;
	qh->cb = cb;
	qh->ctx = ctx;
	qh->next_qtd = (uint32_t) (uintptr_t) setup_qtd;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	ehci_setup_qh_hw(qh, dev, 0, dev->ep0_mps, true, false);

	ehci_link_async_qh(priv, qh);
	return true;
}

bool usbh_ehci_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data,
		uint32_t len, usbh_xfer_cb_t cb, void *ctx)
{
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;
	ehci_qh_t *const qh = ehci_alloc_qh(priv);
	ehci_qtd_t *const qtd = ehci_alloc_qtd(priv);
	if (qh == NULL || qtd == NULL)
	{
		ehci_free_qtd_chain(qtd);
		ehci_free_qh(qh);
		return false;
	}

	const uint8_t ep_num = ep_addr & 0x0FU;
	const bool is_in = (ep_addr & 0x80U) != 0;
	const uint8_t tog_bit = is_in ? 2U : 1U;
	const uint32_t toggle =
			(dev->ep_toggle[ep_num] & tog_bit) ? QTD_TOGGLE : 0U;

	qtd->next_qtd = EHCI_LINK_TERMINATE;
	qtd->token = QTD_STS_ACTIVE | (is_in ? QTD_PID_IN : QTD_PID_OUT)

	| (3U << 10) | QTD_IOC | ((len & 0x7FFFU) << 16) | toggle;
	ehci_fill_qtd_buffers(qtd, data, len);

	if (len > 0 && data != NULL)
	{
		dcache_clean_invalidate((uintptr_t) data, len);
	}
	dcache_clean_invalidate((uintptr_t) qtd, sizeof(*qtd));

	const uint16_t mps = (dev->speed == USBH_SPEED_HIGH) ? 512U : 64U;
	qh->dev = dev;
	qh->ep_addr = ep_addr;
	qh->total_len = len;
	qh->first_qtd = qtd;
	qh->last_qtd = qtd;
	qh->cb = cb;
	qh->ctx = ctx;
	qh->next_qtd = (uint32_t) (uintptr_t) qtd;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	ehci_setup_qh_hw(qh, dev, ep_addr, mps, false, false);

	ehci_link_async_qh(priv, qh);
	return true;
}

bool usbh_ehci_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps,
		uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb,
		void *ctx)
{
	(void) interval;
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;
	ehci_qh_t *const qh = ehci_alloc_qh(priv);
	ehci_qtd_t *const qtd = ehci_alloc_qtd(priv);
	if (qh == NULL || qtd == NULL)
	{
		ehci_free_qtd_chain(qtd);
		ehci_free_qh(qh);
		return false;
	}

	const uint8_t ep_num = ep_addr & 0x0FU;
	const bool is_in = (ep_addr & 0x80U) != 0;
	const uint8_t tog_bit = is_in ? 2U : 1U;
	const uint32_t toggle =
			(dev->ep_toggle[ep_num] & tog_bit) ? QTD_TOGGLE : 0U;

	qtd->next_qtd = EHCI_LINK_TERMINATE;
	qtd->token = QTD_STS_ACTIVE | (is_in ? QTD_PID_IN : QTD_PID_OUT)

	| (3U << 10) | QTD_IOC | ((uint32_t) len << 16) | toggle;
	ehci_fill_qtd_buffers(qtd, data, len);

	if (len > 0 && data != NULL)
	{
		dcache_clean_invalidate((uintptr_t) data, len);
	}
	dcache_clean_invalidate((uintptr_t) qtd, sizeof(*qtd));

	qh->dev = dev;
	qh->ep_addr = ep_addr;
	qh->total_len = len;
	qh->first_qtd = qtd;
	qh->last_qtd = qtd;
	qh->cb = cb;
	qh->ctx = ctx;
	qh->next_qtd = (uint32_t) (uintptr_t) qtd;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	ehci_setup_qh_hw(qh, dev, ep_addr, mps, false, true);

	ehci_link_periodic_qh(priv, qh);
	return true;
}

static uint32_t ehci_calc_sitd_buf1(uintptr_t pkt_addr, uint32_t xfer_len, bool is_in)
{
    const uintptr_t end_addr = (xfer_len > 0) ? (pkt_addr + xfer_len - 1U) : pkt_addr;
    uint32_t buf1 = (uint32_t)(end_addr & ~(uintptr_t)0xFFFU);
    if (!is_in)
    {
        uint32_t t_count = (xfer_len + 187U) / 188U;
        if (t_count == 0) t_count = 1U;
        if (t_count > 6U) t_count = 6U;
        const uint32_t tp = (t_count > 1U) ? (1U << 3) : 0U;
        buf1 |= tp | t_count;
    }
    return buf1;
}

static void ehci_unlink_periodic_desc(ehci_priv_t *priv, uint32_t fidx, uint32_t target_phys)
{
    uint32_t cur = priv->periodic_list[fidx];
    if (cur == target_phys)
    {
        dcache_invalidate((uintptr_t)(target_phys & ~0x1FU), EHCI_DMA_ALIGN);
        priv->periodic_list[fidx] = *(volatile uint32_t *)(uintptr_t)(target_phys & ~0x1FU);
        return;
    }

    for (uint32_t guard = 0; guard < 16U; guard++)
    {
        if ((cur & EHCI_LINK_TERMINATE) || (cur & 0x06U) == EHCI_LINK_TYPE_QH)
        {
            return;
        }
        volatile uint32_t * const next_ptr = (volatile uint32_t *)(uintptr_t)(cur & ~0x1FU);
        dcache_invalidate((uintptr_t)next_ptr, EHCI_DMA_ALIGN);
        const uint32_t next_val = *next_ptr;
        if (next_val == target_phys)
        {
            dcache_invalidate((uintptr_t)(target_phys & ~0x1FU), EHCI_DMA_ALIGN);
            *next_ptr = *(volatile uint32_t *)(uintptr_t)(target_phys & ~0x1FU);
            dcache_clean_invalidate((uintptr_t)next_ptr, EHCI_DMA_ALIGN);
            return;
        }
        cur = next_val;
    }
}

bool usbh_ehci_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval,
                          uint8_t *ring_buf, uint16_t pkt_stride, uint8_t num_pkts,
                          usbh_isoc_cb_t cb, void *ctx)
{
    (void)interval;
    if (dev == NULL || ring_buf == NULL || num_pkts == 0 || num_pkts > EHCI_MAX_ISOC_DESCS)
    {
        return false;
    }

    ehci_priv_t * const priv = (ehci_priv_t *)dev->host->ehci_priv;
    ehci_isoc_stream_t *strm = NULL;
    for (uint32_t i = 0; i < EHCI_MAX_ISOC_STREAMS; i++)
    {
        if (!priv->isoc[i].active)
        {
            strm = &priv->isoc[i];
            break;
        }
    }
    if (strm == NULL)
    {
        return false;
    }

    memset(strm, 0, sizeof(*strm));
    strm->active     = true;
    strm->is_split   = (dev->hub_addr != 0 && dev->speed != USBH_SPEED_HIGH);
    strm->dev        = dev;
    strm->ep_addr    = ep_addr;
    strm->mps        = mps & 0x07FFU;
    strm->ring_buf   = ring_buf;
    strm->pkt_stride = pkt_stride;
    strm->num_pkts   = num_pkts;
    strm->tail_idx   = 0;
    strm->cb         = cb;
    strm->ctx        = ctx;

    const uint8_t  ep_num      = ep_addr & 0x0FU;
    const bool     is_in       = (ep_addr & 0x80U) != 0;
    const uint32_t start_frame = ((dev->host->ehci_op->FRINDEX >> 3) + 8U) & (EHCI_FRAME_LIST_SIZE - 1U);
    strm->next_frame           = (start_frame + num_pkts) & (EHCI_FRAME_LIST_SIZE - 1U);

    dcache_clean_invalidate((uintptr_t)ring_buf, (uint32_t)pkt_stride * num_pkts);

    for (uint8_t k = 0; k < num_pkts; k++)
    {
        const uintptr_t pkt_addr = (uintptr_t)(ring_buf + (uint32_t)k * pkt_stride);
        const uint32_t  fidx     = (start_frame + k) & (EHCI_FRAME_LIST_SIZE - 1U);
        strm->frame_idx[k]       = (uint16_t)fidx;

        if (!strm->is_split)
        {
            ehci_itd_t * const itd = &strm->itd[k];
            memset(itd, 0, sizeof(*itd));
            itd->buf_ptr[0] = ((uint32_t)pkt_addr & ~0xFFFU) | ((uint32_t)ep_num << 8) | dev->dev_addr;
            itd->buf_ptr[1] = (((uint32_t)pkt_addr + 0x1000U) & ~0xFFFU) | (is_in ? (1U << 11) : 0U) | strm->mps;
            itd->buf_ptr[2] = 1U;
            itd->xact[0]    = ITD_XACT_ACTIVE | ((uint32_t)strm->mps << 16) | ITD_XACT_IOC | ((uint32_t)pkt_addr & 0xFFFU);
            itd->next_link  = priv->periodic_list[fidx];
            dcache_clean_invalidate((uintptr_t)itd, sizeof(*itd));
            priv->periodic_list[fidx] = ((uint32_t)(uintptr_t)itd) | EHCI_LINK_TYPE_ITD;
        }
        else
        {
            ehci_sitd_t * const sitd = &strm->sitd[k];
            memset(sitd, 0, sizeof(*sitd));
            sitd->ep_char    = (is_in ? (1U << 31) : 0U)
                             | ((uint32_t)(dev->hub_port & 0x7FU) << 24)
                             | ((uint32_t)(dev->hub_addr & 0x7FU) << 16)
                             | ((uint32_t)ep_num << 8)
                             | dev->dev_addr;

            if (!is_in)
            {
                uint32_t t_count = (strm->mps + 187U) / 188U;
                if (t_count == 0) t_count = 1U;
                if (t_count > 6U) t_count = 6U;
                sitd->schedule = ((1U << t_count) - 1U); /* e.g. 0x03 for 192 bytes (uFrame 0 & 1) */
            }
            else
            {
                sitd->schedule = (0xF0U << 8) | 0x04U; /* Start-Split in uFrame 2, Complete-Split in uFrames 4,5,6,7 */
            }

            sitd->state      = SITD_IOC | ((uint32_t)strm->mps << 16) | SITD_STS_ACTIVE;
            sitd->buf_ptr[0] = (uint32_t)pkt_addr;
            sitd->buf_ptr[1] = ehci_calc_sitd_buf1(pkt_addr, strm->mps, is_in);
            sitd->back_link  = EHCI_LINK_TERMINATE;
            sitd->next_link  = priv->periodic_list[fidx];
            dcache_clean_invalidate((uintptr_t)sitd, sizeof(*sitd));
            priv->periodic_list[fidx] = ((uint32_t)(uintptr_t)sitd) | EHCI_LINK_TYPE_SITD;
        }
    }

    dcache_clean_invalidate((uintptr_t)priv->periodic_list, sizeof(priv->periodic_list));
    return true;
}

void usbh_ehci_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr)
{
	if (dev == NULL || dev->host == NULL)
		return;
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;
	for (uint32_t i = 0; i < EHCI_MAX_ISOC_STREAMS; i++)
	{
		ehci_isoc_stream_t *const strm = &priv->isoc[i];
		if (strm->active && strm->dev == dev && strm->ep_addr == ep_addr)
		{
			strm->active = false;
			for (uint8_t k = 0; k < strm->num_pkts; k++)
			{
				const uint32_t phys =
						!strm->is_split ?
								(((uint32_t) (uintptr_t) &strm->itd[k])
										| EHCI_LINK_TYPE_ITD) :
								(((uint32_t) (uintptr_t) &strm->sitd[k])
										| EHCI_LINK_TYPE_SITD);
				ehci_unlink_periodic_desc(priv, strm->frame_idx[k], phys);
			}
			dcache_clean_invalidate((uintptr_t) priv->periodic_list,
					sizeof(priv->periodic_list));
		}
	}
}

static void ehci_sync_async_doorbell(usbh_host_t *host)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	op->USBSTS = EHCI_STS_IAA;
	op->USBCMD |= EHCI_CMD_IAAD;

	const hwtimcountfast_t t0 = timestamp_get_delta(0);
	const hwtimcountfast_t dt = timestamp_get_ms(2);
	while (!(op->USBSTS & EHCI_STS_IAA))
	{
		if (timestamp_get_delta(t0) >= dt)
		{
			break;
		}
	}
	op->USBSTS = EHCI_STS_IAA;
}

static void ehci_unlink_qh(ehci_qh_t *head, ehci_qh_t *target)
{
	const uint32_t target_phys = ((uint32_t) (uintptr_t) target)
			| EHCI_LINK_TYPE_QH;
	ehci_qh_t *cur = head;

	for (uint32_t guard = 0; guard < EHCI_MAX_QHS + 2U; guard++)
	{
		dcache_invalidate((uintptr_t) cur, EHCI_DMA_ALIGN);
		const uint32_t next_link = cur->horiz_link;
		if (next_link == target_phys)
		{
			cur->horiz_link = target->horiz_link;
			dcache_clean_invalidate((uintptr_t) cur, EHCI_DMA_ALIGN);
			return;
		}
		if ((next_link & EHCI_LINK_TERMINATE)
				|| (next_link & ~0x1FU) == (uintptr_t) head)
		{
			return;
		}
		cur = (ehci_qh_t*) (uintptr_t) (next_link & ~0x1FU);
	}
}

static void ehci_process_completed_qhs(usbh_host_t *host, ehci_priv_t *priv)
{
	for (uint32_t i = 0; i < EHCI_MAX_QHS; i++)
	{
		ehci_qh_t *const qh = &priv->qhs[i];
		if (!qh->in_use || qh->last_qtd == NULL)
		{
			continue;
		}

		dcache_invalidate((uintptr_t) qh, EHCI_DMA_ALIGN);
		dcache_invalidate((uintptr_t) qh->last_qtd, sizeof(ehci_qtd_t));

		const uint32_t qh_token = qh->token;
		const uint32_t last_token = qh->last_qtd->token;
		const bool is_halted = (qh_token & QTD_STS_HALTED) != 0;

		if ((last_token & QTD_STS_ACTIVE) && !is_halted)
		{
			continue;
		}

		const uint32_t err_token = is_halted ? qh_token : last_token;
		if (is_halted)
		{
			PRINTF("EHCI QH halted: ep=%02X qh_token=0x%08lX cur_qtd=0x%08lX\n",
					(unsigned) qh->ep_addr, (unsigned long) qh_token,
					(unsigned long) qh->cur_qtd);
		}

		const bool is_intr = ((qh->ep_cap & 0xFFU) != 0);
		if (is_intr)
		{
			ehci_unlink_qh(&priv->intr_head, qh);
		}
		else
		{
			ehci_unlink_qh(&priv->async_head, qh);
			ehci_sync_async_doorbell(host);
		}

		usbh_xfer_status_t st = USBH_XFER_OK;
		if (err_token & QTD_STS_HALTED)
		{
			st = (err_token
					& (QTD_STS_BUFERR | QTD_STS_BABBLE | QTD_STS_XACTERR)) ?
					USBH_XFER_ERR : USBH_XFER_STALL;
		}

		const uint32_t rem = (last_token >> 16) & 0x7FFFU;
		const uint32_t actual =
				(qh->total_len >= rem) ? (qh->total_len - rem) : 0U;

		if (qh->ep_addr != 0 && st == USBH_XFER_OK)
		{
			const uint8_t ep_num = qh->ep_addr & 0x0FU;
			const uint8_t tog_bit = (qh->ep_addr & 0x80U) ? 2U : 1U;
			if (qh_token & QTD_TOGGLE)
			{
				qh->dev->ep_toggle[ep_num] |= tog_bit;
			}
			else
			{
				qh->dev->ep_toggle[ep_num] &= ~tog_bit;
			}
		}

		usbh_dev_t *const dev = qh->dev;
		const uint8_t ep_addr = qh->ep_addr;
		const usbh_xfer_cb_t cb = qh->cb;
		void *const ctx = qh->ctx;

		ehci_free_qtd_chain(qh->first_qtd);
		ehci_free_qh(qh);

		if (cb != NULL)
		{
			cb(dev, ep_addr, st, actual, ctx);
		}
	}
}

static void ehci_process_isoc_rings(usbh_host_t *host, ehci_priv_t *priv)
{
    const uint32_t cur_frame = (host->ehci_op->FRINDEX >> 3) & (EHCI_FRAME_LIST_SIZE - 1U);

    for (uint32_t i = 0; i < EHCI_MAX_ISOC_STREAMS; i++)
    {
        ehci_isoc_stream_t * const strm = &priv->isoc[i];
        if (!strm->active)
        {
            continue;
        }

        const bool is_in = (strm->ep_addr & 0x80U) != 0;

        /* Keep strm->next_frame strictly 4..64 frames ahead of hardware cur_frame */
        const uint32_t ahead = (strm->next_frame - cur_frame) & (EHCI_FRAME_LIST_SIZE - 1U);
        if (ahead < 4U || ahead > 64U)
        {
            strm->next_frame = (cur_frame + 8U) & (EHCI_FRAME_LIST_SIZE - 1U);
        }

        for (uint8_t step = 0; step < strm->num_pkts; step++)
        {
            const uint8_t   k        = strm->tail_idx;
            uint8_t * const pkt_buf  = strm->ring_buf + (uint32_t)k * strm->pkt_stride;
            const uintptr_t pkt_addr = (uintptr_t)pkt_buf;

            if (!strm->is_split)
            {
                ehci_itd_t * const itd = &strm->itd[k];
                dcache_invalidate((uintptr_t)itd, sizeof(*itd));
                const uint32_t xact0 = itd->xact[0];
                if (xact0 & ITD_XACT_ACTIVE)
                {
                    break;
                }

                const uint32_t actual = (xact0 >> 16) & 0x0FFFU;
                if (is_in && actual > 0) dcache_invalidate(pkt_addr, actual);
                if (strm->cb != NULL)    strm->cb(strm->dev, strm->ep_addr, pkt_buf, actual, strm->ctx);
                if (!is_in)              dcache_clean_invalidate(pkt_addr, strm->mps);

                const uint32_t itd_phys = ((uint32_t)(uintptr_t)itd) | EHCI_LINK_TYPE_ITD;
                ehci_unlink_periodic_desc(priv, strm->frame_idx[k], itd_phys);

                const uint32_t next_fidx = strm->next_frame & (EHCI_FRAME_LIST_SIZE - 1U);
                strm->next_frame         = (strm->next_frame + 1U) & (EHCI_FRAME_LIST_SIZE - 1U);
                strm->frame_idx[k]       = (uint16_t)next_fidx;

                itd->xact[0]   = ITD_XACT_ACTIVE | ((uint32_t)strm->mps << 16) | ITD_XACT_IOC | ((uint32_t)pkt_addr & 0xFFFU);
                itd->next_link = priv->periodic_list[next_fidx];
                dcache_clean_invalidate((uintptr_t)itd, sizeof(*itd));
                priv->periodic_list[next_fidx] = itd_phys;
            }
            else
            {
                ehci_sitd_t * const sitd = &strm->sitd[k];
                dcache_invalidate((uintptr_t)sitd, sizeof(*sitd));
                const uint32_t st = sitd->state;
                if (st & SITD_STS_ACTIVE)
                {
                    break;
                }

                if (0)
                {
    				if (is_in)
    				{
    					static uint8_t dbg_cnt = 0;
    					if (dbg_cnt < 16)
    					{
    						dbg_cnt++;
    						PRINTF("SITD ep=%02X k=%u cur=%lu fidx=%u st=0x%08lX\n",
    							(unsigned)strm->ep_addr, (unsigned)k, (unsigned long)cur_frame,
    							(unsigned)strm->frame_idx[k], (unsigned long)st);
    					}
    				}
                }

                const uint32_t rem    = (st >> 16) & 0x03FFU;
                const uint32_t actual = (strm->mps >= rem) ? (strm->mps - rem) : 0U;
                if (is_in && actual > 0) dcache_invalidate(pkt_addr, actual);
                if (strm->cb != NULL)    strm->cb(strm->dev, strm->ep_addr, pkt_buf, actual, strm->ctx);
                if (!is_in)              dcache_clean_invalidate(pkt_addr, strm->mps);

                const uint32_t sitd_phys = ((uint32_t)(uintptr_t)sitd) | EHCI_LINK_TYPE_SITD;
                ehci_unlink_periodic_desc(priv, strm->frame_idx[k], sitd_phys);

                const uint32_t next_fidx = strm->next_frame & (EHCI_FRAME_LIST_SIZE - 1U);
                strm->next_frame         = (strm->next_frame + 1U) & (EHCI_FRAME_LIST_SIZE - 1U);
                strm->frame_idx[k]       = (uint16_t)next_fidx;

                sitd->buf_ptr[0] = (uint32_t)pkt_addr;
                sitd->buf_ptr[1] = ehci_calc_sitd_buf1(pkt_addr, strm->mps, is_in);
                sitd->state      = SITD_IOC | ((uint32_t)strm->mps << 16) | SITD_STS_ACTIVE;
                sitd->next_link  = priv->periodic_list[next_fidx];
                dcache_clean_invalidate((uintptr_t)sitd, sizeof(*sitd));
                priv->periodic_list[next_fidx] = sitd_phys;
            }

            strm->tail_idx = (uint8_t)((k + 1U) % strm->num_pkts);
        }
        dcache_clean_invalidate((uintptr_t)priv->periodic_list, sizeof(priv->periodic_list));
    }
}

static LCLSPINLOCK_t ehcilock;
void usbh_ehci_poll(usbh_host_t *host)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	ehci_priv_t *const priv = (ehci_priv_t*) host->ehci_priv;
	if (priv == NULL)
	{
		return;
	}


	if (host->root_connected)
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(&ehcilock, &oldIrql, USBSYS_IRQL);
		ehci_process_isoc_rings(host, priv);
		IRQLSPIN_UNLOCK(&ehcilock, oldIrql);
	}
	if (!host->root_connected && !priv->port_reset_pending
			&& host->root_owner == USBH_HCD_EHCI)
	{
		const uint32_t portsc = op->PORTSC[0];
		if (!(portsc & EHCI_PORTSC_PO) && (portsc & EHCI_PORTSC_CCS))
		{
			PRINTF("EHCI poll: initial device detected (PORTSC=0x%08lX)\n",
					(unsigned long) portsc);
			if ((portsc & EHCI_PORTSC_LS_MASK) == EHCI_PORTSC_LS_KSTATE)
			{
				usbh_hcd_handover_to_ohci(host);
			}
			else
			{
				uint32_t reset_cmd = op->PORTSC[0]
						& ~(EHCI_PORTSC_W1C_MASK | EHCI_PORTSC_PE);
				reset_cmd |= EHCI_PORTSC_PR;
				op->PORTSC[0] = reset_cmd;
				priv->port_reset_pending = true;
				priv->reset_start_ts = timestamp_get_delta(0);
			}
		}
		return;
	}

	if (!priv->port_reset_pending)
	{
		return;
	}

	if (timestamp_get_delta(priv->reset_start_ts) < timestamp_get_ms(50))
	{
		return;
	}

	priv->port_reset_pending = false;
	uint32_t portsc = op->PORTSC[0] & ~EHCI_PORTSC_W1C_MASK;
	portsc &= ~EHCI_PORTSC_PR;
	op->PORTSC[0] = portsc;

	const hwtimcountfast_t t0 = timestamp_get_delta(0);
	const hwtimcountfast_t dt = timestamp_get_ms(2);
	while (op->PORTSC[0] & EHCI_PORTSC_PR)
	{
		if (timestamp_get_delta(t0) >= dt)
		{
			break;
		}
	}

	local_delay_ms(20);

	portsc = op->PORTSC[0];
	if (!(portsc & EHCI_PORTSC_CCS))
	{
		return;
	}

	if (portsc & EHCI_PORTSC_PE)
	{
		usbh_hcd_on_root_connect(host, USBH_HCD_EHCI, USBH_SPEED_HIGH);
	}
	else
	{
		usbh_hcd_handover_to_ohci(host);
	}
}

void usbh_ehci_irq(usbh_host_t *host)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	ehci_priv_t *const priv = (ehci_priv_t*) host->ehci_priv;
	if (priv == NULL)
	{
		return;
	}
	const uint32_t sts = op->USBSTS & op->USBINTR;
	if (sts == 0)
	{
		return;
	}
	op->USBSTS = sts;
	if (sts & EHCI_STS_PCD)
	{
		const uint32_t portsc = op->PORTSC[0];
		if (portsc & EHCI_PORTSC_W1C_MASK)
		{
			op->PORTSC[0] = (portsc & ~EHCI_PORTSC_W1C_MASK)
					| (portsc & EHCI_PORTSC_W1C_MASK);
		}
		if (!(portsc & EHCI_PORTSC_PO))
		{
			if (portsc & EHCI_PORTSC_CCS)
			{
				if ((portsc & EHCI_PORTSC_LS_MASK) == EHCI_PORTSC_LS_KSTATE)
				{
					usbh_hcd_handover_to_ohci(host);
				}
				else if (!host->root_connected && !priv->port_reset_pending)
				{
					uint32_t reset_cmd = op->PORTSC[0]
							& ~(EHCI_PORTSC_W1C_MASK | EHCI_PORTSC_PE);
					reset_cmd |= EHCI_PORTSC_PR;
					op->PORTSC[0] = reset_cmd;
					priv->port_reset_pending = true;
					priv->reset_start_ts = timestamp_get_delta(0);
				}
			}
			else
			{
				priv->port_reset_pending = false;
				if (host->root_connected && host->root_owner == USBH_HCD_EHCI)
				{
					usbh_hcd_on_root_disconnect(host, USBH_HCD_EHCI);
				}
			}
		}
	}
	if (sts & (EHCI_STS_USBINT | EHCI_STS_USBERRINT))
	{
		ehci_process_completed_qhs(host, priv);
		ehci_process_isoc_rings(host, priv);
	}
}
