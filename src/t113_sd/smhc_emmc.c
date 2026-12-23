#include "hardware.h"
#if WITHUSEEMMC && WITHSDHCHW
#if CPUSTYLE_ALLWINNER
#include "formats.h"
#include "clocks.h"
#include "smhc_emmc.h"

/* CSD TRAN_SPEED lookup tables per JEDEC eMMC Standard */
static const uint32_t emmc_tran_speed_unit[8] = {
    10000U, 100000U, 1000000U, 10000000U, 0U, 0U, 0U, 0U
};

static const uint32_t emmc_tran_speed_mantissa[16] = {
    0U, 10U, 12U, 13U, 15U, 20U, 25U, 30U,
    35U, 40U, 45U, 50U, 55U, 60U, 70U, 80U
};

/* Parse 128-bit CSD register for base transfer speed and legacy capacity */
static void emmc_parse_csd(emmc_t * const emmc)
{
    const uint32_t * const csd = emmc->csd;

    /* TRAN_SPEED is located at CSD[103:96] -> csd[3] bits [7:0] */
    const uint32_t tran_speed_raw = csd[3] & 0xFFU;
    const uint32_t unit = emmc_tran_speed_unit[tran_speed_raw & 0x07U];
    const uint32_t mantissa = emmc_tran_speed_mantissa[(tran_speed_raw >> 3) & 0x0FU];
    emmc->tran_speed_hz = (unit / 10U) * mantissa;

    /* Legacy CSD capacity calculation (for <= 2 GB devices; > 2 GB uses EXT_CSD SEC_COUNT) */
    const uint32_t read_bl_len = (csd[2] >> 16) & 0x0FU;
    const uint32_t csize = ((csd[2] & 0x3FFU) << 2) | ((csd[1] >> 30) & 0x03U);
    const uint32_t cmult = (csd[1] >> 15) & 0x07U;

    if (csize != 0xFFFU)
    {
        emmc->capacity_bytes = (uint64_t)(csize + 1U) << (cmult + 2U + read_bl_len);
        emmc->sector_count = emmc->capacity_bytes / 512ULL;
    }
}

/* Calibrate SMHC2 sample and data strobe delay chains for T507 */
static void emmc_calibrate_delay(SMHC_TypeDef * const regs)
{
    /* Set 180-degree drive phase shift for CMD and DAT lines */
    regs->SMHC_DRV_DL = (1U << 16) | (1U << 17);

    /* Sample delay chain calibration sequence */
    regs->SMHC_SAMP_DL = 0x000000A0;
    regs->SMHC_SAMP_DL = 0x00000000;
    regs->SMHC_SAMP_DL |= (1U << 15);

    if (local_wait32mask(&regs->SMHC_SAMP_DL, (1U << 14), (1U << 14), 250) != 0)
    {
        TP();
        regs->SMHC_SAMP_DL = (1U << 7) | 0x20;
    }
    else
    {
        const uint32_t cal_val = (regs->SMHC_SAMP_DL >> 8) & 0x3F;
        regs->SMHC_SAMP_DL = (1U << 7) | cal_val;
    }

    /* Data Strobe delay chain calibration sequence (SMHC2 specific) */
#if defined SMHC2 && 1
    if (regs == SMHC2)
    {
        regs->SMHC_DS_DL = 0x000000A0;
        regs->SMHC_DS_DL = 0x00000000;
        regs->SMHC_DS_DL |= (1U << 15);

        if (local_wait32mask(&regs->SMHC_DS_DL, (1U << 14), (1U << 14), 250) != 0)
        {
            TP();
            regs->SMHC_DS_DL = (1U << 7) | 0x20;
        }
        else
        {
            const uint32_t ds_val = (regs->SMHC_DS_DL >> 8) & 0x3F;
            regs->SMHC_DS_DL = (1U << 7) | ds_val;
        }
    }
#endif
}

/* Update SMHC2 internal clock divider and apply new bus frequency */
static bool emmc_set_clock(emmc_t * const emmc,  uint32_t target_hz)
{
    SMHC_TypeDef * const regs = emmc->instance;

     if (target_hz > 4000000)
    	target_hz = 4000000;
    /* Account for New Timing Mode pre-divider if active in SMHC_NTSR */
    const uint32_t pre_div = (regs->SMHC_NTSR & (1U << 31)) ? 4U : 2U;
    uint32_t div = (emmc->mod_clk_hz + (pre_div * target_hz) - 1U) / (pre_div * target_hz);
    if (div == 0)
    {
        div = 1;
    }
    else if (div > 255)
    {
        div = 255;
    }

    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, 0 * EMMC_START, 250) != 0)
    {
        TP();
        return false;
    }

    /* Disable card clock and program new divider */
    regs->SMHC_CLKDIV = (div & 0xFF);
    regs->SMHC_CMD = EMMC_START | EMMC_PRG_CLK | EMMC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, 0 * EMMC_START, 250) != 0)
    {
        TP();
        return false;
    }

    /* Enable continuous card clock */
    regs->SMHC_CLKDIV = (div & 0xFF) | EMMC_CCLK_ENB;
    regs->SMHC_CMD = EMMC_START | EMMC_PRG_CLK | EMMC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, 0 * EMMC_START, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    emmc->bus_clk_hz = emmc->mod_clk_hz / (pre_div * div);
    return true;
}
/* Issue a standard command and optionally capture response registers */
static bool emmc_send_cmd(const emmc_t * const emmc, const uint32_t cmd_idx,
        const uint32_t arg, const uint32_t flags, uint32_t * const resp)
{
    SMHC_TypeDef * const regs = emmc->instance;

    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, 0 * EMMC_START, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    regs->SMHC_CMDARG = arg;

    const uint32_t extra_flags = (flags & EMMC_DATA_EXPIRE) ? EMMC_WAIT_PRE_OVER : 0U;
    regs->SMHC_CMD = (cmd_idx & 0x3F) | flags | extra_flags | EMMC_START;

    if (local_wait32mask(&regs->SMHC_CMD, EMMC_START, 0 * EMMC_START, 250) != 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
        TP();
        return false;
    }

    const uint32_t wait_mask = EMMC_INT_CMD_DONE | EMMC_INT_ERR_MASK;
    if (local_wait32mask(&regs->SMHC_RINTSTS, wait_mask, EMMC_INT_CMD_DONE, 250) != 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
        TP();
        return false;
    }

    if (resp)
    {
        resp[0] = regs->SMHC_RESP0;
        if (flags & EMMC_LONG_RESPONSE)
        {
            resp[1] = regs->SMHC_RESP1;
            resp[2] = regs->SMHC_RESP2;
            resp[3] = regs->SMHC_RESP3;
        }
    }

    if (!(flags & EMMC_DATA_EXPIRE))
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
    }
    return true;
}

/* Poll eMMC status register via CMD13 until device transitions to TRAN state */
static bool emmc_wait_tran(const emmc_t * const emmc, const uint32_t timeout_ms)
{
    for (uint32_t i = 0; i < timeout_ms; i++)
    {
        uint32_t r1;
        if (emmc_send_cmd(emmc, MMC_CMD13_SEND_STATUS, emmc->rca << 16,
                          EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
        {
            const uint32_t state = (r1 >> 9) & 0x0FU;
            const bool ready_for_data = (r1 & (1U << 8)) != 0;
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

/* Issue CMD6 SWITCH command to modify a single byte in EXT_CSD */
static bool emmc_switch(const emmc_t * const emmc, const uint8_t index, const uint8_t value)
{
    /* [25:24]=3 (Write Byte), [23:16]=Index, [15:8]=Value, [2:0]=0 (Cmd Set) */
    const uint32_t arg = (3U << 24) | ((uint32_t)index << 16) | ((uint32_t)value << 8);
    uint32_t r1;

    if (!emmc_send_cmd(emmc, MMC_CMD6_SWITCH, arg,
                       EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
    {
        TP();
        return false;
    }

    return emmc_wait_tran(emmc, 1000);
}

/* Read 512-byte Extended CSD register via CMD8 */
static bool emmc_read_ext_csd(emmc_t * const emmc)
{
    SMHC_TypeDef * const regs = emmc->instance;
    uint32_t ext_csd_words[512 / 4];

    regs->SMHC_CTRL |= EMMC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, EMMC_FIFO_RST, 0 * EMMC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 512;
    regs->SMHC_BYTCNT = 512;

    uint32_t resp;
    if (!emmc_send_cmd(emmc, MMC_CMD8_SEND_EXT_CSD, 0,
                       EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC | EMMC_DATA_EXPIRE, &resp))
    {
        TP();
        return false;
    }

    uint32_t words_read = 0;
    while (words_read < (512U / 4U))
    {
        if (local_wait32mask(&regs->SMHC_STATUS, EMMC_STATUS_FIFO_EMPTY, 0 * EMMC_STATUS_FIFO_EMPTY, 500) != 0)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & EMMC_INT_ERR_MASK)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        while (!(regs->SMHC_STATUS & EMMC_STATUS_FIFO_EMPTY) && (words_read < (512U / 4U)))
        {
            ext_csd_words[words_read++] = regs->SMHC_FIFO;
        }
    }

    const uint32_t data_mask = EMMC_INT_DATA_OVER | EMMC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, EMMC_INT_DATA_OVER, 500);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }

    const uint8_t * const ext_csd = (const uint8_t *)ext_csd_words;
    emmc->ext_csd_rev = ext_csd[192];

    /* Extract SEC_COUNT from EXT_CSD[215:212] for > 2 GB eMMC devices */
    const uint32_t sec_count = (uint32_t)ext_csd[212] |
                               ((uint32_t)ext_csd[213] << 8) |
                               ((uint32_t)ext_csd[214] << 16) |
                               ((uint32_t)ext_csd[215] << 24);
    if (sec_count > 0)
    {
        emmc->sector_count = (uint64_t)sec_count;
        emmc->capacity_bytes = (uint64_t)sec_count * 512ULL;
    }

    return true;
}

/* Initialize SMHC2 host controller and execute JEDEC eMMC 8-bit 1.8V initialization */
bool emmc_init(emmc_t * const emmc, SMHC_TypeDef * const instance, const uint32_t mod_clk_hz)
{
    if ((emmc == NULL) || (instance == NULL))
    {
        TP();
        return false;
    }

    emmc->instance = instance;
    emmc->rca = 1U;
    emmc->is_sector_mode = false;
    emmc->ext_csd_rev = 0;
    emmc->mod_clk_hz = mod_clk_hz;
    emmc->bus_clk_hz = 0;
    emmc->tran_speed_hz = 0;
    emmc->capacity_bytes = 0;
    emmc->sector_count = 0;

    /* Hardware reset eMMC chip via SMHC_HWRST pin if routed */
    instance->SMHC_HWRST = 0;
    local_delay_ms(2);
    instance->SMHC_HWRST = 1;
    local_delay_ms(2);

    /* Reset host controller, FIFO, and DMA state machines */
    const uint32_t rst_mask = EMMC_SOFT_RST | EMMC_FIFO_RST | EMMC_DMA_RST;
    instance->SMHC_CTRL = rst_mask;
    if (local_wait32mask(&instance->SMHC_CTRL, rst_mask, 0 * rst_mask, 250) != 0)
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* Configure AHB FIFO access (CPU PIO mode) and SMHC2 specific registers */
    instance->SMHC_CTRL = EMMC_FIFO_AC_MOD;
    instance->SMHC_TMOUT = 0xFFFFFFFF;
    instance->SMHC_CTYPE = 0; /* 1-bit initial bus width */
    instance->SMHC_BLKSIZ = 512;
    instance->SMHC_RINTSTS = 0xFFFFFFFF;
    instance->SMHC_INTMASK = 0;
    instance->SMHC_FIFOTH = 0x300F00F0;
#if defined SMHC2 && 1
    if (instance == SMHC2)
    {
        instance->SMHC_THLD = 0x02000004;
        instance->SMHC_SFC = (3U << 1) | (1U << 0);
        instance->SMHC_CSDC = 0x00000006;
    }
#endif
    /* Set identification clock frequency to 400 kHz */
    if (!emmc_set_clock(emmc, 400000U))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    local_delay_ms(5);

    /* CMD0: Reset eMMC device to Idle state */
    if (!emmc_send_cmd(emmc, MMC_CMD0_GO_IDLE_STATE, 0, EMMC_SEND_INIT_SEQ, NULL))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    local_delay_ms(2);

    /* CMD1: Poll OCR with Sector Mode (bit 30) and 1.70-1.95V (bit 7) + 2.7-3.6V support */
    const uint32_t ocr_arg = 0x40FF8080U;
    uint32_t ocr = 0;
    bool card_ready = false;
    for (uint32_t i = 0; i < 100U; i++)
    {
        if (!emmc_send_cmd(emmc, MMC_CMD1_SEND_OP_COND, ocr_arg, EMMC_RESP_EXPIRE, &ocr))
        {
            emmc->instance = NULL;
            TP();
            return false;
        }
        if (ocr & (1U << 31))
        {
            emmc->is_sector_mode = ((ocr >> 29) & 0x03U) == 2U;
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
    if (!emmc_send_cmd(emmc, MMC_CMD2_ALL_SEND_CID, 0,
                       EMMC_RESP_EXPIRE | EMMC_LONG_RESPONSE | EMMC_CHK_RESP_CRC, emmc->cid))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* CMD3: Assign Relative Card Address (RCA) to eMMC device */
    uint32_t r1;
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

    if (!emmc_wait_tran(emmc, 500U))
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

    /* CMD6: Switch eMMC EXT_CSD[183] (BUS_WIDTH) to 8-bit SDR mode (value = 2) */
    if (!emmc_switch(emmc, 183U, 2U))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }
    instance->SMHC_CTYPE = 2; /* 2 = 8-bit bus width in SMHC */

    /* CMD16: Enforce 512-byte block length for byte-addressed devices */
    if (!emmc->is_sector_mode)
    {
        if (!emmc_send_cmd(emmc, MMC_CMD16_SET_BLOCKLEN, 512U,
                           EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC, &r1))
        {
            emmc->instance = NULL;
            TP();
            return false;
        }
    }

    /* Single final clock switch to 25 MHz operating frequency */
    if (!emmc_set_clock(emmc, 25000000U))
    {
        emmc->instance = NULL;
        TP();
        return false;
    }

    /* Calibrate sample and data strobe delay chains at 25 MHz */
    emmc_calibrate_delay(instance);
    return true;
}

/* Read contiguous 512-byte sectors from eMMC into 32-bit aligned buffer via CPU FIFO */
bool emmc_read_blocks(const emmc_t * const emmc, const uint32_t sector,
        const uint32_t count, void * const buf)
{
    if ((emmc == NULL) || (emmc->instance == NULL) || (buf == NULL))
    {
        TP();
        return false;
    }
    if (count == 0)
    {
        return true;
    }

    SMHC_TypeDef * const regs = emmc->instance;
    uint32_t * const dst = (uint32_t *)buf;
    const uint32_t total_words = (count * 512U) / 4U;
    const uint32_t addr = emmc->is_sector_mode ? sector : (sector * 512U);

    /* Flush FIFO pointers before initiating transfer */
    regs->SMHC_CTRL |= EMMC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, EMMC_FIFO_RST, 0 * EMMC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 512;
    regs->SMHC_BYTCNT = count * 512U;

    const uint32_t cmd = (count == 1U) ? MMC_CMD17_READ_SINGLE_BLOCK : MMC_CMD18_READ_MULTI_BLOCK;
    const uint32_t flags = EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC |
                           EMMC_DATA_EXPIRE | ((count > 1U) ? EMMC_AUTO_STOP : 0U);

    uint32_t resp;
    if (!emmc_send_cmd(emmc, cmd, addr, flags, &resp))
    {
        TP();
        return false;
    }

    /* Drain RX FIFO as words arrive from eMMC */
    uint32_t words_read = 0;
    while (words_read < total_words)
    {
        if (local_wait32mask(&regs->SMHC_STATUS, EMMC_STATUS_FIFO_EMPTY, 0 * EMMC_STATUS_FIFO_EMPTY, 500) != 0)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & EMMC_INT_ERR_MASK)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        while (!(regs->SMHC_STATUS & EMMC_STATUS_FIFO_EMPTY) && (words_read < total_words))
        {
            dst[words_read++] = regs->SMHC_FIFO;
        }
    }

    /* Wait for data transfer completion (and hardware auto-CMD12 if multi-block) */
    const uint32_t done_bit = (count > 1U) ? EMMC_INT_AUTO_CMD_DONE : EMMC_INT_DATA_OVER;
    const uint32_t data_mask = done_bit | EMMC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, done_bit, 500);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }
    return true;
}

/* Write contiguous 512-byte sectors to eMMC from 32-bit aligned buffer via CPU FIFO */
bool emmc_write_blocks(const emmc_t * const emmc, const uint32_t sector,
        const uint32_t count, const void * const buf)
{
    if ((emmc == NULL) || (emmc->instance == NULL) || (buf == NULL))
    {
        TP();
        return false;
    }
    if (count == 0)
    {
        return true;
    }

    SMHC_TypeDef * const regs = emmc->instance;
    const uint32_t * const src = (const uint32_t *)buf;
    const uint32_t total_words = (count * 512U) / 4U;
    const uint32_t addr = emmc->is_sector_mode ? sector : (sector * 512U);

    /* Ensure eMMC has returned to TRAN state before starting transfer */
    if (!emmc_wait_tran(emmc, 1000U))
    {
        TP();
        return false;
    }

    /* Flush FIFO pointers before initiating transfer */
    regs->SMHC_CTRL |= EMMC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, EMMC_FIFO_RST, 0 * EMMC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 512;
    regs->SMHC_BYTCNT = count * 512U;

    const uint32_t cmd = (count == 1U) ? MMC_CMD24_WRITE_SINGLE_BLOCK : MMC_CMD25_WRITE_MULTI_BLOCK;
    const uint32_t flags = EMMC_RESP_EXPIRE | EMMC_CHK_RESP_CRC |
                           EMMC_DATA_EXPIRE | EMMC_WRITE | ((count > 1U) ? EMMC_AUTO_STOP : 0U);

    uint32_t resp;
    if (!emmc_send_cmd(emmc, cmd, addr, flags, &resp))
    {
        TP();
        return false;
    }

    /* Feed TX FIFO until all payload words are queued */
    uint32_t words_written = 0;
    while (words_written < total_words)
    {
        if (local_wait32mask(&regs->SMHC_STATUS, EMMC_STATUS_FIFO_FULL, 0 * EMMC_STATUS_FIFO_FULL, 500) != 0)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & EMMC_INT_ERR_MASK)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        while (!(regs->SMHC_STATUS & EMMC_STATUS_FIFO_FULL) && (words_written < total_words))
        {
            regs->SMHC_FIFO = src[words_written++];
        }
    }

    /* Wait for bus transfer completion and CRC status token */
    const uint32_t done_bit = (count > 1U) ? EMMC_INT_AUTO_CMD_DONE : EMMC_INT_DATA_OVER;
    const uint32_t data_mask = done_bit | EMMC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, done_bit, 1000);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }

    /* Poll CMD13 until eMMC internal flash programming finishes and state returns to TRAN */
    return emmc_wait_tran(emmc, 1000U);
}
#endif
#endif
