/*
 * usbh_uac.h
 * USB Audio Class (UAC 1.0 / 2.0) Host Driver for MUSB/EHCI/OHCI Host Stack
 */

#ifndef USBH_UAC_H_
#define USBH_UAC_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_UAC_MAX_INSTANCES      2U
#define USBH_UAC_RING_PKTS          8U
#define USBH_UAC_PKT_STRIDE         256U    /* Max bytes per 1ms frame (up to 48kHz 2ch 16-bit = 192B + margin) */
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
} usbh_uac_stream_cfg_t;

typedef struct {
    bool                    in_use;
    usbh_dev_t             *dev;
    uint8_t                 state;

    usbh_uac_stream_cfg_t   in_cfg;     /* Microphone / Capture (Device -> Host) */
    usbh_uac_stream_cfg_t   out_cfg;    /* Speaker / Playback (Host -> Device) */

    bool                    in_running;
    bool                    out_running;

    usbh_setup_t            setup_pkt __attribute__((aligned(32)));
    uint8_t                 ctrl_buf[8] __attribute__((aligned(32)));

    uint8_t                 rx_ring[USBH_UAC_RING_PKTS * USBH_UAC_PKT_STRIDE] __attribute__((aligned(64)));
    uint8_t                 tx_ring[USBH_UAC_RING_PKTS * USBH_UAC_PKT_STRIDE] __attribute__((aligned(64)));
} usbh_uac_inst_t;

/* Class driver hooks invoked by usbh_core.c */
bool usbh_uac_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_uac_disconnect(usbh_dev_t *dev);

/* Application audio bridge hooks (override in audio/buffers module) */
void     usbh_uac_on_rx_pcm(const uint8_t *pcm, uint32_t bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate);
uint32_t usbh_uac_on_tx_fill(uint8_t *pcm, uint32_t req_bytes, uint8_t channels, uint8_t bit_res, uint32_t sample_rate);

#ifdef __cplusplus
}
#endif

#endif /* USBH_UAC_H_ */
