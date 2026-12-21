/*
 * usbh_uac.h
 * USB Audio Class (UAC 1.0 / 2.0) Host Driver (Zero-Copy)
 */

#ifndef USBH_UAC_H_
#define USBH_UAC_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_UAC_MAX_INSTANCES      2U
#define USBH_UAC_MAX_FU_UNITS       4U
#define USBH_UAC_MAX_VOL_CHANNELS   16U
#define USBH_UAC_RING_PKTS          8U
#define USBH_UAC_PKT_STRIDE         512U
#define USBH_UAC_DEFAULT_SR         48000U

#define USBH_UAC_CH_MASTER          0x00U
#define USBH_UAC_CH_ALL_LR          0xFEU
#define USBH_UAC_CH_AUTO            0xFFU
#define USBH_UAC_VOL_SILENCE        ((int16_t)-32768) /* 0x8000: -infinity dB */

typedef struct {
    bool        valid;
    int16_t     min_q8;
    int16_t     max_q8;
    int16_t     res_q8;
} usbh_uac_vol_range_t;

typedef struct {
    bool        valid;
    uint8_t     iface_num;
    uint8_t     alt_setting;
    uint8_t     ep_addr;
    uint16_t    ep_mps;
    uint8_t     ep_interval;
    uint8_t     channels;
    uint8_t     bit_res;
    uint32_t    sample_rate;
    bool        is_uac2;
    bool        has_freq_ctrl;
} usbh_uac_stream_cfg_t;

typedef struct {
    bool                    in_use;
    usbh_dev_t             *dev;
    uint8_t                 state;

    uint8_t                 ac_iface;
    uint8_t                 fu_ids[USBH_UAC_MAX_FU_UNITS];
    uint16_t                fu_vol_ch_mask[USBH_UAC_MAX_FU_UNITS];
    usbh_uac_vol_range_t    fu_vol_range[USBH_UAC_MAX_FU_UNITS][USBH_UAC_MAX_VOL_CHANNELS];
    usbh_uac_vol_range_t    fu_vol_range_override[USBH_UAC_MAX_FU_UNITS][USBH_UAC_MAX_VOL_CHANNELS];
    uint8_t                 fu_count;
    uint8_t                 fu_idx;

    uint8_t                 rng_fu_idx;
    uint8_t                 rng_ch;
    uint8_t                 rng_step;

    LCLSPINLOCK_t           lock;

    bool                    vol_pending;
    bool                    vol_is_percent;
    uint8_t                 vol_percent;
    uint8_t                 vol_unit_id;
    uint16_t                vol_ch_mask;
    uint8_t                 vol_next_ch;
    int16_t                 vol_q8;

    usbh_uac_stream_cfg_t   in_cfg;
    usbh_uac_stream_cfg_t   out_cfg;

    bool                    in_running;
    bool                    out_running;

    __ALIGNED(DCACHEROWSIZE) usbh_setup_t setup_pkt;
    __ALIGNED(DCACHEROWSIZE) uint8_t      ctrl_buf[DCACHEROWSIZE];
} usbh_uac_inst_t;

bool     usbh_uac_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void     usbh_uac_disconnect(usbh_dev_t *dev);
bool     usbh_uac_set_volume_range(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, int16_t min_q8, int16_t max_q8, int16_t res_q8);
bool     usbh_uac_get_volume_range(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, usbh_uac_vol_range_t *out_range);
bool     usbh_uac_set_volume(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, int16_t vol_q8);
bool     usbh_uac_set_volume_db(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, int8_t db);
bool     usbh_uac_set_volume_percent(usbh_dev_t *dev, uint8_t unit_id, uint8_t channel, uint8_t percent);
void     usbh_uac_on_rx_pcm(const uint8_t *pcm, uint32_t bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate);
uint32_t usbh_uac_on_tx_fill(uint8_t *pcm, uint32_t req_bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate);

#ifdef __cplusplus
}
#endif

#endif /* USBH_UAC_H_ */
