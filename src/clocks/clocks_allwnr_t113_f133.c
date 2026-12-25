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

#if CPUSTYLE_T113 || CPUSTYLE_F133

static void t113_delay_us(uint_fast32_t us)
{
	__NOP();
	__NOP();
	__NOP();
	__NOP();
	return;
	while (us --)
	{
		volatile int i;
		for (i = 2; i --;)
			__NOP();
	}
}

static void t113_set_pll_cpu(unsigned N)
{
	uint32_t val;
#if CPUSTYLE_F133
	CCU->PLL_CPU_CTRL_REG = 0xCA002900;
#else
	CCU->PLL_CPU_CTRL_REG = 0x4A001000;
#endif
	(void) CCU->PLL_CPU_CTRL_REG;

	val = CCU->PLL_CPU_CTRL_REG;
	val &= ~ (UINT32_C(0xFF) << 8);
	val |= ((N - 1) << 8);
	CCU->PLL_CPU_CTRL_REG = val;
	(void) CCU->PLL_CPU_CTRL_REG;

	CCU->PLL_CPU_CTRL_REG |= (UINT32_C(1) << 29);
	(void) CCU->PLL_CPU_CTRL_REG;

	CCU->PLL_CPU_CTRL_REG |= (UINT32_C(1) << 31);
	(void) CCU->PLL_CPU_CTRL_REG;

	t113_delay_us(10 * 1000);
	while((CCU->PLL_CPU_CTRL_REG & (UINT32_C(1) << 28)) == 0)
		;
}

static void f133_set_axi(unsigned sel, unsigned RISC_AXI_DIV_CFG, unsigned RISC_DIV_CFG)
{
	uint32_t val;
	(void) val;

	CCU->RISC_CLK_REG =
		sel * (UINT32_C(1) << 8)|
		(RISC_AXI_DIV_CFG - 1) * (UINT32_C(1) << 8) |
		(RISC_DIV_CFG - 1) * (UINT32_C(1) << 0) |
		0;
	(void) CCU->RISC_CLK_REG;
}

static void t113_set_axi(unsigned sel, unsigned divider2, unsigned divider1)
{
	CCU->CPU_AXI_CFG_REG =
		(sel << 24) |
		((divider2 - 1) << 8) |
		((divider1 - 1) << 0) |
		0;
	(void) CCU->CPU_AXI_CFG_REG;
}

static void t113_set_psi_ahb(void)
{
#if 0
	CCU->PSI_CLK_REG =
		0x03 * (UINT32_C(1) << 24) |
		0x01 * (UINT32_C(1) << 8) |
		(1 - 1) * (UINT32_C(1) << 0) |
		0;
	(void) CCU->PSI_CLK_REG;
#elif 1
	CCU->PSI_CLK_REG =
		0x03 * (UINT32_C(1) << 24) |
		0x00 * (UINT32_C(1) << 8) |
		(3 - 1) * (UINT32_C(1) << 0) |
		0;
	(void) CCU->PSI_CLK_REG;
#else
	CCU->PSI_CLK_REG =
		0x03 * (UINT32_C(1) << 24) |
		0x01 * (UINT32_C(1) << 8) |
		(3 - 1) * (UINT32_C(1) << 0) |
		0;
	(void) CCU->PSI_CLK_REG;
#endif
}

static void t113_set_apb0(uint_fast32_t needfreq)
{
	unsigned clksrc = 3;
	unsigned dvalue;
	unsigned prei = calcdivider(calcdivround2(allwnr_t113_get_peripll1x_freq(), needfreq), 5, (8 | 4 | 2 | 1), & dvalue, 1);
	CCU->APB0_CLK_REG =
		clksrc * (UINT32_C(1) << 24) |
		prei * (UINT32_C(1) << 8) |
		dvalue * (UINT32_C(1) << 0) |
		0;
}

static void t113_set_apb1(uint_fast32_t needfreq)
{
	unsigned clksrc = 3;
	unsigned dvalue;
	unsigned prei = calcdivider(calcdivround2(allwnr_t113_get_peripll1x_freq(), needfreq), 5, (8 | 4 | 2 | 1), & dvalue, 1);
	dvalue = 2;
	prei = 0;
	const uint_fast32_t reg0 =
		3 * (UINT32_C(1) << 24) |
		0 * (UINT32_C(1) << 8) |
		1 * (UINT32_C(1) << 0) |
		0;
	const uint_fast32_t reg =
		clksrc * (UINT32_C(1) << 24) |
		prei * (UINT32_C(1) << 8) |
		dvalue * (UINT32_C(1) << 0) |
		0;

	do {
		CCU->APB1_CLK_REG = reg0;
	} while (CCU->APB1_CLK_REG != reg0);

	do {
		CCU->APB1_CLK_REG = reg;
	} while (CCU->APB1_CLK_REG != reg);
}

static void t113_set_mbus(void)
{
	CCU->MBUS_CLK_REG |= (UINT32_C(1) << 30);
	(void) CCU->MBUS_CLK_REG;
#if CPUSTYLE_F133
	CCU->MBUS_MAT_CLK_GATING_REG |= (UINT32_C(1) << 11);
#endif
}

void allwnr_t113_module_pll_spr(volatile uint32_t * pllctrlreg, volatile uint32_t * pat0)
{
	* pat0 =
		1 * (UINT32_C(1) << 29) |
		1 * (UINT32_C(1) << 20) |
		0x00;
	(void) * pat0;
	* pat0 |= (UINT32_C(1) << 31);
	(void) * pat0;

	* pllctrlreg |= (UINT32_C(1) << 24);
	(void) * pllctrlreg;
}

void allwnr_t113_module_pll_n(volatile uint32_t * pllctrlreg, unsigned N)
{
	* pllctrlreg = (* pllctrlreg & ~ UINT32_C(0xFF00)) |
		(N - 1) * (UINT32_C(1) << 8) |
		0;
	(void) * pllctrlreg;
}

static void shortsoftdelay(void)
{
	volatile int i = 1000;
	while (i --)
	{
		__NOP();
	}
}

void allwnr_t113_module_pll_enable(volatile uint32_t * pllctrlreg)
{
	* pllctrlreg &= ~ (UINT32_C(1) << 31);
	(void) * pllctrlreg;
	{
		* pllctrlreg |= (UINT32_C(1) << 31) | (UINT32_C(1) << 30);
		(void) * pllctrlreg;

		* pllctrlreg |= (UINT32_C(1) << 29);
		(void) * pllctrlreg;

		shortsoftdelay();
		if (local_wait32mask(pllctrlreg, (UINT32_C(1) << 28), (UINT32_C(1) << 28), 100))
		{
			PRINTF("allwnr_t113_module_pll_enable: wait %p for bit28 timeout\n", pllctrlreg);
		}
	}
}

uint_fast32_t allwnr_t113_get_chipid(void)
{
	return SID->SID_DATA [0] & 0xFFFF;
}

uint_fast32_t allwnr_t113_get_hosc_freq(void)
{
#if WITHCPUXTAL
	return WITHCPUXTAL;
#elif WITHCPUXOSC
	return WITHCPUXOSC;
#else
	#warning WITHCPUXOSC or WITHCPUXTAL should be defined
	return 24000000;
#endif
}

uint_fast32_t allwnr_t113_get_16M_freq(void)
{
	return HARDWARE_CLK16M_RC_FREQ;
}

uint_fast32_t allwnr_t113_get_32k_freq(void)
{
	return allwnr_t113_get_hosc_freq() / 750;
}

uint_fast32_t allwnr_t113_get_losc_freq(void)
{
	const uint_fast32_t reg = RTC->LOSC_CTRL_REG;
	return (reg & 0x01) ? LSEFREQ : HARDWARE_CLK16M_RC_FREQ;
}

uint_fast64_t allwnr_t113_get_pll_cpu_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_CPU_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x03);
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / M;
}

uint_fast64_t allwnr_t113_get_pll_ddr_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_DDR_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((reg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((reg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / (M1 * M0);
}

uint_fast64_t allwnr_t113_get_pll_peri_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_PERI_CTRL_REG;
	const uint_fast32_t P1 = UINT32_C(1) + ((reg >> 20) & 0x07);
	const uint_fast32_t P0 = UINT32_C(1) + ((reg >> 16) & 0x07);
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 1) & 0x01);
	(void) P1;
	(void) P0;
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / M;
}

uint_fast32_t allwnr_t113_get_peripll2x_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_PERI_CTRL_REG;
	const uint_fast32_t P0 = UINT32_C(1) + ((reg >> 16) & 0x07);
	return allwnr_t113_get_pll_peri_freq() / P0;
}

uint_fast32_t allwnr_t113_get_pll_peri_800M_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_PERI_CTRL_REG;
	const uint_fast32_t P1 = UINT32_C(1) + ((reg >> 20) & 0x07);
	return allwnr_t113_get_pll_peri_freq() / P1;
}

uint_fast32_t allwnr_t113_get_peripll1x_freq(void)
{
	return allwnr_t113_get_peripll2x_freq() / 2;
}

uint_fast32_t allwnr_t113_get_video0pllx4_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_VIDEO0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((reg >> 1) & 0x01);
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / M1;
}

uint_fast32_t allwnr_t113_get_video1pllx4_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_VIDEO1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((reg >> 1) & 0x01);
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / M1;
}

uint_fast32_t allwnr_t113_get_vepll_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_VE_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((reg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((reg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / M1 / M0;
}

uint_fast32_t allwnr_t113_get_audio0pll4x_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_AUDIO0_CTRL_REG;
	const uint_fast32_t pllPostDivP = 1 + ((reg >> 16) & 0x3F);
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((reg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((reg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t113_get_hosc_freq() * N / M0 / M1 / pllPostDivP;
}

uint_fast32_t allwnr_t113_get_audio0pll1x_freq(void)
{
	return allwnr_t113_get_audio0pll4x_freq() / 4;
}

static uint_fast64_t allwnr_t113_get_audio1pll1x_freq(void)
{
	enum { FRACBITS = 17, FRACMASK = (UINT32_C(1) << FRACBITS) - 1 };
	const uint_fast32_t reg = CCU->PLL_AUDIO1_CTRL_REG;
	const uint_fast32_t pat1 = CCU->PLL_AUDIO1_PAT1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 1) & 0x01);
	const uint_fast32_t FRAC_IN = ((pat1 >> 0) & FRACMASK);
	const uint_fast64_t NFRAC = ((uint_fast64_t) N << FRACBITS) + FRAC_IN;
	if (reg & (UINT32_C(1) << 24))
		return ((uint_fast64_t) allwnr_t113_get_hosc_freq() / M * NFRAC) >> FRACBITS;
	else
		return (uint_fast64_t) allwnr_t113_get_hosc_freq() / M * N;
}

uint_fast32_t allwnr_t113_get_audio1pll_div2_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_AUDIO1_CTRL_REG;
	const uint_fast32_t P0 = UINT32_C(1) + ((reg >> 16) & 0x07);
	return allwnr_t113_get_audio1pll1x_freq() / P0;
}

uint_fast32_t allwnr_t113_get_audio1pll_div5_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_AUDIO1_CTRL_REG;
	const uint_fast32_t P1 = UINT32_C(1) + ((reg >> 20) & 0x07);
	return allwnr_t113_get_audio1pll1x_freq() / P1;
}

uint_fast32_t allwnr_t113_get_video0_x2_freq(void) { return allwnr_t113_get_video0pllx4_freq() / 2; }
uint_fast32_t allwnr_t113_get_video0_x1_freq(void) { return allwnr_t113_get_video0pllx4_freq() / 4; }
uint_fast32_t allwnr_t113_get_video0_x4_freq(void) { return allwnr_t113_get_video0pllx4_freq(); }
uint_fast32_t allwnr_t113_get_video1_x4_freq(void) { return allwnr_t113_get_video1pllx4_freq(); }
uint_fast32_t allwnr_t113_get_video1_x2_freq(void) { return allwnr_t113_get_video1pllx4_freq() / 2; }
uint_fast32_t allwnr_t113_get_video1_x1_freq(void) { return allwnr_t113_get_video1pllx4_freq() / 4; }

uint_fast32_t allwnr_t113_get_dram_freq(void)
{
	const uint_fast32_t clkreg = CCU->DRAM_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_pll_ddr_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_audio1pll1x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_pll_peri_800M_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_i2s1_freq(void)
{
	const uint_fast32_t clkreg = CCU->I2S1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_audio0pll1x_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_audio0pll4x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_i2s2_freq(void)
{
	const uint_fast32_t clkreg = CCU->I2S2_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_audio0pll1x_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_audio0pll4x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_audio_codec_dac_freq(void)
{
	const uint_fast32_t clkreg = CCU->AUDIO_CODEC_DAC_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_audio0pll1x_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_audio_codec_adc_freq(void)
{
	const uint_fast32_t clkreg = CCU->AUDIO_CODEC_ADC_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_audio0pll1x_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_dmic_freq(void)
{
	const uint_fast32_t clkreg = CCU->DMIC_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_audio0pll1x_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_g2d_freq(void)
{
	const uint_fast32_t clkreg = CCU->G2D_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_peripll2x_freq() / M;
	case 0x01: return allwnr_t113_get_video0pllx4_freq() / M;
	case 0x02: return allwnr_t113_get_video1pllx4_freq() / M;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / M;
	}
}

uint_fast32_t allwnr_t113_get_de_freq(void)
{
	const uint_fast32_t clkreg = CCU->DE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_peripll2x_freq() / M;
	case 0x01: return allwnr_t113_get_video0pllx4_freq() / M;
	case 0x02: return allwnr_t113_get_video1pllx4_freq() / M;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / M;
	}
}

uint_fast32_t allwnr_t113_get_di_freq(void)
{
	const uint_fast32_t clkreg = CCU->DI_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_peripll2x_freq() / M;
	case 0x01: return allwnr_t113_get_video0pllx4_freq() / M;
	case 0x02: return allwnr_t113_get_video1pllx4_freq() / M;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / M;
	}
}

uint_fast32_t allwnr_t113_get_ce_freq(void)
{
	const uint_fast32_t clkreg = CCU->CE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_vepll_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_ve_freq(void)
{
	const uint_fast32_t clkreg = CCU->CE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_vepll_freq() / M;
	case 0x01: return allwnr_t113_get_peripll2x_freq() / M;
	}
}

uint_fast32_t allwnr_t113_get_psi_freq(void)
{
	const uint_fast32_t clkreg = CCU->PSI_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_32k_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_16M_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_apb0_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_32k_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_psi_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_apb1_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_32k_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_psi_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_ahb0_freq(void) { return allwnr_t113_get_psi_freq(); }
uint_fast32_t allwnr_t113_get_pl1_timer_freq(void) { return allwnr_t113_get_ahb0_freq(); }
uint_fast32_t allwnr_t113_get_uart_freq(void) { return allwnr_t113_get_apb1_freq(); }
uint_fast32_t allwnr_t113_get_can_freq(void) { return allwnr_t113_get_apb1_freq(); }
uint_fast32_t allwnr_t113_get_twi_freq(void) { return allwnr_t113_get_apb1_freq(); }

uint_fast32_t allwnr_t113_get_spi0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x04: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_spi1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	case 0x04: return allwnr_t113_get_audio1pll_div5_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_smhc0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_smhc1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_smhc2_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC2_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_peripll1x_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_pll_peri_800M_freq() / pgdiv;
	case 0x04: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_tpadc_freq(void)
{
	const uint_fast32_t clkreg = CCU->TPADC_CLK_REG;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq();
	case 0x01: return allwnr_t113_get_audio0pll1x_freq();
	}
}

uint_fast32_t allwnr_t113_get_arm_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPU_AXI_CFG_REG;
	const uint_fast32_t P = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq();
	case 0x01: return allwnr_t113_get_32k_freq();
	case 0x02: return allwnr_t113_get_16M_freq();
	case 0x03: return allwnr_t113_get_pll_cpu_freq() / P;
	case 0x04: return allwnr_t113_get_peripll1x_freq();
	case 0x05: return allwnr_t113_get_peripll2x_freq();
	case 0x06: return allwnr_t113_get_pll_peri_800M_freq();
	}
}

uint_fast32_t allwnr_t113_get_axi_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPU_AXI_CFG_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	return allwnr_t113_get_arm_freq() / M;
}

uint_fast32_t allwnr_t113_get_mbus_freq(void)
{
	return allwnr_t113_get_pll_ddr_freq() / 4;
}

uint_fast32_t allwnr_t113_get_tconlcd_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCONLCD_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_video0pllx4_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_video1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_video1pllx4_freq() / pgdiv;
	case 0x04: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x05: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_tcontv_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCONTV_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_video0pllx4_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_video1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_video1pllx4_freq() / pgdiv;
	case 0x04: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x05: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_tve_freq(void)
{
	const uint_fast32_t clkreg = CCU->TVE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t113_get_video0pllx4_freq() / pgdiv;
	case 0x02: return allwnr_t113_get_video1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t113_get_video1pllx4_freq() / pgdiv;
	case 0x04: return allwnr_t113_get_peripll2x_freq() / pgdiv;
	case 0x05: return allwnr_t113_get_audio1pll_div2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t113_get_tvd_freq(void)
{
	const uint_fast32_t clkreg = CCU->TVD_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / M;
	case 0x01: return allwnr_t113_get_video0_x1_freq() / M;
	case 0x02: return allwnr_t113_get_video1_x1_freq() / M;
	case 0x03: return allwnr_t113_get_peripll1x_freq() / M;
	}
}

uint_fast32_t allwnr_t113_get_dsi_freq(void)
{
	const uint_fast32_t clkreg = CCU->DSI_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / M;
	case 0x01: return allwnr_t113_get_peripll1x_freq() / M;
	case 0x02: return allwnr_t113_get_video0_x2_freq() / M;
	case 0x03: return allwnr_t113_get_video1_x2_freq() / M;
	case 0x04: return allwnr_t113_get_audio1pll_div2_freq() / M;
	}
}

uint_fast32_t allwnr_f133_get_riscv_freq(void)
{
	const uint_fast32_t clkreg = CCU->RISC_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / M;
	case 0x01: return allwnr_t113_get_32k_freq() / M;
	case 0x02: return allwnr_t113_get_16M_freq() / M;
	case 0x03: return allwnr_t113_get_pll_peri_800M_freq() / M;
	case 0x04: return allwnr_t113_get_peripll1x_freq() / M;
	case 0x05: return allwnr_t113_get_pll_cpu_freq() / M;
	case 0x06: return allwnr_t113_get_audio1pll_div2_freq() / M;
	}
}

uint_fast32_t allwnr_f133_get_riscv_axi_freq(void)
{
	const uint_fast32_t clkreg = CCU->RISC_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x03);
	return allwnr_f133_get_riscv_freq() / N;
}

uint_fast32_t allwnr_t113_get_dsp_freq(void)
{
	const uint_fast32_t clkreg = CCU->DSP_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t113_get_hosc_freq() / M;
	case 0x01: return allwnr_t113_get_32k_freq() / M;
	case 0x02: return allwnr_t113_get_16M_freq() / M;
	case 0x03: return allwnr_t113_get_peripll2x_freq() / M;
	case 0x04: return allwnr_t113_get_audio1pll_div2_freq() / M;
	}
}

void allwnr_t113_pll_initialize(int N)
{
#if CPUSTYLE_T113
	t113_set_axi(0x00, 1, 1);
#elif CPUSTYLE_F133
	CCU->MBUS_MAT_CLK_GATING_REG |= (UINT32_C(1) << 11);
	f133_set_axi(0x00, 1, 1);
#endif
	t113_delay_us(25 * 1000);
	CCU->PSI_CLK_REG = 0;
	CCU->APB0_CLK_REG = 0;
	CCU->APB1_CLK_REG = 0;

	t113_delay_us(25 * 1000);
	allwnr_t113_module_pll_spr(& CCU->PLL_PERI_CTRL_REG, & CCU->PLL_PERI_PAT0_CTRL_REG);
	t113_delay_us(25 * 1000);
	allwnr_t113_module_pll_enable(& CCU->PLL_PERI_CTRL_REG);
	t113_delay_us(25 * 1000);

	t113_set_pll_cpu(N);
	t113_delay_us(25 * 1000);

#if CPUSTYLE_T113
	t113_set_axi(0x03, 4, 2);
#elif CPUSTYLE_F133
	f133_set_axi(0x05, 2, 1);
#endif
	t113_delay_us(25 * 1000);
	t113_set_mbus();
	t113_delay_us(25 * 1000);
	t113_set_psi_ahb();
	t113_delay_us(25 * 1000);
	t113_set_apb0(UINT32_C(100) * 1000 * 1000);
	t113_delay_us(25 * 1000);
	t113_set_apb1(UINT32_C(300) * 1000 * 1000);
	t113_delay_us(25 * 1000);
#if CPUSTYLE_F133
	CCU->RISC_CFG_BGR_REG |= (UINT32_C(1) << 16) | (UINT32_C(1) << 0);
#endif
	t113_delay_us(25 * 1000);
}

void sysinit_boot_disconnect(void)
{
	{
		CCU->SMHC0_CLK_REG = 0;
		CCU->SMHC1_CLK_REG = 0;
		CCU->SMHC2_CLK_REG = 0;

		CCU->SMHC_BGR_REG = 0x0000FFFF;
		(void) CCU->SMHC_BGR_REG;
		CCU->SMHC_BGR_REG = 000000000;
		(void) CCU->SMHC_BGR_REG;
	}
	if (1)
	{
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 16);
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 20);
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);

		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 31);
		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);
	}
}

void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_t113_get_hosc_freq();
#if __CORTEX_A
	__set_CNTFRQ(f);
#endif
}

void sysinit_timestamp_initialize(void)
{
	const uint_fast32_t f = allwnr_t113_get_hosc_freq();
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

void sysinit_pll_initialize(int forced)
{
#if CPUSTYLE_F133
	allwnr_t113_pll_initialize(forced ? RV_PLL_CPU_N : 17);
#else
	allwnr_t113_pll_initialize(forced ? PLL_CPU_N : 17);
#endif
}

void TIMER0_IRQHandler(void)
{
	enum { IX = 0 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_elkeybundle();
	}
}

void TIMER1_IRQHandler(void)
{
	enum { IX = 1 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_systimerbundle();
	}
}

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	const unsigned ix = 1;
	TIMER->TMR [ix].CTRL_REG = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	TIMER->TMR [ix].INTV_VALUE_REG = value;
	TIMER->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |
		(UINT32_C(1) << 0) |
		0;

	while ((TIMER->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	TIMER->TMR [ix].CTRL_REG |= (UINT32_C(1) << 1);

	TIMER->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));

	arm_hardware_set_handler_system(TIMER1_IRQn, TIMER1_IRQHandler);
}

#if WITHELKEY
void hardware_elkey_timer_initialize(void)
{
	const unsigned ix = 0;
	TIMER->TMR[ix].CTRL_REG = 0;
	TIMER->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));
	arm_hardware_set_handler_overrealtime(TIMER0_IRQn, TIMER0_IRQHandler);
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	const unsigned ix = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	TIMER->TMR [ix].INTV_VALUE_REG = value;
	TIMER->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |
		(UINT32_C(1) << 0) |
		0;

	while ((TIMER->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	TIMER->TMR [ix].CTRL_REG |= UINT32_C(1) << 1;
}
#endif /* WITHELKEY */

#if (WITHDCDCFREQCTL || WITHBLPWMCTL)

#define PWMTICKSFREQ (allwnr_t113_get_apb0_freq() / 2)	/* Allwinner t113-s3 */

void dcdcsynctest(void)
{
#if defined (PWMTICKSFREQ)
	PRINTF("PWMTICKSFREQ=%u\n", (unsigned) PWMTICKSFREQ);
#endif
}

struct DCDCFREQ
{
	uint32_t dcdcdiv;
	uint32_t fmin;
	uint32_t fmax;
};

/* fsync=50000000, wflwidth=96000 */
/* number of dividers=84 42..125 */
/* Analyze up to 50 harmonics. */
#define BOARDDCDCSYNC 50000000 /* DCDC clock frequency */
static const struct DCDCFREQ dcdcfreqtable [] = {
        { 42 , 30000   , 1182000 , },   /* dcdc=1190476 Hz visible=no */
        { 45 , 1182000 , 1230000 , },   /* dcdc=1111111 Hz visible=no */
        { 43 , 1230000 , 1278000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 1278000 , 2334000 , },   /* dcdc=1190476 Hz visible=no */
        { 44 , 2334000 , 2382000 , },   /* dcdc=1136363 Hz visible=no */
        { 43 , 2382000 , 2430000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 2430000 , 3534000 , },   /* dcdc=1190476 Hz visible=no */
        { 44 , 3534000 , 3582000 , },   /* dcdc=1136363 Hz visible=no */
        { 43 , 3582000 , 3630000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 3630000 , 4734000 , },   /* dcdc=1190476 Hz visible=no */
        { 43 , 4734000 , 4830000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 4830000 , 5934000 , },   /* dcdc=1190476 Hz visible=no */
        { 43 , 5934000 , 6030000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 6030000 , 7134000 , },   /* dcdc=1190476 Hz visible=no */
        { 43 , 7134000 , 7230000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 7230000 , 8286000 , },   /* dcdc=1190476 Hz visible=no */
        { 43 , 8286000 , 8382000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 8382000 , 9486000 , },   /* dcdc=1190476 Hz visible=no */
        { 43 , 9486000 , 9582000 , },   /* dcdc=1162790 Hz visible=no */
        { 42 , 9582000 , 10686000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 10686000, 10782000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 10782000, 11886000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 11886000, 11982000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 11982000, 13086000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 13086000, 13182000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 13182000, 14238000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 14238000, 14334000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 14334000, 15438000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 15438000, 15534000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 15534000, 16638000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 16638000, 16734000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 16734000, 17838000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 17838000, 17934000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 17934000, 19038000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 19038000, 19134000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 19134000, 20238000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 20238000, 20334000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 20334000, 21390000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 21390000, 21486000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 21486000, 22590000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 22590000, 22686000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 22686000, 23790000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 23790000, 23886000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 23886000, 24990000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 24990000, 25086000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 25086000, 26190000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 26190000, 26286000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 26286000, 27342000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 27342000, 27438000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 27438000, 28542000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 28542000, 28638000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 28638000, 29742000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 29742000, 29838000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 29838000, 30942000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 30942000, 31038000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 31038000, 32142000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 32142000, 32238000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 32238000, 33294000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 33294000, 33390000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 33390000, 34494000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 34494000, 34590000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 34590000, 35694000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 35694000, 35790000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 35790000, 36894000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 36894000, 36990000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 36990000, 38094000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 38094000, 38190000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 38190000, 39246000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 39246000, 39342000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 39342000, 40446000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 40446000, 40542000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 40542000, 41646000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 41646000, 41742000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 41742000, 42846000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 42846000, 42942000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 42942000, 44046000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 44046000, 44142000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 44142000, 45198000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 45198000, 45294000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 45294000, 46398000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 46398000, 46494000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 46494000, 47598000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 47598000, 47646000, },   /* dcdc=1162790 Hz visible=no */
        { 44 , 47646000, 47694000, },   /* dcdc=1136363 Hz visible=no */
        { 42 , 47694000, 48798000, },   /* dcdc=1190476 Hz visible=no */
        { 44 , 48798000, 48846000, },   /* dcdc=1136363 Hz visible=no */
        { 46 , 48846000, 48894000, },   /* dcdc=1086956 Hz visible=no */
        { 42 , 48894000, 49998000, },   /* dcdc=1190476 Hz visible=no */
        { 50 , 49998000, 50094000, },   /* dcdc=1000000 Hz visible=no */
        { 42 , 50094000, 51150000, },   /* dcdc=1190476 Hz visible=no */
        { 46 , 51150000, 51198000, },   /* dcdc=1086956 Hz visible=no */
        { 44 , 51198000, 51246000, },   /* dcdc=1136363 Hz visible=no */
        { 42 , 51246000, 52350000, },   /* dcdc=1190476 Hz visible=no */
        { 44 , 52350000, 52398000, },   /* dcdc=1136363 Hz visible=no */
        { 43 , 52398000, 52446000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 52446000, 53550000, },   /* dcdc=1190476 Hz visible=no */
        { 43 , 53550000, 53646000, },   /* dcdc=1162790 Hz visible=no */
        { 42 , 53646000, 54000000, },   /* dcdc=1190476 Hz visible=no */
};

#if WITHDCDCFREQCTL
uint_fast32_t
hardware_dcdc_calcdivider(
	uint_fast32_t freq
	)
{
	uint_fast8_t high = ARRAY_SIZE(dcdcfreqtable);
	uint_fast8_t low = 0;
	uint_fast8_t middle = 0;

	while (low < high)
	{
		middle = (high - low) / 2 + low;
		if (freq < dcdcfreqtable [middle].fmin)
			low = middle + 1;
		else if (freq >= dcdcfreqtable [middle].fmax)
			high = middle;
		else
			goto found;
	}

found:
	return dcdcfreqtable [middle].dcdcdiv;
}
#endif /* WITHDCDCFREQCTL */

void hardware_dcdcfreq_pwm_initialize(unsigned pwmch)
{
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(allwnr_t113_get_apb0_freq(), PWMTICKSFREQ), ALLWNR_PWM_WIDTH, ALLWNR_PWM_TAPS, & value, 1);
	CCU->PWM_BGR_REG |= (UINT32_C(1) << 0);
	CCU->PWM_BGR_REG |= (UINT32_C(1) << 16);
	PWM->PCGR |= (UINT32_C(1) << (0 + pwmch));
	PWM->PCCR [pwmch / 2] = (PWM->PCCR [pwmch / 2] & ~ ((0x03u << 7) | (0x0Fu << 0))) |
		0x01 * (UINT32_C(1) << 7) |
		(1 << prei) * (UINT32_C(1) << 0) |
		0;
	PWM->CH [pwmch].PCR = (PWM->CH [pwmch].PCR & ~ ((UINT32_C(0xFF) << 0) | (UINT32_C(1) << 9))) |
		0 * (UINT32_C(1) << 9) |
		value * (UINT32_C(1) << 0) |
		0;
}

void hardware_dcdcfreq_pwm_setdiv(unsigned pwmch, uint_fast32_t cycle)
{
	PWM->PER |= (UINT32_C(1) << (0 + pwmch));
	PWM->CH [pwmch].PPR =
		(cycle - 1) * (UINT32_C(1) << 16) |
		(cycle / 2) * (UINT32_C(1) << 0) |
		0;
	if (local_wait32mask(& PWM->CH [pwmch].PCR, (UINT32_C(1) << 11), 0 * (UINT32_C(1) << 11), 100))
		TP();
}

void hardware_bl_pwm_set_duty(unsigned pwmch, uint_fast32_t freq, uint_fast32_t d)
{
	const unsigned cycle = calcdivround2(PWMTICKSFREQ, freq);
	const unsigned duty = cycle - cycle * d / BOARD_PWM_DUTY_MAX;
	PWM->PER |= (UINT32_C(1) << (0 + pwmch));
	PWM->CH [pwmch].PPR =
		(cycle - 1) * (UINT32_C(1) << 16) |
		(duty) * (UINT32_C(1) << 0) |
		0;
	if (local_wait32mask(& PWM->CH [pwmch].PCR, (UINT32_C(1) << 11), 0 * (UINT32_C(1) << 11), 100))
		TP();
}

#endif /* (WITHDCDCFREQCTL || WITHBLPWMCTL) */

#endif /* CPUSTYLE_T113 || CPUSTYLE_F133 */
