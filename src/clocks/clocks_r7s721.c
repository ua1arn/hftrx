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

#if CPUSTYLE_R7S721

static uint_fast32_t
calcdivround_p0clock(
	uint_fast32_t freq
	)
{
	return calcdivround2(P0CLOCK_FREQ, freq);
}

uint_fast32_t
calcdivround_p1clock(
	uint_fast32_t freq
	)
{
	return calcdivround2(P1CLOCK_FREQ, freq);
}

static void r7s721_pll_initialize(void)
{
	L2CREG15_POWER_CTRL = 0x00000001;
	(void) L2CREG15_POWER_CTRL;

	CPG.FRQCR =
		CPG_FRQCR_CKOEN |
		0x35 |
		0;
	(void) CPG.FRQCR;

#if ((TARGET_RZA1 == TARGET_RZA1H) || (TARGET_RZA1 == TARGET_RZA1M))
	CPG.FRQCR2 = 0x0001u;
#endif
}

void sysinit_boot_disconnect(void)
{
}

void sysinit_hwtimer_initialize(void)
{
}

void sysinit_timestamp_initialize(void)
{
}

void sysinit_pll_initialize(int forced)
{
	(void) forced;
#if WITHISBOOTLOADER
	r7s721_pll_initialize();
	CPG.SYSCR3 |= (CPG_SYSCR3_RRAMWE3 | CPG_SYSCR3_RRAMWE2 | CPG_SYSCR3_RRAMWE1 | CPG_SYSCR3_RRAMWE0);
	(void) CPG.SYSCR3;
#endif /* WITHISBOOTLOADER */
}

void OSTMI0TINT_IRQHandler(void)
{
	spool_systimerbundle();
}

void OSTMI1TINT_IRQHandler(void)
{
	spool_elkeybundle();
}

void 	(uint_fast32_t ticksfreq)
{
	CPG.STBCR5 &= ~ CPG_STBCR5_MSTP51;
	(void) CPG.STBCR5;

	OSTM0.OSTMnTT = 0x01u;
	OSTM0.OSTMnCTL = (OSTM0.OSTMnCTL & ~ 0x03) |
		0 * (UINT32_C(1) << 1) |
		1 * (UINT32_C(1) << 0) |
		0;
	OSTM0.OSTMnCMP = calcdivround_p0clock(ticksfreq) - 1;
	arm_hardware_set_handler_system(OSTMI0TINT_IRQn, OSTMI0TINT_IRQHandler);
	OSTM0.OSTMnTS = 0x01u;
}

#if WITHELKEY
void hardware_elkey_timer_initialize(void)
{
	CPG.STBCR5 &= ~ CPG_STBCR5_MSTP50;
	(void) CPG.STBCR5;

	OSTM1.OSTMnTT = 0x01u;
	arm_hardware_set_handler_overrealtime(OSTMI1TINT_IRQn, OSTMI1TINT_IRQHandler);
	OSTM1.OSTMnTS = 0x01u;
}

void hardware_elkey_set_speed(uint_fast32_t ticksfreq)
{
	OSTM1.OSTMnCMP = calcdivround_p0clock(ticksfreq) - 1;
	OSTM1.OSTMnCTL = (OSTM1.OSTMnCTL & ~ 0x03) |
		0 * (UINT32_C(1) << 1) |
		1 * (UINT32_C(1) << 0) |
		0;
}
#endif /* WITHELKEY */

#if WITHDCDCFREQCTL
void hardware_dcdcfreq_tioc0a_mtu0_initialize(void)
{
	CPG.STBCR3 &= ~ CPG_STBCR3_MSTP33;
	(void) CPG.STBCR3;

	MTU2.TRWER = 1u;
	MTU2.TMDR_0 =
		(1 << MTU2_TMDR_0_BFA_SHIFT) |
		(0x00 << MTU2_TMDR_0_MD_SHIFT) |
		0;
	MTU2.TCR_0 =
		(0x01 << MTU2_TCR_0_CCLR_SHIFT) |
		0;
	MTU2.TIORH_0 = (MTU2.TIORH_0 & ~ (MTU2_TIORH_0_IOA)) |
		(0x07 << MTU2_TIORH_0_IOA_SHIFT) |
		0;
	MTU2.TGRC_0 = calcdivround_p0clock(1200000uL * 2) - 1;
	MTU2.TSTR |= MTU2_TSTR_CST0;
}

void hardware_dcdcfreq_tioc0a_mtu0_setdiv(uint_fast32_t v)
{
	MTU2.TGRC_0 = v - 1;
}
#endif /* WITHDCDCFREQCTL */

#endif /* CPUSTYLE_R7S721 */
