/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"	// for debug prints

#include "board.h"
#include "gpio.h"
#include "clocks.h"

#if CPUSTYLE_XC7Z

static void xc7z_arm_pll_initialize(void)
{
	const uint_fast32_t arm_pll_mul = ARM_PLL_MUL;
	const uint_fast32_t arm_pll_div = ARM_PLL_DIV;

	SCLR->SLCR_UNLOCK = 0x0000DF0DU;
	SCLR->ARM_PLL_CFG = (SCLR->ARM_PLL_CFG & ~ (0x003FFFF0U)) | 0x000FA220U;
	(void) SCLR->ARM_PLL_CFG;
	SCLR->ARM_PLL_CTRL = (SCLR->ARM_PLL_CTRL & ~ (0x0007F000U)) | (arm_pll_mul << 12);
	(void) SCLR->ARM_PLL_CTRL;

	SCLR->ARM_PLL_CTRL |= 0x0010uL;
	(void) SCLR->ARM_PLL_CTRL;
	SCLR->ARM_PLL_CTRL |= 0x0001uL;
	(void) SCLR->ARM_PLL_CTRL;
	SCLR->ARM_PLL_CTRL &= ~ 0x0001uL;
	(void) SCLR->ARM_PLL_CTRL;

	while ((SCLR->PLL_STATUS & (UINT32_C(1) << 0)) == 0)
		;
	SCLR->ARM_PLL_CTRL &= ~ 0x0010uL;
	(void) SCLR->ARM_PLL_CTRL;

	SCLR->ARM_CLK_CTRL = (SCLR->ARM_CLK_CTRL & ~ (0x1F003F30U)) |
		(UINT32_C(1) << 28) |
		(UINT32_C(1) << 27) |
		(UINT32_C(1) << 26) |
		(UINT32_C(1) << 25) |
		(UINT32_C(1) << 24) |
		(arm_pll_div << 8) |
		(0x00uL << 4) |
		0;
	(void) SCLR->ARM_CLK_CTRL;
}

static void xc7z_ddr_pll_initialize(void)
{
	SCLR->SLCR_UNLOCK = 0x0000DF0DU;
	SCLR->DDR_PLL_CFG = (SCLR->DDR_PLL_CFG & ~ (0x003FFFF0U)) | 0x0012C220U;
	(void) SCLR->DDR_PLL_CFG;
	SCLR->DDR_PLL_CTRL = (SCLR->DDR_PLL_CTRL & ~ (0x0007F000U)) | ((uint_fast32_t) DDR_PLL_MUL << 12);
	(void) SCLR->DDR_PLL_CTRL;
	SCLR->DDR_PLL_CTRL |= 0x00000010U;
	(void) SCLR->DDR_PLL_CTRL;
	SCLR->DDR_PLL_CTRL |= 0x00000001U;
	(void) SCLR->DDR_PLL_CTRL;
	SCLR->DDR_PLL_CTRL &= ~ 0x00000001U;
	(void) SCLR->DDR_PLL_CTRL;

	while ((SCLR->PLL_STATUS & (UINT32_C(1) << 1)) == 0)
		;
	SCLR->DDR_PLL_CTRL &= ~ 0x00000010U;
	(void) SCLR->DDR_PLL_CTRL;
	SCLR->DDR_CLK_CTRL = (SCLR->DDR_CLK_CTRL & ~ (0xFFF00003U)) |
		((uint_fast32_t) DDR_2XCLK_DIVISOR << 26) |
		((uint_fast32_t) DDR_3XCLK_DIVISOR << 20) |
		(UINT32_C(1) << 1) |
		(UINT32_C(1) << 0) |
		0;
	(void) SCLR->DDR_PLL_CTRL;
}

static void xc7z_io_pll_initialize(void)
{
	SCLR->SLCR_UNLOCK = 0x0000DF0DU;
	SCLR->IO_PLL_CFG = (SCLR->IO_PLL_CFG & ~ (0x003FFFF0U)) | 0x000FA240uL;
	(void) SCLR->IO_PLL_CFG;
	SCLR->IO_PLL_CTRL = (SCLR->IO_PLL_CTRL & ~ (0x0007F000U)) | ((uint_fast32_t) IO_PLL_MUL << 12);
	(void) SCLR->IO_PLL_CTRL;
	SCLR->IO_PLL_CTRL |= 0x00000010U;
	(void) SCLR->IO_PLL_CTRL;
	SCLR->IO_PLL_CTRL |= 0x00000001U;
	(void) SCLR->IO_PLL_CTRL;
	SCLR->IO_PLL_CTRL &= ~ 0x00000001U;
	(void) SCLR->IO_PLL_CTRL;

	while ((SCLR->PLL_STATUS & (UINT32_C(1) << 2)) == 0)
		;
	SCLR->IO_PLL_CTRL &= ~ 0x00000010U;
	(void) SCLR->IO_PLL_CTRL;
}

static unsigned long xc7z_get_pllsreference_freq(void)
{
	return WITHCPUXOSC;
}

static uint_fast64_t xc7z_get_arm_pll_freq(void)
{
	const uint_fast32_t arm_pll_mul = (SCLR->ARM_PLL_CTRL >> 12) & 0x07FF;
	return (uint_fast64_t) xc7z_get_pllsreference_freq() * arm_pll_mul;
}

static uint_fast64_t xc7z_get_ddr_pll_freq(void)
{
	const uint_fast32_t ddr_pll_mul = (SCLR->DDR_PLL_CTRL >> 12) & 0x07FF;
	return (uint_fast64_t) xc7z_get_pllsreference_freq() * ddr_pll_mul;
}

uint_fast64_t xc7z_get_io_pll_freq(void)
{
	const uint_fast32_t io_pll_mul = (SCLR->IO_PLL_CTRL >> 12) & 0x07FF;
	return (uint_fast64_t) xc7z_get_pllsreference_freq() * io_pll_mul;
}

unsigned long xc7z_get_arm_freq(void)
{
	const uint_fast32_t divisor = (SCLR->ARM_CLK_CTRL >> 8) & 0x003F;
	return xc7z_get_arm_pll_freq() / divisor;
}

unsigned long xc7z_get_ddr_x2clk_freq(void)
{
	const uint_fast32_t divisor = (SCLR->DDR_CLK_CTRL >> 26) & 0x003F;
	return xc7z_get_ddr_pll_freq() / divisor;
}

unsigned long xc7z_get_ddr_x3clk_freq(void)
{
	const uint_fast32_t divisor = (SCLR->DDR_CLK_CTRL >> 20) & 0x003F;
	return xc7z_get_ddr_pll_freq() / divisor;
}

unsigned long xc7z_get_uart_freq(void)
{
	const uint_fast32_t divisor = (SCLR->UART_CLK_CTRL >> 8) & 0x003F;
	switch ((SCLR->UART_CLK_CTRL & 0x30) >> 4)
	{
	default:
	case 0x00:
		return xc7z_get_io_pll_freq() / divisor;
	case 0x01:
		return xc7z_get_arm_pll_freq() / divisor;
	case 0x03:
		return xc7z_get_ddr_pll_freq() / divisor;
	}
}

unsigned long xc7z_get_sdio_freq(void)
{
	const uint_fast32_t divisor = (SCLR->SDIO_CLK_CTRL >> 8) & 0x003F;
	switch ((SCLR->SDIO_CLK_CTRL & 0x30) >> 4)
	{
	default:
	case 0x00:
		return xc7z_get_io_pll_freq() / divisor;
	case 0x01:
		return xc7z_get_arm_pll_freq() / divisor;
	case 0x03:
		return xc7z_get_ddr_pll_freq() / divisor;
	}
}

unsigned long xc7z_get_spi_freq(void)
{
	const uint_fast32_t divisor = (SCLR->SPI_CLK_CTRL >> 8) & 0x003F;
	switch ((SCLR->SPI_CLK_CTRL & 0x30) >> 4)
	{
	default:
	case 0x00:
		return xc7z_get_io_pll_freq() / divisor;
	case 0x01:
		return xc7z_get_arm_pll_freq() / divisor;
	case 0x03:
		return xc7z_get_ddr_pll_freq() / divisor;
	}
}

unsigned long xc7z_get_qspi_freq(void)
{
	const uint_fast32_t divisor = (SCLR->LQSPI_CLK_CTRL >> 8) & 0x003F;
	switch ((SCLR->LQSPI_CLK_CTRL & 0x30) >> 4)
	{
	default:
	case 0x00:
		return xc7z_get_io_pll_freq() / divisor;
	case 0x01:
		return xc7z_get_arm_pll_freq() / divisor;
	case 0x03:
		return xc7z_get_ddr_pll_freq() / divisor;
	}
}

void hardware_set_dotclock(uint_fast32_t dotfreq)
{
	unsigned long f1 = (unsigned long) (xc7z_get_io_pll_freq() / 1000);
	dotfreq /= 1000;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(f1, dotfreq), XC7Z_FPGAx_CLK_WIDTH, XC7Z_FPGAx_CLK_TAPS, & value, 0);

	SCLR->FPGA0_CLK_CTRL = (SCLR->FPGA0_CLK_CTRL & ~ (0x03F03F30U)) |
		(((uint_fast32_t) 1 << prei) << 8) |
		((uint_fast32_t) value << 20) |
		(0x00uL << 4) |
		0;
}

void sysinit_boot_disconnect(void)
{
}

void sysinit_hwtimer_initialize(void)
{
}

void sysinit_timestamp_initialize(void)
{
}

void sysinit_pll_initialize(int forced)
{
#if WITHISBOOTLOADER
	if (! forced)
	{
		SCLR->SLCR_UNLOCK = 0x0000DF0DU;
		SCLR->APER_CLK_CTRL |= (UINT32_C(1) << 22);
		SCLR->FPGA_RST_CTRL = 0xF;
		SCLR->LVL_SHFTR_EN = 0;

		xc7z_arm_pll_initialize();
		xc7z_ddr_pll_initialize();
		xc7z_io_pll_initialize();

		SCLR->SLCR_UNLOCK = 0x0000DF0DU;
		XDCFG->CTRL &= ~ (UINT32_C(1) << 29);

		SCLR->FPGA0_CLK_CTRL = (SCLR->FPGA0_CLK_CTRL & ~ (0x03F03F30U)) |
			((uint_fast32_t) SCLR_FPGA0_CLK_CTRL_DIVISOR0 << 8) |
			((uint_fast32_t) SCLR_FPGA0_CLK_CTRL_DIVISOR1 << 20) |
			(0x00uL << 4);
		SCLR->FPGA1_CLK_CTRL = (SCLR->FPGA1_CLK_CTRL & ~ (0x03F03F30U)) |
			((uint_fast32_t) SCLR_FPGA1_CLK_CTRL_DIVISOR0 << 8) |
			((uint_fast32_t) SCLR_FPGA1_CLK_CTRL_DIVISOR1 << 20) |
			(0x00uL << 4);
		SCLR->FPGA2_CLK_CTRL = (SCLR->FPGA2_CLK_CTRL & ~ (0x03F03F30U)) |
			((uint_fast32_t) SCLR_FPGA2_CLK_CTRL_DIVISOR0 << 8) |
			((uint_fast32_t) SCLR_FPGA2_CLK_CTRL_DIVISOR1 << 20) |
			(0x00uL << 4);
		SCLR->FPGA3_CLK_CTRL = (SCLR->FPGA3_CLK_CTRL & ~ (0x03F03F30U)) |
			((uint_fast32_t) SCLR_FPGA3_CLK_CTRL_DIVISOR0 << 8) |
			((uint_fast32_t) SCLR_FPGA3_CLK_CTRL_DIVISOR1 << 20) |
			(0x00uL << 4);

		SCLR->CLK_621_TRUE = (SCLR->CLK_621_TRUE & ~ (0x00000001U)) | 0x00000001U;
		SCLR->APER_CLK_CTRL |= (UINT32_C(1) << 22);
	}
	local_delay_ms(50);
#else
	(void) forced;
#endif /* WITHISBOOTLOADER */
}

void GTC_Handler(void)
{
	GTC->GTISR = 0x0001;
	spool_systimerbundle();
}

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	const uint_fast32_t period = calcdivround2(CPU_FREQ, ticksfreq * 2);
	GTC->GTCLR = 0;
	GTC->GTCTRL = period;
	GTC->GTCTRH = 0;
	GTC->GTCOMPL = 0;
	GTC->GTCOMPH = 0;
	GTC->GTCAIR = period;
	GTC->GTCLR |= 0x0E;
	arm_hardware_set_handler_system(GlobalTimer_IRQn, GTC_Handler);
	GTC->GTCLR |= 0x1;
}

#endif /* CPUSTYLE_XC7Z */
