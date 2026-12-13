/*
 * usbh_bt.c
 * USB Bluetooth HCI + ACL + SCO Host Implementation
 */

#include "hardware.h"
#include "buffers.h"
#include "usbh_bt.h"
#include "formats.h"
#include <string.h>

/* Bluetooth USB Class Codes (Wireless Controller / RF / Bluetooth) */
#define USB_CLASS_WIRELESS          0xE0U
#define USB_SUBCLASS_RF             0x01U
#define USB_PROTO_BLUETOOTH         0x01U

#define HCI_SCO_HDR_SIZE            3U
#define HCI_SCO_8K_PAYLOAD_BYTES    48U     /* 24 samples @ 8kHz 16-bit mono = 3ms (51B with header) */
#define HCI_SCO_16K_PAYLOAD_BYTES   60U     /* mSBC / 30 samples @ 16kHz (63B with header) */

static usbh_bt_inst_t g_bt_pool[USBH_BT_MAX_INSTANCES];
static usbh_bt_inst_t * volatile g_active_bt = NULL;

/* Context for active SCO stream framing (DSP DMA buffers <-> HCI SCO packets) */
static uintptr_t g_sco_pcm_tx_cur   = 0;	// radio to BT audio in
static uint32_t  g_sco_pcm_tx_off   = 0;
static uintptr_t g_sco_pcm_rx_cur   = 0;	// BT audio to radio out
static uint32_t  g_sco_pcm_rx_off   = 0;

/* Weak upper Bluetooth stack callbacks */
__attribute__((weak)) void usbh_bt_on_attached(usbh_dev_t *dev) { (void)dev; }
__attribute__((weak)) void usbh_bt_on_detached(void) {}
__attribute__((weak)) void usbh_bt_on_cmd_sent(void) {}
__attribute__((weak)) void usbh_bt_on_acl_sent(void) {}
__attribute__((weak)) void usbh_bt_on_hci_event(const uint8_t *evt, uint32_t len) { (void)evt; (void)len; }
__attribute__((weak)) void usbh_bt_on_acl_rx(const uint8_t *acl, uint32_t len) { (void)acl; (void)len; }

static void bt_sco_reset_framing(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    const bool is_16k = (bt != NULL && bt->sco_sample_rate >= 16000U);

    if (bt != NULL)
    {
        bt->tx_hci_len      = 0U;
        bt->tx_hci_off      = 0U;
        bt->rx_hci_off      = 0U;
        bt->rx_hci_expected = 0U;
    }

    if (g_sco_pcm_tx_cur != 0)
    {
        //if (is_16k) release_dmabufferbtin16k(g_sco_pcm_tx_cur);
        //else        release_dmabufferbtin8k(g_sco_pcm_tx_cur);
        bt->vtable_tx->release(g_sco_pcm_tx_cur);
        g_sco_pcm_tx_cur = 0;
    }
    g_sco_pcm_tx_off = 0;

    if (g_sco_pcm_rx_cur != 0)
    {
//        if (is_16k) release_dmabufferbtout16k(g_sco_pcm_rx_cur);
//        else        release_dmabufferbtout8k(g_sco_pcm_rx_cur);
        bt->vtable_rx->release(g_sco_pcm_rx_cur);
        g_sco_pcm_rx_cur = 0;
    }
    g_sco_pcm_rx_off = 0;
}

/* Assemble one full HCI SCO packet (3B header + 48B/60B PCM) from DSP DMA buffers */
static void bt_sco_build_next_hci_packet(usbh_bt_inst_t *bt)
{
    const bool is_16k = (bt->sco_sample_rate >= 16000U);
    const uint8_t pcm_req = is_16k ? HCI_SCO_16K_PAYLOAD_BYTES : HCI_SCO_8K_PAYLOAD_BYTES;
    const uint32_t dsp_buf_bytes = bt->vtable_tx->datasize();//(uint32_t)(is_16k ? datasize_dmabufferbtin16k() : datasize_dmabufferbtin8k());

    uint8_t * const hci = bt->tx_hci_pkt;
    const uint16_t handle = bt->sco_handle & 0x0FFFU;

    hci[0] = (uint8_t)(handle & 0xFFU);
    hci[1] = (uint8_t)((handle >> 8) & 0x0FU);
    hci[2] = pcm_req;

    uint32_t written = 0;
    while (written < pcm_req)
    {
        if (g_sco_pcm_tx_cur == 0)
        {
            g_sco_pcm_tx_cur = bt->vtable_tx->getfilled();//is_16k ? getfilled_dmabufferbtin16k() : getfilled_dmabufferbtin8k();
            g_sco_pcm_tx_off = 0;
            if (g_sco_pcm_tx_cur == 0)
            {
                /* Underrun: pad remaining bytes with silence */
                memset(hci + HCI_SCO_HDR_SIZE + written, 0, pcm_req - written);
                break;
            }
        }

        const uint32_t avail = dsp_buf_bytes - g_sco_pcm_tx_off;
        const uint32_t chunk = (avail < (pcm_req - written)) ? avail : (pcm_req - written);
        memcpy(hci + HCI_SCO_HDR_SIZE + written, (const uint8_t *)g_sco_pcm_tx_cur + g_sco_pcm_tx_off, chunk);

        written += chunk;
        g_sco_pcm_tx_off += chunk;

        if (g_sco_pcm_tx_off >= dsp_buf_bytes)
        {
        	bt->vtable_tx->release(g_sco_pcm_tx_cur);
//            if (is_16k) release_dmabufferbtin16k(g_sco_pcm_tx_cur);
//            else        release_dmabufferbtin8k(g_sco_pcm_tx_cur);
            g_sco_pcm_tx_cur = 0;
            g_sco_pcm_tx_off = 0;
        }
    }

    bt->tx_hci_len = (uint8_t)(HCI_SCO_HDR_SIZE + pcm_req);
    bt->tx_hci_off = 0U;
}

/* Push reassembled raw PCM payload into DSP RX DMA buffers */
static void bt_sco_push_pcm_to_dsp(const usbh_bt_inst_t *bt, const uint8_t *pcm, uint8_t pcm_len)
{
    if (pcm_len == 0)
    {
        return;
    }

    const bool is_16k = (bt->sco_sample_rate >= 16000U);
    const uint32_t dsp_buf_bytes = bt->vtable_rx->datasize();//(uint32_t)(is_16k ? datasize_dmabufferbtout16k() : datasize_dmabufferbtout8k());

    uint32_t read_off = 0;
    while (read_off < pcm_len)
    {
        if (g_sco_pcm_rx_cur == 0)
        {
            g_sco_pcm_rx_cur = bt->vtable_rx->allocate();
            //g_sco_pcm_rx_cur = is_16k ? allocate_dmabufferbtout16k() : allocate_dmabufferbtout8k();
            g_sco_pcm_rx_off = 0;
            if (g_sco_pcm_rx_cur == 0)
            {
                /* DSP RX queue full: drop packet */
                return;
            }
        }

        const uint32_t space = dsp_buf_bytes - g_sco_pcm_rx_off;
        const uint32_t chunk = (space < (pcm_len - read_off)) ? space : (pcm_len - read_off);
        memcpy((uint8_t *)g_sco_pcm_rx_cur + g_sco_pcm_rx_off, pcm + read_off, chunk);

        read_off += chunk;
        g_sco_pcm_rx_off += chunk;

        if (g_sco_pcm_rx_off >= dsp_buf_bytes)
        {
        	bt->vtable_rx->save(g_sco_pcm_rx_cur);
//            if (is_16k) save_dmabufferbtout16k(g_sco_pcm_rx_cur);
//            else        save_dmabufferbtout8k(g_sco_pcm_rx_cur);
            g_sco_pcm_rx_cur = 0;
            g_sco_pcm_rx_off = 0;
        }
    }
}

/* --- SCO OUT (DSP raw PCM -> HCI SCO packet fragmented across 1ms USB frames -> EHCI DMA) --- */

static int_fast32_t bt_sco_out_cachesize(void)
{
    return DCACHEROWSIZE;
}

static int_fast32_t bt_sco_out_datasize(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (bt != NULL && bt->active_sco_alt < USBH_BT_MAX_SCO_ALTS)
    {
        return bt->sco_alts[bt->active_sco_alt].out_mps;
    }
    return 17; /* Default Alt 2: 51B HCI SCO packet = 3 x 17B USB frames */
}

static uintptr_t bt_sco_out_allocate(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (bt == NULL)
    {
        return 0;
    }

    const uint8_t idx = bt->sco_tx_ring_idx;
    bt->sco_tx_ring_idx = (uint8_t)((idx + 1U) % USBH_BT_SCO_RING_PKTS);
    uint8_t * const pkt = bt->sco_tx_dma[idx];
    memset(pkt, 0, DCACHEROWSIZE);
    return (uintptr_t)pkt;
}

// блоки sco в USB BT адаптер
static uintptr_t bt_sco_out_getfilled(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (bt == NULL || bt->active_sco_alt >= USBH_BT_MAX_SCO_ALTS)
    {
        return 0;
    }

    const uint16_t mps = bt->sco_alts[bt->active_sco_alt].out_mps;
    if (mps == 0 || mps > DCACHEROWSIZE)
    {
        return 0;
    }

    uint8_t * const usb_frame = (uint8_t *)bt_sco_out_allocate();
    if (usb_frame == NULL)
    {
        return 0;
    }

    //dbg_putchar('o');
    uint16_t frame_off = 0;
    while (frame_off < mps)
    {
        if (bt->tx_hci_off >= bt->tx_hci_len)
        {
            bt_sco_build_next_hci_packet(bt);
        }

        const uint16_t avail = (uint16_t)(bt->tx_hci_len - bt->tx_hci_off);
        const uint16_t need  = (uint16_t)(mps - frame_off);
        const uint16_t chunk = (avail < need) ? avail : need;

        memcpy(usb_frame + frame_off, bt->tx_hci_pkt + bt->tx_hci_off, chunk);
        frame_off      = (uint16_t)(frame_off + chunk);
        bt->tx_hci_off = (uint8_t)(bt->tx_hci_off + chunk);
    }

    return (uintptr_t)usb_frame;
}

static void bt_sco_out_release(uintptr_t addr) { (void)addr; }
static void bt_sco_out_save(uintptr_t addr)    { (void)addr; }

// блоки sco в USB BT адаптер
static const buf_vtable_t g_bt_sco_out_framed_vt =
{
    bt_sco_out_allocate,
    bt_sco_out_getfilled,
    bt_sco_out_release,
    bt_sco_out_save,
    bt_sco_out_cachesize,
    bt_sco_out_datasize,
    sizeof (int16_t),
    "g_bt_sco_out_framed_vt"
};

/* --- SCO IN (EHCI DMA 1ms USB frames -> reassemble HCI SCO packet -> strip 3B header -> DSP PCM) --- */

static int_fast32_t bt_sco_in_cachesize(void)
{
    return DCACHEROWSIZE;
}

static int_fast32_t bt_sco_in_datasize(void)
{
    return 1U; /* Accept any non-empty 1ms Isochronous USB fragment */
}

static uintptr_t bt_sco_in_allocate(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (bt == NULL)
    {
        return 0;
    }

    const uint8_t idx = bt->sco_rx_ring_idx;
    bt->sco_rx_ring_idx = (uint8_t)((idx + 1U) % USBH_BT_SCO_RING_PKTS);
    return (uintptr_t)bt->sco_rx_dma[idx];
}

static void bt_sco_in_save(uintptr_t addr)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (bt == NULL || addr == 0 || bt->active_sco_alt >= USBH_BT_MAX_SCO_ALTS)
    {
        return;
    }

    const uint16_t frag_len = bt->sco_alts[bt->active_sco_alt].in_mps;
    if (frag_len == 0 || frag_len > DCACHEROWSIZE)
    {
        return;
    }
    const uint8_t * const frag = (const uint8_t *)addr;
    uint16_t pos = 0;

    while (pos < frag_len)
    {
        /* Step 1: Accumulate 3-byte HCI SCO header */
        if (bt->rx_hci_off < HCI_SCO_HDR_SIZE)
        {
            const uint8_t hdr_need = (uint8_t)(HCI_SCO_HDR_SIZE - bt->rx_hci_off);
            const uint8_t copy_len = ((frag_len - pos) < hdr_need) ? (uint8_t)(frag_len - pos) : hdr_need;

            memcpy(bt->rx_hci_pkt + bt->rx_hci_off, frag + pos, copy_len);
            bt->rx_hci_off = (uint8_t)(bt->rx_hci_off + copy_len);
            pos = (uint16_t)(pos + copy_len);

            if (bt->rx_hci_off == HCI_SCO_HDR_SIZE)
            {
                const uint16_t rx_handle = ((uint16_t)bt->rx_hci_pkt[0] | ((uint16_t)bt->rx_hci_pkt[1] << 8)) & 0x0FFFU;
                const uint8_t  payload_len = bt->rx_hci_pkt[2];

                /* Validate SCO connection handle and payload size for resynchronization */
                if (rx_handle != bt->sco_handle || payload_len == 0 ||
                    (HCI_SCO_HDR_SIZE + payload_len) > USBH_BT_HCI_SCO_MAX_PKT)
                {
                    /* Out of sync: drop remainder of current USB frame and wait for next frame boundary */
                    bt->rx_hci_off      = 0U;
                    bt->rx_hci_expected = 0U;
                    return;
                }
                bt->rx_hci_expected = (uint8_t)(HCI_SCO_HDR_SIZE + payload_len);
            }
        }

        /* Step 2: Accumulate PCM payload bytes until full HCI SCO packet is ready */
        if (bt->rx_hci_off >= HCI_SCO_HDR_SIZE && bt->rx_hci_expected > bt->rx_hci_off && pos < frag_len)
        {
            const uint8_t rem  = (uint8_t)(bt->rx_hci_expected - bt->rx_hci_off);
            const uint8_t step = ((frag_len - pos) < rem) ? (uint8_t)(frag_len - pos) : rem;

            memcpy(bt->rx_hci_pkt + bt->rx_hci_off, frag + pos, step);
            bt->rx_hci_off = (uint8_t)(bt->rx_hci_off + step);
            pos = (uint16_t)(pos + step);
        }

        /* Step 3: Complete HCI SCO packet received -> push raw PCM to DSP */
        if (bt->rx_hci_expected > HCI_SCO_HDR_SIZE && bt->rx_hci_off == bt->rx_hci_expected)
        {
            const uint8_t pcm_bytes = (uint8_t)(bt->rx_hci_expected - HCI_SCO_HDR_SIZE);
            bt_sco_push_pcm_to_dsp(bt, bt->rx_hci_pkt + HCI_SCO_HDR_SIZE, pcm_bytes);
            bt->rx_hci_off      = 0U;
            bt->rx_hci_expected = 0U;
        }
    }
}

static uintptr_t bt_sco_in_getfilled(void)      { return 0; }
static void      bt_sco_in_release(uintptr_t a) { (void)a; }

// блоки sco приянтые от USB BT адаптера
static const buf_vtable_t g_bt_sco_in_framed_vt =
{
    bt_sco_in_allocate,
    bt_sco_in_getfilled,
    bt_sco_in_release,
    bt_sco_in_save,
    bt_sco_in_cachesize,
    bt_sco_in_datasize,
    sizeof (int16_t),
    "g_bt_sco_in_framed_vt"
};

/* --- Descriptor Parser & Transfer Callbacks --- */

static bool bt_parse_descriptors(usbh_bt_inst_t *bt, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    bool    dev_is_bt   = (bt->dev->dev_class == USB_CLASS_WIRELESS &&
                           bt->dev->dev_subclass == USB_SUBCLASS_RF &&
                           bt->dev->dev_protocol == USB_PROTO_BLUETOOTH);
    bool    found_bt    = dev_is_bt;
    uint8_t cur_iface   = 0xFFU;
    uint8_t cur_alt     = 0U;
    bool    in_bt_group = dev_is_bt;

    uint16_t pos = 0;
    while (pos + 2U <= cfg_len)
    {
        const uint8_t bLength = cfg_desc[pos];
        const uint8_t bType   = cfg_desc[pos + 1U];
        if (bLength < 2U || (pos + bLength) > cfg_len)
        {
            break;
        }

        if (bType == 0x04U && bLength >= 9U) /* Interface Descriptor */
        {
            const uint8_t bIfcNum   = cfg_desc[pos + 2U];
            const uint8_t bAltSet   = cfg_desc[pos + 3U];
            const uint8_t bIfcClass = cfg_desc[pos + 5U];
            const uint8_t bIfcSub   = cfg_desc[pos + 6U];
            const uint8_t bIfcProto = cfg_desc[pos + 7U];

            cur_iface = bIfcNum;
            cur_alt   = bAltSet;

            if (bIfcClass == USB_CLASS_WIRELESS && bIfcSub == USB_SUBCLASS_RF && bIfcProto == USB_PROTO_BLUETOOTH)
            {
                found_bt    = true;
                in_bt_group = true;
                if (bAltSet == 0 && bt->intr_ep == 0)
                {
                    bt->ctrl_iface = bIfcNum;
                }
                else if (bIfcNum != bt->ctrl_iface)
                {
                    bt->sco_iface = bIfcNum;
                }
            }
            else if (!dev_is_bt)
            {
                in_bt_group = false;
            }
        }
        else if (in_bt_group && bType == 0x05U && bLength >= 7U) /* Endpoint Descriptor */
        {
            const uint8_t  ep_addr  = cfg_desc[pos + 2U];
            const uint8_t  bm_attr  = cfg_desc[pos + 3U] & 0x03U;
            const uint16_t raw_mps  = ((uint16_t)cfg_desc[pos + 4U] | ((uint16_t)cfg_desc[pos + 5U] << 8)) & 0x07FFU;
            const uint8_t  interval = cfg_desc[pos + 6U];

            if (cur_iface == bt->ctrl_iface && cur_alt == 0)
            {
                if ((ep_addr & 0x80U) && bm_attr == 0x03U) /* Interrupt IN: HCI Events */
                {
                    bt->intr_ep       = ep_addr;
                    bt->intr_mps      = raw_mps;
                    bt->intr_interval = interval;
                }
                else if ((ep_addr & 0x80U) && bm_attr == 0x02U) /* Bulk IN: ACL RX */
                {
                    bt->bulk_in_ep = ep_addr;
                }
                else if (!(ep_addr & 0x80U) && bm_attr == 0x02U) /* Bulk OUT: ACL TX */
                {
                    bt->bulk_out_ep = ep_addr;
                }
            }
            else if (cur_iface == bt->sco_iface && bm_attr == 0x01U && cur_alt < USBH_BT_MAX_SCO_ALTS)
            {
                /* Isochronous SCO Endpoints on Interface 1 */
                usbh_bt_sco_alt_t * const slot = &bt->sco_alts[cur_alt];
                slot->valid       = true;
                slot->alt_setting = cur_alt;
                slot->interval    = interval;

                if (ep_addr & 0x80U)
                {
                    bt->sco_in_ep = ep_addr;
                    slot->in_mps  = raw_mps;
                }
                else
                {
                    bt->sco_out_ep = ep_addr;
                    slot->out_mps  = raw_mps;
                }
            }
        }

        pos = (uint16_t)(pos + bLength);
    }

    return (found_bt && bt->intr_ep != 0 && bt->bulk_in_ep != 0 && bt->bulk_out_ep != 0);
}

static void bt_event_intr_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    usbh_bt_inst_t * const bt = (usbh_bt_inst_t *)ctx;
    if (bt == NULL || !bt->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    if (status == USBH_XFER_OK && actual_len > 0)
    {
        usbh_bt_on_hci_event(bt->event_buf, actual_len);
    }

    /* Re-arm HCI Event Interrupt IN polling */
    usbh_intr_xfer(dev, bt->intr_ep, bt->intr_mps, bt->intr_interval,
                   bt->event_buf, (uint16_t)sizeof(bt->event_buf), bt_event_intr_cb, bt);
}

static void bt_acl_rx_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    usbh_bt_inst_t * const bt = (usbh_bt_inst_t *)ctx;
    if (bt == NULL || !bt->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    if (status == USBH_XFER_OK && actual_len > 0)
    {
        usbh_bt_on_acl_rx(bt->acl_rx_buf, actual_len);
    }

    /* Re-arm ACL Bulk IN reception */
    usbh_bulk_xfer(dev, bt->bulk_in_ep, bt->acl_rx_buf, (uint32_t)sizeof(bt->acl_rx_buf), bt_acl_rx_cb, bt);
}

static void bt_cmd_tx_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)dev;
    (void)ep_addr;
    (void)status;
    (void)actual_len;
    usbh_bt_inst_t * const bt = (usbh_bt_inst_t *)ctx;
    if (bt != NULL)
    {
        bt->cmd_busy = false;
        usbh_bt_on_cmd_sent();
    }
}

static void bt_acl_tx_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)dev;
    (void)ep_addr;
    (void)status;
    (void)actual_len;
    usbh_bt_inst_t * const bt = (usbh_bt_inst_t *)ctx;
    if (bt != NULL)
    {
        bt->acl_tx_busy = false;
        usbh_bt_on_acl_sent();
    }
}

static void bt_set_sco_alt_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    (void)actual_len;
    usbh_bt_inst_t * const bt = (usbh_bt_inst_t *)ctx;
    if (bt == NULL || !bt->in_use || dev == NULL || !dev->connected || status != USBH_XFER_OK)
    {
        return;
    }

    const uint8_t alt = bt->pending_sco_alt;
    bt->active_sco_alt = alt;

    if (alt > 0 && alt < USBH_BT_MAX_SCO_ALTS && bt->sco_alts[alt].valid)
    {
        const usbh_bt_sco_alt_t * const scfg = &bt->sco_alts[alt];
        bt_sco_reset_framing();
        bt->sco_tx_ring_idx = 0U;
        bt->sco_rx_ring_idx = 0U;
        bt->sco_running     = true;

        if (bt->sco_in_ep != 0 && scfg->in_mps > 0 && scfg->in_mps <= USBH_BT_SCO_PKT_STRIDE)
        {
            usbh_isoc_start(dev, bt->sco_in_ep, scfg->in_mps, scfg->interval,
                            USBH_BT_SCO_RING_PKTS, &g_bt_sco_in_framed_vt,
                            NULL, bt);
        }

        if (bt->sco_out_ep != 0 && scfg->out_mps > 0 && scfg->out_mps <= USBH_BT_SCO_PKT_STRIDE)
        {
            usbh_isoc_start(dev, bt->sco_out_ep, scfg->out_mps, scfg->interval,
                            USBH_BT_SCO_RING_PKTS, &g_bt_sco_out_framed_vt,
                            NULL, bt);
        }

        PRINTF("USBH BT SCO: active alt=%u handle=0x%04X sr=%lu (in_mps=%u out_mps=%u)\n",
               (unsigned)alt, (unsigned)bt->sco_handle, (unsigned long)bt->sco_sample_rate,
               (unsigned)scfg->in_mps, (unsigned)scfg->out_mps);
    }
}

bool usbh_bt_is_ready(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    return (bt != NULL && bt->in_use && bt->dev != NULL && bt->dev->connected);
}

bool usbh_bt_can_send_cmd(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    return (usbh_bt_is_ready() && !bt->cmd_busy);
}

bool usbh_bt_send_cmd(const uint8_t *cmd, uint16_t len)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (!usbh_bt_can_send_cmd() || cmd == NULL || len == 0 || len > sizeof(bt->cmd_buf))
    {
        return false;
    }

    memcpy(bt->cmd_buf, cmd, len);
    bt->cmd_busy                = true;
    bt->setup_pkt.bmRequestType = 0x20U; /* Host-to-Device, Class, Device */
    bt->setup_pkt.bRequest      = 0x00U;
    bt->setup_pkt.wValue        = 0x0000U;
    bt->setup_pkt.wIndex        = bt->ctrl_iface;
    bt->setup_pkt.wLength       = len;

    if (!usbh_control_xfer(bt->dev, &bt->setup_pkt, bt->cmd_buf, len, bt_cmd_tx_cb, bt))
    {
        bt->cmd_busy = false;
        return false;
    }
    return true;
}

bool usbh_bt_can_send_acl(void)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    return (usbh_bt_is_ready() && !bt->acl_tx_busy);
}

bool usbh_bt_send_acl(const uint8_t *acl, uint16_t len)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (!usbh_bt_can_send_acl() || acl == NULL || len == 0 || len > sizeof(bt->acl_tx_buf))
    {
        return false;
    }

    memcpy(bt->acl_tx_buf, acl, len);
    bt->acl_tx_busy = true;

    if (!usbh_bulk_xfer(bt->dev, bt->bulk_out_ep, bt->acl_tx_buf, len, bt_acl_tx_cb, bt))
    {
        bt->acl_tx_busy = false;
        return false;
    }
    return true;
}

bool usbh_bt_set_sco_alt(uint8_t alt_setting, uint32_t sample_rate)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (!usbh_bt_is_ready() || alt_setting >= USBH_BT_MAX_SCO_ALTS)
    {
        return false;
    }

    if (bt->sco_running)
    {
        if (bt->sco_in_ep != 0)  usbh_isoc_stop(bt->dev, bt->sco_in_ep);
        if (bt->sco_out_ep != 0) usbh_isoc_stop(bt->dev, bt->sco_out_ep);
        bt->sco_running = false;
        bt_sco_reset_framing();
    }

    if (alt_setting == 0 && bt->active_sco_alt == 0)
    {
        return true;
    }

    bt->sco_sample_rate         = (sample_rate >= 16000U) ? 16000U : 8000U;
    switch (sample_rate)
    {
    default:
    case 8000:
    	bt->sco_sample_rate = 8000U;
    	bt->vtable_tx = & btin8k_vtable;
    	bt->vtable_rx = & btout8k_vtable;
    	break;
    case 16000:
    	bt->sco_sample_rate = 16000U;
    	bt->vtable_tx = & btin16k_vtable;
    	bt->vtable_rx = & btout16k_vtable;
    	break;
    case 32000:
    	bt->sco_sample_rate = 32000U;
    	bt->vtable_tx = & btin32k_vtable;
    	bt->vtable_rx = & btout32k_vtable;
    	break;
    case 44100:
    	bt->sco_sample_rate = 44100U;
    	bt->vtable_tx = & btin44p1k_vtable;
    	bt->vtable_rx = & btout44p1k_vtable;
    	break;
//    case 48000:
//    	bt->sco_sample_rate = 48000U;
//    	bt->vtable_tx = & btin48k_vtable;
//    	bt->vtable_rx = & btout48k_vtable;
    	break;
    }
    bt->pending_sco_alt         = alt_setting;
    bt->setup_pkt.bmRequestType = 0x01U; /* Host-to-Device, Standard, Interface */
    bt->setup_pkt.bRequest      = 0x0BU; /* SET_INTERFACE */
    bt->setup_pkt.wValue        = alt_setting;
    bt->setup_pkt.wIndex        = bt->sco_iface;
    bt->setup_pkt.wLength       = 0U;

    return usbh_control_xfer(bt->dev, &bt->setup_pkt, NULL, 0U, bt_set_sco_alt_cb, bt);
}

bool usbh_bt_configure_sco(uint16_t sco_handle, uint32_t sample_rate, uint8_t num_connections)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (!usbh_bt_is_ready())
    {
        return false;
    }

    if (num_connections == 0)
    {
        bt->sco_handle = 0U;
        return usbh_bt_set_sco_alt(0U, sample_rate);
    }

    if (sco_handle != 0U)
    {
        bt->sco_handle = sco_handle & 0x0FFFU;
    }

    /* Select best matching AltSetting according to Bluetooth USB H2 specification:
     * 8 kHz (48B payload + 3B header = 51B -> Alt 2 MPS=17B x 3 frames, or Alt 4/5 MPS=49/64B)
     * 16 kHz mSBC (60B payload + 3B header = 63B -> Alt 3 MPS=25/33B or Alt 5 MPS=49/64B) */
    const uint16_t min_mps = (sample_rate >= 16000U) ? 33U : 17U;
    uint8_t best_alt = 0;

    for (uint8_t alt = 1U; alt < USBH_BT_MAX_SCO_ALTS; alt++)
    {
        if (bt->sco_alts[alt].valid &&
            bt->sco_alts[alt].out_mps >= min_mps &&
            bt->sco_alts[alt].out_mps <= USBH_BT_SCO_PKT_STRIDE)
        {
            best_alt = alt;
            break;
        }
    }

    if (best_alt == 0)
    {
        /* Fallback to highest valid AltSetting within stride */
        for (uint8_t alt = USBH_BT_MAX_SCO_ALTS - 1U; alt >= 1U; alt--)
        {
            if (bt->sco_alts[alt].valid && bt->sco_alts[alt].out_mps > 0 &&
                bt->sco_alts[alt].out_mps <= USBH_BT_SCO_PKT_STRIDE)
            {
                best_alt = alt;
                break;
            }
        }
    }

    return (best_alt > 0) ? usbh_bt_set_sco_alt(best_alt, sample_rate) : false;
}

void usbh_bt_on_handle_disconnected(uint16_t handle)
{
    usbh_bt_inst_t * const bt = g_active_bt;
    if (bt != NULL && bt->sco_running && (handle & 0x0FFFU) == bt->sco_handle)
    {
        bt->sco_handle = 0U;
        usbh_bt_set_sco_alt(0U, bt->sco_sample_rate);
    }
}

bool usbh_bt_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    if (dev == NULL || cfg_desc == NULL)
    {
        return false;
    }

    usbh_bt_inst_t *bt = NULL;
    for (uint32_t i = 0; i < USBH_BT_MAX_INSTANCES; i++)
    {
        if (!g_bt_pool[i].in_use)
        {
            bt = &g_bt_pool[i];
            break;
        }
    }
    if (bt == NULL)
    {
        return false;
    }

    memset(bt, 0, sizeof(*bt));
    bt->dev       = dev;
    bt->sco_iface = 1U;

    if (!bt_parse_descriptors(bt, cfg_desc, cfg_len))
    {
        return false;
    }

    bt->in_use  = true;
    dev->bt_ctx = bt;
    g_active_bt = bt;

    PRINTF("USBH BT: addr=%u EVT=%02X ACL_IN=%02X ACL_OUT=%02X SCO_IN=%02X SCO_OUT=%02X\n",
           (unsigned)dev->dev_addr, (unsigned)bt->intr_ep,
           (unsigned)bt->bulk_in_ep, (unsigned)bt->bulk_out_ep,
           (unsigned)bt->sco_in_ep, (unsigned)bt->sco_out_ep);

    /* Start HCI Event Interrupt IN & ACL Bulk IN polling */
    usbh_intr_xfer(dev, bt->intr_ep, bt->intr_mps, bt->intr_interval,
                   bt->event_buf, (uint16_t)sizeof(bt->event_buf), bt_event_intr_cb, bt);
    usbh_bulk_xfer(dev, bt->bulk_in_ep, bt->acl_rx_buf, (uint32_t)sizeof(bt->acl_rx_buf), bt_acl_rx_cb, bt);

    usbh_bt_on_attached(dev);
    return true;
}

void usbh_bt_disconnect(usbh_dev_t *dev)
{
    if (dev == NULL || dev->bt_ctx == NULL)
    {
        return;
    }

    usbh_bt_inst_t * const bt = (usbh_bt_inst_t *)dev->bt_ctx;
    if (bt->sco_running)
    {
        if (bt->sco_in_ep != 0)  usbh_isoc_stop(dev, bt->sco_in_ep);
        if (bt->sco_out_ep != 0) usbh_isoc_stop(dev, bt->sco_out_ep);
        bt->sco_running = false;
        bt_sco_reset_framing();
    }

    if (g_active_bt == bt)
    {
        g_active_bt = NULL;
    }

    bt->in_use  = false;
    bt->dev     = NULL;
    dev->bt_ctx = NULL;

    usbh_bt_on_detached();
}
