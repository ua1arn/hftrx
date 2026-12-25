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

#if CPUSTYLE_STM32F4XX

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

#endif /* CPUSTYLE_STM32F4XX */
