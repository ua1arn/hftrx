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

#if (CPUSTYLE_A133)


static void set_a133_axi_sel(unsigned sel, unsigned APBdiv, unsigned AXIdiv)
{
//	const unsigned APBdiv = 4;
//	const unsigned AXIdiv = 2;//3;	// default - 2 = PSI to MEMORY interface
	// switch CPU clock to sel
	//	CPUX Clock = Clock Source
	//	CPUX_AXI Clock = Clock Source/M
	//	CPUX_APB Clock = Clock Source/N
	CCU->C0_CPUX_AXI_CFG_REG = (CCU->C0_CPUX_AXI_CFG_REG & ~ (UINT32_C(0x07) << 24) & ~ (UINT32_C(0x03) << 8) & ~ (UINT32_C(0x03) << 0)) |
		sel * (UINT32_C(1) << 24) |	// OSC24 or PLL_CPUX
		(APBdiv - 1) * (UINT32_C(1) << 8) |		// CPUX_APB_FACTOR_N = APB divider
		(AXIdiv - 1) * (UINT32_C(1) << 0) |		// FACTOR_M - AXI divider
		0;
}

uint_fast32_t allwnr_a133_get_hosc_freq(void)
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

uint_fast32_t allwnr_a133_get_cpux_freq(void)
{
	return 488000000;
}


uint_fast32_t allwnr_a133_get_uart_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

uint_fast32_t allwnr_a133_get_spi_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

uint_fast32_t allwnr_a133_get_twi_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

uint_fast32_t allwnr_a133_get_s_twi_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

uint_fast32_t allwnr_a133_get_spi0_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

uint_fast32_t allwnr_a133_get_spi1_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

uint_fast32_t allwnr_a133_get_spi2_freq(void)
{
	return allwnr_a133_get_hosc_freq();
}

void sysinit_boot_disconnect(void)
{
}

// на каждом CORE
void sysinit_hwtimer_initialize(void)
{
	const uint_fast32_t f = allwnr_a133_get_hosc_freq();	// 24000000
#if defined(__aarch64__)
	__set_CNTFRQ_EL0(f);
#else
	__set_CNTFRQ(f);
#endif
}

// Allwinner A133 Один счётчик на весь чип
void sysinit_timestamp_initialize(void)
{
	const uint_fast32_t f = allwnr_a133_get_hosc_freq();	// 24000000
	TIMESTAMP_CTRL->CNT_FREQID_REG = f;
}

// Allwinner A133 PLL initialize
void
sysinit_pll_initialize(int forced)
{
	{
		// Disable SD hosts

		CCU->SMHC0_CLK_REG = 0;
		CCU->SMHC1_CLK_REG = 0;
		CCU->SMHC2_CLK_REG = 0;
		CCU->SMHC_BGR_REG = 0;
	}

	{
		// Disable XFEL enabled device

		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG_RST
		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 8);	// USBOTG_GATING
	}

#if 0
	set_a133_axi_sel(0x00, 1, 1);	// OSC24 as source

	CCU->PSI_AHB1_AHB2_CFG_REG = 0;

	CCU->MBUS_CFG_REG = 0x80000000;
	local_delay_us(1 * 1000);
	CCU->MBUS_CFG_REG = 0xC0000000;

	PRCM->CPUS_CFG_REG = 0;
	PRCM->APBS1_CFG_REG = 0;

	CCU->PLL_DDR_CTRL_REG;
#endif
}

#endif /* (CPUSTYLE_A133) */
