/*
 * usbh_hid.h
 * USB HID Host Driver (Boot Keyboard, Mouse & Consumer Control) for EHCI/OHCI Host Stack
 */

#ifndef USBH_HID_H_
#define USBH_HID_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_HID_MAX_INSTANCES      4U
#define USBH_HID_REPORT_BUF_SIZE    64U

/* Keyboard Typematic (auto-repeat) timing in milliseconds */
#define USBH_HID_REPEAT_DELAY_MS    500U
#define USBH_HID_REPEAT_RATE_MS     40U

/* HID Keyboard LED bitmasks (Output Report byte 0) */
#define USBH_HID_LED_NUM_LOCK       0x01U
#define USBH_HID_LED_CAPS_LOCK      0x02U
#define USBH_HID_LED_SCROLL_LOCK    0x04U

typedef struct {
    bool            in_use;
    usbh_dev_t     *dev;
    uint8_t         iface_num;
    uint8_t         protocol;       /* 1 = Keyboard, 2 = Mouse, 0xFF = Consumer */
    uint8_t         intr_ep;
    uint16_t        intr_mps;
    uint8_t         intr_interval;

    uint8_t         leds;           /* Bitmask: USBH_HID_LED_* */
    uint8_t         prev_keys[6];

    /* Auto-repeat state */
    uint8_t         repeat_key;
    uint8_t         repeat_mod;
    uint16_t        repeat_timer_ms;
    bool            repeat_active;

    __ALIGNED(DCACHEROWSIZE) usbh_setup_t setup_pkt;
    __ALIGNED(DCACHEROWSIZE) uint8_t      report_buf[DCACHEROWSIZE];
    __ALIGNED(DCACHEROWSIZE) uint8_t      led_buf[DCACHEROWSIZE];
} usbh_hid_inst_t;

/* Class driver hooks invoked by usbh_core.c */
bool usbh_hid_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_hid_disconnect(usbh_dev_t *dev);

/* Periodic tick for keyboard auto-repeat (call from 1ms..20ms timer/main loop) */
void usbh_hid_tick(uint32_t elapsed_ms);

/* Application callbacks (weak, override if needed) */
void usbh_hid_on_key_ascii(char ch);
void usbh_hid_on_key_event(uint8_t modifier, uint8_t keycode, bool pressed, char ascii);
void usbh_hid_on_mouse_event(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);
void usbh_hid_on_consumer_report(const uint8_t *rep, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* USBH_HID_H_ */
