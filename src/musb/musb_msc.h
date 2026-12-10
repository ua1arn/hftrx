/*
 * musb_msc.h
 * USB Mass Storage (BOT) / UF2 module for MUSB
 */

#ifndef MUSB_MSC_H_
#define MUSB_MSC_H_

#include "musb_dev.h"
#include "hardware.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MSC_SECTOR_SIZE     512U
#define MSC_BUF_SECTORS     32U
#define MSC_BUF_SIZE        (MSC_BUF_SECTORS * MSC_SECTOR_SIZE)

typedef struct __attribute__((packed)) {
    uint32_t dSignature;
    uint32_t dTag;
    uint32_t dDataTransferLength;
    uint8_t  bmFlags;
    uint8_t  bLUN;
    uint8_t  bCBLength;
    uint8_t  CB[16];
} msc_cbw_t;

typedef struct __attribute__((packed)) {
    uint32_t dSignature;
    uint32_t dTag;
    uint32_t dDataResidue;
    uint8_t  bStatus;
} msc_csw_t;

typedef enum {
    BOT_STATE_IDLE = 0,
    BOT_STATE_DATA_IN,
    BOT_STATE_DATA_OUT,
    BOT_STATE_SEND_CSW
} bot_state_t;

typedef struct {
    musb_func_node_t         node;
    __ALIGNED(DCACHEROWSIZE) msc_cbw_t cbw;
    __ALIGNED(DCACHEROWSIZE) msc_csw_t csw;
    __ALIGNED(DCACHEROWSIZE) uint8_t   sector_buf[MSC_BUF_SIZE];
    uint8_t                  iface_num;
    uint8_t                  ep_in;
    uint8_t                  ep_out;
    bot_state_t              state;
    uint64_t                 scsi_lba;
    uint64_t                 scsi_blk_cnt;
    uint32_t                 cur_xfer_blks;
    uint32_t                 transferred;
    volatile bool            write_pending;
    dpcobj_t                 dpcobj;
} msc_inst_t;

void msc_register(musb_dev_t *dev, uint8_t iface_num, uint8_t ep_in, uint8_t ep_out);
void msc_init_instance(msc_inst_t *msc, uint8_t iface_num, uint8_t ep_in, uint8_t ep_out);
void msc_configure_endpoints(uint16_t *addr, void *ctx);
bool msc_handle_class_request(const usb_setup_t *setup, void *ctx);
void msc_reset_state(void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_MSC_H_ */
