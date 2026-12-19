/*
 * usbh_hub.c
 * USB 2.0 Hub Class Implementation (Cascading Hubs, Port Power, Status Polling & Enumeration)
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
#include "clocks.h"
#include "usbh_hub.h"
#include "usbh_core.h"
#include "formats.h"
#include <string.h>

/* Hub Class Descriptor & Feature Selectors */
#define USB_DESC_TYPE_HUB               0x29U

#define HUB_FEAT_PORT_CONNECTION        0U
#define HUB_FEAT_PORT_ENABLE            1U
#define HUB_FEAT_PORT_SUSPEND           2U
#define HUB_FEAT_PORT_OVER_CURRENT      3U
#define HUB_FEAT_PORT_RESET             4U
#define HUB_FEAT_PORT_POWER             8U
#define HUB_FEAT_PORT_LOW_SPEED         9U
#define HUB_FEAT_C_PORT_CONNECTION      16U
#define HUB_FEAT_C_PORT_ENABLE          17U
#define HUB_FEAT_C_PORT_SUSPEND         18U
#define HUB_FEAT_C_PORT_OVER_CURRENT    19U
#define HUB_FEAT_C_PORT_RESET           20U

/* Port Status Bits */
#define HUB_PORT_STAT_CONNECTION        (1U << 0)
#define HUB_PORT_STAT_ENABLE            (1U << 1)
#define HUB_PORT_STAT_RESET             (1U << 4)
#define HUB_PORT_STAT_POWER             (1U << 8)
#define HUB_PORT_STAT_LOW_SPEED         (1U << 9)
#define HUB_PORT_STAT_HIGH_SPEED        (1U << 10)

/* Port Change Bits (upper 16 bits of wPortStatus/wPortChange 32-bit word) */
#define HUB_PORT_CHG_CONNECTION         (1U << 16)
#define HUB_PORT_CHG_ENABLE             (1U << 17)
#define HUB_PORT_CHG_SUSPEND            (1U << 18)
#define HUB_PORT_CHG_OVER_CURRENT       (1U << 19)
#define HUB_PORT_CHG_RESET              (1U << 20)

typedef enum {
    HUB_STEP_GET_DESC = 0,
    HUB_STEP_POWER_PORTS,
    HUB_STEP_IDLE_POLL,
    HUB_STEP_GET_PORT_STATUS,
    HUB_STEP_CLEAR_CONN_CHG,
    HUB_STEP_RESET_PORT,
    HUB_STEP_WAIT_RESET_STATUS,
    HUB_STEP_CLEAR_RESET_CHG
} hub_fsm_step_t;

typedef enum {
    HUB_DELAY_NONE = 0,
    HUB_DELAY_AFTER_POWER,
    HUB_DELAY_DEBOUNCE_RESET,
    HUB_DELAY_RESET_RECOVERY
} hub_delay_act_t;

typedef struct {
    hwtimcountfast_t start_ts;
    uint32_t         ms;
    uint8_t          act;
} hub_delay_state_t;

static usbh_hub_inst_t   g_hub_pool[USBH_MAX_HUBS];
static hub_delay_state_t g_hub_delay[USBH_MAX_HUBS];

static void hub_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx);
static void hub_intr_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx);

static void hub_schedule_delay(usbh_hub_inst_t *hub, uint32_t ms, hub_delay_act_t act)
{
    const ptrdiff_t idx = hub - g_hub_pool;
    if (idx >= 0 && idx < (ptrdiff_t)USBH_MAX_HUBS)
    {
        g_hub_delay[idx].start_ts = timestamp_get_delta(0);
        g_hub_delay[idx].ms       = ms;
        g_hub_delay[idx].act      = (uint8_t)act;
    }
}

static void hub_clear_delay(usbh_hub_inst_t *hub)
{
    const ptrdiff_t idx = hub - g_hub_pool;
    if (idx >= 0 && idx < (ptrdiff_t)USBH_MAX_HUBS)
    {
        g_hub_delay[idx].ms  = 0U;
        g_hub_delay[idx].act = (uint8_t)HUB_DELAY_NONE;
    }
}

static usbh_hub_inst_t *hub_find_parent(const usbh_dev_t *dev)
{
    if (dev == NULL)
    {
        return NULL;
    }
    for (uint32_t i = 0; i < USBH_MAX_HUBS; i++)
    {
        if (!g_hub_pool[i].in_use)
        {
            continue;
        }
        for (uint8_t p = 0; p < USBH_HUB_MAX_PORTS; p++)
        {
            if (g_hub_pool[i].child_dev[p] == dev)
            {
                return &g_hub_pool[i];
            }
        }
    }
    return NULL;
}

static void hub_start_intr_poll(usbh_hub_inst_t *hub)
{
    if (hub == NULL || !hub->in_use || hub->dev == NULL || !hub->dev->connected)
    {
        return;
    }
    hub->step = HUB_STEP_IDLE_POLL;
    usbh_intr_xfer(hub->dev, hub->intr_ep, hub->intr_mps, hub->intr_interval,
                   hub->intr_buf, hub->intr_mps, hub_intr_cb, hub);
}

static void hub_send_port_req(usbh_hub_inst_t *hub, uint8_t bmReqType, uint8_t bReq, uint16_t wVal, uint16_t wIdx, void *buf, uint16_t len, uint8_t next_step)
{
    hub->step                    = next_step;
    hub->setup_pkt.bmRequestType = bmReqType;
    hub->setup_pkt.bRequest      = bReq;
    hub->setup_pkt.wValue        = wVal;
    hub->setup_pkt.wIndex        = wIdx;
    hub->setup_pkt.wLength       = len;
    usbh_control_xfer(hub->dev, &hub->setup_pkt, buf, len, hub_ctrl_cb, hub);
}

static void hub_service_next_port(usbh_hub_inst_t *hub)
{
    for (uint8_t p = 1U; p <= hub->num_ports; p++)
    {
        const uint16_t mask = (uint16_t)(1U << p);
        if (hub->pending_bitmap & mask)
        {
            hub->pending_bitmap = (uint16_t)(hub->pending_bitmap & ~mask);
            hub->active_port    = p;
            hub_send_port_req(hub, 0xA3U, 0x00U /* GET_STATUS */, 0U, p,
                              hub->ctrl_buf, 4U, HUB_STEP_GET_PORT_STATUS);
            return;
        }
    }
    hub_start_intr_poll(hub);
}
static void hub_intr_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)dev;
    (void)ep_addr;
    usbh_hub_inst_t * const hub = (usbh_hub_inst_t *)ctx;
    if (hub == NULL || !hub->in_use || hub->dev == NULL || !hub->dev->connected)
    {
        return;
    }

    if (status == USBH_XFER_OK && actual_len > 0)
    {
        uint16_t bitmap = (uint16_t)hub->intr_buf[0];
        if (actual_len >= 2U)
        {
            bitmap |= (uint16_t)((uint16_t)hub->intr_buf[1] << 8);
        }
        PRINTF("USBH Hub (addr=%u tier=%u): intr bitmap=0x%02X\n",
               (unsigned)hub->dev->dev_addr, (unsigned)hub->tier, (unsigned)bitmap);

        hub->pending_bitmap |= bitmap;
        hub_service_next_port(hub);
        return;
    }
    else if (status != USBH_XFER_OK)
    {
        PRINTF("USBH Hub (addr=%u tier=%u): intr err status=%u\n",
               (unsigned)hub->dev->dev_addr, (unsigned)hub->tier, (unsigned)status);
    }

    hub_start_intr_poll(hub);
}

static void hub_ctrl_cb(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
    (void)ep_addr;
    usbh_hub_inst_t * const hub = (usbh_hub_inst_t *)ctx;
    if (hub == NULL || !hub->in_use || dev == NULL || !dev->connected)
    {
        return;
    }

    if (status != USBH_XFER_OK)
    {
        PRINTF("USBH Hub (addr=%u tier=%u): ctrl err at step %u (status=%u)\n",
               (unsigned)dev->dev_addr, (unsigned)hub->tier, (unsigned)hub->step, (unsigned)status);
        hub_service_next_port(hub);
        return;
    }

    switch (hub->step)
    {
        case HUB_STEP_GET_DESC:
            if (actual_len >= 7U)
            {
                const uint8_t ports = hub->ctrl_buf[2];
                hub->num_ports            = (ports > USBH_HUB_MAX_PORTS) ? USBH_HUB_MAX_PORTS : ports;
                hub->pwr_on_2_pwr_good_ms = (uint8_t)(hub->ctrl_buf[5] * 2U);
                PRINTF("USBH Hub (addr=%u tier=%u): %u ports, PwrOn2PwrGood=%u ms\n",
                       (unsigned)dev->dev_addr, (unsigned)hub->tier,
                       (unsigned)hub->num_ports, (unsigned)hub->pwr_on_2_pwr_good_ms);
            }
            hub->cur_init_port = 1U;
            if (hub->num_ports > 0)
            {
                hub_send_port_req(hub, 0x23U, 0x03U /* SET_FEATURE */, HUB_FEAT_PORT_POWER, hub->cur_init_port,
                                  NULL, 0U, HUB_STEP_POWER_PORTS);
            }
            break;

        case HUB_STEP_POWER_PORTS:
            if (hub->cur_init_port < hub->num_ports)
            {
                hub->cur_init_port++;
                hub_send_port_req(hub, 0x23U, 0x03U /* SET_FEATURE */, HUB_FEAT_PORT_POWER, hub->cur_init_port,
                                  NULL, 0U, HUB_STEP_POWER_PORTS);
            }
            else if (hub->pwr_on_2_pwr_good_ms > 0U)
            {
                hub_schedule_delay(hub, hub->pwr_on_2_pwr_good_ms, HUB_DELAY_AFTER_POWER);
            }
            else
            {
                hub_start_intr_poll(hub);
            }
            break;

        case HUB_STEP_GET_PORT_STATUS:
            if (actual_len >= 4U)
            {
                const uint32_t psts = (uint32_t)hub->ctrl_buf[0]
                                    | ((uint32_t)hub->ctrl_buf[1] << 8)
                                    | ((uint32_t)hub->ctrl_buf[2] << 16)
                                    | ((uint32_t)hub->ctrl_buf[3] << 24);
                hub->port_status_buf = psts;
                PRINTF("USBH Hub (addr=%u tier=%u): port %u status=0x%08lX\n",
                       (unsigned)dev->dev_addr, (unsigned)hub->tier,
                       (unsigned)hub->active_port, (unsigned long)psts);

                if (psts & HUB_PORT_CHG_CONNECTION)
                {
                    hub_send_port_req(hub, 0x23U, 0x01U /* CLEAR_FEATURE */, HUB_FEAT_C_PORT_CONNECTION, hub->active_port,
                                      NULL, 0U, HUB_STEP_CLEAR_CONN_CHG);
                    return;
                }
                if (psts & HUB_PORT_CHG_RESET)
                {
                    hub_send_port_req(hub, 0x23U, 0x01U /* CLEAR_FEATURE */, HUB_FEAT_C_PORT_RESET, hub->active_port,
                                      NULL, 0U, HUB_STEP_CLEAR_RESET_CHG);
                    return;
                }
                if (psts & HUB_PORT_CHG_ENABLE)
                {
                    hub_send_port_req(hub, 0x23U, 0x01U /* CLEAR_FEATURE */, HUB_FEAT_C_PORT_ENABLE, hub->active_port,
                                      NULL, 0U, HUB_STEP_GET_PORT_STATUS);
                    return;
                }
                if (psts & HUB_PORT_CHG_OVER_CURRENT)
                {
                    hub_send_port_req(hub, 0x23U, 0x01U /* CLEAR_FEATURE */, HUB_FEAT_C_PORT_OVER_CURRENT, hub->active_port,
                                      NULL, 0U, HUB_STEP_GET_PORT_STATUS);
                    return;
                }
                if (psts & HUB_PORT_CHG_SUSPEND)
                {
                    hub_send_port_req(hub, 0x23U, 0x01U /* CLEAR_FEATURE */, HUB_FEAT_C_PORT_SUSPEND, hub->active_port,
                                      NULL, 0U, HUB_STEP_GET_PORT_STATUS);
                    return;
                }
            }
            hub_service_next_port(hub);
            break;

        case HUB_STEP_CLEAR_CONN_CHG:
        {
            const uint8_t p = hub->active_port;
            if (p >= 1U && p <= USBH_HUB_MAX_PORTS && hub->child_dev[p - 1U] != NULL)
            {
                usbh_dev_t * const old_child = hub->child_dev[p - 1U];
                hub->child_dev[p - 1U] = NULL;
                usbh_free_device(old_child);
            }

            if (hub->port_status_buf & HUB_PORT_STAT_CONNECTION)
            {
                hub_schedule_delay(hub, 100U, HUB_DELAY_DEBOUNCE_RESET);
            }
            else
            {
                hub_service_next_port(hub);
            }
            break;
        }

        case HUB_STEP_RESET_PORT:
            hub_send_port_req(hub, 0xA3U, 0x00U /* GET_STATUS */, 0U, hub->active_port,
                              hub->ctrl_buf, 4U, HUB_STEP_WAIT_RESET_STATUS);
            break;

        case HUB_STEP_WAIT_RESET_STATUS:
            if (actual_len >= 4U)
            {
                const uint32_t psts = (uint32_t)hub->ctrl_buf[0]
                                    | ((uint32_t)hub->ctrl_buf[1] << 8)
                                    | ((uint32_t)hub->ctrl_buf[2] << 16)
                                    | ((uint32_t)hub->ctrl_buf[3] << 24);
                hub->port_status_buf = psts;

                if (psts & HUB_PORT_STAT_RESET)
                {
                    hub_send_port_req(hub, 0xA3U, 0x00U, 0U, hub->active_port,
                                      hub->ctrl_buf, 4U, HUB_STEP_WAIT_RESET_STATUS);
                    return;
                }

                if (psts & HUB_PORT_CHG_RESET)
                {
                    hub_send_port_req(hub, 0x23U, 0x01U /* CLEAR_FEATURE */, HUB_FEAT_C_PORT_RESET, hub->active_port,
                                      NULL, 0U, HUB_STEP_CLEAR_RESET_CHG);
                    return;
                }
            }
            hub_service_next_port(hub);
            break;

        case HUB_STEP_CLEAR_RESET_CHG:
        {
            const uint8_t  p    = hub->active_port;
            const uint32_t psts = hub->port_status_buf;

            if ((psts & HUB_PORT_STAT_CONNECTION) && (psts & HUB_PORT_STAT_ENABLE) && p >= 1U && p <= USBH_HUB_MAX_PORTS)
            {
                usbh_speed_t spd = USBH_SPEED_FULL;
                if (psts & HUB_PORT_STAT_HIGH_SPEED)
                {
                    spd = USBH_SPEED_HIGH;
                }
                else if (psts & HUB_PORT_STAT_LOW_SPEED)
                {
                    spd = USBH_SPEED_LOW;
                }

                usbh_dev_t * const child = usbh_alloc_device(dev->host, spd, dev->dev_addr, p);
                if (child != NULL)
                {
                    hub->child_dev[p - 1U] = child;
                    PRINTF("USBH Hub (addr=%u tier=%u): Port %u device attached (speed=%u)\n",
                           (unsigned)dev->dev_addr, (unsigned)hub->tier, (unsigned)p, (unsigned)spd);
                    hub_schedule_delay(hub, 20U, HUB_DELAY_RESET_RECOVERY);
                    return;
                }
            }
            hub_service_next_port(hub);
            break;
        }

        default:
            hub_service_next_port(hub);
            break;
    }
}
void usbh_hub_poll(void)
{
    for (uint32_t i = 0; i < USBH_MAX_HUBS; i++)
    {
        usbh_hub_inst_t * const hub = &g_hub_pool[i];
        hub_delay_state_t * const dly = &g_hub_delay[i];

        if (!hub->in_use || hub->dev == NULL || !hub->dev->connected || dly->ms == 0U)
        {
            continue;
        }
        if (timestamp_get_delta(dly->start_ts) < timestamp_get_ms(dly->ms))
        {
            continue;
        }

        const uint8_t act = dly->act;
        dly->ms  = 0U;
        dly->act = (uint8_t)HUB_DELAY_NONE;

        if (act == (uint8_t)HUB_DELAY_AFTER_POWER)
        {
            hub_start_intr_poll(hub);
        }
        else if (act == (uint8_t)HUB_DELAY_DEBOUNCE_RESET)
        {
            hub_send_port_req(hub, 0x23U, 0x03U /* SET_FEATURE */, HUB_FEAT_PORT_RESET,
                              hub->active_port, NULL, 0U, HUB_STEP_RESET_PORT);
        }
        else if (act == (uint8_t)HUB_DELAY_RESET_RECOVERY)
        {
            const uint8_t p = hub->active_port;
            if (p >= 1U && p <= USBH_HUB_MAX_PORTS && hub->child_dev[p - 1U] != NULL)
            {
                usbh_core_on_device_attached(hub->child_dev[p - 1U]);
            }
            hub_service_next_port(hub);
        }
    }
}

bool usbh_hub_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len)
{
    if (dev == NULL || cfg_desc == NULL || dev->dev_class != 0x09U)
    {
        return false;
    }

    const usbh_hub_inst_t * const parent_hub = hub_find_parent(dev);
    const uint8_t tier = (parent_hub != NULL) ? (uint8_t)(parent_hub->tier + 1U) : 1U;
    if (tier > USBH_HUB_MAX_TIER)
    {
        PRINTF("USBH Hub (addr=%u): max cascade tier %u exceeded, ignored\n",
               (unsigned)dev->dev_addr, (unsigned)USBH_HUB_MAX_TIER);
        return false;
    }

    /* Parse Configuration Descriptor for Hub Interrupt IN endpoint */
    uint8_t  intr_ep       = 0;
    uint16_t intr_mps      = 1U;
    uint8_t  intr_interval = 12U;

    uint16_t pos = 0;
    while (pos + 2U <= cfg_len)
    {
        const uint8_t bLength = cfg_desc[pos];
        const uint8_t bType   = cfg_desc[pos + 1U];
        if (bLength < 2U || (pos + bLength) > cfg_len)
        {
            break;
        }

        if (bType == 0x05U && bLength >= 7U) /* Endpoint Descriptor */
        {
            const uint8_t ep_addr = cfg_desc[pos + 2U];
            const uint8_t bmAttr  = cfg_desc[pos + 3U] & 0x03U;
            if ((ep_addr & 0x80U) && bmAttr == 0x03U) /* Interrupt IN */
            {
                intr_ep       = ep_addr;
                intr_mps      = (uint16_t)cfg_desc[pos + 4U] | ((uint16_t)cfg_desc[pos + 5U] << 8);
                intr_interval = cfg_desc[pos + 6U];
                break;
            }
        }
        pos = (uint16_t)(pos + bLength);
    }

    if (intr_ep == 0)
    {
        return false;
    }

    usbh_hub_inst_t *hub = NULL;
    for (uint32_t i = 0; i < USBH_MAX_HUBS; i++)
    {
        if (!g_hub_pool[i].in_use)
        {
            hub = &g_hub_pool[i];
            break;
        }
    }
    if (hub == NULL)
    {
        PRINTF("USBH Hub (addr=%u): hub pool exhausted (max=%u)\n",
               (unsigned)dev->dev_addr, (unsigned)USBH_MAX_HUBS);
        return false;
    }

    memset(hub, 0, sizeof(*hub));
    hub_clear_delay(hub);
    hub->in_use        = true;
    hub->dev           = dev;
    hub->tier          = tier;
    hub->intr_ep       = intr_ep;
    hub->intr_mps      = intr_mps;
    hub->intr_interval = intr_interval;
    dev->hub_ctx       = hub;

    /* Read Hub Class Descriptor (0x29) */
    hub_send_port_req(hub, 0xA0U, 0x06U /* GET_DESCRIPTOR */, (USB_DESC_TYPE_HUB << 8), 0U,
                      hub->ctrl_buf, 9U, HUB_STEP_GET_DESC);
    return true;
}

void usbh_hub_disconnect(usbh_dev_t *dev)
{
    if (dev == NULL || dev->hub_ctx == NULL)
    {
        return;
    }

    usbh_hub_inst_t * const hub = (usbh_hub_inst_t *)dev->hub_ctx;
    dev->hub_ctx = NULL;
    hub_clear_delay(hub);
    hub->in_use  = false;
    hub->dev     = NULL;

    for (uint8_t p = 0; p < USBH_HUB_MAX_PORTS; p++)
    {
        if (hub->child_dev[p] != NULL)
        {
            usbh_dev_t * const child = hub->child_dev[p];
            hub->child_dev[p] = NULL;
            usbh_free_device(child);
        }
    }
}
#endif
