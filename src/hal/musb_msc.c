/*
 * musb_msc.c
 * USB Mass Storage (BOT) / UF2 implementation with msc_inst_t context
 */

#include "hardware.h"
#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && ! (WITHTINYUSB && CFG_TUD_ENABLED)
#if WITHUSBDMSC
#include "usbd_def.h"
#include "musb_msc.h"
#include "buffers.h"
#include "src/usb/usbch9.h"
#include <string.h>


#include "src/uf2.h"

static void msc_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void *ctx);
static void msc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx);

static void msc_send_csw(uint8_t status, msc_inst_t *msc) {
    msc->csw.dSignature   = 0x53425355UL;
    msc->csw.dTag         = msc->cbw.dTag;
    msc->csw.dDataResidue = (msc->cbw.dDataTransferLength > msc->transferred)
                          ? (msc->cbw.dDataTransferLength - msc->transferred)
                          : 0;
    msc->csw.bStatus      = status;
    msc->state            = BOT_STATE_SEND_CSW;
    usb_bulk_transmit(msc->ep_in, &msc->csw, sizeof(msc->csw), false, msc_ep_in_cb, msc);
}

static void msc_process_cbw(msc_inst_t *msc) {
    msc->transferred = 0;

    switch (msc->cbw.CB[0]) {
        case 0x00: /* TEST UNIT READY */
        case 0x1E: /* PREVENT ALLOW MEDIUM REMOVAL */
        case 0x35: /* SYNCHRONIZE CACHE (10) */
            msc_send_csw(0, msc);
            break;

        case 0x12: /* INQUIRY */
        {
            static const uint8_t inq[36] = {
                0x00, 0x80, 0x02, 0x02, 31, 0, 0, 0,
                'A','l','l','w','i','n','n','e',
                'F','a','l','c','o','n',' ','U','F','2',' ','D','i','s','k',' ',
                '1','.','0','0'
            };
            const uint16_t len = (msc->cbw.dDataTransferLength < 36) ? (uint16_t)msc->cbw.dDataTransferLength : 36;
            memcpy(msc->sector_buf, inq, len);
            msc->transferred  = len;
            msc->state        = BOT_STATE_DATA_IN;
            msc->scsi_blk_cnt = 0;
            usb_bulk_transmit(msc->ep_in, msc->sector_buf, len, false, msc_ep_in_cb, msc);
            break;
        }

        case 0x03: /* REQUEST SENSE */
        {
            const uint16_t len = (msc->cbw.dDataTransferLength < 18) ? (uint16_t)msc->cbw.dDataTransferLength : 18;
            memset(msc->sector_buf, 0, 18);
            msc->sector_buf[0] = 0x70;
            msc->sector_buf[7] = 10;
            msc->transferred   = len;
            msc->state         = BOT_STATE_DATA_IN;
            msc->scsi_blk_cnt  = 0;
            usb_bulk_transmit(msc->ep_in, msc->sector_buf, len, false, msc_ep_in_cb, msc);
            break;
        }

        case 0x23: /* READ FORMAT CAPACITIES */
        {
            const uint64_t blk_cnt = handle_sectors_count();
            memset(msc->sector_buf, 0, 12);
            msc->sector_buf[3]  = 0x08;
            msc->sector_buf[4]  = (uint8_t)(blk_cnt >> 24);
            msc->sector_buf[5]  = (uint8_t)(blk_cnt >> 16);
            msc->sector_buf[6]  = (uint8_t)(blk_cnt >> 8);
            msc->sector_buf[7]  = (uint8_t)(blk_cnt);
            msc->sector_buf[8]  = 0x02;
            msc->sector_buf[9]  = 0x00;
            msc->sector_buf[10] = 0x02;
            msc->sector_buf[11] = 0x00;

            const uint16_t len = (msc->cbw.dDataTransferLength < 12) ? (uint16_t)msc->cbw.dDataTransferLength : 12;
            msc->transferred  = len;
            msc->state        = BOT_STATE_DATA_IN;
            msc->scsi_blk_cnt = 0;
            usb_bulk_transmit(msc->ep_in, msc->sector_buf, len, false, msc_ep_in_cb, msc);
            break;
        }

        case 0x25: /* READ CAPACITY (10) */
        {
            const uint64_t last_lba = handle_sectors_count() - 1;
            msc->sector_buf[0] = (uint8_t)(last_lba >> 24);
            msc->sector_buf[1] = (uint8_t)(last_lba >> 16);
            msc->sector_buf[2] = (uint8_t)(last_lba >> 8);
            msc->sector_buf[3] = (uint8_t)(last_lba);
            msc->sector_buf[4] = 0; msc->sector_buf[5] = 0;
            msc->sector_buf[6] = 0x02; msc->sector_buf[7] = 0x00;

            const uint16_t len = (msc->cbw.dDataTransferLength < 8) ? (uint16_t)msc->cbw.dDataTransferLength : 8;
            msc->transferred  = len;
            msc->state        = BOT_STATE_DATA_IN;
            msc->scsi_blk_cnt = 0;
            usb_bulk_transmit(msc->ep_in, msc->sector_buf, len, false, msc_ep_in_cb, msc);
            break;
        }

        case 0x1A: /* MODE SENSE (6) */
        {
            const uint16_t len = (msc->cbw.dDataTransferLength < 4) ? (uint16_t)msc->cbw.dDataTransferLength : 4;
            memset(msc->sector_buf, 0, 4);
            msc->sector_buf[0] = 3;
            msc->transferred   = len;
            msc->state         = BOT_STATE_DATA_IN;
            msc->scsi_blk_cnt  = 0;
            usb_bulk_transmit(msc->ep_in, msc->sector_buf, len, false, msc_ep_in_cb, msc);
            break;
        }
        case 0x28: /* READ (10) */
            msc->scsi_lba     = ((uint64_t)msc->cbw.CB[2] << 24) | ((uint64_t)msc->cbw.CB[3] << 16)

                              | ((uint64_t)msc->cbw.CB[4] << 8)  | (uint64_t)msc->cbw.CB[5];
            msc->scsi_blk_cnt = ((uint64_t)msc->cbw.CB[7] << 8)  | (uint64_t)msc->cbw.CB[8];

            if (msc->scsi_blk_cnt == 0) {
                msc_send_csw(0, msc);
            } else {
                const uint64_t blks  = (msc->scsi_blk_cnt > MSC_BUF_SECTORS) ? MSC_BUF_SECTORS : msc->scsi_blk_cnt;
                const uint64_t bytes = blks * MSC_SECTOR_SIZE;
                handle_block_read(msc->scsi_lba, blks, msc->sector_buf);
                msc->scsi_lba     += blks;
                msc->scsi_blk_cnt -= blks;
                msc->transferred  += bytes;
                msc->state         = BOT_STATE_DATA_IN;
                usb_bulk_transmit(msc->ep_in, msc->sector_buf, bytes, false, msc_ep_in_cb, msc);
            }
            break;

        case 0x2A: /* WRITE (10) */
            msc->scsi_lba     = ((uint64_t)msc->cbw.CB[2] << 24) | ((uint64_t)msc->cbw.CB[3] << 16)

                              | ((uint64_t)msc->cbw.CB[4] << 8)  | (uint64_t)msc->cbw.CB[5];
            msc->scsi_blk_cnt = ((uint64_t)msc->cbw.CB[7] << 8)  | (uint64_t)msc->cbw.CB[8];

            if (msc->scsi_blk_cnt == 0) {
                msc_send_csw(0, msc);
            } else {
                const uint64_t blks = (msc->scsi_blk_cnt > MSC_BUF_SECTORS) ? MSC_BUF_SECTORS : msc->scsi_blk_cnt;
                msc->cur_xfer_blks = blks;
                msc->state = BOT_STATE_DATA_OUT;
                usb_bulk_receive(msc->ep_out, msc->sector_buf, blks * MSC_SECTOR_SIZE, msc_ep_out_cb, msc);
            }
            break;

        default:
            msc_send_csw(1, msc);
            break;
    }
}

static void msc_unstall_cb(uint8_t ep_num, void *ctx) {
    (void)ep_num;
    msc_send_csw(0, (msc_inst_t *)ctx);
}

static void msc_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void *ctx) {
    (void)ep_num;
    (void)sent_len;
    msc_inst_t * const msc = (msc_inst_t *)ctx;
    if (msc == NULL) return;

    if (msc->state == BOT_STATE_DATA_IN) {
        if (msc->scsi_blk_cnt > 0) {
            const uint32_t blks  = (msc->scsi_blk_cnt > MSC_BUF_SECTORS) ? MSC_BUF_SECTORS : msc->scsi_blk_cnt;
            const uint32_t bytes = blks * MSC_SECTOR_SIZE;
            handle_block_read(msc->scsi_lba, blks, msc->sector_buf);
            msc->scsi_lba     += blks;
            msc->scsi_blk_cnt -= blks;
            msc->transferred  += bytes;
            usb_bulk_transmit(msc->ep_in, msc->sector_buf, bytes, false, msc_ep_in_cb, msc);
        } else if (msc->transferred < msc->cbw.dDataTransferLength) {
            /* BOT Case 5 (Hi > Di): fewer bytes sent than requested -> halt IN pipe */
            usb_ep_in_halt(msc->ep_in, msc_unstall_cb, msc);
        } else {
            msc_send_csw(0, msc);
        }
    } else if (msc->state == BOT_STATE_SEND_CSW) {
        msc->state = BOT_STATE_IDLE;
        usb_bulk_receive(msc->ep_out, &msc->cbw, sizeof(msc->cbw), msc_ep_out_cb, msc);
    }
}

static void msc_poll_task(void *ctx) {
    msc_inst_t * const msc = (msc_inst_t *)ctx;
    if (msc == NULL || !msc->write_pending) return;

    const uint32_t blks  = msc->cur_xfer_blks;
    const uint32_t bytes = blks * MSC_SECTOR_SIZE;
    const bool     ok    = handle_block_write(msc->scsi_lba, blks, msc->sector_buf);
    msc->write_pending = false;
    msc->scsi_lba     += blks;
    msc->scsi_blk_cnt -= blks;
    msc->transferred  += bytes;

    if (!ok) {
        msc_send_csw(1, msc);
    } else if (msc->scsi_blk_cnt > 0) {
        const uint32_t next_blks = (msc->scsi_blk_cnt > MSC_BUF_SECTORS) ? MSC_BUF_SECTORS : msc->scsi_blk_cnt;
        msc->cur_xfer_blks = next_blks;
        usb_bulk_receive(msc->ep_out, msc->sector_buf, next_blks * MSC_SECTOR_SIZE, msc_ep_out_cb, msc);
    } else {
        msc_send_csw(0, msc);
    }
}

static void msc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx) {
    (void)ep_num;
    (void)buf;
    msc_inst_t * const msc = (msc_inst_t *)ctx;
    if (msc == NULL) return;

    if (msc->state == BOT_STATE_IDLE) {
        if (recv_len == sizeof(msc_cbw_t) && msc->cbw.dSignature == 0x43425355UL) {
            msc_process_cbw(msc);
        } else {
            usb_bulk_receive(msc->ep_out, &msc->cbw, sizeof(msc->cbw), msc_ep_out_cb, msc);
        }
    } else if (msc->state == BOT_STATE_DATA_OUT) {
        msc->write_pending = true;
    }
}

bool msc_handle_class_request(const usb_setup_t *setup, void *ctx) {
    msc_inst_t * const msc = (msc_inst_t *)ctx;
    if (msc == NULL || (setup->wIndex & 0xFF) != msc->iface_num) {
        return false;
    }
    if (setup->bRequest == 0xFE) { /* GET_MAX_LUN */
        return ep0_send_u8(setup, 0);
    }
    if (setup->bRequest == 0xFF) { /* BOT_RESET */
        msc->state = BOT_STATE_IDLE;
        return true;
    }
    return false;
}

void msc_init_instance(msc_inst_t *msc, uint8_t iface_num, uint8_t ep_in, uint8_t ep_out) {
    memset(msc, 0, sizeof(*msc));
    msc->iface_num = iface_num;
    msc->ep_in     = ep_in & 0x0F;
    msc->ep_out    = ep_out & 0x0F;
    msc->state     = BOT_STATE_IDLE;

    dpcobj_initialize(&msc->dpcobj, msc_poll_task, msc, "msc_uf2_poll_task");
    board_dpc_addentry(&msc->dpcobj, board_dpc_coreid());
}

void msc_configure_endpoints(uint16_t *addr, void *ctx) {
    msc_inst_t * const msc = (msc_inst_t *)ctx;
    if (msc == NULL) return;

    const uint16_t mps = musb_is_high_speed() ? MSC_DATA_MAX_PACKET_SIZE_HS : MSC_DATA_MAX_PACKET_SIZE_FS;
    const uint8_t  sz  = (mps == 512) ? FIFO_SZ_512 : FIFO_SZ_64;

    if (msc->ep_in == msc->ep_out) {
        usb_ep_set_embedded_dma(msc->ep_in, 0, 1);
    } else {
        usb_ep_set_embedded_dma(msc->ep_in,  0, MUSB_USB_DMA_NONE);
        usb_ep_set_embedded_dma(msc->ep_out, MUSB_USB_DMA_NONE, 1);
    }

    usb_ep_in_open(msc->ep_in,   mps, *addr, sz, false); *addr = musb_fifo_alloc_next(*addr, mps, false);
    usb_ep_out_open(msc->ep_out, mps, *addr, sz, false); *addr = musb_fifo_alloc_next(*addr, mps, false);

    msc->state         = BOT_STATE_IDLE;
    msc->write_pending = false;
    usb_bulk_receive(msc->ep_out, &msc->cbw, sizeof(msc->cbw), msc_ep_out_cb, msc);
}

#endif /* WITHUSBDMSC */
#endif
