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

#if CPUSTYLE_STM32F7XX


/* частоты, подающиеся на периферию */
//#define	PCLK1_FREQ (CPU_FREQ / 4)	// 42 MHz PCLK1 frequency
//#define	PCLK1_TIMERS_FREQ (CPU_FREQ / 4)	// 42 MHz PCLK1 frequency
//#define	PCLK2_FREQ (CPU_FREQ / 2)	// 84 MHz PCLK2 frequency
/* проверить функцию stm32f7xx_get_sysclk_freq */
#define BOARD_SYSTICK_FREQ (stm32f7xx_get_sys_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора
//#define BOARD_SYSTICK_FREQ (stm32f7xx_get_sysclk_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора

#define BOARD_TIM3_FREQ (stm32f7xx_get_apb1_tim_freq())	// TODO: verify
#define BOARD_ADC_FREQ (stm32f7xx_get_apb2_freq())

uint_fast32_t stm32f7xx_get_hse_freq(void)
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

uint_fast32_t stm32f7xx_get_pll_freq(void)
{
	const uint_fast32_t pllm = (RCC->PLLCFGR & RCC_PLLCFGR_PLLM_Msk) >> RCC_PLLCFGR_PLLM_Pos;
	const uint_fast32_t plln = (RCC->PLLCFGR & RCC_PLLCFGR_PLLN_Msk) >> RCC_PLLCFGR_PLLN_Pos;

	return (uint_fast64_t) REFINFREQ * plln / pllm;
}

uint_fast32_t stm32f7xx_get_pllsai_freq(void)
{
	const uint_fast32_t pllm = (RCC->PLLCFGR & RCC_PLLCFGR_PLLM_Msk) >> RCC_PLLCFGR_PLLM_Pos;
	const uint_fast32_t pllsain = (RCC->PLLSAICFGR & RCC_PLLSAICFGR_PLLSAIN_Msk) >> RCC_PLLSAICFGR_PLLSAIN_Pos;

	return (uint_fast64_t) REFINFREQ * pllsain / pllm;
}

uint_fast32_t stm32f7xx_get_plli2s_freq(void)
{
	const uint_fast32_t pllm = (RCC->PLLCFGR & RCC_PLLCFGR_PLLM_Msk) >> RCC_PLLCFGR_PLLM_Pos;
	const uint_fast32_t plli2sn = (RCC->PLLI2SCFGR & RCC_PLLI2SCFGR_PLLI2SN_Msk) >> RCC_PLLI2SCFGR_PLLI2SN_Pos;

	return (uint_fast64_t) REFINFREQ * plli2sn / pllm;
}

uint_fast32_t stm32f7xx_get_pll_p_freq(void)
{
	const uint_fast32_t pll = stm32f7xx_get_pll_freq();
	switch ((RCC->PLLCFGR & RCC_PLLCFGR_PLLP_Msk) >> RCC_PLLCFGR_PLLP_Pos)
	{
	default:
	case 0x00: return pll / 2;
	case 0x01: return pll / 4;
	case 0x02: return pll / 6;
	case 0x03: return pll / 8;
	}
}

// PLLCLK=PLL_P
// HSI/HSE/PLLCLK
// SWS
uint_fast32_t stm32f7xx_get_sys_freq(void)
{
	//	00: HSI oscillator used as the system clock
	//	01: HSE oscillator used as the system clock
	//	10: PLL used as the
	switch ((RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos)
	{
	default:
	case 0x00: return HSIFREQ;
	case 0x01: return stm32f7xx_get_hse_freq();
	case 0x02: return stm32f7xx_get_pll_p_freq();
	}
}

// TODO: check
//uint_fast32_t stm32f7xx_get_sysclk_freq(void)
//{
//	return stm32f7xx_get_sys_freq();
//}

// AHB prescaler
// HPRE output
uint_fast32_t stm32f7xx_get_ahb_freq(void)
{
	//	0xxx: system clock not divided
	//	1000: system clock divided by 2
	//	1001: system clock divided by 4
	//	1010: system clock divided by 8
	//	1011: system clock divided by 16
	//	1100: system clock divided by 64
	//	1101: system clock divided by 128
	//	1110: system clock divided by 256
	//	1111: system clock divided by 512
	const uint_fast32_t sys = stm32f7xx_get_sys_freq();
	switch ((RCC->CFGR & RCC_CFGR_HPRE_Msk) >> RCC_CFGR_HPRE_Pos)
	{
	default: return sys;
	case 0x08: return sys / 2;
	case 0x09: return sys / 4;
	case 0x0A: return sys / 8;
	case 0x0B: return sys / 16;
	case 0x0C: return sys / 64;
	case 0x0D: return sys / 128;
	case 0x0E: return sys / 256;
	case 0x0F: return sys / 512;
	}
}

// TODO: проверить
// APB Low-speed prescaler (APB1)
// PPRE1 output
uint_fast32_t stm32f7xx_get_apb1_freq(void)
{
	//	0xx: AHB clock not divided
	//	100: AHB clock divided by 2
	//	101: AHB clock divided by 4
	//	110: AHB clock divided by 8
	//	111: AHB clock divided by 16
	const uint_fast32_t ahb = stm32f7xx_get_ahb_freq();
	switch ((RCC->CFGR & RCC_CFGR_PPRE1_Msk) >> RCC_CFGR_PPRE1_Pos)
	{
	default: return ahb;
	case 0x04: return ahb / 2;
	case 0x05: return ahb / 4;
	case 0x06: return ahb / 8;
	case 0x07: return ahb / 16;
	}
}

// TODO: проверить
uint_fast32_t stm32f7xx_get_apb1_tim_freq(void)
{
	const uint_fast32_t sysclk = stm32f7xx_get_sys_freq();
	const uint8_t timpre = (RCC->DCKCFGR1 & RCC_DCKCFGR1_TIMPRE_Msk) != 0;

	// timpre 0:
	//	If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, TIMxCLK = PCLKx. Otherwise, the timer clock frequencies are set to
	//	twice to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 2xPCLKx.

	// timpre 1:
	//	If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, 2 or 4, TIMxCLK = HCLK. Otherwise, the timer clock frequencies are set
	//	to four times to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 4xPCLKx.

	const uint_fast32_t ahb = stm32f7xx_get_ahb_freq();
	switch ((RCC->CFGR & RCC_CFGR_PPRE1_Msk) >> RCC_CFGR_PPRE1_Pos)
	{
	default: return ahb;
	case 0x04: return timpre ? ahb / 1 : ahb / 2;
	case 0x05: return timpre ? ahb / 2 : ahb / 4;
	case 0x06: return timpre ? ahb / 4 : ahb / 8;
	case 0x07: return timpre ? ahb / 8 : ahb / 16;
	}
}

// TODO: проверить
// APB high-speed prescaler (APB2)
// PPRE2 output
uint_fast32_t stm32f7xx_get_apb2_freq(void)
{
	//	0xx: AHB clock not divided
	//	100: AHB clock divided by 2
	//	101: AHB clock divided by 4
	//	110: AHB clock divided by 8
	//	111: AHB clock divided by 16
	const uint_fast32_t ahb = stm32f7xx_get_ahb_freq();
	switch ((RCC->CFGR & RCC_CFGR_PPRE2_Msk) >> RCC_CFGR_PPRE2_Pos)
	{
	default: return ahb;
	case 0x04: return ahb / 2;
	case 0x05: return ahb / 4;
	case 0x06: return ahb / 8;
	case 0x07: return ahb / 16;
	}
}

// TODO: проверить
uint_fast32_t stm32f7xx_get_apb2_tim_freq(void)
{
	const uint_fast32_t sysclk = stm32f7xx_get_sys_freq();
	const uint8_t timpre = (RCC->DCKCFGR1 & RCC_DCKCFGR1_TIMPRE_Msk) != 0;

	// timpre 0:
	//	If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, TIMxCLK = PCLKx. Otherwise, the timer clock frequencies are set to
	//	twice to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 2xPCLKx.

	// timpre 1:
	//	If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, 2 or 4, TIMxCLK = HCLK. Otherwise, the timer clock frequencies are set
	//	to four times to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 4xPCLKx.

	const uint_fast32_t ahb = stm32f7xx_get_ahb_freq();
	switch ((RCC->CFGR & RCC_CFGR_PPRE2_Msk) >> RCC_CFGR_PPRE2_Pos)
	{
	default: return ahb;
	case 0x04: return timpre ? ahb / 1 : ahb / 2;
	case 0x05: return timpre ? ahb / 2 : ahb / 4;
	case 0x06: return timpre ? ahb / 4 : ahb / 8;
	case 0x07: return timpre ? ahb / 8 : ahb / 16;
	}
}

// TODO: проверить - USART3 работает
uint_fast32_t stm32f7xx_get_pclk1_freq(void)
{
	return stm32f7xx_get_apb1_freq();
}

// TODO: проверить
uint_fast32_t stm32f7xx_get_pclk2_freq(void)
{
	return hardware_get_apb2_freq();
}

// TODO: проверить
// получение тактовой частоты тактирования блока SPI, использующенося в данной конфигурации
unsigned long hardware_get_spi_freq(void)
{
	const uint_fast32_t sysclk = stm32f7xx_get_sys_freq();
	return sysclk / 4;
}

uint_fast32_t stm32f7xx_get_usart1_freq(void)
{
	//	00: APB2 clock (PCLK2) is selected as USART 1 clock
	//	01: System clock is selected as USART 1 clock
	//	10: HSI clock is selected as USART 1 clock
	//	11: LSE clock is selected as USART 1 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_USART1SEL_Msk) >> RCC_DCKCFGR2_USART1SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk2_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_usart2_freq(void)
{
	//	00: APB1 clock (PCLK1) is selected as USART 2 clock
	//	01: System clock is selected as USART 2 clock
	//	10: HSI clock is selected as USART 2 clock
	//	11: LSE clock is selected as USART 2 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_USART2SEL_Msk) >> RCC_DCKCFGR2_USART2SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk1_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_usart3_freq(void)
{
	//	00: APB1 clock (PCLK1) is selected as USART 3 clock
	//	01: System clock is selected as USART 3 clock
	//	10: HSI clock is selected as USART 3 clock
	//	11: LSE clock is selected as USART 3 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_USART3SEL_Msk) >> RCC_DCKCFGR2_USART3SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk1_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_uart4_freq(void)
{
	//	00: APB1 clock (PCLK1) is selected as USART 4 clock
	//	01: System clock is selected as USART 4 clock
	//	10: HSI clock is selected as USART 4 clock
	//	11: LSE clock is selected as USART 4 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_UART4SEL_Msk) >> RCC_DCKCFGR2_UART4SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk1_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_uart5_freq(void)
{
	//	00: APB1 clock (PCLK1) is selected as USART 5 clock
	//	01: System clock is selected as USART 5 clock
	//	10: HSI clock is selected as USART 5 clock
	//	11: LSE clock is selected as USART 5 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_UART5SEL_Msk) >> RCC_DCKCFGR2_UART5SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk1_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_usart6_freq(void)
{
	//	00: APB2 clock (PCLK2) is selected as USART 6 clock
	//	01: System clock is selected as USART 6 clock
	//	10: HSI clock is selected as USART 6 clock
	//	11: LSE clock is selected as USART 6 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_USART6SEL_Msk) >> RCC_DCKCFGR2_USART6SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk2_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_uart7_freq(void)
{
	//	00: APB1 clock (PCLK1) is selected as USART 7 clock
	//	01: System clock is selected as USART 7 clock
	//	10: HSI clock is selected as USART 7 clock
	//	11: LSE clock is selected as USART 7 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_UART7SEL_Msk) >> RCC_DCKCFGR2_UART7SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk1_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

uint_fast32_t stm32f7xx_get_uart8_freq(void)
{
	//	00: APB1 clock (PCLK1) is selected as USART 8 clock
	//	01: System clock is selected as USART 8 clock
	//	10: HSI clock is selected as USART 8 clock
	//	11: LSE clock is selected as USART 8 clock
	switch ((RCC->DCKCFGR2 & RCC_DCKCFGR2_UART8SEL_Msk) >> RCC_DCKCFGR2_UART8SEL_Pos)
	{
	default:
	case 0x00: return stm32f7xx_get_pclk1_freq();
	case 0x01: return stm32f7xx_get_sys_freq();
	case 0x02: return HSIFREQ;
	case 0x03: return LSEFREQ;
	}
}

// Настроить выход PLLQ на 48 МГц
uint_fast32_t stm32f7xx_pllq_initialize(void)
{
	const uint32_t stm32f4xx_pllq = calcdivround2(stm32f7xx_get_pll_freq(), 48000000uL);	// Как было сделано при инициализации PLL
	// PLLQ: Main PLL (PLL) division factor for USB OTG FS, SDIO and random number generator clocks
	// Should be 48 MHz or less for SDIO and 48 MHz with small tolerance.
	RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLQ) |
		((RCC_PLLCFGR_PLLQ_0 * stm32f4xx_pllq) & RCC_PLLCFGR_PLLQ) |
		0;

#if defined(RCC_DCKCFGR2_CK48MSEL)
	RCC->DCKCFGR2 = (RCC->DCKCFGR2 & ~ (RCC_DCKCFGR2_CK48MSEL)) |
		0 * RCC_DCKCFGR2_CK48MSEL |
		0;
#elif defined(RCC_DCKCFGR_CK48MSEL)
	// stm32f469x, stm32f479xx
	RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_CK48MSEL)) |
		0 * RCC_DCKCFGR_CK48MSEL |
		0;
#endif /* defined(CC_DCKCFGR2_CK48MSEL) */

	return stm32f4xx_pllq;
}

// Программируем на 216 МГц
static void
stm32f7xx_pll_initialize(void)
{
	RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;     // включить тактирование альтернативных функций
	__DSB();
	SYSCFG->CMPCR |= SYSCFG_CMPCR_CMP_PD;	// enable i/o compensaion cell
	while ((SYSCFG->CMPCR & SYSCFG_CMPCR_READY) == 0)
		;

	RCC->CR |= RCC_CR_HSION;		//включаю внутренний генератор
	while ((RCC->CR & RCC_CR_HSIRDY) == 0)//жду пока не заработает
		;

    // switch CPU clock to HSI before PLL programming
	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_SW)) |
        RCC_CFGR_SW_HSI |
        0;
	while ((RCC->CFGR & RCC_CFGR_SWS) != (RCC_CFGR_SWS_0 * 0))
		;
	RCC->CR &= ~ RCC_CR_PLLON;				// Выключил PLL

	#if WITHCPUXOSC
		// Внешний кварцевый генератор
		RCC->CR = (RCC->CR & ~ RCC_CR_HSEBYP) |
			RCC_CR_HSEBYP |	// приходит внешний тактовый сигнал
			RCC_CR_HSEON |	// включаю внешний генератор
			0;
		while ((RCC->CR & RCC_CR_HSERDY) == 0)	// жду пока не заработает
			;

		RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLSRC) | RCC_PLLCFGR_PLLSRC_HSE;//HSE - исчтоник для PLL

	#elif WITHCPUXTAL
		// Внешний кварцевый резонатор
		RCC->CR = (RCC->CR & ~ RCC_CR_HSEBYP) |
			//RCC_CR_HSEBYP |	// приходит внешний тактовый сигнал
			RCC_CR_HSEON |	// включаю внешний генератор
			0;
		while ((RCC->CR & RCC_CR_HSERDY) == 0)	// жду пока не заработает
			;

		RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLSRC) | RCC_PLLCFGR_PLLSRC_HSE;//HSE - исчтоник для PLL

	#else /* WITHCPUXTAL */
		// внутренний RC генератор 16 МГц
		RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLSRC) | RCC_PLLCFGR_PLLSRC_HSI;//HSI - исчтоник для PLL

	#endif /* WITHCPUXTAL */

	RCC->PLLCFGR = (RCC->PLLCFGR & ~ (RCC_PLLCFGR_PLLM | RCC_PLLCFGR_PLLN | RCC_PLLCFGR_PLLP)) |
		((REF1_DIV * RCC_PLLCFGR_PLLM_0) & RCC_PLLCFGR_PLLM) |	// 18.432 MHz / 18 = 1.024 MHz
		((REF1_MUL * RCC_PLLCFGR_PLLN_0) & RCC_PLLCFGR_PLLN) | // 1.024 MHz * 350 = 358.4 MHz
		((0 * RCC_PLLCFGR_PLLP_0) & RCC_PLLCFGR_PLLP) |	// 0: VCO / 2, 1: VCO / 4
		0;

	RCC->CR |= RCC_CR_PLLON;				// Включил PLL

#if 1

	// Use overdrive
	RCC->APB1ENR |= RCC_APB1ENR_PWREN;	// включить тактирование power management
	__DSB();

	PWR->CR1 = (PWR->CR1 & ~ (PWR_CR1_VOS)) |
		3 * PWR_CR1_VOS_0 |
		0;
	// Over Drive enable
	PWR->CR1 |= PWR_CR1_ODEN;
	__DSB();
	while((PWR->CSR1 & PWR_CSR1_ODRDY) == 0)
		;
	// Over Drive switch enabled
	PWR->CR1 |= PWR_CR1_ODSWEN;
	__DSB();
	while((PWR->CSR1 & PWR_CSR1_ODSWRDY) == 0)
		;
#endif

	while ((RCC->CR & RCC_CR_PLLRDY) == 0)	// пока заработает PLL
		;

	const portholder_t flash_acr_latency = HARDWARE_FLASH_LATENCY; // Задержка для работы с памятью 5 WS for 168 MHz at 3.3 volt
	/* Блок настройки ФЛЭШ */
	/* Reserved bits must be kept cleared. */
	FLASH->ACR =
		FLASH_ACR_PRFTEN |		//Включил Pefetch для ускорения
		FLASH_ACR_ARTEN |		// работает только при обращенияя через FLASHITCM
		flash_acr_latency |		//Задержка для работы с памятью
		0;
	while ((FLASH->ACR & FLASH_ACR_LATENCY) != flash_acr_latency)
		;

	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
		(RCC_CFGR_HPRE_0 * 0) |		// AHB clock division factor. 0x00: system clock divided by 1
		(RCC_CFGR_PPRE1_0 * 5) |	// APB1 prescaler 0x05: AHB clock divided by 4: понизил частоту APB1 до 42МГц
		(RCC_CFGR_PPRE2_0 * 4) |	// APB2 prescaler 0x04: AHB clock divided by 2: 84MHz
		RCC_CFGR_SW_PLL; // PLL as system clock

	while ((RCC->CFGR & RCC_CFGR_SWS) != (RCC_CFGR_SWS_0 * 2))
		;

	RCC->DCKCFGR1 = (RCC->DCKCFGR1 & ~ RCC_DCKCFGR1_TIMPRE) |
		(0 << RCC_DCKCFGR1_TIMPRE_Pos)	|	// Timers clocks prescalers selection
		0;

	#if WITHSAICLOCKFROMPIN
		RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_I2SSRC)) |
				1 * RCC_CFGR_I2SSRC |	// 1: External clock mapped on the I2S_CKIN pin used as I2S clock source
				0;
		// SAI part of DCKCFGR1
		RCC->DCKCFGR1 = (RCC->DCKCFGR1 & ~ (RCC_DCKCFGR1_SAI1SEL | RCC_DCKCFGR1_SAI2SEL)) |
			(2 * RCC_DCKCFGR1_SAI1SEL_0) |	// 10: SAI1 clock frequency = Alternate function input frequency
			(2 * RCC_DCKCFGR1_SAI2SEL_0) |	// 10: SAI2 clock frequency = Alternate function input frequency
			0;
	#elif WITHSAICLOCKFROMI2S

	#endif /* WITHSAICLOCKFROMPIN */

	//RCC->CR &= ~ RCC_CR_HSION;		//HSI DISABLE

}

#if WITHUSESAIPLL

static void
stm32f7xx_pllsai_initialize(void)
{

	/* для устройств на шине APB2 (up to 72 MHz) */
	auto uint_fast32_t
	calcdivround_saifreq(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		)
	{
		//#error TODO: check freq at outputs vsync/hsync
		return (PLLSAI_FREQ + freq / 2) / freq;
	}

#if defined (RCC_PLLSAICFGR_PLLSAIR)

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround_saifreq(display_getdotclock(get_videomode_LCD())), STM32F_LTDC_DIV_WIDTH, STM32F_LTDC_DIV_TAPS, & value, 0);
	ASSERT(value >= 2);
	PRINTF(PSTR("stm32f7xx_pllsai_initialize: value=%u, prei=%u\n"), value, prei);


	// Настройка PLLSAI
	// Частота сравнения та же самая, что и в основной PLL
	// RCC_PLLSAICFGR_PLLSAIQ используется, если для SAI используется отдельная PLL - эта.
	RCC->PLLSAICFGR = (RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN | /*RCC_PLLSAICFGR_PLLSAIQ | */ RCC_PLLSAICFGR_PLLSAIR)) |
		((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
		((value << RCC_PLLSAICFGR_PLLSAIR_Pos) & RCC_PLLSAICFGR_PLLSAIR) |	// PLLI2SR bits - output divisor, 2..7
		0;

	RCC->DCKCFGR1 = (RCC->DCKCFGR1 & ~ RCC_DCKCFGR1_PLLSAIDIVR) |
		((prei << RCC_DCKCFGR1_PLLSAIDIVR_Pos) & RCC_DCKCFGR1_PLLSAIDIVR) |	// division factor for LCD_CLK. 2: PLLSAIDIVR = /8  3: PLLSAIDIVR = /16
		0;
#else
	// Настройка PLLSAI
	// Частота сравнения та же самая, что и в основной PLL
	// RCC_PLLSAICFGR_PLLSAIQ используется, если для SAI используется отдельная PLL - эта.
	RCC->PLLSAICFGR = (RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN)) |
		((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
		0;

#endif

	RCC->CR |= RCC_CR_PLLSAION;				// Включил PLL
	while ((RCC->CR & RCC_CR_PLLSAIRDY) == 0)	// пока заработает PLL
		;
}

void hardware_set_dotclock(uint_fast32_t dotfreq)
{
	auto uint_fast32_t
	calcdivround_saifreq(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		)
	{
		//#error TODO: check freq at outputs vsync/hsync
		return (PLLSAI_FREQ + freq / 2) / freq;
	}

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround_saifreq(display_getdotclock(get_videomode_LCD())), STM32F_LTDC_DIV_WIDTH, STM32F_LTDC_DIV_TAPS, & value, 0);
	ASSERT(value >= 2);
	PRINTF(PSTR("stm32f7xx_pllsai_initialize: value=%u, prei=%u\n"), value, prei);
}

#endif /* WITHUSESAIPLL */

void sysinit_boot_disconnect(void)
{


}

// на каждом CORE
void sysinit_hwtimer_initialize(void)
{

}

// STM32F7xx Один счётчик на весь чип
void sysinit_timestamp_initialize(void)
{

}

// STM32F7xx PLL initialize
void
sysinit_pll_initialize(int forced)
{

	stm32f7xx_pll_initialize();
	stm32f7xx_pllq_initialize();	// Настроить выход PLLQ на 48 МГц
#if WITHUSESAIPLL
	stm32f7xx_pllsai_initialize();
#endif /* WITHUSESAIPLL */

	RCC->APB1ENR |= RCC_APB1ENR_PWREN;	// включить тактирование power management
	(void) RCC->APB1ENR;

}

void
SysTick_Handler(void)
{
}

void
SysTick_Handler_Active(void)
{
	spool_systimerbundle();	// При возможности вызываются столько раз, сколько произошло таймерных прерываний.
}

#if WITHELKEY
// 1/20 dot length interval timer
void
TIM3_IRQHandler(void)
{
	const portholder_t st = TIM3->SR;
	if ((st & TIM_SR_UIF) != 0)
	{
		TIM3->SR = ~ TIM_SR_UIF;	// clear UIF interrupt request
		spool_elkeybundle();
	}
}
#endif /* WITHELKEY */

void
hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	arm_hardware_set_handler_system(SysTick_IRQn, SysTick_Handler_Active);		// разрешение прерывания игнорируется для системныз векторов
	SysTick_Config(calcdivround2(BOARD_SYSTICK_FREQ, ticksfreq));	// CMSIS устанавливает SysTick_CTRL_CLKSOURCE_Msk
	arm_hardware_set_handler_system(SysTick_IRQn, SysTick_Handler_Active);		// разрешение прерывания игнорируется для системныз векторов
}

#if WITHELKEY

void
hardware_elkey_timer_initialize(void)
{
	RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;   // подаем тактирование на TIM3
	(void) RCC->APB1ENR;
	TIM3->DIER = TIM_DIER_UIE;        	 // разрешить событие от таймера

	arm_hardware_set_handler_overrealtime(TIM3_IRQn, TIM3_IRQHandler);
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_TIM3_FREQ, ticksfreq), STM32F_TIM3_TIMER_WIDTH, STM32F_TIM3_TIMER_TAPS, & value, 1);

	TIM3->PSC = ((UINT32_C(1) << prei) - 1) & TIM_PSC_PSC;
	TIM3->ARR = value;
	TIM3->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE; /* разрешить перезагрузку и включить таймер = перенесено в установку скорости - если счётчик успевал превысить значение ARR - считал до конца */
}

#endif /* WITHELKEY */

#if WITHCPUADCHW

#define NTICKSADC01(t_uS01) ((uint_fast16_t) (((uint_fast32_t) (t_uS01) * ADC_FREQ + 5) / 10000000))

void hardware_adc_initialize(void)
{
	PRINTF(PSTR("hardware_adc_initialize\n"));

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);
	// Initialization ADC

#if defined (RCC_APB2ENR_ADC2EN)
	RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_ADC2EN /* | RCC_APB2ENR_ADC3EN */);    //Затактировали АЦП
#else
	RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN /* | RCC_APB2ENR_ADC2EN | RCC_APB2ENR_ADC3EN */);    //Затактировали АЦП
#endif
	__DSB();

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_ADC_FREQ, ADC_FREQ), 0, (8 | 4 | 2), & value, 0);
	// STM32F767
	// STM32F429
	static const uint_fast8_t presc [] =
	{
		0x00,	// 00: PCLK2 divided by 2
		0x01,	// 01: PCLK2 divided by 4
		0x03,	// 11: PCLK2 divided by 8
	};
	const uint_fast32_t cycles = NTICKSADC01(10);	// в десятых долях микросекунды
	PRINTF(PSTR("hardware_adc_initialize: prei=%u, presc=0x%02X, cycles=%u\n"), prei, presc [prei], cycles);

	ADC->CCR = (ADC->CCR & ~ (ADC_CCR_ADCPRE | ADC_CCR_TSVREFE)) |
		presc [prei] * ADC_CCR_ADCPRE_0 |
	#if WITHREFSENSOR || WITHTEMPSENSOR
		ADC_CCR_TSVREFE |
	#endif /* WITHREFSENSOR || WITHTEMPSENSOR */
		0;

	NVIC_SetVector(ADC_IRQn, (uintptr_t) & ADC_IRQHandler);
	NVIC_SetPriority(ADC_IRQn, ARM_SYSTEM_PRIORITY);
	NVIC_EnableIRQ(ADC_IRQn);    //Включаем прерывания с АЦП. Обрабатывает ADC_IRQHandler()

	ADC1->CR2 &= ~ ADC_CR2_CONT;     //Сбрасываем бит. Включение одиночных преобразований.
	ADC1->SQR1 &= ~ ADC_SQR1_L;     //Выбираем преобразование с одного канала. Сканирования нет.

#if defined(STM32F767xx)
	// sampling time = 100nS .. 16uS
	const uint_fast8_t tts = 3;	// 000: 3 cycles, 001: 15 cycles 010: 28 cycles
	const uint_fast8_t ts = 3;	// 000: 3 cycles, 001: 15 cycles 010: 28 cycles
#else
	const uint_fast8_t tts = 3;	// 0..7
	const uint_fast8_t ts = 3;	// 0..7
#endif

	// 9..0 ch
	ADC1->SMPR2 =
		(ADC1->SMPR2 & ~ (ADC_SMPR2_SMP9 | ADC_SMPR2_SMP8 | ADC_SMPR2_SMP7 | ADC_SMPR2_SMP6 |
						ADC_SMPR2_SMP5 | ADC_SMPR2_SMP4 | ADC_SMPR2_SMP3 |
						ADC_SMPR2_SMP2 | ADC_SMPR2_SMP1 | ADC_SMPR2_SMP0)
				) |
		ts * (
			ADC_SMPR2_SMP9_0 | ADC_SMPR2_SMP8_0 | ADC_SMPR2_SMP7_0 | ADC_SMPR2_SMP6_0 |
			ADC_SMPR2_SMP5_0 | ADC_SMPR2_SMP4_0 | ADC_SMPR2_SMP3_0 | ADC_SMPR2_SMP2_0 |
			ADC_SMPR2_SMP1_0 | ADC_SMPR2_SMP0_0
			) |
		0;

	// 18..10 ch
	ADC1->SMPR1 =
		(ADC1->SMPR1 & ~ (ADC_SMPR1_SMP18 | ADC_SMPR1_SMP17 | ADC_SMPR1_SMP16 | ADC_SMPR1_SMP15 |
						ADC_SMPR1_SMP14 | ADC_SMPR1_SMP13 | ADC_SMPR1_SMP12 |
						ADC_SMPR1_SMP11 | ADC_SMPR1_SMP10)
				) |
		ts * (
			ADC_SMPR1_SMP18_0 | ADC_SMPR1_SMP17_0 | ADC_SMPR1_SMP16_0 | ADC_SMPR1_SMP15_0 | ADC_SMPR1_SMP14_0 |
			ADC_SMPR1_SMP13_0 | ADC_SMPR1_SMP12_0 | ADC_SMPR1_SMP11_0 | ADC_SMPR1_SMP10_0
			) |
		0;

	ADC1->SMPR1 = (ADC1->SMPR1 & ~ (ADC_SMPR1_SMP18 | ADC_SMPR1_SMP17)) |
		tts * ADC_SMPR1_SMP17_0 |		// VREF
		tts * ADC_SMPR1_SMP18_0 |		// TEMPERATURE SENSOR
		0;

	ADC1->CR1 = (ADC1->CR1 & ~ (ADC_CR1_RES | ADC_CR1_EOCIE)) |
		ADC_CR1_EOCIE |   //Включили прерываия при окончании преобразования.
	#if HARDWARE_ADCBITS == 6
		(3 << ADC_CR1_RES_Pos) |	// ADC 6-bit resolution
	#elif HARDWARE_ADCBITS == 8
		(2 << ADC_CR1_RES_Pos) |	// ADC 8-bit resolution
	#elif HARDWARE_ADCBITS == 10
		(1 << ADC_CR1_RES_Pos) |	// ADC 10-bit resolution
	#elif HARDWARE_ADCBITS == 12
		(0 << ADC_CR1_RES_Pos) |	// ADC 12-bit resolution
	#else
		#error Wrong HARDWARE_ADCBITS parameter
	#endif
		0;

	ADC1->CR2 |= ADC_CR2_ADON;	// Запуск преобразования
	local_delay_us(10);		// tSTAB
}

#endif /* WITHCPUADCHW */

#endif /* CPUSTYLE_STM32F7XX */
