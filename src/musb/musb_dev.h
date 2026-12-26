/*
 * musb_dev.h
 * Allwinner MUSB Device core driver (context-based architecture musb_dev_t)
 */

#ifndef MUSB_DEV_H_
#define MUSB_DEV_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUSB_MAX_EPS            8U
#define EP0_MAX_PACKET_SIZE     64U

/* FIFO size codes (2^(N+3) bytes) */
#define FIFO_SZ_8               0U
#define FIFO_SZ_16              1U
#define FIFO_SZ_32              2U
#define FIFO_SZ_64              3U
#define FIFO_SZ_128             4U
#define FIFO_SZ_256             5U
#define FIFO_SZ_512             6U
#define FIFO_SZ_1024            7U

/* USB endpoint transfer types */
#define USBD_EP_TYPE_CTRL       0x00U
#define USBD_EP_TYPE_ISOC       0x01U
#define USBD_EP_TYPE_BULK       0x02U
#define USBD_EP_TYPE_INTR       0x03U

typedef struct __attribute__((packed)) {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} usb_setup_t;

typedef void (*ep0_rx_done_cb_t)(uint8_t *buf, uint16_t len, void *ctx);
typedef void (*usb_bulk_tx_cb_t)(uint8_t ep_num, uint32_t sent_len, void *ctx);
typedef void (*usb_bulk_rx_cb_t)(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx);
typedef void (*usb_ep_unstall_cb_t)(uint8_t ep_num, void *ctx);

/* Forward declaration of MUSB controller context */
typedef struct musb_dev musb_dev_t;
void musb_irq_handler(musb_dev_t * const dev);

/* Initialization and context management */
musb_dev_t *musb_get_default_dev(void);

/* Connection state */
uint8_t musb_get_current_config(void);
bool    musb_is_high_speed(void);
uint8_t musb_get_alt_setting(uint8_t iface_num);

/* EP0 (Control) management */
bool ep0_start_tx(const usb_setup_t *setup, const void *data, uint16_t len);
bool ep0_start_tx_deferred(const usb_setup_t *setup);
void ep0_complete_deferred_tx(const void *data, uint16_t len);
bool ep0_start_rx(const usb_setup_t *setup, void *buf, uint16_t max_len, ep0_rx_done_cb_t cb, void *ctx);
bool ep0_send_u8(const usb_setup_t *setup, uint8_t val);

/* Endpoint EP1..EP7 configuration and FIFO allocation */
uint16_t musb_fifo_alloc_next(uint16_t current_addr, uint16_t max_pkt_size, bool is_dpb);
void     usb_ep_in_open(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso);
void     usb_ep_out_open(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso);
void     usb_ep_in_open_dma(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso, bool is_dpb);
void     usb_ep_out_open_dma(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso, bool is_dpb);

#define MUSB_USB_DMA_NONE   0xFFU

/* Assign embedded USB DMA channel (0..7) for TX and/or RX on a Bulk EP.
   Pass MUSB_USB_DMA_NONE to keep the direction in PIO mode. */
void usb_ep_set_embedded_dma(uint8_t ep_num, uint8_t tx_dma_ch, uint8_t rx_dma_ch);

/* Halt IN endpoint (STALL); invoke cb(ep_num, ctx) when host clears HALT via CLEAR_FEATURE */
void usb_ep_in_halt(uint8_t ep_num, usb_ep_unstall_cb_t cb, void *ctx);

/* Data transfer and reception (Bulk / Interrupt / Isochronous) */
bool     usb_bulk_transmit(uint8_t ep_num, const void *data, uint32_t len, bool auto_zlp, usb_bulk_tx_cb_t cb, void *ctx);
bool     usb_bulk_receive(uint8_t ep_num, void *buf, uint32_t max_len, usb_bulk_rx_cb_t cb, void *ctx);
bool     usb_bulk_tx_busy(uint8_t ep_num);
bool     usb_bulk_rx_busy(uint8_t ep_num);
bool     usb_ep_send_packet(uint8_t ep_num, const void *data, uint16_t len);
uint16_t usb_ep_recv_packet(uint8_t ep_num, void *buf, uint16_t max_len);
/* Intrusive USB Function Node & Virtual Table */
typedef struct musb_func_node musb_func_node_t;

typedef struct {
    const char *name;
    void (*configure_endpoints)(uint16_t *fifo_addr, void *ctx);
    bool (*handle_class_request)(const usb_setup_t *setup, void *ctx);
    void (*set_interface)(uint8_t iface_num, uint8_t alt_setting, void *ctx);
    void (*reset)(void *ctx);
} musb_func_vtable_t;

struct musb_func_node {
    const musb_func_vtable_t *vtable;
    void                     *ctx;
    musb_func_node_t         *next;
};

/* Function registration API */
void musb_register_function(musb_dev_t *dev, musb_func_node_t *node,
                            const musb_func_vtable_t *vtable, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_DEV_H_ */
