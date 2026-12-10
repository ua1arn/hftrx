/*
 * usbh_uac.c
 * USB Audio Class (UAC 1.0 / 2.0) Host Implementation
 */

#include "hardware.h"
#include "clocks.h"
#include "usbh_uac.h"
#include "formats.h"
#include <string.h>
#include "buffers.h"

/* Audio Class & Subclass codes */
#define USB_CLASS_AUDIO                 0x01U
#define USB_SUBCLASS_AUDIOCONTROL       0x01U
#define USB_SUBCLASS_AUDIOSTREAMING     0x02U
#define USB_PROTO_UAC2                  0x20U

/* Class-Specific Descriptor Types & Subtypes */
#define CS_INTERFACE                    0x24U
#define CS_ENDPOINT                     0x25U
#define AS_GENERAL                      0x01U
#define FORMAT_TYPE                     0x02U
#define FORMAT_TYPE_I                   0x01U

/* UAC Control Selectors */
#define UAC1_REQ_SET_CUR                0x01U
#define UAC1_EP_SAMPLING_FREQ_CTRL      0x01U

typedef enum {
    UAC_FSM_IDLE = 0,
    UAC_FSM_SET_OUT_ALT,
    UAC_FSM_SET_OUT_SR,
    UAC_FSM_SET_IN_ALT,
    UAC_FSM_SET_IN_SR,
    UAC_FSM_STREAMING
} uac_fsm_state_t;

static usbh_uac_inst_t g_uac_pool[USBH_UAC_MAX_INSTANCES];

/* Weak default audio bridge callbacks */
__attribute__((weak)) void usbh_uac_on_rx_pcm(const uint8_t *pcm, uint32_t bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate)
{
    (void)pcm;
    (void)bytes;
    (void)channels;
    (void)bit_res;
    (void)sample_rate;
}

__attribute__((weak)) uint32_t usbh_uac_on_tx_fill(uint8_t *pcm, uint32_t req_bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate)
{
    (void)channels;
    (void)bit_res;
    (void)sample_rate;
    if (pcm != NULL && req_bytes > 0)
    {
        memset(pcm, 0, req_bytes);
    }
    return req_bytes;
}

static uint32_t uac_pick_sample_rate(const uint8_t *fmt_desc, uint8_t bLength, bool is_uac2)
{
    if (is_uac2)
    {
        return USBH_UAC_DEFAULT_SR;
    }

    /* UAC 1.0 Type I Format Descriptor: offset 7 = bSamFreqType, offset 8+ = 3-byte frequencies */
    if (bLength < 11U)
    {
        return USBH_UAC_DEFAULT_SR;
    }

    const uint8_t num_sr = fmt_desc[7];
    if (num_sr == 0)
    {
        /* Continuous range: min (bytes 8..10), max (bytes 11..13) */
        if (bLength >= 14U)
        {
            const uint32_t min_sr = (uint32_t)fmt_desc[8]  | ((uint32_t)fmt_desc[9]  << 8) | ((uint32_t)fmt_desc[10] << 16);
            const uint32_t max_sr = (uint32_t)fmt_desc[11] | ((uint32_t)fmt_desc[12] << 8) | ((uint32_t)fmt_desc[13] << 16);
            if (USBH_UAC_DEFAULT_SR >= min_sr && USBH_UAC_DEFAULT_SR <= max_sr)
            {
                return USBH_UAC_DEFAULT_SR;
            }
            return max_sr;
        }
        return USBH_UAC_DEFAULT_SR;
    }

    uint32_t best_sr = 0;
    for (uint8_t i = 0; i < num_sr; i++)
    {
        const uint8_t off = (uint8_t)(8U + i * 3U);
        if ((off + 3U) > bLength)
        {
            break;
        }
        const uint32_t sr = (uint32_t)fmt_desc[off] | ((uint32_t)fmt_desc[off + 1U] << 8) | ((uint32_t)fmt_desc[off + 2U] << 16);
        if (sr == USBH_UAC_DEFAULT_SR)
        {
            return sr;
        }
        if (best_sr == 0 || sr == 44100U)
        {
            best_sr = sr;
        }
    }
    return (best_sr != 0) ? best_sr : USBH_UAC_DEFAULT_SR;
}

static void uac_parse_descriptors(usbh_uac_inst_t *uac, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    uint8_t  cur_iface     = 0xFFU;
    uint8_t  cur_alt       = 0;
    bool     in_as_iface   = false;
    bool     is_uac2       = false;
    bool     pcm_supported = false;
    uint8_t  channels      = 2U;
    uint8_t  bit_res       = 16U;
    uint32_t sample_rate   = USBH_UAC_DEFAULT_SR;

    uint16_t pos = 0;
    while (pos + 2U <= cfg_len)
    {
        const uint8_t bLength = cfg_desc[pos];
        const uint8_t bType   = cfg_desc[pos + 1U];
        if (bLength < 2U || (pos + bLength) > cfg_len)
        {
            break;
        }

        if (bType == 0x04U && bLength >= 9U) /* Standard Interface Descriptor */
        {
            const uint8_t bIfcNum   = cfg_desc[pos + 2U];
            const uint8_t bAltSet   = cfg_desc[pos + 3U];
            const uint8_t bIfcClass = cfg_desc[pos + 5U];
            const uint8_t bIfcSub   = cfg_desc[pos + 6U];
            const uint8_t bIfcProto = cfg_desc[pos + 7U];

            cur_iface     = bIfcNum;
            cur_alt       = bAltSet;
            in_as_iface   = (bIfcClass == USB_CLASS_AUDIO && bIfcSub == USB_SUBCLASS_AUDIOSTREAMING && bAltSet > 0);
            is_uac2       = (bIfcProto == USB_PROTO_UAC2);
            pcm_supported = false;
            channels      = 2U;
            bit_res       = 16U;
            sample_rate   = USBH_UAC_DEFAULT_SR;
        }
        else if (in_as_iface && bType == CS_INTERFACE && bLength >= 4U)
        {
            const uint8_t bSubType = cfg_desc[pos + 2U];
            if (bSubType == AS_GENERAL)
            {
                if (!is_uac2 && bLength >= 7U)
                {
                    const uint16_t fmt_tag = (uint16_t)cfg_desc[pos + 5U] | ((uint16_t)cfg_desc[pos + 6U] << 8);
                    pcm_supported = (fmt_tag == 0x0001U); /* PCM */
                }
                else if (is_uac2 && bLength >= 16U)
                {
                    const uint32_t bm_fmt = (uint32_t)cfg_desc[pos + 6U];
                    pcm_supported = ((bm_fmt & 0x01U) != 0); /* D0: PCM */
                    channels      = cfg_desc[pos + 10U];
                }
            }
            else if (bSubType == FORMAT_TYPE && cfg_desc[pos + 3U] == FORMAT_TYPE_I)
            {
                if (!is_uac2 && bLength >= 8U)
                {
                    channels    = cfg_desc[pos + 4U];
                    bit_res     = cfg_desc[pos + 6U];
                    sample_rate = uac_pick_sample_rate(&cfg_desc[pos], bLength, false);
                }
                else if (is_uac2 && bLength >= 6U)
                {
                    bit_res     = cfg_desc[pos + 5U];
                    sample_rate = USBH_UAC_DEFAULT_SR;
                }
            }
        }
        else if (in_as_iface && pcm_supported && bType == 0x05U && bLength >= 7U) /* Endpoint Descriptor */
        {
            const uint8_t  ep_addr  = cfg_desc[pos + 2U];
            const uint8_t  bm_attr  = cfg_desc[pos + 3U] & 0x03U;
            const uint16_t raw_mps  = ((uint16_t)cfg_desc[pos + 4U] | ((uint16_t)cfg_desc[pos + 5U] << 8)) & 0x07FFU;
            const uint8_t  interval = cfg_desc[pos + 6U];

            if (bm_attr == 0x01U && raw_mps > 0 && raw_mps <= USBH_UAC_PKT_STRIDE) /* Isochronous */
            {
                usbh_uac_stream_cfg_t * const target = (ep_addr & 0x80U) ? &uac->in_cfg : &uac->out_cfg;
                /* Prefer 16-bit 48kHz configuration if multiple AltSettings exist */
                if (!target->valid || (bit_res == 16U && target->bit_res != 16U))
                {
                    target->valid       = true;
                    target->iface_num   = cur_iface;
                    target->alt_setting = cur_alt;
                    target->ep_addr     = ep_addr;
                    target->ep_mps      = raw_mps;
                    target->ep_interval = interval;
                    target->channels    = channels;
                    target->bit_res     = bit_res;
                    target->sample_rate = sample_rate;
                    target->is_uac2     = is_uac2;
                }
            }
        }

        pos = (uint16_t)(pos + bLength);
    }
}

static void uac_rx_push_to_dsp(usbh_uac_inst_t *uac, const uint8_t *pcm, uint32_t bytes)
{
    const uint32_t target_size = (uint32_t)datasize_dmabufferusbhostin48();
    if (target_size == 0)
    {
        return;
    }

    uint32_t offset = 0;
    while (offset < bytes)
    {
        if (uac->rx_dsp_buf == 0)
        {
            uac->rx_dsp_buf = allocate_dmabufferusbhostin48();
            uac->rx_dsp_pos = 0;
            if (uac->rx_dsp_buf == 0)
            {
                return;
            }
        }

        const uint32_t space = target_size - uac->rx_dsp_pos;
        const uint32_t rem   = bytes - offset;
        const uint32_t chunk = (rem < space) ? rem : space;

        memcpy((uint8_t *)uac->rx_dsp_buf + uac->rx_dsp_pos, pcm + offset, chunk);
        uac->rx_dsp_pos += chunk;
        offset          += chunk;

        if (uac->rx_dsp_pos >= target_size)
        {
            const uintptr_t full_buf = uac->rx_dsp_buf;
            uac->rx_dsp_buf = 0;
            uac->rx_dsp_pos = 0;
            save_dmabufferusbhostin48(full_buf);
        }
    }
}

static uint32_t uac_tx_pull_from_dsp(usbh_uac_inst_t *uac, uint8_t *pcm, uint32_t req_bytes)
{
    const uint32_t src_size = (uint32_t)datasize_dmabufferusbhostout48();
    if (src_size == 0 || pcm == NULL || req_bytes == 0)
    {
        return 0;
    }

    uint32_t filled = 0;
    while (filled < req_bytes)
    {
        if (uac->tx_dsp_buf == 0)
        {
        	//dbg_putchar('r');
            uac->tx_dsp_buf = getfilled_dmabufferusbhostout48();
            uac->tx_dsp_pos = 0;
            if (uac->tx_dsp_buf == 0)
            {
                /* Underrun: pad remaining frame bytes with silence */
                memset(pcm + filled, 0, req_bytes - filled);
                return req_bytes;
            }
        }

        const uint32_t avail = src_size - uac->tx_dsp_pos;
        const uint32_t need  = req_bytes - filled;
        const uint32_t chunk = (need < avail) ? need : avail;

        memcpy(pcm + filled, (const uint8_t *)uac->tx_dsp_buf + uac->tx_dsp_pos, chunk);
        uac->tx_dsp_pos += chunk;
        filled          += chunk;

        if (uac->tx_dsp_pos >= src_size)
        {
            const uintptr_t empty_buf = uac->tx_dsp_buf;
            uac->tx_dsp_buf = 0;
            uac->tx_dsp_pos = 0;
            release_dmabufferusbhostout48(empty_buf);
        }
    }
    return filled;
}

static void uac_isoc_rx_cb(usbh_dev_t *dev, uint8_t ep_addr, uint8_t *buf, uint32_t actual_len, void *ctx)
{
    (void)dev;
    (void)ep_addr;
    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)ctx;
    if (uac == NULL || !uac->in_running || actual_len == 0)
    {
        return;
    }

    uac_rx_push_to_dsp(uac, buf, actual_len);
    usbh_uac_on_rx_pcm(buf, actual_len, uac->in_cfg.channels, uac->in_cfg.bit_res, uac->in_cfg.sample_rate);
}

static void uac_isoc_tx_cb(usbh_dev_t *dev, uint8_t ep_addr, uint8_t *buf, uint32_t actual_len, void *ctx)
{
    (void)dev;
    (void)ep_addr;
    (void)actual_len;
    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)ctx;
    if (uac == NULL || !uac->out_running)
    {
        return;
    }

    const uint32_t bytes_per_sample = (uint32_t)(uac->out_cfg.bit_res / 8U) * uac->out_cfg.channels;
    const uint32_t req_bytes = (uac->out_cfg.sample_rate / 1000U) * bytes_per_sample;
    const uint32_t frame_bytes = (req_bytes > 0 && req_bytes <= uac->out_cfg.ep_mps) ? req_bytes : uac->out_cfg.ep_mps;

    (void)uac_tx_pull_from_dsp(uac, buf, frame_bytes);
}

static void uac_start_streams(usbh_uac_inst_t *uac)
{
    uac->state = UAC_FSM_STREAMING;

    if (uac->in_cfg.valid && !uac->in_running)
    {
        uac->rx_dsp_buf = 0;
        uac->rx_dsp_pos = 0;
        buffers_set_usbhostinalt(uac->in_cfg.alt_setting, uac->in_cfg.ep_addr & 0x0FU);

        /* Для IN передаём полный ep_mps как максимальный лимит приёма за 1 мс */
        uac->in_running = usbh_isoc_start(uac->dev, uac->in_cfg.ep_addr, uac->in_cfg.ep_mps,
                                          uac->in_cfg.ep_interval, uac->rx_ring,
                                          USBH_UAC_PKT_STRIDE, USBH_UAC_RING_PKTS,
                                          uac_isoc_rx_cb, uac);
        PRINTF("USBH UAC IN: ep=%02X sr=%lu ch=%u bits=%u started=%d\n",
               (unsigned)uac->in_cfg.ep_addr, (unsigned long)uac->in_cfg.sample_rate,
               (unsigned)uac->in_cfg.channels, (unsigned)uac->in_cfg.bit_res, (int)uac->in_running);
    }

    if (uac->out_cfg.valid && !uac->out_running)
    {
        uac->tx_dsp_buf = 0;
        uac->tx_dsp_pos = 0;
        buffers_set_usbhostoutalt(uac->out_cfg.alt_setting, uac->out_cfg.ep_addr & 0x0FU);

        /* Предзаполняем TX-кольцо точным размером 1 мс (frame_bytes, например 192 байта) */
        const uint32_t bytes_per_sample = (uint32_t)(uac->out_cfg.bit_res / 8U) * uac->out_cfg.channels;
        const uint32_t req_bytes = (uac->out_cfg.sample_rate / 1000U) * bytes_per_sample;
        const uint32_t frame_bytes = (req_bytes > 0 && req_bytes <= uac->out_cfg.ep_mps) ? req_bytes : uac->out_cfg.ep_mps;

        for (uint8_t k = 0; k < USBH_UAC_RING_PKTS; k++)
        {
            uint8_t * const pkt = uac->tx_ring + (uint32_t)k * USBH_UAC_PKT_STRIDE;
            (void)uac_tx_pull_from_dsp(uac, pkt, frame_bytes);
        }

        /* Для OUT передаём точный frame_bytes (192), а не завышенный ep_mps (200) */
        uac->out_running = usbh_isoc_start(uac->dev, uac->out_cfg.ep_addr, (uint16_t)frame_bytes,
                                           uac->out_cfg.ep_interval, uac->tx_ring,
                                           USBH_UAC_PKT_STRIDE, USBH_UAC_RING_PKTS,
                                           uac_isoc_tx_cb, uac);
        PRINTF("USBH UAC OUT: ep=%02X sr=%lu ch=%u bits=%u started=%d\n",
               (unsigned)uac->out_cfg.ep_addr, (unsigned long)uac->out_cfg.sample_rate,
               (unsigned)uac->out_cfg.channels, (unsigned)uac->out_cfg.bit_res, (int)uac->out_running);
    }
}

void usbh_uac_disconnect(usbh_dev_t *dev)
{
    if (dev == NULL || dev->uac_ctx == NULL)
    {
        return;
    }

    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)dev->uac_ctx;

    if (uac->in_running && uac->in_cfg.valid)
    {
        usbh_isoc_stop(dev, uac->in_cfg.ep_addr);
        uac->in_running = false;
        buffers_set_usbhostinalt(0, uac->in_cfg.ep_addr & 0x0FU);
    }
    if (uac->out_running && uac->out_cfg.valid)
    {
        usbh_isoc_stop(dev, uac->out_cfg.ep_addr);
        uac->out_running = false;
        buffers_set_usbhostoutalt(0, uac->out_cfg.ep_addr & 0x0FU);
    }

    if (uac->rx_dsp_buf != 0)
    {
        release_dmabufferusbhostin48(uac->rx_dsp_buf);
        uac->rx_dsp_buf = 0;
        uac->rx_dsp_pos = 0;
    }
    if (uac->tx_dsp_buf != 0)
    {
        release_dmabufferusbhostout48(uac->tx_dsp_buf);
        uac->tx_dsp_buf = 0;
        uac->tx_dsp_pos = 0;
    }

    uac->in_use  = false;
    uac->dev     = NULL;
    dev->uac_ctx = NULL;
}

static void uac_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx);

static void uac_send_set_interface(usbh_uac_inst_t *uac, uint8_t iface, uint8_t alt, uint8_t next_state)
{
    uac->state                   = next_state;
    uac->setup_pkt.bmRequestType = 0x01U; /* Host-to-Device, Standard, Interface */
    uac->setup_pkt.bRequest      = 0x0BU; /* SET_INTERFACE */
    uac->setup_pkt.wValue        = alt;
    uac->setup_pkt.wIndex        = iface;
    uac->setup_pkt.wLength       = 0U;
    usbh_control_xfer(uac->dev, &uac->setup_pkt, NULL, 0U, uac_ctrl_cb, uac);
}

static void uac_send_set_ep_sr(usbh_uac_inst_t *uac, uint8_t ep_addr, uint32_t sr, uint8_t next_state)
{
    uac->state                   = next_state;
    uac->setup_pkt.bmRequestType = 0x22U; /* Host-to-Device, Class, Endpoint */
    uac->setup_pkt.bRequest      = UAC1_REQ_SET_CUR;
    uac->setup_pkt.wValue        = (uint16_t)(UAC1_EP_SAMPLING_FREQ_CTRL << 8);
    uac->setup_pkt.wIndex        = ep_addr;
    uac->setup_pkt.wLength       = 3U;

    uac->ctrl_buf[0] = (uint8_t)(sr & 0xFFU);
    uac->ctrl_buf[1] = (uint8_t)((sr >> 8) & 0xFFU);
    uac->ctrl_buf[2] = (uint8_t)((sr >> 16) & 0xFFU);

    usbh_control_xfer(uac->dev, &uac->setup_pkt, uac->ctrl_buf, 3U, uac_ctrl_cb, uac);
}

static void uac_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    (void)actual_len;
    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)ctx;
    if (uac == NULL || !uac->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    /* Note: Some UAC 1.0 devices with fixed sample rate STALL SET_CUR(SAMPLING_FREQ_CTRL);
       treat STALL on sample rate setting as non-fatal and continue to streaming. */
    if (status != USBH_XFER_OK && uac->state != UAC_FSM_SET_OUT_SR && uac->state != UAC_FSM_SET_IN_SR)
    {
        return;
    }

    switch (uac->state)
    {
        case UAC_FSM_SET_OUT_ALT:
            if (!uac->out_cfg.is_uac2)
            {
                uac_send_set_ep_sr(uac, uac->out_cfg.ep_addr, uac->out_cfg.sample_rate, UAC_FSM_SET_OUT_SR);
                return;
            }
            /* Fallthrough to IN setup for UAC2 */
            /* FALLTHROUGH */

        case UAC_FSM_SET_OUT_SR:
            if (uac->in_cfg.valid)
            {
                uac_send_set_interface(uac, uac->in_cfg.iface_num, uac->in_cfg.alt_setting, UAC_FSM_SET_IN_ALT);
                return;
            }
            uac_start_streams(uac);
            break;

        case UAC_FSM_SET_IN_ALT:
            if (!uac->in_cfg.is_uac2)
            {
                uac_send_set_ep_sr(uac, uac->in_cfg.ep_addr, uac->in_cfg.sample_rate, UAC_FSM_SET_IN_SR);
                return;
            }
            /* Fallthrough to stream start for UAC2 */
            /* FALLTHROUGH */

        case UAC_FSM_SET_IN_SR:
            uac_start_streams(uac);
            break;

        default:
            break;
    }
}

bool usbh_uac_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    if (dev == NULL || cfg_desc == NULL)
    {
        return false;
    }

    usbh_uac_inst_t *uac = NULL;
    for (uint32_t i = 0; i < USBH_UAC_MAX_INSTANCES; i++)
    {
        if (!g_uac_pool[i].in_use)
        {
            uac = &g_uac_pool[i];
            break;
        }
    }
    if (uac == NULL)
    {
        return false;
    }

    memset(uac, 0, sizeof(*uac));
    uac_parse_descriptors(uac, cfg_desc, cfg_len);

    if (!uac->in_cfg.valid && !uac->out_cfg.valid)
    {
        return false;
    }

    uac->in_use  = true;
    uac->dev     = dev;
    dev->uac_ctx = uac;

    if (uac->out_cfg.valid)
    {
        uac_send_set_interface(uac, uac->out_cfg.iface_num, uac->out_cfg.alt_setting, UAC_FSM_SET_OUT_ALT);
    }
    else
    {
        uac_send_set_interface(uac, uac->in_cfg.iface_num, uac->in_cfg.alt_setting, UAC_FSM_SET_IN_ALT);
    }

    return true;
}
