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

#if CPUSTYLE_VM14

#define DEFAULT_XTI_CLOCK (24)
#define MIN_CPU_FREQ_MHZ DEFAULT_XTI_CLOCK
#define MAX_CPU_FREQ_MHZ (912)
#define MIN_DSP_FREQ_MHZ DEFAULT_XTI_CLOCK
#define MAX_DSP_FREQ_MHZ (720)
#define SYSFREQ 96

#define DSPENC_EN (1 << 3)
#define DSPEXT_EN (1 << 2)
#define DSP1_EN (1 << 1)
#define DSP0_EN (1 << 0)
#define PLL_LOCK_BIT (1 << 31)

static unsigned int getCurrentCPUFreq(void)
{
	int sel = (CMCTR->SEL_APLL & 0xFF);
	if (sel > 0x3D)
		sel = 0x3D;
	return (sel + 1) * DEFAULT_XTI_CLOCK;
}

static unsigned int getCurrentDSPFreq(void)
{
	int sel = (CMCTR->SEL_DPLL & 0xFF);
	if (sel > 0x3D)
		sel = 0x3D;
	return (sel + 1) * DEFAULT_XTI_CLOCK;
}

static void setCPUPLLFreq(unsigned int MHz)
{
	CMCTR->SEL_APLL = 0;
	(void) CMCTR->SEL_APLL;
	int sel = (MHz / DEFAULT_XTI_CLOCK) - 1;
	if (sel < 0)
		sel = 0;
	CMCTR->SEL_APLL = sel;
	(void) CMCTR->SEL_APLL;
	while (!(CMCTR->SEL_APLL & PLL_LOCK_BIT))
		;
}

static void setDSPPLLFreq(unsigned int MHz)
{
	int sel = (MHz / DEFAULT_XTI_CLOCK) - 1;
	if (sel < 0)
		sel = 0;
	CMCTR->SEL_DPLL = sel;
	while (!(CMCTR->SEL_DPLL & PLL_LOCK_BIT))
		;
}

static int setSystemFreq(unsigned int MHz)
{
	int sel = (MHz / DEFAULT_XTI_CLOCK) - 1;
	if (sel < 0)
		sel = 0;

	if (sel > 5)
	{
		CMCTR->DIV_SYS1_CTR = 1;
	}

	if ((CMCTR->SEL_SPLL & 0xFF) != sel)
	{
		CMCTR->SEL_SPLL = sel;
		while (!(CMCTR->SEL_SPLL & PLL_LOCK_BIT))
			;
	}

	if (sel <= 5)
	{
		CMCTR->DIV_SYS1_CTR = 0;
	}

	return 0;
}

static int setCPUFreq(unsigned int MHz)
{
	if (MHz < MIN_CPU_FREQ_MHZ || MHz > MAX_CPU_FREQ_MHZ)
	{
		return 1;
	}
	(void) getCurrentCPUFreq();
	setCPUPLLFreq(DEFAULT_XTI_CLOCK);
	setCPUPLLFreq(MHz);
	return 0;
}

static int setDSPFreq(unsigned int MHz)
{
	if (MHz < MIN_DSP_FREQ_MHZ || MHz > MAX_DSP_FREQ_MHZ)
	{
		return 1;
	}
	CMCTR->GATE_DSP_CTR |= DSP0_EN | DSP1_EN | DSPEXT_EN | DSPENC_EN;
	(void) getCurrentDSPFreq();
	setDSPPLLFreq(DEFAULT_XTI_CLOCK);
	setDSPPLLFreq(MHz);
	return 0;
}

uint_fast32_t elveesvm14_get_arm_freq(void)
{
	return getCurrentCPUFreq() * 1000 * 1000;
}

static uint32_t elveesvm14_get_xtal_freq(void)
{
	return WITHCPUXTAL;
}

uint_fast32_t elveesvm14_get_usart_freq(void)
{
	(void) elveesvm14_get_xtal_freq();
	(void) setDSPFreq;
	return SYSFREQ * 1000 * 1000;
}

void vm14_pll_initialize(void)
{
	CMCTR->DIV_MPU_CTR = 0x01;
	CMCTR->DIV_ATB_CTR = 0x03;
	CMCTR->DIV_APB_CTR = 0x01;
	CMCTR->DIV_MPU_CTR = 0x01;
	CMCTR->GATE_MPU_CTR |= 0x01;
	setSystemFreq(SYSFREQ);
	setCPUFreq(768);
}

void sysinit_boot_disconnect(void)
{
}

void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_t113_get_hosc_freq();
	__set_CNTFRQ(f);
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

void sysinit_timestamp_initialize(void)
{
	const uint_fast32_t f = allwnr_t113_get_hosc_freq();
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

void sysinit_pll_initialize(int forced)
{
	(void) forced;
	PMCTR->CORE_PWR_UP = 1;
	CMCTR->GATE_CORE_CTR |= (UINT32_C(1) << 0);
	CMCTR->GATE_SYS_CTR |= (UINT32_C(1) << 0);
	vm14_pll_initialize();
}

void PTIM_Handler(void)
{
	PTIM_ClearEventFlag();
	spool_systimerbundle();
}

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	PTIM_SetControl(0);
	PTIM_SetCurrentValue(0);
	PTIM_SetLoadValue(calcdivround2(CPU_FREQ, ticksfreq * 2));
	PTIM_SetControl(0x06U);
	arm_hardware_set_handler_system(SecurePhysicalTimer_IRQn, PTIM_Handler);
	PTIM_SetControl(PTIM_GetControl() | 0x01);
}

#endif /* CPUSTYLE_VM14 */
