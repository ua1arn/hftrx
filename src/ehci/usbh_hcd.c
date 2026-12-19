/*
 * usbh_hcd.c
 * Unified Host Controller Dispatcher & EHCI/OHCI Companion Port Router
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
#include "usbh_hcd_priv.h"
#include "usbh_hub.h"
#include "formats.h"
#include <string.h>


/* Weak hooks for usbh_core.c enumeration entry points */
__attribute__((weak)) void usbh_core_on_device_attached(usbh_dev_t *dev)
{
    (void)dev;
}

__attribute__((weak)) void usbh_core_on_device_detached(usbh_dev_t *dev)
{
    (void)dev;
}

static usbh_dev_t *usbh_find_device_by_addr(usbh_host_t *host, uint8_t dev_addr)
{
    if (host == NULL || dev_addr == 0)
    {
        return NULL;
    }

    for (uint8_t i = 0; i < USBH_MAX_DEVICES; i++)
    {
        usbh_dev_t * const d = &host->devices[i];
        if (d->connected && d->dev_addr == dev_addr)
        {
            return d;
        }
    }
    return NULL;
}

void usbh_host_init(usbh_host_t *host,
                    uintptr_t ehci_cap_base,
                    uintptr_t ehci_op_base,
                    uintptr_t ohci_base,
                    uint8_t port_idx)
{
    if (host == NULL || ehci_cap_base == 0)
    {
        return;
    }

//    PRINTF("usbh_host_init: ehci_cap_base=%p, ehci_op_base=%p, ohci_base=%p, port_idx=%u\n",
//           (void *)ehci_cap_base, (void *)ehci_op_base, (void *)ohci_base, (unsigned)port_idx);

    memset(host, 0, sizeof(*host));
    host->ehci_cap   = (USB_EHCI_Capability_TypeDef *)ehci_cap_base;
    const uint8_t cap_len = (uint8_t)(host->ehci_cap->HCCAPBASE & 0xFFU);
    host->ehci_op    = (usbh_ehci_op_regs_t *)((ehci_op_base != 0) ? ehci_op_base : (ehci_cap_base + cap_len));
    host->ohci_regs  = (USB_OHCI_Capability_TypeDef *)ohci_base;
    host->port_idx   = port_idx;
    host->root_owner = USBH_HCD_EHCI;

    for (uint8_t i = 0; i < USBH_MAX_DEVICES; i++)
    {
        host->devices[i].host = host;
    }

    if (host->ohci_regs != NULL)
    {
        usbh_ohci_init(host);
    }
    usbh_ehci_init(host);
    usbh_ehci_port_power(host, true);
}

usbh_dev_t *usbh_alloc_device(usbh_host_t *host, usbh_speed_t speed, uint8_t hub_addr, uint8_t hub_port)
{
    if (host == NULL)
    {
        return NULL;
    }

    usbh_dev_t * const parent_hub = usbh_find_device_by_addr(host, hub_addr);
    if (hub_addr != 0 && parent_hub == NULL)
    {
        return NULL;
    }

    for (uint8_t i = 0; i < USBH_MAX_DEVICES; i++)
    {
        usbh_dev_t * const dev = &host->devices[i];
        if (!dev->connected)
        {
            memset(dev, 0, sizeof(*dev));
            dev->host      = host;
            dev->connected = true;
            dev->dev_addr  = 0; /* Enumerated at address 0 first */
            dev->speed     = speed;
            dev->ep0_mps   = (speed == USBH_SPEED_HIGH) ? 64U : 8U;

            if (parent_hub != NULL)
            {
                dev->hcd_type = parent_hub->hcd_type;

                /* Inherit nearest High-Speed Hub TT routing for cascading hubs */
                if (parent_hub->speed == USBH_SPEED_HIGH)
                {
                    dev->hub_addr = hub_addr;
                    dev->hub_port = hub_port;
                }
                else
                {
                    dev->hub_addr = parent_hub->hub_addr;
                    dev->hub_port = parent_hub->hub_port;
                }
            }
            else
            {
                dev->hub_addr = 0;
                dev->hub_port = 0;
                dev->hcd_type = (speed == USBH_SPEED_HIGH) ? USBH_HCD_EHCI : USBH_HCD_OHCI;
            }
            return dev;
        }
    }
    return NULL;
}

void usbh_free_device(usbh_dev_t *dev)
{
    if (dev == NULL || !dev->connected)
    {
        return;
    }

    const uint8_t saved_addr = dev->dev_addr;
    usbh_host_t * const host = dev->host;

    /* Clear connected first to prevent re-entrancy during recursive cascade teardown */
    dev->connected = false;
    dev->dev_addr  = 0;

    /* Detach class drivers (usbh_hub_disconnect recursively frees child_dev[]) */
    usbh_core_on_device_detached(dev);

    /* Fallback cleanup for any downstream devices referencing this TT hub address */
    if (host != NULL && saved_addr != 0)
    {
        for (uint8_t i = 0; i < USBH_MAX_DEVICES; i++)
        {
            usbh_dev_t * const child = &host->devices[i];
            if (child->connected && child->hub_addr == saved_addr)
            {
                usbh_free_device(child);
            }
        }
    }
}

/* ============================================================================
 * Automatic EHCI <-> OHCI Companion Port Handover State Machine
 * ============================================================================ */

void usbh_hcd_handover_to_ohci(usbh_host_t *host)
{
    if (host == NULL || host->ohci_regs == NULL)
    {
        return;
    }
    PRINTF("USBH[%u]: FS/LS device on root port -> handing over to Companion OHCI\n", (unsigned)host->port_idx);
    host->root_owner = USBH_HCD_OHCI;
    usbh_ehci_set_port_owner_ohci(host, true);
}

void usbh_hcd_reclaim_by_ehci(usbh_host_t *host)
{
    if (host == NULL)
    {
        return;
    }
    PRINTF("USBH[%u]: Device detached from OHCI -> reclaiming root port by EHCI\n", (unsigned)host->port_idx);
    usbh_ehci_set_port_owner_ohci(host, false);
    host->root_owner = USBH_HCD_EHCI;
}

void usbh_hcd_on_root_connect(usbh_host_t *host, usbh_hcd_type_t owner, usbh_speed_t speed)
{
    if (host == NULL || host->root_owner != owner)
    {
        return;
    }

    if (host->root_connected)
    {
        usbh_hcd_on_root_disconnect(host, owner);
    }

    host->root_connected = true;
    host->root_speed     = speed;

    usbh_dev_t * const root_dev = usbh_alloc_device(host, speed, 0, 0);
    if (root_dev != NULL)
    {
        root_dev->hcd_type = owner;
        usbh_core_on_device_attached(root_dev);
    }
}

void usbh_hcd_on_root_disconnect(usbh_host_t *host, usbh_hcd_type_t owner)
{
    if (host == NULL)
    {
        return;
    }

    /* Free root device (and recursively all devices attached through hubs) */
    for (uint8_t i = 0; i < USBH_MAX_DEVICES; i++)
    {
        if (host->devices[i].connected && host->devices[i].hub_addr == 0)
        {
            usbh_free_device(&host->devices[i]);
        }
    }

    host->root_connected = false;

    /* If detached from OHCI, immediately return port ownership to EHCI */
    if (owner == USBH_HCD_OHCI)
    {
        usbh_hcd_reclaim_by_ehci(host);
    }
}

/* ============================================================================
 * IRQ & Poll Entry Points
 * ============================================================================ */

void usbh_ehci_irq_handler(usbh_host_t *host)
{
    if (host != NULL)
    {
        usbh_ehci_irq(host);
    }
}

void usbh_ohci_irq_handler(usbh_host_t *host)
{
    if (host != NULL)
    {
        usbh_ohci_irq(host);
    }
}

void usbh_poll_task(usbh_host_t *host)
{
    if (host == NULL)
    {
        return;
    }
    usbh_ehci_poll(host);
    usbh_ohci_poll(host);
    usbh_hub_poll();
}

/* ============================================================================
 * Unified Transfer Routing (EHCI vs OHCI)
 * ============================================================================ */

bool usbh_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx)
{
    if (dev == NULL || !dev->connected)
    {
        return false;
    }
    return (dev->hcd_type == USBH_HCD_EHCI)
         ? usbh_ehci_control_xfer(dev, setup, data, len, cb, ctx)
         : usbh_ohci_control_xfer(dev, setup, data, len, cb, ctx);
}

bool usbh_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data, uint32_t len, usbh_xfer_cb_t cb, void *ctx)
{
    if (dev == NULL || !dev->connected)
    {
        return false;
    }
    return (dev->hcd_type == USBH_HCD_EHCI)
         ? usbh_ehci_bulk_xfer(dev, ep_addr, data, len, cb, ctx)
         : usbh_ohci_bulk_xfer(dev, ep_addr, data, len, cb, ctx);
}

bool usbh_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx)
{
    if (dev == NULL || !dev->connected)
    {
        return false;
    }
    return (dev->hcd_type == USBH_HCD_EHCI)
         ? usbh_ehci_intr_xfer(dev, ep_addr, mps, interval, data, len, cb, ctx)
         : usbh_ohci_intr_xfer(dev, ep_addr, mps, interval, data, len, cb, ctx);
}

bool usbh_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval,
                     uint8_t num_pkts, const buf_vtable_t *buf_vt,
                     usbh_isoc_cb_t cb, void *ctx)
{
    if (dev == NULL || !dev->connected || buf_vt == NULL)
    {
        return false;
    }
    return (dev->hcd_type == USBH_HCD_EHCI)
         ? usbh_ehci_isoc_start(dev, ep_addr, mps, interval, num_pkts, buf_vt, cb, ctx)
         : usbh_ohci_isoc_start(dev, ep_addr, mps, interval, num_pkts, buf_vt, cb, ctx);
}

void usbh_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr)
{
    if (dev == NULL)
    {
        return;
    }
    if (dev->hcd_type == USBH_HCD_EHCI)
    {
        usbh_ehci_isoc_stop(dev, ep_addr);
    }
    else if (dev->hcd_type == USBH_HCD_OHCI)
    {
        usbh_ohci_isoc_stop(dev, ep_addr);
    }
}
#endif
