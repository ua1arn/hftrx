/*
 * musb_dfu.c
 * USB DFU 1.1 / DfuSe implementation with dfu_inst_t context
 */

#include "hardware.h"
#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE)
#include "formats.h"

#if WITHUSBDFU
#include "src/usb/usbch9.h"
#include "clocks.h"
#include "bootloader.h"
#include "spi.h"
#include "src/fatfs/ff.h"
#include "src/fatfs/diskio.h"
#include "musb_dfu.h"

#include <string.h>
#include <inttypes.h>


#define DFU_DETACH                  0x00U
#define DFU_DNLOAD                  0x01U
#define DFU_UPLOAD                  0x02U
#define DFU_GETSTATUS               0x03U
#define DFU_CLRSTATUS               0x04U
#define DFU_GETSTATE                0x05U
#define DFU_ABORT                   0x06U

#define DFUSE_CMD_GET_COMMANDS      0x00U
#define DFUSE_CMD_SET_ADDRESS       0x21U
#define DFUSE_CMD_ERASE             0x41U
#define DFUSE_CMD_READ_UNPROTECT    0x92U

//#define FLASH_APP_BASE_ADDR         0x30040000UL
//#define FLASH_APP_SIZE              (960UL * 4096UL)
//#define FLASH_BOOT_BASE_ADDR        0x30000000UL
//#define FLASH_BOOT_SIZE             (64UL * 4096UL)


#if WIHSPIDFHW || WIHSPIDFSW
// flash memory

uint32_t bootimage_flash_init(void)
{
	testchipDATAFLASH();	// устанока кодов опрерации для скоростных режимов
	return 0;
}

uint32_t bootimage_flash_sector_size(void)
{
	return sectorsizeDATAFLASH();
}

uint32_t bootimage_flash_erase(uint64_t addr)
{
	sectoreraseDATAFLASH(addr);
	return 0;
}

// 0 - ok
// 1 - error
uint32_t bootimage_flash_write(uint_fast64_t addr, uint_fast64_t size, const uint8_t *buff)
{
	writeDATAFLASH(addr, buff, size);
	return 0;
}

// 0 - ok
// 1 - error
uint32_t bootimage_flash_read(uint_fast64_t addr, uint_fast64_t size, uint8_t *buff)
{
	readDATAFLASH(addr, buff, size);
	return 0;
}

static bool target_dfu_manifest(dfu_inst_t *dfu, uint8_t alt_setting)
{
	return false;
}

#define sBOOTLOADER_APPSIZE BOOTLOADER_APPSIZE

#elif defined WITHISUF2RAWDISK_DEV
// sd card/emmc

static bool target_dfu_manifest(dfu_inst_t *dfu, uint8_t alt_setting)
{
	const BYTE targetDEV = WITHISUF2RAWDISK_DEV;
	(void)dfu;
	(void)alt_setting;
#if WITHSDHCHW
	if (RES_OK != disk_ioctl(targetDEV, CTRL_SYNC, NULL))
	{
		return false;
	}
#endif
	return true;
}


uint32_t bootimage_flash_init(void)
{
	const BYTE targetDEV = WITHISUF2RAWDISK_DEV;
	if (disk_initialize(targetDEV) != 0)
	{
		return 1;
	}
	return 0;
}

uint32_t bootimage_flash_sector_size(void)
{
	//ASSERT(512 == USBD_DFU_FLASH_XFER_SIZE);
	return USBD_DFU_FLASH_XFER_SIZE;
}

uint32_t bootimage_flash_erase(uint64_t addr)
{
	(void)addr;
	return 0;
}

enum { ASCALE = (USBD_DFU_FLASH_XFER_SIZE / 512) };
uint32_t bootimage_flash_read(uint_fast64_t addr, uint_fast64_t size, uint8_t *buff)
{
	const BYTE targetDEV = WITHISUF2RAWDISK_DEV;
	static __NO_INIT __ALIGNED(DCACHEROWSIZE) uint8_t sec_buf[USBD_DFU_FLASH_XFER_SIZE];
	uint64_t cur_addr = addr;
	uint64_t rem      = size;
	uint8_t *dst      = buff;

	while (rem > 0)
	{
		const uint32_t sector = (uint32_t)(cur_addr / USBD_DFU_FLASH_XFER_SIZE);
		const uint32_t offset = (uint32_t)(cur_addr % USBD_DFU_FLASH_XFER_SIZE);
		const uint32_t space  = USBD_DFU_FLASH_XFER_SIZE - offset;
		const uint32_t chunk  = (rem < space) ? (uint32_t)rem : space;

		if (offset == 0 && chunk == USBD_DFU_FLASH_XFER_SIZE)
		{
			/* Full 512-byte aligned sector: read directly into destination buffer */
			if (RES_OK != disk_read(targetDEV, dst, sector * ASCALE, 1 * ASCALE))
			{
				return 1;
			}
		}
		else
		{
			/* Partial sector (unaligned start or trailing bytes < 512) */
			if (RES_OK != disk_read(targetDEV, sec_buf, sector * ASCALE, 1 * ASCALE))
			{
				return 1;
			}
			memcpy(dst, sec_buf + offset, chunk);
		}

		cur_addr += chunk;
		dst      += chunk;
		rem      -= chunk;
	}

	return 0;
}

uint32_t bootimage_flash_write(uint_fast64_t addr, uint_fast64_t size, const uint8_t *buff)
{
	const BYTE targetDEV = WITHISUF2RAWDISK_DEV;
	static __NO_INIT __ALIGNED(DCACHEROWSIZE) uint8_t sec_buf[USBD_DFU_FLASH_XFER_SIZE];
	uint64_t cur_addr = addr;
	uint64_t rem      = size;
	const uint8_t *src = buff;

	while (rem > 0)
	{
		const uint32_t sector     = (uint32_t)(cur_addr / USBD_DFU_FLASH_XFER_SIZE);
		const uint32_t offset     = (uint32_t)(cur_addr % USBD_DFU_FLASH_XFER_SIZE);
		const uint32_t space      = USBD_DFU_FLASH_XFER_SIZE - offset;
		const uint32_t chunk      = (rem < space) ? (uint32_t)rem : space;

		if (offset == 0 && chunk == USBD_DFU_FLASH_XFER_SIZE)
		{
			/* Полный выровненный сектор 512 байт — пишем напрямую */
			if (RES_OK != disk_write(targetDEV, src, sector * ASCALE, 1 * ASCALE))
			{
				return 1;
			}
		}
		else
		{
			/* Частичный сектор (начало не кратно 512 или последний некратный хвост):
			   читаем текущий сектор, накладываем наши байты и записываем обратно */
			if (RES_OK != disk_read(targetDEV, sec_buf, sector * ASCALE, 1 * ASCALE))
			{
				memset(sec_buf, 0xFF, USBD_DFU_FLASH_XFER_SIZE);
			}
			memcpy(sec_buf + offset, src, chunk);
			if (RES_OK != disk_write(targetDEV, sec_buf, sector * ASCALE, 1 * ASCALE))
			{
				return 1;
			}
		}

		cur_addr += chunk;
		src      += chunk;
		rem      -= chunk;
	}

	return 0;
}

uint64_t bootimage_flash_size(void)
{
	return 8 * 1024 * 1024;	//8 MB
}

#define sBOOTLOADER_APPSIZE (bootimage_flash_size() - BOOTLOADER_SELFSIZE)	// 2048 - 128

#else

static bool target_dfu_manifest(dfu_inst_t *dfu, uint8_t alt_setting)
{
	return false;
}


#endif

bool target_media_erase_sector_4k(uint32_t addr)
{
#if BOOTLOADER_SELFSIZE
	if (addr >= BOOTLOADER_SELFBASE && (addr + bootimage_flash_sector_size()) <= (BOOTLOADER_SELFBASE + BOOTLOADER_SELFSIZE))
	{
		uint32_t base = addr - BOOTLOADER_SELFBASE;
		if (bootimage_flash_erase(base))
			return false;
	}
#endif /* BOOTLOADER_SELFSIZE */
#if defined(sBOOTLOADER_APPSIZE)
	else if (addr >= BOOTLOADER_APPBASE && (addr + bootimage_flash_sector_size()) <= (BOOTLOADER_APPBASE + sBOOTLOADER_APPSIZE))
	{
		uint32_t base = addr - BOOTLOADER_SELFBASE;
		if (bootimage_flash_erase(base))
			return false;
	}
#endif /* BOOTLOADER_APPSIZE */
	(void)addr;
	return true;
}

bool target_media_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len)
{
#if BOOTLOADER_SELFSIZE
	if (addr >= BOOTLOADER_SELFBASE && (addr + len) <= (BOOTLOADER_SELFBASE + BOOTLOADER_SELFSIZE))
	{
		/* Physical write to bootloader region */
		const uint32_t base = addr - BOOTLOADER_SELFBASE;
		if (bootimage_flash_write(base, len, data))
		{
			return false;
		}
		return true;
	}
#endif /* BOOTLOADER_SELFSIZE */
#if defined(sBOOTLOADER_APPSIZE)
	if (addr >= BOOTLOADER_APPBASE && (addr + len) <= (BOOTLOADER_APPBASE + sBOOTLOADER_APPSIZE))
	{
		/* Physical write to application region */
		const uint32_t base = addr - BOOTLOADER_SELFBASE;
		if (bootimage_flash_write(base, len, data))
		{
			return false;
		}
		return true;
	}
#endif /* sBOOTLOADER_APPSIZE */
	return false;
}

bool target_media_read_bytes(uint32_t addr, uint8_t *data, uint32_t len)
{
#if BOOTLOADER_SELFSIZE
	if (addr >= BOOTLOADER_SELFBASE && (addr + len) <= (BOOTLOADER_SELFBASE + BOOTLOADER_SELFSIZE))
	{
		/* Physical read from bootloader region */
		const uint32_t base = addr - BOOTLOADER_SELFBASE;
		if (bootimage_flash_read(base, len, data))
		{
			return false;
		}
		return true;
	}
#endif /* BOOTLOADER_SELFSIZE */
#if defined(sBOOTLOADER_APPSIZE)
	if (addr >= BOOTLOADER_APPBASE && (addr + len) <= (BOOTLOADER_APPBASE + sBOOTLOADER_APPSIZE))
	{
		/* Physical read from application region */
		const uint32_t base = addr - BOOTLOADER_SELFBASE;
		if (bootimage_flash_read(base, len, data))
		{
			return false;
		}
		return true;
	}
#endif /* sBOOTLOADER_APPSIZE */
	return false;
}
static inline uint32_t read_u32_le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
			| ((uint32_t)p[3] << 24);
}

static bool dfuse_check_range(uint8_t alt_setting, uint32_t addr, uint32_t len)
{
	const uint32_t base = usbd_dfu_get_area_base(alt_setting);//(alt_setting == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
	const uint32_t size = usbd_dfu_get_area_size(alt_setting);//(alt_setting == 1) ? FLASH_BOOT_SIZE : FLASH_APP_SIZE;
//	const uint32_t base = (alt_setting == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
//	const uint32_t size = (alt_setting == 1) ? FLASH_BOOT_SIZE : FLASH_APP_SIZE;

	if (addr < base || (addr - base) + len > size)
	{
		return false;
	}
	return true;
}

// called in dpc function (user level)
static bool target_dfu_write_block(dfu_inst_t *dfu, uint8_t alt_setting,
		uint16_t block_num, const uint8_t *data, uint16_t len)
{
	if (block_num == 0)
	{
		if (len == 0)
		{
			return false;
		}

		switch (data[0])
		{
		case DFUSE_CMD_SET_ADDRESS:
			if (len < 5)
			{
				return false;
			}
			{
				const uint32_t new_addr = read_u32_le(&data[1]);
				if (!dfuse_check_range(alt_setting, new_addr, 0))
				{
					dfu->status = DFU_STATUS_ERR_ADDRESS;
					return false;
				}
				dfu->address_ptr = new_addr;
				return true;
			}

		case DFUSE_CMD_ERASE:
			if (len == 5)
			{
				const uint32_t erase_addr = read_u32_le(&data[1]);
				if (!dfuse_check_range(alt_setting, erase_addr, 4096))
				{
					dfu->status = DFU_STATUS_ERR_ADDRESS;
					return false;
				}
				if (!target_media_erase_sector_4k(erase_addr))
				{
					dfu->status = DFU_STATUS_ERR_ERASE;
					return false;
				}
				return true;
			}
			dfu->status = DFU_STATUS_ERR_TARGET;
			return false;

		case DFUSE_CMD_READ_UNPROTECT:
			return true;

		default:
			dfu->status = DFU_STATUS_ERR_UNKNOWN;
			return false;
		}
	}

	if (block_num >= 2)
	{
		const uint32_t target_addr = dfu->address_ptr
				+ (uint32_t)(block_num - 2) * DFU_TRANSFER_SIZE;
		if (!dfuse_check_range(alt_setting, target_addr, len))
		{
			dfu->status = DFU_STATUS_ERR_ADDRESS;
			return false;
		}
		if (!target_media_write_bytes(target_addr, data, len))
		{
			dfu->status = DFU_STATUS_ERR_PROG;
			return false;
		}
		return true;
	}

	dfu->status = DFU_STATUS_ERR_ADDRESS;
	return false;
}

static uint16_t target_dfu_read_block(dfu_inst_t *dfu, uint8_t alt_setting,
		uint16_t block_num, uint8_t *data, uint16_t max_len)
{
	if (block_num == 0)
	{
		static const uint8_t supported_cmds[] =
		{
			DFUSE_CMD_GET_COMMANDS,
			DFUSE_CMD_SET_ADDRESS,
			DFUSE_CMD_ERASE,
			DFUSE_CMD_READ_UNPROTECT
		};
		const uint16_t n = (max_len < sizeof(supported_cmds)) ? max_len : sizeof(supported_cmds);
		memcpy(data, supported_cmds, n);
		return n;
	}

	if (block_num >= 2)
	{
		const uint32_t base = usbd_dfu_get_area_base(alt_setting);//(alt_setting == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
		const uint32_t size = usbd_dfu_get_area_size(alt_setting);//(alt_setting == 1) ? FLASH_BOOT_SIZE : FLASH_APP_SIZE;
//		const uint32_t base = (alt_setting == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
//		const uint32_t size = (alt_setting == 1) ? FLASH_BOOT_SIZE : FLASH_APP_SIZE;
		const uint32_t start_addr = dfuse_check_range(alt_setting, dfu->address_ptr, 0)
				? dfu->address_ptr : base;
		const uint32_t read_addr = start_addr
				+ (uint32_t)(block_num - 2) * DFU_TRANSFER_SIZE;

		if (read_addr >= base + size)
		{
			return 0;
		}

		const uint32_t avail   = (base + size) - read_addr;
		const uint16_t to_read = (avail < max_len) ? (uint16_t)avail : max_len;
		if (!target_media_read_bytes(read_addr, data, to_read))
		{
			return 0;
		}
		return to_read;
	}

	return 0;
}

static void on_dfu_dnload_rx_done(uint8_t *buf, uint16_t len, void *ctx)
{
	(void)buf;
	dfu_inst_t * const dfu = (dfu_inst_t *)ctx;
	if (dfu == NULL)
	{
		return;
	}

	dfu->pending_len          = len;
	dfu->write_pending        = true;
	dfu->first_status_pending = true;
	dfu->state                = STATE_DFU_DNLOAD_SYNC;
}

static void dfu_poll_task(void *ctx)
{
	dfu_inst_t * const dfu = (dfu_inst_t *)ctx;
	if (dfu == NULL)
	{
		return;
	}

	if (dfu->write_pending)
	{
		const uint8_t alt = musb_get_alt_setting(dfu->iface_num);
		if (!target_dfu_write_block(dfu, alt, dfu->pending_block, dfu->xfer_buf,
				dfu->pending_len))
		{
			dfu->status = DFU_STATUS_ERR_WRITE;
			dfu->state  = STATE_DFU_ERROR;
		}
		dfu->write_pending = false;
	}

	if (dfu->manifest_pending)
	{
		const uint8_t alt = musb_get_alt_setting(dfu->iface_num);
		if (!target_dfu_manifest(dfu, alt))
		{
			dfu->status = DFU_STATUS_ERR_FIRMWARE;
			dfu->state  = STATE_DFU_ERROR;
		}
		dfu->manifest_pending = false;
	}

	if (dfu->read_pending)
	{
		const uint8_t  alt      = musb_get_alt_setting(dfu->iface_num);
		const uint16_t req_len  = dfu->pending_len;
		const uint16_t read_len = target_dfu_read_block(dfu, alt, dfu->pending_block,
				dfu->xfer_buf, req_len);

		dfu->read_pending = false;
		dfu->state        = (read_len < req_len) ? STATE_DFU_IDLE : STATE_DFU_UPLOAD_IDLE;
		ep0_complete_deferred_tx(dfu->xfer_buf, read_len);
	}
}
void dfu_set_interface(dfu_inst_t *dfu, uint8_t alt)
{
	if (dfu == NULL)
	{
		return;
	}
	dfu->address_ptr          = usbd_dfu_get_area_base(alt);//(alt == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
	dfu->state                = STATE_DFU_IDLE;
	dfu->status               = DFU_STATUS_OK;
	dfu->write_pending        = false;
	dfu->read_pending         = false;
	dfu->manifest_pending     = false;
	dfu->first_status_pending = false;
}

bool dfu_handle_class_request(const usb_setup_t *setup, void *ctx)
{
	dfu_inst_t * const dfu = (dfu_inst_t *)ctx;
	if (dfu == NULL || (setup->wIndex & 0xFF) != dfu->iface_num)
	{
		return false;
	}

	switch (setup->bRequest)
	{
	case DFU_DNLOAD:
		if (dfu->state != STATE_DFU_IDLE && dfu->state != STATE_DFU_DNLOAD_IDLE)
		{
			dfu->state  = STATE_DFU_ERROR;
			dfu->status = DFU_STATUS_ERR_STALLEDPKT;
			return false;
		}
		if (setup->wLength == 0)
		{
			dfu->manifest_pending     = true;
			dfu->first_status_pending = true;
			dfu->state                = STATE_DFU_MANIFEST_SYNC;
			return true;
		}
		dfu->pending_block = setup->wValue;
		return ep0_start_rx(setup, dfu->xfer_buf, DFU_TRANSFER_SIZE,
				on_dfu_dnload_rx_done, dfu);

	case DFU_UPLOAD:
		if (dfu->state != STATE_DFU_IDLE && dfu->state != STATE_DFU_UPLOAD_IDLE)
		{
			dfu->state  = STATE_DFU_ERROR;
			dfu->status = DFU_STATUS_ERR_STALLEDPKT;
			return false;
		}
		{
			const uint16_t max_read = (setup->wLength > DFU_TRANSFER_SIZE) ? DFU_TRANSFER_SIZE : setup->wLength;
			if (setup->wValue == 0)
			{
				/* Get Commands: fast RAM response inside IRQ */
				const uint8_t  alt      = musb_get_alt_setting(dfu->iface_num);
				const uint16_t read_len = target_dfu_read_block(dfu, alt, 0, dfu->xfer_buf, max_read);
				dfu->state = (read_len < max_read) ? STATE_DFU_IDLE : STATE_DFU_UPLOAD_IDLE;
				return ep0_start_tx(setup, dfu->xfer_buf, read_len);
			}

			/* Flash read: defer to user-level DPC task */
			dfu->pending_block = setup->wValue;
			dfu->pending_len   = max_read;
			dfu->read_pending  = true;
			return ep0_start_tx_deferred(setup);
		}

	case DFU_GETSTATUS:
	{
		uint32_t poll_timeout_ms = 0;

		switch (dfu->state)
		{
		case STATE_DFU_DNLOAD_SYNC:
			if (dfu->write_pending || dfu->first_status_pending)
			{
				dfu->first_status_pending = false;
				dfu->state = STATE_DFU_DNBUSY;
				if (dfu->pending_block == 0 && dfu->pending_len >= 5 && dfu->xfer_buf[0] == DFUSE_CMD_ERASE)
				{
					poll_timeout_ms = 20;
				}
				else
				{
					poll_timeout_ms = 1;
				}
			}
			else
			{
				dfu->state = STATE_DFU_DNLOAD_IDLE;
			}
			break;

		case STATE_DFU_DNBUSY:
			if (dfu->write_pending)
			{
				poll_timeout_ms = 10;
			}
			else
			{
				dfu->state = STATE_DFU_DNLOAD_IDLE;
			}
			break;

		case STATE_DFU_MANIFEST_SYNC:
			if (dfu->manifest_pending || dfu->first_status_pending)
			{
				dfu->first_status_pending = false;
				dfu->state                = STATE_DFU_MANIFEST;
				poll_timeout_ms           = 10;
			}
			else
			{
				dfu->state = STATE_DFU_IDLE;
			}
			break;

		case STATE_DFU_MANIFEST:
			if (dfu->manifest_pending)
			{
				poll_timeout_ms = 10;
			}
			else
			{
				dfu->state = STATE_DFU_IDLE;
			}
			break;

		default:
			break;
		}

		dfu->status_resp.bStatus          = (uint8_t)dfu->status;
		dfu->status_resp.bwPollTimeout[0] = (uint8_t)(poll_timeout_ms & 0xFF);
		dfu->status_resp.bwPollTimeout[1] = (uint8_t)((poll_timeout_ms >> 8) & 0xFF);
		dfu->status_resp.bwPollTimeout[2] = (uint8_t)((poll_timeout_ms >> 16) & 0xFF);
		dfu->status_resp.bState           = (uint8_t)dfu->state;
		dfu->status_resp.iString          = 0;

		return ep0_start_tx(setup, &dfu->status_resp, sizeof(dfu->status_resp));
	}

	case DFU_CLRSTATUS:
		if (dfu->state == STATE_DFU_ERROR)
		{
			dfu->state  = STATE_DFU_IDLE;
			dfu->status = DFU_STATUS_OK;
			return true;
		}
		return false;

	case DFU_GETSTATE:
		return ep0_send_u8(setup, (uint8_t)dfu->state);

	case DFU_ABORT:
		dfu->state                = STATE_DFU_IDLE;
		dfu->status               = DFU_STATUS_OK;
		dfu->write_pending        = false;
		dfu->read_pending         = false;
		dfu->manifest_pending     = false;
		dfu->first_status_pending = false;
		return true;

	case DFU_DETACH:
		return true;

	default:
		return false;
	}
}

void dfu_reset_state(void *ctx)
{
	dfu_inst_t * const dfu = (dfu_inst_t *)ctx;
	if (dfu == NULL)
	{
		return;
	}
	dfu->address_ptr          = usbd_dfu_get_area_base(0);
	dfu->state                = STATE_DFU_IDLE;
	dfu->status               = DFU_STATUS_OK;
	dfu->write_pending        = false;
	dfu->read_pending         = false;
	dfu->manifest_pending     = false;
	dfu->first_status_pending = false;
}

static void dfu_set_interface_cb(uint8_t iface_num, uint8_t alt_setting, void *ctx)
{
	dfu_inst_t * const dfu = (dfu_inst_t *)ctx;
	if (dfu != NULL && iface_num == dfu->iface_num)
	{
		dfu_set_interface(dfu, alt_setting);
	}
}

static const musb_func_vtable_t g_dfu_vtable = {
	.name                 = "DFU",
	.configure_endpoints  = NULL,
	.handle_class_request = dfu_handle_class_request,
	.set_interface        = dfu_set_interface_cb,
	.reset                = dfu_reset_state,
};

void dfu_init_instance(dfu_inst_t *dfu, uint8_t iface_num)
{
	memset(dfu, 0, sizeof(*dfu));
	dfu->iface_num   = iface_num;
	dfu->state       = STATE_DFU_IDLE;
	dfu->status      = DFU_STATUS_OK;
	dfu->address_ptr = usbd_dfu_get_area_base(0);
	dpcobj_initialize(&dfu->dpcobj, dfu_poll_task, dfu, "dfu_poll_task");
	board_dpc_addentry(&dfu->dpcobj, board_dpc_coreid());

	bootimage_flash_init();
}

static dfu_inst_t g_dfu_inst_storage;

void dfu_register(musb_dev_t *dev)
{
    dfu_inst_t * const dfu = &g_dfu_inst_storage;
    dfu_init_instance(dfu, INTERFACE_DFU_CONTROL);
    musb_register_function(dev, &dfu->node, &g_dfu_vtable, dfu);
}

#endif /* WITHUSBDFU */
#endif
