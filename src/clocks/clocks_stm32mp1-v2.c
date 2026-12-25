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

#if CPUSTYLE_STM32MP1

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
	else
	{
		ASSERT(0);
	}
}
#endif /* WITHELKEY */

void
TIM5_IRQHandler(void)
{
	const portholder_t st = TIM5->SR;
	if ((st & TIM_SR_UIF) != 0)
	{
		TIM5->SR = ~ TIM_SR_UIF;	// clear UIF interrupt request
		spool_systimerbundle();	// При возможности вызываются столько раз, сколько произошло таймерных прерываний.
	}
	else
	{
		ASSERT(0);
	}
}

static volatile uint_fast32_t gtimloadvalue;

void
SecurePhysicalTimer_IRQHandler(void)
{
	PL1_SetLoadValue(gtimloadvalue);

	spool_systimerbundle();	// При возможности вызываются столько раз, сколько произошло таймерных прерываний.
}

void
hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	RCC->MP_APB1ENSETR = RCC_MP_APB1ENSETR_TIM5EN;   // подаем тактирование на TIM5
	(void) RCC->MP_APB1ENSETR;
	RCC->MP_APB1LPENSETR = RCC_MP_APB1LPENSETR_TIM5LPEN;   // подаем тактирование на TIM5
	(void) RCC->MP_APB1LPENSETR;

	TIM5->DIER = TIM_DIER_UIE;        	 // разрешить событие от таймера

	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_TIM5_FREQ, ticksfreq), STM32F_TIM5_TIMER_WIDTH, STM32F_TIM5_TIMER_TAPS, & value, 1);

	TIM5->PSC = ((UINT32_C(1) << prei) - 1);
	TIM5->ARR = value;
	TIM5->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;

	arm_hardware_set_handler_system(TIM5_IRQn, TIM5_IRQHandler);
}

#if WITHELKEY
void
hardware_elkey_timer_initialize(void)
{
	RCC->MP_APB1ENSETR = RCC_MP_APB1ENSETR_TIM3EN;   // подаем тактирование на TIM3
	(void) RCC->MP_APB1ENSETR;
	RCC->MP_APB1LPENSETR = RCC_MP_APB1LPENSETR_TIM3LPEN;   // подаем тактирование на TIM3
	(void) RCC->MP_APB1LPENSETR;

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

#define PWMTICKSFREQ 32000000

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

/* fsync=32000000, wflwidth=96000 */
/* number of dividers=53 27..80 */
/* Analyze up to 50 harmonics. */
#define BOARDDCDCSYNC 32000000 /* DCDC clock frequency */
static const struct DCDCFREQ dcdcfreqtable [] = {
	{ 27 , 30000   , 1182000 , },	/* dcdc=1185185 Hz */
	{ 29 , 1182000 , 1230000 , },	/* dcdc=1103448 Hz */
	{ 28 , 1230000 , 1278000 , },	/* dcdc=1142857 Hz */
	{ 27 , 1278000 , 2334000 , },	/* dcdc=1185185 Hz */
	{ 28 , 2334000 , 2430000 , },	/* dcdc=1142857 Hz */
	{ 27 , 2430000 , 3534000 , },	/* dcdc=1185185 Hz */
	{ 28 , 3534000 , 3630000 , },	/* dcdc=1142857 Hz */
	{ 27 , 3630000 , 4734000 , },	/* dcdc=1185185 Hz */
	{ 28 , 4734000 , 4830000 , },	/* dcdc=1142857 Hz */
	{ 27 , 4830000 , 5886000 , },	/* dcdc=1185185 Hz */
	{ 28 , 5886000 , 5982000 , },	/* dcdc=1142857 Hz */
	{ 27 , 5982000 , 7086000 , },	/* dcdc=1185185 Hz */
	{ 28 , 7086000 , 7182000 , },	/* dcdc=1142857 Hz */
	{ 27 , 7182000 , 8286000 , },	/* dcdc=1185185 Hz */
	{ 28 , 8286000 , 8382000 , },	/* dcdc=1142857 Hz */
	{ 27 , 8382000 , 9438000 , },	/* dcdc=1185185 Hz */
	{ 28 , 9438000 , 9534000 , },	/* dcdc=1142857 Hz */
	{ 27 , 9534000 , 10638000, },	/* dcdc=1185185 Hz */
	{ 28 , 10638000, 10734000, },	/* dcdc=1142857 Hz */
	{ 27 , 10734000, 11838000, },	/* dcdc=1185185 Hz */
	{ 28 , 11838000, 11934000, },	/* dcdc=1142857 Hz */
	{ 27 , 11934000, 12990000, },	/* dcdc=1185185 Hz */
	{ 28 , 12990000, 13086000, },	/* dcdc=1142857 Hz */
	{ 27 , 13086000, 14190000, },	/* dcdc=1185185 Hz */
	{ 28 , 14190000, 14286000, },	/* dcdc=1142857 Hz */
	{ 27 , 14286000, 15390000, },	/* dcdc=1185185 Hz */
	{ 28 , 15390000, 15486000, },	/* dcdc=1142857 Hz */
	{ 27 , 15486000, 16590000, },	/* dcdc=1185185 Hz */
	{ 28 , 16590000, 16686000, },	/* dcdc=1142857 Hz */
	{ 27 , 16686000, 17742000, },	/* dcdc=1185185 Hz */
	{ 28 , 17742000, 17838000, },	/* dcdc=1142857 Hz */
	{ 27 , 17838000, 18942000, },	/* dcdc=1185185 Hz */
	{ 28 , 18942000, 19038000, },	/* dcdc=1142857 Hz */
	{ 27 , 19038000, 20142000, },	/* dcdc=1185185 Hz */
	{ 28 , 20142000, 20238000, },	/* dcdc=1142857 Hz */
	{ 27 , 20238000, 21294000, },	/* dcdc=1185185 Hz */
	{ 28 , 21294000, 21390000, },	/* dcdc=1142857 Hz */
	{ 27 , 21390000, 22494000, },	/* dcdc=1185185 Hz */
	{ 28 , 22494000, 22590000, },	/* dcdc=1142857 Hz */
	{ 27 , 22590000, 23694000, },	/* dcdc=1185185 Hz */
	{ 28 , 23694000, 23790000, },	/* dcdc=1142857 Hz */
	{ 27 , 23790000, 24846000, },	/* dcdc=1185185 Hz */
	{ 28 , 24846000, 24942000, },	/* dcdc=1142857 Hz */
	{ 27 , 24942000, 26046000, },	/* dcdc=1185185 Hz */
	{ 28 , 26046000, 26142000, },	/* dcdc=1142857 Hz */
	{ 27 , 26142000, 27246000, },	/* dcdc=1185185 Hz */
	{ 28 , 27246000, 27342000, },	/* dcdc=1142857 Hz */
	{ 27 , 27342000, 28398000, },	/* dcdc=1185185 Hz */
	{ 28 , 28398000, 28494000, },	/* dcdc=1142857 Hz */
	{ 27 , 28494000, 29598000, },	/* dcdc=1185185 Hz */
	{ 28 , 29598000, 29694000, },	/* dcdc=1142857 Hz */
	{ 27 , 29694000, 30798000, },	/* dcdc=1185185 Hz */
	{ 28 , 30798000, 30846000, },	/* dcdc=1142857 Hz */
	{ 29 , 30846000, 30894000, },	/* dcdc=1103448 Hz */
	{ 27 , 30894000, 31998000, },	/* dcdc=1185185 Hz */
	{ 50 , 31998000, 32094000, },	/* dcdc=640000 Hz */
	{ 27 , 32094000, 33150000, },	/* dcdc=1185185 Hz */
	{ 30 , 33150000, 33198000, },	/* dcdc=1066666 Hz */
	{ 28 , 33198000, 33246000, },	/* dcdc=1142857 Hz */
	{ 27 , 33246000, 34350000, },	/* dcdc=1185185 Hz */
	{ 28 , 34350000, 34446000, },	/* dcdc=1142857 Hz */
	{ 27 , 34446000, 35550000, },	/* dcdc=1185185 Hz */
	{ 28 , 35550000, 35646000, },	/* dcdc=1142857 Hz */
	{ 27 , 35646000, 36702000, },	/* dcdc=1185185 Hz */
	{ 28 , 36702000, 36798000, },	/* dcdc=1142857 Hz */
	{ 27 , 36798000, 37902000, },	/* dcdc=1185185 Hz */
	{ 28 , 37902000, 37998000, },	/* dcdc=1142857 Hz */
	{ 27 , 37998000, 39102000, },	/* dcdc=1185185 Hz */
	{ 28 , 39102000, 39198000, },	/* dcdc=1142857 Hz */
	{ 27 , 39198000, 40254000, },	/* dcdc=1185185 Hz */
	{ 28 , 40254000, 40350000, },	/* dcdc=1142857 Hz */
	{ 27 , 40350000, 41454000, },	/* dcdc=1185185 Hz */
	{ 28 , 41454000, 41550000, },	/* dcdc=1142857 Hz */
	{ 27 , 41550000, 42654000, },	/* dcdc=1185185 Hz */
	{ 28 , 42654000, 42750000, },	/* dcdc=1142857 Hz */
	{ 27 , 42750000, 43806000, },	/* dcdc=1185185 Hz */
	{ 28 , 43806000, 43902000, },	/* dcdc=1142857 Hz */
	{ 27 , 43902000, 45006000, },	/* dcdc=1185185 Hz */
	{ 28 , 45006000, 45102000, },	/* dcdc=1142857 Hz */
	{ 27 , 45102000, 46206000, },	/* dcdc=1185185 Hz */
	{ 28 , 46206000, 46302000, },	/* dcdc=1142857 Hz */
	{ 27 , 46302000, 47406000, },	/* dcdc=1185185 Hz */
	{ 28 , 47406000, 47502000, },	/* dcdc=1142857 Hz */
	{ 27 , 47502000, 48558000, },	/* dcdc=1185185 Hz */
	{ 28 , 48558000, 48654000, },	/* dcdc=1142857 Hz */
	{ 27 , 48654000, 49758000, },	/* dcdc=1185185 Hz */
	{ 28 , 49758000, 49854000, },	/* dcdc=1142857 Hz */
	{ 27 , 49854000, 50958000, },	/* dcdc=1185185 Hz */
	{ 28 , 50958000, 51054000, },	/* dcdc=1142857 Hz */
	{ 27 , 51054000, 52110000, },	/* dcdc=1185185 Hz */
	{ 28 , 52110000, 52206000, },	/* dcdc=1142857 Hz */
	{ 27 , 52206000, 53310000, },	/* dcdc=1185185 Hz */
	{ 28 , 53310000, 53406000, },	/* dcdc=1142857 Hz */
	{ 27 , 53406000, 54000000, },	/* dcdc=1185185 Hz */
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

void hardware_dcdcfreq_tim17_ch1_initialize(void)
{
	const uint_fast32_t ifreq = stm32mp1_get_timg2_freq();	// TIM17 это timg2
	PRINTF("hardware_dcdcfreq_tim17_ch1_initialize: ifreq=%u\n", ifreq);
	/* TIM17_CH1 */
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_TIM17EN;   //подаем тактирование на TIM17
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_TIM17LPEN;   //подаем тактирование на TIM17
	(void) RCC->MP_APB2LPENSETR;

	TIM17->CCMR1 =
		3 * TIM_CCMR1_OC1M_0 |	// для кодов более 7 использовать TIM_CCMR1_OC1M_3. Output Compare 1 Mode = 3
		0;
	TIM17->CCER = TIM_CCER_CC1E;
	TIM17->BDTR = TIM_BDTR_MOE;
}

void hardware_dcdcfreq_tim17_ch1_setdiv(uint_fast32_t v)
{
	/* TIM17_CH1 */
	unsigned value;	/* делитель */
	const uint_fast8_t prei = calcdivider(v, STM32F_TIM4_TIMER_WIDTH, STM32F_TIM4_TIMER_TAPS, & value, 1);
	TIM17->PSC = ((UINT32_C(1) << prei) - 1) & TIM_PSC_PSC;

	TIM17->ARR = value;
	TIM17->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;	/* разрешить перезагрузку и включить таймер */
}

#endif /* (WITHDCDCFREQCTL || WITHBLPWMCTL) */

#endif /* CPUSTYLE_STM32MP1 */
