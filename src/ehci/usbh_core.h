/*
 * usbh_core.h
 * USB Host Core Enumeration & Class Driver Dispatcher
 */

#ifndef USBH_CORE_H_
#define USBH_CORE_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_MAX_CFG_DESC_SIZE  512U

/* Entry points invoked by usbh_hcd.c and usbh_hub.c */
void usbh_core_on_device_attached(usbh_dev_t *dev);
void usbh_core_on_device_detached(usbh_dev_t *dev);

/* Weak class driver hooks (implemented by usbh_hub, usbh_uac, usbh_bt, usbh_hid) */
bool usbh_hub_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_hub_disconnect(usbh_dev_t *dev);

bool usbh_uac_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_uac_disconnect(usbh_dev_t *dev);

bool usbh_bt_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_bt_disconnect(usbh_dev_t *dev);

bool usbh_hid_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_hid_disconnect(usbh_dev_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* USBH_CORE_H_ */
