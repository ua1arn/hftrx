/*
 * musb_dfu.h
 * USB DFU 1.1 / DfuSe module for MUSB
 */

#ifndef MUSB_DFU_H_
#define MUSB_DFU_H_

#include "musb_dev.h"
#include "hardware.h"
#include "bootloader.h"
#ifdef __cplusplus
extern "C" {
#endif

#define DFU_TRANSFER_SIZE   USBD_DFU_FLASH_XFER_SIZE

typedef enum {
    STATE_APP_IDLE                = 0,
    STATE_APP_DETACH              = 1,
    STATE_DFU_IDLE                = 2,
    STATE_DFU_DNLOAD_SYNC         = 3,
    STATE_DFU_DNBUSY              = 4,
    STATE_DFU_DNLOAD_IDLE         = 5,
    STATE_DFU_MANIFEST_SYNC       = 6,
    STATE_DFU_MANIFEST            = 7,
    STATE_DFU_MANIFEST_WAIT_RESET = 8,
    STATE_DFU_UPLOAD_IDLE         = 9,
    STATE_DFU_ERROR               = 10
} dfu_state_t;

typedef enum {
    DFU_STATUS_OK               = 0x00,
    DFU_STATUS_ERR_TARGET       = 0x01,
    DFU_STATUS_ERR_FILE         = 0x02,
    DFU_STATUS_ERR_WRITE        = 0x03,
    DFU_STATUS_ERR_ERASE        = 0x04,
    DFU_STATUS_ERR_CHECK_ERASED = 0x05,
    DFU_STATUS_ERR_PROG         = 0x06,
    DFU_STATUS_ERR_VERIFY       = 0x07,
    DFU_STATUS_ERR_ADDRESS      = 0x08,
    DFU_STATUS_ERR_NOTDONE      = 0x09,
    DFU_STATUS_ERR_FIRMWARE     = 0x0A,
    DFU_STATUS_ERR_VENDOR       = 0x0B,
    DFU_STATUS_ERR_USBR         = 0x0C,
    DFU_STATUS_ERR_POR          = 0x0D,
    DFU_STATUS_ERR_UNKNOWN      = 0x0E,
    DFU_STATUS_ERR_STALLEDPKT   = 0x0F
} dfu_status_t;

typedef struct __attribute__((packed)) {
    uint8_t bStatus;
    uint8_t bwPollTimeout[3];
    uint8_t bState;
    uint8_t iString;
} dfu_status_resp_t;

typedef struct {
    musb_func_node_t  node;
    uint8_t           iface_num;
    dfu_state_t       state;
    dfu_status_t      status;
    uint32_t          address_ptr;
    uint8_t           xfer_buf[DFU_TRANSFER_SIZE];
    dfu_status_resp_t status_resp;
    volatile bool     write_pending;
    volatile bool     read_pending;
    volatile bool     manifest_pending;
    volatile bool     first_status_pending;
    volatile uint16_t pending_block;
    volatile uint16_t pending_len;
    dpcobj_t          dpcobj;
} dfu_inst_t;

void dfu_register(musb_dev_t *dev, uint8_t iface_num);
void dfu_init_instance(dfu_inst_t *dfu, uint8_t iface_num);
void dfu_set_interface(dfu_inst_t *dfu, uint8_t alt);
bool dfu_handle_class_request(const usb_setup_t *setup, void *ctx);
void dfu_reset_state(void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_DFU_H_ */
