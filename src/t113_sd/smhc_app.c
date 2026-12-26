#include "hardware.h"
#include "formats.h"
#include "clocks.h"
#include "gpio.h"


static int multisectorWriteProblems(unsigned count)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 || CPUSTYLE_XC7Z
	if (count > 1)
	{
		return 1;
	}
#endif /* CPUSTYLE_XXX */
	return 0;
}

static int multisectorReadProblems(unsigned count)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	if (count > 1)
	{
		return 1;
	}
#endif /* CPUSTYLE_XXX */
	return 0;
}

#if WITHUSESDCARD && WITHSDHCHW
#if CPUSTYLE_ALLWINNER
#include "smhc_sd.h"
#include "sdcard.h"
#include <string.h>

static sdhci_t sdhci0;

static
DSTATUS SD_Initialize (
	BYTE drv				/* Physical drive number (0..) */
)
{
	sdcardhw_initialize();
	local_delay_ms(10); /* Allow card VDD power rail to stabilize */

#if WITHSDHCHW
	if (HARDWARE_SDIOSENSE_CD() == 0)
	{
		PRINTF(PSTR("SD_Initialize: STA_NODISK\n"));
		return STA_NOINIT;
	}
	//if (HARDWARE_SDIOSENSE_WP() != 0)
	//	return STA_PROTECT;
	const bool ok = sd_init(&sdhci0, SMHCHARD_PTR, SMHCHARD_FREQ);
	if (!ok)
		PRINTF(PSTR("SD_Initialize: sdcard_init failure\n"));
	return ok ? 0 : STA_NOINIT;	/* 0 = OK, STA_NOINIT = failure */
#else
	return STA_NOINIT;
#endif /* WITHSDHCHW */
}

static
DSTATUS SD_Status (
	BYTE drv		/* Physical drive number (0..) */
)
{
#if WITHSDHCHW
	if (HARDWARE_SDIOSENSE_CD() == 0)
		return STA_NODISK;
	if (HARDWARE_SDIOSENSE_WP() != 0)
		return STA_PROTECT;
	return 0;
#else
	return STA_NODISK;
#endif /* WITHSDHCHW */
}

/* Flush buffered data to storage media */
static
DRESULT SD_Sync(BYTE drv)
{
	return RES_OK;
}

/* Write contiguous sectors starting at LBA address */
static
DRESULT SD_disk_write(
	BYTE drv,			/* Physical drive number (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	return sd_write_blocks(&sdhci0, sector, count, buff) ? RES_OK : RES_ERROR;

	ASSERT(count == 1);
	static uint8_t b [512];
	sector += USERFIRSTSBLOCK;
	if (!sd_write_blocks(&sdhci0, sector, 1, buff))
	{
		TP();
		return RES_ERROR;
	}
	if (!sd_read_blocks(&sdhci0, sector, 1, b))
	{
		TP();
		return RES_ERROR;
	}
	if (!memcmp(b, buff, 512))
	{
		return RES_OK;
	}
	printhex_titled(0, buff, 512, "To write");
	printhex_titled(0, b, 512, "After read");
	TP();
	return RES_ERROR;
}

/* Read contiguous sectors starting at LBA address */
static
DRESULT SD_disk_read(
	BYTE drv,			/* Physical drive number (0..) */
	BYTE *buff,			/* Data buffer to store read data */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to read */
	)
{
	sector += USERFIRSTSBLOCK;
	return sd_read_blocks(&sdhci0, sector, count, buff) ? RES_OK : RES_ERROR;
}

/* Handle unaligned or cache-line-unsafe write buffers */
static
DRESULT SD_disk_writeMisalign(
	BYTE drv,			/* Physical drive number (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	if (multisectorWriteProblems(count) || ((uintptr_t) buff % DCACHEROWSIZE) != 0)
	{
		while (count --)
		{
			static IDMA_RAM FATFSALIGN_BEGIN BYTE tmpbuf[FF_MAX_SS] FATFSALIGN_END;
			const BYTE *abuff = buff;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				memcpy(tmpbuf, buff, FF_MAX_SS);
				abuff = tmpbuf;
			}

			const DRESULT ec = SD_disk_write(drv, abuff, sector, 1);
			if (ec != RES_OK)
				return ec;
			buff += FF_MAX_SS;
			sector += 1;
		}
		return RES_OK;
	}
	return SD_disk_write(drv, buff, sector, count);
}

/* Handle unaligned or cache-line-unsafe read buffers */
static
DRESULT SD_disk_readMisalign(
	BYTE drv,			/* Physical drive number (0..) */
	BYTE *buff,			/* Data buffer to store read data */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to read */
	)
{
	if (multisectorReadProblems(count) || ((uintptr_t) buff % DCACHEROWSIZE) != 0)
	{
		while (count --)
		{
			static FATFSALIGN_BEGIN BYTE IDMA_RAM tmpbuf[FF_MAX_SS] FATFSALIGN_END;
			BYTE *abuff = buff;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				abuff = tmpbuf;
			}

			const DRESULT ec = SD_disk_read(drv, abuff, sector, 1);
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

/* Erase block size for _USE_MKFS */
static
DRESULT SD_Get_Block_Size (
	BYTE drv,		/* Physical drive number (0..) */
	DWORD *buff		/* Data buffer to store read data */
	)
{
	*buff = 64; /* 32 KB erase block in 512-byte sectors */
	return RES_OK;
}

/* Total user sector count for _USE_MKFS */
static
DRESULT SD_Get_Sector_Count (
	BYTE drv,		/* Physical drive number (0..) */
	LBA_t *buff		/* Data buffer to store read data */
	)
{
	const LBA_t val = (LBA_t)sdhci0.sector_count;
	if (val > USERFIRSTSBLOCK)
	{
	    *buff = val - USERFIRSTSBLOCK;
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
	HARDWARE_SDIOSENSE_INITIALIZE();
	HARDWARE_SDIOPOWER_INITIALIZE();
}

#endif // CPUSTYLE_ALLWINNER
#endif

#if WITHUSEEMMC && WITHSDHCHW

#if CPUSTYLE_ALLWINNER

#include "sdcard.h"
#include <string.h>


#include "smhc_emmc.h"

#ifndef EMMC_FIRST_SECTOR
#define EMMC_FIRST_SECTOR 0U /* Set to USERFIRSTSBLOCK if bootloader occupies initial sectors */
#endif

static emmc_t emmc0;

static
DSTATUS EMMC_Initialize (
	BYTE drv				/* Physical drive number (0..) */
)
{
	(void)drv;
	const bool ok = emmc_init(&emmc0, SMHC2, EMMCHARD_FREQ);
	if (!ok)
	{
		PRINTF(PSTR("EMMC_Initialize: emmc_init failure\n"));
	}
	return ok ? 0 : STA_NOINIT;
}

static
DSTATUS EMMC_Status (
	BYTE drv				/* Physical drive number (0..) */
)
{
	(void)drv;
	return (emmc0.instance != NULL) ? 0 : STA_NOINIT;
}

/* Flush buffered data to storage media */
static
DRESULT EMMC_Sync(BYTE drv)
{
	(void)drv;
	return RES_OK;
}

/* Write contiguous sectors starting at LBA address */
static
DRESULT EMMC_disk_write(
	BYTE drv,			/* Physical drive number (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	(void)drv;
	sector += EMMC_FIRST_SECTOR;
	return emmc_write_blocks(&emmc0, (uint32_t)sector, (uint32_t)count, buff) ? RES_OK : RES_ERROR;
}

/* Read contiguous sectors starting at LBA address */
static
DRESULT EMMC_disk_read(
	BYTE drv,			/* Physical drive number (0..) */
	BYTE *buff,			/* Data buffer to store read data */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to read */
	)
{
	(void)drv;
	sector += EMMC_FIRST_SECTOR;
	return emmc_read_blocks(&emmc0, (uint32_t)sector, (uint32_t)count, buff) ? RES_OK : RES_ERROR;
}

/* Handle unaligned or cache-line-unsafe write buffers */
static
DRESULT EMMC_disk_writeMisalign(
	BYTE drv,			/* Physical drive number (0..) */
	const BYTE *buff,	/* Data to be written */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to write */
	)
{
	if (multisectorWriteProblems(count) || ((uintptr_t) buff % DCACHEROWSIZE) != 0)
	{
		while (count--)
		{
			static IDMA_RAM FATFSALIGN_BEGIN BYTE tmpbuf[FF_MAX_SS] FATFSALIGN_END;
			const BYTE *abuff = buff;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				memcpy(tmpbuf, buff, FF_MAX_SS);
				abuff = tmpbuf;
			}

			const DRESULT ec = EMMC_disk_write(drv, abuff, sector, 1);
			if (ec != RES_OK)
			{
				return ec;
			}
			buff += FF_MAX_SS;
			sector += 1;
		}
		return RES_OK;
	}
	return EMMC_disk_write(drv, buff, sector, count);
}

/* Handle unaligned or cache-line-unsafe read buffers */
static
DRESULT EMMC_disk_readMisalign(
	BYTE drv,			/* Physical drive number (0..) */
	BYTE *buff,			/* Data buffer to store read data */
	LBA_t sector,		/* Sector address (LBA) */
	UINT count			/* Number of sectors to read */
	)
{
	if (multisectorReadProblems(count) || ((uintptr_t) buff % DCACHEROWSIZE) != 0)
	{
		while (count--)
		{
			static FATFSALIGN_BEGIN BYTE IDMA_RAM tmpbuf[FF_MAX_SS] FATFSALIGN_END;
			BYTE *abuff = buff;
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				abuff = tmpbuf;
			}

			const DRESULT ec = EMMC_disk_read(drv, abuff, sector, 1);
			if (ec != RES_OK)
			{
				return ec;
			}
			if (((uintptr_t) buff % DCACHEROWSIZE) != 0)
			{
				memcpy(buff, tmpbuf, FF_MAX_SS);
			}
			buff += FF_MAX_SS;
			sector += 1;
		}
		return RES_OK;
	}
	return EMMC_disk_read(drv, buff, sector, count);
}

/* Erase block size for _USE_MKFS */
static
DRESULT EMMC_Get_Block_Size (
	BYTE drv,		/* Physical drive number (0..) */
	DWORD *buff		/* Data buffer to store read data */
	)
{
	(void)drv;
	*buff = 1024; /* 512 KB typical eMMC erase group size in 512-byte sectors */
	return RES_OK;
}

/* Total user sector count for _USE_MKFS */
static
DRESULT EMMC_Get_Sector_Count (
	BYTE drv,		/* Physical drive number (0..) */
	LBA_t *buff		/* Data buffer to store read data */
	)
{
	(void)drv;
	const LBA_t val = (LBA_t)emmc0.sector_count;
	if (val > EMMC_FIRST_SECTOR)
	{
		*buff = val - EMMC_FIRST_SECTOR;
		return RES_OK;
	}
	return RES_ERROR;
}

const struct drvfunc EMMC_drvfunc =
{
	EMMC_Initialize,
	EMMC_Status,
	EMMC_Sync,
	EMMC_disk_writeMisalign,
	EMMC_disk_readMisalign,
	EMMC_Get_Sector_Count,
	EMMC_Get_Block_Size,
};

void sdcardhw_initialize(void)
{
	HARDWARE_SDIOSENSE_INITIALIZE();
	HARDWARE_SDIOPOWER_INITIALIZE();
}

#endif
#endif
