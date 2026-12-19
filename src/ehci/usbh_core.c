/*
 * usbh_core.c
 * Asynchronous USB Device Enumeration State Machine & Class Router
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
#include "clocks.h"
#include "usbh_core.h"
#include "formats.h"
#include <string.h>

typedef enum {
    ENUM_IDLE = 0,
    ENUM_GET_DEV_DESC_8,
    ENUM_SET_ADDRESS,
    ENUM_GET_DEV_DESC_18,
    ENUM_GET_CFG_DESC_9,
    ENUM_GET_CFG_DESC_FULL,
    ENUM_SET_CONFIG,
    ENUM_CONFIGURED
} usbh_enum_state_t;

typedef struct {
    bool              in_use;
    usbh_dev_t       *dev;
    usbh_enum_state_t state;
    uint8_t           assigned_addr;
    uint8_t           cfg_value;
    uint16_t          cfg_total_len;
    usbh_setup_t      setup_pkt __attribute__((aligned(32)));
    uint8_t           ctrl_buf[USBH_MAX_CFG_DESC_SIZE] __attribute__((aligned(32)));
} usbh_enum_ctx_t;

static usbh_enum_ctx_t g_enum_pool[USBH_MAX_DEVICES];
static uint8_t         g_next_dev_addr = 1U;

static usbh_enum_ctx_t *alloc_enum_ctx(usbh_dev_t *dev)
{
    for (uint32_t i = 0; i < USBH_MAX_DEVICES; i++)
    {
        if (!g_enum_pool[i].in_use)
        {
            memset(&g_enum_pool[i], 0, sizeof(usbh_enum_ctx_t));
            g_enum_pool[i].in_use = true;
            g_enum_pool[i].dev    = dev;
            return &g_enum_pool[i];
        }
    }
    return NULL;
}

static void free_enum_ctx(usbh_dev_t *dev)
{
    for (uint32_t i = 0; i < USBH_MAX_DEVICES; i++)
    {
        if (g_enum_pool[i].in_use && g_enum_pool[i].dev == dev)
        {
            g_enum_pool[i].in_use = false;
            g_enum_pool[i].dev    = NULL;
        }
    }
}

static uint8_t alloc_usb_address(usbh_host_t *host)
{
    for (uint8_t attempt = 0; attempt < 127U; attempt++)
    {
        const uint8_t cand = g_next_dev_addr++;
        if (g_next_dev_addr > 127U)
        {
            g_next_dev_addr = 1U;
        }

        bool used = false;
        for (uint8_t i = 0; i < USBH_MAX_DEVICES; i++)
        {
            if (host->devices[i].connected && host->devices[i].dev_addr == cand)
            {
                used = true;
                break;
            }
        }
        if (!used)
        {
            return cand;
        }
    }
    return 1U;
}

/* Weak default class driver stubs */
__attribute__((weak)) bool usbh_hub_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len) { (void)dev; (void)cfg_desc; (void)cfg_len; return false; }
__attribute__((weak)) void usbh_hub_disconnect(usbh_dev_t *dev) { (void)dev; }

__attribute__((weak)) bool usbh_uac_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len) { (void)dev; (void)cfg_desc; (void)cfg_len; return false; }
__attribute__((weak)) void usbh_uac_disconnect(usbh_dev_t *dev) { (void)dev; }

__attribute__((weak)) bool usbh_bt_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len) { (void)dev; (void)cfg_desc; (void)cfg_len; return false; }
__attribute__((weak)) void usbh_bt_disconnect(usbh_dev_t *dev) { (void)dev; }

__attribute__((weak)) bool usbh_hid_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len) { (void)dev; (void)cfg_desc; (void)cfg_len; return false; }
__attribute__((weak)) void usbh_hid_disconnect(usbh_dev_t *dev) { (void)dev; }

__attribute__((weak)) bool usbh_msc_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len) { (void)dev; (void)cfg_desc; (void)cfg_len; return false; }
__attribute__((weak)) void usbh_msc_disconnect(usbh_dev_t *dev) { (void)dev; }

static void enum_step_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx);

static void enum_start_step(usbh_enum_ctx_t *ectx)
{
    usbh_dev_t * const dev = ectx->dev;
    if (dev == NULL || !dev->connected)
    {
        free_enum_ctx(dev);
        return;
    }

    memset(&ectx->setup_pkt, 0, sizeof(ectx->setup_pkt));

    switch (ectx->state)
    {
        case ENUM_GET_DEV_DESC_8:
            ectx->setup_pkt.bmRequestType = 0x80U;
            ectx->setup_pkt.bRequest      = 0x06U; /* GET_DESCRIPTOR */
            ectx->setup_pkt.wValue        = (0x01U << 8);
            ectx->setup_pkt.wLength       = 8U;
            usbh_control_xfer(dev, &ectx->setup_pkt, ectx->ctrl_buf, 8U, enum_step_cb, ectx);
            break;

        case ENUM_SET_ADDRESS:
            ectx->assigned_addr           = alloc_usb_address(dev->host);
            ectx->setup_pkt.bmRequestType = 0x00U;
            ectx->setup_pkt.bRequest      = 0x05U; /* SET_ADDRESS */
            ectx->setup_pkt.wValue        = ectx->assigned_addr;
            usbh_control_xfer(dev, &ectx->setup_pkt, NULL, 0U, enum_step_cb, ectx);
            break;

        case ENUM_GET_DEV_DESC_18:
            ectx->setup_pkt.bmRequestType = 0x80U;
            ectx->setup_pkt.bRequest      = 0x06U;
            ectx->setup_pkt.wValue        = (0x01U << 8);
            ectx->setup_pkt.wLength       = 18U;
            usbh_control_xfer(dev, &ectx->setup_pkt, ectx->ctrl_buf, 18U, enum_step_cb, ectx);
            break;

        case ENUM_GET_CFG_DESC_9:
            ectx->setup_pkt.bmRequestType = 0x80U;
            ectx->setup_pkt.bRequest      = 0x06U;
            ectx->setup_pkt.wValue        = (0x02U << 8);
            ectx->setup_pkt.wLength       = 9U;
            usbh_control_xfer(dev, &ectx->setup_pkt, ectx->ctrl_buf, 9U, enum_step_cb, ectx);
            break;

        case ENUM_GET_CFG_DESC_FULL:
            ectx->setup_pkt.bmRequestType = 0x80U;
            ectx->setup_pkt.bRequest      = 0x06U;
            ectx->setup_pkt.wValue        = (0x02U << 8);
            ectx->setup_pkt.wLength       = ectx->cfg_total_len;
            usbh_control_xfer(dev, &ectx->setup_pkt, ectx->ctrl_buf, ectx->cfg_total_len, enum_step_cb, ectx);
            break;

        case ENUM_SET_CONFIG:
            ectx->setup_pkt.bmRequestType = 0x00U;
            ectx->setup_pkt.bRequest      = 0x09U; /* SET_CONFIGURATION */
            ectx->setup_pkt.wValue        = ectx->cfg_value;
            usbh_control_xfer(dev, &ectx->setup_pkt, NULL, 0U, enum_step_cb, ectx);
            break;

        default:
            break;
    }
}

static void enum_step_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    usbh_enum_ctx_t * const ectx = (usbh_enum_ctx_t *)ctx;
//    PRINTF("USBH Enum: state=%u status=%u actual=%lu\n", (unsigned)ectx->state, (unsigned)status, (unsigned long)actual_len);
    if (ectx == NULL || dev == NULL || !dev->connected)
    {
        free_enum_ctx(dev);
        return;
    }

    if (status != USBH_XFER_OK)
    {
        PRINTF("USBH: Enum failed at state %u (status=%u)\n", (unsigned)ectx->state, (unsigned)status);
        free_enum_ctx(dev);
        return;
    }

    switch (ectx->state)
    {
        case ENUM_GET_DEV_DESC_8:
            if (actual_len >= 8U && ectx->ctrl_buf[7] >= 8U)
            {
                dev->ep0_mps = ectx->ctrl_buf[7];
            }
            ectx->state = ENUM_SET_ADDRESS;
            enum_start_step(ectx);
            break;

        case ENUM_SET_ADDRESS:
            dev->dev_addr = ectx->assigned_addr;
            ectx->state   = ENUM_GET_DEV_DESC_18;
            enum_start_step(ectx);
            break;

        case ENUM_GET_DEV_DESC_18:
            if (actual_len >= 18U)
            {
                dev->dev_class    = ectx->ctrl_buf[4];
                dev->dev_subclass = ectx->ctrl_buf[5];
                dev->dev_protocol = ectx->ctrl_buf[6];
                dev->vid          = (uint16_t)ectx->ctrl_buf[8]  | ((uint16_t)ectx->ctrl_buf[9]  << 8);
                dev->pid          = (uint16_t)ectx->ctrl_buf[10] | ((uint16_t)ectx->ctrl_buf[11] << 8);
            }
            ectx->state = ENUM_GET_CFG_DESC_9;
            enum_start_step(ectx);
            break;

        case ENUM_GET_CFG_DESC_9:
            if (actual_len >= 9U)
            {
                const uint16_t total = (uint16_t)ectx->ctrl_buf[2] | ((uint16_t)ectx->ctrl_buf[3] << 8);
                ectx->cfg_value      = ectx->ctrl_buf[5];
                ectx->cfg_total_len  = (total > USBH_MAX_CFG_DESC_SIZE) ? USBH_MAX_CFG_DESC_SIZE : total;
                ectx->state          = ENUM_GET_CFG_DESC_FULL;
                enum_start_step(ectx);
            }
            else
            {
                free_enum_ctx(dev);
            }
            break;

        case ENUM_GET_CFG_DESC_FULL:
            ectx->state = ENUM_SET_CONFIG;
            enum_start_step(ectx);
            break;

        case ENUM_SET_CONFIG:
            ectx->state = ENUM_CONFIGURED;
            PRINTF("USBH: Device addr=%u (VID=%04X PID=%04X class=%02X) configured\n",
                   (unsigned)dev->dev_addr, (unsigned)dev->vid, (unsigned)dev->pid, (unsigned)dev->dev_class);

            /* Dispatch to class drivers (a composite device may match multiple classes) */
            if (dev->dev_class == 0x09U)
            {
                (void)usbh_hub_probe(dev, ectx->ctrl_buf, ectx->cfg_total_len);
            }
            else
            {
                (void)usbh_bt_probe(dev, ectx->ctrl_buf, ectx->cfg_total_len);
                (void)usbh_uac_probe(dev, ectx->ctrl_buf, ectx->cfg_total_len);
                (void)usbh_hid_probe(dev, ectx->ctrl_buf, ectx->cfg_total_len);
                (void)usbh_msc_probe(dev, ectx->ctrl_buf, ectx->cfg_total_len);
            }

            free_enum_ctx(dev);
            break;

        default:
            free_enum_ctx(dev);
            break;
    }
}

void usbh_core_on_device_attached(usbh_dev_t *dev)
{
    if (dev == NULL)
    {
        return;
    }

    usbh_enum_ctx_t * const ectx = alloc_enum_ctx(dev);
    if (ectx == NULL)
    {
        return;
    }

    ectx->state = ENUM_GET_DEV_DESC_8;
    enum_start_step(ectx);
}

void usbh_core_on_device_detached(usbh_dev_t *dev)
{
    if (dev == NULL)
    {
        return;
    }

    free_enum_ctx(dev);

    usbh_hub_disconnect(dev);
    usbh_uac_disconnect(dev);
    usbh_bt_disconnect(dev);
    usbh_hid_disconnect(dev);
    usbh_msc_disconnect(dev);
}
#endif
