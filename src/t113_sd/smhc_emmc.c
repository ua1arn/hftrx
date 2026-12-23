#include "hardware.h"
#if WITHUSEEMMC && WITHSDHCHW
#if CPUSTYLE_ALLWINNER
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "formats.h"
#include "clocks.h"
#include "smhc_emmc.h"

/* Select data transfer mode: 1 = IDMA, 0 = CPU PIO */
#ifndef EMMC_USE_IDMA
#define EMMC_USE_IDMA              (! WITHISBOOTLOADER)// 1
#endif

#if EMMC_USE_IDMA
/* Allwinner T507-H / H616 SMHC2 IDMA descriptor address shift (addr >> 2) */
#ifndef EMMC_IDMA_DES_SHIFT
#define EMMC_IDMA_DES_SHIFT         UINT32_C(2)
#endif

/* Per-descriptor transfer limit (4096 bytes fits both 13-bit and 16-bit IDMA counters) */
#define EMMC_IDMA_MAX_DES_BYTES     UINT32_C(4096)
#define EMMC_IDMA_MAX_DES           UINT32_C(32)

/* IDMA descriptor config word bits */
#define EMMC_IDMA_DES_DIC           (UINT32_C(1) << 1)
#define EMMC_IDMA_DES_LAST          (UINT32_C(1) << 2)
#define EMMC_IDMA_DES_FIRST         (UINT32_C(1) << 3)
#define EMMC_IDMA_DES_CHAIN         (UINT32_C(1) << 4)
#define EMMC_IDMA_DES_CES           (UINT32_C(1) << 30)
#define EMMC_IDMA_DES_OWN           (UINT32_C(1) << 31)

/* SMHC_IDMAC register bits */
#define EMMC_DMAC_IDMAC_RST         (UINT32_C(1) << 0)
#define EMMC_DMAC_FIX_BURST         (UINT32_C(1) << 1)
#define EMMC_DMAC_IDMAC_ON          (UINT32_C(1) << 7)

/* SMHC_IDST / SMHC_IDIE register bits */
#define EMMC_IDST_TX_INT            (UINT32_C(1) << 0)
#define EMMC_IDST_RX_INT            (UINT32_C(1) << 1)
#define EMMC_IDST_FBE_INT           (UINT32_C(1) << 2)
#define EMMC_IDST_DU_INT            (UINT32_C(1) << 4)
#define EMMC_IDST_CES_INT           (UINT32_C(1) << 5)
#define EMMC_IDST_AIS_INT           (UINT32_C(1) << 9)
/* Bit 5 (CES) mirrors card status flags from SMHC_RINTSTS; bus/descriptor errors are FBE | DU */
#define EMMC_IDST_ERR_MASK          (EMMC_IDST_FBE_INT | EMMC_IDST_DU_INT)
#else
/* Tight spin limit for PIO FIFO status polling (avoids 1 ms sleep inside FIFO loop) */
#define EMMC_PIO_FIFO_SPIN_MAX      UINT32_C(2000000)
#endif

/* SMHC_CTYPE (Offset 0x000C) CARD_WID bits [1:0]: 00=1-bit, 01=4-bit, 1x=8-bit */
#define EMMC_CTYPE_1BIT             UINT32_C(0)
#define EMMC_CTYPE_4BIT             UINT32_C(1)
#define EMMC_CTYPE_8BIT             UINT32_C(2)

/* In SMHC_RINTSTS on T507-H SMHC2, bit 15 (0x8000) fires on valid RX completion */
#define EMMC_INT_RX_ERR_MASK        (EMMC_INT_ERR_MASK & ~EMMC_INT_END_BIT_ERR)
/* On T507-H SMHC2 TX, bit 7 (0x0080) fires alongside TX_DATA_REQ / DATA_OVER even on valid write */
#define EMMC_INT_TX_ERR_MASK        (EMMC_INT_ERR_MASK & ~EMMC_INT_DATA_CRC_ERR)
/* Command phase errors only (data errors are checked after transfer completes) */
#define EMMC_INT_CMD_ERR_MASK       (EMMC_INT_RESP_ERR | EMMC_INT_RESP_CRC_ERR | \
                                     EMMC_INT_RESP_TIMEOUT | EMMC_INT_HARD_W_LOCK)

#if EMMC_USE_IDMA
typedef struct {
    uint32_t config;
    uint32_t buf_size;
    uint32_t buf_addr_ptr;
    uint32_t next_desc_ptr;
} emmc_idma_des_t;

/* Cache-line aligned descriptor ring */
static __NO_INIT emmc_idma_des_t g_emmc_des[EMMC_IDMA_MAX_DES] __attribute__((aligned(64)));
#endif

/* Cache-line aligned 512-byte EXT_CSD buffer */
static __NO_INIT uint8_t g_emmc_ext_csd_buf[512] __attribute__((aligned(64)));

/* CSD TRAN_SPEED lookup tables per JEDEC eMMC Standard */
static const uint32_t emmc_tran_speed_unit[8] = {
    UINT32_C(10000), UINT32_C(100000), UINT32_C(1000000), UINT32_C(10000000),
    UINT32_C(0), UINT32_C(0), UINT32_C(0), UINT32_C(0)
};

static const uint32_t emmc_tran_speed_mantissa[16] = {
    UINT32_C(0),  UINT32_C(10), UINT32_C(12), UINT32_C(13),
    UINT32_C(15), UINT32_C(20), UINT32_C(25), UINT32_C(30),
    UINT32_C(35), UINT32_C(40), UINT32_C(45), UINT32_C(50),
    UINT32_C(55), UINT32_C(60), UINT32_C(70), UINT32_C(80)
};

#if EMMC_USE_IDMA
static void emmc_dcache_clean(const void * const addr, const size_t size)
{
    dcache_clean((uintptr_t) addr, size);
    __asm__ volatile ("dsb sy" : : : "memory");
}

static void emmc_dcache_invalidate(void * const addr, const size_t size)
{
    dcache_invalidate((uintptr_t) addr, size);
    __asm__ volatile ("dsb sy" : : : "memory");
}
#endif

/* Parse 128-bit CSD register for base transfer speed and legacy capacity */
static void emmc_parse_csd(emmc_t * const emmc)
{
    const uint32_t * const csd = emmc->csd;

    /* TRAN_SPEED is located at CSD[103:96] -> csd[3] bits [7:0] */
    const uint32_t tran_speed_raw = csd[3] & UINT32_C(0xFF);
    const uint32_t unit = emmc_tran_speed_unit[tran_speed_raw & UINT32_C(0x07)];
    const uint32_t mantissa = emmc_tran_speed_mantissa[(tran_speed_raw >> 3) & UINT32_C(0x0F)];
    emmc->tran_speed_hz = (unit / UINT32_C(10)) * mantissa;

    /* Legacy CSD capacity calculation (for <= 2 GB devices; > 2 GB uses EXT_CSD SEC_COUNT) */
    const uint32_t read_bl_len = (csd[2] >> 16) & UINT32_C(0x0F);
    const uint32_t csize = ((csd[2] & UINT32_C(0x3FF)) << 2) | ((csd[1] >> 30) & UINT32_C(0x03));
    const uint32_t cmult = (csd[1] >> 15) & UINT32_C(0x07);

    if (csize != UINT32_C(0xFFF))
    {
        emmc->capacity_bytes = (uint64_t)(csize + UINT32_C(1)) << (cmult + UINT32_C(2) + read_bl_len);
        emmc->sector_count = emmc->capacity_bytes / UINT64_C(512);
    }
}

/* Update SMHC2 internal clock divider and apply new bus frequency */
static bool emmc_set_clock(emmc_t * const emmc, const uint32_t target_hz)
{
    SMHC_TypeDef * const regs = emmc->instance;

    /* Account for New Timing Mode pre-divider if active in SMHC_NTSR */
    const uint32_t pre_div = ((regs->SMHC_NTSR & (UINT32_C(1) << 31)) != UINT32_C(0)) ? UINT32_C(4) : UINT32_C(2);
    uint32_t div = (emmc->mod_clk_hz + (pre_div * target_hz) - UINT32_C(1)) / (pre_div * target_hz);
    if (div == UINT32_C(0))
    {
        div = UINT32_C(1);
    }
    else if (div > UINT32_C(255))
    {
        div = UINT32_C(255);
    }

    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    /* Disable card clock and program new divider */
    regs->SMHC_CLKDIV = (div & UINT32_C(0xFF));
    regs->SMHC_CMD = EMMC_START | EMMC_PRG_CLK | EMMC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    /* Enable continuous card clock */
    regs->SMHC_CLKDIV = (div & UINT32_C(0xFF)) | EMMC_CCLK_ENB;
    regs->SMHC_CMD = EMMC_START | EMMC_PRG_CLK | EMMC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
    emmc->bus_clk_hz = emmc->mod_clk_hz / (pre_div * div);
    return true;
}

/* Abort an interrupted transfer and issue CMD12 so card returns to TRAN state */
static void emmc_abort_transfer(const emmc_t * const emmc, const bool send_cmd12)
{
    SMHC_TypeDef * const regs = emmc->instance;

#if EMMC_USE_IDMA
    regs->SMHC_IDST = UINT32_C(0xFFFFFFFF);
    regs->SMHC_IDIE = UINT32_C(0);
    regs->SMHC_IDMAC = EMMC_DMAC_IDMAC_RST;
    (void)local_wait32mask(&regs->SMHC_IDMAC, EMMC_DMAC_IDMAC_RST, UINT32_C(0), 50);
    regs->SMHC_IDMAC = UINT32_C(0);
    regs->SMHC_CTRL &= ~EMMC_DMA_EN;
#endif

    regs->SMHC_CTRL |= (EMMC_FIFO_RST | EMMC_DMA_RST);
    (void)local_wait32mask(&regs->SMHC_CTRL, EMMC_FIFO_RST | EMMC_DMA_RST, UINT32_C(0), 50);

    if (send_cmd12)
    {
        regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
        regs->SMHC_CMDARG = UINT32_C(0);
        regs->SMHC_CMD = (MMC_CMD12_STOP_TRANSMISSION & UINT32_C(0x3F)) |
                         EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC |
                         EMMC_STOP_ABORT_CMD | EMMC_START;
        (void)local_wait32mask(&regs->SMHC_CMD, EMMC_START, UINT32_C(0), 50);
        (void)local_wait32mask(&regs->SMHC_RINTSTS, EMMC_INT_CMD_DONE, EMMC_INT_CMD_DONE, 50);
    }

#if EMMC_USE_IDMA
    regs->SMHC_IDST = UINT32_C(0xFFFFFFFF);
#endif
    regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
}

/* Issue a standard command and optionally capture response registers */
static bool emmc_send_cmd(const emmc_t * const emmc, const uint32_t cmd_idx,
        const uint32_t arg, const uint32_t flags, uint32_t * const resp)
{
    SMHC_TypeDef * const regs = emmc->instance;

    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
    regs->SMHC_CMDARG = arg;

    const uint32_t extra_flags = ((flags & EMMC_DATA_EXPIRE) != UINT32_C(0)) ? EMMC_WAIT_PRE_OVER : UINT32_C(0);
    regs->SMHC_CMD = (cmd_idx & UINT32_C(0x3F)) | flags | extra_flags | EMMC_START;

    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, UINT32_C(0), 250) != 0)
    {
        regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
        TP();
        return false;
    }

    const uint32_t cmd_err_mask = ((flags & EMMC_DATA_EXPIRE) != UINT32_C(0))
        ? EMMC_INT_CMD_ERR_MASK
        : EMMC_INT_ERR_MASK;

    uint32_t rint_raw = UINT32_C(0);
    bool cmd_ok = false;
    for (uint32_t tries = UINT32_C(0); tries < UINT32_C(250); tries++)
    {
        rint_raw = regs->SMHC_RINTSTS;
        if ((rint_raw & cmd_err_mask) != UINT32_C(0))
        {
            break;
        }
        if ((rint_raw & EMMC_INT_CMD_DONE) != UINT32_C(0))
        {
            cmd_ok = true;
            break;
        }
        local_delay_ms(1);
    }

    if (!cmd_ok)
    {
        PRINTF("CMD%u arg=0x%08X RINT=0x%08X STAT=0x%08X\n",
               (unsigned)cmd_idx,
               (unsigned)arg,
               (unsigned)rint_raw,
               (unsigned)regs->SMHC_STATUS);
        regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
        TP();
        return false;
    }

    if (resp != NULL)
    {
        resp[0] = regs->SMHC_RESP0;
        if ((flags & EMMC_LONG_RESPONSE) != UINT32_C(0))
        {
            resp[1] = regs->SMHC_RESP1;
            resp[2] = regs->SMHC_RESP2;
            resp[3] = regs->SMHC_RESP3;
        }
    }

    if ((flags & EMMC_DATA_EXPIRE) == UINT32_C(0))
    {
        regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
    }
    return true;
}

#if EMMC_USE_IDMA
/* Build chained IDMA descriptor list and run a DMA data transfer */
static bool emmc_data_transfer(const emmc_t * const emmc, const uint32_t cmd_idx,
        const uint32_t arg, const uint32_t extra_flags, void * const buf,
        const uint32_t total_bytes, const bool is_write, const uint32_t timeout_ms)
{
    SMHC_TypeDef * const regs = emmc->instance;
    const uintptr_t base_addr = (uintptr_t)buf;
    const bool has_auto_stop = (extra_flags & EMMC_AUTO_STOP) != UINT32_C(0);

    if ((total_bytes == UINT32_C(0)) || ((base_addr & UINT32_C(0x03)) != UINT32_C(0)))
    {
        TP();
        return false;
    }

    const uint32_t des_count = (total_bytes + EMMC_IDMA_MAX_DES_BYTES - UINT32_C(1)) / EMMC_IDMA_MAX_DES_BYTES;
    if (des_count > EMMC_IDMA_MAX_DES)
    {
        TP();
        return false;
    }

    uint32_t remaining = total_bytes;
    uintptr_t cur_addr = base_addr;
    for (uint32_t i = UINT32_C(0); i < des_count; i++)
    {
        const uint32_t chunk = (remaining > EMMC_IDMA_MAX_DES_BYTES) ? EMMC_IDMA_MAX_DES_BYTES : remaining;
        uint32_t cfg = EMMC_IDMA_DES_OWN | EMMC_IDMA_DES_CHAIN;

        if (i == UINT32_C(0))
        {
            cfg |= EMMC_IDMA_DES_FIRST;
        }
        if (i == (des_count - UINT32_C(1)))
        {
            cfg |= EMMC_IDMA_DES_LAST;
            g_emmc_des[i].next_desc_ptr = UINT32_C(0);
        }
        else
        {
            cfg |= EMMC_IDMA_DES_DIC;
            g_emmc_des[i].next_desc_ptr = (uint32_t)(((uintptr_t)&g_emmc_des[i + UINT32_C(1)]) >> EMMC_IDMA_DES_SHIFT);
        }

        g_emmc_des[i].config = cfg;
        g_emmc_des[i].buf_size = chunk;
        g_emmc_des[i].buf_addr_ptr = (uint32_t)(cur_addr >> EMMC_IDMA_DES_SHIFT);

        cur_addr += chunk;
        remaining -= chunk;
    }

    emmc_dcache_clean(g_emmc_des, (size_t)des_count * sizeof(emmc_idma_des_t));
    if (is_write)
    {
        emmc_dcache_clean(buf, (size_t)total_bytes);
    }
    else
    {
        emmc_dcache_invalidate(buf, (size_t)total_bytes);
    }

    regs->SMHC_CTRL &= ~EMMC_FIFO_AC_MOD;
    regs->SMHC_CTRL |= (EMMC_FIFO_RST | EMMC_DMA_RST | EMMC_DMA_EN);
    if (local_wait32mask(&regs->SMHC_CTRL, EMMC_FIFO_RST | EMMC_DMA_RST, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_IDMAC = EMMC_DMAC_IDMAC_RST;
    if (local_wait32mask(&regs->SMHC_IDMAC, EMMC_DMAC_IDMAC_RST, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_IDST = UINT32_C(0xFFFFFFFF);
    regs->SMHC_IDIE = is_write
        ? (EMMC_IDST_TX_INT | EMMC_IDST_ERR_MASK)
        : (EMMC_IDST_RX_INT | EMMC_IDST_ERR_MASK);
    regs->SMHC_DLBA = (uint32_t)(((uintptr_t)&g_emmc_des[0]) >> EMMC_IDMA_DES_SHIFT);
    regs->SMHC_IDMAC = EMMC_DMAC_IDMAC_ON | EMMC_DMAC_FIX_BURST;

    regs->SMHC_BLKSIZ = UINT32_C(512);
    regs->SMHC_BYTCNT = total_bytes;

    uint32_t flags = EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC | EMMC_DATA_EXPIRE | extra_flags;
    if (is_write)
    {
        flags |= EMMC_WRITE;
    }

    uint32_t resp = UINT32_C(0);
    if (!emmc_send_cmd(emmc, cmd_idx, arg, flags, &resp))
    {
        emmc_abort_transfer(emmc, has_auto_stop);
        TP();
        return false;
    }

    const uint32_t done_bits = has_auto_stop
        ? (EMMC_INT_DATA_OVER | EMMC_INT_AUTO_CMD_DONE)
        : EMMC_INT_DATA_OVER;
    const uint32_t err_mask = is_write ? EMMC_INT_TX_ERR_MASK : EMMC_INT_RX_ERR_MASK;
    const uint32_t dma_done_bit = is_write ? EMMC_IDST_TX_INT : EMMC_IDST_RX_INT;

    uint32_t rint_raw = UINT32_C(0);
    uint32_t idst_raw = UINT32_C(0);
    bool data_ok = false;
    bool dma_ok = false;

    for (uint32_t tries = UINT32_C(0); tries < timeout_ms; tries++)
    {
        rint_raw = regs->SMHC_RINTSTS;
        idst_raw = regs->SMHC_IDST;

        if (((rint_raw & err_mask) != UINT32_C(0)) ||
            ((idst_raw & EMMC_IDST_ERR_MASK) != UINT32_C(0)))
        {
            break;
        }
        if ((rint_raw & done_bits) == done_bits)
        {
            data_ok = true;
        }
        if ((idst_raw & dma_done_bit) != UINT32_C(0))
        {
            dma_ok = true;
        }
        if (data_ok && dma_ok)
        {
            break;
        }
        local_delay_ms(1);
    }

    const uint32_t dlba_raw = regs->SMHC_DLBA;
    const uint32_t stat_raw = regs->SMHC_STATUS;

    regs->SMHC_IDST = UINT32_C(0xFFFFFFFF);
    regs->SMHC_IDIE = UINT32_C(0);
    regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
    regs->SMHC_IDMAC = UINT32_C(0);
    regs->SMHC_CTRL &= ~EMMC_DMA_EN;

    emmc_dcache_invalidate(&g_emmc_des[des_count - UINT32_C(1)], sizeof(emmc_idma_des_t));
    const bool last_des_released = (g_emmc_des[des_count - UINT32_C(1)].config & EMMC_IDMA_DES_OWN) == UINT32_C(0);

    if (!(data_ok && dma_ok && last_des_released))
    {
        PRINTF("IDMA cmd=%u RINT=0x%08X IDST=0x%08X STAT=0x%08X DLBA=0x%08X LAST_CFG=0x%08X\n",
               (unsigned)cmd_idx,
               (unsigned)rint_raw,
               (unsigned)idst_raw,
               (unsigned)stat_raw,
               (unsigned)dlba_raw,
               (unsigned)g_emmc_des[des_count - UINT32_C(1)].config);
        emmc_abort_transfer(emmc, has_auto_stop);
        TP();
        return false;
    }

    if (!is_write)
    {
        emmc_dcache_invalidate(buf, (size_t)total_bytes);
    }

    return true;
}
#else
/* Run a tight-polled CPU PIO data transfer through SMHC_FIFO (32-bit aligned buffer) */
static bool emmc_data_transfer(const emmc_t * const emmc, const uint32_t cmd_idx,
        const uint32_t arg, const uint32_t extra_flags, void * const buf,
        const uint32_t total_bytes, const bool is_write, const uint32_t timeout_ms)
{
    SMHC_TypeDef * const regs = emmc->instance;
    const uintptr_t base_addr = (uintptr_t)buf;
    const bool has_auto_stop = (extra_flags & EMMC_AUTO_STOP) != UINT32_C(0);

    if ((total_bytes == UINT32_C(0)) ||
        ((total_bytes & UINT32_C(0x03)) != UINT32_C(0)) ||
        ((base_addr & UINT32_C(0x03)) != UINT32_C(0)))
    {
        TP();
        return false;
    }

    /* Ensure AHB CPU FIFO access is selected and IDMAC is completely disabled */
    regs->SMHC_IDMAC = UINT32_C(0);
    regs->SMHC_CTRL &= ~EMMC_DMA_EN;
    regs->SMHC_CTRL |= (EMMC_FIFO_AC_MOD | EMMC_FIFO_RST);
    if (local_wait32mask(&regs->SMHC_CTRL, EMMC_FIFO_RST, UINT32_C(0), 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = UINT32_C(512);
    regs->SMHC_BYTCNT = total_bytes;

    uint32_t flags = EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC | EMMC_DATA_EXPIRE | extra_flags;
    if (is_write)
    {
        flags |= EMMC_WRITE;
    }

    uint32_t resp = UINT32_C(0);
    if (!emmc_send_cmd(emmc, cmd_idx, arg, flags, &resp))
    {
        emmc_abort_transfer(emmc, has_auto_stop);
        TP();
        return false;
    }

    const uint32_t err_mask = is_write ? EMMC_INT_TX_ERR_MASK : EMMC_INT_RX_ERR_MASK;
    const uint32_t total_words = total_bytes / UINT32_C(4);
    uint32_t words_done = UINT32_C(0);

    if (is_write)
    {
        const uint32_t * const src = (const uint32_t *)buf;
        uint32_t spin = UINT32_C(0);
        while (words_done < total_words)
        {
            const uint32_t status = regs->SMHC_STATUS;
            if ((status & EMMC_STATUS_FIFO_FULL) == UINT32_C(0))
            {
                regs->SMHC_FIFO = src[words_done++];
                spin = UINT32_C(0);
                continue;
            }
            if ((regs->SMHC_RINTSTS & err_mask) != UINT32_C(0))
            {
                emmc_abort_transfer(emmc, has_auto_stop);
                TP();
                return false;
            }
            spin++;
            if (spin >= EMMC_PIO_FIFO_SPIN_MAX)
            {
                emmc_abort_transfer(emmc, has_auto_stop);
                TP();
                return false;
            }
        }
    }
    else
    {
        uint32_t * const dst = (uint32_t *)buf;
        uint32_t spin = UINT32_C(0);
        while (words_done < total_words)
        {
            const uint32_t status = regs->SMHC_STATUS;
            if ((status & EMMC_STATUS_FIFO_EMPTY) == UINT32_C(0))
            {
                dst[words_done++] = regs->SMHC_FIFO;
                spin = UINT32_C(0);
                continue;
            }
            const uint32_t rint_cur = regs->SMHC_RINTSTS;
            if ((rint_cur & err_mask) != UINT32_C(0))
            {
                PRINTF("PIO RX err cmd=%u arg=0x%08X RINT=0x%08X STAT=0x%08X words=%u/%u\n",
                       (unsigned)cmd_idx,
                       (unsigned)arg,
                       (unsigned)rint_cur,
                       (unsigned)status,
                       (unsigned)words_done,
                       (unsigned)total_words);
                emmc_abort_transfer(emmc, has_auto_stop);
                TP();
                return false;
            }
            spin++;
            if (spin >= EMMC_PIO_FIFO_SPIN_MAX)
            {
                PRINTF("PIO RX empty timeout cmd=%u arg=0x%08X RINT=0x%08X STAT=0x%08X words=%u/%u\n",
                       (unsigned)cmd_idx,
                       (unsigned)arg,
                       (unsigned)rint_cur,
                       (unsigned)status,
                       (unsigned)words_done,
                       (unsigned)total_words);
                emmc_abort_transfer(emmc, has_auto_stop);
                TP();
                return false;
            }
        }
    }

    const uint32_t done_bits = has_auto_stop
        ? (EMMC_INT_DATA_OVER | EMMC_INT_AUTO_CMD_DONE)
        : EMMC_INT_DATA_OVER;
    uint32_t rint_raw = UINT32_C(0);
    bool data_ok = false;

    for (uint32_t tries = UINT32_C(0); tries < timeout_ms; tries++)
    {
        rint_raw = regs->SMHC_RINTSTS;
        if ((rint_raw & err_mask) != UINT32_C(0))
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

    const uint32_t stat_raw = regs->SMHC_STATUS;
    regs->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);

    if (!data_ok)
    {
        PRINTF("PIO cmd=%u RINT=0x%08X STAT=0x%08X words=%u/%u\n",
               (unsigned)cmd_idx,
               (unsigned)rint_raw,
               (unsigned)stat_raw,
               (unsigned)words_done,
               (unsigned)total_words);
        emmc_abort_transfer(emmc, has_auto_stop);
        TP();
        return false;
    }

    return true;
}
#endif

/* Poll eMMC status register via CMD13 until device transitions to TRAN state */
static bool emmc_wait_tran(const emmc_t * const emmc, const uint32_t timeout_ms)
{
    for (uint32_t i = UINT32_C(0); i < timeout_ms; i++)
    {
        uint32_t r1 = UINT32_C(0);
        if (emmc_send_cmd(emmc, MMC_CMD13_SEND_STATUS, emmc->rca << 16,
                          EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
        {
            const uint32_t state = (r1 >> 9) & UINT32_C(0x0F);
            const bool ready_for_data = (r1 & (UINT32_C(1) << 8)) != UINT32_C(0);
            if (ready_for_data && (state == UINT32_C(4)))
            {
                return true;
            }
        }
        local_delay_ms(1);
    }
    TP();
    return false;
}

/* Issue CMD6 SWITCH command to modify a single byte in EXT_CSD */
static bool emmc_switch(const emmc_t * const emmc, const uint8_t index, const uint8_t value)
{
    /* [25:24]=3 (Write Byte), [23:16]=Index, [15:8]=Value, [2:0]=0 (Cmd Set) */
    const uint32_t arg = (UINT32_C(3) << 24) | ((uint32_t)index << 16) | ((uint32_t)value << 8);
    uint32_t r1 = UINT32_C(0);

    if (!emmc_send_cmd(emmc, MMC_CMD6_SWITCH, arg,
                       EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
    {
        TP();
        return false;
    }

    return emmc_wait_tran(emmc, UINT32_C(1000));
}

/* Read 512-byte Extended CSD register via CMD8 */
static bool emmc_read_ext_csd(emmc_t * const emmc)
{
    if (!emmc_data_transfer(emmc, MMC_CMD8_SEND_EXT_CSD, UINT32_C(0), UINT32_C(0),
                            g_emmc_ext_csd_buf, UINT32_C(512), false, UINT32_C(500)))
    {
        TP();
        return false;
    }

    emmc->ext_csd_rev = g_emmc_ext_csd_buf[192];

    /* Extract SEC_COUNT from EXT_CSD[215:212] for > 2 GB eMMC devices */
    const uint32_t sec_count = (uint32_t)g_emmc_ext_csd_buf[212] |
                               ((uint32_t)g_emmc_ext_csd_buf[213] << 8) |
                               ((uint32_t)g_emmc_ext_csd_buf[214] << 16) |
                               ((uint32_t)g_emmc_ext_csd_buf[215] << 24);
    if (sec_count > UINT32_C(0))
    {
        emmc->sector_count = (uint64_t)sec_count;
        emmc->capacity_bytes = (uint64_t)sec_count * UINT64_C(512);
    }

    return true;
}

/* Initialize SMHC2 host controller and execute JEDEC eMMC 8-bit 1.8V High-Speed SDR init */
bool emmc_init(emmc_t * const emmc, SMHC_TypeDef * const instance, const uint32_t mod_clk_hz)
{
    if ((emmc == NULL) || (instance == NULL))
    {
        TP();
        return false;
    }

    emmc->instance = instance;
    emmc->rca = UINT32_C(1);
    emmc->is_sector_mode = false;
    emmc->ext_csd_rev = 0U;
    emmc->mod_clk_hz = mod_clk_hz;
    emmc->bus_clk_hz = UINT32_C(0);
    emmc->tran_speed_hz = UINT32_C(0);
    emmc->capacity_bytes = UINT64_C(0);
    emmc->sector_count = UINT64_C(0);

    /* Hardware reset eMMC chip via SMHC_HWRST pin if routed */
    instance->SMHC_HWRST = UINT32_C(0);
    local_delay_ms(2);
    instance->SMHC_HWRST = UINT32_C(1);
    local_delay_ms(2);

    /* Reset host controller, FIFO, and DMA state machines (clears any leftover BootROM/SPL state) */
    instance->SMHC_IDMAC = UINT32_C(0);
    const uint32_t rst_mask = EMMC_SOFT_RST | EMMC_FIFO_RST | EMMC_DMA_RST;
    instance->SMHC_CTRL = rst_mask;
    if (local_wait32mask(&instance->SMHC_CTRL, rst_mask, UINT32_C(0), 250) != 0)
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* Configure IDMAC (EMMC_FIFO_AC_MOD=0) or CPU PIO (EMMC_FIFO_AC_MOD=1) and SMHC2 thresholds */
#if EMMC_USE_IDMA
    instance->SMHC_CTRL = UINT32_C(0);
#else
    instance->SMHC_CTRL = EMMC_FIFO_AC_MOD;
#endif
    instance->SMHC_TMOUT = UINT32_C(0xFFFFFFFF);
    instance->SMHC_CTYPE = EMMC_CTYPE_1BIT;
    instance->SMHC_BLKSIZ = UINT32_C(512);
    instance->SMHC_RINTSTS = UINT32_C(0xFFFFFFFF);
    instance->SMHC_INTMASK = UINT32_C(0);
    instance->SMHC_IDST = UINT32_C(0xFFFFFFFF);
    instance->SMHC_IDIE = UINT32_C(0);
#if EMMC_USE_IDMA
    instance->SMHC_FIFOTH = UINT32_C(0x300F00F0);
#if defined SMHC2 && 1
    if (instance == SMHC2)
    {
        instance->SMHC_THLD = UINT32_C(0x00000000);
        instance->SMHC_SFC = UINT32_C(0x00000006);
        instance->SMHC_CSDC = UINT32_C(0x00000003);
    }
#endif
#else
    instance->SMHC_FIFOTH = (UINT32_C(2) << 28) | (UINT32_C(15) << 16) | UINT32_C(16);
#if defined SMHC2 && 1
    if (instance == SMHC2)
    {
        /* Enable 512-byte read threshold (CARD_RD_THLD_ENB) so card clock gates instead of overflowing FIFO */
        instance->SMHC_THLD = (UINT32_C(512) << 16) | (UINT32_C(1) << 0);
        instance->SMHC_SFC = UINT32_C(0x00000006);
        instance->SMHC_CSDC = UINT32_C(0x00000003);
    }
#endif
#endif

    /* Set identification clock frequency to 400 kHz */
    if (!emmc_set_clock(emmc, UINT32_C(400000)))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    local_delay_ms(5);

    /* CMD0: Reset eMMC device to Idle state */
    if (!emmc_send_cmd(emmc, MMC_CMD0_GO_IDLE_STATE, UINT32_C(0), EMMC_SEND_INIT_SEQ, NULL))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    local_delay_ms(2);

    /* CMD1: Poll OCR with Sector Mode (bit 30) and 1.70-1.95V (bit 7) + 2.7-3.6V support */
    const uint32_t ocr_arg = UINT32_C(0x40FF8080);
    uint32_t ocr = UINT32_C(0);
    bool card_ready = false;
    for (uint32_t i = UINT32_C(0); i < UINT32_C(100); i++)
    {
        if (!emmc_send_cmd(emmc, MMC_CMD1_SEND_OP_COND, ocr_arg, EMMC_RESP_EXPIRE, &ocr))
        {
            emmc->instance = NULL;
            TP();
            return false;
        }
        if ((ocr & (UINT32_C(1) << 31)) != UINT32_C(0))
        {
            emmc->is_sector_mode = ((ocr >> 29) & UINT32_C(0x03)) == UINT32_C(2);
            card_ready = true;
            break;
        }
        local_delay_ms(10);
    }
    if (!card_ready)
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* CMD2: Read Card Identification (CID) register */
    if (!emmc_send_cmd(emmc, MMC_CMD2_ALL_SEND_CID, UINT32_C(0),
                       EMMC_RESP_EXPIRE | EMMC_LONG_RESPONSE | EMMC_CHK_RESP_CRC, emmc->cid))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* CMD3: Assign Relative Card Address (RCA) to eMMC device */
    uint32_t r1 = UINT32_C(0);
    if (!emmc_send_cmd(emmc, MMC_CMD3_SET_RELATIVE_ADDR, emmc->rca << 16,
                       EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* CMD9: Read Card-Specific Data (CSD) register */
    if (!emmc_send_cmd(emmc, MMC_CMD9_SEND_CSD, emmc->rca << 16,
                       EMMC_RESP_EXPIRE | EMMC_LONG_RESPONSE | EMMC_CHK_RESP_CRC, emmc->csd))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    emmc_parse_csd(emmc);

    /* CMD7: Select eMMC device and transition to Transfer State */
    if (!emmc_send_cmd(emmc, MMC_CMD7_SELECT_CARD, emmc->rca << 16,
                       EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    if (!emmc_wait_tran(emmc, UINT32_C(500)))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* CMD8: Read 512-byte EXT_CSD register for exact sector count and revision */
    if (!emmc_read_ext_csd(emmc))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* CMD6: Switch EXT_CSD[185] (HS_TIMING) to High-Speed SDR (value = 1) when DEVICE_TYPE bit 1 is set */
    uint32_t target_hz = UINT32_C(25000000);
    if ((g_emmc_ext_csd_buf[196] & (UINT32_C(1) << 1)) != UINT32_C(0))
    {
        if (!emmc_switch(emmc, 185U, 1U))
        {
            emmc->instance = NULL;
            TP();
            return false;
        }
        target_hz = UINT32_C(52000000);
    }

    /* CMD6: Switch eMMC EXT_CSD[183] (BUS_WIDTH) to 8-bit SDR mode (value = 2) */
    if (!emmc_switch(emmc, 183U, 2U))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    instance->SMHC_CTYPE = EMMC_CTYPE_8BIT;

    /* CMD16: Enforce 512-byte block length for byte-addressed devices */
    if (!emmc->is_sector_mode)
    {
        if (!emmc_send_cmd(emmc, MMC_CMD16_SET_BLOCKLEN, UINT32_C(512),
                           EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
        {
            emmc->instance = NULL;
            TP();
            return false;
        }
    }

    /* Switch to 52 MHz High-Speed SDR (div rounds up to <= 52 MHz, e.g. 50 MHz at 200 MHz mod_clk) */
    if (!emmc_set_clock(emmc, target_hz))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    return true;
}

/* Read contiguous 512-byte sectors from eMMC into 4-byte aligned buffer */
bool emmc_read_blocks(const emmc_t * const emmc, const uint32_t sector,
        const uint32_t count, void * const buf)
{
    if ((emmc == NULL) || (emmc->instance == NULL) || (buf == NULL))
    {
        TP();
        return false;
    }
    if (count == UINT32_C(0))
    {
        return true;
    }

#if EMMC_USE_IDMA
    const uint32_t max_sectors = (EMMC_IDMA_MAX_DES * EMMC_IDMA_MAX_DES_BYTES) / UINT32_C(512);
#else
    const uint32_t max_sectors = 1;//UINT32_C(256);
#endif
    uint8_t *dst = (uint8_t *)buf;
    uint32_t cur_sector = sector;
    uint32_t remaining = count;

    while (remaining > UINT32_C(0))
    {
        const uint32_t chunk = (remaining > max_sectors) ? max_sectors : remaining;
        const uint32_t addr = emmc->is_sector_mode ? cur_sector : (cur_sector * UINT32_C(512));
        const uint32_t cmd = (chunk == UINT32_C(1)) ? MMC_CMD17_READ_SINGLE_BLOCK : MMC_CMD18_READ_MULTI_BLOCK;
        const uint32_t extra = (chunk > UINT32_C(1)) ? EMMC_AUTO_STOP : UINT32_C(0);

        if (!emmc_data_transfer(emmc, cmd, addr, extra, dst,
                                chunk * UINT32_C(512), false, UINT32_C(500)))
        {
            TP();
            return false;
        }

        cur_sector += chunk;
        remaining -= chunk;
        dst += chunk * UINT32_C(512);
    }

    return true;
}

/* Write contiguous 512-byte sectors to eMMC from 4-byte aligned buffer */
bool emmc_write_blocks(const emmc_t * const emmc, const uint32_t sector,
        const uint32_t count, const void * const buf)
{
    if ((emmc == NULL) || (emmc->instance == NULL) || (buf == NULL))
    {
        TP();
        return false;
    }
    if (count == UINT32_C(0))
    {
        return true;
    }

#if EMMC_USE_IDMA
    const uint32_t max_sectors = (EMMC_IDMA_MAX_DES * EMMC_IDMA_MAX_DES_BYTES) / UINT32_C(512);
#else
    const uint32_t max_sectors = 1;//UINT32_C(256);
#endif
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t cur_sector = sector;
    uint32_t remaining = count;

    while (remaining > UINT32_C(0))
    {
        /* Ensure eMMC has returned to TRAN state before starting transfer */
        if (!emmc_wait_tran(emmc, UINT32_C(1000)))
        {
            TP();
            return false;
        }

        const uint32_t chunk = (remaining > max_sectors) ? max_sectors : remaining;
        const uint32_t addr = emmc->is_sector_mode ? cur_sector : (cur_sector * UINT32_C(512));
        const uint32_t cmd = (chunk == UINT32_C(1)) ? MMC_CMD24_WRITE_SINGLE_BLOCK : MMC_CMD25_WRITE_MULTI_BLOCK;
        const uint32_t extra = (chunk > UINT32_C(1)) ? EMMC_AUTO_STOP : UINT32_C(0);

        if (!emmc_data_transfer(emmc, cmd, addr, extra, (void *)src,
                                chunk * UINT32_C(512), true, UINT32_C(1000)))
        {
            TP();
            return false;
        }

        /* Poll CMD13 until eMMC internal flash programming finishes and state returns to TRAN */
        if (!emmc_wait_tran(emmc, UINT32_C(1000)))
        {
            TP();
            return false;
        }

        cur_sector += chunk;
        remaining -= chunk;
        src += chunk * UINT32_C(512);
    }

    return true;
}
#endif
#endif
