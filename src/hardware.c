/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"	// for debug prints

#include "board.h"
#include "audio.h"
#include "gpio.h"
#include "spi.h"
#include "encoder.h"
#include "clocks.h"

#include <string.h>
#include <stdlib.h>	 // For aligned_alloc
#include <math.h>


void softdelay(void)
{
	volatile int i = 1000000;
	while (i --)
	{
		__NOP();
	}
}

void blinkloop(void)
{
#if 1 && defined (BOARD_BLINK_INITIALIZE)
	{
		BOARD_BLINK_INITIALIZE();
		for (;;)
		{
			BOARD_BLINK_SETSTATE(1);
			softdelay();
			BOARD_BLINK_SETSTATE(0);
			softdelay();
		}
	}
#endif

}

void xtrap(void)
{
	dbg_putchar('#');
	for (;;)
		;
}

#if CPUSTYLE_XC7Z && defined (XPAR_XGPIOPS_0_DEVICE_ID)

extern uint8_t bd_space[];

static XGpioPs xc7z_gpio;
#if ! WITHISBOOTLOADER
static XAdcPs xc7z_xadc;
#endif /* ! WITHISBOOTLOADER */

void xc7z_hardware_initialize(void)
{
	int Status;

	SCLR->SLCR_UNLOCK = 0x0000DF0DU;
	SCLR->APER_CLK_CTRL |= (1uL << 22);	// APER_CLK_CTRL.GPIO_CPU_1XCLKACT
	// GPIO PS init
	XGpioPs_Config * gpiocfg = XGpioPs_LookupConfig(XPAR_XGPIOPS_0_DEVICE_ID);
	Status = XGpioPs_CfgInitialize(& xc7z_gpio, gpiocfg, gpiocfg->BaseAddr);
	if (Status != XST_SUCCESS)
	{
		PRINTF("PS GPIO init error\n");
		ASSERT(0);
	}

#if WITHCPUFANPWM
	{
		const float FS = powf(2, 32);
		uint32_t fan_pwm_period = 25000 * FS / REFERENCE_FREQ;
		AX_PWM_mWriteReg(XPAR_CPU_FAN_PWM_0_S00_AXI_BASEADDR, AX_PWM_AXI_SLV_REG0_OFFSET, fan_pwm_period);

		uint32_t fan_pwm_duty = FS * (1.0f - 0.7f) - 1;
		AX_PWM_mWriteReg(XPAR_CPU_FAN_PWM_0_S00_AXI_BASEADDR, AX_PWM_AXI_SLV_REG1_OFFSET, fan_pwm_duty);
	}
#endif /* WITHCPUFANPWM */

#if WITHPS7BOARD_MYC_Y7Z020
	// пока так
	xc7z_gpio_output(TARGET_RFADC_SHDN_EMIO);
	xc7z_writepin(TARGET_RFADC_SHDN_EMIO, 0);

	xc7z_gpio_output(TARGET_RFADC_DITH_EMIO);
	xc7z_writepin(TARGET_RFADC_DITH_EMIO, 0);
#endif /* WITHPS7BOARD_MYC_Y7Z020 */

#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)

	HARDWARE_DCDC_SETDIV(0);

	XAdcPs_Config * xadccfg = XAdcPs_LookupConfig(XPAR_XADCPS_0_DEVICE_ID);
	XAdcPs_CfgInitialize(& xc7z_xadc, xadccfg, xadccfg->BaseAddress);

	Status = XAdcPs_SelfTest(& xc7z_xadc);
	if (Status != XST_SUCCESS)
	{
		PRINTF("XADC init error\n");
		ASSERT(0);
	}

	XAdcPs_SetSequencerMode(& xc7z_xadc, XADCPS_SEQ_MODE_SAFE);
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */
}

void xcz_dcdc_sync(uint32_t freq)
{
#if WITHDCDCFREQCTL
	uint32_t fs = 1200000uL;
	float pwm_duty = 0.5;

	if (freq >= 3000000uL && freq < 5000000uL)
		fs = 450000uL;
	else if (freq >= 5000000 && freq < 8000000uL)
		fs = 830000uL;

	uint32_t dcdc_pwm_period = fs * pow(2, 32) / REFERENCE_FREQ;
	AX_PWM_mWriteReg(XPAR_DCDC_PWM_1_S00_AXI_BASEADDR, AX_PWM_AXI_SLV_REG0_OFFSET, dcdc_pwm_period);

	float32_t dcdc_pwm_duty = powf(2, 32) * (1.0 - pwm_duty) - 1.0;
	AX_PWM_mWriteReg(XPAR_DCDC_PWM_1_S00_AXI_BASEADDR, AX_PWM_AXI_SLV_REG1_OFFSET, dcdc_pwm_duty);
#endif /* WITHDCDCFREQCTL */
}

float xc7z_get_cpu_temperature(void)
{
#if WITHTHERMOLEVEL
	uint32_t TempRawData = XAdcPs_GetAdcData(& xc7z_xadc, XADCPS_CH_TEMP);
	return XAdcPs_RawToTemperature(TempRawData);
#else
	return 0;
#endif /* WITHTHERMOLEVEL */
}


uint_fast8_t xc7z_readpin(uint8_t pin)
{
	ASSERT(xc7z_gpio.IsReady == XIL_COMPONENT_IS_READY);
	ASSERT(pin < xc7z_gpio.MaxPinNum);

	uint_fast8_t Bank;
	uint_fast8_t PinNumber;

	GPIO_BANK_DEFINE(pin, Bank, PinNumber);

	uint8_t val = (XGpioPs_ReadReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_DATA_BANK_OFFSET) +
			XGPIOPS_DATA_RO_OFFSET) >> (uint32_t)PinNumber) & (uint32_t)1;

	return val;
}

void xc7z_writepin(uint8_t pin, uint8_t val)
{
	ASSERT(xc7z_gpio.IsReady == XIL_COMPONENT_IS_READY);
	ASSERT(pin < xc7z_gpio.MaxPinNum);

	uint_fast8_t Bank;
	uint_fast8_t PinNumber;
	uint32_t RegOffset;
	uint32_t DataVar = val;
	uint32_t Value;

	GPIO_BANK_DEFINE(pin, Bank, PinNumber);

	SCLR->SLCR_UNLOCK = 0x0000DF0DuL;
	GPIO_BANK_SET_OUTPUTS(Bank, 1uL << PinNumber, !! val << PinNumber);
	return;
}

void xc7z_gpio_input(uint8_t pin)
{
	SCLR->SLCR_UNLOCK = 0x0000DF0DuL;
	if (pin < ZYNQ_MIO_CNT)
	{
		MIO_SET_MODE(pin, 0x00001600uL); /* initial value - with pull-up, TRI_ENABLE=0, then 3-state is controlled by the gpio.OEN_x register. */ \
	}

	ASSERT(xc7z_gpio.IsReady == XIL_COMPONENT_IS_READY);
	ASSERT(pin < xc7z_gpio.MaxPinNum);

	uint_fast8_t Bank;
	uint_fast8_t PinNumber;

	GPIO_BANK_DEFINE(pin, Bank, PinNumber);

	uint32_t DirModeReg = XGpioPs_ReadReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_REG_MASK_OFFSET) +
			XGPIOPS_DIRM_OFFSET);

	DirModeReg &= ~ ((uint32_t)1 << (uint32_t)PinNumber);

	XGpioPs_WriteReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_REG_MASK_OFFSET) +
			XGPIOPS_DIRM_OFFSET, DirModeReg);
}

void xc7z_gpio_output(uint8_t pin)
{
	SCLR->SLCR_UNLOCK = 0x0000DF0DuL;
	if (pin < ZYNQ_MIO_CNT)
	{
		MIO_SET_MODE(pin, 0x00001600uL); /* initial value - with pull-up, TRI_ENABLE=0, then 3-state is controlled by the gpio.OEN_x register. */ \
	}

	ASSERT(xc7z_gpio.IsReady == XIL_COMPONENT_IS_READY);
	ASSERT(pin < xc7z_gpio.MaxPinNum);

	uint_fast8_t Bank;
	uint_fast8_t PinNumber;

	GPIO_BANK_DEFINE(pin, Bank, PinNumber);

	// XGPIOPS_DIRM_OFFSET = 0x00000204U
	uint32_t DirModeReg = XGpioPs_ReadReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_REG_MASK_OFFSET) +
			XGPIOPS_DIRM_OFFSET);
	DirModeReg |= ((uint32_t)1 << PinNumber);
	XGpioPs_WriteReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_REG_MASK_OFFSET) +
			XGPIOPS_DIRM_OFFSET, DirModeReg);

	// XGPIOPS_OUTEN_OFFSET = 0x0208
	uint32_t OpEnableReg = XGpioPs_ReadReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_REG_MASK_OFFSET) +
			XGPIOPS_OUTEN_OFFSET);
	OpEnableReg |= ((uint32_t)1 << PinNumber);
	XGpioPs_WriteReg(xc7z_gpio.GpioConfig.BaseAddr,
			((uint32_t)(Bank) * XGPIOPS_REG_MASK_OFFSET) +
			XGPIOPS_OUTEN_OFFSET, OpEnableReg);
}
#else


void xc7z_hardware_initialize(void)
{
}

#endif /* CPUSTYLE_XC7Z */

static LCLSPINLOCK_t tickerslock = IRQLSPINLOCK_INIT;
static LCLSPINLOCK_t adcdoneslock = IRQLSPINLOCK_INIT;
static LIST_ENTRY tickers;
static LIST_ENTRY tickersStopped;
static LIST_ENTRY adcdones;

void ticker_timeout_restart(ticker_t * p, uint_fast32_t timeMS)
{
	IRQL_t oldIrql;
	ASSERT(p->guard == p);
	ASSERT(p->mode == TICKERMD_TIMEOUT);
	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
	RemoveEntryList(& p->item);
	InsertTailList(& tickers, & p->item);
	p->t0 = timestamp_getticks();
	p->td = timestamp_get_ms(timeMS);
	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
}

static void ticker_initialize_ext(ticker_t * p, uint_fast32_t timeMS, void (* cb)(void *), void * ctx, enum ticker_mode mode, const char * name)
{
	p->t0 = timestamp_getticks();
	p->td = timestamp_get_ms(timeMS);
	p->cb = cb;
	p->ctx = ctx;
	p->mode = mode;
	p->guard = p;
	local_snprintf_P(p->name, ARRAY_SIZE(p->name), "%s", name);
}

void ticker_initialize(ticker_t * p, uint_fast32_t timeMS, void (* cb)(void *), void * ctx, const char * name)
{
	ticker_initialize_ext(p, timeMS, cb, ctx, TICKERMD_PERIODIC, name);
}

void ticker_timeout_init(ticker_t * p, uint_fast32_t timeMS, void (* cb)(void *), void * ctx, const char * name)
{
	ticker_initialize_ext(p, timeMS, cb, ctx, TICKERMD_TIMEOUT, name);
}

static void ticker_trampoline(void * ctx)
{
	board_dpc_call((dpcobj_t *) ctx, board_dpc_coreid());	// Запрос отложенного выполнения USER-MODE функции
}

static void ticker_trampoline_display(void * ctx)
{
	board_dpc_call((dpcobj_t *) ctx, board_dpc_display_coreid());	// Запрос отложенного выполнения USER-MODE функции на ядре 1
}

void ticker_initialize_user(ticker_t * p, uint_fast32_t timeMS, dpcobj_t * dpc, const char * name)
{
	ticker_initialize(p, timeMS, ticker_trampoline, dpc, name);
}

// DPC будет вызываться на ядре board_dpc_display_coreid()
void ticker_initialize_user_display(ticker_t * p, uint_fast32_t timeMS, dpcobj_t * dpc, const char * name)
{
	ticker_initialize(p, timeMS, ticker_trampoline_display, dpc, name);
}

void ticker_add(ticker_t * p)
{
	//PRINTF("ticker_add: '%s', period=%u, mode=%d\n", p->name, (unsigned) (p->td / (timestamp_getfreq() / 1000)), p->mode);
	IRQL_t oldIrql;
	ASSERT(p->guard == p);
	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
	ASSERT(tickers.Blink != NULL && tickers.Flink != NULL);
	InsertHeadList(& tickers, & p->item);
	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
}

//void ticker_remove(ticker_t * p)
//{
//	IRQL_t oldIrql;
//	ASSERT(p->guard == p);
//
//	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
//	RemoveEntryVList(& p->item);
//	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
//}

/* начало интервала в случае TICKERMD_MANUAL */
//void ticker_start(ticker_t * p)
//{
//	IRQL_t oldIrql;
//	ASSERT(p->guard == p);
//
//	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
//	switch (p->mode)
//	{
//	case TICKERMD_MANUAL:
//		break;
//	default:
//		break;
//	}
//	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
//}

/* изменение периода запущенного тикера */
void ticker_setperiod(ticker_t * p, uint_fast32_t timeMS)
{
	IRQL_t oldIrql;

	ASSERT(p->guard == p);
	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
	p->td = timestamp_get_ms(timeMS);
	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
}

// Вызывается из обработчика системного таймера
static void tickers_event(void)
{
	IRQL_t oldIrql;
	const hwtimcountfast_t tn = timestamp_getticks();

	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
	PRLIST_ENTRY t;
	ASSERT(tickers.Blink != NULL && tickers.Flink != NULL);
	for (t = tickers.Blink; t != & tickers;)
	{
		ASSERT(t != NULL);
		PRLIST_ENTRY tnext = t->Blink;	/* текущий элемент может быть удалён из списка */
		ticker_t * const p = CONTAINING_RECORD(t, ticker_t, item);
		ASSERT(p->guard == p);
	
		switch (p->mode)
		{
		case TICKERMD_MANUAL:
			{

			}
			break;
		case TICKERMD_PERIODIC:
			if ((timestamp_getmask() & (tn - p->t0)) >= p->td)
			{
				p->t0 += p->td;
				if (p->cb != NULL)
					(p->cb)(p->ctx);
			}
			break;
		case TICKERMD_TIMEOUT:
			if ((timestamp_getmask() & (tn - p->t0)) >= p->td)
			{
				RemoveEntryList(& p->item);
				InsertTailList(& tickersStopped, & p->item);
				if (p->cb != NULL)
					(p->cb)(p->ctx);
			}
			break;
		default:
			break;
		}

		t = tnext;
	}
	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
}

static void adcstart_event(void * ctx)
{
#if WITHCPUADCHW
	hardware_adc_startonescan();	// хотя бы один вход (s-метр) есть.
#endif /* WITHCPUADCHW */
}

static void adcdones_event(void * ctx);

void tickers_initialize(void)
{
	IRQLSPINLOCK_INITIALIZE(& tickerslock);
	InitializeListHead(& tickers);
	InitializeListHead(& tickersStopped);

	IRQLSPINLOCK_INITIALIZE(& adcdoneslock);
	InitializeListHead(& adcdones);

	{
		static ticker_t adcticker;
	#if WITHCPUADCHW
		ticker_initialize(& adcticker, KBD_TICKS_PERIOD, adcstart_event, NULL, "ADC");
	#else /* WITHCPUADCHW */
		ticker_initialize(& adcticker, KBD_TICKS_PERIOD, adcdones_event, NULL, "ADC");
	#endif /* WITHCPUADCHW */
		ticker_add(& adcticker);
	}
}

void tickers_deinitialize(void)
{
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& tickerslock, & oldIrql, TICKER_IRQL);
	RemoveEntryList(& tickers);
	IRQLSPIN_UNLOCK(& tickerslock, oldIrql);
}

// регистрируются обработчики конца преобразования АЦП
void adcdone_initialize(adcdone_t * p, void (* cb)(void *), void * ctx)
{
	p->cb = cb;
	p->ctx = ctx;
}

// регистрируется обработчик конца преобразования АЦП
void adcdone_add(adcdone_t * p)
{
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& adcdoneslock, & oldIrql, TICKER_IRQL);
	InsertHeadList(& adcdones, & p->item);
	IRQLSPIN_UNLOCK(& adcdoneslock, oldIrql);
}

// Call on KBD_TICKS_PERIOD
static void adcdones_event(void * ctx)
{
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& adcdoneslock, & oldIrql, TICKER_IRQL);
	PRLIST_ENTRY t;
	for (t = adcdones.Blink; t != & adcdones; t = t->Blink)
	{
		ASSERT(t != NULL);
		adcdone_t * const p = CONTAINING_RECORD(t, adcdone_t, item);

		if (p->cb != NULL)
			(p->cb)(p->ctx);
	}
	IRQLSPIN_UNLOCK(& adcdoneslock, oldIrql);
}

uint32_t sys_now(void)
{
	return (uint32_t) (timestamp_getticks() / (timestamp_getfreq() / 1000));
}

//#include "hal_time_ms.h"
//uint32_t hal_time_ms(void)
//{
//	return sys_now();
//}

/* Машинно-независимый обработчик прерываний. */
// Функции с побочным эффектом - отсчитывание времени.
// При возможности вызываются столько раз, сколько произошло таймерных прерываний.
void spool_systimerbundle(void)
{
	//dbg_putchar('.');
	//beacon_255();
#ifdef USE_HAL_DRIVER
	HAL_IncTick();
#endif /* USE_HAL_DRIVER */

	tickers_event();

	// force re-schedule - not need then tickless scheduler
#if defined(__GIC_PRESENT) && (__GIC_PRESENT == 1U) && WITHRTOS
	//GIC_SendSGI(SGI14_IRQn, 0, 0x01);	// other cores, except self
#endif /* defined(__GIC_PRESENT) && (__GIC_PRESENT == 1U) */
}

#if WITHCPUADCHW
/* 
	Машинно-независимый обработчик прерываний.
	Вызывается с периодом 1/TIMETICKS по окончании получения данных всех каналов АЦП,
	перечисленных в таблице adcinputs.
*/

void spool_adcdonebundle(void)
{
	adcdones_event(NULL);
}
#endif /* WITHCPUADCHW */

//static volatile uint_fast8_t hardware_reqshutdown;
/* возвращаем запрос на выключение - от компаратора питания */
uint_fast8_t 
hardware_getshutdown(void)
{
#if CPUSTYLE_STM32F1XX || CPUSTYLE_STM32F30X || CPUSTYLE_STM32L0XX
	//return hardware_reqshutdown;
	return (PWR->CR & PWR_CR_PVDE) && (PWR->CSR & PWR_CSR_PVDO);

#else
	return 0;
#endif
}

void 
hardware_encoders_initialize(void)
{
#if WITHENCODER
	ENCODER_INITIALIZE();
#endif /* WITHENCODER */
}

/* Чтение состояния выходов валкодера #1 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t 
hardware_get_encoder_bits(void)
{
#if WITHENCODER && defined (ENCODER_BITS_GET)
	return ENCODER_BITS_GET();
#elif WITHENCODER && defined (ENCODER_BITS) && defined (ENCODER_SHIFT)
	return (ENCODER_INPUT_PORT & ENCODER_BITS) >> ENCODER_SHIFT;	// Биты валкодера #1
#elif WITHENCODER && defined (ENCODER_BITS)
	const portholder_t v = ENCODER_INPUT_PORT;
	return ((v & ENCODER_BITA) != 0) * GETENCBIT_A + ((v & ENCODER_BITB) != 0) * GETENCBIT_B;	// Биты идут не подряд
#else /* WITHENCODER */
	return 0;
#endif /* WITHENCODER */
}

/* Чтение состояния выходов валкодера #2 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t
hardware_get_encoder2_bits(void)
{
#if WITHENCODER2 && defined (ENCODER2_BITS_GET)
	return ENCODER2_BITS_GET();
#elif WITHENCODER2 && ENCODER2_BITS && defined (ENCODER2_SHIFT)
	return (ENCODER2_INPUT_PORT & ENCODER2_BITS) >> ENCODER2_SHIFT;	// Биты валкодера #2
#elif WITHENCODER2 && ENCODER2_BITS
	const portholder_t v = ENCODER2_INPUT_PORT;
	return ((v & ENCODER2_BITA) != 0) * GETENCBIT_A + ((v & ENCODER2_BITB) != 0);	// Биты идут не подряд
#elif WITHENCODER2 && CPUSTYLE_XC7Z
	return (gpio_readpin(ENCODER2_BITA) != 0) * GETENCBIT_A + (gpio_readpin(ENCODER2_BITB) != 0) * GETENCBIT_B;
#else /* WITHENCODER2 */
	return 0;
#endif /* WITHENCODER2 */
}

/* Чтение состояния выходов валкодера #2 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t
hardware_get_encoder_sub_bits(void)
{
#if WITHENCODER_SUB && defined (ENCODER_SUB_BITS_GET)
	return ENCODER_SUB_BITS_GET();
#else /* WITHENCODER_SUB */
	return 0;
#endif /* WITHENCODER_SUB */
}

/* Чтение состояния выходов валкодера #3 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t
hardware_get_encoder3_bits(void)
{
#if WITHENCODER_1F && defined (ENC1F_BITS_GET)
	return ENC1F_BITS_GET();
#else /* WITHENCODER_1F */
	return 0;
#endif /* WITHENCODER_1F */
}

/* Чтение состояния выходов валкодера #4 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t 
hardware_get_encoder4_bits(void)
{
#if WITHENCODER_2F && defined (ENC2F_BITS_GET)
	return ENC2F_BITS_GET();
#else /* WITHENCODER_2F */
	return 0;
#endif /* WITHENCODER_2F */
}

/* Чтение состояния выходов валкодера #5 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t
hardware_get_encoder5_bits(void)
{
#if WITHENCODER_3F && defined (ENC3F_BITS_GET)
	return ENC3F_BITS_GET();
#else /* WITHENCODER_3F */
	return 0;
#endif /* WITHENCODER_3F */
}

/* Чтение состояния выходов валкодера #6 - в два младших бита */
/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */

uint_fast8_t
hardware_get_encoder6_bits(void)
{
#if WITHENCODER_4F && defined (ENC4F_BITS_GET)
	return ENC4F_BITS_GET();
#else /* WITHENCODER_4F */
	return 0;
#endif /* WITHENCODER_4F */
}

// ADC intgerface functions

#if WITHCPUADCHW


// Проверка что индекс входа АЦП относится ко встроенной периферии процессора
uint_fast8_t
isadchw(uint_fast8_t adci)
{
	return adci < BOARD_ADCX0BASE;
}

//#define ADCINPUTS_COUNT (board_get_adcinputs())

static uint_fast8_t adc_input;

#if CPUSTYLE_ATSAM3S || CPUSTYLE_ATSAM4S

void RAMFUNC_NONILINE ADC_Handler(void)
{
	//const unsigned long sr = ADC->ADC_ISR;	// ADC_IER_DRDY, ADC_ISR_DRDY
	(void) ADC->ADC_ISR;	// ADC_IER_DRDY, ADC_ISR_DRDY

	// ATSAM3Sxx считывает только 10 или 12 бит
	// Read the 8 most significant bits
	// of the AD conversion result
	board_adc_store_data(board_get_adcch(adc_input), ADC->ADC_LCDR & ADC_LCDR_LDATA_Msk);	// на этом цикле используем результат
	// Select next ADC input
	for (;;)
	{
		if (++ adc_input >= board_get_adcinputs())
		{
			spool_adcdonebundle();
			break;
		}
		else
		{
			const uint_fast8_t adci = board_get_adcch(adc_input);
			if (isadchw(adci))
			{
				// Select next ADC input (only one)
				const portholder_t mask = ADC_CHER_CH0 << adci;
				ADC->ADC_CHER = mask; /* enable ADC */
				ADC->ADC_CHDR = ~ mask; /* disable ADC */
				ADC->ADC_CR = ADC_CR_START;	// Start the AD conversion
				break;
			}
		}
	}
}
	
#elif CPUSTYLE_AT91SAM7S

RAMFUNC_NONILINE void AT91F_ADC_IRQHandler(void)
{
	(void) AT91C_BASE_ADC->ADC_SR;
	// Read the 8 most significant bits
	// of the AD conversion result
	board_adc_store_data(board_get_adcch(adc_input), AT91C_BASE_ADC->ADC_LCDR & AT91C_ADC_LDATA);	// на этом цикле используем результат
	// Select next ADC input
	for (;;)
	{
		if (++ adc_input >= board_get_adcinputs())
		{
			spool_adcdonebundle();
			break;
		}
		else
		{
			// Select next ADC input (only one)
			const uint_fast8_t adci = board_get_adcch(adc_input);
			if (isadchw(adci))
			{
				const portholder_t mask = AT91C_ADC_CH0 << adci;
				AT91C_BASE_ADC->ADC_CHDR = ~ mask; /* disable ADC inputs */
				AT91C_BASE_ADC->ADC_CHER = mask; /* enable ADC */
				AT91C_BASE_ADC->ADC_CR = AT91C_ADC_START;	// Start the AD conversion
				break;
			}
		}
	}
}

#elif CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1

// For SM32H7XXX: ADC_IRQn is a same vector as ADC1_2_IRQn (decimal 18)


const adcinmap_t * getadcmap(uint_fast8_t adci)
{
	static const adcinmap_t adcinmaps [] =
	{
#if CPUSTYLE_STM32H7XX
		{	16,	ADC1,	ADC12_COMMON,	15,	},	// @0:	PA0	ADC1_INP16 (PA0_C ADC12_INP0)
		{	17,	ADC1,	ADC12_COMMON,	15,	},	// @1:	PA1	ADC1_INP17 (PA1_C ADC12_INP1)
		{	14,	ADC1,	ADC12_COMMON,	15,	},	// @2:	PA2	ADC12_INP14
		{	15,	ADC1,	ADC12_COMMON,	15,	},	// @3:	PA3	ADC12_INP15
		{	18,	ADC1,	ADC12_COMMON,	15,	},	// @4:	PA4	ADC12_INP18
		{	19,	ADC1,	ADC12_COMMON,	15,	},	// @5:	PA5	ADC12_INP19
		{	3,	ADC1,	ADC12_COMMON,	15,	},	// @6:	PA6	ADC12_INP3
		{	7,	ADC1,	ADC12_COMMON,	15,	},	// @7:	PA7	ADC12_INP7
		{	9,	ADC1,	ADC12_COMMON,	15,	},	// @8:	PB0	ADC12_INP9
		{	5,	ADC1,	ADC12_COMMON,	15,	},	// @9:	PB1	ADC12_INP5
		{	10,	ADC1,	ADC12_COMMON,	15,	},	// @10:	PC0	ADC123_INP10
		{	11,	ADC1,	ADC12_COMMON,	15,	},	// @11:	PC1	ADC123_INP11
		{	12,	ADC1,	ADC12_COMMON,	15,	},	// @12:	PC2	ADC123_INP12 (PC2_C ADC3_INP0)
		{	13,	ADC1,	ADC12_COMMON,	15,	},	// @13:	PC3	ADC12_INP13 (PC3_C ADC3_INP1)
		{	4,	ADC1,	ADC12_COMMON,	15,	},	// @14:	PC4	ADC12_INP4
		{	8,	ADC1,	ADC12_COMMON,	15,	},	// @15:	PC5	ADC12_INP8
		{	18,	ADC3,	ADC3_COMMON,	90,	},	// @16:	Temperature sensor (VSENSE) - 9.0 uS required
		{	19,	ADC3,	ADC3_COMMON,	43,	},	// @17:	Reference voltage (VREFINT) - 4.3 uS required
#elif CPUSTYLE_STM32MP1
		//	On ADC1, fast channels are PA6, PA7, PB0, PB1, PC4, PC5, PF11, PF12.
		//	On ADC2, fast channels are PA6, PA7, PB0, PB1, PC4, PC5, PF13, PF14.
		{	16,	ADC1,	ADC12_COMMON,	15,	},	// @0:	PA0		ADC1_INP16
		{	17,	ADC1,	ADC12_COMMON,	15,	},	// @1:	PA1		ADC1_INP17
		{	14,	ADC1,	ADC12_COMMON,	15,	},	// @2:	PA2		ADC1_INP14
		{	15,	ADC1,	ADC12_COMMON,	15,	},	// @3:	PA3		ADC1_INP15
		{	18,	ADC1,	ADC12_COMMON,	15,	},	// @4:	PA4		ADC1_INP18, ADC2_INP18
		{	19,	ADC1,	ADC12_COMMON,	15,	},	// @5:	PA5		ADC1_INP19, ADC2_INP19
		{	3,	ADC1,	ADC12_COMMON,	15,	},	// @6:	PA6		ADC1_INP3
		{	7,	ADC1,	ADC12_COMMON,	15,	},	// @7:	PA7		ADC1_INP7
		{	9,	ADC1,	ADC12_COMMON,	15,	},	// @8:	PB0		ADC1_INP9, ADC2_INP9
		{	5,	ADC1,	ADC12_COMMON,	15,	},	// @9:	PB1		ADC1_INP5, ADC2_INP5
		{	10,	ADC1,	ADC12_COMMON,	15,	},	// @10:	PC0		ADC1_INP10, ADC2_INP10
		{	11,	ADC1,	ADC12_COMMON,	15,	},	// @11:	PC1		ADC1_INP11, ADC2_INP11
		{	12,	ADC1,	ADC12_COMMON,	15,	},	// @12:	PC2		ADC1_INP12
		{	13,	ADC1,	ADC12_COMMON,	15,	},	// @13:	PC3		ADC1_INP13
		{	4,	ADC1,	ADC12_COMMON,	15,	},	// @14:	PC4		ADC1_INP4, ADC2_INP4
		{	8,	ADC1,	ADC12_COMMON,	15,	},	// @15:	PC5		ADC1_INP8, ADC2_INP8
		{	2, 	ADC1, 	ADC12_COMMON, 	15,	},	// @16: PF11	ADC1_INP2
		{	6, 	ADC1, 	ADC12_COMMON, 	15,	},	// @17: PF12	ADC1_INP6, ADC1_INN2
		{	2, 	ADC2, 	ADC12_COMMON, 	15,	},	// @18: PF13	ADC2_INP2
		{	6, 	ADC2, 	ADC12_COMMON, 	15,	},	// @19: PF14	ADC2_INP6, ADC2_INN2
		//{	18,	ADC3,	ADC3_COMMON,	90,	},	// @20:	Temperature sensor (VSENSE) - 9.0 uS required
		//{	19,	ADC3,	ADC3_COMMON,	43,	},	// @21:	Reference voltage (VREFINT) - 4.3 uS required
#endif /* CPUSTYLE_STM32H7XX, CPUSTYLE_STM32MP1 */
	};

	ASSERT(adci < (sizeof adcinmaps / sizeof adcinmaps [0]));
	return & adcinmaps [adci];
}

static void 
ADCs_IRQHandler(ADC_TypeDef * p)
{
	ASSERT(adc_input < board_get_adcinputs());
	const adcinmap_t * const adcmap = getadcmap(board_get_adcch(adc_input));
	ADC_TypeDef * const adc = adcmap->adc;
	ASSERT(adc == p);
	ASSERT((adc->ISR & ADC_ISR_OVR) == 0);
	ASSERT((adc->CR & (ADC_CR_JADSTART | ADC_CR_ADSTART)) == 0);
	if ((adc->ISR & ADC_ISR_EOS) != 0)
	{
		adc->ISR = ADC_ISR_EOS;		// EOS (end of regular sequence) flag
		board_adc_store_data(board_get_adcch(adc_input), (adc->DR & ADC_DR_RDATA) >> ADC_DR_RDATA_Pos);	// на этом цикле используем результат
		// Select next ADC input
		for (;;)
		{
			if (++ adc_input >= board_get_adcinputs())
			{
				spool_adcdonebundle();
				break;
			}
			else
			{
				// Select next ADC input (only one)
				const uint_fast8_t adci = board_get_adcch(adc_input);
				if (isadchw(adci))
				{
					// Установить следующий вход (блок ADC может измениться)
					const adcinmap_t * const adcmap = getadcmap(adci);
					ADC_TypeDef * const adc = adcmap->adc;

					ASSERT((adc->CR & (ADC_CR_JADSTART | ADC_CR_ADSTART)) == 0);
					adc->SQR1 = (adc->SQR1 & ~ (ADC_SQR1_L | ADC_SQR1_SQ1)) |
						0 * ADC_SQR1_L_0 |	// Выбираем преобразование с одного канала. Сканирования нет.
						adcmap->ch * ADC_SQR1_SQ1_0 |
						0;
					adc->CR |= ADC_CR_ADSTART;	// Запуск преобразования
					break;
				}
			}
		}
	}
	else
	{
		ASSERT(0);
	}
}

#if CPUSTYLE_STM32H7XX

	void
	ADC_IRQHandler(void)
	{
		ADCs_IRQHandler(ADC1);
	}

	void
	ADC3_IRQHandler(void)
	{
		ADCs_IRQHandler(ADC3);
	}

#elif CPUSTYLE_STM32MP1

	void
	ADC1_IRQHandler(void)
	{
		ADCs_IRQHandler(ADC1);
	}

	void
	ADC2_IRQHandler(void)
	{
		ADCs_IRQHandler(ADC2);
	}

#endif

#elif CPUSTYLE_STM32F1XX || CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX

static void
adcs_stm32f4xx_irq_handler(void)
{
	ASSERT(adc_input < board_get_adcinputs());
	//const unsigned long sr = ADC1->SR;
	ADC1->SR = 0;		// Сбрасываем все запросы прерывания.
	board_adc_store_data(board_get_adcch(adc_input), ADC1->DR & ADC_DR_DATA);	// на этом цикле используем результат
	// Select next ADC input
	for (;;)
	{
		if (++ adc_input >= board_get_adcinputs())
		{
			spool_adcdonebundle();
			break;
		}
		else
		{
			// Select next ADC input (only one)
			const uint_fast8_t adci = board_get_adcch(adc_input);
			if (isadchw(adci))
			{
				ADC1->SQR3 = (ADC1->SQR3 & ~ ADC_SQR3_SQ1) | (ADC_SQR3_SQ1_0 * adci);
				#if CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX
				ADC1->CR2 |= ADC_CR2_SWSTART;	// !!!!
				#endif
				break;
			}
		}
	}
}

void
ADC_IRQHandler(void)
{
	adcs_stm32f4xx_irq_handler();
}

void
ADC1_2_IRQHandler(void)
{
	adcs_stm32f4xx_irq_handler();
}



#elif CPUSTYLE_STM32F0XX
	#if STM32F0XX_MD
		void 
		ADC1_COMP_IRQHandler(void)
		{
			ASSERT(adc_input < board_get_adcinputs());
			board_adc_store_data(board_get_adcch(adc_input), ADC1->DR & ADC_DR_DATA);	// используем результат
			ADC1->ISR = ADC_ISR_EOC;
			ADC1->CHSELR = 1UL <<  board_get_adcch(adc_input);
			// Select next ADC input
			for (;;)
			{
				if (++ adc_input >= board_get_adcinputs())
				{
					spool_adcdonebundle();
					break;
				}
				else
				{
					// Select next ADC input (only one)
					const uint_fast8_t adci = board_get_adcch(adc_input);
					if (isadchw(adci))
					{
						ADC1->CHSELR = 1UL <<  board_get_adcch(adc_input);
						ADC1->CR = ADC_CR_ADSTART;	// ADC Start of Regular conversion
						break;
					}
				}
			}
		}
	#else /* STM32F0XX_MD */
		void 
		ADC1_IRQHandler(void)
		{
			ASSERT(adc_input < board_get_adcinputs());
			board_adc_store_data(board_get_adcch(adc_input), ADC1->DR & ADC_DR_DATA);	// используем результат
			ADC1->ISR = ADC_ISR_EOC;
			ADC1->CHSELR = 1UL <<  board_get_adcch(adc_input);
			// Select next ADC input
			for (;;)
			{
				if (++ adc_input >= board_get_adcinputs())
				{
					spool_adcdonebundle();
					break;
				}
				else
				{
					// Select next ADC input (only one)
					const uint_fast8_t adci = board_get_adcch(adc_input);
					if (isadchw(adci))
					{
						ADC1->CHSELR = 1UL << adci;
						ADC1->CR = ADC_CR_ADSTART;	// ADC Start of Regular conversion
						break;
					}
				}
			}
		}
	#endif /* STM32F0XX_MD */

#elif CPUSTYLE_STM32L0XX

	void 
	ADC1_COMP_IRQHandler(void)
	{
		ASSERT(adc_input < board_get_adcinputs());
		board_adc_store_data(board_get_adcch(adc_input), ADC1->DR & ADC_DR_DATA);	// используем результат
		ADC1->ISR = ADC_ISR_EOC;
		ADC1->CHSELR |= 1UL <<  board_get_adcch(adc_input);
		// Select next ADC input
		for (;;)
		{
			if (++ adc_input >= board_get_adcinputs())
			{
				spool_adcdonebundle();
				break;
			}
			else
			{
				// Select next ADC input (only one)
				const uint_fast8_t adci = board_get_adcch(adc_input);
				if (isadchw(adci))
				{
					ADC1->CHSELR |= 1UL << adci;
					ADC1->CR = ADC_CR_ADSTART;	// ADC Start of Regular conversion
					break;
				}
			}
		}
	}

#elif CPUSTYLE_STM32F30X

void 
ADC1_2_IRQHandler(void)
{
	ASSERT(adc_input < board_get_adcinputs());
	//const unsigned long sr = ADC1->SR;
	ADC1->ISR = 0;		// Сбрасываем все запросы прерывания.
	board_adc_store_data(board_get_adcch(adc_input), ADC1->DR & ADC_DR_RDATA);	// на этом цикле используем результат
	// Select next ADC input
	for (;;)
	{
		if (++ adc_input >= board_get_adcinputs())
		{
			spool_adcdonebundle();
			break;
		}
		else
		{
			// Select next ADC input (only one)
			const uint_fast8_t adci = board_get_adcch(adc_input);
			if (isadchw(adci))
			{
				ADC1->SQR1 = (ADC1->SQR1 & ~ ADC_SQR1_SQ1) | (ADC_SQR1_SQ1_0 * adci); 
				ADC1->CR |= ADC_CR_ADSTART;	// ADC Start of Regular conversion
				break;
			}
		}
	}
}

#elif CPUSTYLE_R7S721

void RAMFUNC_NONILINE
r7s721_adi_irq_handler(void)
{

	//dbg_putchar('.');
	//dbg_putchar('0' + adc_input);
	//dbg_putchar('0' + board_get_adcch(adc_input));

	//dbg_putchar(' ');
	/*
	static const volatile uint16_t * const adcports [HARDWARE_ADCINPUTS] =
	{
		& ADC.ADDRA,
		& ADC.ADDRB,
		& ADC.ADDRC,
		& ADC.ADDRD,
		& ADC.ADDRE,
		& ADC.ADDRF,
		& ADC.ADDRG,
		& ADC.ADDRH,
	};
	*/
	ASSERT(adc_input < board_get_adcinputs());
	//const unsigned long sr = ADC1->SR;
	////ADC1->ISR = 0;		// Сбрасываем все запросы прерывания.
	board_adc_store_data(board_get_adcch(adc_input), (& ADC.ADDRA) [board_get_adcch(adc_input)] >> 4);	// на этом цикле используем результат
	// Select next ADC input
	for (;;)
	{
		if (++ adc_input >= board_get_adcinputs())
		{
			ADC.ADCSR &= ~ ADC_SR_ADF;	// ADF: A/D end flag - Cleared by reading ADF while ADF = 1, then writing 0 to ADF
			// Это был последний вход
			spool_adcdonebundle();
			break;
		}
		else
		{
			// Select next ADC input (only one)
			const uint_fast8_t adci = board_get_adcch(adc_input);
			if (isadchw(adci))
			{
				ADC.ADCSR = (ADC.ADCSR & ~ (ADC_SR_ADF | ADC_SR_CH)) | 
					(adci << ADC_SR_CH_SHIFT) |	// канал для преобразования
					1 * ADC_SR_ADST |	// ADST: Single mode: A/D conversion starts
					0;
				break;
			}
		}
	}
}

#elif CPUSTYLE_T113 || CPUSTYLE_F133
	// ADC IRQ handler
	//#warning Unhandled CPUSTYLE_T113
#elif CPUSTYLE_A64
	// ADC IRQ handler

#elif CPUSTYLE_T507
	// ADC IRQ handler

#else
	// ADC IRQ handler
#endif


// хотя бы один вход (s-метр) есть.
void
hardware_adc_startonescan(void)
{
	//ASSERT((adc_input == 0) || (adc_input == board_get_adcinputs()));	// проверяем, успело ли отработать ранее запущенное преобразование
	if ((adc_input != 0) && (adc_input < board_get_adcinputs()))
		return;	// не успели
	// Ищем первый АЦП из встроеных в процессор
	for (adc_input = 0; adc_input < board_get_adcinputs(); ++ adc_input)
	{
		const uint_fast8_t adci = board_get_adcch(adc_input);
		if (isadchw(adci))
			break;
	}
	if (adc_input >= board_get_adcinputs())
		return;

#if CPUSTYLE_ATSAM3S || CPUSTYLE_ATSAM4S

	// Select next ADC input (only one)
	const portholder_t mask = ADC_CHER_CH0 << board_get_adcch(adc_input);
	ADC->ADC_CHER = mask; /* enable ADC */
	ADC->ADC_CHDR = ~ mask; /* disable ADC */
	ADC->ADC_CR = ADC_CR_START;	// Start the AD conversion

#elif CPUSTYLE_AT91SAM7S

	// Select next ADC input (only one)
	const portholder_t mask = AT91C_ADC_CH0 << board_get_adcch(adc_input);
	AT91C_BASE_ADC->ADC_CHDR = ~ mask; /* disable ADC inputs */
	AT91C_BASE_ADC->ADC_CHER = mask; /* enable ADC */
	AT91C_BASE_ADC->ADC_CR = AT91C_ADC_START;	// Start the AD conversion

#elif CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	// Установить следующий вход (блок ADC может измениться)
	const adcinmap_t * const adcmap = getadcmap(board_get_adcch(adc_input));
	ADC_TypeDef * const adc = adcmap->adc;

	if ((adc->CR & ADC_CR_ADEN) == 0)
		return;
	if ((adc->CR & ADC_CR_ADSTART) != 0)
		return;	// еще не закончилось ранее запущеное преобразование

	ASSERT((adc->CR & ADC_CR_JADSTART) == 0);
	ASSERT((adc->CR & ADC_CR_ADSTART) == 0);
	ASSERT((adc->CR & (ADC_CR_JADSTART | ADC_CR_ADSTART)) == 0);

	adc->SQR1 = (adc->SQR1 & ~ (ADC_SQR1_L | ADC_SQR1_SQ1)) |
		0 * ADC_SQR1_L_0 |	//Выбираем преобразование с одного канала. Сканирования нет.
		adcmap->ch * ADC_SQR1_SQ1_0 |
		0;
	adc->CR |= ADC_CR_ADSTART;	// Запуск преобразования

#elif CPUSTYLE_STM32F1XX || CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX
	//#warning TODO: to be implemented for CPUSTYLE_STM32F1XX

	// Установить следующий вход
	ADC1->SQR3 = (ADC1->SQR3 & ~ ADC_SQR3_SQ1) | (ADC_SQR3_SQ1_0 * board_get_adcch(adc_input));
	#if CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX
		ADC1->CR2 |= ADC_CR2_SWSTART;	// !!!!
	#endif

#elif CPUSTYLE_STM32F30X
	#warning TODO: Add code for STM32F30X support

	// Установить следующий вход
	ADC1->SQR1 = (ADC1->SQR1 & ~ ADC_SQR1_SQ1) | (ADC_SQR1_SQ1_0 * board_get_adcch(adc_input));
	ADC1->CR |= ADC_CR_ADSTART;	// ADC Start of Regular conversion

#elif CPUSTYLE_STM32L0XX

	ADC1->CHSELR = 1UL <<  board_get_adcch(adc_input);
	ADC1->CR = ADC_CR_ADSTART;	// ADC Start of Regular conversion

#elif CPUSTYLE_R7S721
	//#warning TODO: Add code for R7S721 ADC support
	// 27.4.1 Single Mode
	// Установить следующий вход
	ADC.ADCSR = (ADC.ADCSR & ~ (ADC_SR_CH)) |
		(board_get_adcch(adc_input) << ADC_SR_CH_SHIFT) |	// канал для преобразования
		1 * ADC_SR_ADST |	// ADST: Single mode: A/D conversion starts
		0;

#elif CPUSTYLE_STM32F0XX
	#warning: #warning Must be implemented for this CPU

#elif CPUSTYLE_T113 || CPUSTYLE_F133

	//#warning Unhandled CPUSTYLE_T113
#elif CPUSTYLE_A64

#else

	//#warning Undefined CPUSTYLE_XXX

#endif
}

#endif /* WITHCPUADCHW */


uint32_t hardware_get_random(void)
{
#if CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX || CPUSTYLE_STM32H7XX

	#if defined(STM32F446xx)
		#warning RNG not exist
		return 0;
	#elif defined(STM32F401xC)
		#warning RNG not exist
		return 0;
	#else
		if ((RCC->AHB2ENR & RCC_AHB2ENR_RNGEN) == 0)
		{
			RCC->AHB2ENR |= RCC_AHB2ENR_RNGEN;	/* RNG clock enable */
			(void) RCC->AHB2ENR;
			RNG->CR |= RNG_CR_RNGEN;
		}

		while ((RNG->SR & RNG_SR_DRDY) == 0)
			;
		return RNG->DR;
	#endif

#elif CPUSTYLE_STM32L0XX && defined (RCC_AHBENR_RNGEN)

	if ((RCC->AHBENR & RCC_AHBENR_RNGEN) == 0)
	{
		RCC->AHBENR |= RCC_AHBENR_RNGEN;	/* RNG clock enable */
		(void) RCC->AHBENR;
		RNG->CR |= RNG_CR_RNGEN;
	}

	while ((RNG->SR & RNG_SR_DRDY) == 0)
		;
	return RNG->DR;

#elif CPUSTYLE_ALLWINNER

	return cpu_getdebugticks();

#else

	//#warning RNG not exist - hardware_get_random not work
	return 0;

#endif


}

#if (__CORTEX_A != 0) && (! defined(__aarch64__))

/** \brief  Enable Floating Point Unit

  Critical section, called from undef handler, so systick is disabled
 */
__STATIC_INLINE void __FPU_Enable_fixed(void)
{
  __ASM volatile(
    //Permit access to VFP/NEON, registers by modifying CPACR
    "        MRC     p15,0,R1,c1,c0,2  \n"
	"        MOVW    R2, #:lower16:0x00F00000   \n"
	"        MOVT    R2, #:upper16:0x00F00000   \n"
	"        ORR     R1,R1,R2 \n"
	"        MCR     p15,0,R1,c1,c0,2  \n"

    //Ensure that subsequent instructions occur in the context of VFP/NEON access permitted
    "        ISB                       \n"

    //Enable VFP/NEON
    "        VMRS    R1,FPEXC          \n"
	"        MOVW    R2, #:lower16:0x40000000   \n"
	"        MOVT    R2, #:upper16:0x40000000   \n"
	"        ORR     R1,R1,R2 \n"
    "        VMSR    FPEXC,R1          \n"

    //Initialise VFP/NEON registers to 0
    "        MOV     R2,#0             \n"

    //Initialise D16 registers to 0
    "        VMOV    D0, R2,R2         \n"
    "        VMOV    D1, R2,R2         \n"
    "        VMOV    D2, R2,R2         \n"
    "        VMOV    D3, R2,R2         \n"
    "        VMOV    D4, R2,R2         \n"
    "        VMOV    D5, R2,R2         \n"
    "        VMOV    D6, R2,R2         \n"
    "        VMOV    D7, R2,R2         \n"
    "        VMOV    D8, R2,R2         \n"
    "        VMOV    D9, R2,R2         \n"
    "        VMOV    D10,R2,R2         \n"
    "        VMOV    D11,R2,R2         \n"
    "        VMOV    D12,R2,R2         \n"
    "        VMOV    D13,R2,R2         \n"
    "        VMOV    D14,R2,R2         \n"
    "        VMOV    D15,R2,R2         \n"

#if (defined(__ARM_NEON) && (__ARM_NEON == 1))
    //Initialise D32 registers to 0
    "        VMOV    D16,R2,R2         \n"
    "        VMOV    D17,R2,R2         \n"
    "        VMOV    D18,R2,R2         \n"
    "        VMOV    D19,R2,R2         \n"
    "        VMOV    D20,R2,R2         \n"
    "        VMOV    D21,R2,R2         \n"
    "        VMOV    D22,R2,R2         \n"
    "        VMOV    D23,R2,R2         \n"
    "        VMOV    D24,R2,R2         \n"
    "        VMOV    D25,R2,R2         \n"
    "        VMOV    D26,R2,R2         \n"
    "        VMOV    D27,R2,R2         \n"
    "        VMOV    D28,R2,R2         \n"
    "        VMOV    D29,R2,R2         \n"
    "        VMOV    D30,R2,R2         \n"
    "        VMOV    D31,R2,R2         \n"
#endif

    //Initialise FPSCR to a known state
    "        VMRS    R1,FPSCR          \n"
	"        MOVW    R2, #:lower16:0x00086060   \n"
	"        MOVT    R2, #:upper16:0x00086060   \n"
	"        AND     R1,R1,R2          \n" //Mask off all bits that do not have to be preserved. Non-preserved bits can/should be zero.
    "        VMSR    FPSCR,R1            "
    : : : "cc", "r1", "r2"
  );
}
#endif


// FPU access enable, disable caches
static void
sysinit_fpu_initialize(void)
{
#if CPUSTYLE_ARM_CM3 || CPUSTYLE_ARM_CM4 || CPUSTYLE_ARM_CM7
	#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)

		/* FPU enable on Cortex M4F */
		SCB->CPACR |= ((3UL << 10 * 2) | (3UL << 11 * 2));  /* set CP10 and CP11 Full Access */

		#if 0
			/* Lazy stacking enabled, automatic state saving enabled is a default state */
			/* http://infocenter.arm.com/help/topic/com.arm.doc.dai0298a/DAI0298A_cortex_m4f_lazy_stacking_and_context_switching.pdf */
			__set_FPSCR(			/* Floating-Point Context Control Register */
				(__get_FPSCR() & ~ (FPU_FPCCR_LSPEN_Msk)) | /* disable Lazy stacking feature */
				FPU_FPCCR_ASPEN_Msk |
				0);
		#endif

	#endif
	#ifdef UNALIGNED_SUPPORT_DISABLE
		SCB->CCR |= SCB_CCR_UNALIGN_TRP_Msk;
	#endif

#elif defined(__aarch64__)

	// FPU
	//__FPU_Enable_fixed();
	#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
		__set_SCTLR_EL3(__get_SCTLR_EL3() & ~ SCTLR_EL3_SA_Msk & ~ SCTLR_EL3_A_Msk);	// Disable stack alignment check. The possible values are
		__set_SCTLR_EL3(__get_SCTLR_EL3() | SCTLR_EL3_NAA_Msk);	// Unaligned accesses by the specified instructions do not generate an Alignment fault.

		__set_SCTLR_EL2(__get_SCTLR_EL2() | SCTLR_EL3_NAA_Msk);	// Unaligned accesses by the specified instructions do not generate an Alignment fault.
		__set_SCTLR_EL2(__get_SCTLR_EL2() & ~ SCTLR_EL3_A_Msk);	// Disable stack alignment check. The possible values are
		//__builtin_aarch64_set_fpcr( __builtin_aarch64_get_fpcr() & 0x00086060u);

		__set_CPACR_EL1(__get_CPACR_EL1() | 0x03 * (UINT64_C(1) << 20));	// FPEN 0x03 - 0b11 No instructions are trapped.
		__set_SCTLR_EL1(__get_SCTLR_EL1() | 0x01 * (UINT64_C(1) << 14));	// DZE - Enables access to the DC ZVA instruction at EL0. The possible values ar
		__set_SCTLR_EL1(__get_SCTLR_EL1() | SCTLR_EL3_NAA_Msk);	// Unaligned accesses by the specified instructions do not generate an Alignment fault.
		__set_SCTLR_EL1(__get_SCTLR_EL1() & ~ SCTLR_EL3_A_Msk);	// Disable stack alignment check. The possible values are
	#endif

	__set_FPCR(0x00000000);
	L1C_DisableCaches();
	L1C_DisableBTAC();
	MMU_Disable();

#elif (__CORTEX_A != 0)

	// FPU
	#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
	__FPU_Enable_fixed();
	#endif

	// AArch64 System register FPCR bits [26:15] are architecturally mapped to AArch32 System register FPSCR[26:15].
	__set_FPSCR(0x00000000);
	L1C_DisableCaches();
	L1C_DisableBTAC();
	MMU_Disable();

#elif CPUSTYLE_RISCV

	// 15.1.7.1 M-mode extension status register (MXSTATUS)
	//	(22) When the THEADISAE is 1, the C906 extended instruction set can be used
	//	(18) When MHRD is 1, hardware writeback is not performed after the TLB is missing.
	csr_set_bits_mxstatus(
			1 * (UINT32_C(1) << 22) |
			//1 * (UINT32_C(1) << 18) |
			0
			);

	/* disable interrupts*/
	csr_clr_bits_mie(MIE_MSI_BIT_MASK | MIE_MTI_BIT_MASK | MIE_MEI_BIT_MASK);	// MSI MTI MEI
	csr_clr_bits_mstatus(MSTATUS_MIE_BIT_MASK); // Disable interrupts routing
	// See:
	// https://people.eecs.berkeley.edu/~krste/papers/riscv-priv-spec-1.7.pdf
	// 3.1.8 Extension Context Status in mstatus Register

	csr_set_bits_mstatus(0x00006000);	/* MSTATUS_FS = 0x00006000 = Dirty */
 	csr_write_fcsr(0);             		/* initialize rounding mode, undefined at reset */
	//__FPU_Enable();


#endif /*  */
}

// GIC CPU Interface
static void
stsinit_irql_initialize(void)
{
#if defined(__GIC_PRESENT) && (__GIC_PRESENT == 1U)
	GIC_SetBinaryPoint(GIC_BINARY_POINT);

//	PRINTF("GIC_BINARY_POINT=%u\n", GIC_BINARY_POINT);
//	PRINTF("GIC_GetBinaryPoint()=%u\n", (unsigned) GIC_GetBinaryPoint());
	ASSERT(GIC_BINARY_POINT == GIC_GetBinaryPoint());

	if (arm_hardware_cpuid() == 0)
	{
		GIC_DistInit();
	}
#if defined(GIC_REDISTRIBUTOR_BASE)
	GIC_RedistInit();	// на каждом ядре
#endif /* GIC_REDISTRIBUTOR_BASE */
	GIC_CPUInterfaceInit(); //per CPU

#endif
	InitializeIrql(IRQL_USER);	// nested interrupts support
}

// non-zero if error
static int
sysinit_sdram_initialize(int configtype)
{
	int ec = 0;
#if WITHSDRAMHW && WITHISBOOTLOADER
	ec = arm_hardware_sdram_initialize(configtype);
#endif /* WITHSDRAMHW && WITHISBOOTLOADER */
	if (ec)
		return ec;
#if CPUSTYLE_T113 && ! WITHISBOOTLOADER
	// На 0x00028000:
	// При 0 видим память DSP
	// При 1 видим память что была при загрузке
	// 0: DSP 128K Local SRAM Remap for DSP_SYS
	// 1: DSP 128K Local SRAM Remap for System Boot
	// After system boots up, this bit must be set to 0 before using DSP
	//PRINTF("SYS_CFG->DSP_BOOT_RAMMAP_REG=%08" PRIX32 "\n", SYS_CFG->DSP_BOOT_RAMMAP_REG);
	SYS_CFG->DSP_BOOT_RAMMAP_REG = 0;
	//PRINTF("SYS_CFG->DSP_BOOT_RAMMAP_REG=%08" PRIX32 "\n", SYS_CFG->DSP_BOOT_RAMMAP_REG);
#endif /* CPUSTYLE_T113 && ! WITHISBOOTLOADER */
#if CPUSTYLE_F133
	/* Все 160 килобайт на 0x00020000 доступны процссору */
	SYS_CFG->DSP_BOOT_RAMMAP_REG = 1;
#endif /* CPUSTYLE_F133 */
	return ec;
}

static void
sysinit_debug_initialize(void)
{
#if WITHDEBUG
	HARDWARE_DEBUG_INITIALIZE();
	HARDWARE_DEBUG_SET_SPEED(DEBUGSPEED);
#endif /* WITHDEBUG */
#if CPUSTYLE_STM32MP1

	//RCC->DBGCFGR |= RCC_DBGCFGR_TRACECKEN_Msk;
	RCC->DBGCFGR |= RCC_DBGCFGR_DBGCKEN_Msk;

	RCC->DBGCFGR = (RCC->DBGCFGR & ~ (RCC_DBGCFGR_TRACEDIV_Msk)) |
			RCC_DBGCFGR_TRACEDIV_2;

	RCC->DBGCFGR |= RCC_DBGCFGR_DBGRST_Msk;
	RCC->DBGCFGR &= ~ RCC_DBGCFGR_DBGRST_Msk;

	//printhex32(DBGMCU_BASE, DBGMCU, sizeof * DBGMCU);
	DBGMCU->CR = 0;
	DBGMCU->APB4FZ1 = 0;	/*!< Debug MCU APB4FZ1 freeze register CPU1 */
	DBGMCU->APB4FZ2 = 0;	/*!< Debug MCU APB4FZ2 freeze register CPU2 */
	DBGMCU->APB1FZ1 = 0;	/*!< Debug MCU APB1FZ1 freeze register CPU1 */
	DBGMCU->APB1FZ2 = 0;	/*!< Debug MCU APB1FZ2 freeze register CPU2 */
	DBGMCU->APB2FZ1 = 0;	/*!< Debug MCU APB2FZ1 freeze register CPU1 */
	DBGMCU->APB2FZ2 = 0;	/*!< Debug MCU APB2FZ2 freeze register CPU2 */
	DBGMCU->APB3FZ1 = 0;	/*!< Debug MCU APB3FZ1 freeze register CPU1 */
	DBGMCU->APB3FZ2 = 0;	/*!< Debug MCU APB3FZ2 freeze register CPU2 */
	DBGMCU->APB5FZ1 = 0;	/*!< Debug MCU APB5FZ1 freeze register CPU1 */
	DBGMCU->APB5FZ2 = 0;	/*!< Debug MCU APB5FZ2 freeze register CPU2 */

	/*
	 * Sleep bit only affects the Cortex®-M4, the Cortex®-A7 debug clock continues to run even when the core clocks are stopped (PxSTOP mode).
	 */

	DBGMCU->CR =
		DBGMCU_CR_DBG_SLEEP_Msk |
		DBGMCU_CR_DBG_STOP_Msk |
		DBGMCU_CR_DBG_STANDBY_Msk |
		0;


	//printhex32(DBGMCU_BASE, DBGMCU, sizeof * DBGMCU);

	//RCC->DBGCFGR |= RCC_DBGCFGR_DBGRST_Msk;

#endif /* CPUSTYLE_STM32MP1 */
}
#if defined(__aarch64__)
/**
 * @brief Checks if the CPU core supports ARM GICv3/v4 System Registers.
 * @return 1 if GICv3/v4 is supported, 0 if only GICv2 (or legacy) is available.
 */
static int Is_GICv3_Supported(void) {
    const uint64_t pfr0 = __get_ID_AA64PFR0_EL1();

    /*
     * In ARM Architecture Reference Manual:
     * ID_AA64PFR0_EL1.GIC bits [27:24] specify GIC system register support:
     * - 0b0000: GICv3/v4 system register interface is NOT implemented (Legacy GICv2 mode).
     * - 0b0001: GICv3/v4 system register interface IS implemented.
     */
    uint32_t gic_status = (uint32_t)((pfr0 >> 24) & 0x0FU);

    return (gic_status == 1U);
}
#endif /* defined(__aarch64__) */

static void
sysinit_vbar_initialize(void)
{
#if defined(__aarch64__)

	extern unsigned long __Vectors64;
	const uintptr_t vbase = (uintptr_t) & __Vectors64;

	ASSERT((vbase & 0x7FF) == 0);

	//__set_VBAR_EL1(vbase);	 // Set Vector Base Address Register (Bits 10..0 of address should be zero)
	//__set_VBAR_EL2(vbase);	 // Set Vector Base Address Register (Bits 10..0 of address should be zero)
	__set_VBAR_EL3(vbase);	 // Set Vector Base Address Register (Bits 10..0 of address should be zero)

	// D24.2.169 SCR_EL3, Secure Configuration Register
	__set_SCR_EL3(__get_SCR_EL3() & ~ (UINT64_C(1) << 0));	// NS=0 is in Secure state (see FEAT_RME)
	__set_SCR_EL3(__get_SCR_EL3() | (UINT64_C(1) << 1));	// Physical IRQ while executing at all exception levels are taken in EL3
	__set_SCR_EL3(__get_SCR_EL3() | (UINT64_C(1) << 2));	// Physical FIQ while executing at all exception levels are taken in EL3

	#if (__CORTEX_A == 55U)
		if (Is_GICv3_Supported())
		{
			/* Step 3: Enable System Register Access (SRE) via the CPU interface */
			//__set_ICC_SRE_EL3(0xF);
			__ISB(); /* Force architectural register state changes to execute immediately */

			//__set_ICC_PMR_EL1(0xFF);
			__set_ICC_IGRPEN1_EL3(1); /* Enable Group 1 signaling */
			/* Open the interrupt priority filter gateway completely (0xFF allows all priorities) */
		 //   __set_ICC_PMR_EL1(0xFF);

			__set_ICC_IGRPEN0_EL1(1);

		//    /* Step 4: Configure routing at the core architecture level (SCR_EL3) */
		//    uint64_t scr = __get_SCR_EL3();
		//    scr &= ~ (UINT64_C(1) << 0); /* Clear NS bit */
		//    scr |= (UINT64_C(1) << 1);  /* Set IRQ bit: Route Non-Secure Group 1 interrupts to lower EL levels as IRQ */
		//    scr |= (UINT64_C(1) << 2);  /* Set IRQ bit: Route Non-Secure Group 1 interrupts to lower EL levels as IRQ */
		//    //scr |= (UINT64_C(1) << 10); /* Set RW bit: Enforce Execution at lower ELs to run in 64-bit mode (AArch64) */
		//    __set_SCR_EL3(scr);
		////	// D24.2.169 SCR_EL3, Secure Configuration Register
		////	__set_SCR_EL3(__get_SCR_EL3() | (UINT64_C(1) << 1));	// Physical IRQ while executing at all exception levels are taken in EL3
		////	__set_SCR_EL3(__get_SCR_EL3() | (UINT64_C(1) << 2));	// Physical FIQ while executing at all exception levels are taken in EL3

			__ISB(); /* Final pipeline instruction synchronization */
		}
	#endif

#elif (__CORTEX_A != 0) || CPUSTYLE_ARM9

	extern unsigned long __Vectors;
	const uintptr_t vbase = (uintptr_t) & __Vectors;

	ASSERT((vbase & 0x01F) == 0);
	__set_VBAR(vbase);	 // Set Vector Base Address Register (bits 4..0 should be zero)

	__set_SCTLR(__get_SCTLR() & ~ SCTLR_V_Msk);	// v=0 - use VBAR as vectors address
	__set_SCTLR(__get_SCTLR() & ~ SCTLR_A_Msk);	// 0 = Strict alignment fault checking disabled. This is the reset value.
	#if __ARM_ARCH == 8
	__set_SCR(__get_SCR() & ~ (UINT32_C(1) << 0));	// PE is in Secure state.
	__set_SCR(__get_SCR() & ~ (UINT32_C(1) << 1));	// IRQs taken to IRQ mode.
	__set_SCR(__get_SCR() & ~ (UINT32_C(1) << 2));	// FRQs taken to FRQ mode.
	#endif

#endif /* (__CORTEX_A != 0) */

#if CPUSTYLE_RISCV

	// http://five-embeddev.com/riscv-isa-manual/latest/machine.html#machine-trap-vector-base-address-register-mtvec
	// 3.1.7 Machine Trap-Vector Base-Address Register (mtvec)
	// https://five-embeddev.com/baremetal/vectored_interrupts/

	//TP();
//	PRINTF("MSIP0: %08X\n", * (volatile uint32_t *) RISCV_MSIP0);
//	* (volatile uint32_t *) RISCV_MSIP0 |= 0x01;
//	PRINTF("MSIP0: %08X\n", * (volatile uint32_t *) RISCV_MSIP0);
	extern uint32_t __Vectors [];
	const uintptr_t vbase = (uintptr_t) & __Vectors;
	ASSERT((vbase & 0x03) == 0);
//	TP();

	//PRINTF("vbase=%p\n", (void *) vbase);
	const uintptr_t vbaseval = vbase | 0x01;	/* set Vectored mode */
	csr_write_mtvec(vbaseval);	/* Machine */
	csr_write_stvec(vbaseval);	/* for supervisor privileges */
	//csr_write_utvec(vbaseval);	/* for user privilege*/

	ASSERT(csr_read_mtvec() == vbaseval);
	ASSERT(csr_read_stvec() == vbaseval);

	PLIC->PLIC_MTH_REG = ARM_USER_PRIORITY;
	{
		unsigned i;
		for (i = 0; i < ARRAY_SIZE(PLIC->PLIC_MIE_REGn); ++ i)
			PLIC->PLIC_MIE_REGn [i] = 0;
	}

	csr_set_bits_mstatus(MSTATUS_MIE_BIT_MASK); // Enable interrupts routing
	csr_set_bits_mie(MIE_MEI_BIT_MASK);	// MEI
	//csr_set_bits_mie(MIE_MTI_BIT_MASK);	// MTI - timer
	csr_set_bits_sstatus(MSTATUS_MIE_BIT_MASK); // Enable interrupts routing
	csr_set_bits_sie(MIE_MEI_BIT_MASK);	// MEI

#endif /* CPUSTYLE_RISCV */
}

// SystemInit (on Core #0)
// Reset_CPUn_Handler ((on Core #1..)
static void sysinit_smp_initialize(void)
{
#if (__CORTEX_A == 55U) && defined(__aarch64__)
	/**
	 * cortex_a55_trm_100442_0200_03_en.pdf
	 * dsu_trm_100453_0401_05_en.pdf - Arm® DynamIQ™ Shared Unit Technical Reference Manual
	 */
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 0));	// ACTLREN - Auxiliary Control Registers enable. CPUACTLR and CLUSTERACTLR
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 1));	// ECTLREN - Extended Control Registers enable. CPUECTLR and CLUSTERECTLR
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 7));	// PWREN, Power Control Registers enable - CPUPWRCTLR, CLUSTERPWRCTLR, CLUSTERPWRDN, CLUSTERPWRSTAT, CLUSTERL3HIT and CLUSTERL3MISS
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 11));	// SMEN, Scheme Management Registers enable
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 12));	// CLUSTERPMUEN, Performance Management Registers enable

	// set the CPUECTLR.SMPEN
	////	__set_CPUECTLR(__get_CPUECTLR() | (UINT64_C(1) << 6));	// SMPEN 1: Enables data coherency with other cores in the cluster.

	__ISB();
	__DSB();

#elif (__CORTEX_A == 55U) && ! defined(__aarch64__)
	/**
	 * cortex_a55_trm_100442_0200_03_en.pdf
	 * dsu_trm_100453_0401_05_en.pdf - Arm® DynamIQ™ Shared Unit Technical Reference Manual
	 */
	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 0));    // CPUACTLR write access control. The possible
	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 1));    // CPUECTLR write access control. The possible
	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 7));	// PWREN, Power Control Registers enable - CPUPWRCTLR, CLUSTERPWRCTLR, CLUSTERPWRDN, CLUSTERPWRSTAT, CLUSTERL3HIT and CLUSTERL3MISS
	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 11));	// SMEN, Scheme Management Registers enable
	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 12));	// CLUSTERPMUEN, Performance Management Registers enable

	__ISB();
	__DSB();

#elif (__CORTEX_A == 53U) && defined(__aarch64__)
	/**
	 * DDI0500J_cortex_a53_r0p4_trm.pdf
	 * Set the SMPEN bit before enabling the caches, even if there is only one core in the system.
	 */
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 0));	// CPUACTLR write access control. The possible
	__set_ACTLR_EL3(__get_ACTLR_EL3() | (UINT32_C(1) << 1));	// CPUECTLR write access control. The possible
	//__set_CPUACTLR(__get_CPUACTLR() | (UINT64_C(1) << 44));	// [44] ENDCCASCI Enable data cache clean as data cache clean/invalidate.

	// set the CPUECTLR.SMPEN
	__set_CPUECTLR_EL1(__get_CPUECTLR_EL1() | (UINT64_C(1) << 6));	// SMPEN 1: Enables data coherency with other cores in the cluster.

	// 4.5.28 Auxiliary Control Register
	// bit6: L2ACTLR write access control
	__set_ACTLR_EL3(__get_ACTLR_EL3() & ~ (UINT32_C(1) << 6));	/* не надо - но стояло как результат запуcка из UBOOT */
	__ISB();
	__DSB();

#elif (__CORTEX_A == 53U) && ! defined(__aarch64__)
	/**
	 * DDI0500J_cortex_a53_r0p4_trm.pdf
	 * Set the SMPEN bit before enabling the caches, even if there is only one core in the system.
	 */
	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 0));	// CPUACTLR write access control. The possible
	//__set_CPUACTLR(__get_CPUACTLR() | (UINT64_C(1) << 44));	// [44] ENDCCASCI Enable data cache clean as data cache clean/invalidate.

	__set_ACTLR(__get_ACTLR() | (UINT32_C(1) << 1));	// CPUECTLR write access control. The possible
	// set the CPUECTLR.SMPEN
	__set_CPUECTLR(__get_CPUECTLR() | (UINT64_C(1) << 6));	// SMPEN 1: Enables data coherency with other cores in the cluster.
	// 4.5.28 Auxiliary Control Register
	// bit6: L2ACTLR write access control
	__set_ACTLR(__get_ACTLR() & ~ (UINT32_C(1) << 6));	/* не надо - но стояло как результат запуcка из UBOOT */
	__ISB();
	__DSB();

#elif (__CORTEX_A == 7U)
	#if WITHSMPSYSTEM
		// set the ACTLR.SMP
		__set_ACTLR(__get_ACTLR() | ACTLR_SMP_Msk);
	#else /* WITHSMPSYSTEM */
		// clear the ACTLR.SMP
		__set_ACTLR(__get_ACTLR() & ~ ACTLR_SMP_Msk);
	#endif /* WITHSMPSYSTEM */
	__ISB();
	__DSB();

#elif (__CORTEX_A == 9U)
	// not set the ACTLR.SMP
	// 0x02: L2 Prefetch hint enable
	__set_ACTLR(__get_ACTLR() | ACTLR_L1PE_Msk | ACTLR_FW_Msk | (UINT32_C(1) << 1));
	#if WITHSMPSYSTEM
		__set_ACTLR(__get_ACTLR() | ACTLR_SMP_Msk);
	#else /* WITHSMPSYSTEM */
		__set_ACTLR(__get_ACTLR() & ~ ACTLR_SMP_Msk);
	#endif /* WITHSMPSYSTEM */
	__ISB();
	__DSB();

#elif defined(__riscv)

#else
	#warning Unhandled CPU

#endif /* (__CORTEX_A == 9U) */
}


// инициализация контроллера питания (не только DDR память. бывает и GPIO)
void sysinit_pmic_initialize(int configtype)
{
#if defined (BOARD_PMIC_SELECTOR)
	BOARD_PMIC_SELECTOR(configtype);
#elif defined (BOARD_PMIC_INITIALIZE)
	BOARD_PMIC_INITIALIZE();
#endif /* BOARD_PMIC_INITIALIZE */
}


#if CPUSTYLE_VM14

/* Сбросить второе ядро чтобы не мешало процессу загрузки */
static void resetCPU(unsigned core)
{
	ASSERT(core != 0);

    const uint32_t psmask = UINT32_C(0x03) << (core * 8);	/* SCU_PWR mask */
    ((volatile uint32_t *) SCU_CONTROL_BASE) [2] |= psmask;	/* reset target CPU */
}

//Закометарить следующую строку при сборке проекта для старта из флешки :
//#define USE_ALT_START_FROR_SECOND_CORE 1
//
#ifdef USE_ALT_START_FROR_SECOND_CORE
typedef void (*cpu_startup_remap)(void);
static cpu_startup_remap startup_remap __attribute__ ((section (".CPU_Internal"))) = {0};
#endif

/* функция вызывается из start-up до копирования в SRAM всех "быстрых" функций и до инициализации переменных
*/
// watchdog disable, clock initialize, cache enable
void
SystemInit_BOOT0(void)
{
	resetCPU(1);
	sysinit_fpu_initialize();	// FPU access enable, disable caches
	stsinit_irql_initialize();	// GIC CPU Interface
	sysinit_gpio_initialize();
	
}

#endif /* CPUSTYLE_VM14 */

uint32_t SystemCoreClock = 24000000;     /*!< System Clock Frequency (Core Clock)  */

void SystemCoreClockUpdate(void)
{
	SystemCoreClock = CPU_FREQ;
}


// Arm® DynamIQ™ Shared Unit
static void sysinit_dsu_initialize()
{
#if (__CORTEX_A == 55U) && defined(__aarch64__)
	//	__get_CLUSTERCFR_EL1()=073FC237
	//	__get_CLUSTERECTLR_EL1()=00000500
	//	__get_CLUSTERPWRCTLR_EL1()=000000F0
//	PRINTF("__get_CLUSTERCFR_EL1()=%08X\n", (unsigned) __get_CLUSTERCFR_EL1());
//	PRINTF("__get_CLUSTERECTLR_EL1()=%08X\n", (unsigned) __get_CLUSTERECTLR_EL1());
//	PRINTF("__get_CLUSTERPWRCTLR_EL1()=%08X\n", (unsigned) __get_CLUSTERPWRCTLR_EL1());
//	PRINTF("__get_CLUSTERPWRDN_EL1()=%08X\n", (unsigned) __get_CLUSTERPWRDN_EL1());
#endif /* (__CORTEX_A == 55U) */
#if (__CORTEX_A == 55U) && ! defined(__aarch64__)
	//	__get_CLUSTERCFR()=073FC237
	//	__get_CLUSTERECTLR()=00000500
	//	__get_CLUSTERPWRCTLR()=000000F0
	//	__get_CLUSTERPWRDN()=00000000
//	PRINTF("__get_CLUSTERCFR()=%08X\n", (unsigned) __get_CLUSTERCFR());
//	PRINTF("__get_CLUSTERECTLR()=%08X\n", (unsigned) __get_CLUSTERECTLR());
//	PRINTF("__get_CLUSTERPWRCTLR()=%08X\n", (unsigned) __get_CLUSTERPWRCTLR());
//	PRINTF("__get_CLUSTERPWRDN()=%08X\n", (unsigned) __get_CLUSTERPWRDN());
#endif /* (__CORTEX_A == 55U) */
}

#if CPUSTYLE_ALLWINNER && CPUSTYLE_T507

static void gpadc_init(void)
{
	PRCM->VDD_SYS_PWROFF_GATING_REG |= (UINT32_C(1) << 4); // ANA_VDDON_GATING
	local_delay_ms(10);
	CCU->GPADC_BGR_REG &= ~ (UINT32_C(1) << 16);///0: Assert reset
	CCU->GPADC_BGR_REG |= (UINT32_C(1) << 16);///1: De-assert reset
	CCU->GPADC_BGR_REG |= (UINT32_C(1) << 0);///1: Pass clock

	//GPADC->GP_SR_CON |= (0x2f << 0);
	GPADC->GP_CTRL |= (0x2 << 18);///continuous mode



	GPADC->GP_CTRL |= (UINT32_C(1) << 17);///calibration
	if (local_wait32mask(& GPADC->GP_CTRL, (UINT32_C(1) << 17), 0 * (UINT32_C(1) << 17), 100))
	{
		PRINTF("GPADC calibration timeout\n");
	}
//	while((GPADC->GP_CTRL & (UINT32_C(1) << 17)) != 0) // Wait for calibration complete
//		;

	GPADC->GP_CS_EN =
		(UINT32_C(1) << 0) | // CH0 enable
		0;
	GPADC->GP_CTRL |= (UINT32_C(1) << 16);	// ADC Function Enable
}

static int resequal(float r1, float r2)
{
	const float delta = r1 / r2;
	return delta > 0.95 && delta < 1.15;
}

static int gpadc_test(void)
{
	if (local_wait32mask(& GPADC->GP_DATA_INTS, (UINT32_C(1) << 0), 1 * (UINT32_C(1) << 0), 100))
	{
		PRINTF("GPADC read ch0 data timeout\n");
		return -1;
	}
	else
	{
		GPADC->GP_DATA_INTS = (UINT32_C(1) << 0);	// Clear CH0_DATA_PENGDING

		int Vout = GPADC->GP_CH0_DATA & 0x0FFF;
		int RA = 10000;	// lower part
		int FS = 4095;
		int RB = RA / (((float) FS / (float) Vout) - 1);
		PRINTF("GPADC= %d (%d mV), RB=%d\n", (int) Vout, 1800 * Vout / 4095, RB);
		if (0)
			return -1;
		else if (resequal(RB, 1000))
			return 1;//PRINTF("Config-1\n");
		else if (resequal(RB, 2700))
			return 2;//PRINTF("Config-2\n");
		else if (resequal(RB, 5100))
			return 3;//PRINTF("Config-3\n");
		else if (resequal(RB, 8200))
			return 4;//PRINTF("Config-4\n");
		else if (resequal(RB, 14000))
			return 5;//PRINTF("Config-5\n");
		else if (resequal(RB, 27000))
			return 6;//PRINTF("Config-6\n");
		else if (resequal(RB, 68000))
			return 7;//PRINTF("Config-7\n");
		else
			return 8;//PRINTF("Config-8\n");

	}
}
#endif

int sysinit_getconfigtype(void)
{
#if CPUSTYLE_ALLWINNER && CPUSTYLE_T507
	gpadc_init();
	int v = gpadc_test();
	PRINTF("sysinit_getconfigtype: configtype=%d\n", v);
	dbg_flush();
	return v;
#else
	return 0;
#endif
}

// watchdog disable, clock initialize, cache enable
void
SystemInit(void)
{
#if 0
	// тест bootloader-а
	{
		BOARD_BLINK_INITIALIZE_UNSAFE();
		for (;;)
		{
			BOARD_BLINK_SETSTATE_UNSAFE(1);
			softdelay();
			BOARD_BLINK_SETSTATE_UNSAFE(0);
			softdelay();
		}
	}
#endif
	watchdog_initialize();	/* разрешение сторожевого таймера в устройстве */
	sysinit_timestamp_initialize();
	//PRINTF("CCU->PLL_CPU_CTRL_REG=%08X\n", (unsigned) CCU->PLL_CPU_CTRL_REG);
	//PRINTF("CCU->MBUS_MAT_CLK_GATING_REG=%08X\n", (unsigned) CCU->MBUS_MAT_CLK_GATING_REG);
#if CPUSTYLE_VM14
	resetCPU(1);
#endif /* CPUSTYLE_VM14 */
	sysinit_fpu_initialize();	// FPU access enable, disable caches
	sysinit_perfmeter_initialize();
	sysinit_hwtimer_initialize();
	sysinit_vbar_initialize();		// interrupt vectors relocate
	stsinit_irql_initialize();	// GIC CPU Interface
	sysinit_smp_initialize();	// Set SMP bit
#ifdef USE_HAL_DRIVER
	HAL_Init();
#endif /* USE_HAL_DRIVER */
	sysinit_boot_disconnect();
	sysinit_pll_initialize(0);		// PLL iniitialize - minimal freq
	SystemCoreClockUpdate();
#ifdef USE_HAL_DRIVER
	HAL_Init();
#endif /* USE_HAL_DRIVER */
	sysinit_gpio_initialize();
	sysinit_debug_initialize();
#ifdef BOARD_BLINK_INITIALIZE
	BOARD_BLINK_INITIALIZE();
#endif
	const int configtype = sysinit_getconfigtype();
	sysinit_pmic_initialize(configtype);
	sysinit_pll_initialize(1);		// PLL iniitialize - overdrived freq
	SystemCoreClockUpdate();
#ifdef USE_HAL_DRIVER
	HAL_Init();
#endif /* USE_HAL_DRIVER */
	sysinit_debug_initialize();
	int ec = sysinit_sdram_initialize(configtype);
	if (ec)
	{
		PRINTF("sysinit_sdram_initialize() failure.\n");
		for (;;)
			;
	}
	sysinit_mmu_tables();			// Инициализация таблиц. */
	sysinit_cache_initialize();		// caches iniitialize
	sysinit_cache_L2_initialize();	// L2 cache, SCU initialize
	sysinit_ttbr_initialize();		/* Загрузка TTBR, инвалидация кеш памяти и включение MMU */
	sysinit_dsu_initialize();
#if WITHSDHCHW
	hardware_sdhost_initialize();	/* если есть аппаратный контрлллер SD CARD */
#endif /* WITHSDHCHW */
}

/* Функция, вызываемая для инициализации DDR памяти из XFEL */
void __attribute__((used)) SystemDRAMInit(void)
{
#if CPUSTYLE_VM14
	resetCPU(1);
#endif /* CPUSTYLE_VM14 */
	sysinit_timestamp_initialize();
	sysinit_fpu_initialize();	// FPU access enable, disable caches
	sysinit_smp_initialize();	// Set SMP bit
	sysinit_perfmeter_initialize();
	sysinit_hwtimer_initialize();
	sysinit_gpio_initialize();
	sysinit_debug_initialize();
	const int configtype = sysinit_getconfigtype();
	sysinit_pmic_initialize(configtype);
	int ec = sysinit_sdram_initialize(configtype);
	if (ec)
	{
		PRINTF("sysinit_sdram_initialize() failure.\n");
	}
}

#if (__CORTEX_A != 0) || CPUSTYLE_ARM9

static void cortexa_cpuinfo(void)
{
#if defined(__aarch64__)
	dbg_putchar('$');
	PRINTF("CPU%u: VBAR_EL3=%08" PRIX64 ", TTBR0_EL3=%08" PRIX64 ", SCTLR_EL1=%08" PRIX64 ", SCTLR_EL3=%08" PRIX64 ", TCR_EL3=%08X, sp=%08" PRIX64 ", MPIDR_EL1=%08" PRIX64 " %u MHz\n",
			(unsigned) arm_hardware_cpuid(),
			__get_VBAR_EL3(),
			__get_TTBR0_EL3(),
			__get_SCTLR_EL1(),
			__get_SCTLR_EL3(),
			(unsigned) __get_TCR_EL3(),
			__get_SP64(),
			__get_MPIDR_EL1(),
			(unsigned) (CPU_FREQ / 1000 / 1000)
			);
	dbg_flush();
#else /* defined(__aarch64__) */
	dbg_putchar('$');
	PRINTF("CPU%u: VBAR=%p, TTBR0=%p, cpsr=%08X, SCTLR=%08X, ACTLR=%08X, sp=%08" PRIX32 ", MPIDR=%08" PRIX32 " %u MHz\n",
			(unsigned) arm_hardware_cpuid(),
			(void *) __get_VBAR(),
			(void *) __get_TTBR0(),
			(unsigned) __get_CPSR(),
			(unsigned) __get_SCTLR(),
			(unsigned) __get_ACTLR(),
			__get_SP(),
			__get_MPIDR(),
			(unsigned) (CPU_FREQ / 1000 / 1000)
			);
	dbg_flush();
#endif /* defined(__aarch64__) */
}


#if (__ARM_ARCH == 8)

// see also __set_RVBAR_EL3(startfunc);
static void arm_hardware_setrvaddr(uint_fast64_t startfunc, unsigned core)
{
#if CPUSTYLE_A64
	CPUX_CFG->C_CTRL_REG0 |= UINT32_C(1) << (24 + core);	// AA64nAA32 - не помогает обойтись без trampoline32
	CPUX_CFG->RVBARADDR [core].LOW = ptr_lo32(startfunc);
	CPUX_CFG->RVBARADDR [core].HIGH = ptr_hi32(startfunc);
#elif CPUSTYLE_H616
	C0_CPUX_CFG_H616->C0_CTRL_REG0 |= UINT32_C(1) << (24 + core);	// AA64nAA32 - This pin is sampled only during reset of the processor
	C0_CPUX_CFG_H616->RVBARADDR [core].LOW = ptr_lo32(startfunc);
	C0_CPUX_CFG_H616->RVBARADDR [core].HIGH = ptr_hi32(startfunc);
#elif CPUSTYLE_T507 || CPUSTYLE_A133
	// AA64nAA32 - не помогает обойтись без trampoline32
	C0_CPUX_CFG->C0_CTRL_REG0 |= UINT32_C(1) << (24 + core);	// AA64nAA32 - This pin is sampled only during reset of the processor
	CPU_SUBSYS_CTRL->CPUx_CTRL_REG [core] |= UINT32_C(1) << 0;	// AA64nAA32 - This pin is sampled only during reset of the processor.
	CPU_SUBSYS_CTRL->RVBARADDR [core].LOW = ptr_lo32(startfunc);
	CPU_SUBSYS_CTRL->RVBARADDR [core].HIGH = ptr_hi32(startfunc);
#elif CPUSTYLE_A733
	CPU_SUBSYS_CTRL->CLU0 [core].CPU_CTRL_REG |= (UINT32_C(1) << 0); // Register width state AA64NAA32 0: AArch32 1: AArch64
	CPU_SUBSYS_CTRL->CLU0 [core].RVBARADDR_L = ptr_lo32(startfunc);
	CPU_SUBSYS_CTRL->CLU0 [core].RVBARADDR_H = ptr_hi32(startfunc);
#else
	#error Unexpected CPUSTYLE_xxx
#endif

}

void aarch64_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	// aarch32 opcodes for switch to 64-bit mode
	static __ALIGNED(4) const uint32_t trampoline32 [] =
	{
		0xE3A03003,	// 	mov	r3, #3
		0xEE0C3F50,	// 	mcr	15, 0, r3, cr12, cr0, {2}
		0xF57FF06F,	// 	isb	sy
		0xE320F003,	// 	wfi
		0xE320F002,	// 	wfe
		0xEAFFFFFD,	// 	b	10 <trampoline32+0x10>
	};

	arm_hardware_setrvaddr(startfunc, core);
	aarch32_mp_cpuN_start((uintptr_t) trampoline32, core);
}

#if ! defined(__aarch64__)

void __NO_RETURN
run64(uint_fast64_t startfunc)
{
	const int AA64NAA32 = 1;
	// Start aarch64 core as application
	//__set_RVBAR_EL3(startfunc);
	arm_hardware_setrvaddr(startfunc, arm_hardware_cpuid());	// запуск на своём же ядре
	// RMR - Reset Management Register
	// https://developer.arm.com/documentation/ddi0500/j/CIHHJJEI
	if (AA64NAA32)
	{
		uint32_t CODE = 0x03;	// bits: 0x02 - request warm reset,  0x01: - aarch64 (0x00 - aarch32)
		//uint32_t CODE = 0x02;	// bits: 0x02 - request warm reset,  0x01: - aarch64 (0x00 - aarch32)

		//__set_CP(15, 0, result, 12, 0, 2);
		//__set_CP(15, 4, result, 12, 0, 2);	// HRMR - UndefHandler
		// G8.2.123 RMR, Reset Management Register
		__set_CP(15, 0, CODE, 12, 0, 2);	// RMR_EL1 - work okay
		//__set_CP(15, 3, result, 12, 0, 2);	// RMR_EL2 - UndefHandler
		//__set_CP(15, 6, result, 12, 0, 2);	// RMR_EL3 - UndefHandler
	}
	else
	{
		//uint32_t CODE = 0x03;	// bits: 0x02 - request warm reset,  0x01: - aarch64 (0x00 - aarch32)
		uint32_t CODE = 0x02;	// bits: 0x02 - request warm reset,  0x01: - aarch64 (0x00 - aarch32)

		//__set_CP(15, 0, result, 12, 0, 2);
		//__set_CP(15, 4, result, 12, 0, 2);	// HRMR - UndefHandler
		// G8.2.123 RMR, Reset Management Register
		__set_CP(15, 0, CODE, 12, 0, 2);	// RMR_EL1 - work okay
		//__set_CP(15, 3, result, 12, 0, 2);	// RMR_EL2 - UndefHandler
		//__set_CP(15, 6, result, 12, 0, 2);	// RMR_EL3 - UndefHandler
	}

	__ISB();
	__WFI();

	for (;;)
	{
		__WFE();
	}
}

#endif /* ! defined(__aarch64__) */

#endif /* (__ARM_ARCH == 8) */

#if CPUSTYLE_STM32MP1


/*
 * Cores secure magic numbers
 * Constant to be stored in bakcup register
 * BOOT_API_MAGIC_NUMBER_TAMP_BCK_REG_IDX
 */
//#define BOOT_API_A7_CORE0_MAGIC_NUMBER				0xCA7FACE0U
#define BOOT_API_A7_CORE1_MAGIC_NUMBER				0xCA7FACE1U

/*
 * TAMP_BCK4R register index
 * This register is used to write a Magic Number in order to restart
 * Cortex A7 Core 1 and make it execute @ branch address from TAMP_BCK5R
 */
//#define BOOT_API_CORE1_MAGIC_NUMBER_TAMP_BCK_REG_IDX		4U

/*
 * TAMP_BCK5R register index
 * This register is used to contain the branch address of
 * Cortex A7 Core 1 when restarted by a TAMP_BCK4R magic number writing
 */
//#define BOOT_API_CORE1_BRANCH_ADDRESS_TAMP_BCK_REG_IDX		5U

/*******************************************************************************
 * STM32MP1 handler called when a power domain is about to be turned on. The
 * mpidr determines the CPU to be turned on.
 * call by core 0 to activate core 1
 ******************************************************************************/

//#define HARDWARE_NCORES 2

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

	PWR->CR1 |= PWR_CR1_DBP;	// 1: Write access to RTC and backup domain registers enabled.
	(void) PWR->CR1;
	while ((PWR->CR1 & PWR_CR1_DBP) == 0)
		;

	RCC->MP_APB5ENSETR = RCC_MP_APB5ENSETR_RTCAPBEN;
	(void) RCC->MP_APB5ENSETR;
	RCC->MP_APB5LPENSETR = RCC_MP_APB5LPENSETR_RTCAPBLPEN;  // Включить тактирование
	(void) RCC->MP_APB5LPENSETR;

	RCC->MP_AHB5ENSETR = RCC_MP_AHB5ENSETR_BKPSRAMEN;
	(void) RCC->MP_AHB5ENSETR;
	RCC->MP_AHB5LPENSETR = RCC_MP_AHB5LPENSETR_BKPSRAMLPEN;
	(void) RCC->MP_AHB5LPENSETR;

	/* Write entrypoint in backup RAM register */
	TAMP->BKP5R = startfunc;	// Invoke at SVC context
	(void) TAMP->BKP5R;

	/* Write magic number in backup register */
	TAMP->BKP4R = BOOT_API_A7_CORE1_MAGIC_NUMBER;
	(void) TAMP->BKP4R;

//	PWR->CR1 &= ~ PWR_CR1_DBP;	// 0: Write access to RTC and backup domain registers disabled.
//	(void) PWR->CR1;
//	while ((PWR->CR1 & PWR_CR1_DBP) != 0)
//		;

	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.

	/* Generate an IT to core 1 */
	// filter_list (bit 25:24 of GICD_SGIR):
	// 0b00 Forward the interrupt to the CPU interfaces specified by GICD_SGIR.CPUTargetList
	// 0b01 Forward the interrupt to all CPU interfaces except that of the PE that requested the interrupt.
	// 0b10 Forward the interrupt only to the CPU interface of the PE that requested the interrupt.
	GIC_SendSGI(SGI8_IRQn, UINT32_C(1) << core, 0x00);	// CPU1, filer=0 Forward the interrupt to the CPU interfaces specified in the CPUTargetList field
}

#elif CPUSTYLE_XC7Z

// See also:
//	https://stackoverflow.com/questions/60873390/zynq-7000-minimum-asm-code-to-init-cpu1-from-cpu0

//#define HARDWARE_NCORES 2

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

	* (volatile uint32_t *) 0xFFFFFFF0 = startfunc;	// Invoke at SVC context
	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.
	/* Generate an IT to core 1 */
	__SEV();
}

#elif CPUSTYLE_A64

// H3: R_CPUCFG @ 0x01F01C00

/*
 *
 * Read 0x01F01C00+0x1A4 register Get soft_entry_address
 */

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	volatile uint32_t * const rvaddr = ((volatile uint32_t *) (R_CPUCFG_BASE + 0x1A4));	// See Allwinner_H5_Manual_v1.0.pdf, page 85
	const uint32_t CORE_RESET_MASK = UINT32_C(1) << (0 + core);

//	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

	CPUX_CFG->C_RST_CTRL &= ~ CORE_RESET_MASK;	// CORE_RESET (3..0) assert

	* rvaddr = startfunc;	// C0_CPUX_CFG->C_CTRL_REG0 AA64nAA32 игнорироуется
	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.

	// Не влияют
	// Register width state.Determines which execution state the processor boots into after a cold reset.
	//C0_CPUX_CFG->C_CTRL_REG0 &= ~ (UINT32_C(1) << (24 + core));	// AA64nAA32 0: AArch32 1: AArch64
	//C0_CPUX_CFG->C_CTRL_REG0 |=  (UINT32_C(1) << (24 + core));	// AA64nAA32 0: AArch32 1: AArch64

	CPUX_CFG->C_RST_CTRL |= CORE_RESET_MASK;	// CORE_RESET (3..0) de-assert
}

#elif CPUSTYLE_H3
// H3: CPUCFG_BASE @ 0x01F01C00

/*
 *
 * Read 0x01F01C00+0x1A4 register Get soft_entry_address
 */

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	volatile uint32_t * const rvaddr = ((volatile uint32_t *) (CPUCFG_BASE + 0x1A4));	// See Allwinner_H5_Manual_v1.0.pdf, page 85
	const uint32_t CORE_RESET_MASK = UINT32_C(3) << (0);

	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

	CPUCFG->CPU [core].CPU_RST_CTRL_REG &= ~ CORE_RESET_MASK;	// CORE_RESET (3..0) assert

	* rvaddr = startfunc;	// C0_CPUX_CFG->C_CTRL_REG0 AA64nAA32 игнорироуется
	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.

	CPUCFG->CPU [core].CPU_RST_CTRL_REG |= CORE_RESET_MASK;	// CORE_RESET (3..0) de-assert
}

#elif CPUSTYLE_A733

// https://github.com/radxa/bm-bootloader-arm64/blob/942fc18a17e15778baa8715783d90187fc84f984/u-boot/arch/arm/cpu/armv8/psci.S
// https://github.com/yodaos-project/yodaos/blob/d0d7bbc277c0fc1c64e2e0a1c82fe6e63f6eb954/boot/rpi/arch/arm/include/asm/psci.h#L63
// https://github.com/ARM-software/arm-trusted-firmware/blob/master/plat/allwinner/common/sunxi_native_pm.c#L69
// https://github.com/ARM-software/arm-trusted-firmware/blob/master/plat/allwinner/common/sunxi_cpu_ops.c#L88
#define PLATFORM_CLUSTER_COUNT 1
#define PLATFORM_MAX_CPUS_PER_CLUSTER 8
typedef uint64_t  u_register_t;

#define ULL(s) UINT64_C(s)
#define U(s) UINT32_C(s)
//
///*******************************************************************************
// * MPIDR macros
// ******************************************************************************/
//#define MPIDR_MT_MASK		(ULL(1) << 24)
//#define MPIDR_CPU_MASK		MPIDR_AFFLVL_MASK
//#define MPIDR_CLUSTER_MASK	(MPIDR_AFFLVL_MASK << MPIDR_AFFINITY_BITS)
//#define MPIDR_AFFINITY_BITS	U(8)
//#define MPIDR_AFFLVL_MASK	ULL(0xff)
//#define MPIDR_AFF0_SHIFT	U(0)
//#define MPIDR_AFF1_SHIFT	U(8)
//#define MPIDR_AFF2_SHIFT	U(16)
//#define MPIDR_AFF3_SHIFT	U(32)
//#define MPIDR_AFF_SHIFT(_n)	MPIDR_AFF##_n##_SHIFT
//#define MPIDR_AFFINITY_MASK	ULL(0xff00ffffff)
//#define MPIDR_AFFLVL_SHIFT	U(3)
//#define MPIDR_AFFLVL0		ULL(0x0)
//#define MPIDR_AFFLVL1		ULL(0x1)
//#define MPIDR_AFFLVL2		ULL(0x2)
//#define MPIDR_AFFLVL3		ULL(0x3)
//#define MPIDR_AFFLVL(_n)	MPIDR_AFFLVL##_n
#define MPIDR_AFFLVL0_VAL(mpidr) \
		(((mpidr) >> MPIDR_AFF0_SHIFT) & MPIDR_AFFLVL_MASK)
#define MPIDR_AFFLVL1_VAL(mpidr) \
		(((mpidr) >> MPIDR_AFF1_SHIFT) & MPIDR_AFFLVL_MASK)
#define MPIDR_AFFLVL2_VAL(mpidr) \
		(((mpidr) >> MPIDR_AFF2_SHIFT) & MPIDR_AFFLVL_MASK)
#define MPIDR_AFFLVL3_VAL(mpidr) \
		(((mpidr) >> MPIDR_AFF3_SHIFT) & MPIDR_AFFLVL_MASK)

/*
 * An invalid MPID. This value can be used by functions that return an MPID to
 * indicate an error.
 */
#define INVALID_MPID		U(0xFFFFFFFF)

static u_register_t read_mpidr(void)
{
#if __aarch64__
	return __get_MPIDR_EL1();
#else /* defined(__aarch64__) */
	return __get_MPIDR();
#endif /* defined(__aarch64__) */
}

#define STATE_ON			8
#define STATE_OFF			0

#define GIC_WAKEUP_DISABLE		(UINT32_C(1) << 1)
#define POWER_ON			(UINT32_C(1) << 0)
#define HOTPLUG_EN			(UINT32_C(1) << 0)

void sunxi_cpu_off(u_register_t mpidr)
{
	unsigned int cluster = MPIDR_AFFLVL2_VAL(mpidr);
	unsigned int core    = MPIDR_AFFLVL1_VAL(mpidr);

	PRINTF("PSCI: Powering off cluster %d core %d\n", cluster, core);

	R_CPUCFG->HOTPLUG_POWERMODE_REG [core] &= ~ POWER_ON;
	R_CPUCFG->HOTPLUG_CONTROL_REG [core] |= GIC_WAKEUP_DISABLE;
}

void sunxi_cpu_on(u_register_t mpidr)
{
	unsigned int cluster = MPIDR_AFFLVL2_VAL(mpidr);
	unsigned int core    = MPIDR_AFFLVL1_VAL(mpidr);

	//PRINTF("PSCI: Powering on cluster %d core %d\n", cluster, core);
	if (local_wait32mask(& PPU [core + 1].PPU_PWSR, 0xf, STATE_OFF, 100))
		TP();
	R_CPUCFG->HOTPLUG_POWERMODE_REG [core] |= POWER_ON;
	R_CPUCFG->HOTPLUG_CONTROL_REG [core] |= HOTPLUG_EN;

	if (local_wait32mask(& PPU [core + 1].PPU_PWSR, 0xf, STATE_ON, 100))
		TP();
	R_CPUCFG->HOTPLUG_CONTROL_REG [core] &= ~ HOTPLUG_EN;
	R_CPUCFG->HOTPLUG_POWERMODE_REG [core] &= ~ POWER_ON;
	R_CPUCFG->HOTPLUG_CONTROL_REG [core] &= ~ GIC_WAKEUP_DISABLE;
}

void sunxi_cpu_power_off_others(void)
{
	u_register_t self = read_mpidr();
	unsigned int cluster;
	unsigned int core;

	for (cluster = 0; cluster < PLATFORM_CLUSTER_COUNT; ++cluster) {
		for (core = 0; core < PLATFORM_MAX_CPUS_PER_CLUSTER; ++core) {
			const u_register_t mpidr =
				(cluster << MPIDR_AFF2_SHIFT) |
				(core << MPIDR_AFF1_SHIFT) |
				(UINT32_C(1) << 24) |
				(UINT32_C(1) << 31) |
				0;
			if (mpidr != self)
				sunxi_cpu_off(mpidr);
		}
	}
}

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
//#if 1
#ifndef __aarch64__
	// A733 не требует использования 32 bit trampoline
	const uint32_t CORE_RESET_MASK = UINT32_C(1) << 0;	// CPUX_CORE_RESET
	volatile uint32_t * const rvaddr = core < 4 ? & R_CPUCFG->SOFTENTRY0_3 [core] : & R_CPUCFG->SOFTENTRY4_7 [core - 4];
	//ASSERT(startfunc != 0);
	ASSERT(core != 0);
	CLUSTER_CFG->C0_CPU [core].C0_CPUx_CTRL_REG &= ~ CORE_RESET_MASK;	// CORE_RESET 0: assert
	CPU_SUBSYS_CTRL->CLU0 [core].CPU_CTRL_REG &= ~ (UINT32_C(1) << 0); // Register width state AA64NAA32 0: AArch32 1: AArch64

	// writeble registers:
	//	070501C0: FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFF0000 FFFFFFFF FFFFFFFF
	//	070501E0: FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF 00000000 00000000 00000000 00000000
	* rvaddr = startfunc;
	ASSERT(* rvaddr == startfunc);
	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.

	CLUSTER_CFG->C0_CPU [core].C0_CPUx_CTRL_REG |= CORE_RESET_MASK;	// CORE_RESET 1: de-assert
#else
	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.
#endif
}

#elif CPUSTYLE_H616
// AWUSBFEX ID=0x00182300(H616) dflag=0x44 dlength=0x08 scratchpad=0x00027e00
// H616 version
// https://github.com/renesas-rcar/arm-trusted-firmware/blob/b5ad4738d907ce3e98586b453362db767b86f45d/plat/allwinner/sun50i_h616/include/sunxi_mmap.h#L42


void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	// AWUSBFEX ID=0x00182300(H616) dflag=0x44 dlength=0x08 scratchpad=0x00027e00
	// CPUSTYLE_H616
	// https://github.com/apritzel/u-boot/blob/3aaabfe9ff4bbcd11096513b1b28d1fb0a40800f/arch/arm/cpu/armv8/fel_utils.S#L39

	const uint32_t CORE_RESET_MASK = UINT32_C(1) << core;	// CPU0_CORE_RESET
	//volatile uint32_t * const rvaddr = ((volatile uint32_t *) (R_CPUCFG_BASE + 0x1C4 + core * 4));
	//volatile uint32_t * const rvaddr = ((volatile uint32_t *) (SUNXI_RTC_BASE + 0x5c4 + core * 4));

	/* Не влияет: */
//	C0_CPUX_CFG_H616->C0_CTRL_REG0 &= ~ (UINT32_C(1) << (core + 24)); // 20, 24... AA64NAA32 0: AArch32 1: AArch64
//	C0_CPUX_CFG_H616->C0_CTRL_REG0 |= (UINT32_C(1) << (core + 24)); // 20, 24... AA64NAA32 0: AArch32 1: AArch64

	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

	C0_CPUX_CFG_H616->C0_RST_CTRL &= ~ CORE_RESET_MASK;	// CORE_RESET (3..0) 0: assert

	R_CPUCFG->SOFTENTRY [core] = startfunc;
	ASSERT(R_CPUCFG->SOFTENTRY [core] == startfunc);

	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.

	C0_CPUX_CFG_H616->C0_RST_CTRL |= CORE_RESET_MASK;	// 60... CORE_RESET 1: de-assert
}

#elif CPUSTYLE_T507 || CPUSTYLE_A133

// https://github.com/renesas-rcar/arm-trusted-firmware/blob/b5ad4738d907ce3e98586b453362db767b86f45d/plat/allwinner/sun50i_h616/include/sunxi_mmap.h#L42
//#define SUNXI_R_CPUCFG_BASE		((uintptr_t) 0x07000400)

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	const uint32_t C0_CORE_RESET_MASK =
		UINT32_C(1) << 2 | 	// CPU0_ETM_RST
		UINT32_C(1) << 1 | 	// CPU0_DBG_RST
		UINT32_C(1) << 0 |	// CPUX_CORE_RESET.
		0;
	const uint32_t C0_CORE_PWRON_MASK = UINT32_C(1) << 8;	// CPU1_DBGPWRDUP
	//volatile uint32_t * const rvaddr = ((volatile uint32_t *) (R_CPUCFG_BASE + 0x1C4 + core * 4));

	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

	C0_CPUX_CFG->C0_CPUx_CTRL_REG [core] &= ~ C0_CORE_RESET_MASK;	// CORE_RESET (3..0) 0: assert
	C0_CPUX_CFG->C0_CPUx_CTRL_REG [core] |= C0_CORE_PWRON_MASK;

	// see 0xfa50392f
	//R_CPUCFG->HOTPLUGFLAG = 0xFA50392F;
	R_CPUCFG->SOFTENTRY [core] = startfunc;
	ASSERT(R_CPUCFG->SOFTENTRY [core] == startfunc);
	dcache_clean_invalidate_all();	// startup code should be copied in to sysram for example.

	C0_CPUX_CFG->C0_CPUx_CTRL_REG [core] |= C0_CORE_RESET_MASK;	// CORE_RESET 1: de-assert
}

#elif CPUSTYLE_T113

//	3.4.2.4 CPU0 Hotplug Process
//
//	The Hotplug Flag Register is 0x070005C0.
//	The Soft Entry Address Register is 0x070005C4.

//	3.4.2.3 NON_CPU0 Boot Process
//
//	The Soft Entry Address Register of CPU0 is 0x070005C4
//	The Soft Entry Address Register of CPU1 is 0x070005C8

//#define HARDWARE_HOTPLUG_FLAG 0xFA50392F	// CPU Hotplug Flag value

// In Allwinner h133 this i/o block named R_CPUCFG

//#define HARDWARE_NCORES 2

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	const uint32_t CORE_RESET_MASK = UINT32_C(1) << core;	// CPU0_CORE_RESET

	C0_CPUX_CFG->C0_RST_CTRL &= ~ CORE_RESET_MASK;	// CORE_RESET assert
	R_CPUCFG->SOFTENTRY [core] = startfunc;
	dcache_clean_invalidate_all();				// startup code should be copied in to sysram for example.
	C0_CPUX_CFG->C0_RST_CTRL |= CORE_RESET_MASK;	// CORE_RESET de-assert
}

#elif CPUSTYLE_VM14

	//	.equ SPL_MAGIC,         0xdeadbeef
	//	.equ SPL_ADDR,          0x2000fff4
	//
	//
	//	LDR     r0, =SPL_MAGIC
	//	LDR     r3, =SPL_ADDR
	//	ADD     r1, pc, #0x4
	//	STR     r1, [r3]
	//	STR     r0, [r3, #0x4]
	//
	//	@LDR     r3, =PMCTR_BASE
	//	@LDR     r0, =0x1
	//	@STR     r0, [r3, #CORE_PWR_UP]

	//	@LDR     r4, =GATE_CORE_CTR
	//	@LDR     r0, [r4]
	//	@ORR     r0, r0, #0x1 //Enable L0_CLK
	//	@STR     r0, [r4]

	//	@LDR     r4, =GATE_SYS_CTR
	//	@LDR     r0, [r4]
	//	@ORR     r0, r0, #0x1 //Enable SYS_CLK
	//	@STR     r0, [r4]

// Страницы 74..78 документа Manual_1892VM14YA.pdf

void aarch32_mp_cpuN_start(uintptr_t startfunc, unsigned core)
{
	//ASSERT(startfunc != 0);
	ASSERT(core != 0);

    const uint32_t psmask = 0x03u << (core * 8);	/* SCU_PWR mask */

//    volatile uint32_t * const SPL_ADDR = (volatile uint32_t *) 0x2000fff4;
//    volatile uint32_t * const SPL_MAGIC = (volatile uint32_t *) 0x2000fff8;
//    volatile uint32_t * const SPL_ADDRX = (volatile uint32_t *) 0x2000fffC;
//
//    SPL_MAGIC [0] = 0xdeadbeef;// Грузим стартовый адрес для ROM загрузчика
//    SPL_ADDR [0] = startfunc;// Грузим стартовый адрес для ROM загрузчика
//    SPL_ADDRX [0] = startfunc;

    ((volatile uint32_t *) SCU_CONTROL_BASE) [2] |= psmask;	/* reset target CPU */

    PMCTR->ALWAYS_MISC0 = startfunc;	/* необходимо для встроенного ROM */
    //
    SMCTR->BOOT_REMAP = 0x03; //SMCTR_BOOT_REMAP_BOOTROM;//SMCTR_BOOT_REMAP_SPRAM;
    dcache_clean_invalidate_all();    // startup code should be copied in to sysram for example.

    PMCTR->WARM_BOOT_OVRD = 0x01;	/* с этим не реагирует на RESET button */

//    PMCTR->WARM_RST_EN = 1;//0x01;
//
    PMCTR->CPU1_WKP_MASK [0] = ~ 0u;
    PMCTR->CPU1_WKP_MASK [1] = ~ 0u;
    PMCTR->CPU1_WKP_MASK [2] = ~ 0u;
    PMCTR->CPU1_WKP_MASK [3] = ~ 0u;

    ((volatile uint32_t *) SCU_CONTROL_BASE) [2] &= ~ psmask;	/* Release target CPU */
}

#endif /* CPU types */

#if WITHSMPSYSTEM

static LCLSPINLOCK_t cpu1init = IRQLSPINLOCK_INIT;
static LCLSPINLOCK_t cpu1userstart [HARDWARE_NCORES];

// Инициализация второго  и далее ппрцессора - сюда попадаем из crt_CortexA_CPUn.S
__NO_RETURN void Reset_CPUn_Handler(void)
{
	sysinit_fpu_initialize();		// FPU access enable, disable caches
	sysinit_perfmeter_initialize();
	sysinit_hwtimer_initialize();
	sysinit_vbar_initialize();		// interrupt vectors relocate
	stsinit_irql_initialize();	// GIC CPU Interface
	sysinit_smp_initialize();	// Set SMP bit
	sysinit_cache_initialize();	// caches iniitialize
	sysinit_ttbr_initialize();		// Загрузка TTBR, инвалидация кеш памяти и включение MMU
	unsigned core = arm_hardware_cpuid();
	InitializeIrql(IRQL_IPC_ONLY);	// nested interrupts support
	global_enableIRQ();
	cortexa_cpuinfo();
	arm_hardware_populte_second_initialize();
	global_enableIRQ();	//  __ASM volatile ("cpsie i" : : : "memory");
	LCLSPIN_UNLOCK(& cpu1init);
	LCLSPIN_LOCK(& cpu1userstart [core]);		/* ждем пока основной user thread не разрешит выполняться */
	LCLSPIN_UNLOCK(& cpu1userstart [core]);
	GIC_SetPriority_Atomic(SGI15_IRQn, ARM_SYSTEM_PRIORITY);

	InitializeIrql(IRQL_USER);	// nested interrupts support

#if CPUSTYLE_VM14
	{
		unsigned mask = 1u << 24; // GC24 - DBGLED1
		for (;;)
		{
			arm_hardware_pioc_outputs(mask, 1 * mask);
			local_delay_us(200 * 1000);
			arm_hardware_pioc_outputs(mask, 0 * mask);
			local_delay_us(200 * 1000);
		}
	}
#endif /* CPUSTYLE_VM14 */

	for (;;)
	{
		board_dpc_processing();		// обработка отложенного вызова user mode функций для данного ядра
	}
}

void arm_hardware_core_poweron(unsigned core)
{
	const unsigned cluster = 0;
#if defined (PPU)
	const u_register_t mpidr = (cluster << MPIDR_AFF2_SHIFT) |
		(core << MPIDR_AFF1_SHIFT) |
		(UINT32_C(1) << 24) |
		(UINT32_C(1) << 31) |
		0;
	sunxi_cpu_on(mpidr);
#endif
}

// Поддерживается ли на текущем CORE aarch32
int arm_hardware_aarch32implemented(void)
{
#if CPUSTYLE_A733
	return arm_hardware_cpuid() < 6;
#elif (__CORTEX_A != 0)
	return 1;
#else /* CPUSTYLE_A733 */
	return 0;
#endif /* CPUSTYLE_A733 */
}

// Вызывается из main
// Запуск остальных процессоров
void cpump_initialize(void)
{
	unsigned core;

	SystemCoreClock = CPU_FREQ;
	cortexa_cpuinfo();

	lclspin_enable();	// Allwinner H3 - может работать с блокировками только после включения MMU
	IRQLSPINLOCK_INITIALIZE(& cpu1init);
	for (core = 1; core < HARDWARE_NCORES && core < arm_hardware_clustersize(); ++ core)
	{

		IRQLSPINLOCK_INITIALIZE(& cpu1userstart [core]);
		LCLSPIN_LOCK(& cpu1userstart [core]);
		LCLSPIN_LOCK(& cpu1init);

#if defined(__aarch64__)

		static const uint64_t aarch64_stack_size = UINT64_C(16) * 1024 * 1024;	/* crt_CortexA53_CPUn.S */
		extern uint64_t aarch64_stack_top;			/* crt_CortexA53_CPUn.S */
		extern void Reset_CPUx_Handler(void);		/* crt_CortexA53_CPUn.S */
		void * const p = aligned_alloc(DCACHEROWSIZE, aarch64_stack_size);
		//void * const p = malloc(aarch64_stack_size);
		ASSERT(p);
		while (p == NULL)
			;
		aarch64_stack_top = (uint64_t) (uintptr_t) p + aarch64_stack_size;
		//PRINTF("core%u stack: 0x%08X..0x%08X\n", core, (unsigned) ((uintptr_t) p), (unsigned) aarch64_stack_top);
		aarch64_mp_cpuN_start((uintptr_t) Reset_CPUx_Handler, core);
		arm_hardware_core_poweron(core);
#else /* defined(__aarch64__) */
		static const uint64_t aarch32_stack_size = UINT32_C(16) * 1024 * 1024;	/* crt_CortexA_CPUn.S */
		extern uint32_t aarch32_stack_top;			/* crt_CortexA_CPUn.S */
		extern void Reset_CPUx_Handler(void);		/* crt_CortexA_CPUn.S */

		void * const p = aligned_alloc(DCACHEROWSIZE, aarch32_stack_size);
		//void * const p = malloc(aarch32_stack_size);
		ASSERT(p);
		while (p == NULL)
			;
		aarch32_stack_top = (uint32_t) (uintptr_t) p + aarch32_stack_size;
		//PRINTF("core%u stack: 0x%08X..0x%08X\n", core, (unsigned) ((uintptr_t) p), (unsigned) aarch32_stack_top);
		aarch32_mp_cpuN_start((uintptr_t) Reset_CPUx_Handler, core);
		arm_hardware_core_poweron(core);
#endif /* defined(__aarch64__) */

		LCLSPIN_LOCK(& cpu1init);	/* ждем пока запустившийся процессор не освободит этот spinlock */
		LCLSPIN_UNLOCK(& cpu1init);
	}
}

/* остальным ядрам разрешаем выполнять прерывания */
void cpump_runuser(void)
{
	unsigned core;
	for (core = 1; core < HARDWARE_NCORES && core < arm_hardware_clustersize(); ++ core)
	{
		LCLSPIN_UNLOCK(& cpu1userstart [core]);
	}
}

#else /* WITHSMPSYSTEM */

void Reset_CPUn_Handler(void)
{
	ASSERT(0);
	for (;;)
		;
}

// Вызывается из main
void cpump_initialize(void)
{
	SystemCoreClock = CPU_FREQ;
	cortexa_cpuinfo();

}

/* остальным ядрам разрешаем выполнять прерывания */
void cpump_runuser(void)
{

}

#endif /* WITHSMPSYSTEM */

#else

/* остальным ядрам разрешаем выполнять прерывания */
void cpump_runuser(void)
{

}

#endif /*  (__CORTEX_A != 0) */

// секция init больше не нужна
void cpu_initdone(void)
{
#if WITHISBOOTLOADER

#if CPUSTYLE_R7S721

	if ((CPG.STBCR9 & CPG_STBCR9_BIT_MSTP93) == 0)
	{
#if 0
		// Когда загрузочный образ FPGA будт оставаться в SERIAL FLASH, запретить отключение.
		while ((SPIBSC0.CMNSR & (UINT32_C(1) << 0)) == 0)	// TEND bit
			;

		SPIBSC0.CMNCR = (SPIBSC0.CMNCR & ~ ((1 << SPIBSC_CMNCR_BSZ))) |	// BSZ
			(1 << SPIBSC_CMNCR_BSZ_SHIFT) |
			0;
		(void) SPIBSC0.CMNCR;	/* Dummy read */

		// SPI multi-io Read Cache Flush
		SPIBSC0.DRCR |= (UINT32_C(1) << SPIBSC_DRCR_RCF_SHIFT);	// RCF bit
		(void) SPIBSC0.DRCR;		/* Dummy read */

		local_delay_us(50 * 1000);

		SPIBSC0.SMCR = 0;
		(void) SPIBSC0.SMCR;	/* Dummy read */

#endif
		// spi multi-io hang off
		//CPG.STBCR9 |= CPG_STBCR9_BIT_MSTP93;	// Module Stop 93	- 1: Clock supply to channel 0 of the SPI multi I/O bus controller is halted.
		//(void) CPG.STBCR9;			/* Dummy read */
	}

#endif /* CPUSTYLE_R7S721 */

#endif /* WITHISBOOTLOADER */

	hangoffDATAFLASH();	// Отключить процессор от SERIAL FLASH
}

void arm_hardware_reset(void)
{
#if defined (__NVIC_PRIO_BITS)
	NVIC_SystemReset();
#endif /* defined (__NVIC_PRIO_BITS) */
#if CPUSTYLE_STM32MP1
	RCC->MP_GRSTCSETR = RCC_MP_GRSTCSETR_MPSYSRST_Msk;
#endif /* CPUSTYLE_STM32MP1 */
	for (;;)
		;
}

/* разрешение сторожевого таймера в устройстве */
void watchdog_initialize(void)
{
#if WITHWATCHDOG
#if CPUSTYLE_STM32MP1

#elif CPUSTYLE_ALLWINNER && defined (WDT0_CPUX)
	// Allwinner A733
	WDT0_CPUX->WDT_CFG_REG =
		0x16AA * (UINT32_C(1) << 16) |		// t113 specific field
		0x00 * (UINT32_C(1) << 8) | // 0: HOSC_32K, that is, OSC24M/750
		0x01 |	// To whole system
		0;
	WDT0_CPUX->WDT_MODE_REG =
		0x16AA * (UINT32_C(1) << 16) |		// t113 specific field
		0x07 * (UINT32_C(1) << 4) |	// 0111: 256000 cycles (8s)
		0;
	WDT0_CPUX->WDT_MODE_REG =
			WDT0_CPUX->WDT_MODE_REG |
		0x16AA * (UINT32_C(1) << 16) |		// t113 specific field
		(0x01 * (UINT32_C(1) << 0)) | // WDOG_EN
		0;
#elif CPUSTYLE_ALLWINNER && defined (TIMER)
	TIMER->WDOG_CFG_REG =
		0x16AA * (UINT32_C(1) << 16) |		// t113 specific field
		0x00 * (UINT32_C(1) << 8) | // 0: HOSC_32K, that is, OSC24M/750
		0x01 |	// To whole system
		0;
	TIMER->WDOG_MODE_REG =
		0x16AA * (UINT32_C(1) << 16) |		// t113 specific field
		0x07 * (UINT32_C(1) << 4) |	// 0111: 256000 cycles (8s)
		0;
	TIMER->WDOG_MODE_REG =
		TIMER->WDOG_MODE_REG |
		0x16AA * (UINT32_C(1) << 16) |		// t113 specific field
		(0x01 * (UINT32_C(1) << 0)) | // WDOG_EN
		0;
#endif /*  */
#endif /* WITHWATCHDOG */
}

/* перезапуск сторожевого таймера */
void watchdog_ping(void)
{
#if WITHWATCHDOG
#if CPUSTYLE_STM32MP1

#elif CPUSTYLE_ALLWINNER && defined (WDT0_CPUX)
	// Allwinner A733
	WDT0_CPUX->WDT_CTRL_REG =
		0xA57 * (UINT32_C(1) << 1) |
		0x01 * (UINT32_C(1) << 0) |
		0;
#elif CPUSTYLE_ALLWINNER && defined (TIMER)
	TIMER->WDOG_CTRL_REG =
		0xA57 * (UINT32_C(1) << 1) |
		0x01 * (UINT32_C(1) << 0) |
		0;
#endif /* */
#endif /* WITHWATCHDOG */
}

#if ((__CORTEX_A != 0) || CPUSTYLE_ARM9 || CPUSTYLE_RISCV)

/* зависящая от процессора карта распределения memory regions */
unsigned
ttb_mempage_accessbits(const mmulayout_t * layout, const getmmudesc_t * arch, uint8_t * b, uint_fast64_t phyaddr, int ro, int xn)
{
#if ! CPUSTYLE_R7S721020
	// На Renesas RZA1 недостаточно памяти для выделения выровненной на 1 мегабайт некешируесой области.
	// Все сравнения должны быть не точнее 2 MB (или 16 MB для supersections)

	extern uint32_t __RAMNC_BASE;
	extern uint32_t __RAMNC_TOP;
	const uintptr_t __ramnc_base = (uintptr_t) & __RAMNC_BASE;
	const uintptr_t __ramnc_top = (uintptr_t) & __RAMNC_TOP;
	if (phyaddr >= __ramnc_base && phyaddr < __ramnc_top)			// non-cached DRAM
		return arch->mncached(b, phyaddr, ro, 1 || xn);
#endif

#if CPUSTYLE_R7S721020

	// Все сравнения должны быть не точнее 1 MB

	if (phyaddr == 0x00000000)
		return arch->mnoaccess(b, phyaddr);		// NULL pointers access trap

	if (phyaddr >= 0x18000000 && phyaddr < 0x20000000)			// FIXME: QSPI memory mapped should be R/O, but...
		return arch->mcached(b, phyaddr, ro || 0, xn);

	if (phyaddr >= 0x00000000 && phyaddr < 0x00A00000)			// up to 10 MB
		return arch->mcached(b, phyaddr, ro, xn);
	if (phyaddr >= 0x20000000 && phyaddr < 0x20A00000)			// up to 10 MB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_STM32MP1

	// Все сравнения должны быть не точнее 1 MB
	if (phyaddr >= 0x20000000 && phyaddr < 0x30000000)			// SYSRAM
		return arch->mcached(b, phyaddr, ro, xn);
	// 1 GB DDR RAM memory size allowed
	if (phyaddr >= 0xC0000000)							// DDR memory
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);
	return arch->mnoaccess(b, phyaddr);

#elif CPUSTYLE_XC7Z

	// Все сравнения должны быть не точнее 1 MB

	if (phyaddr >= 0x00000000 && phyaddr < 0x00100000)			//  OCM (On Chip Memory), DDR3_SCU
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x00100000 && phyaddr < 0x40000000)			//  DDR3 - 255 MB
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0xE1000000 && phyaddr < 0xE6000000)			//  SMC (Static Memory Controller)
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000 && phyaddr < 0xFC000000)	// PL, peripherials
		return arch->mdevice(b, phyaddr);

	if (phyaddr >= 0xFC000000 && phyaddr < 0xFE000000)			//  Quad-SPI linear address for linear mode
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0xFFF00000)			// OCM (On Chip Memory) is mapped high
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_T113

	// Все сравнения должны быть не точнее 16 MB

#if ! WITHISBOOTLOADER && 1
	if (phyaddr < 0x01000000)
		return arch->mnoaccess(b, phyaddr);
//	if (phyaddr < 0x40000000 && phyaddr >= 0x3F000000)
//		return arch->mnoaccess(b, phyaddr);
#endif /* ! WITHISBOOTLOADER */
	if (phyaddr < 0x00400000)
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000)			//  DDR3 - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);
//	if (phyaddr >= 0x000020000 && phyaddr < 0x000038000)			//  SYSRAM - 64 kB
//		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_F133

	// Все сравнения должны быть не точнее 2 MB

	if (phyaddr < 0x00400000)
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000)			//  DDR3 - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);
//	if (phyaddr >= 0x000020000 && phyaddr < 0x000038000)			//  SYSRAM - 64 kB
//		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_V3S

	// Все сравнения должны быть не точнее 16 MB

	if (phyaddr < 0x00400000)
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000)			//  DDR3 - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);
//	if (phyaddr >= 0x000020000 && phyaddr < 0x000038000)			//  SYSRAM - 64 kB
//		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_H3

	// Все сравнения должны быть не точнее 16 MB

	if (phyaddr < 0x01000000)
		return arch->mcached(b, phyaddr, ro, xn);	// SRAM A1, SRAM A2, SRAM C

	if (phyaddr >= 0xC0000000)
		return arch->mcached(b, phyaddr, ro, xn);	// N-BROM, S-BROM

	if (phyaddr >= 0x40000000)			//  DDR3 - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_A64

	// Все сравнения должны быть не точнее 16 MB

	if (phyaddr < 0x01000000)
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000)			//  DDR3 - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_T507

	// Все сравнения должны быть не точнее 2 (16) MB
#if ! WITHISBOOTLOADER && 1
	if (phyaddr < 0x01000000)			// BROM, SYSRAM A1, SRAM C
		return arch->mnoaccess(b, phyaddr);
	if (phyaddr < 0x40000000 && phyaddr >= 0x3F000000)
		return arch->mnoaccess(b, phyaddr);
#endif /* ! WITHISBOOTLOADER */


	if (phyaddr < 0x01000000)			// BROM, SYSRAM A1, SRAM C
		return arch->mcached(b, phyaddr, ro, xn);
	// 1 GB DDR RAM memory size allowed
	if (phyaddr >= 0x40000000)			//  DRAM - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);


#elif CPUSTYLE_A733

	// Все сравнения должны быть не точнее 2 (16) MB
#if ! WITHISBOOTLOADER && 1
	if (phyaddr < 0x01000000)			// BROM, SYSRAM A1, SRAM C
		return arch->mnoaccess(b, phyaddr);
	if (phyaddr < 0x40000000 && phyaddr >= 0x3F000000)
		return arch->mnoaccess(b, phyaddr);
#endif /* ! WITHISBOOTLOADER */


	if (phyaddr < 0x01800000)			// BROM, SYSRAM A1, SRAM C
		return arch->mcached(b, phyaddr, ro, xn);
	// 1 GB DDR RAM memory size allowed
	if (phyaddr >= 0x40000000)			//  DRAM - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_A133 || CPUSTYLE_R818

	// Все сравнения должны быть не точнее 2 MB

	if (phyaddr < 0x01000000)			// BROM, SYSRAM A1, SRAM C
		return arch->mcached(b, phyaddr, ro, xn);
	// 1 GB DDR RAM memory size allowed
	if (phyaddr >= 0x40000000)			//  DRAM - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_T153

	// Все сравнения должны быть не точнее 16 MB

#if ! WITHISBOOTLOADER && 1
	if (phyaddr < 0x01000000)
		return arch->mnoaccess(b, phyaddr);
//	if (phyaddr < 0x40000000 && phyaddr >= 0x3F000000)
//		return arch->mnoaccess(b, phyaddr);
#endif /* ! WITHISBOOTLOADER */
	if (phyaddr < 0x00400000)
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000)			//  DDR3 - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);
//	if (phyaddr >= 0x000020000 && phyaddr < 0x000038000)			//  SYSRAM - 64 kB
//		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#elif CPUSTYLE_VM14

	// 1892ВМ14Я ELVEES multicore.ru
	// Все сравнения должны быть не точнее 1 MB

	if (phyaddr >= 0x20000000 && phyaddr < 0x20100000)			//  SRAM - 64K
		return arch->mcached(b, phyaddr, ro, xn);

	if (phyaddr >= 0x40000000 && phyaddr < 0xC0000000)			//  DDR - 2 GB
		return arch->mcached(b, phyaddr, ro, xn);

	return arch->mdevice(b, phyaddr);

#else

	// Все сравнения должны быть не точнее 1 MB

	#warning ttb_mempage_accessbits: Unhandled CPUSTYLE_xxxx

	return arch->mdevice(b, phyaddr);

#endif
}
/* зависящая от процессора карта распределения memory regions - GPU Mali */
unsigned
gpu_ttb_mempage_accessbits(const mmulayout_t * layout, const getmmudesc_t * arch, uint8_t * b, uint_fast64_t phyaddr, int ro, int xn)
{
	extern uint32_t __RAMNC_BASE;
	extern uint32_t __RAMNC_TOP;
	const uintptr_t __ramnc_base = (uintptr_t) & __RAMNC_BASE;
	const uintptr_t __ramnc_top = (uintptr_t) & __RAMNC_TOP;
	if (phyaddr >= __ramnc_base && phyaddr < __ramnc_top)			// non-cached DRAM
		return arch->mncached(b, phyaddr, ro, 1 || xn);

#if CPUSTYLE_A64

	// Все сравнения должны быть не точнее 2 (16) MB
	if (phyaddr < 0x40000000)
		return arch->mnoaccess(b, phyaddr);
	return arch->mcached(b, phyaddr, ro, xn);

#elif CPUSTYLE_T507

	// Все сравнения должны быть не точнее 2 (16) MB
	if (phyaddr < 0x40000000)
		return arch->mnoaccess(b, phyaddr);
	return arch->mcached(b, phyaddr, ro, xn);
#else
	return arch->mnoaccess(b, phyaddr);
#endif
}
#endif
