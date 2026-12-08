#include "hardware.h"
#include "formats.h"
#include "clocks.h"
#include "smhc_sd.h"
#include "sdcard.h"
#include <string.h>


static sdhci_t sdhci0;

static
DSTATUS SD_Initialize (
	BYTE drv				/* Physical drive nmuber (0..) */
)
{
	sdcardhw_initialize();
	//PRINTF(PSTR("SD_Initialize: drv=%d\n"), (int) drv);
	if (1)
	{
#if WITHSDHCHW
		if (HARDWARE_SDIOSENSE_CD() == 0)
		{
			PRINTF(PSTR("SD_Initialize: STA_NODISK\n"));
			return STA_NOINIT;
		}
		//if (HARDWARE_SDIOSENSE_WP() != 0)
		//	return STA_PROTECT;
		const bool ok = sd_init(& sdhci0, SMHCHARD_PTR, SMHCHARD_FREQ);
		if (ok == false)
			PRINTF(PSTR("SD_Initialize: sdcard_init failure\n"));
		return (ok == false) ? 0 : STA_NOINIT;	// STA_NOINIT or STA_NODISK or STA_PROTECT
#endif /* WITHSDHCHW */
	}
	return STA_NOINIT;
}


static
DSTATUS SD_Status (
	BYTE drv		/* Physical drive nmuber (0..) */
)
{
	//PRINTF(PSTR("SD_Status: drv=%d\n"), (int) drv);
	if (1)
	{
#if WITHSDHCHW
		if (HARDWARE_SDIOSENSE_CD() == 0)
			return STA_NODISK;
		if (HARDWARE_SDIOSENSE_WP() != 0)
			return STA_PROTECT;
		return 0;	// STA_NOINIT or STA_NODISK or STA_PROTECT
#endif /* WITHSDHCHW */
	}
	return STA_NODISK;
}

/* запись буферизированных данных на носитель */
static
DRESULT SD_Sync(BYTE drv)
{
//	struct sdhci_t *hci=&HCI;
//	struct sdcard_t *card=&CARD;
//	/* Waiting for the ready status */
//	if (mmc_poll_for_busy(hci, card, 1000))
//		return RES_ERROR;
	return RES_OK;
}


// write a size Byte big block beginning at the address.
static
DRESULT SD_disk_write(
	BYTE drv,			/* Physical drive nmuber (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	return sd_write_blocks(& sdhci0, sector, count, buff) ? RES_OK : RES_ERROR;
}

// read a size Byte big block beginning at the address.
static
DRESULT SD_disk_read(
	BYTE drv,			/* Physical drive nmuber (0..) */
	BYTE *buff,		/* Data buffer to store read data */
	LBA_t sector,	/* Sector address (LBA) */
	UINT count		/* Number of sectors to read */
	)
{
	return sd_read_blocks(& sdhci0, sector, count, buff) ? RES_OK : RES_ERROR;
}

static int multisectorWriteProblems(UINT count)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 || CPUSTYLE_XC7Z
	if (count > 1)
	{
		return 1;
	}
#endif /* CPUSTYLE_XXX */
	return 0;
}

static int multisectorReadProblems(UINT count)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	if (count > 1)
	{
		return 1;
	}
#endif /* CPUSTYLE_XXX */
	return 0;
}

// write a size Byte big block beginning at the address.
static
DRESULT SD_disk_writeMisalign(
	BYTE drv,			/* Physical drive nmuber (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	if (multisectorWriteProblems(count) || ((uintptr_t) buff % DCACHEROWSIZE) != 0)
	{
		while (count --)
		{
			static FATFSALIGN_BEGIN BYTE tmpbuf[FF_MAX_SS] FATFSALIGN_END;
			const BYTE *abuff = buff;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				memcpy(tmpbuf, buff, FF_MAX_SS);
				abuff = tmpbuf;
			}

			DRESULT ec = SD_disk_write(drv, abuff, sector, 1);
			if (ec != RES_OK)
				return ec;
			buff += FF_MAX_SS;
			sector += 1;
		}
		return RES_OK;
	}
	return SD_disk_write(drv, buff, sector, count);
}

// read a size Byte big block beginning at the address.
static
DRESULT SD_disk_readMisalign(
	BYTE drv,			/* Physical drive nmuber (0..) */
	BYTE *buff,		/* Data buffer to store read data */
	LBA_t sector,	/* Sector address (LBA) */
	UINT count		/* Number of sectors to read */
	)
{
	if (multisectorReadProblems(count) || ((uintptr_t) buff % DCACHEROWSIZE) != 0)
	{
		while (count --)
		{
			static FATFSALIGN_BEGIN BYTE tmpbuf[FF_MAX_SS] FATFSALIGN_END;
			BYTE *abuff = buff;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				abuff = tmpbuf;
			}

			DRESULT ec = SD_disk_read(drv, abuff, sector, 1);
			if (ec != RES_OK)
				return ec;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				memcpy(buff, tmpbuf, FF_MAX_SS);
			}
			buff += FF_MAX_SS;
			sector += 1;
		}
		return RES_OK;
	}
	return SD_disk_read(drv, buff, sector, count);
}

// for _USE_MKFS
static
DRESULT SD_Get_Block_Size (
	BYTE drv,		/* Physical drive nmuber (0..) */
	DWORD  *buff	/* Data buffer to store read data */
	)
{
	* buff = 4;
	return RES_OK;
}

// for _USE_MKFS
static
DRESULT SD_Get_Sector_Count (
	BYTE drv,		/* Physical drive nmuber (0..) */
	LBA_t  *buff	/* Data buffer to store read data */
	)
{
	LBA_t val = 16000000 / FF_MAX_SS;
	if (val > USERFIRSTSBLOCK)
	{
		//PRINTF(PSTR("SD_Get_Sector_Count: drv=%d\n"), (int) drv);
		* buff = val - USERFIRSTSBLOCK;
		return RES_OK;
	}
	return RES_ERROR;
}

const struct drvfunc SD_drvfunc =
{
	SD_Initialize,
	SD_Status,
	SD_Sync,
	SD_disk_writeMisalign,
	SD_disk_readMisalign,
	SD_Get_Sector_Count,
	SD_Get_Block_Size,
};


void sdcardhw_initialize(void)
{
	//PRINTF(PSTR("sdcardhw_initialize\n"));
	HARDWARE_SDIOSENSE_INITIALIZE();
	HARDWARE_SDIOPOWER_INITIALIZE();
	//sd_power_cycle();

	//PRINTF(PSTR("sdcardhw_initialize: done.\n"));
	return;
}

