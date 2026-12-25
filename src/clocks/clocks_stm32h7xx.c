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

#if CPUSTYLE_STM32H7XX

// HAL data
//uint32_t SystemCoreClock = 64000000;
uint32_t SystemD2Clock = 64000000;
const  uint8_t D1CorePrescTable[16] = {0, 0, 0, 0, 1, 2, 3, 4, 1, 2, 3, 4, 6, 7, 8, 9};

/* частоты, подающиеся на периферию */
//#define	PCLK1_FREQ (CPU_FREQ / 4)	// 42 MHz PCLK1 frequency
//#define	PCLK1_TIMERS_FREQ (CPU_FREQ / 2)	// 42 MHz PCLK1 frequency
//#define	PCLK2_FREQ (CPU_FREQ / 4)	// 84 MHz PCLK2 frequency
//#define	PCLK2_TIMERS_FREQ (CPU_FREQ / 2)	// 84 MHz PCLK2 frequency

#define BOARD_ADC_FREQ (stm32h7xx_get_adc_freq())

// See Table 8. Register boundary addresses
#define BOARD_TIM3_FREQ 	(stm32h7xx_get_timx_freq())	// TIM2..TIM7, TIM12..TIM14, LPTIM1, : APB1 D2 bus
#define BOARD_SYSTICK_FREQ 	(stm32h7xx_get_sys_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора
//#define BOARD_SYSTICK_FREQ (stm32h7xx_get_sysclk_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора

uint_fast32_t stm32h7xx_get_hse_freq(void)
{
#if WITHCPUXTAL
	return WITHCPUXTAL;
#elif WITHCPUXOSC
	return WITHCPUXOSC;
#else
	#warning WITHCPUXOSC or WITHCPUXTAL should be defined
	return 24000000u;
#endif
}

uint_fast32_t stm32h7xx_get_pll1_freq(void)
{
	const uint32_t pll1divm1 = ((RCC->PLLCKSELR & RCC_PLLCKSELR_DIVM1_Msk) >> RCC_PLLCKSELR_DIVM1_Pos);	// reference divisor - not need 1substracted
	const uint32_t pll1divn1 = ((RCC->PLL1DIVR & RCC_PLL1DIVR_N1_Msk) >> RCC_PLL1DIVR_N1_Pos) + 1;
	return (uint_fast64_t) REFINFREQ * pll1divn1 / pll1divm1;
}

uint_fast32_t stm32h7xx_get_pll1_p_freq(void)
{
	const uint_fast32_t pll1divp = ((RCC->PLL1DIVR & RCC_PLL1DIVR_P1_Msk) >> RCC_PLL1DIVR_P1_Pos) + 1;
	return stm32h7xx_get_pll1_freq() / pll1divp;
}

uint_fast32_t stm32h7xx_get_pll1_q_freq(void)
{
	const uint_fast32_t pll1divq = ((RCC->PLL1DIVR & RCC_PLL1DIVR_Q1_Msk) >> RCC_PLL1DIVR_Q1_Pos) + 1;
	return stm32h7xx_get_pll1_freq() / pll1divq;
}

uint_fast32_t stm32h7xx_get_pll2_freq(void)
{
	const uint32_t pll2divm2 = ((RCC->PLLCKSELR & RCC_PLLCKSELR_DIVM2_Msk) >> RCC_PLLCKSELR_DIVM2_Pos);	// reference divisor - not need 1substracted
	const uint32_t pll2divn2 = ((RCC->PLL2DIVR & RCC_PLL2DIVR_N2_Msk) >> RCC_PLL2DIVR_N2_Pos) + 1;
	return (uint_fast64_t) REFINFREQ * pll2divn2 / pll2divm2;
}

uint_fast32_t stm32h7xx_get_pll2_p_freq(void)
{
	const uint_fast32_t pll2divp = ((RCC->PLL2DIVR & RCC_PLL2DIVR_P2_Msk) >> RCC_PLL2DIVR_P2_Pos) + 1;
	return stm32h7xx_get_pll2_freq() / pll2divp;
}

uint_fast32_t stm32h7xx_get_pll2_q_freq(void)
{
	const uint_fast32_t pll2divq = ((RCC->PLL2DIVR & RCC_PLL2DIVR_Q2_Msk) >> RCC_PLL2DIVR_Q2_Pos) + 1;
	return stm32h7xx_get_pll2_freq() / pll2divq;
}

uint_fast32_t stm32h7xx_get_pll3_freq(void)
{
	const uint32_t pll3divm3 = ((RCC->PLLCKSELR & RCC_PLLCKSELR_DIVM3_Msk) >> RCC_PLLCKSELR_DIVM3_Pos);	// reference divisor - not need 1substracted
	const uint32_t pll3divn3 = ((RCC->PLL3DIVR & RCC_PLL3DIVR_N3_Msk) >> RCC_PLL3DIVR_N3_Pos) + 1;
	return (uint_fast64_t) REFINFREQ * pll3divn3 / pll3divm3;
}

uint_fast32_t stm32h7xx_get_pll3_p_freq(void)
{
	const uint_fast32_t pll3divp = ((RCC->PLL3DIVR & RCC_PLL3DIVR_P3_Msk) >> RCC_PLL3DIVR_P3_Pos) + 1;
	return stm32h7xx_get_pll3_freq() / pll3divp;
}

uint_fast32_t stm32h7xx_get_pll3_q_freq(void)
{
	const uint_fast32_t pll3divq = ((RCC->PLL3DIVR & RCC_PLL3DIVR_Q3_Msk) >> RCC_PLL3DIVR_Q3_Pos) + 1;
	return stm32h7xx_get_pll3_freq() / pll3divq;
}

uint_fast32_t stm32h7xx_get_pll3_r_freq(void)
{
	const uint_fast32_t pll3divr = ((RCC->PLL3DIVR & RCC_PLL3DIVR_R3_Msk) >> RCC_PLL3DIVR_R3_Pos) + 1;
	return stm32h7xx_get_pll3_freq() / pll3divr;
}

uint_fast32_t stm32h7xx_get_sys_freq(void)
{
	//	000: HSI used as system clock (hsi_ck) (default after reset)
	//	001: CSI used as system clock (csi_ck)
	//	010: HSE used as system clock (hse_ck)
	//	011: PLL1 used as system clock (pll1_p_ck)
	//	others: Reserved
	switch ((RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos)
	{
	default: return HSIFREQ;
	case 0x01: return CSI_VALUE;
	case 0x02: return stm32h7xx_get_hse_freq();
	case 0x03: return stm32h7xx_get_pll1_p_freq();
	}
}

uint_fast32_t stm32h7xx_get_stm32h7xx_get_d1cpre_freq(void)
{
	const uint_fast32_t sys_ck = stm32h7xx_get_sys_freq();
	//	0xxx: sys_ck not divided (default after reset)
	//	1000: sys_ck divided by 2
	//	1001: sys_ck divided by 4
	//	1010: sys_ck divided by 8
	//	1011: sys_ck divided by 16
	//	1100: sys_ck divided by 64
	//	1101: sys_ck divided by 128
	//	1110: sys_ck divided by 256
	//	1111: sys_ck divided by 512
	switch ((RCC->D1CFGR & RCC_D1CFGR_D1CPRE_Msk) >> RCC_D1CFGR_D1CPRE_Pos)
	{
	default: return sys_ck;
	case 0x08: return sys_ck / 2;
	case 0x09: return sys_ck / 4;
	case 0x0A: return sys_ck / 8;
	case 0x0B: return sys_ck / 16;
	case 0x0C: return sys_ck / 64;
	case 0x0D: return sys_ck / 128;
	case 0x0E: return sys_ck / 256;
	case 0x0F: return sys_ck / 512;
	}
}

uint_fast32_t stm32h7xx_get_hclk3_freq(void)
{
	const uint_fast32_t rcc_d1cpre = stm32h7xx_get_stm32h7xx_get_d1cpre_freq();
	switch ((RCC->D1CFGR & RCC_D1CFGR_HPRE_Msk) >> RCC_D1CFGR_HPRE_Pos)
	{
	default: return rcc_d1cpre;
	case 0x08: return rcc_d1cpre / 2;
	case 0x09: return rcc_d1cpre / 4;
	case 0x0A: return rcc_d1cpre / 8;
	case 0x0B: return rcc_d1cpre / 16;
	case 0x0C: return rcc_d1cpre / 64;
	case 0x0D: return rcc_d1cpre / 128;
	case 0x0E: return rcc_d1cpre / 256;
	case 0x0F: return rcc_d1cpre / 512;
	}
}

uint_fast32_t stm32h7xx_get_aclk_freq(void)
{
	return stm32h7xx_get_hclk3_freq();
}

uint_fast32_t stm32h7xx_get_hclk1_freq(void)
{
	return stm32h7xx_get_hclk3_freq();
}

uint_fast32_t stm32h7xx_get_hclk2_freq(void)
{
	return stm32h7xx_get_hclk3_freq();
}

uint_fast32_t stm32h7xx_get_apb1_freq(void)
{
	switch ((RCC->D2CFGR & RCC_D2CFGR_D2PPRE1_Msk) >> RCC_D2CFGR_D2PPRE1_Pos)
	{
	default: return stm32h7xx_get_hclk1_freq();
	case 0x04: return stm32h7xx_get_hclk1_freq() / 2;
	case 0x05: return stm32h7xx_get_hclk1_freq() / 4;
	case 0x06: return stm32h7xx_get_hclk1_freq() / 8;
	case 0x07: return stm32h7xx_get_hclk1_freq() / 16;
	}
}

uint_fast32_t stm32h7xx_get_apb2_freq(void)
{
	switch ((RCC->D2CFGR & RCC_D2CFGR_D2PPRE2_Msk) >> RCC_D2CFGR_D2PPRE2_Pos)
	{
	default: return stm32h7xx_get_hclk1_freq();
	case 0x04: return stm32h7xx_get_hclk1_freq() / 2;
	case 0x05: return stm32h7xx_get_hclk1_freq() / 4;
	case 0x06: return stm32h7xx_get_hclk1_freq() / 8;
	case 0x07: return stm32h7xx_get_hclk1_freq() / 16;
	}
}

uint_fast32_t stm32h7xx_get_timx_freq(void)
{
	const uint_fast32_t rcc_hclk1 = stm32h7xx_get_hclk1_freq();
	const uint8_t timpre = (RCC->CFGR & RCC_CFGR_TIMPRE) != 0;
	switch ((RCC->D2CFGR & RCC_D2CFGR_D2PPRE1_Msk) >> RCC_D2CFGR_D2PPRE1_Pos)
	{
	default: return rcc_hclk1;
	case 0x05: return timpre ? rcc_hclk1 / 1 : rcc_hclk1 / 2;
	case 0x06: return timpre ? rcc_hclk1 / 2 : rcc_hclk1 / 4;
	case 0x07: return timpre ? rcc_hclk1 / 4 : rcc_hclk1 / 8;
	}
}

uint_fast32_t stm32h7xx_get_pclk1_freq(void)
{
	const uint_fast32_t rcc_hclk1 = stm32h7xx_get_hclk1_freq();
	switch ((RCC->D2CFGR & RCC_D2CFGR_D2PPRE1_Msk) >> RCC_D2CFGR_D2PPRE1_Pos)
	{
	default: return rcc_hclk1;
	case 0x04: return rcc_hclk1 / 2;
	case 0x05: return rcc_hclk1 / 4;
	case 0x06: return rcc_hclk1 / 8;
	case 0x07: return rcc_hclk1 / 16;
	}
}

uint_fast32_t stm32h7xx_get_timy_freq(void)
{
	const uint_fast32_t rcc_hclk1 = stm32h7xx_get_hclk2_freq();
	const uint8_t timpre = (RCC->CFGR & RCC_CFGR_TIMPRE) != 0;
	switch ((RCC->D2CFGR & RCC_D2CFGR_D2PPRE2_Msk) >> RCC_D2CFGR_D2PPRE2_Pos)
	{
	default: return rcc_hclk1;
	case 0x05: return timpre ? rcc_hclk1 / 1 : rcc_hclk1 / 2;
	case 0x06: return timpre ? rcc_hclk1 / 2 : rcc_hclk1 / 4;
	case 0x07: return timpre ? rcc_hclk1 / 4 : rcc_hclk1 / 8;
	}
}

uint_fast32_t stm32h7xx_get_pclk2_freq(void)
{
	const uint_fast32_t rcc_hclk1 = stm32h7xx_get_hclk2_freq();
	switch ((RCC->D2CFGR & RCC_D2CFGR_D2PPRE2_Msk) >> RCC_D2CFGR_D2PPRE2_Pos)
	{
	default: return rcc_hclk1;
	case 0x04: return rcc_hclk1 / 2;
	case 0x05: return rcc_hclk1 / 4;
	case 0x06: return rcc_hclk1 / 8;
	case 0x07: return rcc_hclk1 / 16;
	}
}

uint_fast32_t stm32h7xx_get_per_freq(void)
{
	switch ((RCC->D1CCIPR & RCC_D1CCIPR_CKPERSEL_Msk) >> RCC_D1CCIPR_CKPERSEL_Pos)
	{
	case 0x00: return HSIFREQ;
	case 0x01: return CSI_VALUE;
	case 0x02: return stm32h7xx_get_hse_freq();
	default: return HSIFREQ;
	}
}

uint_fast32_t stm32h7xx_get_pclk3_freq(void)
{
	const uint_fast32_t rcc_hclk3 = stm32h7xx_get_hclk3_freq();
	switch ((RCC->D1CFGR & RCC_D1CFGR_D1PPRE_Msk) >> RCC_D1CFGR_D1PPRE_Pos)
	{
	default: return rcc_hclk3;
	case 0x04: return rcc_hclk3 / 2;
	case 0x05: return rcc_hclk3 / 4;
	case 0x06: return rcc_hclk3 / 8;
	case 0x07: return rcc_hclk3 / 16;
	}
}

uint_fast32_t stm32h7xx_get_usart1_6_freq(void)
{
	switch ((RCC->D2CCIP1R & RCC_D2CCIP2R_USART16SEL_Msk) >> RCC_D2CCIP2R_USART16SEL_Pos)
	{
	case 0x00: return stm32h7xx_get_pclk2_freq();
	case 0x01: return stm32h7xx_get_pll2_q_freq();
	case 0x02: return stm32h7xx_get_pll3_q_freq();
	case 0x03: return HSIFREQ;
	case 0x04: return CSI_VALUE;
	case 0x05: return LSEFREQ;
	default: return HSIFREQ;
	}
}

uint_fast32_t stm32h7xx_get_usart2_to_8_freq(void)
{
	switch ((RCC->D2CCIP1R & RCC_D2CCIP2R_USART28SEL_Msk) >> RCC_D2CCIP2R_USART28SEL_Pos)
	{
	case 0x00: return stm32h7xx_get_pclk1_freq();
	case 0x01: return stm32h7xx_get_pll2_q_freq();
	case 0x02: return stm32h7xx_get_pll3_q_freq();
	case 0x03: return HSIFREQ;
	case 0x04: return CSI_VALUE;
	case 0x05: return LSEFREQ;
	default: return HSIFREQ;
	}
}

uint_fast32_t stm32h7xx_get_spi1_2_3_freq(void)
{
	switch ((RCC->D2CCIP1R & RCC_D2CCIP1R_SPI123SEL_Msk) >> RCC_D2CCIP1R_SPI123SEL_Pos)
	{
	case 0x00: return stm32h7xx_get_pll1_q_freq();
	case 0x01: return stm32h7xx_get_pll2_p_freq();
	case 0x02: return stm32h7xx_get_pll3_p_freq();
#if (defined BOARD_I2S_CKIN_FREQ)
	case 0x03: return BOARD_I2S_CKIN_FREQ;
#endif /* (defined BOARD_I2S_CKIN_FREQ) */
	case 0x04: return stm32h7xx_get_per_freq();
	default: return stm32h7xx_get_per_freq();
	}
}

uint_fast32_t stm32h7xx_get_spi4_5_freq(void)
{
	switch ((RCC->D2CCIP1R & RCC_D2CCIP1R_SPI45SEL_Msk) >> RCC_D2CCIP1R_SPI45SEL_Pos)
	{
	case 0x00: return stm32h7xx_get_pclk2_freq();
	case 0x01: return stm32h7xx_get_pll2_q_freq();
	case 0x02: return stm32h7xx_get_pll3_q_freq();
	case 0x03: return HSIFREQ;
	case 0x04: return CSI_VALUE;
	case 0x05: return stm32h7xx_get_hse_freq();
	default: return HSIFREQ;
	}
}

uint_fast32_t stm32h7xx_get_adc_freq(void)
{
	switch ((RCC->D3CCIPR & RCC_D3CCIPR_ADCSEL_Msk) >> RCC_D3CCIPR_ADCSEL_Pos)
	{
	default:
	case 0x00: return stm32h7xx_get_pll2_p_freq();
	case 0x01: return stm32h7xx_get_pll3_r_freq();
	case 0x02: return stm32h7xx_get_per_freq();
	}
}

unsigned long hardware_get_spi_freq(void)
{
	return stm32h7xx_get_spi1_2_3_freq();
}

static void
stm32h7xx_pll_initialize(void)
{
#if 1
	RCC->APB4ENR |= RCC_APB4ENR_SYSCFGEN;
	(void) RCC->APB4ENR;
	SYSCFG->CCCSR |= SYSCFG_CCCSR_EN;
#endif

	RCC->CR |= RCC_CR_HSION;
	while ((RCC->CR & RCC_CR_HSIRDY) == 0)
		;
	RCC->CR &= ~ RCC_CR_PLLON;

	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_SW)) |
		RCC_CFGR_SW_HSI |
		0;
	while ((RCC->CFGR & RCC_CFGR_SWS) != (RCC_CFGR_SWS_0 * 0))
		;

	RCC->CR |= RCC_CR_HSI48ON;
	while ((RCC->CR & RCC_CR_HSI48RDY) == 0)
		;

#if defined PWR_CR3_SCUEN
	PWR->CR3 = PWR_CR3_LDOEN | PWR_CR3_SCUEN;
	PWR->D3CR = (PWR->D3CR & ~ (PWR_D3CR_VOS)) |
		PWR_D3CR_VOS_value |
		0;
	(void) PWR->D3CR;
	while ((PWR->D3CR & PWR_D3CR_VOSRDY) == 0)
		;
#else
	#warning LDO control should be implemented
#endif

	#if WITHCPUXOSC
		RCC->CR = (RCC->CR & ~ RCC_CR_HSEBYP) |
			RCC_CR_HSEBYP |
			RCC_CR_HSEON |
			0;
		while ((RCC->CR & RCC_CR_HSERDY) == 0)
			;
		RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLSRC) | RCC_PLLCFGR_PLLSRC_HSE;
	#elif WITHCPUXTAL
		RCC->CR = (RCC->CR & ~ RCC_CR_HSEBYP) |
			RCC_CR_HSEON |
			0;
		while ((RCC->CR & RCC_CR_HSERDY) == 0)
			;
		RCC->PLLCKSELR = (RCC->PLLCKSELR & ~ RCC_PLLCKSELR_PLLSRC) |
			RCC_PLLCKSELR_PLLSRC_HSE |
			0;
	#else
		RCC->PLLCKSELR = (RCC->PLLCKSELR & ~ RCC_PLLCKSELR_PLLSRC) |
			RCC_PLLCKSELR_PLLSRC_HSI |
			0;
	#endif

	RCC->D1CFGR = (RCC->D1CFGR & ~ (RCC_D1CFGR_D1CPRE)) | 0 * RCC_D1CFGR_D1CPRE_0 | 0;
	(void) RCC->D1CFGR;
	RCC->D1CFGR = (RCC->D1CFGR & ~ (RCC_D1CFGR_HPRE)) | 8 * RCC_D1CFGR_HPRE_0 | 0;
	(void) RCC->D1CFGR;
	RCC->D1CFGR = (RCC->D1CFGR & ~ (RCC_D1CFGR_D1PPRE)) | 4 * RCC_D1CFGR_D1PPRE_0 | 0;
	(void) RCC->D1CFGR;
	RCC->D2CFGR = (RCC->D2CFGR & ~ (RCC_D2CFGR_D2PPRE1)) | 4 * RCC_D2CFGR_D2PPRE1_0 | 0;
	(void) RCC->D2CFGR;
	RCC->D2CFGR = (RCC->D2CFGR & ~ (RCC_D2CFGR_D2PPRE2)) | 5 * RCC_D2CFGR_D2PPRE2_0 | 0;
	(void) RCC->D2CFGR;
	RCC->D3CFGR = (RCC->D3CFGR & ~ (RCC_D3CFGR_D3PPRE)) | 4 * RCC_D3CFGR_D3PPRE_0 | 0;
	(void) RCC->D3CFGR;

	RCC->PLLCKSELR = (RCC->PLLCKSELR & ~ RCC_PLLCKSELR_DIVM1) |
		((REF1_DIV << RCC_PLLCKSELR_DIVM1_Pos) & RCC_PLLCKSELR_DIVM1) |
		0;
	const uint32_t stm32h7xx_pllq = calcdivround2(PLL_FREQ, 48000000uL);
	RCC->PLL1DIVR = (RCC->PLL1DIVR & ~ (RCC_PLL1DIVR_N1 | RCC_PLL1DIVR_P1 | RCC_PLL1DIVR_Q1)) |
		(((REF1_MUL - 1) << RCC_PLL1DIVR_N1_Pos) & RCC_PLL1DIVR_N1) |
		(((2 - 1) << RCC_PLL1DIVR_P1_Pos) & RCC_PLL1DIVR_P1) |
		(((stm32h7xx_pllq - 1) << RCC_PLL1DIVR_Q1_Pos) & RCC_PLL1DIVR_Q1) |
		0;
	RCC->PLLCFGR = (RCC->PLLCFGR & ~ (RCC_PLLCFGR_DIVP1EN | RCC_PLLCFGR_DIVQ1EN | RCC_PLLCFGR_PLL1VCOSEL | RCC_PLLCFGR_PLL1RGE)) |
		RCC_PLLCFGR_DIVP1EN |
		RCC_PLLCFGR_DIVQ1EN |
#if PLL_FREQ >= 150000000uL && PLL_FREQ <= 420000000uL
		1 * RCC_PLLCFGR_PLL1VCOSEL |
#else
		0 * RCC_PLLCFGR_PLL1VCOSEL |
#endif
		0 * RCC_PLLCFGR_PLL1RGE_0 |
		0;

	RCC->CR |= RCC_CR_PLL1ON;
	while ((RCC->CR & RCC_CR_PLL1RDY) == 0)
		;

#if WITHSAICLOCKFROMI2S && ! WITHUSEPLL2
	#error WITHUSEPLL2 should be defined if WITHSAICLOCKFROMI2S used.
#endif

#if WITHUSEPLL2
	RCC->PLLCKSELR = (RCC->PLLCKSELR & ~ RCC_PLLCKSELR_DIVM2) |
		((REF2_DIV << RCC_PLLCKSELR_DIVM2_Pos) & RCC_PLLCKSELR_DIVM2) |
		0;
	RCC->PLL2DIVR = (RCC->PLL2DIVR & ~ (RCC_PLL2DIVR_N2 | RCC_PLL2DIVR_P2)) |
		(((REF2_MUL - 1) << RCC_PLL2DIVR_N2_Pos) & RCC_PLL2DIVR_N2) |
		(((PLL2_DIVP - 1) << RCC_PLL2DIVR_P2_Pos) & RCC_PLL2DIVR_P2) |
		0;
	RCC->PLLCFGR = (RCC->PLLCFGR & ~ (RCC_PLLCFGR_DIVR2EN | RCC_PLLCFGR_PLL2RGE | RCC_PLLCFGR_PLL2VCOSEL)) |
		RCC_PLLCFGR_DIVP2EN |
#if PLL2_FREQ >= 150000000uL && PLL2_FREQ <= 420000000uL
		1 * RCC_PLLCFGR_PLL2VCOSEL |
#else
		0 * RCC_PLLCFGR_PLL2VCOSEL |
#endif
		0 * RCC_PLLCFGR_PLL2RGE_0 |
		0;
	RCC->CR |= RCC_CR_PLL2ON;
	while ((RCC->CR & RCC_CR_PLL2RDY) == 0)
		;
#endif /* WITHUSEPLL2 */

#if WITHLTDCHW && ! WITHUSEPLL3
	#error WITHUSEPLL3 should be defined then WITHLTDCHW used.
#endif

#if WITHUSEPLL3
	RCC->PLLCKSELR = (RCC->PLLCKSELR & ~ RCC_PLLCKSELR_DIVM3) |
		((REF3_DIV << RCC_PLLCKSELR_DIVM3_Pos) & RCC_PLLCKSELR_DIVM3) |
		0;
	const uint32_t ltdc_divr = calcdivround2(PLL3_FREQ, display_getdotclock(get_videomode_LCD()));
	RCC->PLL3DIVR = (RCC->PLL3DIVR & ~ (RCC_PLL3DIVR_N3_Msk | RCC_PLL3DIVR_R3_Msk)) |
		(((REF3_MUL - 1) << RCC_PLL3DIVR_N3_Pos) & RCC_PLL3DIVR_N3_Msk) |
		(((ltdc_divr - 1) << RCC_PLL3DIVR_R3_Pos) & RCC_PLL3DIVR_R3_Msk) |
		0;
	RCC->PLLCFGR = (RCC->PLLCFGR & ~ (RCC_PLLCFGR_DIVR3EN_Msk | RCC_PLLCFGR_PLL3RGE_Msk | RCC_PLLCFGR_PLL3VCOSEL_Msk)) |
		RCC_PLLCFGR_DIVR3EN |
#if PLL3_FREQ >= 150000000uL && PLL3_FREQ <= 420000000uL
		1 * RCC_PLLCFGR_PLL3VCOSEL_Msk |
#else
		0 * RCC_PLLCFGR_PLL3VCOSEL_Msk |
#endif
		0 * RCC_PLLCFGR_PLL3RGE_0 |
		0;
	RCC->CR |= RCC_CR_PLL3ON_Msk;
	while ((RCC->CR & RCC_CR_PLL3RDY_Msk) == 0)
		;
#endif /* WITHUSEPLL3 */

	const portholder_t flash_acr_latency = HARDWARE_FLASH_LATENCY;
	FLASH->ACR = (FLASH->ACR & ~ (FLASH_ACR_LATENCY_Msk | FLASH_ACR_WRHIGHFREQ_Msk)) |
		(FLASH_ACR_WRHIGHFREQ_0 * 3) |
		(flash_acr_latency << FLASH_ACR_LATENCY_Pos) |
		0;
	while ((FLASH->ACR & FLASH_ACR_LATENCY) != flash_acr_latency)
		;

	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_SW_Msk)) | RCC_CFGR_SW_PLL1 | 0;
	while ((RCC->CFGR & RCC_CFGR_SWS) != (RCC_CFGR_SWS_0 * 3))
		;

	RCC->D1CCIPR = (RCC->D1CCIPR & ~ (RCC_D1CCIPR_CKPERSEL_Msk)) | 0 * RCC_D1CCIPR_CKPERSEL_0 | 0;
	RCC->D1CCIPR = (RCC->D1CCIPR & ~ (RCC_D1CCIPR_SDMMCSEL_Msk)) |
#if WITHSDHCHW
		0 * RCC_D1CCIPR_SDMMCSEL_Msk |
#endif
		0;
	RCC->D2CCIP1R = (RCC->D2CCIP1R & ~ (RCC_D2CCIP1R_SPI123SEL_Msk | RCC_D2CCIP1R_SPI45SEL_Msk)) |
		4 * RCC_D2CCIP1R_SPI123SEL_0 |
		3 * RCC_D2CCIP1R_SPI45SEL_0 |
		0;
	RCC->D2CCIP2R = (RCC->D2CCIP2R & ~ (
					RCC_D2CCIP2R_USART16SEL_Msk | RCC_D2CCIP2R_USART28SEL_Msk |
					RCC_D2CCIP2R_RNGSEL_Msk | RCC_D2CCIP2R_I2C123SEL_Msk)) |
		0 * RCC_D2CCIP2R_USART16SEL_0 |
		0 * RCC_D2CCIP2R_USART28SEL_0 |
		1 * RCC_D2CCIP2R_RNGSEL_0 |
		0 * RCC_D2CCIP2R_I2C123SEL_0 |
		0;
	RCC->D2CCIP2R = (RCC->D2CCIP2R & ~ (RCC_D2CCIP2R_USBSEL_Msk)) |
		1 * RCC_D2CCIP2R_USBSEL_0 |
		0;
	RCC->D3CCIPR = (RCC->D3CCIPR & ~ (RCC_D3CCIPR_ADCSEL)) |
#if WITHCPUADCHW
		2 * RCC_D3CCIPR_ADCSEL_0 |
#endif
		0;
}

uint_fast32_t stm32f7xx_pllq_initialize(void)
{
	const uint32_t stm32h7xx_pllq = ((RCC->PLL1DIVR & RCC_PLL1DIVR_Q1_Msk) >> RCC_PLL1DIVR_Q1_Pos) + 1;
	return stm32h7xx_pllq;
}

void hardware_set_dotclock(uint_fast32_t dotfreq)
{
	(void) dotfreq;
}

#if WITHUSESAIPLL

static void stm32h7xx_pllsai_initialize(void)
{
	auto uint_fast32_t
	calcdivround_saifreq(uint_fast32_t freq)
	{
		return (PLLSAI_FREQ + freq / 2) / freq;
	}

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround_saifreq(display_getdotclock(get_videomode_LCD())), STM32F_LTDC_DIV_WIDTH, STM32F_LTDC_DIV_TAPS, & value, 0);
	ASSERT(value >= 2);
	PRINTF(PSTR("stm32h7xx_pllsai_initialize: value=%u, prei=%u\n"), value, prei);

	RCC->PLLSAICFGR = (RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN_Msk | RCC_PLLSAICFGR_PLLSAIR_Msk)) |
		((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN_Msk) |
		((value << RCC_PLLSAICFGR_PLLSAIR_Pos) & RCC_PLLSAICFGR_PLLSAIR_Msk) |
		0;
	RCC->DCKCFGR = (RCC->DCKCFGR & ~ RCC_DCKCFGR_PLLSAIDIVR) |
		((prei << RCC_DCKCFGR_PLLSAIDIVR_Pos) & RCC_DCKCFGR_PLLSAIDIVR_Msk) |
		0;
	RCC->CR |= RCC_CR_PLLSAION_Msk;
	while ((RCC->CR & RCC_CR_PLLSAIRDY_Msk) == 0)
		;
}

#endif /* WITHUSESAIPLL */

void sysinit_boot_disconnect(void)
{
}

void sysinit_hwtimer_initialize(void)
{
}

void sysinit_timestamp_initialize(void)
{
}

void
sysinit_pll_initialize(int forced)
{
	(void) forced;
	stm32h7xx_pll_initialize();
	stm32f7xx_pllq_initialize();

	if ((DBGMCU->IDCODE & 0xFFFF0000U) < 0x20000000U)
	{
		*((__IO uint32_t*) 0x51008108) = 0x1;
	}

	RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM1EN;
	(void) RCC->AHB2ENR;
	RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM2EN;
	(void) RCC->AHB2ENR;
	RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM3EN;
	(void) RCC->AHB2ENR;

	#if WITHUSESAIPLL
		stm32h7xx_pllsai_initialize();
	#endif /* WITHUSESAIPLL */
}

void SysTick_Handler(void)
{
}

void SysTick_Handler_Active(void)
{
	spool_systimerbundle();
}

#if WITHELKEY
void TIM3_IRQHandler(void)
{
	const portholder_t st = TIM3->SR;
	if ((st & TIM_SR_UIF) != 0)
	{
		TIM3->SR = ~ TIM_SR_UIF;
		spool_elkeybundle();
	}
}
#endif /* WITHELKEY */

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	arm_hardware_set_handler_system(SysTick_IRQn, SysTick_Handler_Active);
	SysTick_Config(calcdivround2(BOARD_SYSTICK_FREQ, ticksfreq));
	arm_hardware_set_handler_system(SysTick_IRQn, SysTick_Handler_Active);
}

#if WITHELKEY

void hardware_elkey_timer_initialize(void)
{
	RCC->APB1LENR |= RCC_APB1LENR_TIM3EN;
	(void) RCC->APB1LENR;
	TIM3->DIER = TIM_DIER_UIE;
	arm_hardware_set_handler_overrealtime(TIM3_IRQn, TIM3_IRQHandler);
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_TIM3_FREQ, ticksfreq), STM32F_TIM3_TIMER_WIDTH, STM32F_TIM3_TIMER_TAPS, & value, 1);

	TIM3->PSC = ((UINT32_C(1) << prei) - 1) & TIM_PSC_PSC;
	TIM3->ARR = value;
	TIM3->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;
}

#endif /* WITHELKEY */

#if WITHDCDCFREQCTL

void hardware_dcdcfreq_tim16_ch1_initialize(void)
{
	RCC->APB2ENR |= RCC_APB2ENR_TIM16EN;
	(void) RCC->APB2ENR;

	TIM16->CCMR1 =
		3 * TIM_CCMR1_OC1M_0 |
		0;
	TIM16->CCER = TIM_CCER_CC1E;
	TIM16->BDTR = TIM_BDTR_MOE;
}

void hardware_dcdcfreq_tim16_ch1_setdiv(uint_fast32_t v)
{
	unsigned value;
	const uint_fast8_t prei = calcdivider(v, STM32F_TIM4_TIMER_WIDTH, STM32F_TIM4_TIMER_TAPS, & value, 1);
	TIM16->PSC = ((UINT32_C(1) << prei) - 1) & TIM_PSC_PSC;
	TIM16->ARR = value;
	TIM16->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;
}

#endif /* WITHDCDCFREQCTL */

#if WITHCPUADCHW

#define NTICKSADC01(t_uS01) ((uint_fast16_t) (((uint_fast32_t) (t_uS01) * ADC_FREQ + 5) / 10000000))

void hardware_adc_initialize(void)
{
	PRINTF(PSTR("hardware_adc_initialize\n"));

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);

	RCC->AHB1ENR |= RCC_AHB1ENR_ADC12EN;
	(void) RCC->AHB1ENR;
	RCC->AHB4ENR |= RCC_AHB4ENR_ADC3EN;
	(void) RCC->AHB4ENR;
#if WITHREFSENSOR
	RCC->APB4ENR |= RCC_APB4ENR_VREFEN;
	(void) RCC->AHB4ENR;
#endif /* WITHREFSENSOR */

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_ADC_FREQ, ADC_FREQ), 0, (512 | 256 | 128 | 64 | 32 | 16 | 8 | 4 | 2), & value, 0);
	static const uint_fast8_t presc [] =
	{
		0x00, 0x01, 0x02, 0x04, 0x07, 0x08, 0x09, 0x0A, 0x0B,
	};
	uint_fast8_t i;

	for (i = 0; i < board_get_adcinputs(); ++ i)
	{
		const uint_fast8_t adci = board_get_adcch(i);
		if (! isadchw(adci))
			continue;
		const adcinmap_t * const adcmap = getadcmap(adci);
		ADC_TypeDef * const adc = adcmap->adc;

		if ((adc->CR & ADC_CR_ADVREGEN) != 0)
			continue;

		adc->CR &= ~ ADC_CR_DEEPPWD;
		adc->CR |= ADC_CR_ADVREGEN;
		while ((adc->ISR & ADC_ISR_LDORDY) == 0)
			;
	}
	local_delay_us(5 * 1000);

	for (i = 0; i < board_get_adcinputs(); ++ i)
	{
		const uint_fast8_t adci = board_get_adcch(i);
		if (! isadchw(adci))
			continue;
		const adcinmap_t * const adcmap = getadcmap(adci);
		ADC_TypeDef * const adc = adcmap->adc;

		adcmap->adccommon->CCR =
			(adcmap->adccommon->CCR & ~ (ADC_CCR_PRESC | ADC_CCR_CKMODE |
#if WITHREFSENSOR
					ADC_CCR_VREFEN |
#endif
#if WITHTEMPSENSOR
					ADC_CCR_TSEN |
#endif
					0)) |
			(presc [prei] << ADC_CCR_PRESC_Pos) |
			(0 << ADC_CCR_CKMODE_Pos) |
#if WITHREFSENSOR
			(1 << ADC_CCR_VREFEN_Pos) |
#endif
#if WITHTEMPSENSOR
			(1 << ADC_CCR_TSEN_Pos) |
#endif
			0;

		adc->PCSEL |= ((UINT32_C(1) << adcmap->ch) << ADC_PCSEL_PCSEL_Pos) & ADC_PCSEL_PCSEL_Msk;

		const uint_fast32_t cycles = NTICKSADC01(adcmap->thold_uS01);
		uint_fast8_t tcode;
		if (cycles >= 8105)
			tcode = 7;
		else if (cycles >= 3875)
			tcode = 6;
		else if (cycles >= 645)
			tcode = 5;
		else if (cycles >= 325)
			tcode = 4;
		else if (cycles >= 165)
			tcode = 3;
		else if (cycles >= 85)
			tcode = 2;
		else if (cycles >= 25)
			tcode = 1;
		else
			tcode = 0;

		++ tcode;

		if (adcmap->ch < 10)
		{
			uint_fast8_t shift = adcmap->ch * 3;
			adc->SMPR1 = (adc->SMPR1 & ~ (ADC_SMPR1_SMP0 << shift)) |
				((tcode * ADC_SMPR1_SMP0_0) << shift) |
				0;
		}
		else
		{
			uint_fast8_t shift = (adcmap->ch - 10) * 3;
			adc->SMPR2 = (adc->SMPR2 & ~ (ADC_SMPR2_SMP10 << shift)) |
				((tcode * ADC_SMPR2_SMP10_0) << shift) |
				0;
		}

		adc->CFGR = (adc->CFGR & ~ (ADC_CFGR_RES)) |
#if HARDWARE_ADCBITS == 8
			(4 << ADC_CFGR_RES_Pos) |
#elif HARDWARE_ADCBITS == 10
			(3 << ADC_CFGR_RES_Pos) |
#elif HARDWARE_ADCBITS == 12
			(2 << ADC_CFGR_RES_Pos) |
#elif HARDWARE_ADCBITS == 14
			(1 << ADC_CFGR_RES_Pos) |
#elif HARDWARE_ADCBITS == 16
			(0 << ADC_CFGR_RES_Pos) |
#else
			#error Wrong HARDWARE_ADCBITS parameter
#endif
			0;

		adc->IER = ADC_IER_EOSIE;
	}

	for (i = 0; i < board_get_adcinputs(); ++ i)
	{
		const uint_fast8_t adci = board_get_adcch(i);
		if (! isadchw(adci))
			continue;
		const adcinmap_t * const adcmap = getadcmap(adci);
		ADC_TypeDef * const adc = adcmap->adc;

		if ((adc->CR & ADC_CR_ADEN) != 0)
			continue;

		adc->CR |= ADC_CR_ADCAL;
		while ((adc->CR & ADC_CR_ADCAL) != 0)
			;

		adc->CR |= ADC_CR_ADEN;
		while ((adc->ISR & ADC_ISR_ADRDY) == 0)
			;
	}

	arm_hardware_set_handler_system(ADC_IRQn, ADC_IRQHandler);
	arm_hardware_set_handler_system(ADC3_IRQn, ADC3_IRQHandler);
}

#endif /* WITHCPUADCHW */

#endif /* CPUSTYLE_STM32H7XX */
