#include "hardware.h"
#include "formats.h"
#include "clocks.h"
#include "smhc_sd.h"

/* Calibrate SMHC0 sample delay chain and configure drive phase for T507 (200 MHz module clock) */
static void smhc_calibrate_delay(SMHC_TypeDef * const regs)
{
    /*
     * Configure drive phase delay (SMHC_DRV_DL):
     * Bit 16: CMD_DRV_PH_SEL (1 = 180 deg phase shift)
     * Bit 17: DAT_DRV_PH_SEL (1 = 180 deg phase shift)
     */
    regs->SMHC_DRV_DL = (1U << 16) | (1U << 17);

    /* Sample delay chain calibration sequence per Allwinner T507 User Manual */
    regs->SMHC_SAMP_DL = 0x000000A0;
    regs->SMHC_SAMP_DL = 0x00000000;
    regs->SMHC_SAMP_DL |= (1U << 15); /* Start calibration */

    if (local_wait32mask(&regs->SMHC_SAMP_DL, (1U << 14), (1U << 14), 250) != 0)
    {
        TP();
        /* Fallback safe mid-range delay value */
        regs->SMHC_SAMP_DL = (1U << 7) | 0x20;
    }
    else
    {
        const uint32_t cal_val = (regs->SMHC_SAMP_DL >> 8) & 0x3F;
        regs->SMHC_SAMP_DL = (1U << 7) | cal_val; /* Bit 7: Sample Delay Software Enable */
    }
}

/* Update SMHC internal clock divider and apply new bus frequency */
static bool smhc_set_clock(const sdhci_t * const sdhci, const uint32_t target_hz)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    /*
     * Allwinner T507 SMHC0/SMHC1 always divides CCU module clock by 2 internally
     * before the 2*N divider in SMHC_CLKDIV -> total division is 4 * div.
     * For 200 MHz input:
     *   target = 400 kHz -> div = 125 -> 200 MHz / (4 * 125) = 400 kHz
     *   target = 25 MHz  -> div = 2   -> 200 MHz / (4 * 2)   = 25 MHz
     */
    uint32_t div = (sdhci->mod_clk_hz + (4U * target_hz) - 1U) / (4U * target_hz);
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

    /* Disable card clock before updating divider */
    regs->SMHC_CLKDIV &= ~SDXC_CCLK_ENB;
    regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK;
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    /* Apply new divider and re-enable card clock with idle power-save gating */
    regs->SMHC_CLKDIV = (div & 0xFF) | SDXC_CCLK_ENB | SDXC_CCLK_CTRL;
    regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK;
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    return true;
}
/* Issue a standard command and optionally capture response registers */
static bool smhc_send_cmd(const sdhci_t * const sdhci, const uint32_t cmd_idx,
        const uint32_t arg, const uint32_t flags, uint32_t * const resp)
{
    SMHC_TypeDef * const regs = sdhci->instance;

    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    regs->SMHC_CMDARG = arg;

    /* Set SDXC_WAIT_PRE_OVER only when a data transfer phase is attached */
    const uint32_t extra_flags = (flags & SDXC_DATA_EXPIRE) ? SDXC_WAIT_PRE_OVER : 0U;
    regs->SMHC_CMD = (cmd_idx & 0x3F) | flags | extra_flags | SDXC_START;

    /* Wait for command acceptance (SDXC_START cleared) */
    if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
    {
        regs->SMHC_RINTSTS = 0xFFFFFFFF;
        TP();
        return false;
    }

    /* Wait for command completion or any protocol/hardware error */
    const uint32_t wait_mask = SDXC_INT_CMD_DONE | SDXC_INT_ERR_MASK;
    if (local_wait32mask(&regs->SMHC_RINTSTS, wait_mask, SDXC_INT_CMD_DONE, 250) != 0)
    {
        PRINTF("SMHC CMD%u err: RINTSTS=0x%08X STATUS=0x%08X\n",
               (unsigned)cmd_idx, (unsigned)regs->SMHC_RINTSTS, (unsigned)regs->SMHC_STATUS);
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

    /* Preserve status flags if data transfer phase follows */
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
            const uint32_t state = (r1 >> 9) & 0x0F;
            const bool ready_for_data = (r1 & (1U << 8)) != 0;
            if (ready_for_data && (state == 4U)) /* 4 = TRAN state */
            {
                return true;
            }
        }
        local_delay_ms(1);
    }
    TP();
    return false;
}

/* Initialize SMHC host controller and execute SD card identification sequence */
bool sd_init(sdhci_t * const sdhci, SMHC_TypeDef * const instance, const uint32_t mod_clk_hz)
{
    sdhci->instance = instance;
    sdhci->rca = 0;
    sdhci->is_sdhc = false;
    sdhci->mod_clk_hz = mod_clk_hz;
    sdhci->capacity_bytes = 0;

    /* Reset host controller, FIFO, and DMA state machines */
    const uint32_t rst_mask = SDXC_SOFT_RST | SDXC_FIFO_RST | SDXC_DMA_RST;
    instance->SMHC_CTRL = rst_mask;
    if (local_wait32mask(&instance->SMHC_CTRL, rst_mask, 0 * rst_mask, 250) != 0)
    {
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
    instance->SMHC_FIFOTH = 0x300F00F0;

    /* Keep SMHC_NTSR at 0 on T507 SMHC0 (bit 31 must be 0) */
    instance->SMHC_NTSR = 0;

    /* Calibrate delay chains on 200 MHz module clock */
    smhc_calibrate_delay(instance);

    /* Set identification clock frequency to 400 kHz */
    if (!smhc_set_clock(sdhci, 400000))
    {
        TP();
        return false;
    }
    local_delay_ms(5);

    /* CMD0: Reset card to Idle state with 80 initialization clock cycles */
    if (!smhc_send_cmd(sdhci, SD_CMD0_GO_IDLE_STATE, 0, SDXC_SEND_INIT_SEQ, NULL))
    {
        TP();
        return false;
    }
    local_delay_ms(2);

    /* CMD8: Verify SD Physical Layer v2.00+ compliance and 2.7-3.6V operating range */
    uint32_t resp[4];
    bool is_v2 = false;
    if (smhc_send_cmd(sdhci, SD_CMD8_SEND_IF_COND, 0x000001AA,
                      SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        if ((resp[0] & 0xFFF) == 0x1AA)
        {
            is_v2 = true;
        }
    }

    /* ACMD41: Poll OCR until card power-up sequence completes (up to 1000 ms per SD spec) */
    const uint32_t ocr_arg = 0x00FF8000 | (is_v2 ? (1U << 30) : 0);
    bool card_ready = false;
    for (uint32_t i = 0; i < 100; i++)
    {
        if (!smhc_send_acmd(sdhci, SD_ACMD41_SD_SEND_OP_COND, ocr_arg, SDXC_RESP_EXPIRE, resp))
        {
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
        TP();
        return false;
    }

    /* CMD2: Read Card Identification (CID) register */
    if (!smhc_send_cmd(sdhci, SD_CMD2_ALL_SEND_CID, 0,
                       SDXC_RESP_EXPIRE | SDXC_LONG_RESPONSE | SDXC_CHK_RESP_CRC, resp))
    {
        TP();
        return false;
    }

    /* CMD3: Request Relative Card Address (RCA) */
    if (!smhc_send_cmd(sdhci, SD_CMD3_SEND_REL_ADDR, 0,
                       SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        TP();
        return false;
    }
    sdhci->rca = (resp[0] >> 16) & 0xFFFF;

    /* CMD9: Read Card-Specific Data (CSD) to calculate capacity */
    if (!smhc_send_cmd(sdhci, SD_CMD9_SEND_CSD, sdhci->rca << 16,
                       SDXC_RESP_EXPIRE | SDXC_LONG_RESPONSE | SDXC_CHK_RESP_CRC, resp))
    {
        TP();
        return false;
    }
    if (sdhci->is_sdhc)
    {
        const uint32_t csize = ((resp[1] & 0x3F) << 16) | ((resp[2] >> 16) & 0xFFFF);
        sdhci->capacity_bytes = (uint64_t)(csize + 1) * 512ULL * 1024ULL;
    }
    else
    {
        const uint32_t read_bl_len = (resp[1] >> 16) & 0x0F;
        const uint32_t csize = ((resp[1] & 0x3FF) << 2) | ((resp[2] >> 30) & 0x03);
        const uint32_t cmult = (resp[2] >> 15) & 0x07;
        sdhci->capacity_bytes = (uint64_t)(csize + 1) << (cmult + 2 + read_bl_len);
    }

    /* CMD7: Select card and transition to Transfer State */
    if (!smhc_send_cmd(sdhci, SD_CMD7_SEL_DESEL_CARD, sdhci->rca << 16,
                       SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        TP();
        return false;
    }

    /* ACMD6: Switch card and host controller to 4-bit data bus mode */
    if (!smhc_send_acmd(sdhci, SD_ACMD6_SET_BUS_WIDTH, 2,
                        SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
    {
        TP();
        return false;
    }
    instance->SMHC_CTYPE = 1;

    /* CMD16: Enforce 512-byte block length for Standard Capacity (SDSC) cards */
    if (!sdhci->is_sdhc)
    {
        if (!smhc_send_cmd(sdhci, SD_CMD16_SET_BLOCKLEN, 512,
                           SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
        {
            TP();
            return false;
        }
    }

    /* Switch bus clock to 25 MHz Default Speed data transfer rate */
    if (!smhc_set_clock(sdhci, 25000000))
    {
        TP();
        return false;
    }

    /* Re-calibrate sample delay chain for 25 MHz bus operation */
    smhc_calibrate_delay(instance);
    return true;
}
/* Read contiguous 512-byte sectors into 32-bit aligned buffer via CPU FIFO */
bool sd_read_blocks(const sdhci_t * const sdhci, const uint32_t sector,
        const uint32_t count, void * const buf)
{
    if (count == 0)
    {
        return true;
    }

    SMHC_TypeDef * const regs = sdhci->instance;
    uint32_t * const dst = (uint32_t *)buf;
    const uint32_t total_words = (count * 512) / 4;
    const uint32_t addr = sdhci->is_sdhc ? sector : (sector * 512);

    /* Flush FIFO pointers before initiating transfer */
    regs->SMHC_CTRL |= SDXC_FIFO_RST;
    if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0 * SDXC_FIFO_RST, 250) != 0)
    {
        TP();
        return false;
    }

    regs->SMHC_BLKSIZ = 512;
    regs->SMHC_BYTCNT = count * 512;

    const uint32_t cmd = (count == 1) ? SD_CMD17_READ_SINGLE_BLOCK : SD_CMD18_READ_MULTI_BLOCK;
    const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC |
                           SDXC_DATA_EXPIRE | ((count > 1) ? SDXC_AUTO_STOP : 0);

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
            PRINTF("SMHC read FIFO timeout: RINTSTS=0x%08X words=%u/%u\n",
                   (unsigned)regs->SMHC_RINTSTS, (unsigned)words_read, (unsigned)total_words);
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
        {
            PRINTF("SMHC read error: RINTSTS=0x%08X\n", (unsigned)regs->SMHC_RINTSTS);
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
    const uint32_t done_bit = (count > 1) ? SDXC_INT_AUTO_CMD_DONE : SDXC_INT_DATA_OVER;
    const uint32_t data_mask = done_bit | SDXC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, done_bit, 500);
    if (res != 0)
    {
        PRINTF("SMHC read done timeout: RINTSTS=0x%08X\n", (unsigned)regs->SMHC_RINTSTS);
        TP();
    }
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    return (res == 0);
}

/* Write contiguous 512-byte sectors from 32-bit aligned buffer via CPU FIFO */
bool sd_write_blocks(const sdhci_t * const sdhci, const uint32_t sector,
        const uint32_t count, const void * const buf)
{
    if (count == 0)
    {
        return true;
    }

    SMHC_TypeDef * const regs = sdhci->instance;
    const uint32_t * const src = (const uint32_t *)buf;
    const uint32_t total_words = (count * 512) / 4;
    const uint32_t addr = sdhci->is_sdhc ? sector : (sector * 512);

    /* Ensure card is not holding DAT0 low (busy) from a previous operation */
    if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_CARD_BUSY, 0 * SDXC_STATUS_CARD_BUSY, 500) != 0)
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
    regs->SMHC_BYTCNT = count * 512;

    const uint32_t cmd = (count == 1) ? SD_CMD24_WRITE_SINGLE_BLOCK : SD_CMD25_WRITE_MULTI_BLOCK;
    const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC |
                           SDXC_DATA_EXPIRE | SDXC_WRITE | ((count > 1) ? SDXC_AUTO_STOP : 0);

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
            PRINTF("SMHC write FIFO timeout: RINTSTS=0x%08X words=%u/%u\n",
                   (unsigned)regs->SMHC_RINTSTS, (unsigned)words_written, (unsigned)total_words);
            regs->SMHC_RINTSTS = 0xFFFFFFFF;
            TP();
            return false;
        }

        if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
        {
            PRINTF("SMHC write error: RINTSTS=0x%08X\n", (unsigned)regs->SMHC_RINTSTS);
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
    const uint32_t done_bit = (count > 1) ? SDXC_INT_AUTO_CMD_DONE : SDXC_INT_DATA_OVER;
    const uint32_t data_mask = done_bit | SDXC_INT_ERR_MASK;
    const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask, done_bit, 1000);
    regs->SMHC_RINTSTS = 0xFFFFFFFF;
    if (res != 0)
    {
        TP();
        return false;
    }

    /* Wait for card internal flash programming cycle to finish (DAT0 released) */
    if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_CARD_BUSY, 0 * SDXC_STATUS_CARD_BUSY, 1000) != 0)
    {
        TP();
        return false;
    }

    /* Verify card returned to TRAN state via CMD13 */
    return sd_wait_card_tran(sdhci, 1000);
}
