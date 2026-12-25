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

#if defined(STM32F401xC)


#elif CPUSTYLE_STM32F4XX

uint_fast32_t stm32f4xx_get_hse_freq(void)
{
#if WITHCPUXTAL
	return WITHCPUXTAL;
#elif WITHCPUXOSC
	return WITHCPUXOSC;
#else
	#warning WITHCPUXOSC or WITHCPUXTAL should be defined
	return 16000000uL;
#endif
}

uint_fast32_t stm32f4xx_get_hsi_freq(void)
{
	return HSIFREQ;	// 16 MHz
}

uint_fast32_t stm32f4xx_get_pllreference_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLCFGR & RCC_PLLCFGR_PLLM_Msk) >> RCC_PLLCFGR_PLLM_Pos;
	return stm32f4xx_get_hse_freq() / divval;
}

uint_fast32_t stm32f4xx_get_pll_freq(void)
{
	const uint_fast32_t mulval = (RCC->PLLCFGR & RCC_PLLCFGR_PLLN_Msk) >> RCC_PLLCFGR_PLLN_Pos;
	return stm32f4xx_get_pllreference_freq() * mulval;
}

uint_fast32_t stm32f4xx_get_pll_p_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLCFGR & RCC_PLLCFGR_PLLP_Msk) >> RCC_PLLCFGR_PLLP_Pos;
	return stm32f4xx_get_pll_freq() / divval;
}

uint_fast32_t stm32f4xx_get_pll_q_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLCFGR & RCC_PLLCFGR_PLLQ_Msk) >> RCC_PLLCFGR_PLLQ_Pos;
	return stm32f4xx_get_pll_freq() / divval;
}

uint_fast32_t stm32f4xx_get_plli2s_freq(void)
{
	const uint_fast32_t mulval = (RCC->PLLI2SCFGR & RCC_PLLI2SCFGR_PLLI2SN_Msk) >> RCC_PLLI2SCFGR_PLLI2SN_Pos;
	return stm32f4xx_get_pllreference_freq() * mulval;
}

uint_fast32_t stm32f4xx_get_plli2s_q_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLI2SCFGR & RCC_PLLI2SCFGR_PLLI2SQ_Msk) >> RCC_PLLI2SCFGR_PLLI2SQ_Pos;
	return stm32f4xx_get_plli2s_freq() / divval;
}

uint_fast32_t stm32f4xx_get_plli2s_r_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLI2SCFGR & RCC_PLLI2SCFGR_PLLI2SR_Msk) >> RCC_PLLI2SCFGR_PLLI2SR_Pos;
	return stm32f4xx_get_plli2s_freq() / divval;
}

uint_fast32_t stm32f4xx_get_pllsai_freq(void)
{
	const uint_fast32_t mulval = (RCC->PLLSAICFGR & RCC_PLLSAICFGR_PLLSAIN_Msk) >> RCC_PLLSAICFGR_PLLSAIN_Pos;
	return stm32f4xx_get_pllreference_freq() * mulval;
}

uint_fast32_t stm32f4xx_get_pllsai_q_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLSAICFGR & RCC_PLLSAICFGR_PLLSAIQ_Msk) >> RCC_PLLSAICFGR_PLLSAIQ_Pos;
	return stm32f4xx_get_pllsai_freq() / divval;
}

uint_fast32_t stm32f4xx_get_pllsai_r_freq(void)
{
	const uint_fast32_t divval = (RCC->PLLSAICFGR & RCC_PLLSAICFGR_PLLSAIR_Msk) >> RCC_PLLSAICFGR_PLLSAIR_Pos;
	return stm32f4xx_get_pllsai_freq() / divval;
}

uint_fast32_t stm32f4xx_get_sysclk_freq(void)
{
	//	00: HSI oscillator used as the system clock
	//	01: HSE oscillator used as the system clock
	//	10: PLL used as the system clock
	//	11: not applicable
	switch ((RCC->CFGR & RCC_CFGR_SW_Msk) >> RCC_CFGR_SW_Pos)
	{
	default:
	case 0x00:
		return stm32f4xx_get_hsi_freq();
	case 0x01:
		return stm32f4xx_get_hse_freq();
	case 0x02:
		return stm32f4xx_get_pll_p_freq();
	}
}

uint_fast32_t stm32f4xx_get_ahb_freq(void)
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
	switch ((RCC->CFGR & RCC_CFGR_HPRE_Msk) >> RCC_CFGR_HPRE_Pos)
	{
	default:
	case 0x00:
		return stm32f4xx_get_sysclk_freq();
	case 0x08:
		return stm32f4xx_get_sysclk_freq() / 2;
	case 0x09:
		return stm32f4xx_get_sysclk_freq() / 4;
	case 0x0A:
		return stm32f4xx_get_sysclk_freq() / 8;
	case 0x0B:
		return stm32f4xx_get_sysclk_freq() / 16;
	case 0x0C:
		return stm32f4xx_get_sysclk_freq() / 64;
	case 0x0D:
		return stm32f4xx_get_sysclk_freq() / 128;
	case 0x0E:
		return stm32f4xx_get_sysclk_freq() / 256;
	case 0x0F:
		return stm32f4xx_get_sysclk_freq() / 512;
	}
}

uint_fast32_t stm32f4xx_get_hclk_freq(void)
{
	return stm32f4xx_get_ahb_freq();
}

// PPRE2: APB high-speed prescaler (APB2)
uint_fast32_t stm32f4xx_get_apb2_freq(void)
{
	const uint_fast32_t ppre2 = (RCC->CFGR & RCC_CFGR_PPRE2_Msk) >> RCC_CFGR_PPRE2_Pos;
	switch (ppre2)
	{
	default:
	case 0x00:
		return stm32f4xx_get_ahb_freq();
	case 0x04:
		return stm32f4xx_get_ahb_freq() / 2;
	case 0x05:
		return stm32f4xx_get_ahb_freq() / 4;
	case 0x06:
		return stm32f4xx_get_ahb_freq() / 8;
	case 0x07:
		return stm32f4xx_get_ahb_freq() / 16;
	}
}

// PPRE1: APB Low speed prescaler (APB1)
uint_fast32_t stm32f4xx_get_apb1_freq(void)
{
	const uint_fast32_t ppre1 = (RCC->CFGR & RCC_CFGR_PPRE1_Msk) >> RCC_CFGR_PPRE1_Pos;
	switch (ppre1)
	{
	default:
	case 0x00:
		return stm32f4xx_get_ahb_freq();
	case 0x04:
		return stm32f4xx_get_ahb_freq() / 2;
	case 0x05:
		return stm32f4xx_get_ahb_freq() / 4;
	case 0x06:
		return stm32f4xx_get_ahb_freq() / 8;
	case 0x07:
		return stm32f4xx_get_ahb_freq() / 16;
	}
}
// PPRE2: APB high-speed prescaler (APB2)
uint_fast32_t stm32f4xx_get_apb2timer_freq(void)
{
	const uint_fast32_t timpre  = (RCC->DCKCFGR & RCC_DCKCFGR_TIMPRE_Msk) >> RCC_DCKCFGR_TIMPRE_Pos;
	const uint_fast32_t ppre2 = (RCC->CFGR & RCC_CFGR_PPRE2_Msk) >> RCC_CFGR_PPRE2_Pos;
	//	0: If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, TIMxCLK = PCLKx. Otherwise, the timer clock frequencies are set to
	//	twice to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 2xPCLKx.
	//	1:If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, 2 or 4, TIMxCLK = HCLK. Otherwise, the timer clock frequencies are set
	//	to four times to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 4xPCLKx.
	switch (ppre2)
	{
	default:
	case 0x00:	// /1
		return timpre ? stm32f4xx_get_hclk_freq() : stm32f4xx_get_ahb_freq();
	case 0x04:	// /2
		return timpre ? stm32f4xx_get_hclk_freq() : stm32f4xx_get_ahb_freq();
	case 0x05:	// /4
		return timpre ? stm32f4xx_get_hclk_freq() : stm32f4xx_get_ahb_freq() / 2;
	case 0x06:	// /8
		return timpre ? stm32f4xx_get_ahb_freq() / 2 : stm32f4xx_get_ahb_freq() / 4;
	case 0x07:	// /16
		return timpre ? stm32f4xx_get_ahb_freq() / 4 : stm32f4xx_get_ahb_freq() / 8;
	}
}

// PPRE1: APB Low speed prescaler (APB1)
uint_fast32_t stm32f4xx_get_apb1timer_freq(void)
{
	const uint_fast32_t timpre  = (RCC->DCKCFGR & RCC_DCKCFGR_TIMPRE_Msk) >> RCC_DCKCFGR_TIMPRE_Pos;
	const uint_fast32_t ppre1 = (RCC->CFGR & RCC_CFGR_PPRE1_Msk) >> RCC_CFGR_PPRE1_Pos;
	//	0: If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, TIMxCLK = PCLKx. Otherwise, the timer clock frequencies are set to
	//	twice to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 2xPCLKx.
	//	1:If the APB prescaler (PPRE1, PPRE2 in the RCC_CFGR register) is configured to a
	//	division factor of 1, 2 or 4, TIMxCLK = HCLK. Otherwise, the timer clock frequencies are set
	//	to four times to the frequency of the APB domain to which the timers are connected:
	//	TIMxCLK = 4xPCLKx.
	switch (ppre1)
	{
	default:
	case 0x00:	// /1
		return timpre ? stm32f4xx_get_hclk_freq() : stm32f4xx_get_ahb_freq();
	case 0x04:	// /2
		return timpre ? stm32f4xx_get_hclk_freq() : stm32f4xx_get_ahb_freq();
	case 0x05:	// /4
		return timpre ? stm32f4xx_get_hclk_freq() : stm32f4xx_get_ahb_freq() / 2;
	case 0x06:	// /8
		return timpre ? stm32f4xx_get_ahb_freq() / 2 : stm32f4xx_get_ahb_freq() / 4;
	case 0x07:	// /16
		return timpre ? stm32f4xx_get_ahb_freq() / 4 : stm32f4xx_get_ahb_freq() / 8;
	}
}

uint_fast32_t stm32f4xx_get_spi1_freq(void)
{
	return stm32f4xx_get_apb2_freq();
}

uint_fast32_t stm32f4xx_get_tim3_freq(void)
{
	return stm32f4xx_get_apb1timer_freq();
}

#define BOARD_SYSTICK_FREQ (stm32f4xx_get_sysclk_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора
#define BOARD_TIM3_FREQ (stm32f4xx_get_tim3_freq())
#define BOARD_ADC_FREQ (stm32f4xx_get_apb2_freq())
#define BOARD_USART1_FREQ (stm32f4xx_get_apb1_freq())	// TODO: verify

// Настроить выход PLLQ на 48 МГц
uint_fast32_t stm32f7xx_pllq_initialize(void)
{
	const uint32_t stm32f4xx_pllq = calcdivround2(stm32f4xx_get_pll_freq(), 48000000uL);	// Как было сделано при инициализации PLL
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

static void
stm32f4xx_pll_initialize(void)
{
	//const unsigned PLL1M = REF1_MUL;		// N умножитель в PLL1
	//const unsigned PLL1P = PLL1_P;			//  делитель перед SYSTEM CLOCK MUX в PLL1
	//const unsigned PLL1Q = PLL1_Q;			// делитель на выход 48 МГц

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

	#if WITHCPUXTAL
		// Внешний кварцевый резонатор
		RCC->CR = (RCC->CR & ~ RCC_CR_HSEBYP) | RCC_CR_HSEON;	// включаю внешний генератор
		while ((RCC->CR & RCC_CR_HSERDY) == 0)	// жду пока не заработает
			;

		RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLSRC) | RCC_PLLCFGR_PLLSRC_HSE;//HSE - исчтоник для PLL

	#else /* WITHCPUXTAL */
		// внутренний RC генератор 16 МГц
		RCC->PLLCFGR = (RCC->PLLCFGR & ~ RCC_PLLCFGR_PLLSRC) | RCC_PLLCFGR_PLLSRC_HSI;//HSI - исчтоник для PLL

	#endif /* WITHCPUXTAL */



	RCC->PLLCFGR = (RCC->PLLCFGR & ~ (RCC_PLLCFGR_PLLM | RCC_PLLCFGR_PLLN | RCC_PLLCFGR_PLLP)) |
		((REF1_DIV * RCC_PLLCFGR_PLLM_0) & RCC_PLLCFGR_PLLM) |
		((REF1_MUL * RCC_PLLCFGR_PLLN_0) & RCC_PLLCFGR_PLLN) |
#if PLL1_P == 4
		((1 * RCC_PLLCFGR_PLLP_0) & RCC_PLLCFGR_PLLP) |	// 0: VCO / 2, 1: VCO / 4
#else
		((0 * RCC_PLLCFGR_PLLP_0) & RCC_PLLCFGR_PLLP) |	// 0: VCO / 2, 1: VCO / 4
#endif
		0;

	RCC->CR |= RCC_CR_PLLON;				// Включил PLL

#if defined (PWR_CR_VOS_0)

	// Use overdrive
	RCC->APB1ENR |= RCC_APB1ENR_PWREN;	// включить тактирование power management
	__DSB();

	PWR->CR = (PWR->CR & ~ (PWR_CR_VOS)) |
		3 * PWR_CR_VOS_0 |
		0;

	#if defined (PWR_CR_ODEN)
		// Over Drive enable
		PWR->CR |= PWR_CR_ODEN;
		__DSB();
		while((PWR->CSR & PWR_CSR_ODRDY) == 0)
			;
		// Over Drive switch enabled
		PWR->CR |= PWR_CR_ODSWEN;
		__DSB();
		while((PWR->CSR & PWR_CSR_ODSWRDY) == 0)
			;
	#endif /* defined (PWR_CR_ODEN) */

#endif /* (PWR_CR_VOS_0) */

	while ((RCC->CR & RCC_CR_PLLRDY) == 0)	// пока заработает PLL
		;

	const portholder_t flash_acr_latency = HARDWARE_FLASH_LATENCY; // Задержка для работы с памятью 5 WS for 168 MHz at 3.3 volt
	/* Блок настройки ФЛЭШ */
	/* Reserved bits must be kept cleared. */
    //static const uint32_t REVISION_Z = 0x10010000;	// У STM32F407/STM32F417 prefetch включать только в "Z"
	FLASH->ACR =
		FLASH_ACR_DCEN |		// Включил КЭШ данных
		FLASH_ACR_ICEN |		// Включил КЭШ команд
		//((DBGMCU->IDCODE & DBGMCU_IDCODE_REV_ID) == REVISION_Z ? FLASH_ACR_PRFTEN : 0) |		// Включил Pefetch для ускорения
		FLASH_ACR_PRFTEN |
		flash_acr_latency |		//Задержка для работы с памятью
		0;

	while ((FLASH->ACR & FLASH_ACR_LATENCY) != flash_acr_latency)
		;

	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_SW)) |
#if defined(STM32F401xC)
		(RCC_CFGR_HPRE_0 * 8) |		// AHB clock division factor. 0x08: system clock divided by 2s
		(RCC_CFGR_PPRE1_0 * 4) |	// APB1 prescaler 0x05: AHB clock divided by 2: понизил частоту APB1 до 42МГц
		(RCC_CFGR_PPRE2_0 * 0) |	// APB2 prescaler 0x04: AHB clock divided by 1: 84MHz
#else
		(RCC_CFGR_HPRE_0 * 0) |		// AHB clock division factor. 0x00: system clock divided by 1
		(RCC_CFGR_PPRE1_0 * 5) |	// APB1 prescaler 0x05: AHB clock divided by 4: понизил частоту APB1 до 42МГц
		(RCC_CFGR_PPRE2_0 * 4) |	// APB2 prescaler 0x04: AHB clock divided by 2: 84MHz
#endif
		RCC_CFGR_SW_PLL | // PLL as system clock
		0;

	while ((RCC->CFGR & RCC_CFGR_SWS) != (RCC_CFGR_SWS_0 * 2))
		;

#if defined (RCC_DCKCFGR_TIMPRE)
	RCC->DCKCFGR = (RCC->DCKCFGR & ~ RCC_DCKCFGR_TIMPRE) |
		((0x00 * MASK2LSB(RCC_DCKCFGR_TIMPRE)) & RCC_DCKCFGR_TIMPRE)	|	// Timers clocks prescalers selection
		0;
#endif /*  defined (RCC_DCKCFGR_TIMPRE) */

	//RCC->CR &= ~ RCC_CR_HSION;		//HSI DISABLE


#if WITHCPUXTAL
	// HSI (16 MHz RC) off
	//RCC->CR &= ~ RCC_CR_HSION;
#endif
}

#if WITHUSESAIPLL

static void
stm32f4xx_pllsai_initialize(void)
{
	//#error TODO: write code to imitialize SAI PLL and LTDC output divisor
	/* для устройств на шине APB2 (up to 72 MHz) */
	auto uint_fast32_t
	calcdivround_saifreq(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		)
	{
		//#error TODO: check freq at outputs vsync/hsync
		return (stm32f4xx_get_pllsai_freq() + freq / 2) / freq;
	}

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround_saifreq(display_getdotclock(get_videomode_LCD())), STM32F_LTDC_DIV_WIDTH, STM32F_LTDC_DIV_TAPS, & value, 0);
	ASSERT(value >= 2);
	PRINTF(PSTR("stm32f4xx_pllsai_initialize: value=%u, prei=%u\n"), value, prei);
	// Настройка PLLSAI
	// Частота сравнения та же самая, что и в основной PLL
	// RCC_PLLSAICFGR_PLLSAIQ используется, если для SAI используется отдельная PLL - эта.
	RCC->PLLSAICFGR = (RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN | /*RCC_PLLSAICFGR_PLLSAIQ | */ RCC_PLLSAICFGR_PLLSAIR)) |
		((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
		((value * RCC_PLLSAICFGR_PLLSAIR_0) & RCC_PLLSAICFGR_PLLSAIR) |	// PLLI2SR bits - output divisor, 2..7
		0;

	RCC->DCKCFGR = (RCC->DCKCFGR & ~ RCC_DCKCFGR_PLLSAIDIVR) |
		((prei << RCC_DCKCFGR_PLLSAIDIVR_Pos) & RCC_DCKCFGR_PLLSAIDIVR) |	// division factor for LCD_CLK. 2: PLLSAIDIVR = /8  3: PLLSAIDIVR = /16
		0;

	RCC->CR |= RCC_CR_PLLSAION;				// Включил PLL
	while ((RCC->CR & RCC_CR_PLLSAIRDY) == 0)	// пока заработает PLL
		;
}

void hardware_set_dotclock(uint_fast32_t dotfreq)
{
	//#error TODO: write code to imitialize SAI PLL and LTDC output divisor
	/* для устройств на шине APB2 (up to 72 MHz) */
	auto uint_fast32_t
	calcdivround_saifreq(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		)
	{
		//#error TODO: check freq at outputs vsync/hsync
		return (stm32f4xx_get_pllsai_freq() + freq / 2) / freq;
	}

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround_saifreq(display_getdotclock(get_videomode_LCD())), STM32F_LTDC_DIV_WIDTH, STM32F_LTDC_DIV_TAPS, & value, 0);
	ASSERT(value >= 2);
	// Настройка PLLSAI
	// Частота сравнения та же самая, что и в основной PLL
	// RCC_PLLSAICFGR_PLLSAIQ используется, если для SAI используется отдельная PLL - эта.
	RCC->PLLSAICFGR = (RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN | /*RCC_PLLSAICFGR_PLLSAIQ | */ RCC_PLLSAICFGR_PLLSAIR)) |
		((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
		((value * RCC_PLLSAICFGR_PLLSAIR_0) & RCC_PLLSAICFGR_PLLSAIR) |	// PLLI2SR bits - output divisor, 2..7
		0;

	RCC->DCKCFGR = (RCC->DCKCFGR & ~ RCC_DCKCFGR_PLLSAIDIVR) |
		((prei << RCC_DCKCFGR_PLLSAIDIVR_Pos) & RCC_DCKCFGR_PLLSAIDIVR) |	// division factor for LCD_CLK. 2: PLLSAIDIVR = /8  3: PLLSAIDIVR = /16
		0;

	RCC->CR |= RCC_CR_PLLSAION;				// Включил PLL
	while ((RCC->CR & RCC_CR_PLLSAIRDY) == 0)	// пока заработает PLL
		;
}

#endif /* WITHUSESAIPLL */

static void
stm32f4xx_MCOx_test(void)
{
	if (0)
	{
		// Тестирование тактовой частоты - подача на сигнал MCO1
		RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_MCO1 | RCC_CFGR_MCO1PRE)) |
			6 * RCC_CFGR_MCO1PRE_0 |	// Смотрим sysclk / 4
			0 * RCC_CFGR_MCO1_0 |	// 0: sysclk
			0;
		arm_hardware_pioa_altfn50(UINT32_C(1) << 8, AF_SYSTEM);	// PA8, AF=0: MCO1
		for (;;)
			;
	}
	if (0)
	{
		// Тестирование тактовой частоты - подача на сигнал MCO2
		RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_MCO2 | RCC_CFGR_MCO2PRE)) |
			6 * RCC_CFGR_MCO2PRE_0 |	// Смотрим sysclk / 4
			0 * RCC_CFGR_MCO2_0 |	// 0: sysclk
			0;
		arm_hardware_pioc_altfn50(UINT32_C(1) << 9, AF_SYSTEM);	// PC9, AF=0: MCO2
		for (;;)
			;
	}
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
	arm_hardware_set_handler_system(SysTick_IRQn, SysTick_Handler_Active);
	SysTick_Config(calcdivround2(BOARD_SYSTICK_FREQ, ticksfreq));
	arm_hardware_set_handler_system(SysTick_IRQn, SysTick_Handler_Active);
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
	TIM3->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;
}

#endif /* WITHELKEY */

#if WITHCPUADCHW

#define NTICKSADC01(t_uS01) ((uint_fast16_t) (((uint_fast32_t) (t_uS01) * ADC_FREQ + 5) / 10000000))

void hardware_adc_initialize(void)
{
	PRINTF(PSTR("hardware_adc_initialize\n"));

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);

#if defined (RCC_APB2ENR_ADC2EN)
	RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_ADC2EN /* | RCC_APB2ENR_ADC3EN */);
#else
	RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN /* | RCC_APB2ENR_ADC2EN | RCC_APB2ENR_ADC3EN */);
#endif
	__DSB();

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_ADC_FREQ, ADC_FREQ), 0, (8 | 4 | 2), & value, 0);
	static const uint_fast8_t presc [] =
	{
		0x00,	// 00: PCLK2 divided by 2
		0x01,	// 01: PCLK2 divided by 4
		0x03,	// 11: PCLK2 divided by 8
	};
	const uint_fast32_t cycles = NTICKSADC01(10);
	PRINTF(PSTR("hardware_adc_initialize: prei=%u, presc=0x%02X, cycles=%u\n"), prei, presc [prei], cycles);

	ADC->CCR = (ADC->CCR & ~ (ADC_CCR_ADCPRE | ADC_CCR_TSVREFE)) |
		presc [prei] * ADC_CCR_ADCPRE_0 |
	#if WITHREFSENSOR || WITHTEMPSENSOR
		ADC_CCR_TSVREFE |
	#endif /* WITHREFSENSOR || WITHTEMPSENSOR */
		0;

	NVIC_SetVector(ADC_IRQn, (uintptr_t) & ADC_IRQHandler);
	NVIC_SetPriority(ADC_IRQn, ARM_SYSTEM_PRIORITY);
	NVIC_EnableIRQ(ADC_IRQn);

	ADC1->CR2 &= ~ ADC_CR2_CONT;
	ADC1->SQR1 &= ~ ADC_SQR1_L;

	const uint_fast8_t tts = 3;	// 0..7
	const uint_fast8_t ts = 3;	// 0..7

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
		ADC_CR1_EOCIE |
	#if HARDWARE_ADCBITS == 6
		(3 << ADC_CR1_RES_Pos) |
	#elif HARDWARE_ADCBITS == 8
		(2 << ADC_CR1_RES_Pos) |
	#elif HARDWARE_ADCBITS == 10
		(1 << ADC_CR1_RES_Pos) |
	#elif HARDWARE_ADCBITS == 12
		(0 << ADC_CR1_RES_Pos) |
	#else
		#error Wrong HARDWARE_ADCBITS parameter
	#endif
		0;

	ADC1->CR2 |= ADC_CR2_ADON;
	local_delay_us(10);
}

#endif /* WITHCPUADCHW */

#endif /* defined(STM32F401xC) / CPUSTYLE_STM32F4XX */
