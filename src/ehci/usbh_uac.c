/*
 * usbh_uac.c
 * USB Audio Class (UAC 1.0 / 2.0) Host Implementation
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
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
#define AC_FEATURE_UNIT                 0x06U

/* UAC Control Requests & Selectors */
#define UAC1_REQ_SET_CUR                0x01U
#define UAC1_REQ_GET_MIN                0x82U
#define UAC1_REQ_GET_MAX                0x83U
#define UAC1_REQ_GET_RES                0x84U
#define UAC1_EP_SAMPLING_FREQ_CTRL      0x01U
#define UAC1_FU_MUTE_CONTROL            0x01U
#define UAC1_FU_VOLUME_CONTROL          0x02U
#define UAC1_FU_BM_VOLUME               0x02U

/* Fallback range (-64 dB .. 0 dB, 1 dB step) if GET_MIN/MAX/RES failed */
#define UAC1_FALLBACK_MIN_Q8            ((int16_t)(-64 * 256))
#define UAC1_FALLBACK_MAX_Q8            ((int16_t)0)

typedef enum
{
    UAC_FSM_IDLE = 0,
    UAC_FSM_SEND_UNMUTE,
    UAC_FSM_GET_VOL_RANGE,
    UAC_FSM_SET_OUT_ALT,
    UAC_FSM_SET_OUT_SR,
    UAC_FSM_SET_IN_ALT,
    UAC_FSM_SET_IN_SR,
    UAC_FSM_STREAMING,
    UAC_FSM_SET_VOLUME
} uac_fsm_state_t;

static usbh_uac_inst_t g_uac_pool[USBH_UAC_MAX_INSTANCES];

/* Weak default audio bridge callbacks */
__attribute__((weak)) void usbh_uac_on_rx_pcm(const uint8_t *pcm,
        uint32_t bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate)
{
    (void) pcm;
    (void) bytes;
    (void) channels;
    (void) bit_res;
    (void) sample_rate;
}

__attribute__((weak)) uint32_t usbh_uac_on_tx_fill(uint8_t *pcm,
        uint32_t req_bytes, uint8_t channels, uint8_t bit_res,
        uint32_t sample_rate)
{
    (void) channels;
    (void) bit_res;
    (void) sample_rate;
    if (pcm != NULL && req_bytes > 0)
    {
        memset(pcm, 0, req_bytes);
    }
    return req_bytes;
}

static int16_t uac_le16_to_s16(const uint8_t *buf)
{
    const uint16_t raw = (uint16_t) buf[0] | ((uint16_t) buf[1] << 8);
    return (int16_t) raw;
}

static uint32_t uac_pick_sample_rate(const uint8_t *fmt_desc, uint8_t bLength,
        bool is_uac2)
{
    if (is_uac2)
    {
        return USBH_UAC_DEFAULT_SR;
    }

    if (bLength < 11U)
    {
        return USBH_UAC_DEFAULT_SR;
    }

    const uint8_t num_sr = fmt_desc[7];
    if (num_sr == 0)
    {
        if (bLength >= 14U)
        {
            const uint32_t min_sr = (uint32_t) fmt_desc[8]
                    | ((uint32_t) fmt_desc[9] << 8)
                    | ((uint32_t) fmt_desc[10] << 16);
            const uint32_t max_sr = (uint32_t) fmt_desc[11]
                    | ((uint32_t) fmt_desc[12] << 8)
                    | ((uint32_t) fmt_desc[13] << 16);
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
        const uint8_t off = (uint8_t) (8U + i * 3U);
        if ((off + 3U) > bLength)
        {
            break;
        }
        const uint32_t sr = (uint32_t) fmt_desc[off]
                | ((uint32_t) fmt_desc[off + 1U] << 8)
                | ((uint32_t) fmt_desc[off + 2U] << 16);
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

static uint16_t uac1_parse_fu_vol_mask(const uint8_t *desc, uint8_t bLength)
{
    /* UAC1 Feature Unit descriptor:
     * [0] bLength, [1] CS_INTERFACE, [2] AC_FEATURE_UNIT,
     * [3] bUnitID, [4] bSourceID, [5] bControlSize (n),
     * [6..] bmaControls(0..ch), [bLength - 1] iFeature
     */
    if (bLength < 7U)
    {
        return 0U;
    }

    const uint8_t ctrl_size = desc[5];
    if (ctrl_size == 0U || bLength <= (uint8_t) (6U + ctrl_size))
    {
        return 0U;
    }

    const uint8_t controls_bytes = (uint8_t) (bLength - 7U);
    const uint8_t num_entries = (uint8_t) (controls_bytes / ctrl_size);
    uint16_t mask = 0U;

    for (uint8_t ch = 0U; ch < num_entries && ch < USBH_UAC_MAX_VOL_CHANNELS; ch++)
    {
        const uint8_t off = (uint8_t) (6U + ch * ctrl_size);
        if ((desc[off] & UAC1_FU_BM_VOLUME) != 0U)
        {
            mask |= (uint16_t) (1U << ch);
        }
    }
    return mask;
}

static void uac_parse_descriptors(usbh_uac_inst_t *uac, const uint8_t *cfg_desc,
        uint16_t cfg_len)
{
    uint8_t cur_iface = 0xFFU;
    uint8_t cur_alt = 0;
    bool in_ac_iface = false;
    bool in_as_iface = false;
    bool is_uac2 = false;
    bool pcm_supported = false;
    uint8_t channels = 2U;
    uint8_t bit_res = 16U;
    uint32_t sample_rate = USBH_UAC_DEFAULT_SR;
    usbh_uac_stream_cfg_t *last_ep_cfg = NULL;

    uint16_t pos = 0;
    while (pos + 2U <= cfg_len)
    {
        const uint8_t bLength = cfg_desc[pos];
        const uint8_t bType = cfg_desc[pos + 1U];
        if (bLength < 2U || (pos + bLength) > cfg_len)
        {
            break;
        }

        if (bType == 0x04U && bLength >= 9U) /* Standard Interface Descriptor */
        {
            const uint8_t bIfcNum = cfg_desc[pos + 2U];
            const uint8_t bAltSet = cfg_desc[pos + 3U];
            const uint8_t bIfcClass = cfg_desc[pos + 5U];
            const uint8_t bIfcSub = cfg_desc[pos + 6U];
            const uint8_t bIfcProto = cfg_desc[pos + 7U];

            cur_iface = bIfcNum;
            cur_alt = bAltSet;
            in_ac_iface = (bIfcClass == USB_CLASS_AUDIO
                    && bIfcSub == USB_SUBCLASS_AUDIOCONTROL);
            in_as_iface = (bIfcClass == USB_CLASS_AUDIO
                    && bIfcSub == USB_SUBCLASS_AUDIOSTREAMING && bAltSet > 0);
            is_uac2 = (bIfcProto == USB_PROTO_UAC2);
            pcm_supported = false;
            channels = 2U;
            bit_res = 16U;
            sample_rate = USBH_UAC_DEFAULT_SR;
            last_ep_cfg = NULL;

            if (in_ac_iface)
            {
                uac->ac_iface = bIfcNum;
            }
        }
        else if (in_ac_iface && bType == CS_INTERFACE && bLength >= 6U)
        {
            const uint8_t bSubType = cfg_desc[pos + 2U];
            if (bSubType == AC_FEATURE_UNIT
                    && uac->fu_count < USBH_UAC_MAX_FU_UNITS)
            {
                const uint8_t idx = uac->fu_count++;
                uac->fu_ids[idx] = cfg_desc[pos + 3U];
                uac->fu_vol_ch_mask[idx] = is_uac2
                        ? 0U
                        : uac1_parse_fu_vol_mask(&cfg_desc[pos], bLength);
            }
        }
        else if (in_as_iface && bType == CS_INTERFACE && bLength >= 4U)
        {
            const uint8_t bSubType = cfg_desc[pos + 2U];
            if (bSubType == AS_GENERAL)
            {
                if (!is_uac2 && bLength >= 7U)
                {
                    const uint16_t fmt_tag = (uint16_t) cfg_desc[pos + 5U]
                            | ((uint16_t) cfg_desc[pos + 6U] << 8);
                    pcm_supported = (fmt_tag == 0x0001U); /* PCM */
                }
                else if (is_uac2 && bLength >= 16U)
                {
                    const uint32_t bm_fmt = (uint32_t) cfg_desc[pos + 6U];
                    pcm_supported = ((bm_fmt & 0x01U) != 0); /* D0: PCM */
                    channels = cfg_desc[pos + 10U];
                }
            }
            else if (bSubType == FORMAT_TYPE
                    && cfg_desc[pos + 3U] == FORMAT_TYPE_I)
            {
                if (!is_uac2 && bLength >= 8U)
                {
                    channels = cfg_desc[pos + 4U];
                    bit_res = cfg_desc[pos + 6U];
                    sample_rate = uac_pick_sample_rate(&cfg_desc[pos], bLength,
                            false);
                }
                else if (is_uac2 && bLength >= 6U)
                {
                    bit_res = cfg_desc[pos + 5U];
                    sample_rate = USBH_UAC_DEFAULT_SR;
                }
            }
        }
        else if (in_as_iface && pcm_supported && bType == 0x05U
                && bLength >= 7U) /* Standard Endpoint Descriptor */
        {
            const uint8_t ep_addr = cfg_desc[pos + 2U];
            const uint8_t bm_attr = cfg_desc[pos + 3U] & 0x03U;
            const uint16_t raw_mps = ((uint16_t) cfg_desc[pos + 4U]
                    | ((uint16_t) cfg_desc[pos + 5U] << 8)) & 0x07FFU;
            const uint8_t interval = cfg_desc[pos + 6U];

            if (bm_attr == 0x01U && raw_mps > 0 && raw_mps <= USBH_UAC_PKT_STRIDE) /* Isochronous */
            {
                usbh_uac_stream_cfg_t *const target =
                        (ep_addr & 0x80U) ? &uac->in_cfg : &uac->out_cfg;
                if (!target->valid
                        || (bit_res == 16U && target->bit_res != 16U))
                {
                    target->valid = true;
                    target->iface_num = cur_iface;
                    target->alt_setting = cur_alt;
                    target->ep_addr = ep_addr;
                    target->ep_mps = raw_mps;
                    target->ep_interval = interval;
                    target->channels = channels;
                    target->bit_res = bit_res;
                    target->sample_rate = sample_rate;
                    target->is_uac2 = is_uac2;
                    target->has_freq_ctrl = false;
                    last_ep_cfg = target;
                }
            }
        }
        else if (last_ep_cfg != NULL && bType == CS_ENDPOINT && bLength >= 7U)
        {
            /* Audio Streaming Isochronous Audio Data Endpoint Descriptor: bit 0 of bmAttributes = Sampling Freq Control */
            last_ep_cfg->has_freq_ctrl = ((cfg_desc[pos + 3U] & 0x01U) != 0);
            last_ep_cfg = NULL;
        }

        pos = (uint16_t) (pos + bLength);
    }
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

    usbh_uac_on_rx_pcm(buf, actual_len, uac->in_cfg.channels, uac->in_cfg.bit_res, uac->in_cfg.sample_rate);
}

static void uac_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx);

static uint8_t uac_find_fu_index(const usbh_uac_inst_t *uac, uint8_t unit_id)
{
    if (unit_id == 0U)
    {
        for (uint8_t i = 0U; i < uac->fu_count; i++)
        {
            if (uac->fu_vol_ch_mask[i] != 0U)
            {
                return i;
            }
        }
        return (uac->fu_count > 0U) ? 0U : 0xFFU;
    }

    for (uint8_t i = 0U; i < uac->fu_count; i++)
    {
        if (uac->fu_ids[i] == unit_id)
        {
            return i;
        }
    }
    return 0xFFU;
}

static uint16_t uac_resolve_ch_mask(const usbh_uac_inst_t *uac, uint8_t fu_pos, uint8_t channel)
{
    if (channel == USBH_UAC_CH_ALL_LR)
    {
        return (uint16_t)((1U << 1) | (1U << 2));
    }
    if (channel == USBH_UAC_CH_AUTO)
    {
        const uint16_t parsed = uac->fu_vol_ch_mask[fu_pos];
        if ((parsed & 0x0001U) != 0U)
        {
            return 0x0001U; /* Master channel 0 */
        }
        if (parsed != 0U)
        {
            return parsed;  /* All channels supporting Volume */
        }
        return 0x0001U;     /* Fallback to master channel 0 */
    }
    if (channel < USBH_UAC_MAX_VOL_CHANNELS)
    {
        return (uint16_t)(1U << channel);
    }
    return 0U;
}

/* Caller must hold uac->lock */
static usbh_uac_vol_range_t uac_effective_range_locked(const usbh_uac_inst_t *uac, uint8_t fu_pos, uint8_t ch)
{
    usbh_uac_vol_range_t out;
    memset(&out, 0, sizeof(out));

    if (fu_pos == 0xFFU || ch >= USBH_UAC_MAX_VOL_CHANNELS)
    {
        return out;
    }

    const usbh_uac_vol_range_t hw  = uac->fu_vol_range[fu_pos][ch];
    const usbh_uac_vol_range_t ovr = uac->fu_vol_range_override[fu_pos][ch];

    if (ovr.valid && hw.valid)
    {
        int16_t lo = (ovr.min_q8 > hw.min_q8) ? ovr.min_q8 : hw.min_q8;
        int16_t hi = (ovr.max_q8 < hw.max_q8) ? ovr.max_q8 : hw.max_q8;
        if (lo > hi)
        {
            lo = hw.min_q8;
            hi = hw.max_q8;
        }
        out.valid  = true;
        out.min_q8 = lo;
        out.max_q8 = hi;
        out.res_q8 = (ovr.res_q8 > hw.res_q8) ? ovr.res_q8 : hw.res_q8;
        return out;
    }
    if (ovr.valid)
    {
        return ovr;
    }
    return hw;
}

static int16_t uac_clamp_and_quantize(int16_t vol_q8, const usbh_uac_vol_range_t *rng)
{
    if (rng == NULL || !rng->valid || vol_q8 == USBH_UAC_VOL_SILENCE)
    {
        return vol_q8;
    }

    int32_t v = (int32_t) vol_q8;
    if (v < (int32_t) rng->min_q8)
    {
        v = (int32_t) rng->min_q8;
    }
    else if (v > (int32_t) rng->max_q8)
    {
        v = (int32_t) rng->max_q8;
    }

    const int32_t step = (int32_t) rng->res_q8;
    if (step > 1)
    {
        int32_t offset = v - (int32_t) rng->min_q8;
        offset = (offset / step) * step;
        v = (int32_t) rng->min_q8 + offset;
    }

    return (int16_t) v;
}

static int16_t uac_percent_to_q8(uint8_t percent, const usbh_uac_vol_range_t *rng)
{
    if (percent == 0U)
    {
        return USBH_UAC_VOL_SILENCE;
    }
    if (percent > 100U)
    {
        percent = 100U;
    }

    const int32_t min_v = (rng != NULL && rng->valid) ? (int32_t) rng->min_q8 : (int32_t) UAC1_FALLBACK_MIN_Q8;
    const int32_t max_v = (rng != NULL && rng->valid) ? (int32_t) rng->max_q8 : (int32_t) UAC1_FALLBACK_MAX_Q8;
    const int32_t span  = max_v - min_v;
    const int16_t raw_q8 = (int16_t) (min_v + (span * (int32_t) percent + 50) / 100);

    return uac_clamp_and_quantize(raw_q8, rng);
}

static void uac_send_get_vol_param(usbh_uac_inst_t *uac, uint8_t unit_id, uint8_t channel, uint8_t req)
{
    uac->state                   = UAC_FSM_GET_VOL_RANGE;
    uac->setup_pkt.bmRequestType = 0xA1U; /* Device-to-Host, Class, Interface */
    uac->setup_pkt.bRequest      = req;
    uac->setup_pkt.wValue        = (uint16_t)(((uint16_t)UAC1_FU_VOLUME_CONTROL << 8) | channel);
    uac->setup_pkt.wIndex        = (uint16_t)(((uint16_t)unit_id << 8) | uac->ac_iface);
    uac->setup_pkt.wLength       = 2U;

    uac->ctrl_buf[0] = 0U;
    uac->ctrl_buf[1] = 0U;

    usbh_control_xfer(uac->dev, &uac->setup_pkt, uac->ctrl_buf, 2U, uac_ctrl_cb, uac);
}

static bool uac_kick_next_range_query(usbh_uac_inst_t *uac)
{
    while (uac->rng_fu_idx < uac->fu_count)
    {
        const uint16_t mask = uac->fu_vol_ch_mask[uac->rng_fu_idx];
        while (uac->rng_ch < USBH_UAC_MAX_VOL_CHANNELS)
        {
            if ((mask & (uint16_t)(1U << uac->rng_ch)) != 0U)
            {
                static const uint8_t k_reqs[3] = {
                    UAC1_REQ_GET_MIN,
                    UAC1_REQ_GET_MAX,
                    UAC1_REQ_GET_RES
                };
                const uint8_t req = k_reqs[uac->rng_step];
                uac_send_get_vol_param(uac, uac->fu_ids[uac->rng_fu_idx], uac->rng_ch, req);
                return true;
            }
            uac->rng_ch++;
            uac->rng_step = 0U;
        }
        uac->rng_fu_idx++;
        uac->rng_ch = 0U;
        uac->rng_step = 0U;
    }
    return false;
}

static bool uac_prepare_next_volume_pkt(usbh_uac_inst_t *uac)
{
    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);

    while (uac->vol_next_ch < USBH_UAC_MAX_VOL_CHANNELS)
    {
        const uint8_t ch = uac->vol_next_ch++;
        if ((uac->vol_ch_mask & (uint16_t)(1U << ch)) != 0U)
        {
            const uint8_t unit_id = uac->vol_unit_id;
            const uint8_t fu_pos  = uac_find_fu_index(uac, unit_id);
            const usbh_uac_vol_range_t rng = uac_effective_range_locked(uac, fu_pos, ch);
            const int16_t target = uac->vol_is_percent
                    ? uac_percent_to_q8(uac->vol_percent, &rng)
                    : uac_clamp_and_quantize(uac->vol_q8, &rng);
            const uint16_t raw = (uint16_t)target;

            uac->state                   = UAC_FSM_SET_VOLUME;
            uac->setup_pkt.bmRequestType = 0x21U; /* Host-to-Device, Class, Interface */
            uac->setup_pkt.bRequest      = UAC1_REQ_SET_CUR;
            uac->setup_pkt.wValue        = (uint16_t)(((uint16_t)UAC1_FU_VOLUME_CONTROL << 8) | ch);
            uac->setup_pkt.wIndex        = (uint16_t)(((uint16_t)unit_id << 8) | uac->ac_iface);
            uac->setup_pkt.wLength       = 2U;

            uac->ctrl_buf[0] = (uint8_t)(raw & 0xFFU);
            uac->ctrl_buf[1] = (uint8_t)((raw >> 8) & 0xFFU);

            IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
            usbh_control_xfer(uac->dev, &uac->setup_pkt, uac->ctrl_buf, 2U, uac_ctrl_cb, uac);
            return true;
        }
    }

    IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
    return false;
}

static void uac_consume_pending_volume(usbh_uac_inst_t *uac)
{
    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);
    const bool has_pending = uac->vol_pending;
    if (has_pending)
    {
        uac->vol_pending = false;
    }
    uac->state = UAC_FSM_STREAMING;
    IRQLSPIN_UNLOCK(&uac->lock, oldIrql);

    if (has_pending)
    {
        (void)uac_prepare_next_volume_pkt(uac);
    }
}

static void uac_start_streams(usbh_uac_inst_t *uac)
{
    if (uac->in_cfg.valid && !uac->in_running)
    {
        buffers_set_usbhostinalt(uac->in_cfg.alt_setting, uac->in_cfg.ep_addr & 0x0FU);

        const uint32_t in_bps = (uint32_t)(uac->in_cfg.bit_res / 8U) * uac->in_cfg.channels;
        const uint32_t in_req = (uac->in_cfg.sample_rate / 1000U) * in_bps;
        const uint16_t in_mps = (in_req > 0 && in_req <= uac->in_cfg.ep_mps) ? (uint16_t)in_req : uac->in_cfg.ep_mps;

        uac->in_running = usbh_isoc_start(uac->dev, uac->in_cfg.ep_addr, in_mps,
                                          uac->in_cfg.ep_interval, USBH_UAC_RING_PKTS,
                                          &g_uac_host_in48_vt, uac_isoc_rx_cb, uac);
        PRINTF("USBH UAC IN: ep=%02X sr=%lu ch=%u bits=%u mps=%u started=%d\n",
               (unsigned)uac->in_cfg.ep_addr, (unsigned long)uac->in_cfg.sample_rate,
               (unsigned)uac->in_cfg.channels, (unsigned)uac->in_cfg.bit_res,
               (unsigned)in_mps, (int)uac->in_running);
    }

    if (uac->out_cfg.valid && !uac->out_running)
    {
        buffers_set_usbhostoutalt(uac->out_cfg.alt_setting, uac->out_cfg.ep_addr & 0x0FU);

        const uint32_t bytes_per_sample = (uint32_t)(uac->out_cfg.bit_res / 8U) * uac->out_cfg.channels;
        const uint32_t req_bytes = (uac->out_cfg.sample_rate / 1000U) * bytes_per_sample;
        const uint32_t frame_bytes = (req_bytes > 0 && req_bytes <= uac->out_cfg.ep_mps) ? req_bytes : uac->out_cfg.ep_mps;

        uac->out_running = usbh_isoc_start(uac->dev, uac->out_cfg.ep_addr, (uint16_t)frame_bytes,
                                           uac->out_cfg.ep_interval, USBH_UAC_RING_PKTS,
                                           &g_uac_host_out48_vt, NULL, uac);
        PRINTF("USBH UAC OUT: ep=%02X sr=%lu ch=%u bits=%u mps=%u started=%d\n",
               (unsigned)uac->out_cfg.ep_addr, (unsigned long)uac->out_cfg.sample_rate,
               (unsigned)uac->out_cfg.channels, (unsigned)uac->out_cfg.bit_res,
               (unsigned)frame_bytes, (int)uac->out_running);
    }

    uac_consume_pending_volume(uac);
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

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);
    uac->in_use      = false;
    uac->vol_pending = false;
    uac->dev         = NULL;
    dev->uac_ctx     = NULL;
    IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
}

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

static void uac_send_unmute(usbh_uac_inst_t *uac, uint8_t ac_iface, uint8_t unit_id, uint8_t next_state)
{
    uac->state                   = next_state;
    uac->setup_pkt.bmRequestType = 0x21U; /* Host-to-Device, Class, Interface */
    uac->setup_pkt.bRequest      = UAC1_REQ_SET_CUR;
    uac->setup_pkt.wValue        = (uint16_t)((UAC1_FU_MUTE_CONTROL << 8) | 0x00U); /* Master channel 0 */
    uac->setup_pkt.wIndex        = (uint16_t)(((uint16_t)unit_id << 8) | ac_iface);
    uac->setup_pkt.wLength       = 1U;
    uac->ctrl_buf[0]             = 0x00U; /* Unmute */
    usbh_control_xfer(uac->dev, &uac->setup_pkt, uac->ctrl_buf, 1U, uac_ctrl_cb, uac);
}

static void uac_begin_interface_setup(usbh_uac_inst_t *uac)
{
    if (uac->out_cfg.valid)
    {
        uac_send_set_interface(uac, uac->out_cfg.iface_num, uac->out_cfg.alt_setting, UAC_FSM_SET_OUT_ALT);
    }
    else
    {
        uac_send_set_interface(uac, uac->in_cfg.iface_num, uac->in_cfg.alt_setting, UAC_FSM_SET_IN_ALT);
    }
}

static void uac_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)ctx;
    if (uac == NULL || !uac->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    if (status != USBH_XFER_OK &&
        uac->state != UAC_FSM_SEND_UNMUTE &&
        uac->state != UAC_FSM_GET_VOL_RANGE &&
        uac->state != UAC_FSM_SET_OUT_SR &&
        uac->state != UAC_FSM_SET_IN_SR &&
        uac->state != UAC_FSM_SET_VOLUME)
    {
        return;
    }

    switch (uac->state)
    {
        case UAC_FSM_SEND_UNMUTE:
            if (uac->fu_idx < uac->fu_count)
            {
                const uint8_t uid = uac->fu_ids[uac->fu_idx++];
                uac_send_unmute(uac, uac->ac_iface, uid, UAC_FSM_SEND_UNMUTE);
                return;
            }
            uac->rng_fu_idx = 0U;
            uac->rng_ch     = 0U;
            uac->rng_step   = 0U;
            if (uac_kick_next_range_query(uac))
            {
                return;
            }
            uac_begin_interface_setup(uac);
            break;

        case UAC_FSM_GET_VOL_RANGE:
        {
            IRQL_t oldIrql;
            IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);
            usbh_uac_vol_range_t * const rng = &uac->fu_vol_range[uac->rng_fu_idx][uac->rng_ch];
            if (status == USBH_XFER_OK && actual_len >= 2U)
            {
                const int16_t val = uac_le16_to_s16(uac->ctrl_buf);
                if (uac->rng_step == 0U)
                {
                    rng->min_q8 = val;
                    uac->rng_step = 1U;
                }
                else if (uac->rng_step == 1U)
                {
                    rng->max_q8 = val;
                    uac->rng_step = 2U;
                }
                else
                {
                    rng->res_q8 = val;
                    rng->valid = (rng->max_q8 >= rng->min_q8);
                    uac->rng_ch++;
                    uac->rng_step = 0U;
                }
            }
            else
            {
                rng->valid = false;
                uac->rng_ch++;
                uac->rng_step = 0U;
            }
            IRQLSPIN_UNLOCK(&uac->lock, oldIrql);

            if (uac_kick_next_range_query(uac))
            {
                return;
            }
            uac_begin_interface_setup(uac);
            break;
        }

        case UAC_FSM_SET_OUT_ALT:
            if (!uac->out_cfg.is_uac2 && uac->out_cfg.has_freq_ctrl)
            {
                uac_send_set_ep_sr(uac, uac->out_cfg.ep_addr, uac->out_cfg.sample_rate, UAC_FSM_SET_OUT_SR);
                return;
            }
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
            if (!uac->in_cfg.is_uac2 && uac->in_cfg.has_freq_ctrl)
            {
                uac_send_set_ep_sr(uac, uac->in_cfg.ep_addr, uac->in_cfg.sample_rate, UAC_FSM_SET_IN_SR);
                return;
            }
            /* FALLTHROUGH */

        case UAC_FSM_SET_IN_SR:
            uac_start_streams(uac);
            break;

        case UAC_FSM_SET_VOLUME:
            if (uac_prepare_next_volume_pkt(uac))
            {
                return;
            }
            uac_consume_pending_volume(uac);
            break;

        default:
            break;
    }
}

/* Thread-safe (UI thread -> USBSYS_IRQL): set custom volume range [min_q8, max_q8] and step res_q8.
 * Intersected with device hardware limits when GET_MIN/GET_MAX/GET_RES succeeded.
 */
bool usbh_uac_set_volume_range(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel,
                               int16_t min_q8, int16_t max_q8, int16_t res_q8)
{
    if (dev == NULL || dev->uac_ctx == NULL || min_q8 > max_q8)
    {
        return false;
    }

    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)dev->uac_ctx;
    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);

    if (!uac->in_use || uac->fu_count == 0U)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    const uint8_t fu_pos = uac_find_fu_index(uac, unit_id);
    if (fu_pos == 0xFFU)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    const uint16_t ch_mask = uac_resolve_ch_mask(uac, fu_pos, channel);
    if (ch_mask == 0U)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    const int16_t safe_res = (res_q8 > 0) ? res_q8 : 1;
    for (uint8_t ch = 0U; ch < USBH_UAC_MAX_VOL_CHANNELS; ch++)
    {
        if ((ch_mask & (uint16_t)(1U << ch)) != 0U)
        {
            usbh_uac_vol_range_t *const ovr = &uac->fu_vol_range_override[fu_pos][ch];
            ovr->valid  = true;
            ovr->min_q8 = min_q8;
            ovr->max_q8 = max_q8;
            ovr->res_q8 = safe_res;
        }
    }

    IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
    return true;
}

bool usbh_uac_get_volume_range(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, usbh_uac_vol_range_t *out_range)
{
    if (dev == NULL || out_range == NULL || dev->uac_ctx == NULL)
    {
        return false;
    }

    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)dev->uac_ctx;
    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);

    if (!uac->in_use)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    const uint8_t fu_pos = uac_find_fu_index(uac, unit_id);
    if (fu_pos == 0xFFU)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    uint8_t ch = channel;
    if (ch == USBH_UAC_CH_AUTO || ch == USBH_UAC_CH_ALL_LR)
    {
        const uint16_t mask = (ch == USBH_UAC_CH_ALL_LR)
                ? (uint16_t)((1U << 1) | (1U << 2))
                : uac->fu_vol_ch_mask[fu_pos];
        ch = (channel == USBH_UAC_CH_ALL_LR) ? 1U : 0U;
        for (uint8_t i = 0U; i < USBH_UAC_MAX_VOL_CHANNELS; i++)
        {
            const usbh_uac_vol_range_t r = uac_effective_range_locked(uac, fu_pos, i);
            if ((mask & (uint16_t)(1U << i)) != 0U && r.valid)
            {
                ch = i;
                break;
            }
        }
    }

    const usbh_uac_vol_range_t eff = uac_effective_range_locked(uac, fu_pos, ch);
    IRQLSPIN_UNLOCK(&uac->lock, oldIrql);

    if (!eff.valid)
    {
        return false;
    }

    *out_range = eff;
    return true;
}

static bool uac_queue_volume_req(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel,
                                 bool is_percent, uint8_t percent, int16_t vol_q8)
{
    if (dev == NULL || !dev->connected || dev->uac_ctx == NULL)
    {
        return false;
    }

    usbh_uac_inst_t * const uac = (usbh_uac_inst_t *)dev->uac_ctx;
    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&uac->lock, &oldIrql, USBSYS_IRQL);

    if (!uac->in_use || uac->fu_count == 0U)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    const uint8_t fu_pos = uac_find_fu_index(uac, unit_id);
    if (fu_pos == 0xFFU)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    const uint16_t ch_mask = uac_resolve_ch_mask(uac, fu_pos, channel);
    if (ch_mask == 0U)
    {
        IRQLSPIN_UNLOCK(&uac->lock, oldIrql);
        return false;
    }

    uac->vol_unit_id    = uac->fu_ids[fu_pos];
    uac->vol_ch_mask    = ch_mask;
    uac->vol_next_ch    = 0U;
    uac->vol_is_percent = is_percent;
    uac->vol_percent    = (percent > 100U) ? 100U : percent;
    uac->vol_q8         = vol_q8;

    const bool start_now = (uac->state == UAC_FSM_STREAMING);
    uac->vol_pending = !start_now;
    IRQLSPIN_UNLOCK(&uac->lock, oldIrql);

    if (start_now)
    {
        return uac_prepare_next_volume_pkt(uac);
    }
    return true;
}

bool usbh_uac_set_volume(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, int16_t vol_q8)
{
    return uac_queue_volume_req(dev, unit_id, channel, false, 0U, vol_q8);
}

bool usbh_uac_set_volume_db(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, int8_t db)
{
    return uac_queue_volume_req(dev, unit_id, channel, false, 0U, (int16_t)((int16_t)db * 256));
}

bool usbh_uac_set_volume_percent(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, uint8_t percent)
{
    return uac_queue_volume_req(dev, unit_id, channel, true, percent, 0);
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
    IRQLSPINLOCK_INITIALIZE(&uac->lock);
    uac_parse_descriptors(uac, cfg_desc, cfg_len);

    if (!uac->in_cfg.valid && !uac->out_cfg.valid)
    {
        return false;
    }

    uac->in_use  = true;
    uac->dev     = dev;
    dev->uac_ctx = uac;

    if (uac->fu_count > 0)
    {
        uac->fu_idx = 1U;
        uac_send_unmute(uac, uac->ac_iface, uac->fu_ids[0], UAC_FSM_SEND_UNMUTE);
    }
    else
    {
        uac_begin_interface_setup(uac);
    }

    return true;
}

#endif
