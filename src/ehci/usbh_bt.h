/*
 * usbh_bt.h
 * USB Bluetooth HCI + ACL + SCO Host Driver for EHCI/OHCI Host Stack (Zero-Copy)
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
#define USBH_BT_SCO_PKT_STRIDE      64U     /* Max bytes per 1ms SCO frame (Alt 1..5 up to 49/64B) */
#define USBH_BT_MAX_SCO_ALTS        6U
#define USBH_BT_HCI_SCO_MAX_PKT     64U     /* Max reassembled HCI SCO packet (3B hdr + 60B payload) */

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
	uint16_t            sco_handle;         /* 12-bit Connection Handle for 3-byte HCI SCO header */
	uint32_t            sco_sample_rate;    /* 8000 or 16000 Hz */
	bool                sco_rx_enable;      /* true: push SCO IN to vtable_rx; false: ignore SCO IN */
	const buf_vtable_t * vtable_tx;         // in  (radio -> BT)
	const buf_vtable_t * vtable_rx;         // out (BT -> radio)

    /* Transfer state flags */
    volatile bool       cmd_busy;
    volatile bool       acl_tx_busy;
    bool                sco_running;

    /* Framed SCO DMA ring indices */
    uint8_t             sco_tx_ring_idx;
    uint8_t             sco_rx_ring_idx;

    /* Stream fragmentation / reassembly buffers for HCI SCO packets over 1ms USB frames */
    uint8_t             tx_hci_pkt[USBH_BT_HCI_SCO_MAX_PKT];
    uint8_t             tx_hci_len;
    uint8_t             tx_hci_off;

    uint8_t             rx_hci_pkt[USBH_BT_HCI_SCO_MAX_PKT];
    uint8_t             rx_hci_off;
    uint8_t             rx_hci_expected;

    __ALIGNED(DCACHEROWSIZE) usbh_setup_t setup_pkt;
    __ALIGNED(DCACHEROWSIZE) uint8_t      cmd_buf[320];
    __ALIGNED(DCACHEROWSIZE) uint8_t      event_buf[320];
    __ALIGNED(DCACHEROWSIZE) uint8_t      acl_rx_buf[USBH_BT_ACL_BUF_SIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t      acl_tx_buf[USBH_BT_ACL_BUF_SIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t      sco_tx_dma[USBH_BT_SCO_RING_PKTS][DCACHEROWSIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t      sco_rx_dma[USBH_BT_SCO_RING_PKTS][DCACHEROWSIZE];
} usbh_bt_inst_t;

/* Class driver hooks invoked by usbh_core.c */
bool     usbh_bt_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void     usbh_bt_disconnect(usbh_dev_t *dev);

/* Host Bluetooth HCI Transport API (for BTstack) */
bool     usbh_bt_is_ready(void);
bool     usbh_bt_can_send_cmd(void);
bool     usbh_bt_send_cmd(const uint8_t *cmd, uint16_t len);
bool     usbh_bt_can_send_acl(void);
bool     usbh_bt_send_acl(const uint8_t *acl, uint16_t len);
bool usbh_bt_set_sco_alt(uint8_t alt_setting, uint32_t sample_rate, bool rx_enable);
bool usbh_bt_configure_sco(uint16_t sco_handle, uint32_t sample_rate, bool rx_enable, uint8_t num_connections);
void     usbh_bt_on_handle_disconnected(uint16_t handle);

/* Upper Bluetooth stack callbacks (implemented in hci_transport_h2_usbh.c) */
void     usbh_bt_on_attached(usbh_dev_t *dev);
void     usbh_bt_on_detached(void);
void     usbh_bt_on_cmd_sent(void);
void     usbh_bt_on_acl_sent(void);
void     usbh_bt_on_hci_event(const uint8_t *evt, uint32_t len);
void     usbh_bt_on_acl_rx(const uint8_t *acl, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* USBH_BT_H_ */
