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
#endif /* WITHCPUADCHW */
