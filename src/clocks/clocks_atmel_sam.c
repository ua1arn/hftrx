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

#if CPUSTYLE_AT91SAM7S || CPUSTYLE_AT91SAM9XE || CPUSTYLE_ATSAM3S || CPUSTYLE_ATSAM4S

#if CPUSTYLE_AT91SAM7S || CPUSTYLE_AT91SAM9XE
static void sam7s_pll_init_clock_xtal(unsigned osc_mul, unsigned osc_div)
{
	AT91C_BASE_MC->MC_FMR = AT91C_MC_FWS_2FWS;
	AT91C_BASE_PMC->PMC_MOR = ((AT91C_CKGR_OSCOUNT & (0x40 << 8)) | AT91C_CKGR_MOSCEN);
	while (!(AT91C_BASE_PMC->PMC_SR & AT91C_PMC_MOSCS))
		;
	AT91C_BASE_PMC->PMC_PLLR =
		AT91C_CKGR_USBDIV_1 |
		AT91C_CKGR_OUT_0 |
		(AT91C_CKGR_PLLCOUNT & (16 << 8)) |
		(AT91C_CKGR_MUL & ((osc_mul - 1) << 16)) |
		(AT91C_CKGR_DIV & osc_div);
	while (!(AT91C_BASE_PMC->PMC_SR & AT91C_PMC_LOCK))
		;
	while (!(AT91C_BASE_PMC->PMC_SR & AT91C_PMC_MCKRDY))
		;
	AT91C_BASE_PMC->PMC_MCKR = AT91C_PMC_PRES_CLK_2;
	while (!(AT91C_BASE_PMC->PMC_SR & AT91C_PMC_MCKRDY))
		;
	AT91C_BASE_PMC->PMC_MCKR = (AT91C_PMC_PRES_CLK_2 | AT91C_PMC_CSS_PLL_CLK);
	while (!(AT91C_BASE_PMC->PMC_SR & AT91C_PMC_MCKRDY))
		;
	AT91C_BASE_MC->MC_FMR = AT91C_MC_FWS_1FWS;
}
#endif /* CPUSTYLE_AT91SAM7S || CPUSTYLE_AT91SAM9XE */

#if CPUSTYLE_ATSAM3S
static void program_mckr_css(unsigned long cssvalue)
{
	PMC->PMC_MCKR = (PMC->PMC_MCKR & ~ PMC_MCKR_CSS_Msk) | (cssvalue & PMC_MCKR_CSS_Msk);
	while ((PMC->PMC_SR & PMC_SR_MCKRDY) == 0)
		;
}

static void program_mckr_pres(unsigned long presvalue)
{
	PMC->PMC_MCKR = (PMC->PMC_MCKR & ~ PMC_MCKR_PRES_Msk) | (presvalue & PMC_MCKR_PRES_Msk);
	while ((PMC->PMC_SR & PMC_SR_MCKRDY) == 0)
		;
}

static void program_use_xtal(int useXtalFlag)
{
	const uint_fast32_t mor = PMC->CKGR_MOR & ~ CKGR_MOR_KEY_Msk;
	if (((mor & CKGR_MOR_MOSCSEL) != 0) == (useXtalFlag != 0))
		return;
	if (useXtalFlag != 0)
		PMC->CKGR_MOR = CKGR_MOR_KEY(0x37) | (mor | CKGR_MOR_MOSCSEL);
	else
		PMC->CKGR_MOR = CKGR_MOR_KEY(0x37) | (mor & ~ CKGR_MOR_MOSCSEL);
	while ((PMC->PMC_SR & PMC_SR_MOSCSELS) == 0)
		;
}

static void RAMFUNC_NONILINE lowlevel_sam3s_setws(unsigned fws)
{
	EFC->EEFC_FMR = EEFC_FMR_FWS(fws);
}
#endif /* CPUSTYLE_ATSAM3S */

#if CPUSTYLE_ATSAM4S
static void RAMFUNC_NONILINE lowlevel_sam4s_setws(unsigned fws)
{
	EFC0->EEFC_FMR = EEFC_FMR_FWS(fws);
}
#endif /* CPUSTYLE_ATSAM4S */

#endif /* CPUSTYLE_AT91SAM7S || CPUSTYLE_AT91SAM9XE || CPUSTYLE_ATSAM3S || CPUSTYLE_ATSAM4S */
