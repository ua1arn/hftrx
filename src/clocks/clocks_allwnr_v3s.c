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

#if CPUSTYLE_V3S

// V3s
uint_fast32_t allwnr_v3s_get_hosc_freq(void)
{
#if WITHCPUXTAL
	return WITHCPUXTAL;	// 24 MHz usually
#elif WITHCPUXOSC
	return WITHCPUXOSC;	// 24 MHz usually
#else
	#warning WITHCPUXOSC or WITHCPUXTAL should be defined
	return 24000000;
#endif
}

// V3s
uint_fast32_t allwnr_v3s_get_losc_freq(void)
{
	const uint_fast32_t reg = RTC->LOSC_CTRL_REG;

	// LOSC_SRC_SEL 0: Internal 32KHz, 1: External 32.768KHz OSC.
	return (reg & 0x01) ? LSEFREQ : allwnr_v3s_get_hosc_freq() / 750;
}

//	The PLL Output = 24MHz*N*K/2.
//	Note: The PLL Output should be fixed to 600MHz, it is not recommended to
//	vary this value arbitrarily.
//	In the Clock Control Module, PLL(2X) output= PLL*2 = 24MHz*N*K.
//	The PLL output clock must be in the range of 200MHz~1.8GHz.
//	Its default is 600MHz.
// V3s
uint_fast64_t allwnr_v3s_get_pll_periph0_x2_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_PERIPH0_CTRL_REG;
	//const uint_fast32_t P = UINT32_C(1) + ((reg >> 16) & 0x0F);	// PLL_24M_POST_DIV
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x1F);	// PLL_FACTOR_N
	const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);	// PLL_FACTOR_K
	//const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x03);	// PLL_FACTOR_M = PLL Factor M (M = Factor + 1) is only valid in plltest debug.

	return (uint_fast64_t) allwnr_v3s_get_hosc_freq() * N  * K;
}

// V3s
uint_fast32_t allwnr_v3s_get_pll_periph0_freq(void)
{
	return allwnr_v3s_get_pll_periph0_x2_freq() / 2;
}

// V3s
uint_fast32_t allwnr_v3s_get_pllcpu_freq(void)
{
	const uint_fast32_t reg = CCU->PLL_CPU_CTRL_REG;
	const uint_fast32_t P = UINT32_C(1) + ((reg >> 16) & 0x03);
	const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0x1F);
	const uint_fast32_t K = UINT32_C(1) + ((reg >> 4) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((reg >> 0) & 0x03);
//	The PLL Output= (24MHz*N*K)/(M*P).
//	The PLL output is for the CPUX Clock.
//	Note: The PLL output clock must be in the range of 200MHz~2.6GHz. Its default is 408MHz.
	return (uint_fast64_t) allwnr_v3s_get_hosc_freq() * N * K / (M * P);
}

// V3s
uint_fast32_t allwnr_v3s_get_cpu_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPU_AXI_CFG_REG;
	//	00: LOSC
	//	01: OSC24M
	//	1X: PLL_CPU
	//	If the clock source is changed, at most to wait for 8 present running clock cycles
	switch ((clkreg >> 16) & 0x03)	/* CPU_CLK_SRC_SEL */
	{
	case 0x00:
	default:
		return allwnr_v3s_get_losc_freq();
	case 0x01:
		return allwnr_v3s_get_hosc_freq();
	case 0x02:
	case 0x03:
		return allwnr_v3s_get_pllcpu_freq();
	}
}

// V3s
uint_fast32_t allwnr_v3s_get_sysapb_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPU_AXI_CFG_REG;
	const uint_fast32_t clkdiv = UINT32_C(1) << ((clkreg >> 8) & 0x03);	// CPU_APB_CLK_DIV
    return allwnr_v3s_get_cpu_freq() / clkdiv;
}

// V3s
uint_fast32_t allwnr_v3s_get_axi_freq(void)
{
	const uint_fast32_t clkreg = CCU->CPU_AXI_CFG_REG;
	const uint_fast32_t AXI_CLK_DIV_RATIO = UINT32_C(1) + ((clkreg >> 0) & 0x03);
	return allwnr_v3s_get_cpu_freq() / AXI_CLK_DIV_RATIO;
}

// V3s
uint_fast32_t allwnr_v3s_get_apb1_freq(void)
{
	const uint_fast32_t clkreg = CCU->AHB1_APB1_CFG_REG;
	const uint_fast32_t APB1_CLK_RATIO = ((clkreg >> 8) & 0x03) ? (UINT32_C(1) << ((clkreg >> 8) & 0x03)) : 2;
	const uint_fast32_t AHB1_PRE_DIV = UINT32_C(1) << ((clkreg >> 6) & 0x03);
	const uint_fast32_t AHB1_CLK_DIV_RATIO = UINT32_C(1) << ((clkreg >> 4) & 0x03);

	return allwnr_v3s_get_ahb1_freq() / APB1_CLK_RATIO;
}

// V3s
uint_fast32_t allwnr_v3s_get_ahb2_freq(void)
{
	const uint_fast32_t clkreg = CCU->AHB2_CFG_REG;
	//	00: AHB1 Clock
	//	01: PLL_PERIPH0 / 2
	//	1X: / EMAC ,USB OTG_EHCI/OHCI0 and USBOTG_Device0 default clock source is AHB2 Clock
	switch ((clkreg >> 0) & 0x03)	/* AHB2_CLK_CFG */
	{
	default:
	case 0x00:
		return allwnr_v3s_get_ahb1_freq();
	case 0x01:
		return allwnr_v3s_get_pll_periph0_freq() / 2;
	case 0x02:
	case 0x03:
		return allwnr_v3s_get_ahb2_freq();
	}
}

// V3s
uint_fast32_t allwnr_v3s_get_ahb1_freq(void)
{
	const uint_fast32_t clkreg = CCU->AHB1_APB1_CFG_REG;
	const uint_fast32_t APB1_CLK_RATIO = ((clkreg >> 8) & 0x03) ? (UINT32_C(1) << ((clkreg >> 8) & 0x03)) : 2;
	const uint_fast32_t AHB1_PRE_DIV = UINT32_C(1) << ((clkreg >> 6) & 0x03);
	const uint_fast32_t AHB1_CLK_DIV_RATIO = UINT32_C(1) << ((clkreg >> 4) & 0x03);
	//	00: LOSC
	//	01: OSC24M
	//	10: AXI
	//	11: PLL_PERIPH0/ AHB1_PRE_DIV
	switch ((clkreg >> 12) & 0x03)	/* AHB1_CLK_SRC_SEL */
	{
	default:
	case 0x00:
		return allwnr_v3s_get_losc_freq();
	case 0x01:
		return allwnr_v3s_get_hosc_freq();
	case 0x02:
		return allwnr_v3s_get_axi_freq();
	case 0x03:
		return allwnr_v3s_get_pll_periph0_freq() / AHB1_PRE_DIV;
	}
}

// V3s
uint_fast32_t allwnr_v3s_get_apb2_freq(void)
{
	const uint_fast32_t clkreg = CCU->APB2_CFG_REG;
	const uint_fast32_t N = UINT32_C(1) << ((clkreg >> 16) & 0x03);
	const uint_fast32_t M = UINT32_C(1) + ((clkreg >> 0) & 0x1F);
	//	APB2 Clock Source Select
	//	00: LOSC
	//	01: OSC24M
	//	1X: PLL_PERIPH0
	// This clock is used for some special module apbclk(UART、TWI). Because
	// these modules need special clock rate even if the apb1clk changed
	switch ((clkreg >> 24) & 0x03)	/* APB2_CLK_SRC_SEL */
	{
	default:
	case 0x00:
		// 00: LOSC
		return allwnr_v3s_get_losc_freq() / (M * N);
	case 0x01:
		// 01: OSC24M
		return allwnr_v3s_get_hosc_freq() / (M * N);
	case 0x02:
	case 0x03:
		// 1X: PLL_PERIPH0
		return allwnr_v3s_get_pll_periph0_freq() / (M * N);
	}
}

// V3s
//uint_fast32_t allwnr_v3s_get_apb1_freq(void)
//{
//    return REFINFREQ;	// 24 MHz usually
//}

// V3s
// apbclk
uint_fast32_t allwnr_v3s_get_uart_freq(void)
{
    return allwnr_v3s_get_apb2_freq();
}

// V3s
// apbclk
uint_fast32_t allwnr_v3s_get_twi_freq(void)
{
    return allwnr_v3s_get_apb2_freq();
}

/////////////////////

// V3s
static void clock_set_pll_cpu(uint32_t clk)
{
	int p = 0;
	int k = 1;
	int m = 1;
	uint32_t val;

	if(clk > 1152000000)
	{
		k = 2;
	}
	else if(clk > 768000000)
	{
		k = 3;
		m = 2;
	}

	/* Switch to 24MHz clock while changing cpu pll */
	val = (2 << 0) | (1 << 8) | (1 << 16);
	CCU->CPU_AXI_CFG_REG = val;

	CCU->PLL_CPU_CTRL_REG = 0;
	/* cpu pll rate = ((24000000 * n * k) >> p) / m */
	val = (0x1 << 31);
	val |= ((p & 0x3) << 16);
	val |= ((((clk / (allwnr_v3s_get_hosc_freq() * k / m)) - 1) & 0x1f) << 8);
	val |= (((k - 1) & 0x3) << 4);
	val |= (((m - 1) & 0x3) << 0);
	CCU->PLL_CPU_CTRL_REG = val;
	//sdelay(200);
	while((CCU->PLL_CPU_CTRL_REG & (1 << 28)) == 0)
		;

	/* Switch clock source */
	val = (2 << 0) | (1 << 8) | (2 << 16);
	CCU->CPU_AXI_CFG_REG = val;
}

///
// V3s
void sysinit_boot_disconnect(void)
{


}

// V3s
void allwnr_v3s_pll_initialize(void)
{
	{
		const uint_fast32_t f = allwnr_v3s_get_hosc_freq();	// 24000000
		__set_CNTFRQ(f);
		TIMESTAMP_CTRL->CNT_FREQID_REG = f;
	}
	clock_set_pll_cpu(50 * allwnr_v3s_get_hosc_freq());

	/* pll video - 396MHZ */
	CCU->PLL_VIDEO_CTRL_REG = 0x91004107;
	while((CCU->PLL_VIDEO_CTRL_REG & (1 << 28)) == 0)
		;

	/* pll periph0 - 600MHZ */
	CCU->PLL_PERIPH0_CTRL_REG = 0x90041811;
	while((CCU->PLL_PERIPH0_CTRL_REG & (1 << 28)) == 0)
		;

#if 0
	CCU->APB2_CFG_REG =
		0x01 * (UINT32_C(1) << 24) |	// 24
		0x00 * (UINT32_C(1) << 16) |	// N 0..3
		0x00 * (UINT32_C(1) << 0) |	// M 0..31
		0;
#else
	CCU->APB2_CFG_REG =
		0x02 * (UINT32_C(1) << 24) |	// periph0
		0x01 * (UINT32_C(1) << 16) |	// N 0..3
		0x04 * (UINT32_C(1) << 0) |	// M 0..31
		0;
#endif
	(void) CCU->APB2_CFG_REG;
	local_delay_us(10);

	/* ahb1 = pll periph0 / 3, apb1 = ahb1 / 2 */
	CCU->AHB1_APB1_CFG_REG = 0x00003180;
	(void) CCU->AHB1_APB1_CFG_REG;
	local_delay_us(10);

	/* mbus  = pll periph0 / 4 */
	CCU->MBUS_CLK_REG = 0x81000003;
	(void) CCU->MBUS_CLK_REG;
	local_delay_us(10);
}


// на каждом CORE
void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_v3s_get_hosc_freq();	// 24000000
	__set_CNTFRQ(f);
	//TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

// Allwinner V3s Один счётчик на весь чип
void sysinit_timestamp_initialize(void)
{

}

// Allwinner V3s PLL initialize
void
sysinit_pll_initialize(int forced)
{

	{
		// Disable SD hosts

		CCU->SMHC0_CLK_REG = 0;
		CCU->SMHC1_CLK_REG = 0;
		CCU->SMHC2_CLK_REG = 0;

		CCU->SMHC_BGR_REG = 0x0000FFFF;
		(void) CCU->SMHC_BGR_REG;
		CCU->SMHC_BGR_REG = 000000000;
		(void) CCU->SMHC_BGR_REG;
	}
	/* Off bootloader USB */
	{
//		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 16);	// USBOHCI0_RST
//		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 20);	// USBEHCI0_RST
//		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG0_RST
//
//		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 31);	// USB0_CLKEN - Gating Special Clock For OHCI0
//		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RSTN
	}
	allwnr_v3s_pll_initialize();
}

#endif /* CPUSTYLE_V3S */
#if CPUSTYLE_V3S && defined (TIMER)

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

#endif /* CPUSTYLE_V3S && defined (TIMER) */
