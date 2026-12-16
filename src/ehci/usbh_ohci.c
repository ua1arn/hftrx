/*
 * usbh_ohci.c
 * Companion OHCI Host Controller Driver for Allwinner T507-H
 * Full 64-byte D-Cache line coherency (Cortex-A53) & explicit registers.
 */

#include "hardware.h"
#include "buffers.h"
#include "clocks.h"
#include "usbh_hcd_priv.h"
#include "formats.h"
#include <string.h>

/* OHCI HcControl bits */
#define OHCI_CTRL_CBSR_1_4      (3U << 0)
#define OHCI_CTRL_PLE           (1U << 2)   /* Periodic List Enable */
#define OHCI_CTRL_IE            (1U << 3)   /* Isochronous Enable */
#define OHCI_CTRL_CLE           (1U << 4)   /* Control List Enable */
#define OHCI_CTRL_BLE           (1U << 5)   /* Bulk List Enable */
#define OHCI_CTRL_HCFS_MASK     (3U << 6)
#define OHCI_CTRL_HCFS_RESET    (0U << 6)
#define OHCI_CTRL_HCFS_OPER     (2U << 6)

/* OHCI HcCommandStatus bits */
#define OHCI_CMD_HCR            (1U << 0)   /* Host Controller Reset */
#define OHCI_CMD_CLF            (1U << 1)   /* Control List Filled */
#define OHCI_CMD_BLF            (1U << 2)   /* Bulk List Filled */

/* OHCI HcInterruptStatus / Enable bits */
#define OHCI_INTR_WDH           (1U << 1)   /* Writeback Done Head */
#define OHCI_INTR_SF            (1U << 2)   /* Start of Frame */
#define OHCI_INTR_RD            (1U << 3)   /* Resume Detected */
#define OHCI_INTR_UE            (1U << 4)   /* Unrecoverable Error */
#define OHCI_INTR_RHSC          (1U << 6)   /* Root Hub Status Change */
#define OHCI_INTR_MIE           (1U << 31)  /* Master Interrupt Enable */

/* OHCI HcRhPortStatus bits */
#define OHCI_RH_PORT_CCS        (1U << 0)   /* Current Connect Status */
#define OHCI_RH_PORT_PES        (1U << 1)   /* Port Enable Status */
#define OHCI_RH_PORT_PRS        (1U << 4)   /* Port Reset Status (Set Port Reset) */
#define OHCI_RH_PORT_PPS        (1U << 8)   /* Port Power Status */
#define OHCI_RH_PORT_LSDA       (1U << 9)   /* Low Speed Device Attached */
#define OHCI_RH_PORT_CSC        (1U << 16)  /* Connect Status Change */
#define OHCI_RH_PORT_PESC       (1U << 17)  /* Port Enable Status Change */
#define OHCI_RH_PORT_PRSC       (1U << 20)  /* Port Reset Status Change */

/* OHCI ED Control bits */
#define OHCI_ED_DIR_FROM_TD     (0U << 11)
#define OHCI_ED_DIR_OUT         (1U << 11)
#define OHCI_ED_DIR_IN          (2U << 11)
#define OHCI_ED_SPEED_LS        (1U << 13)
#define OHCI_ED_SKIP            (1U << 14)
#define OHCI_ED_FORMAT_ISOC     (1U << 15)

/* OHCI General TD Control bits */
#define OHCI_TD_R               (1U << 18)  /* Buffer Rounding */
#define OHCI_TD_DP_SETUP        (0U << 19)
#define OHCI_TD_DP_OUT          (1U << 19)
#define OHCI_TD_DP_IN           (2U << 19)
#define OHCI_TD_TOGGLE_DATA0    (2U << 24)
#define OHCI_TD_TOGGLE_DATA1    (3U << 24)
#define OHCI_TD_CC_MASK         (0xFU << 28)
#define OHCI_TD_CC_NOT_ACCESSED (0xFU << 28)

#define OHCI_MAX_EDS            32U
#define OHCI_MAX_TDS            64U
#define OHCI_MAX_ISOC_STREAMS   2U
#define OHCI_MAX_ISOC_TDS       16U

typedef enum {
    OHCI_QUEUE_CTRL = 0,
    OHCI_QUEUE_BULK = 1,
    OHCI_QUEUE_INTR = 2
} ohci_queue_t;

/* Common software metadata placed at fixed offset DCACHEROWSIZE in both TD and ITD */
typedef struct {
    bool    in_use;
    bool    is_isoc;
    bool    is_last;
    uint8_t pkt_idx;
    void   *owner;
} ohci_desc_meta_t;

/* OHCI Host Controller Communications Area (256 bytes, 256-byte aligned) */
typedef struct __attribute__((aligned(256))) {
    volatile uint32_t intr_table[32];
    volatile uint16_t frame_no;
    volatile uint16_t pad1;
    volatile uint32_t done_head;
    uint8_t           reserved[120];
} ohci_hcca_t;

/* OHCI General Transfer Descriptor (HW in first 64B line, meta at DCACHEROWSIZE) */
typedef struct __ALIGNED(DCACHEROWSIZE) {
    volatile uint32_t ctrl;
    volatile uint32_t cbp;
    volatile uint32_t next_td;
    volatile uint32_t be;
    ohci_desc_meta_t  meta __ALIGNED(DCACHEROWSIZE);
} ohci_td_t;

/* OHCI Isochronous Transfer Descriptor (HW in first 64B line, meta at DCACHEROWSIZE) */
typedef struct __ALIGNED(DCACHEROWSIZE) {
    volatile uint32_t ctrl;
    volatile uint32_t bp0;
    volatile uint32_t next_td;
    volatile uint32_t be;
    volatile uint16_t offset_psw[8];
    ohci_desc_meta_t  meta __ALIGNED(DCACHEROWSIZE);
} ohci_itd_t;

/* OHCI Endpoint Descriptor (hardware part in first 64B line, metadata in second) */
typedef struct __ALIGNED(DCACHEROWSIZE) {
    volatile uint32_t ctrl;
    volatile uint32_t tail_p;
    volatile uint32_t head_p;
    volatile uint32_t next_ed;
    /* Driver metadata (second 64-byte cache line) */
    bool              in_use __ALIGNED(DCACHEROWSIZE);
    bool              is_in;
    usbh_dev_t       *dev;
    uint8_t           ep_addr;
    void             *data_buf;
    uint32_t          total_len;
    ohci_td_t        *first_td;
    ohci_td_t        *dummy_td;
    usbh_xfer_cb_t    cb;
    void             *ctx;
} ohci_ed_t;

typedef struct {
    bool                active;
    usbh_dev_t         *dev;
    uint8_t             ep_addr;
    uint16_t            mps;
    uint8_t             num_pkts;
    uint8_t             tail_idx;
    const buf_vtable_t *buf_vt;
    uintptr_t           pkt_bufs[OHCI_MAX_ISOC_TDS];
    usbh_isoc_cb_t      cb;
    void               *ctx;
    ohci_ed_t           ed;
    ohci_itd_t          itd[OHCI_MAX_ISOC_TDS];
    ohci_itd_t          dummy_itd;
} ohci_isoc_stream_t;

typedef struct {
    ohci_hcca_t        hcca;
    ohci_ed_t          intr_dummy_ed;
    ohci_ed_t          eds[OHCI_MAX_EDS];
    ohci_td_t          tds[OHCI_MAX_TDS];
    ohci_isoc_stream_t isoc[OHCI_MAX_ISOC_STREAMS];
    bool               port_reset_pending;
    hwtimcountfast_t   reset_start_ts;
} ohci_priv_t;

static ohci_priv_t g_ohci_priv_pool[4];

static void ohci_dcache_align_range(const void *buf, uint32_t len, uintptr_t *aligned_start, uint32_t *aligned_len)
{
    const uintptr_t row   = (uintptr_t)DCACHEROWSIZE;
    const uintptr_t start = (uintptr_t)buf & ~(row - 1U);
    const uintptr_t end   = ((uintptr_t)buf + (uintptr_t)len + (row - 1U)) & ~(row - 1U);
    *aligned_start = start;
    *aligned_len   = (uint32_t)(end - start);
}

static void ohci_dcache_prep_buf(const void *buf, uint32_t len)
{
    if (buf == NULL || len == 0U)
    {
        return;
    }
    uintptr_t aligned_start = 0U;
    uint32_t  aligned_len   = 0U;
    ohci_dcache_align_range(buf, len, &aligned_start, &aligned_len);
    dcache_clean_invalidate(aligned_start, aligned_len);
}

static void ohci_dcache_finish_in(const void *buf, uint32_t len)
{
    if (buf == NULL || len == 0U)
    {
        return;
    }
    uintptr_t aligned_start = 0U;
    uint32_t  aligned_len   = 0U;
    ohci_dcache_align_range(buf, len, &aligned_start, &aligned_len);
    dcache_invalidate(aligned_start, aligned_len);
}

void usbh_ohci_init(usbh_host_t *host)
{
    USB_OHCI_Capability_TypeDef * const regs = host->ohci_regs;
    if (regs == NULL)
    {
        return;
    }

    ohci_priv_t * const priv = &g_ohci_priv_pool[host->port_idx & 3U];
    memset(priv, 0, sizeof(*priv));
    host->ohci_priv = priv;

    /* 1. Reset OHCI controller */
    regs->O_HcCommandStatus = OHCI_CMD_HCR;
    const hwtimcountfast_t t0 = timestamp_get_delta(0);
    const hwtimcountfast_t dt = timestamp_get_ms(10);
    while (regs->O_HcCommandStatus & OHCI_CMD_HCR)
    {
        if (timestamp_get_delta(t0) >= dt) break;
    }

    /* 2. Setup HCCA and periodic dummy ED */
    priv->intr_dummy_ed.ctrl = OHCI_ED_SKIP;
    dcache_clean_invalidate((uintptr_t)&priv->intr_dummy_ed, DCACHEROWSIZE);

    for (uint32_t i = 0; i < 32U; i++)
    {
        priv->hcca.intr_table[i] = (uint32_t)(uintptr_t)&priv->intr_dummy_ed;
    }
    dcache_clean_invalidate((uintptr_t)&priv->hcca, sizeof(priv->hcca));

    /* 3. Configure frame interval (12000 bit times = 1 ms) and transition to Operational */
    regs->O_HcHCCA            = (uint32_t)(uintptr_t)&priv->hcca;
    regs->O_HcControlHeadED   = 0;
    regs->O_HcBulkHeadED      = 0;
    regs->O_HcFmInterval      = (0x2778U << 16) | 0x2EDFU;
    regs->O_HcPerioddicStart  = 0x2A2FU;
    regs->O_HcInterruptStatus = 0xFFFFFFFFU;
    regs->O_HcInterruptEnable = OHCI_INTR_MIE | OHCI_INTR_WDH | OHCI_INTR_RHSC | OHCI_INTR_UE;
    regs->O_HcControl         = OHCI_CTRL_HCFS_OPER | OHCI_CTRL_CBSR_1_4
                              | OHCI_CTRL_PLE | OHCI_CTRL_IE | OHCI_CTRL_CLE | OHCI_CTRL_BLE;
    regs->O_HcRhPortStatus[0] = OHCI_RH_PORT_PPS;
}

static ohci_ed_t *ohci_alloc_ed(ohci_priv_t *priv)
{
    for (uint32_t i = 0; i < OHCI_MAX_EDS; i++)
    {
        if (!priv->eds[i].in_use)
        {
            memset(&priv->eds[i], 0, sizeof(ohci_ed_t));
            priv->eds[i].in_use = true;
            return &priv->eds[i];
        }
    }
    return NULL;
}

static void ohci_free_ed(ohci_ed_t *ed)
{
    if (ed != NULL)
    {
        ed->in_use = false;
    }
}

static ohci_td_t *ohci_alloc_td(ohci_priv_t *priv)
{
    for (uint32_t i = 0; i < OHCI_MAX_TDS; i++)
    {
        if (!priv->tds[i].meta.in_use)
        {
            memset(&priv->tds[i], 0, sizeof(ohci_td_t));
            priv->tds[i].meta.in_use = true;
            return &priv->tds[i];
        }
    }
    return NULL;
}

static void ohci_free_td_chain(ohci_td_t *first)
{
    ohci_td_t *cur = first;
    while (cur != NULL)
    {
        const uint32_t next_link = cur->next_td;
        cur->meta.in_use = false;
        if (next_link == 0)
        {
            break;
        }
        cur = (ohci_td_t *)(uintptr_t)next_link;
    }
}

static void ohci_setup_td(ohci_td_t *td, uint32_t ctrl, void *buf, uint32_t len, ohci_td_t *next, ohci_ed_t *owner, bool is_last)
{
    td->ctrl         = ctrl | OHCI_TD_CC_NOT_ACCESSED;
    td->next_td      = (uint32_t)(uintptr_t)next;
    td->meta.is_isoc = false;
    td->meta.is_last = is_last;
    td->meta.pkt_idx = 0U;
    td->meta.owner   = owner;

    if (buf != NULL && len > 0)
    {
        td->cbp = (uint32_t)(uintptr_t)buf;
        td->be  = (uint32_t)((uintptr_t)buf + len - 1U);
    }
    else
    {
        td->cbp = 0;
        td->be  = 0;
    }
    /* Clean & invalidate only the 64-byte hardware cache line */
    dcache_clean_invalidate((uintptr_t)td, DCACHEROWSIZE);
}

static void ohci_submit_ed(USB_OHCI_Capability_TypeDef *regs,
                           ohci_priv_t *priv,
                           ohci_queue_t queue,
                           ohci_ed_t *ed,
                           usbh_dev_t *dev,
                           uint8_t ep_addr,
                           uint16_t mps,
                           bool is_in,
                           void *data,
                           uint32_t total_len,
                           ohci_td_t *first_td,
                           ohci_td_t *dummy_td,
                           usbh_xfer_cb_t cb,
                           void *ctx)
{
    const uint8_t  ep_num = ep_addr & 0x0FU;
    const uint32_t ls_bit = (dev->speed == USBH_SPEED_LOW) ? OHCI_ED_SPEED_LS : 0U;

    ed->ctrl      = (uint32_t)dev->dev_addr
                  | ((uint32_t)ep_num << 7)
                  | OHCI_ED_DIR_FROM_TD
                  | ls_bit
                  | ((uint32_t)(mps & 0x07FFU) << 16);
    ed->head_p    = (uint32_t)(uintptr_t)first_td;
    ed->tail_p    = (uint32_t)(uintptr_t)dummy_td;
    ed->is_in     = is_in;
    ed->dev       = dev;
    ed->ep_addr   = ep_addr;
    ed->data_buf  = data;
    ed->total_len = total_len;
    ed->first_td  = first_td;
    ed->dummy_td  = dummy_td;
    ed->cb        = cb;
    ed->ctx       = ctx;

    if (queue == OHCI_QUEUE_CTRL)
    {
        ed->next_ed = regs->O_HcControlHeadED;
        dcache_clean_invalidate((uintptr_t)ed, DCACHEROWSIZE);
        regs->O_HcControlHeadED = (uint32_t)(uintptr_t)ed;
        regs->O_HcCommandStatus = OHCI_CMD_CLF;
    }
    else if (queue == OHCI_QUEUE_BULK)
    {
        ed->next_ed = regs->O_HcBulkHeadED;
        dcache_clean_invalidate((uintptr_t)ed, DCACHEROWSIZE);
        regs->O_HcBulkHeadED    = (uint32_t)(uintptr_t)ed;
        regs->O_HcCommandStatus = OHCI_CMD_BLF;
    }
    else
    {
        ed->next_ed = priv->intr_dummy_ed.next_ed;
        dcache_clean_invalidate((uintptr_t)ed, DCACHEROWSIZE);
        priv->intr_dummy_ed.next_ed = (uint32_t)(uintptr_t)ed;
        dcache_clean_invalidate((uintptr_t)&priv->intr_dummy_ed, DCACHEROWSIZE);
    }
}

bool usbh_ohci_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx)
{
    USB_OHCI_Capability_TypeDef * const regs = dev->host->ohci_regs;
    ohci_priv_t                 * const priv = (ohci_priv_t *)dev->host->ohci_priv;

    ohci_ed_t * const ed        = ohci_alloc_ed(priv);
    ohci_td_t * const setup_td  = ohci_alloc_td(priv);
    ohci_td_t * const status_td = ohci_alloc_td(priv);
    ohci_td_t * const dummy_td  = ohci_alloc_td(priv);
    ohci_td_t * const data_td   = (len > 0) ? ohci_alloc_td(priv) : NULL;

    if (ed == NULL || setup_td == NULL || status_td == NULL || dummy_td == NULL || (len > 0 && data_td == NULL))
    {
        if (setup_td != NULL)  setup_td->meta.in_use  = false;
        if (data_td != NULL)   data_td->meta.in_use   = false;
        if (status_td != NULL) status_td->meta.in_use = false;
        if (dummy_td != NULL)  dummy_td->meta.in_use  = false;
        ohci_free_ed(ed);
        return false;
    }

    const bool is_in = (setup->bmRequestType & 0x80U) != 0;

    ohci_dcache_prep_buf(setup, 8U);
    if (data_td != NULL)
    {
        ohci_setup_td(setup_td, OHCI_TD_DP_SETUP | OHCI_TD_TOGGLE_DATA0, (void *)setup, 8U, data_td, ed, false);
        ohci_setup_td(data_td, (is_in ? OHCI_TD_DP_IN : OHCI_TD_DP_OUT) | OHCI_TD_R | OHCI_TD_TOGGLE_DATA1,
                      data, len, status_td, ed, false);
        ohci_dcache_prep_buf(data, len);
    }
    else
    {
        ohci_setup_td(setup_td, OHCI_TD_DP_SETUP | OHCI_TD_TOGGLE_DATA0, (void *)setup, 8U, status_td, ed, false);
    }

    ohci_setup_td(status_td, (is_in ? OHCI_TD_DP_OUT : OHCI_TD_DP_IN) | OHCI_TD_TOGGLE_DATA1,
                  NULL, 0, dummy_td, ed, true);
    ohci_setup_td(dummy_td, 0, NULL, 0, NULL, ed, false);

    ohci_submit_ed(regs, priv, OHCI_QUEUE_CTRL, ed, dev, 0U, dev->ep0_mps,
                   is_in, data, len, setup_td, dummy_td, cb, ctx);
    return true;
}

static bool ohci_queue_single_td_xfer(usbh_dev_t *dev,
                                      ohci_queue_t queue,
                                      uint8_t ep_addr,
                                      uint16_t mps,
                                      void *data,
                                      uint32_t len,
                                      usbh_xfer_cb_t cb,
                                      void *ctx)
{
    USB_OHCI_Capability_TypeDef * const regs = dev->host->ohci_regs;
    ohci_priv_t                 * const priv = (ohci_priv_t *)dev->host->ohci_priv;

    ohci_ed_t * const ed       = ohci_alloc_ed(priv);
    ohci_td_t * const td       = ohci_alloc_td(priv);
    ohci_td_t * const dummy_td = ohci_alloc_td(priv);
    if (ed == NULL || td == NULL || dummy_td == NULL)
    {
        if (td != NULL)       td->meta.in_use       = false;
        if (dummy_td != NULL) dummy_td->meta.in_use = false;
        ohci_free_ed(ed);
        return false;
    }

    const uint8_t  ep_num  = ep_addr & 0x0FU;
    const bool     is_in   = (ep_addr & 0x80U) != 0;
    const uint8_t  tog_bit = is_in ? 2U : 1U;
    const uint32_t toggle  = (dev->ep_toggle[ep_num] & tog_bit) ? OHCI_TD_TOGGLE_DATA1 : OHCI_TD_TOGGLE_DATA0;

    ohci_dcache_prep_buf(data, len);
    ohci_setup_td(td, (is_in ? OHCI_TD_DP_IN : OHCI_TD_DP_OUT) | OHCI_TD_R | toggle,
                  data, len, dummy_td, ed, true);
    ohci_setup_td(dummy_td, 0, NULL, 0, NULL, ed, false);

    ohci_submit_ed(regs, priv, queue, ed, dev, ep_addr, mps,
                   is_in, data, len, td, dummy_td, cb, ctx);
    return true;
}

bool usbh_ohci_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data, uint32_t len, usbh_xfer_cb_t cb, void *ctx)
{
    return ohci_queue_single_td_xfer(dev, OHCI_QUEUE_BULK, ep_addr, 64U, data, len, cb, ctx);
}

bool usbh_ohci_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx)
{
    (void)interval;
    return ohci_queue_single_td_xfer(dev, OHCI_QUEUE_INTR, ep_addr, mps, data, len, cb, ctx);
}

static void ohci_unlink_ed(USB_OHCI_Capability_TypeDef *regs, ohci_priv_t *priv, ohci_ed_t *target)
{
    const uint32_t target_addr = (uint32_t)(uintptr_t)target;
    volatile uint32_t *list_heads[3] = {
        &regs->O_HcControlHeadED,
        &regs->O_HcBulkHeadED,
        &priv->intr_dummy_ed.next_ed
    };

    for (uint32_t h = 0; h < 3U; h++)
    {
        if (h == 2U)
        {
            dcache_invalidate((uintptr_t)&priv->intr_dummy_ed, DCACHEROWSIZE);
        }
        if (*list_heads[h] == target_addr)
        {
            *list_heads[h] = target->next_ed;
            if (h == 2U)
            {
                dcache_clean_invalidate((uintptr_t)&priv->intr_dummy_ed, DCACHEROWSIZE);
            }
            return;
        }
        uint32_t cur_addr = *list_heads[h];
        while (cur_addr != 0)
        {
            ohci_ed_t * const cur = (ohci_ed_t *)(uintptr_t)cur_addr;
            dcache_invalidate((uintptr_t)cur, DCACHEROWSIZE);
            if (cur->next_ed == target_addr)
            {
                cur->next_ed = target->next_ed;
                dcache_clean_invalidate((uintptr_t)cur, DCACHEROWSIZE);
                return;
            }
            cur_addr = cur->next_ed;
        }
    }
}

static uintptr_t ohci_isoc_acquire_buf(const buf_vtable_t *vt, bool is_in)
{
    const uint32_t csize = (vt->cachesize != NULL) ? (uint32_t)vt->cachesize() : 0U;
    const uint32_t dsize = (vt->datasize != NULL)  ? (uint32_t)vt->datasize()  : 0U;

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
        uintptr_t addr = (vt->getfilled != NULL) ? vt->getfilled() : 0;
        if (addr == 0)
        {
            addr = vt->allocate();
            if (addr != 0 && dsize > 0)
            {
                memset((void *)addr, 0, dsize);
            }
        }
        if (addr != 0 && csize > 0)
        {
            dcache_clean(addr, csize);
        }
        return addr;
    }
}

void usbh_ohci_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr)
{
    if (dev == NULL || dev->host == NULL) return;
    ohci_priv_t * const priv = (ohci_priv_t *)dev->host->ohci_priv;

    for (uint32_t i = 0; i < OHCI_MAX_ISOC_STREAMS; i++)
    {
        ohci_isoc_stream_t * const strm = &priv->isoc[i];
        if (strm->active && strm->dev == dev && strm->ep_addr == ep_addr)
        {
            strm->ed.ctrl |= OHCI_ED_SKIP;
            dcache_clean_invalidate((uintptr_t)&strm->ed, DCACHEROWSIZE);
            strm->active = false;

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
}

bool usbh_ohci_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval,
                          uint8_t num_pkts, const buf_vtable_t *buf_vt,
                          usbh_isoc_cb_t cb, void *ctx)
{
    (void)interval;
    if (dev == NULL || buf_vt == NULL || num_pkts == 0 || num_pkts > OHCI_MAX_ISOC_TDS)
    {
        return false;
    }

    ohci_priv_t * const priv = (ohci_priv_t *)dev->host->ohci_priv;
    ohci_isoc_stream_t *strm = NULL;
    for (uint32_t i = 0; i < OHCI_MAX_ISOC_STREAMS; i++)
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
    strm->active   = true;
    strm->dev      = dev;
    strm->ep_addr  = ep_addr;
    strm->mps      = mps & 0x07FFU;
    strm->num_pkts = num_pkts;
    strm->tail_idx = 0;
    strm->buf_vt   = buf_vt;
    strm->cb       = cb;
    strm->ctx      = ctx;

    const uint8_t  ep_num   = ep_addr & 0x0FU;
    const bool     is_in    = (ep_addr & 0x80U) != 0;
    const uint16_t start_fn = (uint16_t)(priv->hcca.frame_no + 2U);

    for (uint8_t k = 0; k < num_pkts; k++)
    {
        const uintptr_t pkt_addr = ohci_isoc_acquire_buf(buf_vt, is_in);
        if (pkt_addr == 0)
        {
            for (uint8_t j = 0; j < k; j++)
            {
                if (strm->pkt_bufs[j] != 0 && buf_vt->release != NULL)
                {
                    buf_vt->release(strm->pkt_bufs[j]);
                }
            }
            strm->active = false;
            return false;
        }
        strm->pkt_bufs[k] = pkt_addr;

        ohci_itd_t * const itd      = &strm->itd[k];
        ohci_itd_t * const next_itd = (k + 1U < num_pkts) ? &strm->itd[k + 1U] : &strm->dummy_itd;

        itd->ctrl          = (uint32_t)((uint16_t)(start_fn + k)) | OHCI_TD_CC_NOT_ACCESSED;
        itd->bp0           = (uint32_t)(pkt_addr & ~0xFFFU);
        itd->next_td       = (uint32_t)(uintptr_t)next_itd;
        itd->be            = (uint32_t)(pkt_addr + strm->mps - 1U);
        itd->offset_psw[0] = (uint16_t)((0xFU << 12) | (pkt_addr & 0xFFFU));
        itd->meta.in_use   = true;
        itd->meta.is_isoc  = true;
        itd->meta.is_last  = false;
        itd->meta.pkt_idx  = k;
        itd->meta.owner    = strm;
        dcache_clean_invalidate((uintptr_t)itd, DCACHEROWSIZE);
    }

    strm->dummy_itd.ctrl = OHCI_TD_CC_NOT_ACCESSED;
    dcache_clean_invalidate((uintptr_t)&strm->dummy_itd, DCACHEROWSIZE);

    strm->ed.ctrl    = (uint32_t)dev->dev_addr | ((uint32_t)ep_num << 7)
                     | (is_in ? OHCI_ED_DIR_IN : OHCI_ED_DIR_OUT)
                     | OHCI_ED_FORMAT_ISOC | ((uint32_t)strm->mps << 16);
    strm->ed.head_p  = (uint32_t)(uintptr_t)&strm->itd[0];
    strm->ed.tail_p  = (uint32_t)(uintptr_t)&strm->dummy_itd;
    strm->ed.next_ed = priv->intr_dummy_ed.next_ed;
    dcache_clean_invalidate((uintptr_t)&strm->ed, DCACHEROWSIZE);

    priv->intr_dummy_ed.next_ed = (uint32_t)(uintptr_t)&strm->ed;
    dcache_clean_invalidate((uintptr_t)&priv->intr_dummy_ed, DCACHEROWSIZE);
    return true;
}

static void ohci_rearm_isoc_td(ohci_priv_t *priv, ohci_isoc_stream_t *strm, ohci_itd_t *itd)
{
    if (strm == NULL || !strm->active || itd == NULL || strm->buf_vt == NULL)
    {
        return;
    }

    const buf_vtable_t * const vt = strm->buf_vt;
    const uint8_t   k         = itd->meta.pkt_idx;
    const uintptr_t old_addr  = strm->pkt_bufs[k];
    uintptr_t       next_addr = old_addr;
    const bool      is_in     = (strm->ep_addr & 0x80U) != 0;
    const uint32_t  csize     = (vt->cachesize != NULL) ? (uint32_t)vt->cachesize() : 0U;
    const uint32_t  min_valid = (vt->datasize != NULL)  ? (uint32_t)vt->datasize()  : 0U;

    /* Extract actual transferred length from PSW[0] (bits 10:0) */
    const uint16_t psw0   = itd->offset_psw[0];
    const uint32_t actual = is_in ? (uint32_t)(psw0 & 0x07FFU) : strm->mps;

    if (is_in)
    {
        if (csize > 0)
        {
            dcache_invalidate(old_addr, csize);
        }
        if (strm->cb != NULL && actual > 0)
        {
            strm->cb(strm->dev, strm->ep_addr, (uint8_t *)old_addr, actual, strm->ctx);
        }
        if (actual >= min_valid && min_valid > 0)
        {
            const uintptr_t fresh = ohci_isoc_acquire_buf(vt, true);
            if (fresh != 0)
            {
                vt->save(old_addr);
                next_addr = fresh;
            }
        }
    }
    else
    {
        vt->release(old_addr);
        next_addr = ohci_isoc_acquire_buf(vt, false);
    }

    strm->pkt_bufs[k] = next_addr;

    /* Re-arm ITD for future frame and append before dummy_itd */
    const uint16_t next_fn = (uint16_t)(priv->hcca.frame_no + strm->num_pkts);
    itd->ctrl          = (uint32_t)next_fn | OHCI_TD_CC_NOT_ACCESSED;
    itd->bp0           = (uint32_t)(next_addr & ~0xFFFU);
    itd->next_td       = (uint32_t)(uintptr_t)&strm->dummy_itd;
    itd->be            = (uint32_t)(next_addr + strm->mps - 1U);
    itd->offset_psw[0] = (uint16_t)((0xFU << 12) | (next_addr & 0xFFFU));
    dcache_clean_invalidate((uintptr_t)itd, DCACHEROWSIZE);

    /* Link previous tail ITD to this re-armed ITD */
    const uint8_t prev_k = (uint8_t)((k + strm->num_pkts - 1U) % strm->num_pkts);
    strm->itd[prev_k].next_td = (uint32_t)(uintptr_t)itd;
    dcache_clean_invalidate((uintptr_t)&strm->itd[prev_k], DCACHEROWSIZE);
}

static void ohci_process_done_queue(USB_OHCI_Capability_TypeDef *regs, ohci_priv_t *priv)
{
    dcache_invalidate((uintptr_t)&priv->hcca, sizeof(priv->hcca));
    uint32_t done_head = priv->hcca.done_head & ~0x0FU;
    priv->hcca.done_head = 0;
    dcache_clean_invalidate((uintptr_t)&priv->hcca, sizeof(priv->hcca));

    while (done_head != 0)
    {
        const uintptr_t desc_addr = (uintptr_t)done_head;
        dcache_invalidate(desc_addr, DCACHEROWSIZE);

        const ohci_desc_meta_t * const meta = (const ohci_desc_meta_t *)(desc_addr + DCACHEROWSIZE);
        const uint32_t next_done = ((const ohci_td_t *)desc_addr)->next_td & ~0x0FU;

        if (meta->in_use && meta->is_isoc)
        {
            ohci_rearm_isoc_td(priv, (ohci_isoc_stream_t *)meta->owner, (ohci_itd_t *)desc_addr);
            done_head = next_done;
            continue;
        }

        if (meta->in_use && meta->is_last && meta->owner != NULL)
        {
            ohci_td_t * const td = (ohci_td_t *)desc_addr;
            ohci_ed_t * const ed = (ohci_ed_t *)meta->owner;
            ohci_unlink_ed(regs, priv, ed);

            const uint8_t cc = (uint8_t)((td->ctrl >> 28) & 0x0FU);
            const usbh_xfer_status_t st = (cc == 0U) ? USBH_XFER_OK : ((cc == 4U) ? USBH_XFER_STALL : USBH_XFER_ERR);

            uint32_t actual = ed->total_len;
            if (td->cbp != 0 && td->be >= td->cbp)
            {
                const uint32_t rem = (td->be - td->cbp) + 1U;
                actual = (ed->total_len >= rem) ? (ed->total_len - rem) : 0U;
            }

            if (ed->ep_addr != 0 && st == USBH_XFER_OK)
            {
                const uint8_t ep_num  = ed->ep_addr & 0x0FU;
                const uint8_t tog_bit = (ed->ep_addr & 0x80U) ? 2U : 1U;
                dcache_invalidate((uintptr_t)ed, DCACHEROWSIZE);
                if (ed->head_p & 0x02U)
                {
                    ed->dev->ep_toggle[ep_num] |= tog_bit;
                }
                else
                {
                    ed->dev->ep_toggle[ep_num] &= ~tog_bit;
                }
            }

            usbh_dev_t * const   dev       = ed->dev;
            const uint8_t        ep_addr   = ed->ep_addr;
            const bool           is_in     = ed->is_in;
            void * const         data_buf  = ed->data_buf;
            const uint32_t       total_len = ed->total_len;
            const usbh_xfer_cb_t cb        = ed->cb;
            void * const         ctx       = ed->ctx;

            ohci_free_td_chain(ed->first_td);
            ohci_free_ed(ed);

            if (is_in)
            {
                ohci_dcache_finish_in(data_buf, total_len);
            }

            if (cb != NULL)
            {
                cb(dev, ep_addr, st, actual, ctx);
            }
        }

        done_head = next_done;
    }
}

void usbh_ohci_poll(usbh_host_t *host)
{
    USB_OHCI_Capability_TypeDef * const regs = host->ohci_regs;
    ohci_priv_t                 * const priv = (ohci_priv_t *)host->ohci_priv;
    if (regs == NULL || priv == NULL || !priv->port_reset_pending)
    {
        return;
    }

    if (timestamp_get_delta(priv->reset_start_ts) < timestamp_get_ms(50))
    {
        return;
    }

    priv->port_reset_pending = false;
    regs->O_HcRhPortStatus[0] = OHCI_RH_PORT_PRSC;

    /* USB 2.0 Reset Recovery Time (tRSTRCY >= 10 ms) */
    local_delay_ms(20);

    const uint32_t psts = regs->O_HcRhPortStatus[0];
    if (psts & OHCI_RH_PORT_CCS)
    {
        const usbh_speed_t spd = (psts & OHCI_RH_PORT_LSDA) ? USBH_SPEED_LOW : USBH_SPEED_FULL;
        usbh_hcd_on_root_connect(host, USBH_HCD_OHCI, spd);
    }
}

void usbh_ohci_irq(usbh_host_t *host)
{
    USB_OHCI_Capability_TypeDef * const regs = host->ohci_regs;
    ohci_priv_t                 * const priv = (ohci_priv_t *)host->ohci_priv;
    if (regs == NULL || priv == NULL)
    {
        return;
    }

    const uint32_t ints = regs->O_HcInterruptStatus & regs->O_HcInterruptEnable;
    if (ints == 0)
    {
        return;
    }
    regs->O_HcInterruptStatus = ints;

    if (ints & OHCI_INTR_RHSC)
    {
        const uint32_t psts = regs->O_HcRhPortStatus[0];
        if (psts & (OHCI_RH_PORT_CSC | OHCI_RH_PORT_PESC | OHCI_RH_PORT_PRSC))
        {
            regs->O_HcRhPortStatus[0] = psts & (OHCI_RH_PORT_CSC | OHCI_RH_PORT_PESC | OHCI_RH_PORT_PRSC);
        }

        if (host->root_owner == USBH_HCD_OHCI)
        {
            if (psts & OHCI_RH_PORT_CCS)
            {
                if (!host->root_connected && !priv->port_reset_pending)
                {
                    regs->O_HcRhPortStatus[0] = OHCI_RH_PORT_PRS;
                    priv->port_reset_pending = true;
                    priv->reset_start_ts     = timestamp_get_delta(0);
                }
            }
            else
            {
                priv->port_reset_pending = false;
                usbh_hcd_on_root_disconnect(host, USBH_HCD_OHCI);
            }
        }
    }

    if (ints & OHCI_INTR_WDH)
    {
        ohci_process_done_queue(regs, priv);
    }
}
