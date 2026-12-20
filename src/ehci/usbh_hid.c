/*
 * usbh_hid.c
 * USB HID Host Implementation (Boot Keyboard, Mouse & Consumer Control)
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
#include "clocks.h"
#include "usbh_hid.h"
#include "formats.h"
#include <string.h>

#define USB_CLASS_HID               0x03U
#define HID_SUBCLASS_NONE           0x00U
#define HID_SUBCLASS_BOOT           0x01U
#define HID_PROTO_NONE              0x00U
#define HID_PROTO_KEYBOARD          0x01U
#define HID_PROTO_MOUSE             0x02U
#define HID_PROTO_CONSUMER          0xFFU

#define HID_REQ_SET_REPORT          0x09U
#define HID_REQ_SET_IDLE            0x0AU
#define HID_REQ_SET_PROTOCOL        0x0BU

#define HID_PROTOCOL_BOOT           0x00U
#define HID_PROTOCOL_REPORT         0x01U
#define HID_REPORT_TYPE_OUTPUT      0x02U

typedef enum {
    HID_INIT_DONE = 0,
    HID_INIT_WAIT_SET_PROTOCOL,
    HID_INIT_WAIT_SET_IDLE
} hid_init_step_t;

static usbh_hid_inst_t g_hid_pool[USBH_HID_MAX_INSTANCES];
static hid_init_step_t g_hid_init_step[USBH_HID_MAX_INSTANCES];
static bool            g_hid_led_dirty[USBH_HID_MAX_INSTANCES];

/* USB HID Keyboard Usage ID to ASCII Mapping Table [Normal, Shift] */
static const uint8_t hid_to_ascii[256][2] =
{
    [0x04] = { 'a', 'A' }, [0x05] = { 'b', 'B' }, [0x06] = { 'c', 'C' }, [0x07] = { 'd', 'D' },
    [0x08] = { 'e', 'E' }, [0x09] = { 'f', 'F' }, [0x0A] = { 'g', 'G' }, [0x0B] = { 'h', 'H' },
    [0x0C] = { 'i', 'I' }, [0x0D] = { 'j', 'J' }, [0x0E] = { 'k', 'K' }, [0x0F] = { 'l', 'L' },
    [0x10] = { 'm', 'M' }, [0x11] = { 'n', 'N' }, [0x12] = { 'o', 'O' }, [0x13] = { 'p', 'P' },
    [0x14] = { 'q', 'Q' }, [0x15] = { 'r', 'R' }, [0x16] = { 's', 'S' }, [0x17] = { 't', 'T' },
    [0x18] = { 'u', 'U' }, [0x19] = { 'v', 'V' }, [0x1A] = { 'w', 'W' }, [0x1B] = { 'x', 'X' },
    [0x1C] = { 'y', 'Y' }, [0x1D] = { 'z', 'Z' }, [0x1E] = { '1', '!' }, [0x1F] = { '2', '@' },
    [0x20] = { '3', '#' }, [0x21] = { '4', '$' }, [0x22] = { '5', '%' }, [0x23] = { '6', '^' },
    [0x24] = { '7', '&' }, [0x25] = { '8', '*' }, [0x26] = { '9', '(' }, [0x27] = { '0', ')' },
    [0x28] = { '\n', '\n' }, [0x29] = { 27, 27 }, [0x2A] = { '\b', '\b' }, [0x2B] = { '\t', '\t' },
    [0x2C] = { ' ', ' ' }, [0x2D] = { '-', '_' }, [0x2E] = { '=', '+' }, [0x2F] = { '[', '{' },
    [0x30] = { ']', '}' }, [0x31] = { '\\', '|' }, [0x32] = { '#', '~' }, [0x33] = { ';', ':' },
    [0x34] = { '\'', '"' }, [0x35] = { '`', '~' }, [0x36] = { ',', '<' }, [0x37] = { '.', '>' },
    [0x38] = { '/', '?' }, [0x54] = { '/', '/' }, [0x55] = { '*', '*' }, [0x56] = { '-', '-' },
    [0x57] = { '+', '+' }, [0x58] = { '\n', '\n' }, [0x59] = { '1', '1' }, [0x5A] = { '2', '2' },
    [0x5B] = { '3', '3' }, [0x5C] = { '4', '4' }, [0x5D] = { '5', '5' }, [0x5E] = { '6', '6' },
    [0x5F] = { '7', '7' }, [0x60] = { '8', '8' }, [0x61] = { '9', '9' }, [0x62] = { '0', '0' },
    [0x63] = { '.', '.' }
};

__attribute__((weak)) void usbh_hid_on_key_ascii(char ch)
{
    appsendchar(ch);
}

__attribute__((weak)) void usbh_hid_on_key_event(uint8_t modifier, uint8_t keycode, bool pressed, char ascii)
{
    (void) modifier;
    (void) keycode;
    (void) pressed;
    (void) ascii;
    PRINTF("USBH Keyboard: modifier=0x%02X, keycode=0x%02X, pressed=0x%02X, ascii=0x%02X\n", (unsigned) modifier, (unsigned) keycode, (unsigned) pressed, (unsigned) ascii);
}

__attribute__((weak)) void usbh_hid_on_mouse_event(uint8_t buttons, int8_t dx,
        int8_t dy, int8_t wheel)
{
    const char l = (buttons & 0x01U) ? 'L' : '-';
    const char r = (buttons & 0x02U) ? 'R' : '-';
    const char m = (buttons & 0x04U) ? 'M' : '-';
    PRINTF("USBH Mouse: %c%c%c dx=%d dy=%d wh=%d\n", l, m, r, (int) dx,
            (int) dy, (int) wheel);
}

__attribute__((weak)) void usbh_hid_on_consumer_report(const uint8_t *rep,
        uint32_t len)
{
    if (rep != NULL && len > 0)
    {
        PRINTF("USBH HID Consumer: len=%lu data[0..1]=%02X %02X\n",
                (unsigned long) len, (unsigned) rep[0],
                (unsigned) ((len > 1U) ? rep[1] : 0U));
    }
}

static bool hid_is_lock_or_non_repeatable(uint8_t keycode)
{
    /* Caps Lock (0x39), Scroll Lock (0x47), Num Lock (0x53), Pause (0x48), PrintScreen (0x46) */
    return (keycode == 0x39U || keycode == 0x47U || keycode == 0x53U
            || keycode == 0x48U || keycode == 0x46U);
}

static char hid_code_to_ascii(uint8_t hid_code, uint8_t modifier, uint8_t leds)
{
    const int is_shift = ((modifier & 0x02U) || (modifier & 0x20U)) ? 1 : 0;
    const int is_ctrl = ((modifier & 0x01U) || (modifier & 0x10U)) ? 1 : 0;
    const int caps_lock = (leds & USBH_HID_LED_CAPS_LOCK) ? 1 : 0;
    const int num_lock = (leds & USBH_HID_LED_NUM_LOCK) ? 1 : 0;

    if (hid_code >= 0x59U && hid_code <= 0x63U && !num_lock)
    {
        return 0;
    }

    const char normal_char = (char) hid_to_ascii[hid_code][0];
    const char shift_char = (char) hid_to_ascii[hid_code][1];
    if (normal_char == 0)
    {
        return 0;
    }

    const int is_alpha = (hid_code >= 0x04U && hid_code <= 0x1DU) ? 1 : 0;
    if (is_ctrl)
    {
        if (is_alpha)
        {
            return (char) (hid_code - 3U);
        }
        switch (hid_code)
        {
        case 0x24U:
            return 0x1E;
        case 0x2DU:
            return 0x1F;
        case 0x2FU:
            return 0x1B;
        case 0x30U:
            return 0x1D;
        case 0x31U:
            return 0x1C;
        default:
            return 0;
        }
    }

    if (is_alpha)
    {
        return (caps_lock ^ is_shift) ? shift_char : normal_char;
    }
    return is_shift ? shift_char : normal_char;
}

static bool hid_key_in_list(const uint8_t *list, uint8_t keycode)
{
    for (uint8_t i = 0; i < 6U; i++)
    {
        if (list[i] == keycode)
        {
            return true;
        }
    }
    return false;
}

static void hid_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr,
        usbh_xfer_status_t status, uint32_t actual_len, void *ctx);

static void hid_pump_ctrl(usbh_dev_t *dev)
{
    if (dev == NULL || !dev->connected)
    {
        return;
    }

    for (uint32_t i = 0; i < USBH_HID_MAX_INSTANCES; i++)
    {
        usbh_hid_inst_t *const hid = &g_hid_pool[i];
        if (!hid->in_use || hid->dev != dev)
        {
            continue;
        }

        if (g_hid_init_step[i] == HID_INIT_WAIT_SET_PROTOCOL)
        {
            memset(&hid->setup_pkt, 0, sizeof(hid->setup_pkt));
            hid->setup_pkt.bmRequestType = 0x21U;
            hid->setup_pkt.bRequest      = HID_REQ_SET_PROTOCOL;
            hid->setup_pkt.wValue        = HID_PROTOCOL_BOOT;
            hid->setup_pkt.wIndex        = hid->iface_num;
            hid->setup_pkt.wLength       = 0U;
            usbh_control_xfer(dev, &hid->setup_pkt, NULL, 0U, hid_ctrl_cb, hid);
            return;
        }
        else if (g_hid_init_step[i] == HID_INIT_WAIT_SET_IDLE)
        {
            memset(&hid->setup_pkt, 0, sizeof(hid->setup_pkt));
            hid->setup_pkt.bmRequestType = 0x21U;
            hid->setup_pkt.bRequest      = HID_REQ_SET_IDLE;
            hid->setup_pkt.wValue        = 0x0000U;
            hid->setup_pkt.wIndex        = hid->iface_num;
            hid->setup_pkt.wLength       = 0U;
            usbh_control_xfer(dev, &hid->setup_pkt, NULL, 0U, hid_ctrl_cb, hid);
            return;
        }
        else if (g_hid_led_dirty[i])
        {
            g_hid_led_dirty[i] = false;
            hid->led_buf[0] = hid->leds;
            memset(&hid->setup_pkt, 0, sizeof(hid->setup_pkt));
            hid->setup_pkt.bmRequestType = 0x21U;
            hid->setup_pkt.bRequest      = HID_REQ_SET_REPORT;
            hid->setup_pkt.wValue        = (uint16_t) ((HID_REPORT_TYPE_OUTPUT << 8) | 0x00U);
            hid->setup_pkt.wIndex        = hid->iface_num;
            hid->setup_pkt.wLength       = 1U;
            usbh_control_xfer(dev, &hid->setup_pkt, hid->led_buf, 1U, hid_ctrl_cb, hid);
            return;
        }
    }
}

static void hid_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr,
        usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void) ep_addr;
    (void) status;
    (void) actual_len;
    usbh_hid_inst_t *const hid = (usbh_hid_inst_t*) ctx;
    if (hid == NULL || !hid->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    const uint32_t idx = (uint32_t) (hid - g_hid_pool);
    if (idx >= USBH_HID_MAX_INSTANCES)
    {
        return;
    }

    if (g_hid_init_step[idx] == HID_INIT_WAIT_SET_PROTOCOL)
    {
        g_hid_init_step[idx] = HID_INIT_WAIT_SET_IDLE;
    }
    else if (g_hid_init_step[idx] == HID_INIT_WAIT_SET_IDLE)
    {
        g_hid_init_step[idx] = HID_INIT_DONE;
    }

    hid_pump_ctrl(dev);
}

static bool hid_is_ctrl_busy(usbh_dev_t *dev)
{
    for (uint32_t i = 0; i < USBH_HID_MAX_INSTANCES; i++)
    {
        if (g_hid_pool[i].in_use && g_hid_pool[i].dev == dev)
        {
            if (g_hid_init_step[i] != HID_INIT_DONE || g_hid_led_dirty[i])
            {
                return true;
            }
        }
    }
    return false;
}

static void hid_schedule_led_update(usbh_hid_inst_t *hid)
{
    const uint32_t idx = (uint32_t) (hid - g_hid_pool);
    if (idx >= USBH_HID_MAX_INSTANCES || hid->dev == NULL)
    {
        return;
    }
    const bool was_busy = hid_is_ctrl_busy(hid->dev);
    g_hid_led_dirty[idx] = true;
    if (!was_busy)
    {
        hid_pump_ctrl(hid->dev);
    }
}

static void hid_process_kbd_report(usbh_hid_inst_t *hid, const uint8_t *rep,
        uint32_t len)
{
    if (len < 8U)
    {
        return;
    }

    const uint8_t modifier = rep[0];
    const uint8_t *const keys = &rep[2];
    bool leds_changed = false;

    /* 1. Обработка отпущенных клавиш */
    for (uint8_t i = 0; i < 6U; i++)
    {
        const uint8_t prev_code = hid->prev_keys[i];
        if (prev_code != 0 && !hid_key_in_list(keys, prev_code))
        {
            if (prev_code == hid->repeat_key)
            {
                hid->repeat_key = 0U;
                hid->repeat_timer_ms = 0U;
                hid->repeat_active = false;
            }
            const char ch = hid_code_to_ascii(prev_code, modifier, hid->leds);
            usbh_hid_on_key_event(modifier, prev_code, false, ch);
        }
    }

    /* Обновляем модификаторы для текущей повторяемой клавиши, если она всё ещё удерживается */
    if (hid->repeat_key != 0)
    {
        if (hid_key_in_list(keys, hid->repeat_key))
        {
            hid->repeat_mod = modifier;
        }
        else
        {
            hid->repeat_key = 0U;
            hid->repeat_timer_ms = 0U;
            hid->repeat_active = false;
        }
    }

    /* 2. Обработка вновь нажатых клавиш */
    for (uint8_t i = 0; i < 6U; i++)
    {
        const uint8_t code = keys[i];
        if (code != 0 && !hid_key_in_list(hid->prev_keys, code))
        {
            if (code == 0x39U) /* Caps Lock */
            {
                hid->leds ^= USBH_HID_LED_CAPS_LOCK;
                leds_changed = true;
            }
            else if (code == 0x53U) /* Num Lock */
            {
                hid->leds ^= USBH_HID_LED_NUM_LOCK;
                leds_changed = true;
            }
            else if (code == 0x47U) /* Scroll Lock */
            {
                hid->leds ^= USBH_HID_LED_SCROLL_LOCK;
                leds_changed = true;
            }

            if (!hid_is_lock_or_non_repeatable(code))
            {
                hid->repeat_key = code;
                hid->repeat_mod = modifier;
                hid->repeat_timer_ms = 0U;
                hid->repeat_active = false;
            }

            const char ch = hid_code_to_ascii(code, modifier, hid->leds);
            usbh_hid_on_key_event(modifier, code, true, ch);
            if (ch != 0)
            {
                usbh_hid_on_key_ascii(ch);
            }
        }
    }

    memcpy(hid->prev_keys, keys, 6U);

    if (leds_changed)
    {
        hid_schedule_led_update(hid);
    }
}

void usbh_hid_tick(uint32_t elapsed_ms)
{
    if (elapsed_ms == 0U)
    {
        return;
    }

    for (uint32_t i = 0; i < USBH_HID_MAX_INSTANCES; i++)
    {
        usbh_hid_inst_t *const hid = &g_hid_pool[i];
        if (!hid->in_use || hid->dev == NULL || !hid->dev->connected)
        {
            continue;
        }
        if (hid->protocol != HID_PROTO_KEYBOARD || hid->repeat_key == 0U)
        {
            continue;
        }

        uint32_t next_time = (uint32_t) hid->repeat_timer_ms + elapsed_ms;
        const uint16_t threshold = hid->repeat_active ?
                USBH_HID_REPEAT_RATE_MS : USBH_HID_REPEAT_DELAY_MS;

        if (next_time >= threshold)
        {
            hid->repeat_active = true;
            hid->repeat_timer_ms = (uint16_t) (next_time % USBH_HID_REPEAT_RATE_MS);

            const char ch = hid_code_to_ascii(hid->repeat_key, hid->repeat_mod, hid->leds);
            usbh_hid_on_key_event(hid->repeat_mod, hid->repeat_key, true, ch);
            if (ch != 0)
            {
                usbh_hid_on_key_ascii(ch);
            }
        }
        else
        {
            hid->repeat_timer_ms = (uint16_t) next_time;
        }
    }
}

static void hid_process_mouse_report(const uint8_t *rep, uint32_t len)
{
    if (len < 3U)
    {
        return;
    }
    const uint8_t buttons = rep[0];
    const int8_t dx = (int8_t) rep[1];
    const int8_t dy = (int8_t) rep[2];
    const int8_t wheel = (len >= 4U) ? (int8_t) rep[3] : 0;
    usbh_hid_on_mouse_event(buttons, dx, dy, wheel);
}

static void hid_intr_cb(usbh_dev_t *dev, uint8_t ep_addr,
        usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void) ep_addr;
    usbh_hid_inst_t *const hid = (usbh_hid_inst_t*) ctx;
    if (hid == NULL || !hid->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    if (status == USBH_XFER_OK && actual_len > 0)
    {
        if (hid->protocol == HID_PROTO_KEYBOARD)
        {
            hid_process_kbd_report(hid, hid->report_buf, actual_len);
        }
        else if (hid->protocol == HID_PROTO_MOUSE)
        {
            hid_process_mouse_report(hid->report_buf, actual_len);
        }
        else if (hid->protocol == HID_PROTO_CONSUMER)
        {
            usbh_hid_on_consumer_report(hid->report_buf, actual_len);
        }
    }

    const uint16_t req_len =
            (hid->intr_mps > USBH_HID_REPORT_BUF_SIZE) ?
                    USBH_HID_REPORT_BUF_SIZE : hid->intr_mps;
    usbh_intr_xfer(dev, hid->intr_ep, hid->intr_mps, hid->intr_interval,
            hid->report_buf, req_len, hid_intr_cb, hid);
}

bool usbh_hid_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    if (dev == NULL || cfg_desc == NULL)
    {
        return false;
    }

    bool in_hid_ifc = false;
    uint8_t cur_ifc = 0;
    uint8_t cur_proto = 0;
    bool cur_is_boot = false;
    bool any_added = false;

    uint16_t pos = 0;
    while (pos + 2U <= cfg_len)
    {
        const uint8_t bLength = cfg_desc[pos];
        const uint8_t bType = cfg_desc[pos + 1U];
        if (bLength < 2U || (pos + bLength) > cfg_len)
        {
            break;
        }

        if (bType == 0x04U && bLength >= 9U) /* Interface Descriptor */
        {
            const uint8_t bIfcNum = cfg_desc[pos + 2U];
            const uint8_t bAltSet = cfg_desc[pos + 3U];
            const uint8_t bIfcClass = cfg_desc[pos + 5U];
            const uint8_t bIfcSub = cfg_desc[pos + 6U];
            const uint8_t bIfcProto = cfg_desc[pos + 7U];

            const bool is_boot_hid = (bIfcSub == HID_SUBCLASS_BOOT)
                    && (bIfcProto == HID_PROTO_KEYBOARD
                            || bIfcProto == HID_PROTO_MOUSE);
            const bool is_consumer = (bIfcSub == HID_SUBCLASS_NONE
                    && bIfcProto == HID_PROTO_NONE);

            in_hid_ifc = (bAltSet == 0 && bIfcClass == USB_CLASS_HID
                    && (is_boot_hid || is_consumer));
            cur_ifc = bIfcNum;
            cur_proto = is_boot_hid ? bIfcProto : HID_PROTO_CONSUMER;
            cur_is_boot = is_boot_hid;
        }
        else if (in_hid_ifc && bType == 0x05U && bLength >= 7U) /* Endpoint Descriptor */
        {
            const uint8_t ep_addr = cfg_desc[pos + 2U];
            const uint8_t bm_attr = cfg_desc[pos + 3U] & 0x03U;
            const uint16_t raw_mps = ((uint16_t) cfg_desc[pos + 4U]
                    | ((uint16_t) cfg_desc[pos + 5U] << 8)) & 0x07FFU;
            const uint8_t interval = cfg_desc[pos + 6U];

            if ((ep_addr & 0x80U) && bm_attr == 0x03U) /* Interrupt IN */
            {
                usbh_hid_inst_t *hid = NULL;
                uint32_t hid_idx = 0;
                for (uint32_t i = 0; i < USBH_HID_MAX_INSTANCES; i++)
                {
                    if (!g_hid_pool[i].in_use)
                    {
                        hid = &g_hid_pool[i];
                        hid_idx = i;
                        break;
                    }
                }
                if (hid != NULL)
                {
                    memset(hid, 0, sizeof(*hid));
                    hid->in_use = true;
                    hid->dev = dev;
                    hid->iface_num = cur_ifc;
                    hid->protocol = cur_proto;
                    hid->intr_ep = ep_addr;
                    hid->intr_mps = raw_mps;
                    hid->intr_interval = interval;

                    if (cur_proto == HID_PROTO_KEYBOARD)
                    {
                        hid->leds = USBH_HID_LED_NUM_LOCK;
                        g_hid_led_dirty[hid_idx] = true;
                    }
                    else
                    {
                        g_hid_led_dirty[hid_idx] = false;
                    }

                    if (dev->hid_ctx == NULL)
                    {
                        dev->hid_ctx = hid;
                    }

                    g_hid_init_step[hid_idx] = cur_is_boot ?
                            HID_INIT_WAIT_SET_PROTOCOL : HID_INIT_WAIT_SET_IDLE;

                    PRINTF("USBH HID: Probed addr=%u ifc=%u proto=0x%02X ep=0x%02X mps=%u\n",
                            (unsigned) dev->dev_addr, (unsigned) cur_ifc,
                            (unsigned) cur_proto, (unsigned) ep_addr,
                            (unsigned) raw_mps);

                    const uint16_t req_len =
                            (hid->intr_mps > USBH_HID_REPORT_BUF_SIZE) ?
                                    USBH_HID_REPORT_BUF_SIZE : hid->intr_mps;
                    usbh_intr_xfer(dev, hid->intr_ep, hid->intr_mps,
                            hid->intr_interval, hid->report_buf, req_len,
                            hid_intr_cb, hid);

                    any_added = true;
                }
                in_hid_ifc = false;
            }
        }
        pos = (uint16_t) (pos + bLength);
    }

    if (any_added)
    {
        hid_pump_ctrl(dev);
    }

    return any_added;
}

void usbh_hid_disconnect(usbh_dev_t *dev)
{
    if (dev == NULL)
    {
        return;
    }
    for (uint32_t i = 0; i < USBH_HID_MAX_INSTANCES; i++)
    {
        if (g_hid_pool[i].in_use && g_hid_pool[i].dev == dev)
        {
            g_hid_pool[i].in_use = false;
            g_hid_pool[i].dev = NULL;
            g_hid_init_step[i] = HID_INIT_DONE;
            g_hid_led_dirty[i] = false;
        }
    }
    dev->hid_ctx = NULL;
}
#endif
