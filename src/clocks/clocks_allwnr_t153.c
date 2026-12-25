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

#if CPUSTYLE_T153
uint_fast32_t allwnr_t153_get_arm_freq(void)
{
	return 24000000;
}
uint_fast32_t allwnr_t153_get_uart_freq(void)
{
	return 24000000;
}
uint_fast32_t allwnr_t153_get_twi_freq(void)
{
	return 24000000;
}

void sysinit_boot_disconnect(void)
{
//	{
//		CCU->SMHC0_CLK_REG = 0;
//		CCU->SMHC1_CLK_REG = 0;
//		CCU->SMHC2_CLK_REG = 0;
//
//		CCU->SMHC_BGR_REG = 0x0000FFFF;
//		(void) CCU->SMHC_BGR_REG;
//		CCU->SMHC_BGR_REG = 000000000;
//		(void) CCU->SMHC_BGR_REG;
//	}
//	if (1)
//	{
//		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 16);
//		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 20);
//		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);
//
//		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 31);
//		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);
//	}
}

void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = 24000000;
#if __CORTEX_A
	__set_CNTFRQ(f);
#endif
}

void sysinit_timestamp_initialize(void)
{
	const uint_fast32_t f = 24000000;
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

void sysinit_pll_initialize(int forced)
{
}

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
}

#endif /* CPUSTYLE_T153 */

