#include "hardware.h"
#if CPUSTYLE_ALLWINNER
#include "formats.h"
#include "clocks.h"
#include "smhc_sd.h"

/* CSD TRAN_SPEED lookup tables per SD Physical Layer Specification */
static const uint32_t sd_tran_speed_unit[8] = {
    10000U, 100000U, 1000000U, 10000000U, 0U, 0U, 0U, 0U
};

static const uint32_t sd_tran_speed_mantissa[16] = {
    0U, 10U, 12U, 13U, 15U, 20U, 25U, 30U,
    35U, 40U, 45U, 50U, 55U, 60U, 70U, 80U
};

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
}

/* Update SMHC internal clock divider and apply new bus frequency */
static bool smhc_set_clock(sdhci_t * const sdhci, const uint32_t target_hz)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    /* T507 SMHC0/SMHC1 New Timing Mode divides input clock by 2 internally -> total factor is 4 * div */
    const uint32_t pre_div = (regs->SMHC_NTSR & (1U << 31)) ? 4U : 2U;
    uint32_t div = (sdhci->mod_clk_hz + (pre_div * target_hz) - 1U) / (pre_div * target_hz);
    if (div == 0)
    {
        div = 1;
    }
    else if (div > 255)
    {
        div = 255;
    }

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    /* Disable card clock and program new divider */
    regs->SMHC_CLKDIV = (div & 0xFF);
    regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK | SDXC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    /* Enable continuous card clock (keep CCLK_CTRL off so card finishes flash programming) */
    regs->SMHC_CLKDIV = (div & 0xFF) | SDXC_CCLK_ENB;
    regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK | SDXC_WAIT_PRE_OVER;
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    sdhci->bus_clk_hz = sdhci->mod_clk_hz / (pre_div * div);
    return true;
}
/* Issue a standard command and optionally capture response registers */
static bool smhc_send_cmd(const sdhci_t * const sdhci, const uint32_t cmd_idx,
        const uint64_t arg, const uint32_t flags, uint32_t * const resp)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    regs->SMHC_CMDARG = arg;

    const uint32_t extra_flags = (flags & SDXC_DATA_EXPIRE) ? SDXC_WAIT_PRE_OVER : 0U;
    regs->SMHC_CMD = (cmd_idx & 0x3F) | flags | extra_flags | SDXC_START;

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
        TP();
        return false;
    }

    const uint32_t wait_mask = SDXC_INT_CMD_DONE | SDXC_INT_ERR_MASK;
    if (local_wait32mask(&regs->SMHC_RINTSTS, wait_mask, SDXC_INT_CMD_DONE, 250) != 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
        TP();
        return false;
    }

    if (resp)
    {
        resp[0] = regs->SMHC_RESP0;
        if (flags & SDXC_LONG_RESPONSE)
        {
            resp[1] = regs->SMHC_RESP1;
            resp[2] = regs->SMHC_RESP2;
            resp[3] = regs->SMHC_RESP3;
        }
    }

    if (!(flags & SDXC_DATA_EXPIRE))
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
    }
    return true;
}

/* Issue an Application-Specific Command (CMD55 prefix followed by ACMDx) */
static bool smhc_send_acmd(const sdhci_t * const sdhci, const uint32_t acmd_idx,
        const uint32_t arg, const uint32_t flags, uint32_t * const resp)
{
    uint32_t r1;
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
        uint32_t r1;
        if (smhc_send_cmd(sdhci, SD_CMD13_SEND_STATUS, sdhci->rca << 16,
                          SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, &r1))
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


/* Execute CMD6 (SWITCH_FUNC) and read 64-byte switch status block via CPU FIFO */
static bool sd_cmd6_switch_func(const sdhci_t * const sdhci, const uint32_t mode,
        const uint32_t group1_func, uint8_t * const status_64b)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    /* Flush FIFO pointers before initiating 64-byte data transfer */
    regs->SMHC_CTRL |= SDXC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0 * SDXC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 64;
    regs->SMHC_BYTCNT = 64;

    /*
     * CMD6 argument format:
     * [31]    Mode: 0 = Check function, 1 = Switch function
     * [30:24] Reserved (0)
     * [23:4]  Groups 6..2: 0xFFFFF = no change / default
     * [3:0]   Group 1 (Access Mode): 0 = Default (25 MHz), 1 = High Speed (50 MHz)
     */
    const uint32_t arg = ((mode & 0x01U) << 31) | 0x00FFFFF0U | (group1_func & 0x0FU);
    const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC | SDXC_DATA_EXPIRE;

    uint32_t resp;
    if (!smhc_send_cmd(sdhci, SD_CMD6_SWITCH_FUNC, arg, flags, &resp))
    {
        TP();
        return false;
    }

    /* Read 16 words (64 bytes) from RX FIFO */
    uint32_t * const dst = (uint32_t *)status_64b;
    uint32_t words_read = 0;
    while (words_read < 16U)
    {
        if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_FIFO_EMPTY, 0 * SDXC_STATUS_FIFO_EMPTY, 250) != 0)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        while (!(regs->SMHC_STATUS & SDXC_STATUS_FIFO_EMPTY) && (words_read < 16U))
        {
            dst[words_read++] = regs->SMHC_FIFO;
        }
    }

    const uint32_t data_mask = SDXC_INT_DATA_OVER | SDXC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, SDXC_INT_DATA_OVER, 250);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }

    return true;
}

/* Query and switch SD card to High Speed mode (50 MHz) before bus clock ramp-up */
static bool sd_try_enable_high_speed(const sdhci_t * const sdhci)
{
    uint32_t status_words[16];
    uint8_t * const status = (uint8_t *)status_words;

    /* Step 1: Check if card supports Function Group 1 = 1 (High Speed) */
    if (!sd_cmd6_switch_func(sdhci, 0U, 1U, status))
    {
        return false;
    }

    /* Bits [415:400] (bytes 12..13) hold supported Group 1 functions bitmask; bit 1 = High Speed */
    const uint16_t group1_support = ((uint16_t)status[12] << 8) | (uint16_t)status[13];
    if ((group1_support & (1U << 1)) == 0U)
    {
        return false;
    }

    /* Step 2: Switch Function Group 1 to 1 (High Speed) */
    if (!sd_cmd6_switch_func(sdhci, 1U, 1U, status))
    {
        TP();
        return false;
    }

    /* Bits [379:376] (lower nibble of byte 16) report active Group 1 function */
    if ((status[16] & 0x0FU) != 1U)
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

    /* Reset host controller, FIFO, and DMA state machines */
    const uint32_t rst_mask = SDXC_SOFT_RST | SDXC_FIFO_RST | SDXC_DMA_RST;
    instance->SMHC_CTRL = rst_mask;
    if (local_wait32mask(&instance->SMHC_CTRL, rst_mask, 0 * rst_mask, 250) != 0)
    {
        sdhci->instance = NULL;
        TP();
        return false;
    }

    /* Configure AHB FIFO access (CPU PIO mode), max timeouts, and 1-bit initial bus width */
    instance->SMHC_CTRL = SDXC_FIFO_AC_MOD;
    instance->SMHC_TMOUT = 0xFFFFFFFF;
    instance->SMHC_CTYPE = 0;
    instance->SMHC_BLKSIZ = 512;
    instance->SMHC_RINTSTS = 0xFFFFFFFF;
    instance->SMHC_INTMASK = 0;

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
    const uint32_t ocr_arg = 0x00FF8000U | (is_v2 ? (1U << 30) : 0U);
    bool card_ready = false;
    for (uint32_t i = 0; i < 100U; i++)
    {
        if (!smhc_send_acmd(sdhci, SD_ACMD41_SD_SEND_OP_COND, ocr_arg, SDXC_RESP_EXPIRE, resp))
        {
            sdhci->instance = NULL;
            TP();
            return false;
        }
        if (resp[0] & (1U << 31))
        {
            sdhci->is_sdhc = (resp[0] & (1U << 30)) != 0;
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
    instance->SMHC_CTYPE = 1;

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
    if ((target_clk == 0U) || (target_clk > 25000000U))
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


/* Read contiguous 512-byte sectors into 32-bit aligned buffer via CPU FIFO */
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

    SMHC_TypeDef * const regs = sdhci->instance;
    uint32_t * const dst = (uint32_t *)buf;
    const uint32_t total_words = (count * 512U) / 4U;
    const uint64_t addr = sdhci->is_sdhc ? sector : (sector * UINT64_C(512));

    /* Flush FIFO pointers before initiating transfer */
    regs->SMHC_CTRL |= SDXC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0 * SDXC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 512;
    regs->SMHC_BYTCNT = count * 512U;

    const uint32_t cmd = (count == 1U) ? SD_CMD17_READ_SINGLE_BLOCK : SD_CMD18_READ_MULTI_BLOCK;
    const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC |
                           SDXC_DATA_EXPIRE | ((count > 1U) ? SDXC_AUTO_STOP : 0U);

    uint32_t resp;
    if (!smhc_send_cmd(sdhci, cmd, addr, flags, &resp))
    {
        TP();
        return false;
    }

    /* Drain RX FIFO as words arrive from the card */
    uint32_t words_read = 0;
    while (words_read < total_words)
    {
        if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_FIFO_EMPTY, 0 * SDXC_STATUS_FIFO_EMPTY, 500) != 0)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        while (!(regs->SMHC_STATUS & SDXC_STATUS_FIFO_EMPTY) && (words_read < total_words))
        {
            dst[words_read++] = regs->SMHC_FIFO;
        }
    }

    /* Wait for data transfer completion (and hardware auto-CMD12 if multi-block) */
    const uint32_t done_bit = (count > 1U) ? SDXC_INT_AUTO_CMD_DONE : SDXC_INT_DATA_OVER;
    const uint32_t data_mask = done_bit | SDXC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, done_bit, 500);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }
    return true;
}


/* Write contiguous 512-byte sectors from 32-bit aligned buffer via CPU FIFO */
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

    SMHC_TypeDef * const regs = sdhci->instance;
    const uint32_t * const src = (const uint32_t *)buf;
    const uint32_t total_words = (count * 512U) / 4U;
    const uint64_t addr = sdhci->is_sdhc ? sector : (sector * UINT64_C(512));

    /* Ensure card has returned to TRAN state before starting transfer */
    if (!sd_wait_card_tran(sdhci, 1000))
    {
        TP();
        return false;
    }

    /* Flush FIFO pointers before initiating transfer */
    regs->SMHC_CTRL |= SDXC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0 * SDXC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 512;
    regs->SMHC_BYTCNT = count * 512U;

    const uint32_t cmd = (count == 1U) ? SD_CMD24_WRITE_SINGLE_BLOCK : SD_CMD25_WRITE_MULTI_BLOCK;
    const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC |
                           SDXC_DATA_EXPIRE | SDXC_WRITE | ((count > 1U) ? SDXC_AUTO_STOP : 0U);

    uint32_t resp;
    if (!smhc_send_cmd(sdhci, cmd, addr, flags, &resp))
    {
        TP();
        return false;
    }

    /* Feed TX FIFO until all payload words are queued */
    uint32_t words_written = 0;
    while (words_written < total_words)
    {
        if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_FIFO_FULL, 0 * SDXC_STATUS_FIFO_FULL, 500) != 0)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
        {
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        while (!(regs->SMHC_STATUS & SDXC_STATUS_FIFO_FULL) && (words_written < total_words))
        {
            regs->SMHC_FIFO = src[words_written++];
        }
    }

    /* Wait for bus transfer completion and CRC status token */
    const uint32_t done_bit = (count > 1U) ? SDXC_INT_AUTO_CMD_DONE : SDXC_INT_DATA_OVER;
    const uint32_t data_mask = done_bit | SDXC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, done_bit, 1000);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }

    /* Poll CMD13 until card internal flash programming finishes and state returns to TRAN */
    return sd_wait_card_tran(sdhci, 1000);
}
#endif
