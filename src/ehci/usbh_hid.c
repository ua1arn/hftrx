/*
 * usbh_hid.c
 * USB HID Host Implementation (Boot Keyboard & Mouse)
 */

#include "hardware.h"
#include "clocks.h"
#include "usbh_hid.h"
#include "formats.h"
#include <string.h>

#define USB_CLASS_HID               0x03U
#define HID_SUBCLASS_BOOT           0x01U
#define HID_PROTO_KEYBOARD          0x01U
#define HID_PROTO_MOUSE             0x02U

#define HID_REQ_SET_IDLE            0x0AU
#define HID_REQ_SET_PROTOCOL        0x0BU

static usbh_hid_inst_t g_hid_pool[USBH_HID_MAX_INSTANCES];

/* USB HID Keyboard Usage ID to ASCII Mapping Table [Normal, Shift] */
static const uint8_t hid_to_ascii[256][2] = {
    [0x04] = {'a',  'A'},  [0x05] = {'b',  'B'},  [0x06] = {'c',  'C'},  [0x07] = {'d',  'D'},
    [0x08] = {'e',  'E'},  [0x09] = {'f',  'F'},  [0x0A] = {'g',  'G'},  [0x0B] = {'h',  'H'},
    [0x0C] = {'i',  'I'},  [0x0D] = {'j',  'J'},  [0x0E] = {'k',  'K'},  [0x0F] = {'l',  'L'},
    [0x10] = {'m',  'M'},  [0x11] = {'n',  'N'},  [0x12] = {'o',  'O'},  [0x13] = {'p',  'P'},
    [0x14] = {'q',  'Q'},  [0x15] = {'r',  'R'},  [0x16] = {'s',  'S'},  [0x17] = {'t',  'T'},
    [0x18] = {'u',  'U'},  [0x19] = {'v',  'V'},  [0x1A] = {'w',  'W'},  [0x1B] = {'x',  'X'},
    [0x1C] = {'y',  'Y'},  [0x1D] = {'z',  'Z'},
    [0x1E] = {'1',  '!'},  [0x1F] = {'2',  '@'},  [0x20] = {'3',  '#'},  [0x21] = {'4',  '$'},
    [0x22] = {'5',  '%'},  [0x23] = {'6',  '^'},  [0x24] = {'7',  '&'},  [0x25] = {'8',  '*'},
    [0x26] = {'9',  '('},  [0x27] = {'0',  ')'},
    [0x28] = {'\n', '\n'}, [0x29] = {27,   27},   [0x2A] = {'\b', '\b'}, [0x2B] = {'\t', '\t'},
    [0x2C] = {' ',  ' '},  [0x2D] = {'-',  '_'},  [0x2E] = {'=',  '+'},  [0x2F] = {'[',  '{'},
    [0x30] = {']',  '}'},  [0x31] = {'\\', '|'},  [0x32] = {'#',  '~'},  [0x33] = {';',  ':'},
    [0x34] = {'\'', '"'},  [0x35] = {'`',  '~'},  [0x36] = {',',  '<'},  [0x37] = {'.',  '>'},
    [0x38] = {'/',  '?'},
    [0x54] = {'/',  '/'},  [0x55] = {'*',  '*'},  [0x56] = {'-',  '-'},  [0x57] = {'+',  '+'},
    [0x58] = {'\n', '\n'}, [0x59] = {'1',  '1'},  [0x5A] = {'2',  '2'},  [0x5B] = {'3',  '3'},
    [0x5C] = {'4',  '4'},  [0x5D] = {'5',  '5'},  [0x5E] = {'6',  '6'},  [0x5F] = {'7',  '7'},
    [0x60] = {'8',  '8'},  [0x61] = {'9',  '9'},  [0x62] = {'0',  '0'},  [0x63] = {'.',  '.'}
};

__attribute__((weak)) void usbh_hid_on_key_ascii(char ch)
{
    appsendchar(ch);
}

__attribute__((weak)) void usbh_hid_on_mouse_event(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel)
{
    const char l = (buttons & 0x01U) ? 'L' : '-';
    const char r = (buttons & 0x02U) ? 'R' : '-';
    const char m = (buttons & 0x04U) ? 'M' : '-';
    PRINTF("USBH Mouse: %c%c%c dx=%d dy=%d wh=%d\n", l, m, r, (int)dx, (int)dy, (int)wheel);
}

static char hid_code_to_ascii(uint8_t hid_code, uint8_t modifier, int caps_lock)
{
    const int is_shift = ((modifier & 0x02U) || (modifier & 0x20U)) ? 1 : 0;
    const int is_ctrl  = ((modifier & 0x01U) || (modifier & 0x10U)) ? 1 : 0;

    const char normal_char = (char)hid_to_ascii[hid_code][0];
    const char shift_char  = (char)hid_to_ascii[hid_code][1];
    if (normal_char == 0)
    {
        return 0;
    }

    const int is_alpha = (hid_code >= 0x04U && hid_code <= 0x1DU) ? 1 : 0;
    if (is_ctrl)
    {
        if (is_alpha)
        {
            return (char)(hid_code - 3U);
        }
        switch (hid_code)
        {
            case 0x24U: return 0x1E;
            case 0x2DU: return 0x1F;
            case 0x2FU: return 0x1B;
            case 0x30U: return 0x1D;
            case 0x31U: return 0x1C;
            default:    return 0;
        }
    }

    if (is_alpha)
    {
        return (caps_lock ^ is_shift) ? shift_char : normal_char;
    }
    return is_shift ? shift_char : normal_char;
}

static bool hid_key_was_pressed(const uint8_t *prev_keys, uint8_t keycode)
{
    for (uint8_t i = 0; i < 6U; i++)
    {
        if (prev_keys[i] == keycode)
        {
            return true;
        }
    }
    return false;
}

static void hid_process_kbd_report(usbh_hid_inst_t *hid, const uint8_t *rep, uint32_t len)
{
    if (len < 8U)
    {
        return;
    }

    const uint8_t modifier = rep[0];
    const uint8_t * const keys = &rep[2];

    for (uint8_t i = 0; i < 6U; i++)
    {
        const uint8_t code = keys[i];
        if (code != 0 && !hid_key_was_pressed(hid->prev_keys, code))
        {
            if (code == 0x39U) /* Caps Lock */
            {
                hid->caps_lock = !hid->caps_lock;
            }
            const char ch = hid_code_to_ascii(code, modifier, hid->caps_lock);
            if (ch != 0)
            {
                usbh_hid_on_key_ascii(ch);
            }
        }
    }
    memcpy(hid->prev_keys, keys, 6U);
}

static void hid_process_mouse_report(const uint8_t *rep, uint32_t len)
{
    if (len < 3U)
    {
        return;
    }
    const uint8_t buttons = rep[0];
    const int8_t  dx      = (int8_t)rep[1];
    const int8_t  dy      = (int8_t)rep[2];
    const int8_t  wheel   = (len >= 4U) ? (int8_t)rep[3] : 0;
    usbh_hid_on_mouse_event(buttons, dx, dy, wheel);
}

static void hid_intr_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    usbh_hid_inst_t * const hid = (usbh_hid_inst_t *)ctx;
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
    }

    const uint16_t req_len = (hid->intr_mps > USBH_HID_REPORT_BUF_SIZE) ? USBH_HID_REPORT_BUF_SIZE : hid->intr_mps;
    usbh_intr_xfer(dev, hid->intr_ep, hid->intr_mps, hid->intr_interval,
                   hid->report_buf, req_len, hid_intr_cb, hid);
}

static void hid_set_idle_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    (void)status;
    (void)actual_len;
    usbh_hid_inst_t * const hid = (usbh_hid_inst_t *)ctx;
    if (hid == NULL || !hid->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    const uint16_t req_len = (hid->intr_mps > USBH_HID_REPORT_BUF_SIZE) ? USBH_HID_REPORT_BUF_SIZE : hid->intr_mps;
    usbh_intr_xfer(dev, hid->intr_ep, hid->intr_mps, hid->intr_interval,
                   hid->report_buf, req_len, hid_intr_cb, hid);
}

bool usbh_hid_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    if (dev == NULL || cfg_desc == NULL)
    {
        return false;
    }

    bool     in_hid_ifc = false;
    uint8_t  cur_ifc    = 0;
    uint8_t  cur_proto  = 0;
    bool     any_added  = false;

    uint16_t pos = 0;
    while (pos + 2U <= cfg_len)
    {
        const uint8_t bLength = cfg_desc[pos];
        const uint8_t bType   = cfg_desc[pos + 1U];
        if (bLength < 2U || (pos + bLength) > cfg_len)
        {
            break;
        }

        if (bType == 0x04U && bLength >= 9U) /* Interface Descriptor */
        {
            const uint8_t bIfcNum   = cfg_desc[pos + 2U];
            const uint8_t bAltSet   = cfg_desc[pos + 3U];
            const uint8_t bIfcClass = cfg_desc[pos + 5U];
            const uint8_t bIfcSub   = cfg_desc[pos + 6U];
            const uint8_t bIfcProto = cfg_desc[pos + 7U];

            in_hid_ifc = (bAltSet == 0 && bIfcClass == USB_CLASS_HID &&
                          bIfcSub == HID_SUBCLASS_BOOT &&
                          (bIfcProto == HID_PROTO_KEYBOARD || bIfcProto == HID_PROTO_MOUSE));
            cur_ifc    = bIfcNum;
            cur_proto  = bIfcProto;
        }
        else if (in_hid_ifc && bType == 0x05U && bLength >= 7U) /* Endpoint Descriptor */
        {
            const uint8_t  ep_addr  = cfg_desc[pos + 2U];
            const uint8_t  bm_attr  = cfg_desc[pos + 3U] & 0x03U;
            const uint16_t raw_mps  = ((uint16_t)cfg_desc[pos + 4U] | ((uint16_t)cfg_desc[pos + 5U] << 8)) & 0x07FFU;
            const uint8_t  interval = cfg_desc[pos + 6U];

            if ((ep_addr & 0x80U) && bm_attr == 0x03U) /* Interrupt IN */
            {
                usbh_hid_inst_t *hid = NULL;
                for (uint32_t i = 0; i < USBH_HID_MAX_INSTANCES; i++)
                {
                    if (!g_hid_pool[i].in_use)
                    {
                        hid = &g_hid_pool[i];
                        break;
                    }
                }
                if (hid != NULL)
                {
                    memset(hid, 0, sizeof(*hid));
                    hid->in_use        = true;
                    hid->dev           = dev;
                    hid->iface_num     = cur_ifc;
                    hid->protocol      = cur_proto;
                    hid->intr_ep       = ep_addr;
                    hid->intr_mps      = raw_mps;
                    hid->intr_interval = interval;
                    dev->hid_ctx       = hid;

                    /* Send SET_IDLE(0) before starting interrupt report polling */
                    hid->setup_pkt.bmRequestType = 0x21U; /* Host-to-Device, Class, Interface */
                    hid->setup_pkt.bRequest      = HID_REQ_SET_IDLE;
                    hid->setup_pkt.wValue        = 0x0000U;
                    hid->setup_pkt.wIndex        = cur_ifc;
                    hid->setup_pkt.wLength       = 0U;

                    usbh_control_xfer(dev, &hid->setup_pkt, NULL, 0U, hid_set_idle_cb, hid);
                    any_added = true;
                }
                in_hid_ifc = false;
            }
        }

        pos = (uint16_t)(pos + bLength);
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
		}
	}
	dev->hid_ctx = NULL;
}
