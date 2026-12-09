/*
 * usbh_bt.h
 * USB Bluetooth HCI + ACL + SCO Host Driver for EHCI/OHCI Host Stack
 */

#ifndef USBH_BT_H_
#define USBH_BT_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_BT_MAX_INSTANCES       1U
#define USBH_BT_EVENT_BUF_SIZE      260U
#define USBH_BT_ACL_BUF_SIZE        1024U
#define USBH_BT_SCO_RING_PKTS       8U
#define USBH_BT_SCO_PKT_STRIDE      64U     /* Max bytes per 1ms SCO frame (Alt 1..5 up to 49/60B) */
#define USBH_BT_MAX_SCO_ALTS        6U

typedef struct {
    bool        valid;
    uint8_t     alt_setting;
    uint16_t    in_mps;
    uint16_t    out_mps;
    uint8_t     interval;
} usbh_bt_sco_alt_t;

typedef struct {
    bool                in_use;
    usbh_dev_t         *dev;

    /* Interface numbers */
    uint8_t             ctrl_iface;
    uint8_t             sco_iface;

    /* Endpoint addresses & parameters */
    uint8_t             intr_ep;
    uint16_t            intr_mps;
    uint8_t             intr_interval;

    uint8_t             bulk_in_ep;
    uint8_t             bulk_out_ep;

    uint8_t             sco_in_ep;
    uint8_t             sco_out_ep;
    usbh_bt_sco_alt_t   sco_alts[USBH_BT_MAX_SCO_ALTS];
    uint8_t             active_sco_alt;
    uint8_t             pending_sco_alt;

    /* Transfer state flags */
    volatile bool       cmd_busy;
    volatile bool       acl_tx_busy;
    bool                sco_running;

    /* Hardware DMA-aligned buffers */
    usbh_setup_t        setup_pkt __attribute__((aligned(32)));
    uint8_t             cmd_buf[260] __attribute__((aligned(32)));
    uint8_t             event_buf[USBH_BT_EVENT_BUF_SIZE] __attribute__((aligned(32)));
    uint8_t             acl_rx_buf[USBH_BT_ACL_BUF_SIZE] __attribute__((aligned(32)));
    uint8_t             acl_tx_buf[USBH_BT_ACL_BUF_SIZE] __attribute__((aligned(32)));

    uint8_t             sco_rx_ring[USBH_BT_SCO_RING_PKTS * USBH_BT_SCO_PKT_STRIDE] __attribute__((aligned(64)));
    uint8_t             sco_tx_ring[USBH_BT_SCO_RING_PKTS * USBH_BT_SCO_PKT_STRIDE] __attribute__((aligned(64)));
} usbh_bt_inst_t;

/* Class driver hooks invoked by usbh_core.c */
bool usbh_bt_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_bt_disconnect(usbh_dev_t *dev);

/* Host Bluetooth HCI Transport API (for BT stack / BTstack / LwIP-BT) */
bool usbh_bt_is_ready(void);
bool usbh_bt_send_cmd(const uint8_t *cmd, uint16_t len);
bool usbh_bt_can_send_acl(void);
bool usbh_bt_send_acl(const uint8_t *acl, uint16_t len);
bool usbh_bt_set_sco_alt(uint8_t alt_setting);

/* Upper Bluetooth stack callbacks (override in BT stack glue layer) */
void     usbh_bt_on_attached(usbh_dev_t *dev);
void     usbh_bt_on_detached(void);
void     usbh_bt_on_hci_event(const uint8_t *evt, uint32_t len);
void     usbh_bt_on_acl_rx(const uint8_t *acl, uint32_t len);
void     usbh_bt_on_sco_rx(const uint8_t *pcm, uint32_t len);
uint32_t usbh_bt_on_sco_tx_fill(uint8_t *pcm, uint32_t req_len);

#ifdef __cplusplus
}
#endif

#endif /* USBH_BT_H_ */
