/*
 * usbh_ehci.c
 * EHCI Host Controller Driver for Allwinner T507-H
 * Full 64-byte D-Cache line coherency (Cortex-A53) & explicit registers.
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
#include "clocks.h"
#include "usbh_hcd_priv.h"
#include "formats.h"
#include "buffers.h"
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
#define EHCI_MAX_QHS            32U
#define EHCI_MAX_QTDS           64U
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
	bool retiring;
	bool is_in;
	usbh_dev_t *dev;
	uint8_t ep_addr;
	void *data_buf;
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
	uint8_t num_pkts;
	uint8_t tail_idx;
	const buf_vtable_t *buf_vt;
	uintptr_t pkt_bufs[EHCI_MAX_ISOC_DESCS];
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
	bool iaa_pending;
	hwtimcountfast_t reset_start_ts;
} ehci_priv_t;

static ehci_priv_t g_ehci_priv_pool[4];
static LCLSPINLOCK_t g_ehci_lock = IRQLSPINLOCK_INIT;

static void ehci_dcache_align_range(const void *buf, uint32_t len,
		uintptr_t *aligned_start, uint32_t *aligned_len)
{
	const uintptr_t row = (uintptr_t) DCACHEROWSIZE;
	const uintptr_t start = (uintptr_t) buf & ~(row - 1U);
	const uintptr_t end = ((uintptr_t) buf + (uintptr_t) len + (row - 1U))
			& ~(row - 1U);
	*aligned_start = start;
	*aligned_len = (uint32_t) (end - start);
}

static void ehci_dcache_prep_buf(const void *buf, uint32_t len)
{
	if (buf == NULL || len == 0U)
	{
		return;
	}
	uintptr_t aligned_start = 0U;
	uint32_t aligned_len = 0U;
	ehci_dcache_align_range(buf, len, &aligned_start, &aligned_len);
	dcache_clean_invalidate(aligned_start, aligned_len);
}

static void ehci_dcache_finish_in(const void *buf, uint32_t len)
{
	if (buf == NULL || len == 0U)
	{
		return;
	}
	uintptr_t aligned_start = 0U;
	uint32_t aligned_len = 0U;
	ehci_dcache_align_range(buf, len, &aligned_start, &aligned_len);
	dcache_invalidate(aligned_start, aligned_len);
}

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
//	PRINTF("EHCI init: priv=%p async_head=%p\n", (void*) priv, (void*) &priv->async_head);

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
	ehci_dcache_prep_buf(&priv->intr_head, sizeof(priv->intr_head));

	for (uint32_t i = 0; i < EHCI_FRAME_LIST_SIZE; i++)
	{
		priv->periodic_list[i] = ((uint32_t) (uintptr_t) &priv->intr_head)
				| EHCI_LINK_TYPE_QH;
	}
	ehci_dcache_prep_buf(priv->periodic_list, sizeof(priv->periodic_list));

	priv->async_head.horiz_link = ((uint32_t) (uintptr_t) &priv->async_head)
			| EHCI_LINK_TYPE_QH;
	priv->async_head.ep_char = (1U << 15) | (2U << 12);
	priv->async_head.ep_cap = (1U << 30);
	priv->async_head.next_qtd = EHCI_LINK_TERMINATE;
	priv->async_head.token = QTD_STS_HALTED;
	ehci_dcache_prep_buf(&priv->async_head, sizeof(priv->async_head));

	op->CTRLDSSEGMENT = 0;
	op->PERIODICLISTBASE = (uint32_t) (uintptr_t) priv->periodic_list;
	op->ASYNCLISTADDR = (uint32_t) (uintptr_t) &priv->async_head;
	op->USBSTS = 0x3FU;
	op->USBINTR = EHCI_STS_USBINT | EHCI_STS_USBERRINT | EHCI_STS_PCD

	| EHCI_STS_HSE | EHCI_STS_IAA;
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
	ehci_dcache_prep_buf(qh, EHCI_DMA_ALIGN);
	priv->async_head.horiz_link = ((uint32_t) (uintptr_t) qh)
			| EHCI_LINK_TYPE_QH;
	ehci_dcache_prep_buf(&priv->async_head, EHCI_DMA_ALIGN);
}

static void ehci_link_periodic_qh(ehci_priv_t *priv, ehci_qh_t *qh)
{
	qh->horiz_link = priv->intr_head.horiz_link;
	ehci_dcache_prep_buf(qh, EHCI_DMA_ALIGN);
	priv->intr_head.horiz_link =
			((uint32_t) (uintptr_t) qh) | EHCI_LINK_TYPE_QH;
	ehci_dcache_prep_buf(&priv->intr_head, EHCI_DMA_ALIGN);
}

bool usbh_ehci_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup,
		void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx)
{
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	ehci_qh_t *const qh = ehci_alloc_qh(priv);
	if (qh == NULL)
	{
		IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
		return false;
	}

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
		IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
		return false;
	}

	const bool is_in = (setup->bmRequestType & 0x80U) != 0;

	setup_qtd->token = QTD_STS_ACTIVE | QTD_PID_SETUP | (3U << 10) | (8U << 16);
	ehci_fill_qtd_buffers(setup_qtd, (void*) setup, 8U);
	ehci_dcache_prep_buf(setup, 8U);

	if (data_qtd != NULL)
	{
		setup_qtd->next_qtd = (uint32_t) (uintptr_t) data_qtd;
		data_qtd->next_qtd = (uint32_t) (uintptr_t) status_qtd;
		data_qtd->token = QTD_STS_ACTIVE | (is_in ? QTD_PID_IN : QTD_PID_OUT)

		| (3U << 10) | ((uint32_t) len << 16) | QTD_TOGGLE;
		ehci_fill_qtd_buffers(data_qtd, data, len);
		ehci_dcache_prep_buf(data, len);
		ehci_dcache_prep_buf(data_qtd, sizeof(*data_qtd));
	}
	else
	{
		setup_qtd->next_qtd = (uint32_t) (uintptr_t) status_qtd;
	}

	status_qtd->next_qtd = EHCI_LINK_TERMINATE;
	status_qtd->token = QTD_STS_ACTIVE | (is_in ? QTD_PID_OUT : QTD_PID_IN)

	| (3U << 10) | QTD_IOC | QTD_TOGGLE;

	ehci_dcache_prep_buf(setup_qtd, sizeof(*setup_qtd));
	ehci_dcache_prep_buf(status_qtd, sizeof(*status_qtd));

	qh->retiring = false;
	qh->is_in = is_in;
	qh->dev = dev;
	qh->ep_addr = 0;
	qh->data_buf = data;
	qh->total_len = len;
	qh->first_qtd = setup_qtd;
	qh->last_qtd = status_qtd;
	qh->cb = cb;
	qh->ctx = ctx;
	qh->next_qtd = (uint32_t) (uintptr_t) setup_qtd;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	ehci_setup_qh_hw(qh, dev, 0, dev->ep0_mps, true, false);

	ehci_link_async_qh(priv, qh);
	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
	return true;
}

bool usbh_ehci_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data,
		uint32_t len, usbh_xfer_cb_t cb, void *ctx)
{
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	ehci_qh_t *const qh = ehci_alloc_qh(priv);
	ehci_qtd_t *const qtd = ehci_alloc_qtd(priv);
	if (qh == NULL || qtd == NULL)
	{
		ehci_free_qtd_chain(qtd);
		ehci_free_qh(qh);
		IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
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

	ehci_dcache_prep_buf(data, len);
	ehci_dcache_prep_buf(qtd, sizeof(*qtd));

	const uint16_t mps = (dev->speed == USBH_SPEED_HIGH) ? 512U : 64U;
	qh->retiring = false;
	qh->is_in = is_in;
	qh->dev = dev;
	qh->ep_addr = ep_addr;
	qh->data_buf = data;
	qh->total_len = len;
	qh->first_qtd = qtd;
	qh->last_qtd = qtd;
	qh->cb = cb;
	qh->ctx = ctx;
	qh->next_qtd = (uint32_t) (uintptr_t) qtd;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	ehci_setup_qh_hw(qh, dev, ep_addr, mps, false, false);

	ehci_link_async_qh(priv, qh);
	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
	return true;
}

bool usbh_ehci_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps,
		uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb,
		void *ctx)
{
	(void) interval;
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	ehci_qh_t *const qh = ehci_alloc_qh(priv);
	ehci_qtd_t *const qtd = ehci_alloc_qtd(priv);
	if (qh == NULL || qtd == NULL)
	{
		ehci_free_qtd_chain(qtd);
		ehci_free_qh(qh);
		IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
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

	ehci_dcache_prep_buf(data, len);
	ehci_dcache_prep_buf(qtd, sizeof(*qtd));

	qh->retiring = false;
	qh->is_in = is_in;
	qh->dev = dev;
	qh->ep_addr = ep_addr;
	qh->data_buf = data;
	qh->total_len = len;
	qh->first_qtd = qtd;
	qh->last_qtd = qtd;
	qh->cb = cb;
	qh->ctx = ctx;
	qh->next_qtd = (uint32_t) (uintptr_t) qtd;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	ehci_setup_qh_hw(qh, dev, ep_addr, mps, false, true);

	ehci_link_periodic_qh(priv, qh);
	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
	return true;
}
static uint32_t ehci_calc_sitd_buf1(uintptr_t pkt_addr, uint32_t xfer_len,
bool is_in)
{
	const uintptr_t end_addr =
			(xfer_len > 0) ? (pkt_addr + xfer_len - 1U) : pkt_addr;
	uint32_t buf1 = (uint32_t) (end_addr & ~(uintptr_t) 0xFFFU);
	if (!is_in)
	{
		uint32_t t_count = (xfer_len + 187U) / 188U;
		if (t_count == 0)
			t_count = 1U;
		if (t_count > 6U)
			t_count = 6U;
		const uint32_t tp = (t_count > 1U) ? (1U << 3) : 0U;
		buf1 |= tp | t_count;
	}
	return buf1;
}

/* Вызывается только при уже захваченном g_ehci_lock */
static void ehci_arm_async_doorbell_locked(usbh_host_t *host, ehci_priv_t *priv)
{
	if (!priv->iaa_pending)
	{
		usbh_ehci_op_regs_t *const op = host->ehci_op;
		priv->iaa_pending = true;
		op->USBSTS = EHCI_STS_IAA;
		op->USBCMD |= EHCI_CMD_IAAD;
	}
}

static void ehci_reap_retired_qhs(usbh_host_t *host, ehci_priv_t *priv)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	priv->iaa_pending = false;
	bool more_pending = false;

	for (uint32_t i = 0; i < EHCI_MAX_QHS; i++)
	{
		ehci_qh_t *const qh = &priv->qhs[i];
		if (!qh->in_use || !qh->retiring)
		{
			continue;
		}
		if (qh->first_qtd != NULL)
		{
			ehci_free_qtd_chain(qh->first_qtd);
			qh->first_qtd = NULL;
		}
		qh->retiring = false;
		ehci_free_qh(qh);
	}

	for (uint32_t i = 0; i < EHCI_MAX_QHS; i++)
	{
		if (priv->qhs[i].in_use && priv->qhs[i].retiring)
		{
			more_pending = true;
			break;
		}
	}
	if (more_pending)
	{
		ehci_arm_async_doorbell_locked(host, priv);
	}

	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
}

static void ehci_unlink_qh(ehci_qh_t *head, ehci_qh_t *target)
{
	const uint32_t target_phys = ((uint32_t) (uintptr_t) target)
			| EHCI_LINK_TYPE_QH;
	ehci_qh_t *cur = head;

	for (uint32_t guard = 0; guard < EHCI_MAX_QHS + 2U; guard++)
	{
		ehci_dcache_finish_in(cur, EHCI_DMA_ALIGN);
		const uint32_t next_link = cur->horiz_link;
		if (next_link == target_phys)
		{
			cur->horiz_link = target->horiz_link;
			ehci_dcache_prep_buf(cur, EHCI_DMA_ALIGN);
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
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	for (uint32_t i = 0; i < EHCI_MAX_QHS; i++)
	{
		ehci_qh_t *const qh = &priv->qhs[i];
		if (!qh->in_use || qh->retiring || qh->last_qtd == NULL)
		{
			continue;
		}

		ehci_dcache_finish_in(qh, EHCI_DMA_ALIGN);
		ehci_dcache_finish_in(qh->last_qtd, sizeof(ehci_qtd_t));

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
				(!is_halted && qh->total_len >= rem) ?
						(qh->total_len - rem) : 0U;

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
		const bool is_in = qh->is_in;
		void *const data_buf = qh->data_buf;
		const uint32_t total_len = qh->total_len;
		const usbh_xfer_cb_t cb = qh->cb;
		void *const ctx = qh->ctx;
		const bool fallback_ohci = (ep_addr == 0U)
				&& (dev != NULL && dev->dev_addr == 0U && dev->hub_addr == 0U)
				&& ((err_token & QTD_STS_XACTERR) != 0U)
				&& (host->root_owner == USBH_HCD_EHCI);

		if (is_intr)
		{
			ehci_free_qtd_chain(qh->first_qtd);
			ehci_free_qh(qh);
		}
		else
		{
			qh->last_qtd = NULL;
			qh->retiring = true;
			ehci_arm_async_doorbell_locked(host, priv);
		}

		IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);

		if (fallback_ohci)
		{
			PRINTF("EHCI root ep0 XactErr -> handing over to Companion OHCI\n");
			if (host->root_connected && host->root_owner == USBH_HCD_EHCI)
			{
				usbh_hcd_on_root_disconnect(host, USBH_HCD_EHCI);
			}
			usbh_hcd_handover_to_ohci(host);
			IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);
			continue;
		}

		if (is_in)
		{
			ehci_dcache_finish_in(data_buf, total_len);
		}
		if (cb != NULL)
		{
			cb(dev, ep_addr, st, actual, ctx);
		}

		IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);
	}

	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
}


static void ehci_rebuild_periodic_list(ehci_priv_t *priv)
{
	for (uint32_t f = 0; f < EHCI_FRAME_LIST_SIZE; f++)
	{
		priv->periodic_list[f] = ((uint32_t) (uintptr_t) &priv->intr_head)
				| EHCI_LINK_TYPE_QH;
	}

	for (uint32_t i = 0; i < EHCI_MAX_ISOC_STREAMS; i++)
	{
		ehci_isoc_stream_t *const strm = &priv->isoc[i];
		if (!strm->active)
		{
			continue;
		}
		for (uint32_t f = 0; f < EHCI_FRAME_LIST_SIZE; f++)
		{
			const uint8_t k = (uint8_t) (f % strm->num_pkts);
			if (!strm->is_split)
			{
				ehci_itd_t *const itd = &strm->itd[k];
				itd->next_link = priv->periodic_list[f];
				priv->periodic_list[f] = ((uint32_t) (uintptr_t) itd)
						| EHCI_LINK_TYPE_ITD;
			}
			else
			{
				ehci_sitd_t *const sitd = &strm->sitd[k];
				sitd->next_link = priv->periodic_list[f];
				priv->periodic_list[f] = ((uint32_t) (uintptr_t) sitd)
						| EHCI_LINK_TYPE_SITD;
			}
		}
		if (!strm->is_split)
		{
			ehci_dcache_prep_buf(strm->itd, sizeof(strm->itd));
		}
		else
		{
			ehci_dcache_prep_buf(strm->sitd, sizeof(strm->sitd));
		}
	}

	ehci_dcache_prep_buf(priv->periodic_list, sizeof(priv->periodic_list));
}

static uintptr_t ehci_isoc_acquire_buf(const buf_vtable_t *vt, bool is_in)
{
	const uint32_t csize = (uint32_t) vt->cachesize();
	const uint32_t dsize = (uint32_t) vt->datasize();

	if (is_in)
	{
		const uintptr_t addr = vt->allocate();
		if (addr != 0 && csize > 0)
		{
			dcache_invalidate(addr, csize);
		}
		return addr;
	}
	else
	{
		uintptr_t addr = vt->getfilled();
		if (addr == 0)
		{
			addr = vt->allocate();
			if (addr != 0 && dsize > 0)
			{
				memset((void*) addr, 0, dsize);
			}
		}
		if (addr != 0 && csize > 0)
		{
			dcache_clean(addr, csize);
		}
		return addr;
	}
}

bool usbh_ehci_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps,
		uint8_t interval, uint8_t num_pkts, const buf_vtable_t *buf_vt,
		usbh_isoc_cb_t cb, void *ctx)
{
	(void) interval;
	if (dev == NULL || buf_vt == NULL
			|| num_pkts == 0 || num_pkts > EHCI_MAX_ISOC_DESCS)
	{
		return false;
	}

	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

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
		IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
		return false;
	}

	memset(strm, 0, sizeof(*strm));
	strm->is_split = (dev->hub_addr != 0 && dev->speed != USBH_SPEED_HIGH);
	strm->dev = dev;
	strm->ep_addr = ep_addr;
	strm->mps = mps & 0x07FFU;
	strm->num_pkts = num_pkts;
	strm->buf_vt = buf_vt;
	strm->cb = cb;
	strm->ctx = ctx;

	const uint8_t ep_num = ep_addr & 0x0FU;
	const bool is_in = (ep_addr & 0x80U) != 0;

	for (uint8_t k = 0; k < num_pkts; k++)
	{
		const uintptr_t pkt_addr = ehci_isoc_acquire_buf(buf_vt, is_in);
		if (pkt_addr == 0)
		{
			for (uint8_t j = 0; j < k; j++)
			{
				if (strm->pkt_bufs[j] != 0)
				{
					buf_vt->release(strm->pkt_bufs[j]);
				}
			}
			IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
			return false;
		}
		strm->pkt_bufs[k] = pkt_addr;

		if (!strm->is_split)
		{
			ehci_itd_t *const itd = &strm->itd[k];
			memset(itd, 0, sizeof(*itd));
			itd->buf_ptr[0] = ((uint32_t) pkt_addr & ~0xFFFU)

			| ((uint32_t) ep_num << 8) | dev->dev_addr;
			itd->buf_ptr[1] = (((uint32_t) pkt_addr + 0x1000U) & ~0xFFFU)

			| (is_in ? (1U << 11) : 0U) | strm->mps;
			itd->buf_ptr[2] = 1U;
			itd->xact[0] = ITD_XACT_ACTIVE | ((uint32_t) strm->mps << 16)

			| ITD_XACT_IOC | ((uint32_t) pkt_addr & 0xFFFU);
		}
		else
		{
			ehci_sitd_t *const sitd = &strm->sitd[k];
			memset(sitd, 0, sizeof(*sitd));
			sitd->ep_char = (is_in ? (1U << 31) : 0U)
					| ((uint32_t) (dev->hub_port & 0x7FU) << 24)
					| ((uint32_t) (dev->hub_addr & 0x7FU) << 16)

					| ((uint32_t) ep_num << 8) | dev->dev_addr;

			if (!is_in)
			{
				uint32_t t_count = (strm->mps + 187U) / 188U;
				if (t_count == 0)
					t_count = 1U;
				if (t_count > 6U)
					t_count = 6U;
				sitd->schedule = ((1U << t_count) - 1U);
			}
			else
			{
				sitd->schedule = (0xF0U << 8) | 0x04U;
			}

			sitd->buf_ptr[0] = (uint32_t) pkt_addr;
			sitd->buf_ptr[1] = ehci_calc_sitd_buf1(pkt_addr, strm->mps, is_in);
			sitd->back_link = EHCI_LINK_TERMINATE;
			sitd->state = SITD_IOC | ((uint32_t) strm->mps << 16)
					| SITD_STS_ACTIVE;
		}
	}

	const uint32_t cur_frame = (dev->host->ehci_op->FRINDEX >> 3)
			& (EHCI_FRAME_LIST_SIZE - 1U);
	strm->tail_idx = (uint8_t) ((cur_frame + 1U) % num_pkts);
	strm->active = true;

	ehci_rebuild_periodic_list(priv);
	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
	return true;
}

void usbh_ehci_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr)
{
	if (dev == NULL || dev->host == NULL)
		return;
	ehci_priv_t *const priv = (ehci_priv_t*) dev->host->ehci_priv;

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	for (uint32_t i = 0; i < EHCI_MAX_ISOC_STREAMS; i++)
	{
		ehci_isoc_stream_t *const strm = &priv->isoc[i];
		if (strm->active && strm->dev == dev && strm->ep_addr == ep_addr)
		{
			strm->active = false;
			ehci_rebuild_periodic_list(priv);

			if (strm->buf_vt != NULL && strm->buf_vt->release != NULL)
			{
				for (uint8_t k = 0; k < strm->num_pkts; k++)
				{
					if (strm->pkt_bufs[k] != 0)
					{
						strm->buf_vt->release(strm->pkt_bufs[k]);
						strm->pkt_bufs[k] = 0;
					}
				}
			}
		}
	}
	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
}
static void ehci_process_isoc_rings(usbh_host_t *host, ehci_priv_t *priv)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

	const uint32_t cur_frame = (host->ehci_op->FRINDEX >> 3)
			& (EHCI_FRAME_LIST_SIZE - 1U);

	for (uint32_t i = 0; i < EHCI_MAX_ISOC_STREAMS; i++)
	{
		ehci_isoc_stream_t *const strm = &priv->isoc[i];
		if (!strm->active || strm->buf_vt == NULL)
		{
			continue;
		}

		const buf_vtable_t *const vt = strm->buf_vt;
		const bool is_in = (strm->ep_addr & 0x80U) != 0;
		const uint8_t ep_num = strm->ep_addr & 0x0FU;
		const uint32_t csize = (uint32_t) vt->cachesize();
		const uint32_t min_valid = (uint32_t) vt->datasize();
		const uint8_t hw_slot = (uint8_t) (cur_frame % strm->num_pkts);

		for (uint8_t step = 0; step < strm->num_pkts; step++)
		{
			if (!strm->active || strm->buf_vt != vt)
			{
				break;
			}

			const uint8_t k = strm->tail_idx;

			/* Do not touch the descriptor slot currently being executed by EHCI */
			if (k == hw_slot)
			{
				break;
			}

			const uintptr_t old_addr = strm->pkt_bufs[k];
			uintptr_t next_addr = old_addr;

			if (!strm->is_split)
			{
				ehci_itd_t *const itd = &strm->itd[k];
				ehci_dcache_finish_in(itd, sizeof(*itd));
				const uint32_t xact0 = itd->xact[0];
				if (xact0 & ITD_XACT_ACTIVE)
				{
					break;
				}

				const uint32_t actual = (xact0 >> 16) & 0x0FFFU;
				if (is_in)
				{
					usbh_dev_t *const dev = strm->dev;
					const uint8_t ep_addr = strm->ep_addr;
					const usbh_isoc_cb_t cb = strm->cb;
					void *const ctx = strm->ctx;

					IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);

					if (csize > 0)
						dcache_invalidate(old_addr, csize);
					if (cb != NULL && actual > 0)
					{
						cb(dev, ep_addr, (uint8_t*) old_addr, actual, ctx);
					}

					IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

					if (!strm->active || strm->pkt_bufs[k] != old_addr)
					{
						break;
					}
					if (actual >= min_valid && min_valid > 0)
					{
						const uintptr_t fresh = ehci_isoc_acquire_buf(vt, true);
						if (fresh != 0)
						{
							if (csize > 0)
								dcache_invalidate(old_addr, csize);
							vt->save(old_addr);
							next_addr = fresh;
						}
					}
				}
				else
				{
					vt->release(old_addr);
					next_addr = ehci_isoc_acquire_buf(vt, false);
				}

				strm->pkt_bufs[k] = next_addr;
				itd->buf_ptr[0] = ((uint32_t) next_addr & ~0xFFFU)

						| ((uint32_t) ep_num << 8) | strm->dev->dev_addr;
				itd->buf_ptr[1] = (((uint32_t) next_addr + 0x1000U) & ~0xFFFU)

						| (is_in ? (1U << 11) : 0U) | strm->mps;
				__DMB();
				itd->xact[0] = ITD_XACT_ACTIVE | ((uint32_t) strm->mps << 16)

						| ITD_XACT_IOC | ((uint32_t) next_addr & 0xFFFU);
				ehci_dcache_prep_buf(itd, sizeof(*itd));
			}
			else
			{
				ehci_sitd_t *const sitd = &strm->sitd[k];
				ehci_dcache_finish_in(sitd, sizeof(*sitd));
				const uint32_t st = sitd->state;
				if (st & SITD_STS_ACTIVE)
				{
					break;
				}

				const uint32_t rem = (st >> 16) & 0x03FFU;
				const uint32_t actual =
						(strm->mps >= rem) ? (strm->mps - rem) : 0U;
				if (is_in)
				{
					usbh_dev_t *const dev = strm->dev;
					const uint8_t ep_addr = strm->ep_addr;
					const usbh_isoc_cb_t cb = strm->cb;
					void *const ctx = strm->ctx;

					IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);

					if (csize > 0)
						dcache_invalidate(old_addr, csize);
					if (cb != NULL && actual > 0)
					{
						cb(dev, ep_addr, (uint8_t*) old_addr, actual, ctx);
					}

					IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);

					if (!strm->active || strm->pkt_bufs[k] != old_addr)
					{
						break;
					}
					if (actual >= min_valid && min_valid > 0)
					{
						const uintptr_t fresh = ehci_isoc_acquire_buf(vt, true);
						if (fresh != 0)
						{
							if (csize > 0)
								dcache_invalidate(old_addr, csize);
							vt->save(old_addr);
							next_addr = fresh;
						}
					}
				}
				else
				{
					vt->release(old_addr);
					next_addr = ehci_isoc_acquire_buf(vt, false);
				}

				strm->pkt_bufs[k] = next_addr;
				sitd->buf_ptr[0] = (uint32_t) next_addr;
				sitd->buf_ptr[1] = ehci_calc_sitd_buf1(next_addr, strm->mps,
						is_in);
				__DMB();
				sitd->state = SITD_IOC | ((uint32_t) strm->mps << 16)
						| SITD_STS_ACTIVE;
				ehci_dcache_prep_buf(sitd, sizeof(*sitd));
			}
			strm->tail_idx = (uint8_t) ((k + 1U) % strm->num_pkts);
		}
	}

	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);
}

void usbh_ehci_poll(usbh_host_t *host)
{
	usbh_ehci_op_regs_t *const op = host->ehci_op;
	ehci_priv_t *const priv = (ehci_priv_t*) host->ehci_priv;
	if (priv == NULL)
	{
		return;
	}

	bool need_reap = false;
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(&g_ehci_lock, &oldIrql, USBSYS_IRQL);
	if (priv->iaa_pending && ((op->USBCMD & EHCI_CMD_IAAD) == 0U))
	{
		if (op->USBSTS & EHCI_STS_IAA)
		{
			op->USBSTS = EHCI_STS_IAA;
		}
		need_reap = true;
	}
	IRQLSPIN_UNLOCK(&g_ehci_lock, oldIrql);

	if (need_reap)
	{
		ehci_reap_retired_qhs(host, priv);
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
	if (sts & EHCI_STS_IAA)
	{
		ehci_reap_retired_qhs(host, priv);
	}
	if (sts & (EHCI_STS_USBINT | EHCI_STS_USBERRINT))
	{
		ehci_process_completed_qhs(host, priv);
		ehci_process_isoc_rings(host, priv);
	}
}

#endif
