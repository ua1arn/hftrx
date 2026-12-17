/*
 * usbh_msc.h
 * USB Mass Storage Class (Bulk-Only Transport) Host Driver
 */

#ifndef USBH_MSC_H_
#define USBH_MSC_H_

#include "usbh_hcd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_MSC_MAX_INSTANCES      2U
#define USBH_MSC_SECTOR_SIZE        512U

typedef uint64_t usbh_lba_t;

typedef struct __attribute__((packed)) {
    uint32_t dSignature;
    uint32_t dTag;
    uint32_t dDataTransferLength;
    uint8_t  bmFlags;
    uint8_t  bLUN;
    uint8_t  bCBLength;
    uint8_t  CB[16];
} usbh_msc_cbw_t;

typedef struct __attribute__((packed)) {
    uint32_t dSignature;
    uint32_t dTag;
    uint32_t dDataResidue;
    uint8_t  bStatus;
} usbh_msc_csw_t;

typedef void (*usbh_msc_io_cb_t)(usbh_dev_t *dev, bool ok, void *ctx);

typedef struct {
    volatile bool       in_use;
    volatile bool       ready;
    usbh_dev_t * volatile dev;
    uint8_t             iface_num;
    uint8_t             ep_in;
    uint8_t             ep_out;
    uint8_t             max_lun;

    uint32_t            cbw_tag;
    uint8_t             init_step;
    volatile uint8_t    bot_phase;
    uint8_t             retry_cnt;
    bool                use_cmd16;

    /* Disk geometry */
    uint64_t            block_count;
    uint32_t            block_size;
    char                vendor[9];
    char                product[17];

    /* User async block I/O */
    usbh_msc_io_cb_t    user_cb;
    void               *user_ctx;
    void               *active_data_buf;
    uint32_t            active_data_len;
    bool                active_dir_in;

    /* DMA-aligned BOT & scratch buffers */
    __ALIGNED(DCACHEROWSIZE) usbh_setup_t   setup_pkt;
    __ALIGNED(DCACHEROWSIZE) usbh_msc_cbw_t cbw;
    __ALIGNED(DCACHEROWSIZE) usbh_msc_csw_t csw;
    __ALIGNED(DCACHEROWSIZE) uint8_t        scratch[USBH_MSC_SECTOR_SIZE];
} usbh_msc_inst_t;

/* Class driver hooks invoked by usbh_core.c */
bool usbh_msc_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len);
void usbh_msc_disconnect(usbh_dev_t *dev);

/* Block I/O & query API (for FatFS diskio.c bridge) */
bool     usbh_msc_is_ready(uint8_t lun_idx);
uint64_t usbh_msc_get_sector_count(uint8_t lun_idx);
uint32_t usbh_msc_get_sector_size(uint8_t lun_idx);
bool     usbh_msc_read_sectors(uint8_t lun_idx, usbh_lba_t lba, uint16_t count, void *buf, usbh_msc_io_cb_t cb, void *ctx);
bool     usbh_msc_write_sectors(uint8_t lun_idx, usbh_lba_t lba, uint16_t count, const void *buf, usbh_msc_io_cb_t cb, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* USBH_MSC_H_ */
