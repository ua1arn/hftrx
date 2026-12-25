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

#if CPUSTYLE_T507

static void set_t507_axi_sel(unsigned sel, unsigned APBdiv, unsigned AXIdiv)
{
	CCU->CPUX_AXI_CFG_REG = (CCU->CPUX_AXI_CFG_REG & ~ (UINT32_C(0x07) << 24) & ~ (UINT32_C(0x03) << 8) & ~ (UINT32_C(0x03) << 0)) |
		sel * (UINT32_C(1) << 24) |
		(APBdiv - 1) * (UINT32_C(1) << 8) |
		(AXIdiv - 1) * (UINT32_C(1) << 0) |
		0;
}

static void set_t507_pll_cpux(unsigned N, unsigned Ppow)
{
	CCU->PLL_CPUX_CTRL_REG &= ~ (UINT32_C(1) << 31);
	while ((CCU->PLL_CPUX_CTRL_REG & (UINT32_C(1) << 31)) != 0)
		;
	CCU->PLL_CPUX_CTRL_REG = (CCU->PLL_CPUX_CTRL_REG & ~ (UINT32_C(0xFF) << 8) & ~ (UINT32_C(0x03) << 16)) |
		(N - 1) * (UINT32_C(1) << 8) |
		Ppow * (UINT32_C(1) << 16) |
		0;
	CCU->PLL_CPUX_CTRL_REG |= (UINT32_C(1) << 31) | (UINT32_C(1) << 29);
	while ((CCU->PLL_CPUX_CTRL_REG & (UINT32_C(1) << 28)) == 0)
		;
}

void allwnr_t507_module_pll_spr(volatile uint32_t * ctrlreg, volatile uint32_t * pat0)
{
	if (1)
	{
		* pat0 = 0x00;
		* pat0 |= (UINT32_C(1) << 31);
		* pat0 |= 1 * (UINT32_C(1) << 29);
		* pat0 |= 1 * (UINT32_C(1) << 20);
		* ctrlreg |= (UINT32_C(1) << 24);
	}
	else
	{
		* pat0 = 0x00;
		* ctrlreg &= ~ (UINT32_C(1) << 24);
	}
}

void allwnr_t507_module_pll_enable(volatile uint32_t * ctrlreg, unsigned N)
{
	* ctrlreg &= ~ (UINT32_C(1) << 31);
	* ctrlreg &= ~ (UINT32_C(1) << 29);
	* ctrlreg &= ~ (UINT32_C(1) << 27);
	{
		* ctrlreg = (* ctrlreg & ~ (UINT32_C(0xFF) << 8)) | (((N - 1) & UINT32_C(0xFF)) << 8);
		* ctrlreg |= (UINT32_C(1) << 31);
		* ctrlreg |= (UINT32_C(1) << 27);
		* ctrlreg |= (UINT32_C(1) << 29);
		while (! (* ctrlreg & (UINT32_C(1) << 28)))
			;
		* ctrlreg &= ~ (UINT32_C(1) << 29);
	}
}

uint_fast32_t allwnr_t507_get_hosc_freq(void)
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

uint_fast32_t allwnr_t507_get_rc16m_freq(void)
{
	return HARDWARE_CLK16M_RC_FREQ;
}

uint_fast32_t allwnr_t507_get_losc_freq(void)
{
	const uint_fast32_t reg = RTC->F32K_FANOUT_GATING_REG;
	switch ((reg >> 0) & 0x01)
	{
	default:
	case 0x00:
		return allwnr_t507_get_rc16m_freq() / 512;
	case 0x01:
		return LSEFREQ;
	}
}

uint_fast32_t allwnr_t507_get_rtc32k_freq(void) { return allwnr_t507_get_losc_freq(); }
uint_fast32_t allwnr_t507_get_rtc_freq(void) { return LSEFREQ; }
uint_fast32_t allwnr_t507_get_lradc_freq(void) { return allwnr_t507_get_rtc32k_freq(); }

uint_fast64_t allwnr_t507_get_pll_cpux_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_CPUX_CTRL_REG;
	const uint_fast32_t P = UINT32_C(1) << ((pllreg >> 16) & 0x03);
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / P;
}

uint_fast64_t allwnr_t507_get_pll_ddr0_x2_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DDR0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_ddr1_x2_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DDR1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_peri0_x2_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_peri1_x2_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_gpu0_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_GPU0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_video0_x4_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / M;
}

uint_fast64_t allwnr_t507_get_pll_video1_x4_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / M;
}

uint_fast64_t allwnr_t507_get_pll_video2_x4_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO2_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / M;
}

uint_fast32_t allwnr_t507_get_pll_video0_x1_freq(void) { return allwnr_t507_get_pll_video0_x4_freq() / 4; }
uint_fast32_t allwnr_t507_get_pll_video1_x1_freq(void) { return allwnr_t507_get_pll_video1_x4_freq() / 4; }
uint_fast32_t allwnr_t507_get_pll_video2_x1_freq(void) { return allwnr_t507_get_pll_video2_x4_freq() / 4; }

uint_fast64_t allwnr_t507_get_pll_ve_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VE_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_de_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DE_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_csi_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_CSI_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / (M0 * M1);
}

uint_fast64_t allwnr_t507_get_pll_audio_hs_freq(void)
{
	enum { FRACBITS = 17, FRACMASK = (UINT32_C(1) << FRACBITS) - 1 };
	const uint_fast32_t pllreg = CCU->PLL_AUDIO_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	if (CCU->PLL_AUDIO_PAT1_CTRL_REG & (UINT32_C(1) << 20))
	{
		const uint_fast32_t pat1 = CCU->PLL_AUDIO_PAT1_CTRL_REG;
		const uint_fast32_t FRAC_IN = ((pat1 >> 0) & FRACMASK);
		const uint_fast64_t NFRAC = ((uint_fast64_t) N << FRACBITS) + FRAC_IN;
		return ((allwnr_t507_get_hosc_freq() * NFRAC) >> FRACBITS) / M1;
	}
	else
	{
		return (uint_fast64_t) allwnr_t507_get_hosc_freq() * N / M1;
	}
}

uint_fast32_t allwnr_t507_get_pll_audio_4x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_AUDIO_CTRL_REG;
	const uint_fast32_t P = UINT32_C(1) + ((pllreg >> 16) & 0x3F);
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 0) & 0x01);
	return (uint_fast64_t) allwnr_t507_get_pll_audio_hs_freq() / M0 / P;
}

uint_fast64_t allwnr_t507_get_pll_peri0_x1_freq(void) { return allwnr_t507_get_pll_peri0_x2_freq() / 2; }
uint_fast64_t allwnr_t507_get_pll_peri1_x1_freq(void) { return allwnr_t507_get_pll_peri1_x2_freq() / 2; }
uint_fast64_t allwnr_t507_get_pll_ddr0_freq(void) { return allwnr_t507_get_pll_ddr0_x2_freq() / 2; }
uint_fast64_t allwnr_t507_get_pll_ddr1_freq(void) { return allwnr_t507_get_pll_ddr1_x2_freq() / 2; }

uint_fast32_t allwnr_t507_get_cpux_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq();
	case 0x01: return allwnr_t507_get_rtc32k_freq();
	case 0x02: return allwnr_t507_get_rc16m_freq();
	case 0x03: return allwnr_t507_get_pll_cpux_freq();
	case 0x04: return allwnr_t507_get_pll_peri0_x1_freq();
	}
}

uint_fast32_t allwnr_t507_get_axi_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	return allwnr_t507_get_cpux_freq() / M;
}

uint_fast32_t allwnr_t507_get_apb_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x03);
	return allwnr_t507_get_cpux_freq() / N;
}

uint_fast32_t allwnr_t507_get_psi_ahb1_ahb2_freq(void)
{
	const uint_fast32_t clkreg = CCU->PSI_AHB1_AHB2_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	const uint_fast32_t divider = N * M;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / divider;
	case 0x01: return allwnr_t507_get_rtc32k_freq() / divider;
	case 0x02: return allwnr_t507_get_rc16m_freq() / divider;
	case 0x03: return allwnr_t507_get_pll_peri0_x1_freq() / divider;
	}
}

uint_fast32_t allwnr_t507_get_ahb3_freq(void)
{
	const uint_fast32_t clkreg = CCU->AHB3_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	const uint_fast32_t divider = N * M;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / divider;
	case 0x01: return allwnr_t507_get_rtc32k_freq() / divider;
	case 0x02: return allwnr_t507_get_psi_ahb1_ahb2_freq() / divider;
	case 0x03: return allwnr_t507_get_pll_peri0_x1_freq() / divider;
	}
}

uint_fast32_t allwnr_t507_get_ahbs_freq(void)
{
	const uint_fast32_t clkreg = PRCM->CPUS_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / N;
	case 0x01: return allwnr_t507_get_rtc32k_freq() / N;
	case 0x02: return allwnr_t507_get_rc16m_freq() / N;
	case 0x03: return allwnr_t507_get_pll_peri0_x1_freq() / (M * N);
	}
}

uint_fast32_t allwnr_t507_get_apb1_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB1_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	const uint_fast32_t divider = N * M;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / divider;
	case 0x01: return allwnr_t507_get_rtc32k_freq() / divider;
	case 0x02: return allwnr_t507_get_psi_ahb1_ahb2_freq() / divider;
	case 0x03: return allwnr_t507_get_pll_peri0_x1_freq() / divider;
	}
}

uint_fast32_t allwnr_t507_get_apb2_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB2_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	const uint_fast32_t divider = N * M;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / divider;
	case 0x01: return allwnr_t507_get_rtc32k_freq() / divider;
	case 0x02: return allwnr_t507_get_psi_ahb1_ahb2_freq() / divider;
	case 0x03: return allwnr_t507_get_pll_peri0_x1_freq() / divider;
	}
}

uint_fast32_t allwnr_t507_get_apbs1_freq(void)
{
	const uint_fast32_t clkreg = PRCM->APBS1_CFG_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	return allwnr_t507_get_ahbs_freq() / M;
}

uint_fast32_t allwnr_t507_get_mbus_freq(void)
{
	const uint_fast32_t clkreg = CCU->MBUS_CFG_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x07);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / M;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / M;
	case 0x02: return allwnr_t507_get_pll_ddr0_freq() / M;
	case 0x03: return allwnr_t507_get_pll_ddr1_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_de_freq(void)
{
	const uint_fast32_t clkreg = CCU->DE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_de_freq() / M;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_di_freq(void)
{
	const uint_fast32_t clkreg = CCU->DI_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_de_freq() / M;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_g2d_freq(void)
{
	const uint_fast32_t clkreg = CCU->G2D_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x01)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_de_freq() / M;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_ce_freq(void)
{
	const uint_fast32_t clkreg = CCU->CE_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t divider = N * M;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / divider;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / divider;
	}
}

uint_fast32_t allwnr_t507_get_ve_freq(void)
{
	const uint_fast32_t clkreg = CCU->VE_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_ve_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_avs_freq(void) { return allwnr_t507_get_hosc_freq(); }
uint_fast32_t allwnr_t507_get_pll_audio_2x_freq(void) { return allwnr_t507_get_pll_audio_4x_freq() / 2; }
uint_fast32_t allwnr_t507_get_pll_audio_1x_freq(void) { return allwnr_t507_get_pll_audio_4x_freq() / 4; }

uint_fast32_t allwnr_t507_get_ahub_freq(void)
{
	const uint_fast32_t clkreg = CCU->AUDIO_HUB_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_audio_1x_freq() / N;
	case 0x01: return allwnr_t507_get_pll_audio_2x_freq() / N;
	case 0x02: return allwnr_t507_get_pll_audio_4x_freq() / N;
	case 0x03: return allwnr_t507_get_pll_audio_hs_freq() / N;
	}
}

uint_fast32_t allwnr_t507_get_audio_codec_1x_freq(void)
{
	const uint_fast32_t clkreg = CCU->AUDIO_CODEC_1X_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_audio_1x_freq() / M;
	case 0x01: return allwnr_t507_get_pll_audio_2x_freq() / M;
	case 0x02: return allwnr_t507_get_pll_audio_4x_freq() / M;
	case 0x03: return allwnr_t507_get_pll_audio_hs_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_audio_codec_4x_freq(void)
{
	const uint_fast32_t clkreg = CCU->AUDIO_CODEC_4X_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_audio_1x_freq() / M;
	case 0x01: return allwnr_t507_get_pll_audio_2x_freq() / M;
	case 0x02: return allwnr_t507_get_pll_audio_4x_freq() / M;
	case 0x03: return allwnr_t507_get_pll_audio_hs_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_dram_freq(void)
{
	const uint_fast32_t clkreg = CCU->DRAM_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_ddr0_freq() / M;
	case 0x01: return allwnr_t507_get_pll_ddr1_freq() / M;
	}
}

uint_fast64_t allwnr_t507_get_tcon_lcd0_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON_LCD0_CLK_REG;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_video0_x1_freq();
	case 0x01: return allwnr_t507_get_pll_video0_x4_freq();
	case 0x02: return allwnr_t507_get_pll_video1_x1_freq();
	case 0x03: return allwnr_t507_get_pll_video1_x4_freq();
	}
}

uint_fast64_t allwnr_t507_get_tcon_lcd1_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON_LCD1_CLK_REG;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_video0_x1_freq();
	case 0x01: return allwnr_t507_get_pll_video0_x4_freq();
	case 0x02: return allwnr_t507_get_pll_video1_x1_freq();
	case 0x03: return allwnr_t507_get_pll_video1_x4_freq();
	}
}

uint_fast64_t allwnr_t507_get_tcon_tv0_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON_TV0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_video0_x4_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_video1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t507_get_pll_video1_x4_freq() / pgdiv;
	case 0x04: return allwnr_t507_get_pll_video2_x1_freq() / pgdiv;
	case 0x05: return allwnr_t507_get_pll_video2_x4_freq() / pgdiv;
	}
}

uint_fast64_t allwnr_t507_get_tcon_tv1_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON_TV1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_video0_x4_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_video1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t507_get_pll_video1_x4_freq() / pgdiv;
	case 0x04: return allwnr_t507_get_pll_video2_x1_freq() / pgdiv;
	case 0x05: return allwnr_t507_get_pll_video2_x4_freq() / pgdiv;
	}
}

uint_fast64_t allwnr_t507_get_hdmi0_freq(void)
{
	const uint_fast32_t clkreg = CCU->HDMI0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_video0_x4_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_video2_x1_freq() / pgdiv;
	case 0x03: return allwnr_t507_get_pll_video2_x4_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t507_get_hdmi_hdcp_freq(void)
{
	const uint_fast32_t clkreg = CCU->HDMI_HDCP_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_peri0_x1_freq() / M;
	case 0x01: return allwnr_t507_get_pll_peri1_x1_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_tve0_freq(void)
{
	const uint_fast32_t clkreg = CCU->TVE0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_video0_x1_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_video0_x4_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_video1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t507_get_pll_video1_x4_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t507_get_pll_peri_bak_freq(void)
{
	const uint_fast32_t clkreg = CCU->GPU_CLK1_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	return allwnr_t507_get_pll_peri0_x2_freq() / M;
}

uint_fast32_t allwnr_t507_get_gpu_freq(void)
{
	const uint_fast32_t clkreg = CCU->GPU_CLK0_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	switch ((clkreg >> 24) & 0x01)
	{
	default:
	case 0x00: return allwnr_t507_get_pll_gpu0_freq() / M;
	case 0x01: return allwnr_t507_get_pll_peri_bak_freq() / M;
	}
}

uint_fast32_t allwnr_t507_get_spi0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_peri0_x1_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_peri1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t507_get_pll_peri0_x2_freq() / pgdiv;
	case 0x04: return allwnr_t507_get_pll_peri1_x2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t507_get_spi1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_peri0_x1_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_peri1_x1_freq() / pgdiv;
	case 0x03: return allwnr_t507_get_pll_peri0_x2_freq() / pgdiv;
	case 0x04: return allwnr_t507_get_pll_peri1_x2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t507_get_uart_freq(void) { return allwnr_t507_get_apb2_freq(); }
uint_fast32_t allwnr_t507_get_twi_freq(void) { return allwnr_t507_get_apb2_freq(); }
uint_fast32_t allwnr_t507_get_s_twi_freq(void) { return allwnr_t507_get_apbs1_freq(); }

uint_fast32_t allwnr_t507_get_smhc0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_peri1_x2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t507_get_smhc1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_peri1_x2_freq() / pgdiv;
	}
}

uint_fast32_t allwnr_t507_get_smhc2_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC2_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	const uint_fast32_t pgdiv = M * N;
	switch ((clkreg >> 24) & 0x03)
	{
	default:
	case 0x00: return allwnr_t507_get_hosc_freq() / pgdiv;
	case 0x01: return allwnr_t507_get_pll_peri0_x2_freq() / pgdiv;
	case 0x02: return allwnr_t507_get_pll_peri1_x2_freq() / pgdiv;
	}
}

void sysinit_boot_disconnect(void)
{
	CCU->SMHC0_CLK_REG = 0;
	CCU->SMHC1_CLK_REG = 0;
	CCU->SMHC2_CLK_REG = 0;
	CCU->SMHC_BGR_REG = 0x0000FFFF;
	(void) CCU->SMHC_BGR_REG;
	CCU->SMHC_BGR_REG = 000000000;
	(void) CCU->SMHC_BGR_REG;
	HARDWARE_SDIO_HANGOFF();
	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);
	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);
	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 8);
}

void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_t507_get_hosc_freq();
#if defined(__aarch64__)
	__set_CNTFRQ_EL0(f);
#else
	__set_CNTFRQ(f);
#endif
}

void sysinit_timestamp_initialize(void)
{
	const uint_fast32_t f = allwnr_t507_get_hosc_freq();
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

void sysinit_pll_initialize(int forced)
{
	set_t507_axi_sel(0x00, 1, 1);
	CCU->PSI_AHB1_AHB2_CFG_REG = 0;
	CCU->APB2_CFG_REG = 0;
	PRCM->CPUS_CFG_REG = 0;
	PRCM->APBS1_CFG_REG = 0;

	allwnr_t507_module_pll_spr(& CCU->PLL_PERI0_CTRL_REG, & CCU->PLL_PERI0_PAT0_CTRL_REG);
	allwnr_t507_module_pll_enable(& CCU->PLL_PERI0_CTRL_REG, 50);

	allwnr_t507_module_pll_spr(& CCU->PLL_PERI1_CTRL_REG, & CCU->PLL_PERI1_PAT0_CTRL_REG);
	allwnr_t507_module_pll_enable(& CCU->PLL_PERI1_CTRL_REG, 50);

	if (forced)
	{
		const uint_fast32_t fCPU = (24u * PLL_CPU_N) >> PLL_CPU_P_POW;
		set_t507_pll_cpux(PLL_CPU_N, PLL_CPU_P_POW);
		unsigned apbDIV = 4;
		unsigned axiDIV = fCPU > 1200 ? 3 : 2;
		set_t507_axi_sel(0x03, apbDIV, axiDIV);
	}
	else
	{
		set_t507_pll_cpux(17, 0);
		unsigned apbDIV = 4;
		unsigned axiDIV = 2;
		set_t507_axi_sel(0x03, apbDIV, axiDIV);
	}

	CCU->PSI_AHB1_AHB2_CFG_REG = 0x03 * (UINT32_C(1) << 24) | (1) * (UINT32_C(1) << 8);
	CCU->APB2_CFG_REG = 0x03 * (UINT32_C(1) << 24) | (0) * (UINT32_C(1) << 8) | (3 - 1) * (UINT32_C(1) << 0);
	PRCM->CPUS_CFG_REG = 0x03 * (UINT32_C(1) << 24) | (0) * (UINT32_C(1) << 8) | (6 - 1) * (UINT32_C(1) << 0);
	PRCM->APBS1_CFG_REG = (4 - 1);
	CCU->MBUS_CFG_REG = (UINT32_C(1) << 31) | (UINT32_C(1) << 30) | 0x01 * (UINT32_C(1) << 24) | (3 - 1) * (UINT32_C(1) << 0);
	CCU->APB1_CFG_REG = 0x02 * (UINT32_C(1) << 24) | (0) * (UINT32_C(1) << 8) | (3 - 1) * (UINT32_C(1) << 0);

#if CPUSTYLE_H616
	CPU_SUBSYS_CTRL_H616->GENER_CTRL_REG1 &= ~ (UINT32_C(1) << 7);
	CPU_SUBSYS_CTRL_H616->GENER_CTRL_REG1 |= (UINT32_C(1) << 6);
#else
	C0_CPUX_CFG->C0_CTRL_REG0 &= ~ (UINT32_C(1) << 7);
	C0_CPUX_CFG->C0_CTRL_REG0 |= (UINT32_C(1) << 6);
#endif
}
// Таймер электронного ключа
// На практике - 60 WPM = 1 mS, 40 WPM = 1.5 mS
void TIMER0_IRQHandler(void)
{
	enum { IX = 0 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);	// TMR0_IRQ_PEND
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		// Таймер электронного ключа
		// 1/20 dot length interval timer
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
		// timebase
		spool_systimerbundle();	// При возможности вызываются столько раз, сколько произошло таймерных прерываний.
	}
}

// Инициализация таймера, вызывающего прерывания с частотой TICKS_FREQUENCY.
// Должо вызываться позже настройки ADC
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

#if (WITHDCDCFREQCTL || WITHBLPWMCTL)

// Note: The working clock of PWM is from APB1 or OSC24M.
#define PWMTICKSFREQ (allwnr_t507_get_apb1_freq())	/* Allwinner t507 / H616 */

void hardware_dcdcfreq_pwm_initialize(unsigned pwmch)
{
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(allwnr_t507_get_apb1_freq(), PWMTICKSFREQ), ALLWNR_PWM_WIDTH, ALLWNR_PWM_TAPS, & value, 1);
	CCU->PWM_BGR_REG |= (UINT32_C(1) << 0);	// PWM_GATING
	CCU->PWM_BGR_REG |= (UINT32_C(1) << 16);	// PWM_RST

	// 9.10.4.1 Configuring Clock
	//	Step 1 PWM gating: When using PWM, write 1 to PCGR[PWMx_CLK_GATING].
	const unsigned sel = 0x01;	// APB1
	PWM->PCCR [pwmch / 2] = 0;
	PWM->PCCR [pwmch / 2] |= sel * (UINT32_C(1) << 7);	// APB1
	PWM->PCCR [pwmch / 2] |= prei * (UINT32_C(1) << 0);	// PWM01_CLK_DIV_M
	PWM->PCCR [pwmch / 2] |= (UINT32_C(1) << 4);	/* PWM01_CLK_GATING */
	PWM->CH [pwmch].PCR = (PWM->CH [pwmch].PCR & ~ (UINT32_C(0xFF) << 0) & ~ (UINT32_C(1) << 9)) |
		0 * (UINT32_C(1) << 9) | /* PWM_MODE 0: Cycle mode */
		value * (UINT32_C(1) << 0) | /* PWM_PRESCAL_K */
		0;
}

void hardware_dcdcfreq_pwm_setdiv(unsigned pwmch, uint_fast32_t cycle)
{
	PWM->PER |= (UINT32_C(1) << (0 + pwmch));
	PWM->CH [pwmch].PPR =
		(cycle - 1) * (UINT32_C(1) << 16) |	/* PWM_ENTIRE_CYCLE */
		(cycle / 2) * (UINT32_C(1) << 0) |	/* PWM_ACT_CYCLE */
		0;
	// 0: PWM period register is ready to write
	if (local_wait32mask(& PWM->CH [pwmch].PCR, (UINT32_C(1) << 11), 0 * (UINT32_C(1) << 11), 100))
		TP();
}

// d: 0..BOARD_PWM_DUTY_MAX - требуемое заполнение выходного сигнала
void hardware_bl_pwm_set_duty(unsigned pwmch, uint_fast32_t freq, uint_fast32_t d)
{
	const unsigned cycle = calcdivround2(PWMTICKSFREQ, freq);
	const unsigned duty = cycle - cycle * d / BOARD_PWM_DUTY_MAX;
	PWM->PER |= (UINT32_C(1) << (0 + pwmch));
	PWM->CH [pwmch].PPR =
		(cycle - 1) * (UINT32_C(1) << 16) |	/* PWM_ENTIRE_CYCLE */
		(duty) * (UINT32_C(1) << 0) |	/* PWM_ACT_CYCLE */
		0;
	// 0: PWM period register is ready to write
	if (local_wait32mask(& PWM->CH [pwmch].PCR, (UINT32_C(1) << 11), 0 * (UINT32_C(1) << 11), 100))
		TP();
}

#endif /* (WITHDCDCFREQCTL || WITHBLPWMCTL) */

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
#if (WITHDCDCFREQCTL || WITHBLPWMCTL)

// Note: The working clock of PWM is from APB1 or OSC24M.
#define PWMTICKSFREQ (allwnr_t507_get_apb1_freq())	/* Allwinner t507 / H616 */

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

/* fsync=100000000, wflwidth=96000 */
/* number of dividers=168 83..250 */
/* Analyze up to 50 harmonics. */
#define BOARDDCDCSYNC 100000000 /* DCDC clock frequency */
static const struct DCDCFREQ dcdcfreqtable [] = {
        { 83 , 30000   , 1182000 , },   /* dcdc=1204819 Hz visible=no */
        { 89 , 1182000 , 1230000 , },   /* dcdc=1123595 Hz visible=no */
        { 85 , 1230000 , 1278000 , },   /* dcdc=1176470 Hz visible=no */
        { 83 , 1278000 , 2382000 , },   /* dcdc=1204819 Hz visible=no */
        { 86 , 2382000 , 2430000 , },   /* dcdc=1162790 Hz visible=no */
        { 84 , 2430000 , 2478000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 2478000 , 3582000 , },   /* dcdc=1204819 Hz visible=no */
        { 85 , 3582000 , 3630000 , },   /* dcdc=1176470 Hz visible=no */
        { 84 , 3630000 , 3678000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 3678000 , 4782000 , },   /* dcdc=1204819 Hz visible=no */
        { 85 , 4782000 , 4830000 , },   /* dcdc=1176470 Hz visible=no */
        { 84 , 4830000 , 4878000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 4878000 , 5982000 , },   /* dcdc=1204819 Hz visible=no */
        { 85 , 5982000 , 6030000 , },   /* dcdc=1176470 Hz visible=no */
        { 84 , 6030000 , 6078000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 6078000 , 7182000 , },   /* dcdc=1204819 Hz visible=no */
        { 85 , 7182000 , 7230000 , },   /* dcdc=1176470 Hz visible=no */
        { 84 , 7230000 , 7278000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 7278000 , 8430000 , },   /* dcdc=1204819 Hz visible=no */
        { 84 , 8430000 , 8526000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 8526000 , 9630000 , },   /* dcdc=1204819 Hz visible=no */
        { 84 , 9630000 , 9726000 , },   /* dcdc=1190476 Hz visible=no */
        { 83 , 9726000 , 10830000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 10830000, 10926000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 10926000, 12030000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 12030000, 12126000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 12126000, 13230000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 13230000, 13326000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 13326000, 14430000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 14430000, 14526000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 14526000, 15630000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 15630000, 15726000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 15726000, 16830000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 16830000, 16926000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 16926000, 18030000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 18030000, 18126000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 18126000, 19230000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 19230000, 19326000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 19326000, 20478000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 20478000, 20574000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 20574000, 21678000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 21678000, 21774000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 21774000, 22878000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 22878000, 22974000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 22974000, 24078000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 24078000, 24174000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 24174000, 25278000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 25278000, 25374000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 25374000, 26478000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 26478000, 26574000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 26574000, 27678000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 27678000, 27774000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 27774000, 28878000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 28878000, 28974000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 28974000, 30078000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 30078000, 30174000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 30174000, 31278000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 31278000, 31374000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 31374000, 32526000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 32526000, 32622000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 32622000, 33726000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 33726000, 33822000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 33822000, 34926000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 34926000, 35022000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 35022000, 36126000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 36126000, 36222000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 36222000, 37326000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 37326000, 37422000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 37422000, 38526000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 38526000, 38622000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 38622000, 39726000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 39726000, 39822000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 39822000, 40926000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 40926000, 41022000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 41022000, 42126000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 42126000, 42222000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 42222000, 43326000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 43326000, 43422000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 43422000, 44574000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 44574000, 44670000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 44670000, 45774000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 45774000, 45870000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 45870000, 46974000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 46974000, 47070000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 47070000, 48174000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 48174000, 48270000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 48270000, 49374000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 49374000, 49470000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 49470000, 50574000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 50574000, 50670000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 50670000, 51774000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 51774000, 51870000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 51870000, 52974000, },   /* dcdc=1204819 Hz visible=no */
        { 84 , 52974000, 53070000, },   /* dcdc=1190476 Hz visible=no */
        { 83 , 53070000, 54000000, },   /* dcdc=1204819 Hz visible=no */
};

#if WITHDCDCFREQCTL
/*
	получение делителя частоты для синхронизации DC-DC конверторов
	для исключения попадания в полосу обзора панорамы гармоник этой частоты.
*/
uint_fast32_t
hardware_dcdc_calcdivider(
	uint_fast32_t freq
	)
{
	uint_fast8_t high = ARRAY_SIZE(dcdcfreqtable);
	uint_fast8_t low = 0;
	uint_fast8_t middle = 0;	// результат поиска

	// Двоичный поиск
	while (low < high)
	{
		middle = (high - low) / 2 + low;
		if (freq < dcdcfreqtable [middle].fmin)	// нижняя граница не включается - для обеспечения формального попадания частоты DCO в рабочий диапазон
			low = middle + 1;
		else if (freq >= dcdcfreqtable [middle].fmax)
			high = middle;		// переходим к поиску в меньших индексах
		else
			goto found;
	}

found:
	return dcdcfreqtable [middle].dcdcdiv;
}
#endif /* WITHDCDCFREQCTL */

#endif /* (WITHDCDCFREQCTL || WITHBLPWMCTL) */

#endif /* CPUSTYLE_T507 */
