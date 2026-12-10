#ifndef USBH_UAC_H_
#define USBH_UAC_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_UAC_MAX_INSTANCES      2U
#define USBH_UAC_MAX_FU_UNITS       4U
#define USBH_UAC_RING_PKTS          8U
#define USBH_UAC_PKT_STRIDE         512U
#define USBH_UAC_DEFAULT_SR         48000U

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
    uint8_t                 fu_count;
    uint8_t                 fu_idx;

    usbh_uac_stream_cfg_t   in_cfg;
    usbh_uac_stream_cfg_t   out_cfg;

    bool                    in_running;
    bool                    out_running;

    /* DSP DMA buffer pool bridge state (usbhostin48 / usbhostout48) */
    uintptr_t               rx_dsp_buf;
    uint32_t                rx_dsp_pos;
    uintptr_t               tx_dsp_buf;
    uint32_t                tx_dsp_pos;

    __ALIGNED(DCACHEROWSIZE) usbh_setup_t setup_pkt;
    __ALIGNED(DCACHEROWSIZE) uint8_t      ctrl_buf[DCACHEROWSIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t      rx_ring[USBH_UAC_RING_PKTS * USBH_UAC_PKT_STRIDE];
    __ALIGNED(DCACHEROWSIZE) uint8_t      tx_ring[USBH_UAC_RING_PKTS * USBH_UAC_PKT_STRIDE];
} usbh_uac_inst_t;

bool     usbh_uac_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void     usbh_uac_disconnect(usbh_dev_t *dev);
void     usbh_uac_on_rx_pcm(const uint8_t *pcm, uint32_t bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate);
uint32_t usbh_uac_on_tx_fill(uint8_t *pcm, uint32_t req_bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate);

#ifdef __cplusplus
}
#endif

#endif /* USBH_UAC_H_ */
