#include "hardware.h"
#if WITHUSESDCARD && WITHSDHCHW
#if CPUSTYLE_ALLWINNER
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "formats.h"
#include "clocks.h"
#include "smhc_sd.h"

/* Select data transfer mode: 1 = IDMA, 0 = CPU PIO */
#ifndef SD_USE_IDMA
#define SD_USE_IDMA                 (! WITHISBOOTLOADER)//1
#endif

#if SD_USE_IDMA
/* Allwinner T507-H / H616 SMHC IDMA descriptor address shift (addr >> 2) */
#ifndef SD_IDMA_DES_SHIFT
#define SD_IDMA_DES_SHIFT           2U
#endif

/* Per-descriptor transfer limit (4096 bytes fits both 13-bit and 16-bit IDMA counters) */
#define SD_IDMA_MAX_DES_BYTES       4096U
#define SD_IDMA_MAX_DES             32U

/* IDMA descriptor config word bits */
#define SD_IDMA_DES_DIC             (UINT32_C(1) << 1)
#define SD_IDMA_DES_LAST            (UINT32_C(1) << 2)
#define SD_IDMA_DES_FIRST           (UINT32_C(1) << 3)
#define SD_IDMA_DES_CHAIN           (UINT32_C(1) << 4)
#define SD_IDMA_DES_CES             (UINT32_C(1) << 30)
#define SD_IDMA_DES_OWN             (UINT32_C(1) << 31)

/* SMHC_IDMAC register bits */
#define SD_DMAC_IDMAC_RST           (UINT32_C(1) << 0)
#define SD_DMAC_FIX_BURST           (UINT32_C(1) << 1)
#define SD_DMAC_IDMAC_ON            (UINT32_C(1) << 7)

/* SMHC_IDST / SMHC_IDIE register bits */
#define SD_IDST_TX_INT              (UINT32_C(1) << 0)
#define SD_IDST_RX_INT              (UINT32_C(1) << 1)
#define SD_IDST_FBE_INT             (UINT32_C(1) << 2)
#define SD_IDST_DU_INT              (UINT32_C(1) << 4)
#define SD_IDST_CES_INT             (UINT32_C(1) << 5)
#define SD_IDST_AIS_INT             (UINT32_C(1) << 9)
/* Bit 5 (CES) mirrors card status flags from SMHC_RINTSTS; bus/descriptor errors are FBE | DU */
#define SD_IDST_ERR_MASK            (SD_IDST_FBE_INT | SD_IDST_DU_INT)
#else
/* Tight spin limit for PIO FIFO status polling (avoids 1 ms sleep inside FIFO loop) */
#define SD_PIO_FIFO_SPIN_MAX        2000000U
#endif

/* In SMHC_RINTSTS on T507-H SMHC, bit 15 (0x8000) fires on valid RX completion */
#define SDXC_INT_RX_ERR_MASK        (SDXC_INT_ERR_MASK & ~SDXC_INT_END_BIT_ERR)
/* On T507-H SMHC TX, bit 7 (0x0080) fires alongside TX_DATA_REQ / DATA_OVER even on valid write */
#define SDXC_INT_TX_ERR_MASK        (SDXC_INT_ERR_MASK & ~SDXC_INT_DATA_CRC_ERR)
/* Command phase errors only (data errors are checked after transfer completes) */
#define SDXC_INT_CMD_ERR_MASK       (SDXC_INT_RESP_ERR | SDXC_INT_RESP_CRC_ERR | \
                                     SDXC_INT_RESP_TIMEOUT | SDXC_INT_HARD_W_LOCK)

#if SD_USE_IDMA
typedef struct {
    uint32_t config;
    uint32_t buf_size;
    uint32_t buf_addr_ptr;
    uint32_t next_desc_ptr;
} sd_idma_des_t;

/* Cache-line aligned descriptor ring */
static __NO_INIT sd_idma_des_t g_sd_des[SD_IDMA_MAX_DES] __attribute__((aligned(64)));
#endif

/* Cache-line aligned 64-byte CMD6 switch status buffer */
static __NO_INIT uint8_t g_sd_switch_status[64] __attribute__((aligned(64)));

/* CSD TRAN_SPEED lookup tables per SD Physical Layer Specification */
static const uint32_t sd_tran_speed_unit[8] = {
    10000U, 100000U, 1000000U, 10000000U, 0U, 0U, 0U, 0U
};

static const uint32_t sd_tran_speed_mantissa[16] = {
    0U, 10U, 12U, 13U, 15U, 20U, 25U, 30U,
    35U, 40U, 45U, 50U, 55U, 60U, 70U, 80U
};

#if SD_USE_IDMA
static void sd_dcache_clean(const void * const addr, const size_t size)
{
    dcache_clean((uintptr_t) addr, size);
    __asm__ volatile ("dsb sy" : : : "memory");
}

static void sd_dcache_invalidate(void * const addr, const size_t size)
{
    dcache_invalidate((uintptr_t) addr, size);
    __asm__ volatile ("dsb sy" : : : "memory");
}
#endif

/* Parse 128-bit CSD register (resp[0]=bits[31:0] .. resp[3]=bits[127:96]) */
static void sd_parse_csd(sdhci_t * const sdhci)
{
    const uint32_t * const csd = sdhci->csd;

    /* TRAN_SPEED is located at CSD[103:96] -> csd[3] bits [7:0] */
    const uint32_t tran_speed_raw = csd[3] & 0xFFU;
    const uint32_t unit = sd_tran_speed_unit[tran_speed_raw & 0x07U];
    const uint32_t mantissa = sd_tran_speed_mantissa[(tran_speed_raw >> 3) & 0x0FU];
    sdhci->tran_speed_hz = (unit / 10U) * mantissa;

    /* CSD_STRUCTURE is located at CSD[127:126] -> csd[3] bits [31:30] */
    const uint32_t csd_structure = (csd[3] >> 30) & 0x03U;

    if (csd_structure == 1U)
    {
        /* CSD Version 2.0 (SDHC / SDXC): C_SIZE is at CSD[69:48] -> csd[2][5:0] : csd[1][31:16] */
        const uint32_t csize = ((csd[2] & 0x3FU) << 16) | ((csd[1] >> 16) & 0xFFFFU);
        sdhci->capacity_bytes = (uint64_t)(csize + 1U) * UINT64_C(512) * UINT64_C(1024);
    }
    else
    {
        /* CSD Version 1.0 (SDSC):
         * READ_BL_LEN at CSD[83:80] -> csd[2][19:16]
         * C_SIZE at CSD[73:62]      -> csd[2][9:0] : csd[1][31:30]
         * C_SIZE_MULT at CSD[49:47] -> csd[1][17:15]
         */
        const uint32_t read_bl_len = (csd[2] >> 16) & 0x0FU;
        const uint32_t csize = ((csd[2] & 0x3FFU) << 2) | ((csd[1] >> 30) & 0x03U);
        const uint32_t cmult = (csd[1] >> 15) & 0x07U;
        sdhci->capacity_bytes = (uint64_t)(csize + 1U) << (cmult + 2U + read_bl_len);
    }

    sdhci->sector_count = sdhci->capacity_bytes / 512ULL;
}

/* Calibrate SMHC sample and data strobe delay chains for high-speed bus operation */
static void smhc_calibrate_delay(SMHC_TypeDef * const regs)
{
    /* Set 180-degree drive phase shift for CMD and DAT lines */
    regs->SMHC_DRV_DL = (UINT32_C(1) << 16) | (UINT32_C(1) << 17);

    /* Sample delay chain calibration sequence */
    regs->SMHC_SAMP_DL = 0x000000A0U;
    regs->SMHC_SAMP_DL = 0x00000000U;
    regs->SMHC_SAMP_DL |= (UINT32_C(1) << 15);

    if (local_wait32mask(&regs->SMHC_SAMP_DL, (UINT32_C(1) << 14), (UINT32_C(1) << 14), 250) != 0)
    {
        TP();
        regs->SMHC_SAMP_DL = (UINT32_C(1) << 7) | 0x20U;
    }
    else
    {
        const uint32_t cal_val = (regs->SMHC_SAMP_DL >> 8) & 0x3FU;
        regs->SMHC_SAMP_DL = (UINT32_C(1) << 7) | cal_val;
    }

    /* Data Strobe delay chain calibration sequence (SMHC2 specific) */
    if (regs == SMHC2)
    {
        regs->SMHC_DS_DL = 0x000000A0U;
        regs->SMHC_DS_DL = 0x00000000U;
        regs->SMHC_DS_DL |= (UINT32_C(1) << 15);

        if (local_wait32mask(&regs->SMHC_DS_DL, (UINT32_C(1) << 14), (UINT32_C(1) << 14), 250) != 0)
        {
            TP();
            regs->SMHC_DS_DL = (UINT32_C(1) << 7) | 0x20U;
        }
        else
        {
            const uint32_t ds_val = (regs->SMHC_DS_DL >> 8) & 0x3FU;
            regs->SMHC_DS_DL = (UINT32_C(1) << 7) | ds_val;
        }
    }
}

/* Update SMHC internal clock divider and apply new bus frequency */
static bool smhc_set_clock(sdhci_t * const sdhci, const uint32_t target_hz)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    /* T507 SMHC0/SMHC1 New Timing Mode divides input clock by 2 internally -> total factor is 4 * div */
    const uint32_t pre_div = ((regs->SMHC_NTSR & (UINT32_C(1) << 31)) != 0) ? 4U : 2U;
    uint32_t div = (sdhci->mod_clk_hz + (pre_div * target_hz) - 1U) / (pre_div * target_hz);
    if (div == 0)
    {
        div = 1U;
    }
    else if (div > 255U)
    {
        div = 255U;
    }

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0, 250) != 0)
    {
        TP();
        return false;
    }

    /* Disable card clock and program new divider */
    regs->SMHC_CLKDIV = (div & 0xFFU);
    regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK | SDXC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0, 250) != 0)
    {
        TP();
        return false;
    }

    /* Enable continuous card clock (keep CCLK_CTRL off so card finishes flash programming) */
    regs->SMHC_CLKDIV = (div & 0xFFU) | SDXC_CCLK_ENB;
    regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK | SDXC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFFU;
    sdhci->bus_clk_hz = sdhci->mod_clk_hz / (pre_div * div);
    return true;
}

/* Abort an interrupted transfer and issue CMD12 so card returns to TRAN state */
static void sd_abort_transfer(const sdhci_t * const sdhci, const bool send_cmd12)
{
    SMHC_TypeDef * const regs = sdhci->instance;

#if SD_USE_IDMA
    regs->SMHC_IDST = 0xFFFFFFFFU;
    regs->SMHC_IDIE = 0;
    regs->SMHC_IDMAC = SD_DMAC_IDMAC_RST;
    (void)local_wait32mask(&regs->SMHC_IDMAC, SD_DMAC_IDMAC_RST, 0, 50);
    regs->SMHC_IDMAC = 0;
    regs->SMHC_CTRL &= ~SDXC_DMA_EN;
#endif

    regs->SMHC_CTRL |= (SDXC_FIFO_RST | SDXC_DMA_RST);
    (void)local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST | SDXC_DMA_RST, 0, 50);

    if (send_cmd12)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFFU;
        regs->SMHC_CMDARG = 0;
        regs->SMHC_CMD = (SD_CMD12_STOP_TRANS & 0x3FU) |
                         SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC |
                         SDXC_STOP_ABORT_CMD | SDXC_START;
        (void)local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0, 50);
        (void)local_wait32mask(&regs->SMHC_RINTSTS, SDXC_INT_CMD_DONE, SDXC_INT_CMD_DONE, 50);
    }

#if SD_USE_IDMA
    regs->SMHC_IDST = 0xFFFFFFFFU;
#endif
    regs->SMHC_RINTSTS = 0xFFFFFFFFU;
}

/* Issue a standard command and optionally capture response registers */
static bool smhc_send_cmd(const sdhci_t * const sdhci, const uint32_t cmd_idx,
        const uint64_t arg, const uint32_t flags, uint32_t * const resp)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFFU;
    regs->SMHC_CMDARG = (uint32_t)arg;

    const uint32_t extra_flags = ((flags & SDXC_DATA_EXPIRE) != 0) ? SDXC_WAIT_PRE_OVER : 0U;
    regs->SMHC_CMD = (cmd_idx & 0x3FU) | flags | extra_flags | SDXC_START;

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0, 250) != 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFFU;
        TP();
        return false;
    }

    const uint32_t cmd_err_mask = ((flags & SDXC_DATA_EXPIRE) != 0)
        ? SDXC_INT_CMD_ERR_MASK
        : SDXC_INT_ERR_MASK;

    uint32_t rint_raw = 0;
    bool cmd_ok = false;
    for (uint32_t tries = 0; tries < 250U; tries++)
    {
        rint_raw = regs->SMHC_RINTSTS;
        if ((rint_raw & cmd_err_mask) != 0)
        {
            break;
        }
        if ((rint_raw & SDXC_INT_CMD_DONE) != 0)
        {
            cmd_ok = true;
            break;
        }
        local_delay_ms(1);
    }

    if (!cmd_ok)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFFU;
        TP();
        return false;
    }

    if (resp != NULL)
    {
        resp[0] = regs->SMHC_RESP0;
        if ((flags & SDXC_LONG_RESPONSE) != 0)
        {
            resp[1] = regs->SMHC_RESP1;
            resp[2] = regs->SMHC_RESP2;
            resp[3] = regs->SMHC_RESP3;
        }
    }

    if ((flags & SDXC_DATA_EXPIRE) == 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFFU;
    }
    return true;
}

#if SD_USE_IDMA
/* Build chained IDMA descriptor list and run a DMA data transfer */
static bool sd_data_transfer(const sdhci_t * const sdhci, const uint32_t cmd_idx,
        const uint64_t arg, const uint32_t extra_flags, void * const buf,
        const uint32_t block_size, const uint32_t total_bytes,
        const bool is_write, const uint32_t timeout_ms)
{
    SMHC_TypeDef * const regs = sdhci->instance;
    const uintptr_t base_addr = (uintptr_t)buf;
    const bool has_auto_stop = (extra_flags & SDXC_AUTO_STOP) != 0;

    if ((total_bytes == 0) || ((base_addr & 0x03U) != 0))
    {
        TP();
        return false;
    }

    const uint32_t des_count = (total_bytes + SD_IDMA_MAX_DES_BYTES - 1U) / SD_IDMA_MAX_DES_BYTES;
    if (des_count > SD_IDMA_MAX_DES)
    {
        TP();
        return false;
    }

    uint32_t remaining = total_bytes;
    uintptr_t cur_addr = base_addr;
    for (uint32_t i = 0; i < des_count; i++)
    {
        const uint32_t chunk = (remaining > SD_IDMA_MAX_DES_BYTES) ? SD_IDMA_MAX_DES_BYTES : remaining;
        uint32_t cfg = SD_IDMA_DES_OWN | SD_IDMA_DES_CHAIN;

        if (i == 0)
        {
            cfg |= SD_IDMA_DES_FIRST;
        }
        if (i == (des_count - 1U))
        {
            cfg |= SD_IDMA_DES_LAST;
            g_sd_des[i].next_desc_ptr = 0;
        }
        else
        {
            cfg |= SD_IDMA_DES_DIC;
            g_sd_des[i].next_desc_ptr = (uint32_t)(((uintptr_t)&g_sd_des[i + 1U]) >> SD_IDMA_DES_SHIFT);
        }

        g_sd_des[i].config = cfg;
        g_sd_des[i].buf_size = chunk;
        g_sd_des[i].buf_addr_ptr = (uint32_t)(cur_addr >> SD_IDMA_DES_SHIFT);

        cur_addr += chunk;
        remaining -= chunk;
    }

    sd_dcache_clean(g_sd_des, (size_t)des_count * sizeof(sd_idma_des_t));
    if (is_write)
    {
        sd_dcache_clean(buf, (size_t)total_bytes);
    }
    else
    {
        sd_dcache_invalidate(buf, (size_t)total_bytes);
    }

    regs->SMHC_CTRL &= ~SDXC_FIFO_AC_MOD;
    regs->SMHC_CTRL |= (SDXC_FIFO_RST | SDXC_DMA_RST | SDXC_DMA_EN);
    if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST | SDXC_DMA_RST, 0, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_IDMAC = SD_DMAC_IDMAC_RST;
    if (local_wait32mask(&regs->SMHC_IDMAC, SD_DMAC_IDMAC_RST, 0, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_IDST = 0xFFFFFFFFU;
    regs->SMHC_IDIE = is_write
        ? (SD_IDST_TX_INT | SD_IDST_ERR_MASK)
        : (SD_IDST_RX_INT | SD_IDST_ERR_MASK);
    regs->SMHC_DLBA = (uint32_t)(((uintptr_t)&g_sd_des[0]) >> SD_IDMA_DES_SHIFT);
    regs->SMHC_IDMAC = SD_DMAC_IDMAC_ON | SD_DMAC_FIX_BURST;

    regs->SMHC_BLKSIZ = block_size;
    regs->SMHC_BYTCNT = total_bytes;

    uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC | SDXC_DATA_EXPIRE | extra_flags;
    if (is_write)
    {
        flags |= SDXC_WRITE;
    }

    uint32_t resp = 0;
    if (!smhc_send_cmd(sdhci, cmd_idx, arg, flags, &resp))
    {
        sd_abort_transfer(sdhci, has_auto_stop);
        TP();
        return false;
    }

    const uint32_t done_bits = has_auto_stop
        ? (SDXC_INT_DATA_OVER | SDXC_INT_AUTO_CMD_DONE)
        : SDXC_INT_DATA_OVER;
    const uint32_t err_mask = is_write ? SDXC_INT_TX_ERR_MASK : SDXC_INT_RX_ERR_MASK;
    const uint32_t dma_done_bit = is_write ? SD_IDST_TX_INT : SD_IDST_RX_INT;

    uint32_t rint_raw = 0;
    uint32_t idst_raw = 0;
    bool data_ok = false;
    bool dma_ok = false;

    for (uint32_t tries = 0; tries < timeout_ms; tries++)
    {
        rint_raw = regs->SMHC_RINTSTS;
        idst_raw = regs->SMHC_IDST;

        if (((rint_raw & err_mask) != 0) ||
            ((idst_raw & SD_IDST_ERR_MASK) != 0))
        {
            break;
        }
        if ((rint_raw & done_bits) == done_bits)
        {
            data_ok = true;
        }
        if ((idst_raw & dma_done_bit) != 0)
        {
            dma_ok = true;
        }
        if (data_ok && dma_ok)
        {
            break;
        }
        local_delay_ms(1);
    }

    regs->SMHC_IDST = 0xFFFFFFFFU;
    regs->SMHC_IDIE = 0;
    regs->SMHC_RINTSTS = 0xFFFFFFFFU;
    regs->SMHC_IDMAC = 0;
    regs->SMHC_CTRL &= ~SDXC_DMA_EN;

    sd_dcache_invalidate(&g_sd_des[des_count - 1U], sizeof(sd_idma_des_t));
    const bool last_des_released = (g_sd_des[des_count - 1U].config & SD_IDMA_DES_OWN) == 0;

    if (!(data_ok && dma_ok && last_des_released))
    {
        sd_abort_transfer(sdhci, has_auto_stop);
        TP();
        return false;
    }

    if (!is_write)
    {
        sd_dcache_invalidate(buf, (size_t)total_bytes);
    }

    return true;
}
#else
/* Run a single-block tight-polled CPU PIO data transfer through SMHC_FIFO */
static bool sd_data_transfer(const sdhci_t * const sdhci, const uint32_t cmd_idx,
        const uint64_t arg, const uint32_t extra_flags, void * const buf,
        const uint32_t block_size, const uint32_t total_bytes,
        const bool is_write, const uint32_t timeout_ms)
{
    SMHC_TypeDef * const regs = sdhci->instance;
    const uintptr_t base_addr = (uintptr_t)buf;
    const bool has_auto_stop = (extra_flags & SDXC_AUTO_STOP) != 0;

    if ((total_bytes == 0) ||
        ((total_bytes & 0x03U) != 0) ||
        ((base_addr & 0x03U) != 0))
    {
        TP();
        return false;
    }

    /* Ensure AHB CPU FIFO access is selected and IDMAC is completely disabled */
    regs->SMHC_IDMAC = 0;
    regs->SMHC_CTRL &= ~SDXC_DMA_EN;
    regs->SMHC_CTRL |= (SDXC_FIFO_AC_MOD | SDXC_FIFO_RST);
    if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = block_size;
    regs->SMHC_BYTCNT = total_bytes;

    uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC | SDXC_DATA_EXPIRE | extra_flags;
    if (is_write)
    {
        flags |= SDXC_WRITE;
    }

    uint32_t resp = 0;
    if (!smhc_send_cmd(sdhci, cmd_idx, arg, flags, &resp))
    {
        sd_abort_transfer(sdhci, has_auto_stop);
        TP();
        return false;
    }

    const uint32_t err_mask = is_write ? SDXC_INT_TX_ERR_MASK : SDXC_INT_RX_ERR_MASK;
    const uint32_t total_words = total_bytes / 4U;
    uint32_t words_done = 0;

    if (is_write)
    {
        const uint32_t * const src = (const uint32_t *)buf;
        uint32_t spin = 0;
        while (words_done < total_words)
        {
            const uint32_t status = regs->SMHC_STATUS;
            if ((status & SDXC_STATUS_FIFO_FULL) == 0)
            {
                regs->SMHC_FIFO = src[words_done++];
                spin = 0;
                continue;
            }
            if ((regs->SMHC_RINTSTS & err_mask) != 0)
            {
                sd_abort_transfer(sdhci, has_auto_stop);
                TP();
                return false;
            }
            spin++;
            if (spin >= SD_PIO_FIFO_SPIN_MAX)
            {
                sd_abort_transfer(sdhci, has_auto_stop);
                TP();
                return false;
            }
        }
    }
    else
    {
        uint32_t * const dst = (uint32_t *)buf;
        uint32_t spin = 0;
        while (words_done < total_words)
        {
            const uint32_t status = regs->SMHC_STATUS;
            if ((status & SDXC_STATUS_FIFO_EMPTY) == 0)
            {
                dst[words_done++] = regs->SMHC_FIFO;
                spin = 0;
                continue;
            }
            if ((regs->SMHC_RINTSTS & err_mask) != 0)
            {
                sd_abort_transfer(sdhci, has_auto_stop);
                TP();
                return false;
            }
            spin++;
            if (spin >= SD_PIO_FIFO_SPIN_MAX)
            {
                sd_abort_transfer(sdhci, has_auto_stop);
                TP();
                return false;
            }
        }
    }

    const uint32_t done_bits = has_auto_stop
        ? (SDXC_INT_DATA_OVER | SDXC_INT_AUTO_CMD_DONE)
        : SDXC_INT_DATA_OVER;
    uint32_t rint_raw = 0;
    bool data_ok = false;

    for (uint32_t tries = 0; tries < timeout_ms; tries++)
    {
        rint_raw = regs->SMHC_RINTSTS;
        if ((rint_raw & err_mask) != 0)
        {
            break;
        }
        if ((rint_raw & done_bits) == done_bits)
        {
            data_ok = true;
            break;
        }
        local_delay_ms(1);
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFFU;

    if (!data_ok)
    {
        sd_abort_transfer(sdhci, has_auto_stop);
        TP();
        return false;
    }

    return true;
}
#endif

/* Issue an Application-Specific Command (CMD55 prefix followed by ACMDx) */
static bool smhc_send_acmd(const sdhci_t * const sdhci, const uint32_t acmd_idx,
        const uint32_t arg, const uint32_t flags, uint32_t * const resp)
{
    uint32_t r1 = 0;
    if (!smhc_send_cmd(sdhci, SD_CMD55_APP_CMD, sdhci->rca << 16,
                       SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, &r1))
    {
        TP();
        return false;
    }
    return smhc_send_cmd(sdhci, acmd_idx, arg, flags, resp);
}

/* Poll card status register via CMD13 until card transitions to TRAN state */
static bool sd_wait_card_tran(const sdhci_t * const sdhci, const uint32_t timeout_ms)
{
    for (uint32_t i = 0; i < timeout_ms; i++)
    {
        uint32_t r1 = 0;
        if (smhc_send_cmd(sdhci, SD_CMD13_SEND_STATUS, sdhci->rca << 16,
                          SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, &r1))
        {
            const uint32_t state = (r1 >> 9) & 0x0FU;
            const bool ready_for_data = (r1 & (UINT32_C(1) << 8)) != 0;
            if (ready_for_data && (state == 4U))
            {
                return true;
            }
        }
        local_delay_ms(1);
    }
    TP();
    return false;
}

/* Execute CMD6 (SWITCH_FUNC) and read 64-byte switch status block */
static bool sd_cmd6_switch_func(const sdhci_t * const sdhci, const uint32_t mode,
        const uint32_t group1_func, uint8_t * const status_64b)
{
    /*
     * CMD6 argument format:
     * [31]    Mode: 0 = Check function, 1 = Switch function
     * [30:24] Reserved (0)
     * [23:4]  Groups 6..2: 0xFFFFF = no change / default
     * [3:0]   Group 1 (Access Mode): 0 = Default (25 MHz), 1 = High Speed (50 MHz)
     */
    const uint32_t arg = ((mode & 0x01U) << 31) | 0x00FFFFF0U | (group1_func & 0x0FU);
    return sd_data_transfer(sdhci, SD_CMD6_SWITCH_FUNC, arg, 0,
                            status_64b, 64U, 64U, false, 250U);
}

/* Query and switch SD card to High Speed mode (50 MHz) before bus clock ramp-up */
static bool sd_try_enable_high_speed(const sdhci_t * const sdhci)
{
    /* Step 1: Check if card supports Function Group 1 = 1 (High Speed) */
    if (!sd_cmd6_switch_func(sdhci, 0U, 1U, g_sd_switch_status))
    {
        return false;
    }

    /* Bits [415:400] (bytes 12..13) hold supported Group 1 functions bitmask; bit 1 = High Speed */
    const uint16_t group1_support = (uint16_t)(((uint32_t)g_sd_switch_status[12] << 8) | g_sd_switch_status[13]);
    if ((group1_support & (UINT32_C(1) << 1)) == 0)
    {
        return false;
    }

    /* Step 2: Switch Function Group 1 to 1 (High Speed) */
    if (!sd_cmd6_switch_func(sdhci, 1U, 1U, g_sd_switch_status))
    {
        TP();
        return false;
    }

    /* Bits [379:376] (lower nibble of byte 16) report active Group 1 function */
    if ((g_sd_switch_status[16] & 0x0FU) != 1U)
    {
        TP();
        return false;
    }

    /* Wait >= 8 clock cycles for card internal timing switch to settle */
    local_delay_ms(1);
    return true;
}

/* Initialize SMHC host controller and execute SD card identification sequence */
bool sd_init(sdhci_t * const sdhci, SMHC_TypeDef * const instance, const uint32_t mod_clk_hz)
{
    if ((sdhci == NULL) || (instance == NULL))
    {
        TP();
        return false;
    }

    sdhci->instance = instance;
    sdhci->rca = 0;
    sdhci->is_sdhc = false;
    sdhci->mod_clk_hz = mod_clk_hz;
    sdhci->bus_clk_hz = 0;
    sdhci->tran_speed_hz = 0;
    sdhci->capacity_bytes = 0;
    sdhci->sector_count = 0;

    /* Reset host controller, FIFO, and DMA state machines (clears any leftover BootROM/SPL state) */
    instance->SMHC_IDMAC = 0;
    const uint32_t rst_mask = SDXC_SOFT_RST | SDXC_FIFO_RST | SDXC_DMA_RST;
    instance->SMHC_CTRL = rst_mask;
    if (local_wait32mask(&instance->SMHC_CTRL, rst_mask, 0, 250) != 0)
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }

    /* Configure IDMAC (SDXC_FIFO_AC_MOD=0) or CPU PIO (SDXC_FIFO_AC_MOD=1), max timeouts, 1-bit width */
#if SD_USE_IDMA
    instance->SMHC_CTRL = 0;
#else
    instance->SMHC_CTRL = SDXC_FIFO_AC_MOD;
#endif
    instance->SMHC_TMOUT = 0xFFFFFFFFU;
    instance->SMHC_CTYPE = 0;
    instance->SMHC_BLKSIZ = 512U;
    instance->SMHC_RINTSTS = 0xFFFFFFFFU;
    instance->SMHC_INTMASK = 0;
    instance->SMHC_IDST = 0xFFFFFFFFU;
    instance->SMHC_IDIE = 0;

    /* Set identification clock frequency to 400 kHz */
    if (!smhc_set_clock(sdhci, 400000U))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }
    local_delay_ms(5);

    /* CMD0: Reset card to Idle state with 80 initialization clock cycles */
    if (!smhc_send_cmd(sdhci, SD_CMD0_GO_IDLE_STATE, 0, SDXC_SEND_INIT_SEQ, NULL))
    {
        if (!smhc_send_cmd(sdhci, SD_CMD0_GO_IDLE_STATE, 0, SDXC_SEND_INIT_SEQ, NULL))
        {
            sdhci->instance = NULL;
            TP();
            return false;
        }
    }
    local_delay_ms(2);

    /* CMD8: Verify SD Physical Layer v2.00+ compliance and 2.7-3.6V operating range */
    uint32_t resp[4];
    bool is_v2 = false;
    if (smhc_send_cmd(sdhci, SD_CMD8_SEND_IF_COND, 0x000001AAU,
                      SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        if ((resp[0] & 0xFFFU) == 0x1AAU)
        {
            is_v2 = true;
        }
    }

    /* ACMD41: Poll OCR until card power-up sequence completes */
    const uint32_t ocr_arg = 0x00FF8000U | (is_v2 ? (UINT32_C(1) << 30) : 0U);
    bool card_ready = false;
    for (uint32_t i = 0; i < 100U; i++)
    {
        if (!smhc_send_acmd(sdhci, SD_ACMD41_SD_SEND_OP_COND, ocr_arg, SDXC_RESP_EXPIRE, resp))
        {
            sdhci->instance = NULL;
            TP();
            return false;
        }
        if ((resp[0] & (UINT32_C(1) << 31)) != 0)
        {
            sdhci->is_sdhc = (resp[0] & (UINT32_C(1) << 30)) != 0;
            card_ready = true;
            break;
        }
        local_delay_ms(10);
    }
    if (!card_ready)
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }

    /* CMD2: Read Card Identification (CID) register */
    if (!smhc_send_cmd(sdhci, SD_CMD2_ALL_SEND_CID, 0,
                       SDXC_RESP_EXPIRE | SDXC_LONG_RESPONSE | SDXC_CHK_RESP_CRC, sdhci->cid))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }

    /* CMD3: Request Relative Card Address (RCA) */
    if (!smhc_send_cmd(sdhci, SD_CMD3_SEND_REL_ADDR, 0,
                       SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }
    sdhci->rca = (resp[0] >> 16) & 0xFFFFU;

    /* CMD9: Read Card-Specific Data (CSD) to extract capacity and base transfer speed */
    if (!smhc_send_cmd(sdhci, SD_CMD9_SEND_CSD, sdhci->rca << 16,
                       SDXC_RESP_EXPIRE | SDXC_LONG_RESPONSE | SDXC_CHK_RESP_CRC, sdhci->csd))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }
    sd_parse_csd(sdhci);

    /* CMD7: Select card and transition to Transfer State */
    if (!smhc_send_cmd(sdhci, SD_CMD7_SEL_DESEL_CARD, sdhci->rca << 16,
                       SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }

    /* ACMD6: Switch card and host controller to 4-bit data bus mode */
    if (!smhc_send_acmd(sdhci, SD_ACMD6_SET_BUS_WIDTH, 2U,
                        SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }
    instance->SMHC_CTYPE = 1U;

    /* CMD16: Enforce 512-byte block length for Standard Capacity (SDSC) cards */
    if (!sdhci->is_sdhc)
    {
        if (!smhc_send_cmd(sdhci, SD_CMD16_SET_BLOCKLEN, 512U,
                           SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
        {
            sdhci->instance = NULL;
            TP();
            return false;
        }
    }

    /* Determine target bus frequency: attempt CMD6 High Speed (50 MHz) for SD v2.0+ cards */
    uint32_t target_clk = sdhci->tran_speed_hz;
    if ((target_clk == 0) || (target_clk > 25000000U))
    {
        target_clk = 25000000U;
    }

    if (is_v2 && sd_try_enable_high_speed(sdhci))
    {
        target_clk = 50000000U;
        sdhci->tran_speed_hz = 50000000U;
    }

    /* Single final clock switch to operating frequency (50 MHz High Speed or 25 MHz Default) */
    if (!smhc_set_clock(sdhci, target_clk))
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }

    /* Calibrate delay chains for final operating bus frequency */
    smhc_calibrate_delay(instance);
    return true;
}

/* Read contiguous 512-byte sectors into 4-byte aligned buffer */
bool sd_read_blocks(const sdhci_t * const sdhci, const uint64_t sector,
        const uint32_t count, void * const buf)
{
    if ((sdhci == NULL) || (sdhci->instance == NULL) || (buf == NULL))
    {
        TP();
        return false;
    }
    if (count == 0)
    {
        return true;
    }

#if SD_USE_IDMA
    const uint32_t max_sectors = (SD_IDMA_MAX_DES * SD_IDMA_MAX_DES_BYTES) / 512U;
#else
    const uint32_t max_sectors = 1U;
#endif
    uint8_t *dst = (uint8_t *)buf;
    uint64_t cur_sector = sector;
    uint32_t remaining = count;

    while (remaining > 0)
    {
        const uint32_t chunk = (remaining > max_sectors) ? max_sectors : remaining;
        const uint64_t addr = sdhci->is_sdhc ? cur_sector : (cur_sector * UINT64_C(512));
        const uint32_t cmd = (chunk == 1U) ? SD_CMD17_READ_SINGLE_BLOCK : SD_CMD18_READ_MULTI_BLOCK;
        const uint32_t extra = (chunk > 1U) ? SDXC_AUTO_STOP : 0U;

        if (!sd_data_transfer(sdhci, cmd, addr, extra, dst,
                              512U, chunk * 512U, false, 500U))
        {
            TP();
            return false;
        }

        cur_sector += chunk;
        remaining -= chunk;
        dst += chunk * 512U;
    }

    return true;
}

/* Write contiguous 512-byte sectors from 4-byte aligned buffer */
bool sd_write_blocks(const sdhci_t * const sdhci, const uint64_t sector,
        const uint32_t count, const void * const buf)
{
    if (count == 0)
    {
        return true;
    }
    if ((sdhci == NULL) || (sdhci->instance == NULL) || (buf == NULL))
    {
        TP();
        return false;
    }

#if SD_USE_IDMA
    const uint32_t max_sectors = (SD_IDMA_MAX_DES * SD_IDMA_MAX_DES_BYTES) / 512U;
#else
    const uint32_t max_sectors = 1U;
#endif
    const uint8_t *src = (const uint8_t *)buf;
    uint64_t cur_sector = sector;
    uint32_t remaining = count;

    while (remaining > 0)
    {
        /* Ensure card has returned to TRAN state before starting transfer */
        if (!sd_wait_card_tran(sdhci, 1000U))
        {
            TP();
            return false;
        }

        const uint32_t chunk = (remaining > max_sectors) ? max_sectors : remaining;
        const uint64_t addr = sdhci->is_sdhc ? cur_sector : (cur_sector * UINT64_C(512));
        const uint32_t cmd = (chunk == 1U) ? SD_CMD24_WRITE_SINGLE_BLOCK : SD_CMD25_WRITE_MULTI_BLOCK;
        const uint32_t extra = (chunk > 1U) ? SDXC_AUTO_STOP : 0U;

        if (!sd_data_transfer(sdhci, cmd, addr, extra, (void *)src,
                              512U, chunk * 512U, true, 1000U))
        {
            TP();
            return false;
        }

        /* Poll CMD13 until card internal flash programming finishes and state returns to TRAN */
        if (!sd_wait_card_tran(sdhci, 1000U))
        {
            TP();
            return false;
        }

        cur_sector += chunk;
        remaining -= chunk;
        src += chunk * 512U;
    }

    return true;
}
#endif
#endif
