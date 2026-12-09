/*
 * usbh_hub.h
 * USB 2.0 Hub Class Driver (0x09) for MUSB/EHCI/OHCI Host Stack
 */

#ifndef USBH_HUB_H_
#define USBH_HUB_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_HUB_MAX_PORTS      8U
#define USBH_MAX_HUBS           2U

typedef struct {
    bool            in_use;
    usbh_dev_t     *dev;
    uint8_t         num_ports;
    uint8_t         pwr_on_2_pwr_good_ms;
    uint8_t         intr_ep;
    uint16_t        intr_mps;
    uint8_t         intr_interval;

    uint8_t         cur_init_port;
    uint8_t         active_port;
    uint8_t         step;
    uint32_t        port_status_buf;

    usbh_dev_t     *child_dev[USBH_HUB_MAX_PORTS];
    usbh_setup_t    setup_pkt __attribute__((aligned(32)));
    uint8_t         ctrl_buf[32] __attribute__((aligned(32)));
    uint8_t         intr_buf[8] __attribute__((aligned(32)));
} usbh_hub_inst_t;

bool usbh_hub_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_hub_disconnect(usbh_dev_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* USBH_HUB_H_ */
