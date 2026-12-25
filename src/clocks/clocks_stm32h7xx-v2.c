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

void
SysTick_Handler(void)
{
}

void
SysTick_Handler_Active(void)
{
	spool_systimerbundle();
}

#if WITHELKEY
void
TIM3_IRQHandler(void)
{
	const portholder_t st = TIM3->SR;
	if ((st & TIM_SR_UIF) != 0)
	{
		TIM3->SR = ~ TIM_SR_UIF;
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
	RCC->APB1LENR |= RCC_APB1LENR_TIM3EN;   // подаем тактирование на TIM3
	(void) RCC->APB1LENR;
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

#if (WITHDCDCFREQCTL || WITHBLPWMCTL)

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

// пока для проверки работоспособности. Таблицу надо расчитать.
#define BOARDDCDCSYNC 333333 /* DCDC clock frequency */
static const struct DCDCFREQ dcdcfreqtable [] = {
  { 63, 26900000uL,  UINT32_MAX },
  { 63, 6900000uL,  26900000uL },
  { 62, 0,		6900000uL },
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

void hardware_dcdcfreq_tim16_ch1_initialize(void)
{
	/* TIM16_CH1 */
	RCC->APB2ENR |= RCC_APB2ENR_TIM16EN;   //подаем тактирование на TIM16
	(void) RCC->APB2ENR;

	TIM16->CCMR1 =
		3 * TIM_CCMR1_OC1M_0 |	// для кодов более 7 использовать TIM_CCMR1_OC1M_3. Output Compare 1 Mode = 3
		0;
	TIM16->CCER = TIM_CCER_CC1E;
	TIM16->BDTR = TIM_BDTR_MOE;
}

void hardware_dcdcfreq_tim16_ch1_setdiv(uint_fast32_t v)
{
	/* TIM16_CH1 */
	unsigned value;	/* делитель */
	const uint_fast8_t prei = calcdivider(v, STM32F_TIM4_TIMER_WIDTH, STM32F_TIM4_TIMER_TAPS, & value, 1);
	TIM16->PSC = ((UINT32_C(1) << prei) - 1) & TIM_PSC_PSC;

	TIM16->ARR = value;
	TIM16->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;	/* разрешить перезагрузку и включить таймер */
}

#endif /* (WITHDCDCFREQCTL || WITHBLPWMCTL) */

#endif /* CPUSTYLE_STM32H7XX */
