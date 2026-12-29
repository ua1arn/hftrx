/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"	/* sprintf() replacement */
#include <ctype.h>
#include <string.h>

#if 1//WITHUSEAUDIOREC

//#include "board.h"
#include "sdcard.h"
#include "ff.h"	
#include "diskio.h"		/* FatFs lower layer API */

#if WITHUSERAMDISK

static __NO_INIT ALIGNX_BEGIN
	uint8_t ramdiskbuff [(uint_fast64_t) WITHUSERAMDISKSIZEKB * 1024 / FF_MAX_SS][FF_MAX_SS]
	ALIGNX_END;

uintptr_t getRamDiskBase(void)
{
	return (uintptr_t) ramdiskbuff;
}

size_t handle_disk_size(void)
{
	return sizeof ramdiskbuff;
}

// for _USE_MKFS
static
DRESULT RAMDISK_Get_Block_Size (
	BYTE drv,		/* Physical drive nmuber (0..) */
	DWORD  *buff	/* Data buffer to store read data */
	)
{
	* buff = 1;
	return RES_OK;
}

// for _USE_MKFS
static
DRESULT RAMDISK_Get_Sector_Count (
	BYTE drv,		/* Physical drive nmuber (0..) */
	LBA_t  *buff	/* Data buffer to store read data */
	)
{
	//PRINTF(PSTR("RAMDISK_Get_Sector_Count: drv=%d\n"), (int) drv);
	* buff = (uint_fast64_t) WITHUSERAMDISKSIZEKB * 1024 / FF_MAX_SS;
	return RES_OK;
}

/* запись буферизированных данных на носитель */
static
DRESULT RAMDISK_Sync(BYTE drv)
{
	return RES_OK;
}

static
DSTATUS RAMDISK_Initialize (
	BYTE drv				/* Physical drive nmuber (0..) */
)
{
	return 0;
}


static
DSTATUS RAMDISK_Status (
	BYTE drv		/* Physical drive nmuber (0..) */
)
{
	return 0;
}

// write a size Byte big block beginning at the address.
static
DRESULT RAMDISK_disk_write(
	BYTE drv,			/* Physical drive nmuber (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	memcpy(ramdiskbuff [sector], buff, count * FF_MAX_SS);
	return RES_OK;
}

// read a size Byte big block beginning at the address.
static
DRESULT RAMDISK_disk_read(
	BYTE drv,			/* Physical drive nmuber (0..) */
	BYTE *buff,		/* Data buffer to store read data */
	LBA_t sector,	/* Sector address (LBA) */
	UINT count		/* Number of sectors to read */
	)
{
	memcpy(buff, ramdiskbuff [sector], count * FF_MAX_SS);
	return RES_OK;
}

const struct drvfunc RAMDISK_drvfunc =
{
	RAMDISK_Initialize,
	RAMDISK_Status,
	RAMDISK_Sync,
	RAMDISK_disk_write,
	RAMDISK_disk_read,
	RAMDISK_Get_Sector_Count,
	RAMDISK_Get_Block_Size,
};

// device-mode virtual disk access
bool handle_block_read(uint_fast64_t start,unsigned int nblock,void *pBuffer)
{
    //PRINTF("handle_block_read: lba=%u, n=%u\n", (unsigned) start, nblock);
	memcpy(pBuffer, ramdiskbuff [start], nblock * FF_MAX_SS);
	return true;
}
// device-mode virtual disk access
bool handle_block_write(uint_fast64_t start,unsigned int nblock,const void *pBuffer)
{
    //PRINTF("handle_block_write: lba=%u, n=%u\n", (unsigned) start, nblock);
	memcpy(ramdiskbuff [start], pBuffer, nblock * FF_MAX_SS);
	return true;
}

uint_fast64_t handle_sectors_count(void)
{
	return (uint_fast64_t) WITHUSERAMDISKSIZEKB * 1024 / FF_MAX_SS;
}

#endif /* WITHUSERAMDISK */

#if WITHUSEUF2DISK

#include "src/uf2.h"

UF2_State_t gUF2_State;

#if 0
// for _USE_MKFS
static
DRESULT U2FDISK_Get_Block_Size (
	BYTE drv,		/* Physical drive nmuber (0..) */
	DWORD  *buff	/* Data buffer to store read data */
	)
{
	* buff = 1;
	return RES_OK;
}

// for _USE_MKFS
static
DRESULT U2FDISK_Get_Sector_Count (
	BYTE drv,		/* Physical drive nmuber (0..) */
	LBA_t  *buff	/* Data buffer to store read data */
	)
{
	//PRINTF(PSTR("U2FDISK_Get_Sector_Count: drv=%d\n"), (int) drv);
	* buff = FLASH_NUM_SECTORS;
	return RES_OK;
}

/* запись буферизированных данных на носитель */
static
DRESULT U2FDISK_Sync(BYTE drv)
{
	return RES_OK;
}

static
DSTATUS U2FDISK_Initialize (
	BYTE drv				/* Physical drive nmuber (0..) */
)
{
	uf2_init(& gUF2_State);
	return 0;
}


static
DSTATUS U2FDISK_Status (
	BYTE drv		/* Physical drive nmuber (0..) */
)
{
	return 0;
}

// write a size Byte big block beginning at the address.
static
DRESULT U2FDISK_disk_write(
	BYTE drv,			/* Physical drive nmuber (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	while (count --)
	{
		uf2_process_block(& gUF2_State, buff);
		buff += FF_MAX_SS;
	}
	return RES_OK;
}

// read a size Byte big block beginning at the address.
static DRESULT
U2FDISK_disk_read(
	BYTE drv,			/* Physical drive nmuber (0..) */
	BYTE *buff,		/* Data buffer to store read data */
	LBA_t sector,	/* Sector address (LBA) */
	UINT count		/* Number of sectors to read */
	)
{
	while (count --)
	{
		ghost_fat_read_sector(sector, buff);
		buff += FF_MAX_SS;
		sector += 1;
	}
	return RES_OK;
}

const struct drvfunc U2FDISK_drvfunc =
{
	U2FDISK_Initialize,
	U2FDISK_Status,
	U2FDISK_Sync,
	U2FDISK_disk_write,
	U2FDISK_disk_read,
	U2FDISK_Get_Sector_Count,
	U2FDISK_Get_Block_Size,
};
#endif

size_t handle_disk_size(void)
{
	return (size_t) FLASH_NUM_SECTORS * FF_MAX_SS;
}

// device-mode virtual disk access
bool handle_block_read(uint_fast64_t start,unsigned int nblock,void *pBuffer)
{
	uint8_t * buff = (uint8_t *) pBuffer;
	while (nblock --)
	{
		ghost_fat_read_sector(start, buff);
		buff += FF_MAX_SS;
		start += 1;
	}
	return true;
}
// device-mode virtual disk access
bool handle_block_write(uint_fast64_t start,unsigned int nblock,const void *pBuffer)
{
    //PRINTF("handle_block_write: lba=%u, n=%u\n", (unsigned) start, nblock);
	uint8_t * buff = (uint8_t *) pBuffer;
	while (nblock --)
	{
		uf2_process_block(& gUF2_State, buff);
		buff += FF_MAX_SS;
		start += 1;
	}
	return true;
}

uint_fast64_t handle_sectors_count(void)
{
	return FLASH_NUM_SECTORS;
}

void handle_u2f_init(void)
{
	uf2_init(& gUF2_State);

}

extern bool flash_erase_sector_4k(uint32_t sector_addr)
{
	return true;
}
extern bool flash_write(uint32_t addr, const uint8_t *data, uint32_t len)
{
	//printhex_titled(addr, data, len, "flash_write");
	return true;
}

#endif /* WITHUSEUF2DISK */

static const struct drvfunc * const drvfuncs [] =
{
#if WITHUSEUSBFLASH
	& USBH_drvfunc,
#endif /* WITHUSEUSBFLASH */
#if WITHUSESDCARD && WITHSDHCHW
	& SD_drvfunc,	// SD CARD
#endif /* WITHUSESDCARD */
#if WITHUSEEMMC && WITHSDHCHW
	& EMMC_drvfunc,	// eMMC
#endif /* WITHUSESDCARD */
#if WITHUSESDCARD && ! WITHSDHCHW
	//& MMC_drvfunc,
#endif /* WITHUSESDCARD && ! WITHSDHCHW */
#if WITHUSERAMDISK
	& RAMDISK_drvfunc,
#endif /* WITHUSERAMDISK */
#if WITHUSEUF2DISK
	//& U2FDISK_drvfunc,
#endif /* WITHUSEUF2DISK */
};
/*
	TODO:

	If the card responds to CMD8, the response of ACMD41 includes the CCS field information. CCS is
	valid when the card returns ready (the busy bit is set to 1). CCS=0 means that the card is SDSC.
	CCS=1 means that the card is SDHC or SDXC.

 */


#if FF_MULTI_PARTITION	/* Volume - Partition resolution table */
PARTITION VolToPart[] = {
	{0, 0},	/* "0:" <== Disk# 0, auto detect */
	{1, 0},	/* "1:" <== Disk# 1, auto detect */
	{2, 0},	/* "2:" <== Disk# 2, auto detect */
	{3, 1},	/* "3:" <== Disk# 3, 1st partition */
	{3, 2},	/* "4:" <== Disk# 3, 2nd partition */
	{3, 3},	/* "5:" <== Disk# 3, 3rd partition */
	{4, 0},	/* "6:" <== Disk# 4, auto detect */
	{5, 0}	/* "7:" <== Disk# 5, auto detect */
};
#endif /* FF_MULTI_PARTITION */

/* Check physical drive status */
DSTATUS disk_initialize (
	BYTE drv				/* Physical drive nmuber (0..) */
)
{
	//PRINTF(PSTR("disk_initialize drv=%u (n=%u)\n"), drv, (sizeof drvfuncs / sizeof drvfuncs [0]));
	if (drv < (sizeof drvfuncs / sizeof drvfuncs [0]))
		return drvfuncs [drv]->Initialize(drv);	// detect media
	return STA_NOINIT;
}

DSTATUS disk_status (
	BYTE drv		/* Physical drive nmuber (0..) */
)
{
	if (drv < (sizeof drvfuncs / sizeof drvfuncs [0]))
		return drvfuncs [drv]->Status(drv);
	return STA_NODISK;
}

DRESULT disk_read (
	BYTE drv,		/* Physical drive nmuber (0..) */
	BYTE *buff,		/* Data buffer to store read data */
	LBA_t sector,	/* Sector address (LBA) */
	UINT count		/* Number of sectors to read */
)
{
	if (drv < (sizeof drvfuncs / sizeof drvfuncs [0]))
		return drvfuncs [drv]->Disk_read(drv, buff, sector, count);
	return STA_NODISK;
}

DRESULT disk_write (
	BYTE drv,			/* Physical drive nmuber (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
)
{
	if (drv < (sizeof drvfuncs / sizeof drvfuncs [0]))
		return drvfuncs [drv]->Disk_write(drv, buff, sector, count);
	return STA_NODISK;
}

DRESULT disk_ioctl (
	BYTE drv,		/* Physical drive nmuber (0..) */
	BYTE ctrl,		/* Control code */
	void *buff		/* Buffer to send/receive control data */
)
{
	if (drv < (sizeof drvfuncs / sizeof drvfuncs [0]))
	{
		switch (ctrl)
		{
		case CTRL_SYNC:
			return drvfuncs [drv]->Sync(drv);

		// for _USE_MKFS
		case GET_SECTOR_COUNT:
			return drvfuncs [drv]->Get_Sector_Count(drv, buff);

		// for _USE_MKFS
		case GET_BLOCK_SIZE:
			return drvfuncs [drv]->Get_Block_Size(drv, buff);

		case GET_SECTOR_SIZE:
			* (WORD *) buff = 512;
			return RES_OK;
		/*
		case CTRL_TRIM:
			return RES_PARERR;
		 */

		}
		PRINTF(PSTR("Unsupported ioctl: ctrl = %u\n"), ctrl);
		return RES_PARERR;
	}
	return STA_NODISK;
}


/*---------------------------------------------------------*/
/* User Provided Timer Function for FatFs module           */
/*---------------------------------------------------------*/

DWORD get_fattime (void)
{
	uint_fast16_t year;
	uint_fast8_t month, day;
	uint_fast8_t hour, minute, seconds;

	board_rtc_cached_getdatetime(& year, & month, & day, & hour, & minute, & seconds);

	return	  ((DWORD)(year - 1980) << 25)	/* Year = 2012 */
			| ((DWORD)month << 21)				/* Month = 1 */
			| ((DWORD)day << 16)				/* Day_m = 1*/
			| ((DWORD)hour << 11)				/* Hour = 0 */
			| ((DWORD)minute << 5)				/* Min = 0 */
			| ((DWORD)seconds >> 1);				/* Sec = 0 */
}

#endif /* WITHUSEAUDIOREC */
