#include "hardware.h"
#include "formats.h"
#include "clocks.h"
#include "smhc_sd.h"

/* Update SMHC internal clock divider and apply new bus frequency */
static bool smhc_set_clock(const sdhci_t *const sdhci, const uint32_t target_hz)
{
	SMHC_TypeDef *const regs = sdhci->instance;
	uint32_t div = 0;

	if (target_hz < sdhci->mod_clk_hz)
	{
		div = (sdhci->mod_clk_hz + (2 * target_hz) - 1) / (2 * target_hz);
		if (div > 255)
		{
			div = 255;
		}
	}

	/* Disable card clock before updating divider */
	regs->SMHC_CLKDIV &= ~SDXC_CCLK_ENB;
	regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK | SDXC_WAIT_PRE_OVER;
	if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
	{
		return false;
	}

	/* Apply new divider and re-enable card clock with idle power-save gating */
	regs->SMHC_CLKDIV = (div & 0xFF) | SDXC_CCLK_ENB | SDXC_CCLK_CTRL;
	regs->SMHC_CMD = SDXC_START | SDXC_PRG_CLK | SDXC_WAIT_PRE_OVER;
	if (local_wait32mask(&regs->SMHC_CMD, SDXC_START, 0 * SDXC_START, 250) != 0)
	{
		return false;
	}

	regs->SMHC_RINTSTS = 0xFFFFFFFF;
	return true;
}

/* Issue a standard command and optionally capture response registers */
static bool smhc_send_cmd(const sdhci_t *const sdhci, const uint32_t cmd_idx,
		const uint32_t arg, const uint32_t flags, uint32_t *const resp)
{
	SMHC_TypeDef *const regs = sdhci->instance;

	regs->SMHC_RINTSTS = 0xFFFFFFFF;
	regs->SMHC_CMDARG = arg;
	regs->SMHC_CMD = (cmd_idx & 0x3F) | flags | SDXC_START | SDXC_WAIT_PRE_OVER;

	/* Wait for command completion or any protocol/hardware error */
	const uint32_t wait_mask = SDXC_INT_CMD_DONE | SDXC_INT_ERR_MASK;
	if (local_wait32mask(&regs->SMHC_RINTSTS, wait_mask, SDXC_INT_CMD_DONE, 250)
			!= 0)
	{
		regs->SMHC_RINTSTS = 0xFFFFFFFF;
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
static bool smhc_send_acmd(const sdhci_t *const sdhci, const uint32_t acmd_idx,
		const uint32_t arg, const uint32_t flags, uint32_t *const resp)
{
	uint32_t r1;
	if (!smhc_send_cmd(sdhci, SD_CMD55_APP_CMD, sdhci->rca << 16,
	SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, &r1))
	{
		return false;
	}
	return smhc_send_cmd(sdhci, acmd_idx, arg, flags, resp);
}

/* Initialize SMHC host controller and execute SD card identification sequence */
bool sd_init(sdhci_t *const sdhci, SMHC_TypeDef *const instance,
		const uint32_t mod_clk_hz)
{
	sdhci->instance = instance;
	sdhci->rca = 0;
	sdhci->is_sdhc = false;
	sdhci->mod_clk_hz = mod_clk_hz;

	/* Reset host controller, FIFO, and DMA state machines */
	const uint32_t rst_mask = SDXC_SOFT_RST | SDXC_FIFO_RST | SDXC_DMA_RST;
	instance->SMHC_CTRL = rst_mask;
	if (local_wait32mask(&instance->SMHC_CTRL, rst_mask, 0 * rst_mask, 250)
			!= 0)
	{
		return false;
	}

	/* Configure AHB FIFO access (CPU PIO mode), max timeouts, and 1-bit initial bus width */
	instance->SMHC_CTRL = SDXC_FIFO_AC_MOD;
	instance->SMHC_TMOUT = 0xFFFFFFFF;
	instance->SMHC_CTYPE = 0;
	instance->SMHC_BLKSIZ = 512;
	instance->SMHC_RINTSTS = 0xFFFFFFFF;
	instance->SMHC_INTMASK = 0;

	/* Enable SD New Timing Mode (applicable to SMHC0/SMHC1) */
	instance->SMHC_NTSR |= (1U << 31);

	/* Set identification clock frequency to 400 kHz */
	if (!smhc_set_clock(sdhci, 400000))
	{
		return false;
	}
	local_delay_ms(2);

	/* CMD0: Reset card to Idle state with 80 initialization clock cycles */
	if (!smhc_send_cmd(sdhci, SD_CMD0_GO_IDLE_STATE, 0, SDXC_SEND_INIT_SEQ,
			NULL))
	{
		return false;
	}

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
		if (!smhc_send_acmd(sdhci, SD_ACMD41_SD_SEND_OP_COND, ocr_arg,
				SDXC_RESP_EXPIRE, resp))
		{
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
		return false;
	}

	/* CMD2: Read Card Identification (CID) register */
	if (!smhc_send_cmd(sdhci, SD_CMD2_ALL_SEND_CID, 0,
	SDXC_RESP_EXPIRE | SDXC_LONG_RESPONSE | SDXC_CHK_RESP_CRC, resp))
	{
		return false;
	}

	/* CMD3: Request Relative Card Address (RCA) */
	if (!smhc_send_cmd(sdhci, SD_CMD3_SEND_REL_ADDR, 0,
	SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
	{
		return false;
	}
	sdhci->rca = (resp[0] >> 16) & 0xFFFF;

	/* CMD7: Select card and transition to Transfer State */
	if (!smhc_send_cmd(sdhci, SD_CMD7_SEL_DESEL_CARD, sdhci->rca << 16,
	SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
	{
		return false;
	}

	/* ACMD6: Switch card and host controller to 4-bit data bus mode */
	if (!smhc_send_acmd(sdhci, SD_ACMD6_SET_BUS_WIDTH, 2,
	SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
	{
		return false;
	}
	instance->SMHC_CTYPE = 1;

	/* CMD16: Enforce 512-byte block length for Standard Capacity (SDSC) cards */
	if (!sdhci->is_sdhc)
	{
		if (!smhc_send_cmd(sdhci, SD_CMD16_SET_BLOCKLEN, 512,
		SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC, resp))
		{
			return false;
		}
	}

	/* Switch bus clock to 25 MHz Default Speed data transfer rate */
	return smhc_set_clock(sdhci, 25000000);
}

/* Read contiguous 512-byte sectors into 32-bit aligned buffer via CPU FIFO */
bool sd_read_blocks(const sdhci_t *const sdhci, const uint32_t sector,
		const uint32_t count, void *const buf)
{
	if (count == 0)
	{
		return true;
	}

	SMHC_TypeDef *const regs = sdhci->instance;
	uint32_t *const dst = (uint32_t*) buf;
	const uint32_t total_words = (count * 512) / 4;
	const uint32_t addr = sdhci->is_sdhc ? sector : (sector * 512);

	/* Flush FIFO pointers before initiating transfer */
	regs->SMHC_CTRL |= SDXC_FIFO_RST;
	if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0 * SDXC_FIFO_RST,
			250) != 0)
	{
		return false;
	}

	regs->SMHC_BLKSIZ = 512;
	regs->SMHC_BYTCNT = count * 512;

	const uint32_t cmd =
			(count == 1) ?
					SD_CMD17_READ_SINGLE_BLOCK : SD_CMD18_READ_MULTI_BLOCK;
	const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC
			| SDXC_DATA_EXPIRE | ((count > 1) ? SDXC_AUTO_STOP : 0);

	uint32_t resp;
	if (!smhc_send_cmd(sdhci, cmd, addr, flags, &resp))
	{
		return false;
	}

	/* Drain RX FIFO as words arrive from the card */
	uint32_t words_read = 0;
	while (words_read < total_words)
	{
		if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_FIFO_EMPTY,
				0 * SDXC_STATUS_FIFO_EMPTY, 500) != 0)
		{
			regs->SMHC_RINTSTS = 0xFFFFFFFF;
			return false;
		}

		if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
		{
			regs->SMHC_RINTSTS = 0xFFFFFFFF;
			return false;
		}

		while (!(regs->SMHC_STATUS & SDXC_STATUS_FIFO_EMPTY)
				&& (words_read < total_words))
		{
			dst[words_read++] = regs->SMHC_FIFO;
		}
	}

	/* Wait for data transfer completion (and hardware auto-CMD12 if multi-block) */
	const uint32_t data_mask = SDXC_INT_DATA_OVER | SDXC_INT_ERR_MASK;
	const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask,
			SDXC_INT_DATA_OVER, 500);
	regs->SMHC_RINTSTS = 0xFFFFFFFF;

	return (res == 0);
}

/* Write contiguous 512-byte sectors from 32-bit aligned buffer via CPU FIFO */
bool sd_write_blocks(const sdhci_t *const sdhci, const uint32_t sector,
		const uint32_t count, const void *const buf)
{
	if (count == 0)
	{
		return true;
	}

	SMHC_TypeDef *const regs = sdhci->instance;
	const uint32_t *const src = (const uint32_t*) buf;
	const uint32_t total_words = (count * 512) / 4;
	const uint32_t addr = sdhci->is_sdhc ? sector : (sector * 512);

	/* Ensure card is not holding DAT0 low (busy) from a previous operation */
	if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_CARD_BUSY,
			0 * SDXC_STATUS_CARD_BUSY, 500) != 0)
	{
		return false;
	}

	/* Flush FIFO pointers before initiating transfer */
	regs->SMHC_CTRL |= SDXC_FIFO_RST;
	if (local_wait32mask(&regs->SMHC_CTRL, SDXC_FIFO_RST, 0 * SDXC_FIFO_RST,
			250) != 0)
	{
		return false;
	}

	regs->SMHC_BLKSIZ = 512;
	regs->SMHC_BYTCNT = count * 512;

	const uint32_t cmd =
			(count == 1) ?
					SD_CMD24_WRITE_SINGLE_BLOCK : SD_CMD25_WRITE_MULTI_BLOCK;
	const uint32_t flags = SDXC_RESP_EXPIRE | SDXC_CHK_RESP_CRC
			| SDXC_DATA_EXPIRE | SDXC_WRITE
			| ((count > 1) ? SDXC_AUTO_STOP : 0);

	uint32_t resp;
	if (!smhc_send_cmd(sdhci, cmd, addr, flags, &resp))
	{
		return false;
	}

	/* Feed TX FIFO until all payload words are queued */
	uint32_t words_written = 0;
	while (words_written < total_words)
	{
		if (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_FIFO_FULL,
				0 * SDXC_STATUS_FIFO_FULL, 500) != 0)
		{
			regs->SMHC_RINTSTS = 0xFFFFFFFF;
			return false;
		}
		if (regs->SMHC_RINTSTS & SDXC_INT_ERR_MASK)
		{
			regs->SMHC_RINTSTS = 0xFFFFFFFF;
			return false;
		}
		while (!(regs->SMHC_STATUS & SDXC_STATUS_FIFO_FULL)
				&& (words_written < total_words))
		{
			regs->SMHC_FIFO = src[words_written++];
		}
	}
	/* Wait for bus transfer completion and CRC status token */
	const uint32_t data_mask = SDXC_INT_DATA_OVER | SDXC_INT_ERR_MASK;
	const int res = local_wait32mask(&regs->SMHC_RINTSTS, data_mask,
			SDXC_INT_DATA_OVER, 1000);
	regs->SMHC_RINTSTS = 0xFFFFFFFF;
	if (res != 0)
	{
		return false;
	}
	/* Wait for card internal flash programming cycle to finish (DAT0 released) */
	return (local_wait32mask(&regs->SMHC_STATUS, SDXC_STATUS_CARD_BUSY,
			0 * SDXC_STATUS_CARD_BUSY, 1000) == 0);
}
