/* $Id$ */
/*
 * STM32MP1 (STM32MP15x / STM32MP13x) clock tree initialization and frequency query functions.
 * Project HF Dream Receiver (https://github.com/ua1arn/hftrx)
 */

#include "hardware.h"

#if CPUSTYLE_STM32MP1

#include "clocks.h"
#include "formats.h"

#ifndef HSI_VALUE
#define HSI_VALUE 64000000UL
#endif

#ifndef CSI_VALUE
#define CSI_VALUE 4000000UL
#endif

#ifndef LSE_VALUE
#define LSE_VALUE 32768UL
#endif

#ifndef HSE_VALUE
#define HSE_VALUE 24000000UL
#endif

#ifndef I2S_CKIN_VALUE
#define I2S_CKIN_VALUE 0UL
#endif

static uint_fast64_t stm32mp1_pll_vco_freq(
	uint_fast32_t ref_freq,
	volatile const uint32_t *pll_cfgr1,
	volatile const uint32_t *pll_fracr
	)
{
	const uint_fast32_t cfgr1 = *pll_cfgr1;
	const uint_fast32_t divm = ((cfgr1 & RCC_PLL1CFGR1_DIVM1_Msk) >> RCC_PLL1CFGR1_DIVM1_Pos) + 1U;
	const uint_fast32_t divn = ((cfgr1 & RCC_PLL1CFGR1_DIVN_Msk) >> RCC_PLL1CFGR1_DIVN_Pos) + 1U;
	const uint_fast32_t fracr = *pll_fracr;
	const uint_fast32_t fracv = (fracr & RCC_PLL1FRACR_FRACLE_Msk)
		? ((fracr & RCC_PLL1FRACR_FRACV_Msk) >> RCC_PLL1FRACR_FRACV_Pos)
		: 0U;

	if (divm == 0U || ref_freq == 0U)
	{
		return 0ULL;
	}

	return ((uint_fast64_t) ref_freq * (((uint_fast64_t) divn << 13) + (uint_fast64_t) fracv)) / ((uint_fast64_t) divm << 13);
}

static uint_fast32_t stm32mp1_pll_out_freq(
	uint_fast64_t vco_freq,
	uint_fast32_t cfgr2,
	uint_fast32_t shift,
	uint_fast32_t mask
	)
{
	const uint_fast32_t div = ((cfgr2 & mask) >> shift) + 1U;
	if (div == 0U)
	{
		return 0UL;
	}
	return (uint_fast32_t) (vco_freq / div);
}

uint_fast32_t stm32mp1_hsi_freq(void)
{
	const uint_fast32_t hsidiv = (RCC->HSICFGR & RCC_HSICFGR_HSIDIV_Msk) >> RCC_HSICFGR_HSIDIV_Pos;
	return HSI_VALUE >> hsidiv;
}

uint_fast32_t stm32mp1_pll12_src_freq(void)
{
	switch ((RCC->RCK12SELR & RCC_RCK12SELR_PLL12SRC_Msk) >> RCC_RCK12SELR_PLL12SRC_Pos)
	{
	case 0:
		return stm32mp1_hsi_freq();
	case 1:
		return HSE_VALUE;
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_pll3_src_freq(void)
{
	switch ((RCC->RCK3SELR & RCC_RCK3SELR_PLL3SRC_Msk) >> RCC_RCK3SELR_PLL3SRC_Pos)
	{
	case 0:
		return stm32mp1_hsi_freq();
	case 1:
		return HSE_VALUE;
	case 2:
		return CSI_VALUE;
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_pll4_src_freq(void)
{
	switch ((RCC->RCK4SELR & RCC_RCK4SELR_PLL4SRC_Msk) >> RCC_RCK4SELR_PLL4SRC_Pos)
	{
	case 0:
		return stm32mp1_hsi_freq();
	case 1:
		return HSE_VALUE;
	case 2:
		return CSI_VALUE;
	case 3:
		return I2S_CKIN_VALUE;
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_pll1p_freq(void)
{
	if ((RCC->PLL1CR & RCC_PLL1CR_DIVPEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll12_src_freq(),
		&RCC->PLL1CFGR1,
		&RCC->PLL1FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL1CFGR2, RCC_PLL1CFGR2_DIVP_Pos, RCC_PLL1CFGR2_DIVP_Msk);
}

uint_fast32_t stm32mp1_pll2p_freq(void)
{
	if ((RCC->PLL2CR & RCC_PLL2CR_DIVPEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll12_src_freq(),
		&RCC->PLL2CFGR1,
		&RCC->PLL2FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL2CFGR2, RCC_PLL2CFGR2_DIVP_Pos, RCC_PLL2CFGR2_DIVP_Msk);
}

uint_fast32_t stm32mp1_pll2q_freq(void)
{
	if ((RCC->PLL2CR & RCC_PLL2CR_DIVQEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll12_src_freq(),
		&RCC->PLL2CFGR1,
		&RCC->PLL2FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL2CFGR2, RCC_PLL2CFGR2_DIVQ_Pos, RCC_PLL2CFGR2_DIVQ_Msk);
}

uint_fast32_t stm32mp1_pll2r_freq(void)
{
	if ((RCC->PLL2CR & RCC_PLL2CR_DIVREN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll12_src_freq(),
		&RCC->PLL2CFGR1,
		&RCC->PLL2FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL2CFGR2, RCC_PLL2CFGR2_DIVR_Pos, RCC_PLL2CFGR2_DIVR_Msk);
}

uint_fast32_t stm32mp1_pll3p_freq(void)
{
	if ((RCC->PLL3CR & RCC_PLL3CR_DIVPEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll3_src_freq(),
		&RCC->PLL3CFGR1,
		&RCC->PLL3FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL3CFGR2, RCC_PLL3CFGR2_DIVP_Pos, RCC_PLL3CFGR2_DIVP_Msk);
}

uint_fast32_t stm32mp1_pll3q_freq(void)
{
	if ((RCC->PLL3CR & RCC_PLL3CR_DIVQEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll3_src_freq(),
		&RCC->PLL3CFGR1,
		&RCC->PLL3FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL3CFGR2, RCC_PLL3CFGR2_DIVQ_Pos, RCC_PLL3CFGR2_DIVQ_Msk);
}

uint_fast32_t stm32mp1_pll3r_freq(void)
{
	if ((RCC->PLL3CR & RCC_PLL3CR_DIVREN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll3_src_freq(),
		&RCC->PLL3CFGR1,
		&RCC->PLL3FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL3CFGR2, RCC_PLL3CFGR2_DIVR_Pos, RCC_PLL3CFGR2_DIVR_Msk);
}

uint_fast32_t stm32mp1_pll4p_freq(void)
{
	if ((RCC->PLL4CR & RCC_PLL4CR_DIVPEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll4_src_freq(),
		&RCC->PLL4CFGR1,
		&RCC->PLL4FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL4CFGR2, RCC_PLL4CFGR2_DIVP_Pos, RCC_PLL4CFGR2_DIVP_Msk);
}

uint_fast32_t stm32mp1_pll4q_freq(void)
{
	if ((RCC->PLL4CR & RCC_PLL4CR_DIVQEN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll4_src_freq(),
		&RCC->PLL4CFGR1,
		&RCC->PLL4FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL4CFGR2, RCC_PLL4CFGR2_DIVQ_Pos, RCC_PLL4CFGR2_DIVQ_Msk);
}

uint_fast32_t stm32mp1_pll4r_freq(void)
{
	if ((RCC->PLL4CR & RCC_PLL4CR_DIVREN) == 0U)
	{
		return 0UL;
	}
	const uint_fast64_t vco = stm32mp1_pll_vco_freq(
		stm32mp1_pll4_src_freq(),
		&RCC->PLL4CFGR1,
		&RCC->PLL4FRACR
		);
	return stm32mp1_pll_out_freq(vco, RCC->PLL4CFGR2, RCC_PLL4CFGR2_DIVR_Pos, RCC_PLL4CFGR2_DIVR_Msk);
}

uint_fast32_t stm32mp1_mpuss_src_freq(void)
{
	switch ((RCC->MPCKSELR & RCC_MPCKSELR_MPUSRC_Msk) >> RCC_MPCKSELR_MPUSRC_Pos)
	{
	case 0:
		return stm32mp1_hsi_freq();
	case 1:
		return HSE_VALUE;
	case 2:
		return stm32mp1_pll1p_freq();
	case 3:
		return stm32mp1_pll1p_freq();
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_mpuss_freq(void)
{
	const uint_fast32_t src = stm32mp1_mpuss_src_freq();
	const uint_fast32_t mpusrc = (RCC->MPCKSELR & RCC_MPCKSELR_MPUSRC_Msk) >> RCC_MPCKSELR_MPUSRC_Pos;
	if (mpusrc == 3U)
	{
		const uint_fast32_t mpudiv = (RCC->MPCKDIVR & RCC_MPCKDIVR_MPUDIV_Msk) >> RCC_MPCKDIVR_MPUDIV_Pos;
		if (mpudiv == 0U)
		{
			return src;
		}
		return src >> mpudiv;
	}
	return src;
}

uint_fast32_t stm32mp1_axiss_src_freq(void)
{
	switch ((RCC->ASSCKSELR & RCC_ASSCKSELR_AXISSRC_Msk) >> RCC_ASSCKSELR_AXISSRC_Pos)
	{
	case 0:
		return stm32mp1_hsi_freq();
	case 1:
		return HSE_VALUE;
	case 2:
		return stm32mp1_pll2p_freq();
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_axiss_freq(void)
{
	const uint_fast32_t axidiv = ((RCC->AXIDIVR & RCC_AXIDIVR_AXIDIV_Msk) >> RCC_AXIDIVR_AXIDIV_Pos) + 1U;
	return stm32mp1_axiss_src_freq() / axidiv;
}

uint_fast32_t stm32mp1_mcuss_src_freq(void)
{
	switch ((RCC->MSSCKSELR & RCC_MSSCKSELR_MCUSSRC_Msk) >> RCC_MSSCKSELR_MCUSSRC_Pos)
	{
	case 0:
		return stm32mp1_hsi_freq();
	case 1:
		return HSE_VALUE;
	case 2:
		return CSI_VALUE;
	case 3:
		return stm32mp1_pll3p_freq();
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_mcuss_freq(void)
{
	const uint_fast32_t mcudiv = (RCC->MCUDIVR & RCC_MCUDIVR_MCUDIV_Msk) >> RCC_MCUDIVR_MCUDIV_Pos;
	const uint_fast32_t shift = (mcudiv <= 9U) ? mcudiv : 9U;
	return stm32mp1_mcuss_src_freq() >> shift;
}

uint_fast32_t stm32mp1_apb1_freq(void)
{
	const uint_fast32_t div = (RCC->APB1DIVR & RCC_APB1DIVR_APB1DIV_Msk) >> RCC_APB1DIVR_APB1DIV_Pos;
	const uint_fast32_t shift = (div <= 4U) ? div : 4U;
	return stm32mp1_mcuss_freq() >> shift;
}

uint_fast32_t stm32mp1_apb2_freq(void)
{
	const uint_fast32_t div = (RCC->APB2DIVR & RCC_APB2DIVR_APB2DIV_Msk) >> RCC_APB2DIVR_APB2DIV_Pos;
	const uint_fast32_t shift = (div <= 4U) ? div : 4U;
	return stm32mp1_mcuss_freq() >> shift;
}

uint_fast32_t stm32mp1_apb3_freq(void)
{
	const uint_fast32_t div = (RCC->APB3DIVR & RCC_APB3DIVR_APB3DIV_Msk) >> RCC_APB3DIVR_APB3DIV_Pos;
	const uint_fast32_t shift = (div <= 4U) ? div : 4U;
	return stm32mp1_mcuss_freq() >> shift;
}

uint_fast32_t stm32mp1_apb4_freq(void)
{
	const uint_fast32_t div = (RCC->APB4DIVR & RCC_APB4DIVR_APB4DIV_Msk) >> RCC_APB4DIVR_APB4DIV_Pos;
	const uint_fast32_t shift = (div <= 4U) ? div : 4U;
	return stm32mp1_axiss_freq() >> shift;
}

uint_fast32_t stm32mp1_apb5_freq(void)
{
	const uint_fast32_t div = (RCC->APB5DIVR & RCC_APB5DIVR_APB5DIV_Msk) >> RCC_APB5DIVR_APB5DIV_Pos;
	const uint_fast32_t shift = (div <= 4U) ? div : 4U;
	return stm32mp1_axiss_freq() >> shift;
}

uint_fast32_t stm32mp1_uart24_src_freq(void)
{
	switch ((RCC->UART24CKSELR & RCC_UART24CKSELR_UART24SRC_Msk) >> RCC_UART24CKSELR_UART24SRC_Pos)
	{
	case 0:
		return stm32mp1_apb1_freq();
	case 1:
		return stm32mp1_pll4q_freq();
	case 2:
		return stm32mp1_hsi_freq();
	case 3:
		return CSI_VALUE;
	case 4:
		return HSE_VALUE;
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_uart24_freq(void)
{
	return stm32mp1_uart24_src_freq();
}

uint_fast32_t stm32mp1_i2c12_src_freq(void)
{
	switch ((RCC->I2C12CKSELR & RCC_I2C12CKSELR_I2C12SRC_Msk) >> RCC_I2C12CKSELR_I2C12SRC_Pos)
	{
	case 0:
		return stm32mp1_apb1_freq();
	case 1:
		return stm32mp1_pll4r_freq();
	case 2:
		return stm32mp1_hsi_freq();
	case 3:
		return CSI_VALUE;
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_i2c12_freq(void)
{
	return stm32mp1_i2c12_src_freq();
}

uint_fast32_t stm32mp1_spi23_src_freq(void)
{
	switch ((RCC->SPI2S23CKSELR & RCC_SPI2S23CKSELR_SPI23SRC_Msk) >> RCC_SPI2S23CKSELR_SPI23SRC_Pos)
	{
	case 0:
		return stm32mp1_pll4p_freq();
	case 1:
		return stm32mp1_pll3q_freq();
	case 2:
		return I2S_CKIN_VALUE;
	case 4:
		return stm32mp1_pll3r_freq();
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_spi23_freq(void)
{
	return stm32mp1_spi23_src_freq();
}

uint_fast32_t stm32mp1_sdmmc12_src_freq(void)
{
	switch ((RCC->SDMMC12CKSELR & RCC_SDMMC12CKSELR_SDMMC12SRC_Msk) >> RCC_SDMMC12CKSELR_SDMMC12SRC_Pos)
	{
	case 0:
		return stm32mp1_axiss_freq();
	case 1:
		return stm32mp1_pll3r_freq();
	case 2:
		return stm32mp1_pll4p_freq();
	case 3:
		return stm32mp1_hsi_freq();
	default:
		return 0UL;
	}
}

uint_fast32_t stm32mp1_sdmmc12_freq(void)
{
	return stm32mp1_sdmmc12_src_freq();
}

uint_fast32_t stm32mp1_ltdc_freq(void)
{
	return stm32mp1_pll4q_freq();
}

void hardware_clocks_initialize(void)
{
	RCC->OCENSETR = RCC_OCENSETR_HSION;
	while ((RCC->OCRDYR & RCC_OCRDYR_HSIRDY) == 0U)
	{
	}

	RCC->OCENSETR = RCC_OCENSETR_HSEON;
	while ((RCC->OCRDYR & RCC_OCRDYR_HSERDY) == 0U)
	{
	}
}

#endif /* CPUSTYLE_STM32MP1 */
