/*
 * usbh_hcd_priv.h
 * Internal HCD backend interface (EHCI + Companion OHCI) for Allwinner T507-H
 */

#ifndef USBH_HCD_PRIV_H_
#define USBH_HCD_PRIV_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Root port event notifications from EHCI / OHCI backends to HCD router */
void usbh_hcd_on_root_connect(usbh_host_t *host, usbh_hcd_type_t owner, usbh_speed_t speed);
void usbh_hcd_on_root_disconnect(usbh_host_t *host, usbh_hcd_type_t owner);
void usbh_hcd_handover_to_ohci(usbh_host_t *host);
void usbh_hcd_reclaim_by_ehci(usbh_host_t *host);

/* EHCI backend API */
void usbh_ehci_init(usbh_host_t *host);
void usbh_ehci_port_power(usbh_host_t *host, bool on);
void usbh_ehci_set_port_owner_ohci(usbh_host_t *host, bool to_ohci);
void usbh_ehci_irq(usbh_host_t *host);
void usbh_ehci_poll(usbh_host_t *host);

bool usbh_ehci_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_ehci_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data, uint32_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_ehci_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_ehci_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval,
                          uint8_t *ring_buf, uint16_t pkt_stride, uint8_t num_pkts,
                          usbh_isoc_cb_t cb, void *ctx);
void usbh_ehci_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr);

/* OHCI backend API */
void usbh_ohci_init(usbh_host_t *host);
void usbh_ohci_irq(usbh_host_t *host);
void usbh_ohci_poll(usbh_host_t *host);

bool usbh_ohci_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_ohci_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data, uint32_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_ohci_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_ohci_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval,
                          uint8_t *ring_buf, uint16_t pkt_stride, uint8_t num_pkts,
                          usbh_isoc_cb_t cb, void *ctx);
void usbh_ohci_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr);

#ifdef __cplusplus
}
#endif

#endif /* USBH_HCD_PRIV_H_ */
