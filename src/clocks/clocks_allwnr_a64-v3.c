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

#if CPUSTYLE_A64

// A64
void set_a64_pll_cpux_axi(unsigned n, unsigned k, unsigned m, unsigned p)
{
	uint32_t val;

	/* Select cpux clock src to osc24m, axi divide ratio is 3, system apb clk ratio is 4 */
	CCU->CPUX_AXI_CFG_REG =
			(1 << 16) | // CPUX_CLK_SRC_SEL 01: OSC24M
			(3 << 8) |	// old 0x03 old CPU_DIV2=4, new same
			(1 << 0) |	// old 0x01 old CPU_DIV1, new same
			0;

	/* Disable pll */
	val = CCU->PLL_CPUX_CTRL_REG;
	val &= ~(UINT32_C(1) << 31);			// PLL_ENABLE
	CCU->PLL_CPUX_CTRL_REG = val;

	/* Set default clk to 1008mhz */
	val = CCU->PLL_CPUX_CTRL_REG;
	val &= ~ ((0x3 << 16) | (0x1f << 8) | (0x3 << 4) | (0x3 << 0));
	val |= ((p - 1) << 16);	// PLL_FACTOR_P PLL_OUT_EXT_DIVP
	val |= ((n - 1) << 8);	// PLL_FACTOR_N
	val |= ((k - 1) << 4);	// PLL_FACTOR_K
	val |= ((m - 1) << 0);	// PLL_FACTOR_M
	CCU->PLL_CPUX_CTRL_REG = val;

	val = CCU->PLL_CPUX_CTRL_REG;
	val &= ~(1 << 29);	// PLL Lock Enable
	CCU->PLL_CPUX_CTRL_REG = val;
	/* Lock enable */
	val = CCU->PLL_CPUX_CTRL_REG;
	val |= (1 << 29);
	CCU->PLL_CPUX_CTRL_REG = val;

	/* Enable pll */
	val = CCU->PLL_CPUX_CTRL_REG;
	val |= (UINT32_C(1) << 31);	// PLL_ENABLE
	CCU->PLL_CPUX_CTRL_REG = val;

	/* Wait pll stable */
	while((CCU->PLL_CPUX_CTRL_REG & (0x1 << 31)) == 0)
		;

	/* Set and change cpu clk src */
	val = CCU->CPUX_AXI_CFG_REG;
	val &= ~ ((0x3 << 16 ) | ( 0x3 << 8 ) | ( 0xf << 0));
	val |=
		(0x2 << 16) |	// CPUX_CLK_SRC_SEL 1X: PLL_CPUX
		(0x3 << 8) |	// CPU_APB_CLK_DIV
		(0x1 << 0) |	// AXI_CLK_DIV_RATIO
		0;
	CCU->CPUX_AXI_CFG_REG = val;
}

// A64
static void allwnr_a64_pll_initialize(void)
{
	set_a64_pll_cpux_axi(PLL_CPU_N, PLL_CPU_K, PLL_CPU_M, PLL_CPU_P);	// see sdram.c
}

// A64
static void allwnr_a64_mbus_initialize(void)
{
	unsigned M = 2;
	CCU->MBUS_CLK_REG =
		(UINT32_C(1) << 31) | 	// MBUS_SCLK_GATING.
		(0x02 << 24) | 	// MBUS_SCLK_SRC 01: PLL_PERIPH0(2X) 11: PLL_DDR1.
		((M - 1) << 0) | // MBUS_SCLK_RATIO_M (M=1..8, code=0..7)
		0;
	(void) CCU->MBUS_CLK_REG;
	(void) CCU->MBUS_CLK_REG;
	(void) CCU->MBUS_CLK_REG;
	(void) CCU->MBUS_CLK_REG;

	CCU->MBUS_CLK_REG |= (UINT32_C(1) << 31);		// MBUS_SCLK_GATING.
}

// A64
void allwnr_a64_module_pll_enable(volatile uint32_t * reg)
{
	if(!(* reg & (UINT32_C(1) << 31)))
	{
		* reg |= (UINT32_C(1) << 31) | (UINT32_C(1) << 30);
		(void) * reg;

		/* Lock enable */
		* reg |= (UINT32_C(1) << 29);
		(void) * reg;

		/* Wait pll stable */
		while(!(* reg & (UINT32_C(1) << 28)))
			;
	}
}

// A64
uint_fast32_t allwnr_a64_get_hosc_freq(void)
{
#if WITHCPUXTAL
	return WITHCPUXTAL;	// 24 MHz usually
#elif WITHCPUXOSC
	return WITHCPUXOSC;	// 24 MHz usually
#else
	#warning WITHCPUXOSC or WITHCPUXTAL should be defined
	return 24000000;
#endif
}

// A64
uint_fast32_t allwnr_a64_get_losc_freq(void)
{
	return LSEFREQ;
}

// A64
uint_fast64_t allwnr_a64_get_pll_cpux_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_CPUX_CTRL_REG;
	const uint_fast32_t P = UINT32_C(1) << ((reg >> 16) & 0x03);
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x1F);
	const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x03);
	//  (24MHz*N*K)/(M*P)
	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N * K / (M * P);
}

// A64
uint_fast64_t allwnr_a64_get_pll_ddr0_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DDR0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0x1F);	// PLL_FACTOR_N
	const uint_fast32_t K = UINT32_C(1) + ((pllreg >> 4) & 0x03);	// PLL_FACTOR_K
	const uint_fast32_t M = UINT32_C(1) + ((pllreg >> 0) & 0x03);	// PLL_FACTOR_M
	//	PLL_DDR0 = (24MHz*N*K)/M.
	//	The default value of PLL_DDR0 is 432MHz.
	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N * K / M;
}

// A64
uint_fast64_t allwnr_a64_get_pll_ddr1_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DDR1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0x1F);	// PLL_FACTOR_N
	const uint_fast32_t K = UINT32_C(1) + ((pllreg >> 4) & 0x03);	// PLL_FACTOR_K
	const uint_fast32_t M = UINT32_C(1) + ((pllreg >> 0) & 0x03);	// PLL_FACTOR_M
	//	PLL_DDR1 = (24MHz*N*K)/M.
	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N * K / M;
}

// A64
uint_fast32_t allwnr_a64_get_cpux_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	switch ((clkreg >> 16) & 0x03)	/* CPUX_CLK_SRC_SEL */
	{
	case 0x00:
		// 00: LOSC
		return allwnr_a64_get_losc_freq();
	case 0x01:
		// 01: OSC24M
		return allwnr_a64_get_hosc_freq();
	default:
		// 1X: PLL_CPUX
		return allwnr_a64_get_pll_cpux_freq();
	}
}

// A64
//	The PLL_AUDIO(8X) = (24MHz*N*2)/M
uint_fast32_t allwnr_a64_get_audiopll8x_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_AUDIO_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x1F);

	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N * 2 / M;
}

// A64
//	The PLL_AUDIO= (24MHz*N)/(M*P).
uint_fast32_t allwnr_a64_get_audiopll_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_AUDIO_CTRL_REG;
	const uint_fast32_t P = UINT32_C(1) + ((reg >> 16) & 0x0F);
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x1F);

	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / (M * P);
}

// A64
// The PLL_PERIPH0(2X) should be fixed to 1.2GHz
uint_fast64_t allwnr_a64_get_pll_periph0_x2_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_PERIPH0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x1F);	// PLL_FACTOR_N
	const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);	// PLL_FACTOR_K

	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N * K;
}

// A64
// The PLL_PERIPH1(2X) should be fixed to 1.2GHz
uint_fast64_t allwnr_a64_get_pll_periph1_x2_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_PERIPH1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x1F);	// PLL_FACTOR_N
	const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);	// PLL_FACTOR_K

	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N * K;
}

// A64
uint_fast32_t allwnr_a64_get_pll_hsic_freq(void)
{
	// PLL_HSIC = (24MHz*N)/M.
	const uint_fast32_t reg = CCU->PLL_HSIC_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);	// PLL_FACTOR_N
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x0F);	// PLL_FACTOR_M

	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / M;
}

// A64
uint_fast64_t allwnr_a64_get_pll_video0_x2_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_VIDEO0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);	// PLL_FACTOR_N
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x0F);	// PLL_FACTOR_M

	if (reg & (UINT32_C(1) << 24))	// PLL_MODE_SEL 1: integer
	{
		return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / M;
	}
	else
	{
		return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / M;
	}
}

// A64
uint_fast64_t allwnr_a64_get_pll_video1_x2_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_VIDEO1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);	// PLL_FACTOR_N
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x0F);	// PLL_FACTOR_M

	if (reg & (UINT32_C(1) << 24))	// PLL_MODE_SEL 1: integer
	{
		return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / M;
	}
	else
	{
		return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / M;
	}
}

// A64
uint_fast64_t allwnr_a64_get_pll_de_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_DE_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);	// PLL_FACTOR_N
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x0F);	// PLL_FACTOR_M

	return (uint_fast64_t) allwnr_a64_get_hosc_freq() * N / M;
}

// A64
uint_fast32_t allwnr_a64_get_pll_periph0_x1_freq(void)
{
	return allwnr_a64_get_pll_periph0_x2_freq() / 2;
}

// A64
uint_fast32_t allwnr_a64_get_pll_periph1_x1_freq(void)
{
	return allwnr_a64_get_pll_periph1_x2_freq() / 2;
}

// A64
uint_fast32_t allwnr_a64_get_pll_video0_x1_freq(void)
{
	return allwnr_a64_get_pll_video0_x2_freq() / 2;
}

// A64
uint_fast32_t allwnr_a64_get_pll_video1_x1_freq(void)
{
	return allwnr_a64_get_pll_video1_x2_freq() / 2;
}

// A64
uint_fast64_t allwnr_a64_get_pll_mipi_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_MIPI_CTRL_REG;
	const int vfb_sel = (reg >> 16) & 0x01;

	if (vfb_sel == 0)
	{
		const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x0F);	// PLL_FACTOR_N
		const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);	// PLL_FACTOR_K
		const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x0F);	// PLL_FACTOR_M

		return (uint_fast64_t) allwnr_a64_get_pll_video0_x1_freq() * N * K / M;
	}
	else
	{
		const uint_fast32_t sint_frac = (reg >> 27) & 0x01;
		const uint_fast32_t sdiv2 = (reg >> 26) & 0x01;
		const uint_fast32_t s6p25 = (reg >> 25) & 0x01;
		const uint_fast32_t pll_feedback_div = (reg >> 17) & 0x01;
		const uint_fast32_t M = pll_feedback_div ? 7 : 5;
		const uint_fast64_t multiplier = sint_frac ? (s6p25 ? 75 : 625) : 1;
		const uint_fast64_t divider = sint_frac ? (s6p25 ? 10 : 100) : 1;

		return (uint_fast64_t) allwnr_a64_get_pll_video0_x1_freq() * M * (sdiv2 + 1) * multiplier / divider;
	}
}

// A64
uint_fast32_t allwnr_a64_get_tcon0_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON0_CLK_REG;
	switch ((clkreg >> 24) & 0x03)	/* SCLK_SEL */
	{
	case 0x00:
		return allwnr_a64_get_pll_mipi_freq();
	case 0x02:
		return allwnr_a64_get_pll_video0_x2_freq();
	default:
		return allwnr_a64_get_hosc_freq();
	}
}

// A64
uint_fast32_t allwnr_a64_get_tcon1_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON1_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)	/* SCLK_SEL */
	{
	case 0x00:
		return allwnr_a64_get_pll_video0_x1_freq() / M;
	case 0x02:
		return allwnr_a64_get_pll_video1_x1_freq() / M;
	default:
		return allwnr_a64_get_hosc_freq();
	}
}

// A64
uint_fast32_t allwnr_a64_get_mbus_freq(void)
{
	const uint_fast32_t clkreg = CCU->MBUS_CLK_REG;
	const uint_fast32_t clkdiv = UINT32_C(1) + ((clkreg >> 0) & 0x07);	// MBUS_SCLK_RATIO_M
	switch ((clkreg >> 24) & 0x03)	/* MBUS_SCLK_SRC */
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / clkdiv;
	case 0x01:
		return allwnr_a64_get_pll_periph0_x2_freq() / clkdiv;
	case 0x02:
		return allwnr_a64_get_pll_ddr0_freq() / clkdiv;
	case 0x03:
		return allwnr_a64_get_pll_ddr1_freq() / clkdiv;
	}
}

// A64
static uint_fast32_t allwnr_a64_get_axi_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	const uint_fast32_t clkdiv = UINT32_C(1) << ((clkreg >> 0) & 0x03);	// AXI_CLK_DIV_RATIO
	return allwnr_a64_get_cpux_freq() / clkdiv;
}

// A64
static uint_fast32_t allwnr_a64_get_apb_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	const uint_fast32_t clkdiv = UINT32_C(1) << ((clkreg >> 8) & 0x03);	// CPU_APB_CLK_DIV
	return allwnr_a64_get_cpux_freq() / clkdiv;
}

// A64
uint_fast32_t allwnr_a64_get_spi0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / (M * N);
	case 0x01:
		return allwnr_a64_get_pll_periph0_x1_freq() / (M * N);
	case 0x02:
		return allwnr_a64_get_pll_periph1_x1_freq() / (M * N);
	}
}

// A64
uint_fast32_t allwnr_a64_get_spi1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / (M * N);
	case 0x01:
		return allwnr_a64_get_pll_periph0_x1_freq() / (M * N);
	case 0x02:
		return allwnr_a64_get_pll_periph1_x1_freq() / (M * N);
	}
}

// A64
uint_fast32_t allwnr_a64_get_apb2_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB2_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_losc_freq() / (M * N);
	case 0x01:
		return allwnr_a64_get_hosc_freq() / (M * N);
	case 0x02:
	case 0x03:
		return allwnr_a64_get_pll_periph0_x2_freq() / (M * N);
	}
}

// a64: not implemented finnaly - only stub
uint_fast32_t allwnr_a64_get_apbs2_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB2_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_losc_freq() / (M * N);
	case 0x01:
		return allwnr_a64_get_hosc_freq() / (M * N);
	case 0x02:
	case 0x03:
		return allwnr_a64_get_pll_periph0_x2_freq() / (M * N);
	}
}

// A64
uint_fast32_t allwnr_a64_get_uart_freq(void)
{
	return allwnr_a64_get_apb2_freq();
}

// A64
uint_fast32_t allwnr_a64_get_twi_freq(void)
{
	return allwnr_a64_get_apb2_freq();
}

// A64
uint_fast32_t allwnr_a64_get_s_twi_freq(void)
{
	return allwnr_a64_get_apbs2_freq();
}

// A64
uint_fast32_t allwnr_a64_get_hdmi_freq(void)
{
	const uint_fast32_t clkreg = CCU->HDMI_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_pll_video0_x1_freq() / M;
	case 0x01:
		return allwnr_a64_get_pll_video1_x1_freq() / M;
	}
}

// A64
uint_fast32_t allwnr_a64_get_de_freq(void)
{
	const uint_fast32_t clkreg = CCU->DE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x07)	/* CLK_SRC_SEL */
	{
	case 0x00:
		return allwnr_a64_get_pll_periph0_x2_freq() / M;
	case 0x01:
		return allwnr_a64_get_pll_de_freq() / M;
	default:
		TP();
		return allwnr_a64_get_hosc_freq();
	}
}

// A64
uint_fast32_t allwnr_a64_get_ce_freq(void)
{
	const uint_fast32_t clkreg = CCU->DE_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / (N * M);
	case 0x01:
		return allwnr_a64_get_pll_periph0_x2_freq() / (N * M);
	case 0x02:
		return allwnr_a64_get_pll_periph1_x2_freq() / (N * M);
	}
}

// A64
uint_fast32_t allwnr_a64_get_ths_freq(void)
{
	static const unsigned dividers [4] = { 1, 2, 4, 6 };
	const uint_fast32_t clkreg = CCU->THS_CLK_REG;
	const uint_fast32_t divider = dividers [(clkreg >> 0) & 0x03];
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / divider;
	}
}

// A64
uint_fast32_t allwnr_a64_get_nand_freq(void)
{
	const uint_fast32_t clkreg = CCU->NAND_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / (N * M);
	case 0x01:
		return allwnr_a64_get_pll_periph0_x1_freq() / (N * M);
	case 0x02:
		return allwnr_a64_get_pll_periph1_x1_freq() / (N * M);
	}
}

// A64
uint_fast32_t allwnr_a64_get_smhc0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SDMMC0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / (N * M);
	case 0x01:
		return allwnr_a64_get_pll_periph0_x2_freq() / (N * M);
	case 0x02:
		return allwnr_a64_get_pll_periph1_x2_freq() / (N * M);
	}
}

// A64
uint_fast32_t allwnr_a64_get_smhc1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SDMMC1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00:
		return allwnr_a64_get_hosc_freq() / (N * M);
	case 0x01:
		return allwnr_a64_get_pll_periph0_x2_freq() / (N * M);
	case 0x02:
		return allwnr_a64_get_pll_periph1_x2_freq() / (N * M);
	}
}

void sysinit_boot_disconnect(void)
{
	{
		CCU->SDMMC0_CLK_REG = 0;
		CCU->SDMMC1_CLK_REG = 0;
		CCU->SDMMC2_CLK_REG = 0;
	}
	/* Off bootloader USB */
	CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 29);	// USB-OHCI0_RST.
	CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 25);	// USB-EHCI0_RST.

	CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 28);	// USB-OTG-OHCI_RST.
	CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 24);	// USB-OTG-EHCI_RST
	CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 23);	// USB-OTG-Device_RST.

	/* Off host-only USB */
	CCU->BUS_CLK_GATING_REG0 &= ~ (UINT32_C(1) << 29);	// USBOHCI0_GATING.
	CCU->BUS_CLK_GATING_REG0 &= ~ (UINT32_C(1) << 25);	// USBEHCI0_GATING.

	CCU->BUS_CLK_GATING_REG0 &= ~ (UINT32_C(1) << 28);	// USB-OTG-OHCI_GATING.
	CCU->BUS_CLK_GATING_REG0 &= ~ (UINT32_C(1) << 24);	// USB-OTG-EHCI_GATING.
	CCU->BUS_CLK_GATING_REG0 &= ~ (UINT32_C(1) << 23);	// USB-OTG-Device_GATING.

	CCU->USBPHY_CFG_REG = 0;

	USBPHY0->HCI_ICR = 0;
	USBPHY1->HCI_ICR = 0;
}

// на каждом CORE
void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_a64_get_hosc_freq();	// 24000000
#if defined(__aarch64__)
	__set_CNTFRQ_EL0(f);
#else
	__set_CNTFRQ(f);
#endif
}

// Allwinner A64 Один счётчик на весь чип
void sysinit_timestamp_initialize(void)
{
}

// Allwinner A64 PLL initialize
void
sysinit_pll_initialize(int forced)
{
	(void) forced;
	allwnr_a64_pll_initialize();

	allwnr_a64_module_pll_enable(& CCU->PLL_PERIPH0_CTRL_REG);
	allwnr_a64_module_pll_enable(& CCU->PLL_PERIPH1_CTRL_REG);
	allwnr_a64_module_pll_enable(& CCU->PLL_HSIC_CTRL_REG);

	CCU->APB2_CFG_REG = 0x02000307;	// PLL_PERIPH0(2X) / 8 / 5 - allwnr_a64_get_apb2_freq()=240 MHz
	allwnr_a64_mbus_initialize();
}

#if defined (TIMER)
// Таймер электронного ключа
// На практике - 60 WPM = 1 mS, 40 WPM = 1.5 mS
void TIMER0_IRQHandler(void)
{
	enum { IX = 0 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);	// TMR0_IRQ_PEND
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_elkeybundle();
	}
}

// Таймер "тиков"
void TIMER1_IRQHandler(void)
{
	enum { IX = 1 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);	// TMR1_IRQ_PEND
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_systimerbundle();
	}
}

void
hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	// timebase timer
	const unsigned ix = 1;
	TIMER->TMR [ix].CTRL_REG = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	TIMER->TMR [ix].INTV_VALUE_REG = value;
	TIMER->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |	// TMR1_MODE 0: Periodic mode.
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |	// TMR1_CLK_SRC 01: OSC24M
		(UINT32_C(1) << 0) | // TMR1_EN
		0;

	while ((TIMER->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	TIMER->TMR [ix].CTRL_REG |= (UINT32_C(1) << 1);	// TMR1_RELOAD

	TIMER->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));	// TMR1_IRQ_EN

	arm_hardware_set_handler_system(TIMER1_IRQn, TIMER1_IRQHandler);	// timebase timer
}
#endif /* defined (TIMER) */

#if WITHELKEY
void
hardware_elkey_timer_initialize(void)
{
	// elkey timer
	const unsigned ix = 0;
	TIMER->TMR[ix].CTRL_REG = 0;

	TIMER->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));	// TMR0_IRQ_EN

	arm_hardware_set_handler_overrealtime(TIMER0_IRQn, TIMER0_IRQHandler);	// elkey timer
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	const unsigned ix = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	TIMER->TMR [ix].INTV_VALUE_REG = value;
	TIMER->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |	// TMR0_MODE 0: Periodic mode.
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |	// TMR1_CLK_SRC 01: OSC24M
		(UINT32_C(1) << 0) | // TMR0_EN
		0;

	while ((TIMER->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	TIMER->TMR [ix].CTRL_REG |= UINT32_C(1) << 1;	// TMR0_RELOAD
}
#endif /* WITHELKEY */

#if WITHCPUADCHW
void hardware_adc_initialize(void)
{
	PRINTF(PSTR("hardware_adc_initialize\n"));
}
#endif /* WITHCPUADCHW */

#endif /* CPUSTYLE_A64 */
