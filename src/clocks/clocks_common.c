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

uint_fast32_t
calcdivround2(
	uint_fast64_t ref,	/* частота на входе делителя, в герцах. */
	uint_fast64_t freq	/* требуемая частота на выходе делителя, в герцах. */
	)
{
	return (ref < freq) ? 1 : ((ref + freq / 2) / freq);
}

// подсчёт ненулевых битов в числе
static uint_fast8_t
countbits(
	uint_fast32_t v		// число на анализ
	)
{
	uint_fast8_t n;

	for (n = 0; v != 0; )
	{
		n += !! (v & 0x01);
		v >>= 1;
	}
	return n;
}

// возврат позиции старшего значащего бита в числе
static uint_fast8_t
countbits2(
	uint_fast32_t v		// число на анализ
	)
{
	uint_fast8_t n;

	for (n = 0; v != 0; ++ n)
		v >>= 1;

	return n;
}


// Расчёт параметров предделителя (степень 2-ки) и делителя по заданному коэффициенту деления
static uint_fast8_t
calcdivider0(
	uint_fast32_t divisor, // ожидаемый коэффициент деления всей системы
	uint_fast8_t width,			// количество разрядов в счётчике
	uint_fast32_t taps,			// маска битов - выходов прескалера. 0x01 - означает bypass, 0x02 - делитель на 2... 0x400 - делитель на 1024
	unsigned * dvalue,		// Значение для записи в регистр сравнения делителя
	uint_fast8_t substract)
{
	const uint_fast8_t rbmax = 31; //позиция старшего значащего бита в маске TAPS
	uint_fast8_t rb, rbi;
	uint_fast32_t prescaler = 1;

	for (rb = rbi = 0; rb <= rbmax; ++ rb, prescaler *= 2)
	{
		if ((taps & prescaler) != 0)
		{
			// такой предделитель существует.
			const uint_fast32_t modulus = ((divisor + prescaler / 2) / prescaler) - substract;
			if (countbits2(modulus) <= width)
			{
				// найдена подходящая комбинация
				// rb - степень двойки - деление предделителя.
				// rbi - номер кода для записи в регистр предделителя.
				// modulus - что загрузить в регистр сравнения делителя.
				* dvalue = (unsigned) modulus;
				return rbi;
			}
			++ rbi;		// переходим к следующему предделителю в списке.
		}
	}

	return UINT8_MAX;
}

uint_fast8_t
calcdivider(
	uint_fast32_t divisor, // ожидаемый коэффициент деления всей системы
	uint_fast8_t width,			// количество разрядов в счётчике
	uint_fast32_t taps,			// маска битов - выходов прескалера. 0x01 - означает bypass, 0x02 - делитель на 2... 0x400 - делитель на 1024
	unsigned * dvalue,		// Значение для записи в регистр сравнения делителя
	uint_fast8_t substract)
{
	const uint_fast8_t prei = calcdivider0(divisor, width, taps, dvalue, substract);
	if (prei == UINT8_MAX)
	{
		const uint_fast8_t rbi = countbits(taps);
		// Не подобрать комбинацию прескалера и делителя для ожидаемого коэффициента деления.
		PRINTF("calcdivider: no parameters for divisor=%u, width=%u, taps=%08X\n", (unsigned) divisor, (unsigned) width, (unsigned) taps);
		* dvalue = (UINT64_C(1) << width) - 1;	// просто пустышка - максимальный делитель
		return rbi ? (rbi - 1) : 0;	// если надо обраьатывать невозможность подбора - возврат rbmax
	}
	return prei;
}

uint_fast8_t
calcdividerselect(
	uint_fast32_t freq, // желаемая частота на выходе
	const freqsrc_t * tbl,
	size_t n,
	uint_fast8_t width,			// количество разрядов в счётчике
	uint_fast32_t taps,			// маска битов - выходов прескалера. 0x01 - означает bypass, 0x02 - делитель на 2... 0x400 - делитель на 1024
	unsigned * dvalue,		// Значение для записи в регистр сравнения делителя
	unsigned * sel,		// выбраный источник
	uint_fast8_t substract)
{
	unsigned i;
	for (i = 0; n --; ++ i, ++ tbl)
	{
		const uint_fast32_t divisor = calcdivround2(tbl->clk, freq);
		const uint_fast8_t prei = calcdivider0(divisor, width, taps, dvalue, substract);
		if (prei != UINT8_MAX)
		{
			* sel = tbl->sel;
			return prei;
		}
	}
	const uint_fast8_t rbi = countbits(taps);
	// Не подобрать комбинацию прескалера и делителя для ожидаемого коэффициента деления.
	PRINTF("calcdivider: no parameters for freq=%u, width=%u, taps=%08X\n", (unsigned) freq, (unsigned) width, (unsigned) taps);
	* dvalue = (UINT64_C(1) << width) - 1;	// просто пустышка - максимальный делитель
	* sel = 0;
	return rbi ? (rbi - 1) : 0;	// если надо обраьатывать невозможность подбора - возврат rbmax
}

void hardware_spi_io_delay(void)
{
#if	CPUSTYLE_ARM_CM3 || CPUSTYLE_ARM_CM4 || CPUSTYLE_ARM_CM7
	__DSB();
	//__ISB();
	__NOP();
	__NOP();
#elif	CPUSTYLE_ARM_CM0
	__NOP();
#elif _WIN32
#endif
}

#if CPUSTYLE_ALLWINNER && defined (SID)
//	https://github.com/torvalds/linux/blob/master/drivers/nvmem/sunxi_sid.c#L62

#define SUN8I_SID_OFFSET_MASK	0x1FF
#define SUN8I_SID_OFFSET_SHIFT	16
#define SUN8I_SID_OP_LOCK	(0xAC << 8)
#define SUN8I_SID_READ		(UINT32_C(1) << 1)

uint_fast32_t allwnr_sid_read(unsigned offs)
{
	ASSERT(! (offs % 4));
	SID->SID_PRCTL = ((offs & SUN8I_SID_OFFSET_MASK) << SUN8I_SID_OFFSET_SHIFT) | SUN8I_SID_OP_LOCK | SUN8I_SID_READ;
	while ((SID->SID_PRCTL & (UINT32_C(1) << 1)) != 0)
		;
	const uint_fast32_t val = SID->SID_RDKEY;
	SID->SID_PRCTL = 0;
	return val;
}
#endif /* CPUSTYLE_ALLWINNER && defined (SID) */


// Поддержка для функций диагностики быстродействия BEGINx_STAMP/ENDx_STAMP - audio.c
// получение частоты, с которой инкрементируется счетчик
dbgcountfast_t cpu_getdebugticksfreq(void)
{
	return SystemCoreClock;//CPU_FREQ;
#if WITHISBOOTLOADER
	return CPU_FREQ;	// пока ОЗУ не инициализированно
#else /* WITHISBOOTLOADER */
	return SystemCoreClock;//CPU_FREQ;
#endif /* WITHISBOOTLOADER */
}

// получение маски на разрядность аппаратного счётчика
dbgcountfast_t cpu_getdebugticksmask(void)
{
#if __CORTEX_M == 3U || __CORTEX_M == 4U || __CORTEX_M == 7U
	return UINT32_C(0xFFFFFFFF);	// DWT->CYCCNT width is 32

#elif defined(__aarch64__)
	return UINT64_C(0xFFFFFFFFFFFFFFFF);	// PMCCNTR width is 64

#elif ((__CORTEX_A != 0) || CPUSTYLE_ARM9)
	return UINT32_C(0xFFFFFFFF);	// PMCCNTR width is 32

#elif defined(__riscv)
	return UINT64_C(0xFFFFFFFFFFFFFFFF);	// mcycle width is 64

#else
	#warning Wrong CPUSTYLE_xxx - cpu_getdebugticks, local_delay_us can not work
	return UINT32_C(0xFFFFFFFF);

#endif
}

// Поддержка для функций диагностики быстродействия BEGINx_STAMP/ENDx_STAMP - audio.c
// получение из аппаратного счетчика монотонно увеличивающегося кода
// see sysinit_perfmeter_initialize() in hardware.c
// Счетчик увеличивается с частотой процессора

dbgcountfast_t cpu_getdebugticks(void)
{
#if __CORTEX_M == 3U || __CORTEX_M == 4U || __CORTEX_M == 7U
	return DWT->CYCCNT;	// use TIMESTAMP_GET();

#elif defined(__aarch64__)
	return __get_PMCCNTR_EL0();

#elif ((__CORTEX_A != 0) || CPUSTYLE_ARM9)
	if (0)
	{
		uint64_t result;
		// MRRC{<c>}{<q>} <coproc>, {#}<opc1>, <Rt>, <Rt2>, <CRm>
		// cp, op1, Rt, CRm
		__get_CP64(15, 9, result, 0);
		return result;
	}
	{
		uint32_t result;
		// Read CCNT Register
		//	MRC p15, 0, <Rt>, c9, c13, 0 : Read PMCCNTR into Rt
		//	MCR p15, 0, <Rt>, c9, c13, 0 : Write Rt to PMCCNTR
		//asm volatile ("MRC p15, 0, %0, c9, c13, 0\t\n": "=r"(value));
		__get_CP(15, 0, result, 9, 13, 0);
		return result;
	}

#elif defined(__riscv)

	return csr_read_mcycle();

#else
	#warning Wrong CPUSTYLE_xxx - cpu_getdebugticks, local_delay_us can not work
	return 0;

#endif
}


#if CPUSTYLE_ALLWINNER && defined (TIMESTAMP_STA)
// Allwinner timestamp registers

hwtimcountfast_t timestamp_getticks(void)
{
	uint_fast32_t high1, high2;

	high1 = TIMESTAMP_STA->CNT_HI_REG;
	for (;;)
	{
		uint_fast32_t low;

		low = TIMESTAMP_STA->CNT_LOW_REG;
		high2 = TIMESTAMP_STA->CNT_HI_REG;
		if (high1 == high2)
			return ((uint_fast64_t) high2 << 32) | low;
		low = TIMESTAMP_STA->CNT_LOW_REG;
		high1 = TIMESTAMP_STA->CNT_HI_REG;
		if (high1 == high2)
			return ((uint_fast64_t) high1 << 32) | low;
	}

}

hwtimcountfast_t timestamp_getmask(void)
{
	return UINT64_C(0xFFFFFFFFFFFFFFFF);	// TIMESTAMP_STA->CNT width is 64
}

hwtimcountfast_t timestamp_getfreq(void)
{
	return TIMESTAMP_CTRL->CNT_FREQID_REG;
}

#elif CPUSTYLE_ALLWINNER && defined (CNT64)
// Allwinner timestamp registers

hwtimcountfast_t timestamp_getticks(void)
{
	uint_fast32_t high1, high2;

	high1 = CNT64->CNT64_HI_REG;
	for (;;)
	{
		uint_fast32_t low;

		low = CNT64->CNT64_LOW_REG;
		high2 = CNT64->CNT64_HI_REG;
		if (high1 == high2)
			return ((uint_fast64_t) high2 << 32) | low;
		low = CNT64->CNT64_LOW_REG;
		high1 = CNT64->CNT64_HI_REG;
		if (high1 == high2)
			return ((uint_fast64_t) high1 << 32) | low;
	}

}

hwtimcountfast_t timestamp_getmask(void)
{
	return UINT64_C(0xFFFFFFFFFFFFFFFF);	// TIMESTAMP_STA->CNT width is 64
}

hwtimcountfast_t timestamp_getfreq(void)
{
	return (hwtimcountfast_t) WITHCPUXTAL;
}

#elif defined STGENR
// STM32MP1 tmestamp registers

hwtimcountfast_t timestamp_getticks(void)
{
	uint_fast32_t high1, high2;

	high1 = STGENR->CNTCVU;
	for (;;)
	{
		uint_fast32_t low;

		low = STGENR->CNTCVL;
		high2 = STGENR->CNTCVU;
		if (high1 == high2)
			return ((uint_fast64_t) high2 << 32) | low;
		low = STGENR->CNTCVL;
		high1 = STGENR->CNTCVU;
		if (high1 == high2)
			return ((uint_fast64_t) high1 << 32) | low;
	}

}

hwtimcountfast_t timestamp_getmask(void)
{
	return UINT64_C(0xFFFFFFFFFFFFFFFF);	// TIMESTAMP_STA->CNT width is 64
}

hwtimcountfast_t timestamp_getfreq(void)
{
	return STGENC->CNTFID0;
}

#else

#warning timestamp_getticks replaced by debug counter

hwtimcountfast_t timestamp_getticks(void)
{
	return cpu_getdebugticks();
}
hwtimcountfast_t timestamp_getmask(void)
{
	return cpu_getdebugticksmask();
}

hwtimcountfast_t timestamp_getfreq(void)
{
	return cpu_getdebugticksfreq();
}

#endif /* WITHONETIMESTAMP */

hwtimcountfast_t timestamp_get_us(uint_fast32_t timeUS)
{
	return timeUS == LOCAL_WAITINFINITY ?
			timestamp_getmask() :
			timeUS * (timestamp_getfreq() / (1000 * 1000));
}

hwtimcountfast_t timestamp_get_ms(uint_fast32_t timeMS)
{
	return timeMS == LOCAL_WAITINFINITY ?
			timestamp_getmask() :
			timeMS * (timestamp_getfreq() / 1000);
}

// получение интервала, прошедшего с момента start
hwtimcountfast_t timestamp_get_delta(hwtimcountfast_t t0)
{
	return timestamp_getmask() & (timestamp_getticks() - t0);
}

// Поддержка для функций диагностики быстродействия BEGINx_STAMP/ENDx_STAMP - audio.c
void
sysinit_perfmeter_initialize(void)
{
#if __CORTEX_M == 3U || __CORTEX_M == 4U || __CORTEX_M == 7U

	#if WITHDEBUG && __CORTEX_M == 7U
		CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
		DWT->LAR = 0xC5ACCE55;	// Key value for unlock
		DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
		DWT->LAR = 0x00000000;	// Key value for lock
	#endif /* WITHDEBUG && __CORTEX_M == 7U */

#elif defined(__aarch64__)
		__set_PMCNTENSET_EL0(__get_PMCNTENSET_EL0() | (UINT32_C(1) << 31));
		__set_PMCR_EL0(__get_PMCR_EL0() | (UINT32_C(1) << 0));

#elif ((__CORTEX_A != 0) || CPUSTYLE_ARM9)

	{
		// From https://stackoverflow.com/questions/3247373/how-to-measure-program-execution-time-in-arm-cortex-a8-processor
		    /* enable user-mode access to the performance counter*/
		// User Enable Register (USEREN)
		//asm ("MCR p15, 0, %0, C9, C14, 0\n\t" :: "r"(1));
		__set_CP(15, 0, 0x00000001, 9, 14, 0);

		/* disable counter overflow interrupts (just in case)*/
		// Interrupt Enable Clear Register (INTENC)
		//asm ("MCR p15, 0, %0, C9, C14, 2\n\t" :: "r"(0x8000000f));
		__set_CP(15, 0, 0x80000000, 9, 14, 2);

		enum { do_reset = 0, enable_divider = 0 };
		// in general enable all counters (including cycle counter)
		uint32_t value = (UINT32_C(1) << 0);	// ENABLE bit

		// peform reset:
		if (do_reset)
		{
			value |= (UINT32_C(1) << 1);     // reset all counters to zero.
			value |= (UINT32_C(1) << 2);     // reset cycle counter to zero.
		}

		if (enable_divider)
			value |= (UINT32_C(1) << 3);     // enable "by 64" divider for CCNT. Clock Divider, bit [3]

		value |= (UINT32_C(1) << 4);		// Export Enable, bit [4]

		// program the performance-counter control-register PMNC:
		//asm volatile ("MCR p15, 0, %0, c9, c12, 0\t\n" :: "r"(value));
		__set_CP(15, 0, value, 9, 12, 0);

		// enable all counters: Count Enable Set Register (CNTENS)
		//asm volatile ("MCR p15, 0, %0, c9, c12, 1\t\n" :: "r"(0x8000000f));
		__set_CP(15, 0, 0x80000000, 9, 12, 1);

		// clear overflows: Overflow Flag Status Register (FLAG)
		//asm volatile ("MCR p15, 0, %0, c9, c12, 3\t\n" :: "r"(0x8000000f));
		__set_CP(15, 0, 0x80000000, 9, 12, 3);
	}

#elif defined(__riscv)

#endif /* ((__CORTEX_A != 0) || CPUSTYLE_ARM9) && (! defined(__aarch64__)) */
}

#if WITHCPUADCHW


/* макрооределение для расчёта количества "тиков" для выдержки величин задержек. */
// STM32 specific
#define NTICKSADC01(t_uS01) ((uint_fast16_t) (((uint_fast32_t) (t_uS01) * ADC_FREQ + 5) / 10000000))

// Получение битов используемых каналов АЦП (до шестнадцати штук).
portholder_t
build_adc_mask(void)
{
	portholder_t mask = 0;
	uint_fast8_t i;

	for (i = 0; i < board_get_adcinputs(); ++ i)
	{
		mask |= (portholder_t) 1 << board_get_adcch(i);	// ADC_CHER_CH0 или AT91C_ADC_CH0
	}
	return mask;
}

#if CPUSTYLE_STM32MP1
	#define ADC_ISR_LDORDY_Pos                (12U)
	#define ADC_ISR_LDORDY_Msk                (0x1UL << ADC_ISR_LDORDY_Pos)        /*!< 0x00001000 */
	#define ADC_ISR_LDORDY                    ADC_ISR_LDORDY_Msk                   /*!< ADC LDO output voltage ready bit */
#endif /* CPUSTYLE_STM32MP1 */

void hardware_adc_initialize(void)
{
	PRINTF(PSTR("hardware_adc_initialize\n"));

#if CPUSTYLE_ATSAM3S || CPUSTYLE_ATSAM4S

    PMC->PMC_PCER0 = (UINT32_C(1) << ID_ADC);		// разрешить тактовую для ADC
	ADC->ADC_CR = ADC_CR_SWRST;	// reset ADC
	/* программирование канала PDC, связанного с ADC */

	//ADC->ADC_PTCR = PERIPH_PTCR_RXTDIS | PERIPH_PTCR_TXTDIS;

	// ADC characteristics:
	// ADC clock frequency: 1..20 MHz
	// Sampling Frequency - 1 MHz
	// ADC Startup time:
	//   From Standby Mode to Normal Mode: 4/8/12 uS
	//   From OFF Mode to Normal Mode: 20/30/40 uS
	// Track and Hold Time Time - >= 160 nS (12 bit mode - 205 nS)


	unsigned prescal;
	calcdivider(calcdivround2(CPU_FREQ, ADC_FREQ), ATSAM3S_ADC_PRESCAL_WIDTH, ATSAM3S_ADC_PRESCAL_TAPS, & prescal, 1);
	// Settling time to change offset and gain
	const uint_fast32_t tADCnS = (1000000000UL + (ADC_FREQ / 2)) / ADC_FREQ;	// Количество наносекунд в периоде частоты ADC_FREQ
    const unsigned int tracktime = ulmin(16, ulmax(1, (205 + (tADCnS / 2)) / (tADCnS == 0 ? 1 : tADCnS)));

	ADC->ADC_MR =
		ADC_MR_SETTLING_AST17 |		// Settling time to change offset and gain
		(ADC_MR_TRACKTIM(tracktime - 1)) |		// SampleAndHoldTime
		(ADC_MR_PRESCAL(prescal)) |
		//ADC_MR_TRANSFER(0) |
	#if HARDWARE_ADCBITS == 10
		ADC_MR_LOWRES_BITS_10 |	// Канал PDC при этом передаёт по два байта
	#elif HARDWARE_ADCBITS == 12
		ADC_MR_LOWRES_BITS_12 |	// Канал PDC при этом передаёт по два байта
	#else
		#error Wrong HARDWARE_ADCBITS value
	#endif
		ADC_MR_TRGEN_DIS	| // запуск переобразования от команд
		0;

	/* какие из каналов включать.. */
	ADC->ADC_IER = ADC_IER_DRDY;	/* прерывание после завершения очередного преобразования. */

	////ADC->ADC_CR = ADC_CR_START;	// start ADC
	////while ((ADC->ADC_ISR & ADC_ISR_DRDY) == 0)
	////	;

	NVIC_SetVector(ADC_IRQn, (uintptr_t) & ADC_Handler);
	NVIC_SetPriority(ADC_IRQn, ARM_SYSTEM_PRIORITY);
	NVIC_EnableIRQ(ADC_IRQn);		// enable ADC_Handler();

#elif CPUSTYLE_AT91SAM7S

	AT91C_BASE_PMC->PMC_PCER = (UINT32_C(1) << AT91C_ID_ADC);		// разрешить тактовую для ADC
	AT91C_BASE_ADC->ADC_CR = AT91C_ADC_SWRST;	// reset ADC

	// adc characteristics: in 10 bit mode ADC clock max is 5 MHz, in 8 bit mode - 8 MHz
	// Track and Hold Acquisition Time - 600 nS

	unsigned prescal;
	calcdivider(calcdivround2(CPU_FREQ, ADC_FREQ), AT91SAM7_ADC_PRESCAL_WIDTH, AT91SAM7_ADC_PRESCAL_TAPS, & prescal, 1);
	const uint_fast32_t tADCnS = (1000000000UL + (ADC_FREQ / 2)) / ADC_FREQ;	// Количество наносекунд в периоде частоты ADC_FREQ
    const unsigned int shtm = ulmin(15, ulmax(0, (600 + (tADCnS / 2)) / (tADCnS == 0 ? 1 : tADCnS)));

	AT91C_BASE_ADC->ADC_MR =
		(AT91C_ADC_SHTIM & (shtm << 24)) |		// SampleAndHoldTime - up to 15
		(AT91C_ADC_PRESCAL & ((prescal) << 8)) |	// up to 1023	- mck
	#if HARDWARE_ADCBITS == 10
		AT91C_ADC_LOWRES_10_BIT |	// Канал PDC при этом передаёт по два байта
	#elif HARDWARE_ADCBITS == 8
		AT91C_ADC_LOWRES_8_BIT |	// Канал PDC при этом передаёт по байту
	#else
		#error Wrong HARDWARE_ADCBITS value
	#endif
		0;

	AT91C_BASE_ADC->ADC_IER = AT91C_ADC_DRDY;	/* прерывание после завершения очередного преобразования. */

	// programming interrupts from ADC
	AT91C_BASE_AIC->AIC_IDCR = (UINT32_C(1) << AT91C_ID_ADC);
	AT91C_BASE_AIC->AIC_SVR [AT91C_ID_ADC] = (AT91_REG) AT91F_ADC_IRQHandler;
	AT91C_BASE_AIC->AIC_SMR [AT91C_ID_ADC] =
		(AT91C_AIC_SRCTYPE & AT91C_AIC_SRCTYPE_INT_HIGH_LEVEL) |
		(AT91C_AIC_PRIOR & AT91C_AIC_PRIOR_LOWEST);
	AT91C_BASE_AIC->AIC_ICCR = (UINT32_C(1) << AT91C_ID_ADC);		// clear pending interrupt
	AT91C_BASE_AIC->AIC_IECR = (UINT32_C(1) << AT91C_ID_ADC);	// enable inerrupt

#elif CPUSTYLE_STM32F1XX

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);

	//Initialization ADC. PortC.0 ADC 10
	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_ADCPRE)) | RCC_CFGR_ADCPRE_DIV4; // RCC_CFGR_ADCPRE_DIV2;    //

	#if defined (ADC2)

		RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_ADC2EN);    // Затактировали АЦП
		(void) RCC->APB2ENR;
		arm_hardware_set_handler_system(ADC1_2_IRQn, ADC1_2_IRQHandler);

	#else /* defined (ADC2) */

		RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN);    // Затактировали АЦП
		(void) RCC->APB2ENR;
		arm_hardware_set_handler_system(ADC1_IRQn, ADC1_IRQHandler);

	#endif /* defined (ADC2) */


	ADC1->CR2 &= ~ ADC_CR2_CONT;     //Сбрасываем бит. Включение одиночных преобразований.
	ADC1->SQR1 &= ~ ADC_SQR1_L;     //Выбираем преобразование с одного канала. Сканирования нет.

	#if WITHREFSENSOR || WITHTEMPSENSOR
		ADC1->CR2 |= ADC_CR2_TSVREFE;
	#endif /* WITHREFSENSOR || WITHTEMPSENSOR */



	// установка врмени выборки для данного канала
	//const uint_fast32_t cycles = NTICKSADC01(adcmap->thold_uS01);	// в десятых долях микросекунды
	const uint_fast8_t t = 4;	// 0..7
	/* Устанавливаем sample time одинаковое на всех каналах
		Значения и время выборки
		0: 1.5 cycles
		1: 7.5 cycles
		2: 13.5 cycles
		3: 28.5 cycles
		4: 41.5 cycles
		5: 55.5 cycles
		6: 71.5 cycles
		7: 239.5 cycles
	*/
	// 9..0 ch
	ADC1->SMPR2 =
		(ADC1->SMPR2 & ~ (ADC_SMPR2_SMP9 | ADC_SMPR2_SMP8 | ADC_SMPR2_SMP7 | ADC_SMPR2_SMP6 |
						ADC_SMPR2_SMP5 | ADC_SMPR2_SMP4 | ADC_SMPR2_SMP3 |
						ADC_SMPR2_SMP2 | ADC_SMPR2_SMP1 | ADC_SMPR2_SMP0)
				) |
		t * (
			ADC_SMPR2_SMP9_0 | ADC_SMPR2_SMP8_0 | ADC_SMPR2_SMP7_0 | ADC_SMPR2_SMP6_0 |
			ADC_SMPR2_SMP5_0 | ADC_SMPR2_SMP4_0 | ADC_SMPR2_SMP3_0 |
			ADC_SMPR2_SMP2_0 | ADC_SMPR2_SMP1_0 | ADC_SMPR2_SMP0_0) |
		0;

	// 17..10 ch
	ADC1->SMPR1 =
		(ADC1->SMPR1 & ~ (ADC_SMPR1_SMP17 | ADC_SMPR1_SMP16 | ADC_SMPR1_SMP15 |
						ADC_SMPR1_SMP14 | ADC_SMPR1_SMP13 | ADC_SMPR1_SMP12 |
						ADC_SMPR1_SMP11 | ADC_SMPR1_SMP10)
				) |
		t * (
			ADC_SMPR1_SMP17_0 | ADC_SMPR1_SMP16_0 | ADC_SMPR1_SMP15_0 |
			ADC_SMPR1_SMP14_0 | ADC_SMPR1_SMP13_0 | ADC_SMPR1_SMP12_0 |
			ADC_SMPR1_SMP11_0 | ADC_SMPR1_SMP10_0) |
		0;

	ADC1->CR1 |= ADC_CR1_EOCIE;    //Включили прерываия при окончании преобразования.

	//	ADC1->CR2 |= ADC_CR2_TSVREFE;	// для тестов

	ADC1->CR2 |= ADC_CR2_CAL; //Запуск калибровки АЦП
	while ((ADC1->CR2 & ADC_CR2_CAL) == 0)
		; //Ожидаем окончания калибровки

	#if defined (ADC2)
		ADC2->CR2 |= ADC_CR2_CAL; //Запуск калибровки АЦП
		while ((ADC2->CR2 & ADC_CR2_CAL) == 0)
			; //Ожидаем окончания калибровки
	#endif /* defined (ADC2) */

#elif CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);

	#if CPUSTYLE_STM32MP1
		RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_ADC12EN;	// Затактировали АЦП
		(void) RCC->MP_AHB2ENSETR;
		RCC->MP_AHB2LPENSETR = RCC_MP_AHB2LPENSETR_ADC12LPEN;	// Затактировали АЦП
		(void) RCC->MP_AHB2LPENSETR;

	#elif CPUSTYLE_STM32H7XX
		RCC->AHB1ENR |= RCC_AHB1ENR_ADC12EN;	// Затактировали АЦП
		(void) RCC->AHB1ENR;
		RCC->AHB4ENR |= RCC_AHB4ENR_ADC3EN;		// Затактировали АЦП
		(void) RCC->AHB4ENR;
		#if WITHREFSENSOR
			RCC->APB4ENR |= RCC_APB4ENR_VREFEN;		// Затактировали источник опорного напрядения (для нормирования значений с АЦП)
			(void) RCC->AHB4ENR;
		#endif /* WITHREFSENSOR */

	#endif

	// расчет делителя для тактирования АЦП
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(BOARD_ADC_FREQ, ADC_FREQ), 0, (512 | 256 | 128 | 64 | 32 | 16 | 8 | 4 | 2), & value, 0);
	static const uint_fast8_t presc [] =
	{
		0x00,	// 0000: input ADC clock not divided
		0x01,	// 0001: input ADC clock divided by 2
		0x02,	// 0010: input ADC clock divided by 4
		0x04,	// 0100: input ADC clock divided by 8
		0x07,	// 0111: input ADC clock divided by 16
		0x08,	// 1000: input ADC clock divided by 32
		0x09,	// 1001: input ADC clock divided by 64
		0x0A,	// 1010: input ADC clock divided by 128
		0x0B,	// 1011: input ADC clock divided by 256
	};
	uint_fast8_t i;
	//PRINTF(PSTR("hardware_adc_initialize: prei=%u, presc=0x%02X\n"), prei, presc [prei]);

	// Power-on ADCs
	for (i = 0; i < board_get_adcinputs(); ++ i)
	{
		const uint_fast8_t adci = board_get_adcch(i);
		if (! isadchw(adci))
			continue;
		const adcinmap_t * const adcmap = getadcmap(adci);
		ADC_TypeDef * const adc = adcmap->adc;

		if ((adc->CR & ADC_CR_ADVREGEN) != 0)
			continue;

		adc->CR &= ~ ADC_CR_DEEPPWD;	// Disable deep sleep ADC mode
		adc->CR |= ADC_CR_ADVREGEN;		// Enable ADC regulator
	    while ((adc->ISR & ADC_ISR_LDORDY) == 0)              // Wait ADC regulator
	    	;
	}
	local_delay_us(5 * 1000); // Wait for regulator is on

	// Initialize ADCs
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
#endif /* WITHREFSENSOR */
#if WITHTEMPSENSOR
					ADC_CCR_TSEN |
#endif /* WITHTEMPSENSOR */
					0)) |
			(presc [prei] << ADC_CCR_PRESC_Pos) |
			(0 << ADC_CCR_CKMODE_Pos) |
		#if WITHREFSENSOR
			(1 << ADC_CCR_VREFEN_Pos) |
		#endif /* WITHREFSENSOR */
		#if WITHTEMPSENSOR
			(1 << ADC_CCR_TSEN_Pos) |
		#endif /* WITHTEMPSENSOR */
			0;

		adc->PCSEL |= ((UINT32_C(1) << adcmap->ch) << ADC_PCSEL_PCSEL_Pos) & ADC_PCSEL_PCSEL_Msk;

		// установка врмени выборки для данного канала
		const uint_fast32_t cycles = NTICKSADC01(adcmap->thold_uS01);	// в десятых долях микросекунды
		uint_fast8_t tcode;
		if (cycles >= 8105)	// 810.5 clocks
			tcode = 7;
		else if (cycles >= 3875)	// 387.5 clocks
			tcode = 6;
		else if (cycles >= 645)
			tcode = 5;
		else if (cycles >= 325)
			tcode = 4;
		else if (cycles >= 165)
			tcode = 3;
		else if (cycles >= 85)
			tcode = 2;
		else if (cycles >= 25)	// 2.5 clocks
			tcode = 1;
		else
			tcode = 0;

		++ tcode;

		//PRINTF(PSTR("ch=%u, time=%u, cycles=%u, tcode=%u\n"), adcmap->ch, adcmap->thold_uS01, cycles, tcode);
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
			(4 << ADC_CFGR_RES_Pos) |	// ADC 8-bit resolution
		#elif HARDWARE_ADCBITS == 10
			(3 << ADC_CFGR_RES_Pos) |	// ADC 10-bit resolution
		#elif HARDWARE_ADCBITS == 12
			(2 << ADC_CFGR_RES_Pos) |	// ADC 12-bit resolution
		#elif HARDWARE_ADCBITS == 14
			(1 << ADC_CFGR_RES_Pos) |	// ADC 16-bit resolution
		#elif HARDWARE_ADCBITS == 16
			(0 << ADC_CFGR_RES_Pos) |	// ADC 16-bit resolution
		#else
			#error Wrong HARDWARE_ADCBITS parameter
		#endif
			0;

		adc->IER = ADC_IER_EOSIE;		// EOS (end of regular sequence) flag
	}

	// Set ADC_CR_ADEN
	for (i = 0; i < board_get_adcinputs(); ++ i)
	{
		const uint_fast8_t adci = board_get_adcch(i);
		if (! isadchw(adci))
			continue;
		const adcinmap_t * const adcmap = getadcmap(adci);
		ADC_TypeDef * const adc = adcmap->adc;

		if ((adc->CR & ADC_CR_ADEN) != 0)
			continue;	// already enabled

		// Калибровка.
		adc->CR |= ADC_CR_ADCAL; // Запуск калибровки АЦП
		while ((adc->CR & ADC_CR_ADCAL) != 0)
			; // Ожидаем окончания калибровки

		// Enable
		adc->CR |= ADC_CR_ADEN;

		// Wait for  ADC_ISR_ADRDY
		while ((adc->ISR & ADC_ISR_ADRDY) == 0)
			;
	}

	// connect to interrupt
#if CPUSTYLE_STM32MP1
	arm_hardware_set_handler_system(ADC1_IRQn, ADC1_IRQHandler);
	arm_hardware_set_handler_system(ADC2_IRQn, ADC2_IRQHandler);
#elif CPUSTYLE_STM32H7XX
	arm_hardware_set_handler_system(ADC_IRQn, ADC_IRQHandler);
	arm_hardware_set_handler_system(ADC3_IRQn, ADC3_IRQHandler);
#endif /* CPUSTYLE_STM32H7XX */

	// первый запуск производится в hardware_adc_startonescan().
	// А здесь всё...

#elif CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX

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


	/* Устанавливаем sample time одинаковое на всех каналах
		Значения и время выборки
		0: 1.5 cycles
		1: 7.5 cycles
		2: 13.5 cycles
		3: 28.5 cycles
		4: 41.5 cycles
		5: 55.5 cycles
		6: 71.5 cycles
		7: 239.5 cycles
	*/

	/* F7
			Note:
			000: 3 cycles
			001: 15 cycles
			010: 28 cycles
			011: 56 cycles
			100: 84 cycles
			101: 112 cycles
			110: 144 cycles
			111: 480 cycles
	*/
	// установка врмени выборки для данного канала
	//const uint_fast32_t cycles = NTICKSADC01(adcmap->thold_uS01);	// в десятых долях микросекунды
	// The temperature sensor is internally connected to the same input channel as VBAT, ADC1_IN18,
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

	// первый запуск производится в hardware_adc_startonescan().
	// А здесь всё...

#elif CPUSTYLE_STM32F30X

	#warning TODO: Verify code for STM32F30X support

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);

	// Initialization ADC.
	RCC->CFGR2 = (RCC->CFGR2 & ~ (RCC_CFGR2_ADCPRE12)) | RCC_CFGR2_ADCPRE12_DIV4; // RCC_CFGR_ADCPRE12_DIV2;    //
	//RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_ADC2EN);    //Затактировали АЦП

	NVIC_SetVector(ADC1_2_IRQn, (uintptr_t) & ADC1_2_IRQHandler);
	NVIC_SetPriority(ADC1_2_IRQn, ARM_SYSTEM_PRIORITY);
	NVIC_EnableIRQ(ADC1_2_IRQn);    //Включаем прерывания с АЦП. Обрабатывает ADC1_2_IRQHandler()

	ADC1->CFGR &= ~ ADC_CFGR_CONT;     //Сбрасываем бит. Включение одиночных преобразований.
	ADC1->SQR1 &= ~ ADC_SQR1_L;     //Выбираем преобразование с одного канала. Сканирования нет.


	/* Устанавливаем sample time одинаковое на всех каналах
		Значения и время выборки
		0: 1.5 cycles
		1: 7.5 cycles
		2: 13.5 cycles
		3: 28.5 cycles
		4: 41.5 cycles
		5: 55.5 cycles
		6: 71.5 cycles
		7: 239.5 cycles
	*/

	const uint_fast8_t t = 4;	// 0..7
	// The temperature sensor is internally connected to the same input channel as VBAT, ADC1_IN18,
	// 18..10 ch
	ADC1->SMPR2 =
		(ADC1->SMPR2 & ~ (ADC_SMPR2_SMP18 | ADC_SMPR2_SMP17 | ADC_SMPR2_SMP16 | ADC_SMPR2_SMP15 |
						ADC_SMPR2_SMP14 | ADC_SMPR2_SMP13 | ADC_SMPR2_SMP12 |
						ADC_SMPR2_SMP11 | ADC_SMPR2_SMP10)
				) |
		t * (
			ADC_SMPR2_SMP18_0 |
			ADC_SMPR2_SMP17_0 | ADC_SMPR2_SMP16_0 | ADC_SMPR2_SMP15_0 | ADC_SMPR2_SMP14_0 |
			ADC_SMPR2_SMP13_0 | ADC_SMPR2_SMP12_0 | ADC_SMPR2_SMP11_0 | ADC_SMPR2_SMP10_0) |
		0;
	// 9..0 ch
	ADC1->SMPR1 =
		(ADC1->SMPR1 & ~ (ADC_SMPR1_SMP9 | ADC_SMPR1_SMP8 | ADC_SMPR1_SMP7 | ADC_SMPR1_SMP6 |
						ADC_SMPR1_SMP5 | ADC_SMPR1_SMP4 | ADC_SMPR1_SMP3 |
						ADC_SMPR1_SMP2 | ADC_SMPR1_SMP1 | ADC_SMPR1_SMP0)
				) |
		t * (
			ADC_SMPR1_SMP9_0 | ADC_SMPR1_SMP8_0 | ADC_SMPR1_SMP7_0 | ADC_SMPR1_SMP6_0 |
			ADC_SMPR1_SMP5_0 | ADC_SMPR1_SMP4_0 | ADC_SMPR1_SMP3_0 | ADC_SMPR1_SMP2_0 |
			ADC_SMPR1_SMP1_0 | ADC_SMPR1_SMP0_0) |
		0;

	ADC1->IER |= ADC_IER_EOS;    //Включили прерываия при окончании преобразования.

	//	ADC1->CR2 |= ADC_CR2_TSVREFE;	// для тестов

	//ADC1->CR |= ADC_CR_ADCAL; //Запуск калибровки АЦП
	//while ((ADC1->CR & ADC_CR_ADCAL) != 0)
	//	; // Ожидаем окончания калибровки

	//ADC2->CR |= ADC_CR_ADCAL; //Запуск калибровки АЦП
	//while ((ADC2->CR & ADC_CR_ADCAL) != 0)
	//	; // Ожидаем окончания калибровки

	// первый запуск производится в hardware_adc_startonescan().
	// А здесь всё...

#elif CPUSTYLE_STM32F0XX

	const uint_fast32_t ainmask = build_adc_mask();
	HARDWARE_ADC_INITIALIZE(ainmask);

	#if WITHREFSENSOR
		RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
		__DSB();
		SYSCFG->CFGR3 |= SYSCFG_CFGR3_ENBUF_VREFINT_ADC;
		while ((SYSCFG->SYSCFG_VREFINT_ADC_RDYF) == 0)
			;
	#endif /* WITHREFSENSOR */

	#if WITHTEMPSENSOR
		RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
		__DSB();
		SYSCFG->CFGR3 |= SYSCFG_CFGR3_ENBUF_SENSOR_ADC;
		while ((SYSCFG->SYSCFG_CFGR3_SENSOR_ADC_RDYF) == 0)
	#endif /* WITHTEMPSENSOR */

	//Initialization ADC. PortC.0 ADC 10
	RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_ADCPRE)) | RCC_CFGR_ADCPRE_DIV4; // RCC_CFGR_ADCPRE12_DIV2;    //
	RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;    //Затактировали АЦП
	__DSB();

	ADC1->CFGR1 =
		1 * ADC_CFGR1_DISCEN |
		2 * ADC_CFGR1_RES_0 |	// 2: 8 bit
		0;

	ADC1->CFGR2 =
		0;

	ADC1->IER = ADC_IER_EOCIE;

	// Калибровка.
	ADC1->CR = ADC_CR_ADCAL;
	while ((ADC1->CR & ADC_CR_ADCAL) != 0)
		;
	(void) (ADC1->DR & 0x7f); // 0..127 values - calibration factor;

	ADC1->CR = ADC_CR_ADEN;

	#if STM32F0XX_MD
		arm_hardware_set_handler_system(ADC1_COMP_IRQn, & ADC1_COMP_IRQHandler);
	#else /* STM32F0XX_MD */
		arm_hardware_set_handler_system(ADC1_IRQn, & ADC1_IRQHandler);
	#endif /* STM32F0XX_MD */

	// первый запуск производится в hardware_adc_startonescan().
	// А здесь всё...

#elif CPUSTYLE_R7S721

	//#warning TODO: Add code for R7S721 ADC support

	CPG.STBCR6 &= ~ (UINT32_C(1) << CPG_STBCR6_MSTP67_SHIFT);	// Module Stop 67 0: The A/D converter runs.
	(void) CPG.STBCR6;			/* Dummy read */

	const uint_fast32_t ainmask = build_adc_mask();

	ADC.ADCSR =
		1 * (UINT32_C(1) << ADC_SR_ADIE_SHIFT) |	// ADIE - 1: A/D conversion end interrupt (ADI) request is enabled
		3 * (UINT32_C(1) << ADC_SR_CKS_SHIFT) |	// CKS[2..0] - Clock Select - 011: Conversion time = 382 tcyc (maximum)
		0;

	HARDWARE_ADC_INITIALIZE(ainmask);

	// connect to interrupt
	arm_hardware_set_handler_system(ADI_IRQn, r7s721_adi_irq_handler);

	// первый запуск производится в hardware_adc_startonescan().
	// А здесь всё...

#elif CPUSTYLE_STM32L0XX

	#warning TODO: Add code for CPUSTYLE_STM32L0XX ADC support
	#if 0
		const uint_fast32_t ainmask = build_adc_mask();
		HARDWARE_ADC_INITIALIZE(ainmask);

		//Initialization ADC. PortC.0 ADC 10
		RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_ADCPRE)) | RCC_CFGR_ADCPRE_DIV4; // RCC_CFGR_ADCPRE12_DIV2;    //
		RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;    //Затактировали АЦП
		__DSB();

		ADC1->CFGR1 =
			1 * ADC_CFGR1_DISCEN |
			2 * ADC_CFGR1_RES_0 |	// 2: 8 bit
			0;

		ADC1->CFGR2 =
			0;

		ADC1->IER = ADC_IER_EOCIE;

		// Калибровка.
		ADC1->CR = ADC_CR_ADCAL;
		while ((ADC1->CR & ADC_CR_ADCAL) != 0)
			;
		(void) (ADC1->DR & 0x7f); // 0..127 values - calibration factor;

		ADC1->CR = ADC_CR_ADEN;

		arm_hardware_set_handler_system(ADC1_COMP_IRQn, & ADC1_COMP_IRQHandler);
	#endif

	// первый запуск производится в hardware_adc_startonescan().
	// А здесь всё...

#elif CPUSTYLE_T113 || CPUSTYLE_F133

	//#warning GPADC need to implement at CPUSTYLE_T113


	(void) GPADC;

#elif CPUSTYLE_A64
	//#warning Undefined CPUSTYLE_A64

#elif CPUSTYLE_T507
	//#warning Undefined CPUSTYLE_T507


#elif CPUSTYLE_V3S
	//#warning Undefined CPUSTYLE_V3S

#elif CPUSTYLE_H3
	//#warning Undefined CPUSTYLE_H3

#else
	#warning Undefined CPUSTYLE_XXX
#endif

	//PRINTF(PSTR("hardware_adc_initialize done\n"));
}

#endif /* WITHCPUADCHW */
