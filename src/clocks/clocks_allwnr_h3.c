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

#if CPUSTYLE_H3

// H3

// H3
uint_fast32_t allwnr_h3_get_losc_freq(void)
{
	return 32000;
}

// H3
uint_fast32_t allwnr_h3_get_hosc_freq(void)
{
	return WITHCPUXTAL;
}

// H3
uint_fast32_t allwnr_h3_get_pll_cpux_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_CPUX_CTRL_REG;
	const uint_fast32_t P = UINT32_C(1) << ((reg >> 16) & 0x03);
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x1F);
	const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x03);
	//	The PLL Output= (24MHz*N*K)/(M*P).
	//	The PLL output is for the CPUX Clock.
	//	Note: The PLL output clock must be in the range of 200MHz~2.6GHz.
	//	Its default is 408MHz.
	//  (24MHz*N*K)/(M*P)
	return (uint_fast64_t) allwnr_h3_get_hosc_freq() * N * K / (M * P);
}

// H3
uint_fast32_t allwnr_h3_get_pll_video_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_VIDEO_CTRL_REG;
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x7F);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x0F);
	//	In the integer mode,the PLL Output = (24MHz*N)/M.
	//	In the fractional mode, the PLL Output is select by bit 25.
	//	Note: In the Clock Control Module, PLL(1X) Output=PLL while PLL(2X) Output=PLL * 2.
	//	The PLL output clock must be in the range of 30MHz~600MHz.
	//	Its default is 297MHz.
	return (uint_fast64_t) allwnr_h3_get_hosc_freq() * N / M;
}

// H3
uint_fast32_t allwnr_h3_get_cpux_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPUX_AXI_CFG_REG;
	const uint_fast32_t CPU_APB_CLK_DIV = UINT32_C(1) << ((clkreg >> 8) & 0x03);
	const uint_fast32_t AXI_CLK_DIV_RATIO = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	//	CPUX Clock Source Select.
	//	CPUX Clock = Clock Source
	//	00: LOSC
	//	01: OSC24M
	//	1X: PLL_CPUX
	switch ((clkreg >> 16) & 0x03)
	{
	default:
	case 0x00:	// 00: LOSC
		return allwnr_h3_get_losc_freq();
	case 0x01:	// 01: OSC24M
		return allwnr_h3_get_hosc_freq();
	case 0x02:	// 1X: PLL_CPUX
		return allwnr_h3_get_pll_cpux_freq();
	}
}

// H3
uint_fast32_t allwnr_h3_get_uart_freq(void)
{
	return WITHCPUXTAL;
}

uint_fast32_t allwnr_h3_get_tcon0_freq(void)
{
	const uint_fast32_t clkreg = CCU->TCON0_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x07)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		// 000: PLL_VIDEO
		return allwnr_h3_get_pll_video_freq() / M;
	}
}

uint_fast32_t allwnr_h3_get_hdmi_freq(void)
{
	const uint_fast32_t clkreg = CCU->HDMI_CLK_REG;
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x0F);
	switch ((clkreg >> 24) & 0x07)	/* CLK_SRC_SEL */
	{
	default:
	case 0x00:
		// 000: PLL_VIDEO
		return allwnr_h3_get_pll_video_freq() / M;
	}
}

uint_fast32_t allwnr_h3_get_hdmi_slow_freq(void)
{
	return allwnr_h3_get_hosc_freq();
}

// Allwinner H3
void sysinit_boot_disconnect(void)
{


}

// на каждом CORE
void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_h3_get_hosc_freq();	// 24000000
#if defined(__aarch64__)
	__set_CNTFRQ_EL0(f);
#else
	__set_CNTFRQ(f);
#endif
	//CNT64->CNT64_FREQID_REG = f;
}

// Allwinner H3 Один счётчик на весь чип
void sysinit_timestamp_initialize(void)
{

}

// Allwinner H3
void sysinit_pll_initialize(int forced)
{
}

#endif /* CPUSTYLE_H3 */

#if CPUSTYLE_H3 && defined (TIMER)

void TIMER0_IRQHandler(void)
{
	enum { IX = 0 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_elkeybundle();
	}
}

void TIMER1_IRQHandler(void)
{
	enum { IX = 1 };
	const uint_fast32_t st = TIMER->TMR_IRQ_STA_REG & (UINT32_C(1) << IX);
	TIMER->TMR_IRQ_STA_REG = st;
	if (st)
	{
		spool_systimerbundle();
	}
}

void hardware_timer_initialize(uint_fast32_t ticksfreq)
{
	const unsigned ix = 1;
	TIMER->TMR [ix].CTRL_REG = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	TIMER->TMR [ix].INTV_VALUE_REG = value;
	TIMER->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |
		(UINT32_C(1) << 0) |
		0;

	while ((TIMER->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	TIMER->TMR [ix].CTRL_REG |= (UINT32_C(1) << 1);

	TIMER->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));

	arm_hardware_set_handler_system(TIMER1_IRQn, TIMER1_IRQHandler);
}

#if WITHELKEY
void hardware_elkey_timer_initialize(void)
{
	const unsigned ix = 0;
	TIMER->TMR[ix].CTRL_REG = 0;
	TIMER->TMR_IRQ_EN_REG |= (UINT32_C(1) << (0 + ix));
	arm_hardware_set_handler_overrealtime(TIMER0_IRQn, TIMER0_IRQHandler);
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	const unsigned ix = 0;
	unsigned value;
	const uint_fast8_t prei = calcdivider(calcdivround2(HARDWARE_HOSC_FREQ, ticksfreq), ALLWNR_TIMER_WIDTH, ALLWNR_TIMER_TAPS, & value, 0);

	TIMER->TMR [ix].INTV_VALUE_REG = value;
	TIMER->TMR [ix].CTRL_REG =
		0 * (UINT32_C(1) << 7) |
		prei * (UINT32_C(1) << 4) |
		0x01 * (UINT32_C(1) << 2) |
		(UINT32_C(1) << 0) |
		0;

	while ((TIMER->TMR [ix].CTRL_REG & (UINT32_C(1) << 1)) != 0)
		;
	TIMER->TMR [ix].CTRL_REG |= UINT32_C(1) << 1;
}
#endif /* WITHELKEY */

#endif /* CPUSTYLE_H3 && defined (TIMER) */
