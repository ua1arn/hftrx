/*
 * usbh_hcd.h
 * Unified Host Controller Driver (EHCI + Companion OHCI) API for Allwinner T507-H
 */

#ifndef USBH_HCD_H_
#define USBH_HCD_H_

#include <stdint.h>
#include <stdbool.h>
#include "hardware.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_MAX_DEVICES        8U
#define USBH_MAX_ENDPOINTS      8U
#define USBH_ISOC_RING_SIZE     8U

typedef enum {
    USBH_SPEED_LOW  = 0,
    USBH_SPEED_FULL = 1,
    USBH_SPEED_HIGH = 2
} usbh_speed_t;

typedef enum {
    USBH_HCD_NONE = 0,
    USBH_HCD_EHCI = 1,
    USBH_HCD_OHCI = 2
} usbh_hcd_type_t;

typedef enum {
    USBH_EP_CTRL = 0,
    USBH_EP_ISOC = 1,
    USBH_EP_BULK = 2,
    USBH_EP_INTR = 3
} usbh_ep_type_t;

typedef enum {
    USBH_XFER_OK = 0,
    USBH_XFER_STALL,
    USBH_XFER_NAK,
    USBH_XFER_ERR,
    USBH_XFER_TIMEOUT
} usbh_xfer_status_t;

typedef struct __attribute__((packed)) {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} usbh_setup_t;

typedef struct usbh_host usbh_host_t;
typedef struct usbh_dev  usbh_dev_t;

typedef void (*usbh_xfer_cb_t)(usbh_dev_t *dev, uint8_t ep_addr, usbh_xfer_status_t status, uint32_t actual_len, void *ctx);
typedef void (*usbh_isoc_cb_t)(usbh_dev_t *dev, uint8_t ep_addr, uint8_t *buf, uint32_t actual_len, void *ctx);

/* Connected USB device context (root or behind a USB 2.0 Hub) */
struct usbh_dev {
    usbh_host_t    *host;
    bool            connected;
    uint8_t         dev_addr;
    usbh_speed_t    speed;
    usbh_hcd_type_t hcd_type;       /* EHCI (HS or behind HS Hub) vs OHCI (root FS/LS) */

    /* Hub routing for EHCI Split Transactions (0 = directly on root port) */
    uint8_t         hub_addr;
    uint8_t         hub_port;

    uint16_t        ep0_mps;
    uint16_t        vid;
    uint16_t        pid;
    uint8_t         dev_class;
    uint8_t         dev_subclass;
    uint8_t         dev_protocol;

    /* Data toggle tracking per endpoint (bit 0 = OUT, bit 1 = IN) */
    uint8_t         ep_toggle[16];

    /* Class driver private contexts */
    void           *hub_ctx;
    void           *uac_ctx;
    void           *bt_ctx;
    void           *hid_ctx;
    void           *msc_ctx;
};

/* EHCI Operational Registers (located at ehci_cap_base + CAPLENGTH) */
typedef struct {
    volatile uint32_t USBCMD;           /* +0x00 */
    volatile uint32_t USBSTS;           /* +0x04 */
    volatile uint32_t USBINTR;          /* +0x08 */
    volatile uint32_t FRINDEX;          /* +0x0C */
    volatile uint32_t CTRLDSSEGMENT;    /* +0x10 */
    volatile uint32_t PERIODICLISTBASE; /* +0x14 */
    volatile uint32_t ASYNCLISTADDR;    /* +0x18 */
    uint32_t          reserved[9];      /* +0x1C..0x3C */
    volatile uint32_t CONFIGFLAG;       /* +0x40 */
    volatile uint32_t PORTSC[1];        /* +0x44 */
} usbh_ehci_op_regs_t;

/* Unified Host Controller pair context (EHCI + Companion OHCI) */
struct usbh_host {
    USB_EHCI_Capability_TypeDef *ehci_cap;  /* 0x05311000 */
    usbh_ehci_op_regs_t         *ehci_op;   /* 0x05311010 (or explicit) */
    USB_OHCI_Capability_TypeDef *ohci_regs; /* 0x05311400 */
    uint8_t          port_idx;      /* Hardware host port index (0..3) */

    /* Root port state & EHCI <-> OHCI companion routing */
    usbh_hcd_type_t  root_owner;
    bool             root_connected;
    usbh_speed_t     root_speed;

    /* Device pool */
    usbh_dev_t       devices[USBH_MAX_DEVICES];

    /* Backend private states (EHCI QH/qTD/iTD/siTD pools and OHCI HCCA/ED/TD pools) */
    void            *ehci_priv;
    void            *ohci_priv;
};

/* Zero-Copy DMA buffer pool virtual table for Isochronous streams */
typedef struct {
    uintptr_t    (*allocate)(void);
    uintptr_t    (*getfilled)(void);
    void         (*release)(uintptr_t addr);
    void         (*save)(uintptr_t addr);
    int_fast32_t (*cachesize)(void);
    int_fast32_t (*datasize)(void);
} usbh_isoc_buf_vtable_t;

/* Zero-Copy Isochronous ring stream (for UAC1/UAC2 Audio and Bluetooth SCO) */
bool usbh_isoc_start(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval,
                     uint8_t num_pkts, const usbh_isoc_buf_vtable_t *buf_vt,
                     usbh_isoc_cb_t cb, void *ctx);
void usbh_isoc_stop(usbh_dev_t *dev, uint8_t ep_addr);

/* Initialization and IRQ handlers */
void usbh_host_init(usbh_host_t *host,
                    uintptr_t ehci_cap_base,
                    uintptr_t ehci_op_base,
                    uintptr_t ohci_base,
                    uint8_t port_idx);
void usbh_ehci_irq_handler(usbh_host_t *host);
void usbh_ohci_irq_handler(usbh_host_t *host);
void usbh_poll_task(usbh_host_t *host);

/* Root & Hub device lifecycle */
usbh_dev_t *usbh_alloc_device(usbh_host_t *host, usbh_speed_t speed, uint8_t hub_addr, uint8_t hub_port);
void        usbh_free_device(usbh_dev_t *dev);

/* Unified asynchronous transfers (Control, Bulk, Interrupt) */
bool usbh_control_xfer(usbh_dev_t *dev, const usbh_setup_t *setup, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_bulk_xfer(usbh_dev_t *dev, uint8_t ep_addr, void *data, uint32_t len, usbh_xfer_cb_t cb, void *ctx);
bool usbh_intr_xfer(usbh_dev_t *dev, uint8_t ep_addr, uint16_t mps, uint8_t interval, void *data, uint16_t len, usbh_xfer_cb_t cb, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* USBH_HCD_H_ */
