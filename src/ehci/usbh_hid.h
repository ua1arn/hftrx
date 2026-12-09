/*
 * usbh_hid.h
 * USB HID Host Driver (Boot Keyboard & Mouse) for EHCI/OHCI Host Stack
 */

#ifndef USBH_HID_H_
#define USBH_HID_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_HID_MAX_INSTANCES      4U
#define USBH_HID_REPORT_BUF_SIZE    64U

typedef struct {
    bool            in_use;
    usbh_dev_t     *dev;
    uint8_t         iface_num;
    uint8_t         protocol;       /* 1 = Keyboard, 2 = Mouse */
    uint8_t         intr_ep;
    uint16_t        intr_mps;
    uint8_t         intr_interval;

    int             caps_lock;
    uint8_t         prev_keys[6];

    usbh_setup_t    setup_pkt __attribute__((aligned(32)));
    uint8_t         report_buf[USBH_HID_REPORT_BUF_SIZE] __attribute__((aligned(32)));
} usbh_hid_inst_t;

/* Class driver hooks invoked by usbh_core.c */
bool usbh_hid_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_hid_disconnect(usbh_dev_t *dev);

/* Application callbacks (override if needed) */
void usbh_hid_on_key_ascii(char ch);
void usbh_hid_on_mouse_event(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);

#ifdef __cplusplus
}
#endif

#endif /* USBH_HID_H_ */
