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

#if CPUSTYLE_A733

uint_fast32_t allwnr_a733_get_rc16M_freq(void)
{
	return 16 * 1000 * 1000;
}

uint_fast32_t allwnr_a733_get_hosc_freq(void)
{
	return WITHCPUXOSC;
}

uint_fast32_t allwnr_a733_get_rtc_32k_freq(void)
{
	return allwnr_a733_get_rc16M_freq() / 512;
}

uint_fast32_t allwnr_a733_get_dcxo_freq(void)
{
	const uint_fast32_t ctlreg = RTC->XO_CTRL0_REG;

	switch ((ctlreg >> 14) & 0x03)
	{
	default:
	case 0x00:
		return 24 * 1000 * 1000;
	case 0x01:
		return 19200 * 1000;
	case 0x02:
		return 26 * 1000 * 1000;
	case 0x03:
		return 24 * 1000 * 1000;
	}
}

uint_fast32_t allwnr_a733_get_pll_ref_freq(void)
{
	return allwnr_a733_get_dcxo_freq();
}

uint_fast32_t allwnr_a733_get_cpu_l_pll_freq(void)
{
	const uint_fast32_t pllreg = CPU_PLL_CFG->CPU_L_PLL_CTRL_REG;
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 20) & 0x03);
	const uint_fast32_t P = UINT32_C(1) + ((pllreg >> 16) & 0x0F);
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 0) & 0x0F);
	return allwnr_a733_get_pll_ref_freq() * N / P / (M0 * M1);
}

uint_fast32_t allwnr_a733_get_cpu_b_pll_freq(void)
{
	const uint_fast32_t pllreg = CPU_PLL_CFG->CPU_B_PLL_CTRL_REG;
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 20) & 0x03);
	const uint_fast32_t P = UINT32_C(1) + ((pllreg >> 16) & 0x0F);
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 0) & 0x0F);
	return allwnr_a733_get_pll_ref_freq() * N / P / (M0 * M1);
}

uint_fast32_t allwnr_a733_get_dsu_pll_freq(void)
{
	const uint_fast32_t pllreg = CPU_PLL_CFG->CPU_DSU_PLL_CTRL_REG;
	const uint_fast32_t M0 = UINT32_C(1) + ((pllreg >> 20) & 0x03);
	const uint_fast32_t P = UINT32_C(1) + ((pllreg >> 16) & 0x0F);
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 0) & 0x0F);
	return allwnr_a733_get_pll_ref_freq() * N / P / (M0 * M1);
}

uint_fast32_t allwnr_a733_get_pll_video0_4x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO0_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_pll_video1_4x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO1_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_pll_video2_4x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO2_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_pll_video0_3x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO0_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_pll_video1_3x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO1_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_pll_video2_3x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_VIDEO2_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_audio0pll4x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_AUDIO0_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 16) & 0x3F);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_audio1pll_div2_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_AUDIO1_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_audio1pll_div5_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_AUDIO1_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_pll_peri0_2x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_pll_peri1_2x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_pll_peri0_800M_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_pll_peri1_800M_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_pll_peri0_480M_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI0_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t P2 = UINT32_C(1) + ((pllreg >> 2) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P2);
}

uint_fast32_t allwnr_a733_get_pll_peri1_480M_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_PERI1_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((pllreg >> 8) & 0xFF);
	const uint_fast32_t P2 = UINT32_C(1) + ((pllreg >> 2) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_sysclk24M_freq() * N / (M1 * P2);
}

uint_fast32_t allwnr_a733_get_pll_de_3x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DE_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P1 = UINT32_C(1) + ((pllreg >> 16) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P1);
}

uint_fast32_t allwnr_a733_get_pll_de_4x_freq(void)
{
	const uint_fast32_t pllreg = CCU->PLL_DE_CTRL_REG;
	const uint_fast32_t N = (pllreg >> 8) & 0xFF;
	const uint_fast32_t P0 = UINT32_C(1) + ((pllreg >> 20) & 0x07);
	const uint_fast32_t M1 = UINT32_C(1) + ((pllreg >> 1) & 0x01);
	return allwnr_a733_get_dcxo_freq() * N / (M1 * P0);
}

uint_fast32_t allwnr_a733_get_pll_peri0_600M_freq(void) { return allwnr_a733_get_pll_peri0_2x_freq() / 2; }
uint_fast32_t allwnr_a733_get_pll_peri1_600M_freq(void) { return allwnr_a733_get_pll_peri1_2x_freq() / 2; }
uint_fast32_t allwnr_a733_get_pll_peri0_400M_freq(void) { return allwnr_a733_get_pll_peri0_2x_freq() / 3; }
uint_fast32_t allwnr_a733_get_pll_peri1_400M_freq(void) { return allwnr_a733_get_pll_peri1_2x_freq() / 3; }
uint_fast32_t allwnr_a733_get_pll_peri0_300M_freq(void) { return allwnr_a733_get_pll_peri0_600M_freq() / 2; }
uint_fast32_t allwnr_a733_get_pll_peri1_300M_freq(void) { return allwnr_a733_get_pll_peri1_600M_freq() / 2; }
uint_fast32_t allwnr_a733_get_pll_peri0_200M_freq(void) { return allwnr_a733_get_pll_peri0_400M_freq() / 2; }
uint_fast32_t allwnr_a733_get_pll_peri1_200M_freq(void) { return allwnr_a733_get_pll_peri1_400M_freq() / 2; }
uint_fast32_t allwnr_a733_get_pll_peri0_160M_freq(void) { return allwnr_a733_get_pll_peri0_480M_freq() / 3; }
uint_fast32_t allwnr_a733_get_pll_peri1_160M_freq(void) { return allwnr_a733_get_pll_peri1_480M_freq() / 3; }
uint_fast32_t allwnr_a733_get_pll_peri0_150M_freq(void) { return allwnr_a733_get_pll_peri0_300M_freq() / 2; }

uint_fast32_t allwnr_a733_get_cpux_L_freq(void) { return allwnr_a733_get_cpu_l_pll_freq(); }
uint_fast32_t allwnr_a733_get_cpux_B_freq(void) { return allwnr_a733_get_cpu_b_pll_freq(); }
uint_fast32_t allwnr_a733_get_dsu_freq(void) { return allwnr_a733_get_dsu_pll_freq(); }
uint_fast32_t allwnr_a733_get_cpus_freq(void) { return 24 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_ahb_freq(void) { return 200 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_apb0_freq(void) { return 100 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_apb1_freq(void) { return 100 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_ahbs_freq(void) { return 200 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_apbs0_freq(void) { return 100 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_apbs1_freq(void) { return 24 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_apb_uart_freq(void) { return 24 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_nsi_freq(void) { return 700 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_mbus_freq(void) { return 600 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_sysclk24M_freq(void) { return 24 * 1000 * 1000; }
uint_fast32_t allwnr_a733_get_uart_freq(void) { return allwnr_a733_get_apb_uart_freq(); }
uint_fast32_t allwnr_a733_get_twi_freq(void) { return allwnr_a733_get_apb1_freq(); }
uint_fast32_t allwnr_a733_get_s_twi_freq(void) { return allwnr_a733_get_apbs1_freq(); }
uint_fast32_t allwnr_a733_get_s_spi_freq(void) { return allwnr_a733_get_dcxo_freq(); }

uint_fast32_t allwnr_a733_get_spi0_src(unsigned sel)
{
	switch (sel)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq();
	case 0x01: return allwnr_a733_get_pll_peri0_300M_freq();
	case 0x02: return allwnr_a733_get_pll_peri0_200M_freq();
	case 0x03: return allwnr_a733_get_pll_peri1_300M_freq();
	case 0x04: return allwnr_a733_get_pll_peri1_200M_freq();
	case 0x05: return allwnr_a733_get_pll_peri0_480M_freq();
	case 0x06: return allwnr_a733_get_pll_peri1_480M_freq();
	case 0x07: return allwnr_a733_get_dcxo_freq();
	}
}

void allwnr_a733_set_spi0_src(uint_fast32_t sel)
{
	CCU->SPI0_CLK_REG = (CCU->SPI0_CLK_REG & ~ (UINT32_C(0x07) << 24)) | (sel << 24);
}

uint_fast32_t allwnr_a733_get_spi0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	return allwnr_a733_get_spi0_src((clkreg >> 24) & 0x07) / (N * M);
}

uint_fast32_t allwnr_a733_get_spi1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_300M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_200M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_300M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_200M_freq() / (N * M);
	case 0x05: return allwnr_a733_get_pll_peri0_480M_freq() / (N * M);
	case 0x06: return allwnr_a733_get_pll_peri1_480M_freq() / (N * M);
	case 0x07: return allwnr_a733_get_dcxo_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_spi2_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI2_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_300M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_200M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_300M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_200M_freq() / (N * M);
	case 0x05: return allwnr_a733_get_pll_peri0_480M_freq() / (N * M);
	case 0x06: return allwnr_a733_get_pll_peri1_480M_freq() / (N * M);
	case 0x07: return allwnr_a733_get_dcxo_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_spi3_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPI3_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_300M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_200M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_300M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_200M_freq() / (N * M);
	case 0x05: return allwnr_a733_get_pll_peri0_480M_freq() / (N * M);
	case 0x06: return allwnr_a733_get_pll_peri1_480M_freq() / (N * M);
	case 0x07: return allwnr_a733_get_dcxo_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_spif_freq(void)
{
	const uint_fast32_t clkreg = CCU->SPIF_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_400M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_300M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_400M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_300M_freq() / (N * M);
	case 0x05: return allwnr_a733_get_pll_peri0_160M_freq() / (N * M);
	case 0x06: return allwnr_a733_get_pll_peri1_160M_freq() / (N * M);
	case 0x07: return allwnr_a733_get_dcxo_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_smhc0_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC0_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_400M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_300M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_400M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_300M_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_smhc1_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC1_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_400M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_300M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_400M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_300M_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_smhc2_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC2_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_800M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_600M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_800M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_600M_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_smhc3_freq(void)
{
	const uint_fast32_t clkreg = CCU->SMHC3_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((clkreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	switch ((clkreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / (N * M);
	case 0x01: return allwnr_a733_get_pll_peri0_800M_freq() / (N * M);
	case 0x02: return allwnr_a733_get_pll_peri0_600M_freq() / (N * M);
	case 0x03: return allwnr_a733_get_pll_peri1_800M_freq() / (N * M);
	case 0x04: return allwnr_a733_get_pll_peri1_600M_freq() / (N * M);
	}
}

uint_fast32_t allwnr_a733_get_hdmi_tv_freq(void)
{
	const uint_fast32_t ctlreg = CCU->HDMI_TV_CLK_REG;
	const uint_fast32_t N = UINT32_C(1) + ((ctlreg >> 8) & 0x1F);
	const uint_fast32_t M = UINT32_C(1) + ((ctlreg >> 0) & 0x1F);
	switch ((ctlreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_pll_video0_4x_freq() / (M * N);
	case 0x01: return allwnr_a733_get_pll_video1_4x_freq() / (M * N);
	case 0x02: return allwnr_a733_get_pll_video2_4x_freq() / (M * N);
	case 0x03: return allwnr_a733_get_pll_peri0_2x_freq() / (M * N);
	}
}

uint_fast32_t allwnr_a733_get_v0_tconlcd0_freq(void)
{
	const uint_fast32_t ctlreg = CCU->VO0_TCONLCD0_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((ctlreg >> 0) & 0x1F);
	switch ((ctlreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_pll_video0_4x_freq() / M;
	case 0x01: return allwnr_a733_get_pll_video1_4x_freq() / M;
	case 0x02: return allwnr_a733_get_pll_video2_4x_freq() / M;
	case 0x03: return allwnr_a733_get_pll_peri0_2x_freq() / M;
	}
}

uint_fast32_t allwnr_a733_get_v0_tconlcd1_freq(void)
{
	const uint_fast32_t ctlreg = CCU->VO0_TCONLCD1_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((ctlreg >> 0) & 0x1F);
	switch ((ctlreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_pll_video0_4x_freq() / M;
	case 0x01: return allwnr_a733_get_pll_video1_4x_freq() / M;
	case 0x02: return allwnr_a733_get_pll_video2_4x_freq() / M;
	case 0x03: return allwnr_a733_get_pll_peri0_2x_freq() / M;
	}
}

uint_fast32_t allwnr_a733_get_tcon_dsi0_freq(void)
{
	const uint_fast32_t ctlreg = CCU->DSI0_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((ctlreg >> 0) & 0x1F);
	switch ((ctlreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / M;
	case 0x01: return allwnr_a733_get_pll_peri0_200M_freq() / M;
	case 0x02: return allwnr_a733_get_pll_peri0_150M_freq() / M;
	}
}

uint_fast32_t allwnr_a733_get_tcon_dsi1_freq(void)
{
	const uint_fast32_t ctlreg = CCU->DSI1_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((ctlreg >> 0) & 0x1F);
	switch ((ctlreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_sysclk24M_freq() / M;
	case 0x01: return allwnr_a733_get_pll_peri0_200M_freq() / M;
	case 0x02: return allwnr_a733_get_pll_peri0_150M_freq() / M;
	}
}

uint_fast32_t allwnr_a733_get_de0_freq(void)
{
	const uint_fast32_t ctlreg = CCU->DE0_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((ctlreg >> 0) & 0x1F);
	switch ((ctlreg >> 24) & 0x07)
	{
	default:
	case 0x00: return allwnr_a733_get_pll_de_3x_freq() / M;
	case 0x01: return allwnr_a733_get_pll_de_4x_freq() / M;
	case 0x02: return allwnr_a733_get_pll_peri0_480M_freq() / M;
	case 0x03: return allwnr_a733_get_pll_peri0_400M_freq() / M;
	case 0x04: return allwnr_a733_get_pll_peri0_300M_freq() / M;
	case 0x05: return allwnr_a733_get_pll_video0_4x_freq() / M;
	case 0x06: return allwnr_a733_get_pll_video2_4x_freq() / M;
	}
}

void sysinit_boot_disconnect(void)
{
	CCU->USB0_BGR_REG = 0;
	CCU->USB1_BGR_REG = 0;
	CCU->USB2_BGR_REG = 0;

	CCU->SMHC0_BGR_REG = 0;
	CCU->SMHC1_BGR_REG = 0;
	CCU->SMHC2_BGR_REG = 0;
	CCU->SMHC3_BGR_REG = 0;
}

static uint32_t read32(const volatile uint32_t * addr)
{
	return * addr;
}

static void write32(volatile uint32_t * addr, uint32_t value)
{
	* addr = value;
}

#define clrsetbits_le32(addr, clear, set) write32((addr), (read32(addr) & ~(clear)) | (set))
#define setbits_le32(addr, set) write32((addr), read32(addr) | (set))
#define clrbits_le32(addr, clear) write32((addr), read32(addr) & ~(clear))

#define PLL_CPU_CTRL_REG_PLL_EN_OFFSET 31
#define PLL_CPU_CTRL_REG_PLL_LDO_EN_OFFSET 30
#define PLL_CPU_CTRL_REG_LOCK_ENABLE_OFFSET 29
#define PLL_CPU_CTRL_REG_PLL_OUTPUT_GATE_OFFSET 27
#define PLL_CPU_CTRL_REG_PLL_UPDATE_OFFSET 26
#define PLL_CPU_CTRL_REG_PLL_LOCK_OFFSET 28

#ifdef BIT
	#undef BIT
	#define BIT(n) (UINT32_C(1) << (n))
#else
	#define BIT(n) (UINT32_C(1) << (n))
#endif

static void
a733_enable_pll(volatile uint32_t * ctrlreg, uint32_t m0, uint32_t n, uint32_t m1, uint32_t p)
{
	uint32_t reg_val;

	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_LDO_EN_OFFSET));
	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_OUTPUT_GATE_OFFSET));

	reg_val = read32(ctrlreg);
	reg_val &= ~((0x3 << 20) | (0xf << 16) | (0xff << 8) | (0xf << 0));
	reg_val |= ((m0 << 20) | (p << 16) | (n << 8) | (m1 << 0));
	write32(ctrlreg, reg_val);

	local_delay_us(20);

	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_EN_OFFSET));
	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_LOCK_ENABLE_OFFSET));
	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_UPDATE_OFFSET));
	while (read32(ctrlreg) & BIT(PLL_CPU_CTRL_REG_PLL_UPDATE_OFFSET))
		;

	for (int i = 0; i < 3; i++) {
		while (!(read32(ctrlreg) & BIT(PLL_CPU_CTRL_REG_PLL_LOCK_OFFSET)))
			;
		local_delay_us(5);
	}
	local_delay_us(20);
}

static void
a733_set_pll(volatile uint32_t * ctrlreg, uint32_t m0, uint32_t n, uint32_t m1, uint32_t p)
{
	uint32_t reg_val;

	clrbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_OUTPUT_GATE_OFFSET) | BIT(PLL_CPU_CTRL_REG_LOCK_ENABLE_OFFSET));
	reg_val = read32(ctrlreg);
	reg_val &= ~((0x3 << 20) | (0xf << 16) | (0xff << 8) | (0xf << 0));
	reg_val |= ((m0 << 20) | (p << 16) | (n << 8) | (m1 << 0));
	write32(ctrlreg, reg_val);

	local_delay_us(20);

	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_LOCK_ENABLE_OFFSET));
	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_UPDATE_OFFSET));
	while (read32(ctrlreg) & BIT(PLL_CPU_CTRL_REG_PLL_UPDATE_OFFSET))
		;

	for (int i = 0; i < 3; i++) {
		while (!(read32(ctrlreg) & BIT(PLL_CPU_CTRL_REG_PLL_LOCK_OFFSET)))
			;
		local_delay_us(5);
	}
	local_delay_us(20);

	setbits_le32(ctrlreg, BIT(PLL_CPU_CTRL_REG_PLL_OUTPUT_GATE_OFFSET));
	local_delay_us(20);
}

#define sunxi_clk_get_hosc_type() 26
#define CPU_PLL_FACTOR_N_24M(x) calcdivround2((x), sunxi_clk_get_hosc_type())

static void a733_set_pll_cpux_axi(void)
{
	const unsigned cpuLfreq = CPUL_FREQ_MHz;
	const unsigned cpuBfreq = CPUB_FREQ_MHz;
	const unsigned dsufreq = (sunxi_clk_get_hosc_type() == 24) ? 744 : 780;

	{
		a733_enable_pll(& CPU_PLL_CFG->CPU_L_PLL_CTRL_REG, 0x0, CPU_PLL_FACTOR_N_24M(480), 0x0, 0x0);
		clrsetbits_le32(& CPU_PLL_CFG->CPU_L_PLL_CLK_REG,
			(0x07 << 24) | (0x03 << 16),
			(0x00 << 24) | (0x00 << 16)
			);
		a733_set_pll(& CPU_PLL_CFG->CPU_L_PLL_CTRL_REG, 0x0, CPU_PLL_FACTOR_N_24M(cpuLfreq), 0x0, 0x0);
		local_delay_us(20);
		clrsetbits_le32(& CPU_PLL_CFG->CPU_L_PLL_CLK_REG,
			(0x07 << 24) | (0x03 << 16),
			(0x03 << 24) | (0x00 << 16)
			);
	}

	{
		a733_enable_pll(& CPU_PLL_CFG->CPU_B_PLL_CTRL_REG, 0x0, CPU_PLL_FACTOR_N_24M(480), 0x0, 0x0);
		clrsetbits_le32(& CPU_PLL_CFG->CPU_B_PLL_CLK_REG,
			(0x07 << 24) | (0x03 << 16),
			(0x00 << 24) | (0x00 << 16)
			);
		a733_set_pll(& CPU_PLL_CFG->CPU_B_PLL_CTRL_REG, 0x0, CPU_PLL_FACTOR_N_24M(cpuBfreq), 0x0, 0x0);
		local_delay_us(20);
		clrsetbits_le32(& CPU_PLL_CFG->CPU_B_PLL_CLK_REG,
			(0x07 << 24) | (0x03 << 16),
			(0x03 << 24) | (0x00 << 16)
			);
	}

	{
		a733_enable_pll(& CPU_PLL_CFG->CPU_DSU_PLL_CTRL_REG, 0x0, CPU_PLL_FACTOR_N_24M(480), 0x0, 0x0);
		clrsetbits_le32(& CPU_PLL_CFG->CPU_DSU_PLL_CLK_REG,
			(0x07 << 24) | (0x03 << 16),
			(0x00 << 24) | (0x00 << 16)
			);
		a733_set_pll(& CPU_PLL_CFG->CPU_DSU_PLL_CTRL_REG, 0x0, CPU_PLL_FACTOR_N_24M(dsufreq), 0x0, 0x0);
		local_delay_us(20);
		clrsetbits_le32(& CPU_PLL_CFG->CPU_DSU_PLL_CLK_REG,
			(0x07 << 24) | (0x03 << 16),
			(0x03 << 24) | (0x00 << 16)
			);
	}
}

static void a733_ccu_pll_enable(volatile uint32_t * reg)
{
	* reg |= (UINT32_C(1) << 30);
	local_delay_us(1 * 1000);
	* reg |= (UINT32_C(1) << 27);
	* reg |= (UINT32_C(1) << 26);
	* reg |= (UINT32_C(1) << 25);

	* reg |= (UINT32_C(1) << 31);
	local_delay_us(1 * 1000);
	* reg |= (UINT32_C(1) << 29);
	while ((* reg & (UINT32_C(1) << 28)) == 0)
		;
	local_delay_us(20 * 1000);
}

void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_a733_get_dcxo_freq();
#if defined(__aarch64__)
	__set_CNTFRQ_EL0(f);
#else
	__set_CNTFRQ(f);
#endif
}

void sysinit_timestamp_initialize(void)
{
	const uint_fast32_t f = allwnr_a733_get_sysclk24M_freq();
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

void sysinit_pll_initialize(int forced)
{
	(void) forced;
	a733_set_pll_cpux_axi();

	a733_ccu_pll_enable(& CCU->PLL_PERI0_CTRL_REG);
	a733_ccu_pll_enable(& CCU->PLL_PERI1_CTRL_REG);
	a733_ccu_pll_enable(& CCU->PLL_DE_CTRL_REG);
	a733_ccu_pll_enable(& CCU->PLL_VIDEO0_CTRL_REG);
	a733_ccu_pll_enable(& CCU->PLL_VIDEO1_CTRL_REG);
	a733_ccu_pll_enable(& CCU->PLL_VIDEO2_CTRL_REG);
}

void TIMER1_0_IRQHandler(void)
{
	enum { IX = 0 };
	const uint_fast32_t st = Timer1_CPUX->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);
	Timer1_CPUX->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_elkeybundle();
	}
}

void TIMER1_1_IRQHandler(void)
{
	enum { IX = 1 };
	const uint_fast32_t st = Timer1_CPUX->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);
	Timer1_CPUX->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_systimerbundle();
	}
}

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	const unsigned ix = 1;
	Timer1_CPUX->TMR [ix].CTRL_REG = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	Timer1_CPUX->TMR [ix].INTV_VALUE_REG = value;
	Timer1_CPUX->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |
		(UINT32_C(1) << 0) |
		0;

	while ((Timer1_CPUX->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	Timer1_CPUX->TMR [ix].CTRL_REG |= (UINT32_C(1) << 1);

	Timer1_CPUX->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));

	arm_hardware_set_handler_system(TIMER1_1_IRQn, TIMER1_1_IRQHandler);
}

#if WITHELKEY
void hardware_elkey_timer_initialize(void)
{
	const unsigned ix = 0;
	Timer1_CPUX->TMR[ix].CTRL_REG = 0;
	Timer1_CPUX->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));
	arm_hardware_set_handler_overrealtime(TIMER1_0_IRQn, TIMER1_0_IRQHandler);
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	const unsigned ix = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	Timer1_CPUX->TMR [ix].INTV_VALUE_REG = value;
	Timer1_CPUX->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |
		(UINT32_C(1) << 0) |
		0;

	while ((Timer1_CPUX->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	Timer1_CPUX->TMR [ix].CTRL_REG |= UINT32_C(1) << 1;
}
#endif /* WITHELKEY */

#if (WITHDCDCFREQCTL || WITHBLPWMCTL)
#define PWMTICKSFREQ (24000000)	/* Allwinner A733 */
#define PWM PWM0

void hardware_dcdcfreq_pwm_initialize(unsigned pwmch)
{
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(allwnr_a733_get_apb1_freq(), PWMTICKSFREQ / 2), ALLWNR_PWM_WIDTH, ALLWNR_PWM_TAPS, & value, 1);

	CCU->PWM0_BGR_REG |= (UINT32_C(1) << 0);
	CCU->PWM0_BGR_REG |= (UINT32_C(1) << 16);

	const unsigned sel = 0x01;
	PWM0->PCCR [pwmch / 2] = 0;
	PWM0->PCCR [pwmch / 2] |= sel * (UINT32_C(1) << 7);
	PWM0->PCCR [pwmch / 2] |= prei * (UINT32_C(1) << 0);
	PWM0->CH [pwmch].PCR =
		0 * (UINT32_C(1) << 9) |
		value * (UINT32_C(1) << 0) |
		0;
	PWM0->PCGR |= (UINT32_C(1) << pwmch);
	PWM0->CER &= ~ (UINT32_C(1) << pwmch);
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

#endif /* CPUSTYLE_A733 */
