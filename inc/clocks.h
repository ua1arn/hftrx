/* $Id: $ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//


#ifndef INC_CLOCKS_H_
#define INC_CLOCKS_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if CPUSTYLE_V3S
// Allwinner v3s
void allwnr_v3s_pll_initialize(void);
uint_fast32_t allwnr_v3s_get_cpu_freq(void);
uint_fast32_t allwnr_v3s_get_axi_freq(void);
uint_fast32_t allwnr_v3s_get_sysapb_freq(void);
uint_fast32_t allwnr_v3s_get_ahb2_freq(void);
uint_fast32_t allwnr_v3s_get_ahb1_freq(void);
uint_fast32_t allwnr_v3s_get_apb2_freq(void);
uint_fast32_t allwnr_v3s_get_apb1_freq(void);

#endif /* CPUSTYLE_V3S */

#if CPUSTYLE_VM14
uint_fast32_t elveesvm14_get_arm_freq(void);
uint_fast32_t elveesvm14_get_usart_freq(void);
#endif /* CPUSTYLE_VM14 */

#if CPUSTYLE_STM32F
uint_fast32_t stm32f4xx_get_hse_freq(void);
uint_fast32_t stm32f4xx_get_hsi_freq(void);
uint_fast32_t stm32f4xx_get_pllreference_freq(void);
uint_fast32_t stm32f4xx_get_pll_freq(void);
uint_fast32_t stm32f4xx_get_pll_p_freq(void);
uint_fast32_t stm32f4xx_get_pll_q_freq(void);
uint_fast32_t stm32f4xx_get_plli2s_freq(void);
uint_fast32_t stm32f4xx_get_plli2s_q_freq(void);
uint_fast32_t stm32f4xx_get_plli2s_r_freq(void);
uint_fast32_t stm32f4xx_get_pllsai_freq(void);
uint_fast32_t stm32f4xx_get_pllsai_q_freq(void);
uint_fast32_t stm32f4xx_get_pllsai_r_freq(void);
uint_fast32_t stm32f4xx_get_sysclk_freq(void);
uint_fast32_t stm32f4xx_get_ahb_freq(void);
uint_fast32_t stm32f4xx_get_hclk_freq(void);
uint_fast32_t stm32f4xx_get_apb2_freq(void);
uint_fast32_t stm32f4xx_get_apb1_freq(void);
uint_fast32_t stm32f4xx_get_apb2timer_freq(void);
uint_fast32_t stm32f4xx_get_apb1timer_freq(void);
uint_fast32_t stm32f4xx_get_spi1_freq(void);
uint_fast32_t stm32f4xx_get_tim3_freq(void);

uint_fast32_t stm32f7xx_get_hse_freq(void);
uint_fast32_t stm32f7xx_get_pll_freq(void);
uint_fast32_t stm32f7xx_get_pllsai_freq(void);
uint_fast32_t stm32f7xx_get_plli2s_freq(void);
uint_fast32_t stm32f7xx_get_pll_p_freq(void);
uint_fast32_t stm32f7xx_get_sys_freq(void);
uint_fast32_t stm32f7xx_get_ahb_freq(void);
uint_fast32_t stm32f7xx_get_pclk1_freq(void);
uint_fast32_t stm32f7xx_get_pclk2_freq(void);
uint_fast32_t stm32f7xx_get_usart1_freq(void);
uint_fast32_t stm32f7xx_get_usart2_freq(void);
uint_fast32_t stm32f7xx_get_usart3_freq(void);
uint_fast32_t stm32f7xx_get_uart4_freq(void);
uint_fast32_t stm32f7xx_get_uart5_freq(void);
uint_fast32_t stm32f7xx_get_usart6_freq(void);
uint_fast32_t stm32f7xx_get_uart7_freq(void);
uint_fast32_t stm32f7xx_get_uart8_freq(void);
uint_fast32_t stm32f7xx_get_apb1_freq(void);
uint_fast32_t stm32f7xx_pllq_initialize(void); // Настроить выход PLLQ на 48 МГц
#endif /* CPUSTYLE_STM32F */

#if CPUSTYLE_STM32H7XX
uint_fast32_t stm32h7xx_get_hse_freq(void);
uint_fast32_t stm32h7xx_get_pll1_freq(void);
uint_fast32_t stm32h7xx_get_pll1_p_freq(void);
uint_fast32_t stm32h7xx_get_pll1_q_freq(void);
uint_fast32_t stm32h7xx_get_pll2_freq(void);
uint_fast32_t stm32h7xx_get_pll2_p_freq(void);
uint_fast32_t stm32h7xx_get_pll2_q_freq(void);
uint_fast32_t stm32h7xx_get_pll3_freq(void);
uint_fast32_t stm32h7xx_get_pll3_p_freq(void);
uint_fast32_t stm32h7xx_get_pll3_q_freq(void);
uint_fast32_t stm32h7xx_get_pll3_r_freq(void);
uint_fast32_t stm32h7xx_get_sys_freq(void);
uint_fast32_t stm32h7xx_get_stm32h7xx_get_d1cpre_freq(void);
uint_fast32_t stm32h7xx_get_hclk3_freq(void);
uint_fast32_t stm32h7xx_get_aclk_freq(void);
uint_fast32_t stm32h7xx_get_hclk1_freq(void);
uint_fast32_t stm32h7xx_get_hclk2_freq(void);
uint_fast32_t stm32h7xx_get_apb1_freq(void);
uint_fast32_t stm32h7xx_get_apb2_freq(void);
uint_fast32_t stm32h7xx_get_timx_freq(void);
uint_fast32_t stm32h7xx_get_pclk1_freq(void);
uint_fast32_t stm32h7xx_get_timy_freq(void);
uint_fast32_t stm32h7xx_get_pclk2_freq(void);
uint_fast32_t stm32h7xx_get_per_freq(void);
uint_fast32_t stm32h7xx_get_pclk3_freq(void);
uint_fast32_t stm32h7xx_get_usart1_6_freq(void);
uint_fast32_t stm32h7xx_get_usart2_to_8_freq(void);
uint_fast32_t stm32h7xx_get_spi1_2_3_freq(void);
uint_fast32_t stm32h7xx_get_spi4_5_freq(void);
uint_fast32_t stm32h7xx_get_adc_freq(void);
uint_fast32_t stm32f7xx_pllq_initialize(void); // Настроить выход PLLQ на 48 МГц

/* частоты, подающиеся на периферию */
//#define	PCLK1_FREQ (CPU_FREQ / 4)	// 42 MHz PCLK1 frequency
//#define	PCLK1_TIMERS_FREQ (CPU_FREQ / 2)	// 42 MHz PCLK1 frequency
//#define	PCLK2_FREQ (CPU_FREQ / 4)	// 84 MHz PCLK2 frequency
//#define	PCLK2_TIMERS_FREQ (CPU_FREQ / 2)	// 84 MHz PCLK2 frequency

#define BOARD_ADC_FREQ (stm32h7xx_get_adc_freq())

// See Table 8. Register boundary addresses
#define BOARD_TIM3_FREQ 	(stm32h7xx_get_timx_freq())	// TIM2..TIM7, TIM12..TIM14, LPTIM1, : APB1 D2 bus
#define BOARD_SYSTICK_FREQ 	(stm32h7xx_get_sys_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора
//#define BOARD_SYSTICK_FREQ (stm32h7xx_get_sysclk_freq() / 1)	// SysTick_Config устанавливает SysTick_CTRL_CLKSOURCE_Msk - используется частота процессора
#endif /* CPUSTYLE_STM32H7XX */

#if CPUSTYLE_STM32MP1
void stm32mp1_pll_initialize(int forced);
void stm32mp1_usb_clocks_initialize(void);
void stm32mp1_audio_clocks_initialize(void);
uint_fast32_t stm32mp1_get_hse_freq(void);
uint_fast32_t stm32mp1_get_hsi_freq(void);
uint_fast32_t stm32mp1_get_pll1_2_ref_freq(void);
uint_fast32_t stm32mp1_get_pll3_ref_freq(void);
uint_fast32_t stm32mp1_get_pll4_ref_freq(void);
uint_fast32_t stm32mp1_get_pll1_freq(void);
uint_fast32_t stm32mp1_get_pll1_p_freq(void);
uint_fast32_t stm32mp1_get_mpuss_freq(void);
uint_fast32_t stm32mp1_get_pll2_freq(void);
uint_fast32_t stm32mp1_get_pll2_p_freq(void);
uint_fast32_t stm32mp1_get_pll2_r_freq(void);
uint_fast32_t stm32mp1_get_pll3_freq(void);
uint_fast32_t stm32mp1_get_pll3_p_freq(void);
uint_fast32_t stm32mp1_get_pll3_q_freq(void);
uint_fast32_t stm32mp1_get_pll3_r_freq(void);
uint_fast32_t stm32mp1_get_pll4_freq(void);
uint_fast32_t stm32mp1_get_pll4_q_freq(void);
uint_fast32_t stm32mp1_get_pll4_p_freq(void);
uint_fast32_t stm32mp1_get_pll4_r_freq(void);
uint_fast32_t stm32mp1_get_eth_freq(void);
uint_fast32_t stm32mp1_get_ethptp_freq(void);
uint_fast32_t stm32mp1_get_axiss_freq(void);
uint_fast32_t stm32mp1_get_per_freq(void);
uint_fast32_t stm32mp1_get_mcuss_freq(void);
uint_fast32_t stm32mp1_get_aclk_freq(void);
uint_fast32_t stm32mp1_get_hclk5_freq(void);
uint_fast32_t stm32mp1_get_hclk6_freq(void);
uint_fast32_t stm32mp1_get_mlhclk_freq(void);
uint_fast32_t stm32mp1_get_pclk1_freq(void);
uint_fast32_t stm32mp1_get_pclk2_freq(void);
uint_fast32_t stm32mp1_get_pclk3_freq(void);
uint_fast32_t stm32mp1_get_pclk4_freq(void);
uint_fast32_t stm32mp1_get_pclk5_freq(void);
uint_fast32_t stm32mp1_get_usbphy_freq(void);
uint_fast32_t stm32mp1_get_usbotg_freq(void);
uint_fast32_t stm32mp1_uart1_get_freq(void);
uint_fast32_t stm32mp1_uart2_4_get_freq(void);
uint_fast32_t stm32mp1_uart3_5_get_freq(void);
uint_fast32_t stm32mp1_uart7_8_get_freq(void);
uint_fast32_t stm32mp1_sdmmc1_2_get_freq(void);
uint_fast32_t stm32mp1_get_timg1_freq(void);
uint_fast32_t stm32mp1_get_timg2_freq(void);
uint_fast32_t stm32mp1_get_spi1_freq(void);
uint_fast32_t stm32mp1_get_adc_freq(void);
uint_fast32_t stm32mp1_get_qspi_freq(void);
/* частоты, подающиеся на периферию */
#define BOARD_TIM3_FREQ 	(stm32mp1_get_timg1_freq())
#define BOARD_TIM5_FREQ 	(stm32mp1_get_timg1_freq())
#define BOARD_ADC_FREQ 		(stm32mp1_get_adc_freq())
#endif /* CPUSTYLE_STM32MP1 */

#if CPUSTYLE_XC7Z
//unsigned long xc7z_get_pllsreference_freq(void);
//uint_fast64_t xc7z_get_arm_pll_freq(void);
//uint_fast64_t xc7z_get_ddr_pll_freq(void);
uint_fast64_t xc7z_get_io_pll_freq(void);
unsigned long xc7z_get_arm_freq(void);
unsigned long xc7z_get_ddr_x2clk_freq(void);
unsigned long xc7z_get_ddr_x3clk_freq(void);
unsigned long xc7z_get_uart_freq(void);
unsigned long xc7z_get_sdio_freq(void);
unsigned long xc7z_get_spi_freq(void);
unsigned long xc7z_get_qspi_freq(void);
#endif /* CPUSTYLE_XC7Z */

// platform-independed functions.
unsigned long hardware_get_spi_freq(void);	// получение тактовой частоты тактирования блока SPI, использующенося в данной конфигурации
unsigned long hardware_get_apb1_freq(void);
unsigned long hardware_get_apb1_tim_freq(void);
unsigned long hardware_get_apb2_freq(void);
unsigned long hardware_get_apb2_tim_freq(void);


#if (CPUSTYLE_V3S)
// Allwinner V3s

uint_fast32_t allwnr_v3s_get_hosc_freq(void);
uint_fast32_t allwnr_v3s_get_uart_freq(void);
uint_fast32_t allwnr_v3s_get_twi_freq(void);

#endif /* (CPUSTYLE_V3S) */

#if (CPUSTYLE_A133)
// Allwinner A133

uint_fast32_t allwnr_a133_get_hosc_freq(void);
uint_fast32_t allwnr_a133_get_cpux_freq(void);
uint_fast32_t allwnr_a133_get_uart_freq(void);
uint_fast32_t allwnr_a133_get_spi_freq(void);
uint_fast32_t allwnr_a133_get_twi_freq(void);
uint_fast32_t allwnr_a133_get_s_twi_freq(void);
uint_fast32_t allwnr_a133_get_spi0_freq(void);
uint_fast32_t allwnr_a133_get_spi1_freq(void);
uint_fast32_t allwnr_a133_get_spi2_freq(void);

#endif /* (CPUSTYLE_V3S) */

#if (CPUSTYLE_T113 || CPUSTYLE_F133)
// Allwinner t113-s3
void allwnr_t113_module_pll_spr(volatile uint32_t * ctrlreg, volatile uint32_t * pat0);	// Set Spread Frequency Mode
void allwnr_t113_module_pll_enable(volatile uint32_t * ctrlreg);

void allwnr_t113_pll_initialize(int forced);

uint_fast32_t allwnr_t113_get_hosc_freq(void);
uint_fast32_t allwnr_t113_get_uart_freq(void);
uint_fast32_t allwnr_t113_get_can_freq(void);
uint_fast32_t allwnr_t113_get_twi_freq(void);
uint_fast32_t allwnr_t113_get_spi0_freq(void);
uint_fast32_t allwnr_t113_get_spi1_freq(void);
uint_fast32_t allwnr_t113_get_arm_freq(void);
uint_fast32_t allwnr_f133_get_riscv_freq(void);
uint_fast32_t allwnr_f133_get_riscv_axi_freq(void);
uint_fast32_t allwnr_t113_get_pl1_timer_freq(void);
uint_fast32_t allwnr_t113_get_video0pllx4_freq(void);
uint_fast32_t allwnr_t113_get_video0_x2_freq(void);
uint_fast32_t allwnr_t113_get_video0_x1_freq(void);
uint_fast32_t allwnr_t113_get_video0_x4_freq(void);
uint_fast32_t allwnr_t113_get_video1pllx4_freq(void);
uint_fast32_t allwnr_t113_get_video1_x4_freq(void);
uint_fast32_t allwnr_t113_get_video1_x2_freq(void);
uint_fast32_t allwnr_t113_get_video1_x1_freq(void);
uint_fast32_t allwnr_t113_get_vepll_freq(void);
uint_fast32_t allwnr_t113_get_audio0pll1x_freq(void);
uint_fast32_t allwnr_t113_get_audio0pll2x_freq(void);
uint_fast32_t allwnr_t113_get_audio0pll4x_freq(void);
uint_fast32_t allwnr_t113_get_audio0pllhs_freq(void);
uint_fast32_t allwnr_t113_get_audio1pll_div2_freq(void);
uint_fast32_t allwnr_t113_get_audio1pll_div5_freq(void);
uint_fast64_t allwnr_t113_get_pll_cpu_freq(void);
uint_fast64_t allwnr_t113_get_pll_ddr_freq(void);
uint_fast32_t allwnr_t113_get_dram_freq(void);
uint_fast64_t allwnr_t113_get_pll_peri_freq(void);
uint_fast32_t allwnr_t113_get_peripll2x_freq(void);
uint_fast32_t allwnr_t113_get_pll_peri_800M_freq(void);
uint_fast32_t allwnr_t113_get_i2s1_freq(void);
uint_fast32_t allwnr_t113_get_i2s2_freq(void);
uint_fast32_t allwnr_t113_get_g2d_freq(void);
uint_fast32_t allwnr_t113_get_de_freq(void);
uint_fast32_t allwnr_t113_get_di_freq(void);
uint_fast32_t allwnr_t113_get_ce_freq(void);
uint_fast32_t allwnr_t113_get_ve_freq(void);
uint_fast32_t allwnr_t113_get_dsp_freq(void);
uint_fast32_t allwnr_t113_get_tconlcd_freq(void);
uint_fast32_t allwnr_t113_get_tcontv_freq(void);
uint_fast32_t allwnr_t113_get_dsi_freq(void);
uint_fast32_t allwnr_t113_get_tcon0_freq(void);
uint_fast32_t allwnr_t113_get_tcon1_freq(void);
uint_fast32_t allwnr_t113_get_tve_freq(void);
uint_fast32_t allwnr_t113_get_tvd_freq(void);
uint_fast32_t allwnr_t113_get_ths_freq(void);
uint_fast32_t allwnr_t113_get_nand_freq(void);
uint_fast32_t allwnr_t113_get_smhc0_freq(void);
uint_fast32_t allwnr_t113_get_smhc1_freq(void);
uint_fast32_t allwnr_t113_get_smhc2_freq(void);
uint_fast32_t allwnr_t113_get_peripll1x_freq(void);
uint_fast32_t allwnr_t113_get_audio_codec_dac_freq(void);
uint_fast32_t allwnr_t113_get_audio_codec_adc_freq(void);
uint_fast32_t allwnr_t113_get_dmic_freq(void);
uint_fast32_t allwnr_t113_get_psi_freq(void);
uint_fast32_t allwnr_t113_get_apb0_freq(void);
uint_fast32_t allwnr_t113_get_apb1_freq(void);
uint_fast32_t allwnr_t113_get_mbus_freq(void);
uint_fast32_t allwnr_t113_get_ahb0_freq(void);	// ???
uint_fast32_t allwnr_t113_get_axi_freq(void);	// ???
uint_fast32_t allwnr_t113_get_tpadc_freq(void);

#endif /* (CPUSTYLE_T113 || CPUSTYLE_F133) */

uint_fast32_t allwnr_t113_get_chipid(void);
#define CHIPID_F133A 		0x5C00
#define CHIPID_D1S 			0x5E00
#define CHIPID_T113S3 		0x6000
#define CHIPID_T113M4020DC0 0x7200	// A.K.A. T11-s4
#define CHIPID_H616			0x2300
#define CHIPID_T507			0x2300

#if CPUSTYLE_A64
// Allwinner A64
void allwnr_a64_module_pll_enable(volatile uint32_t * reg);
uint_fast32_t allwnr_a64_get_hosc_freq(void);
uint_fast32_t allwnr_a64_get_pll_hsic_freq(void);
uint_fast64_t allwnr_a64_get_pll_ddr0_freq(void);
uint_fast64_t allwnr_a64_get_pll_ddr1_freq(void);
uint_fast32_t allwnr_a64_get_audiopll8x_freq(void);
uint_fast32_t allwnr_a64_get_audiopll_freq(void);
uint_fast32_t allwnr_a64_get_pll_video0_x1_freq(void);
uint_fast32_t allwnr_a64_get_pll_video1_x1_freq(void);
uint_fast64_t allwnr_a64_get_pll_video0_x2_freq(void);
uint_fast64_t allwnr_a64_get_pll_video1_x2_freq(void);
uint_fast64_t allwnr_a64_get_pll_periph0_x2_freq(void);
uint_fast64_t allwnr_a64_get_pll_periph1_x2_freq(void);

uint_fast32_t allwnr_a64_get_cpux_freq(void);
uint_fast32_t allwnr_a64_get_mbus_freq(void);
uint_fast32_t allwnr_a64_get_hdmi_freq(void);
uint_fast32_t allwnr_a64_get_de_freq(void);
uint_fast32_t allwnr_a64_get_ce_freq(void);
uint_fast32_t allwnr_a64_get_tcon0_freq(void);
uint_fast32_t allwnr_a64_get_tcon1_freq(void);
uint_fast32_t allwnr_a64_get_uart_freq(void);
uint_fast32_t allwnr_a64_get_twi_freq(void);
uint_fast32_t allwnr_a64_get_spi0_freq(void);
uint_fast32_t allwnr_a64_get_spi1_freq(void);
uint_fast32_t allwnr_a64_get_s_twi_freq(void);
uint_fast32_t allwnr_a64_get_smhc0_freq(void);
uint_fast32_t allwnr_a64_get_smhc1_freq(void);
uint_fast32_t allwnr_a64_get_smhc2_freq(void);
uint_fast32_t allwnr_a64_get_ths_freq(void);
uint_fast32_t allwnr_a64_get_nand_freq(void);
#endif /* CPUSTYLE_A64 */

#if (CPUSTYLE_H3)
// Allwinner H3
uint_fast32_t allwnr_h3_get_pll_video_freq(void);
uint_fast32_t allwnr_h3_get_hosc_freq(void);
uint_fast32_t allwnr_h3_get_uart_freq(void);
uint_fast32_t allwnr_h3_get_can_freq(void);
uint_fast32_t allwnr_h3_get_twi_freq(void);
uint_fast32_t allwnr_h3_get_spi0_freq(void);
uint_fast32_t allwnr_h3_get_spi1_freq(void);
uint_fast32_t allwnr_h3_get_cpux_freq(void);
uint_fast32_t allwnr_h3_get_tcon0_freq(void);
uint_fast32_t allwnr_h3_get_hdmi_freq(void);
uint_fast32_t allwnr_h3_get_hdmi_slow_freq(void);
#endif /* CPUSTYLE_H3 */

#if CPUSTYLE_A733
// Allwinner A733
uint_fast32_t allwnr_a733_get_sysclk24M_freq(void);
uint_fast32_t allwnr_a733_get_hosc_freq(void);
uint_fast32_t allwnr_a733_get_losc_freq(void);
uint_fast32_t allwnr_a733_get_cpux_L_freq(void);	// ARM CPUs core0..core5 - Cortex-A55
uint_fast32_t allwnr_a733_get_cpux_B_freq(void);	// ARM CPUs core6..core7 - Cortex-A76
uint_fast32_t allwnr_a733_get_dsu_freq(void);
uint_fast32_t allwnr_a733_get_cpus_freq(void);	// RISC-V CPU
uint_fast32_t allwnr_a733_get_uart_freq(void);
uint_fast32_t allwnr_a733_get_s_uart_freq(void);
uint_fast32_t allwnr_a733_get_twi_freq(void);
uint_fast32_t allwnr_a733_get_s_twi_freq(void);
uint_fast32_t allwnr_a733_get_s_spi_freq(void);
uint_fast32_t allwnr_a733_get_spi0_freq(void);
uint_fast32_t allwnr_a733_get_spi1_freq(void);
uint_fast32_t allwnr_a733_get_spi2_freq(void);
uint_fast32_t allwnr_a733_get_spi3_freq(void);
uint_fast32_t allwnr_a733_get_spif_freq(void);

uint_fast32_t allwnr_a733_get_smhc0_freq(void);
uint_fast32_t allwnr_a733_get_smhc1_freq(void);
uint_fast32_t allwnr_a733_get_smhc2_freq(void);
uint_fast32_t allwnr_a733_get_smhc3_freq(void);

uint_fast32_t allwnr_a733_get_hdmi_tv_freq(void);
uint_fast32_t allwnr_a733_get_tcon_dsi0_freq(void);
uint_fast32_t allwnr_a733_get_tcon_dsi1_freq(void);
uint_fast32_t allwnr_a733_get_v0_tconlcd0_freq(void);
uint_fast32_t allwnr_a733_get_v0_tconlcd1_freq(void);
uint_fast32_t allwnr_a733_get_de0_freq(void);
uint_fast32_t allwnr_a733_get_pll_peri0_2x_freq(void);

uint_fast32_t allwnr_a733_get_pll_peri0_480M_freq(void);
uint_fast32_t allwnr_a733_get_pll_video0_4x_freq(void);
uint_fast32_t allwnr_a733_get_pll_video1_4x_freq(void);
uint_fast32_t allwnr_a733_get_pll_video2_4x_freq(void);
uint_fast32_t allwnr_a733_get_pll_ref_freq(void);

uint_fast32_t allwnr_a733_get_pll_peri0_200M_freq(void);
uint_fast32_t allwnr_a733_get_pll_peri0_400M_freq(void);
uint_fast32_t allwnr_a733_get_pll_peri0_600M_freq(void);
uint_fast32_t allwnr_a733_get_audio0pll4x_freq(void);
uint_fast32_t allwnr_a733_get_audio1pll_div2_freq(void);
uint_fast32_t allwnr_a733_get_audio1pll_div5_freq(void);

#endif /* CPUSTYLE_A733 */

#if CPUSTYLE_T507
// Allwinner T507/T507-H/H616
uint_fast64_t allwnr_t507_get_pll_peri0_x1_freq(void);
uint_fast64_t allwnr_t507_get_pll_peri1_x1_freq(void);
uint_fast32_t allwnr_t507_get_pll_audio_1x_freq(void);
uint_fast32_t allwnr_t507_get_pll_audio_2x_freq(void);
uint_fast32_t allwnr_t507_get_pll_audio_4x_freq(void);
uint_fast64_t allwnr_t507_get_pll_audio_hs_freq(void);
uint_fast64_t allwnr_t507_get_pll_video0_x4_freq(void);
uint_fast64_t allwnr_t507_get_pll_video1_x4_freq(void);
uint_fast32_t allwnr_t507_get_pll_video0_x1_freq(void);
uint_fast32_t allwnr_t507_get_pll_video1_x1_freq(void);
uint_fast64_t allwnr_t507_get_pll_peri0_x2_freq(void);

uint_fast32_t allwnr_t507_get_hosc_freq(void);
uint_fast32_t allwnr_t507_get_losc_freq(void);
uint_fast32_t allwnr_t507_get_cpux_freq(void);
uint_fast32_t allwnr_t507_get_avs_freq(void);
uint_fast32_t allwnr_t507_get_axi_freq(void);
uint_fast32_t allwnr_t507_get_apb_freq(void);
uint_fast32_t allwnr_t507_get_psi_ahb1_ahb2_freq(void);
uint_fast32_t allwnr_t507_get_ahb3_freq(void);
uint_fast32_t allwnr_t507_get_ahbs_freq(void);
uint_fast32_t allwnr_t507_get_apb1_freq(void);
uint_fast32_t allwnr_t507_get_apb2_freq(void);
uint_fast32_t allwnr_t507_get_apbs1_freq(void);
uint_fast32_t allwnr_t507_get_mbus_freq(void);
uint_fast32_t allwnr_t507_get_audio_codec_1x_freq(void);
uint_fast32_t allwnr_t507_get_audio_codec_4x_freq(void);
uint_fast32_t allwnr_t507_get_de_freq(void);
uint_fast32_t allwnr_t507_get_di_freq(void);
uint_fast32_t allwnr_t507_get_g2d_freq(void);
uint_fast32_t allwnr_t507_get_ce_freq(void);
uint_fast32_t allwnr_t507_get_ve_freq(void);
uint_fast32_t allwnr_t507_get_avs_freq(void);
uint_fast32_t allwnr_t507_get_dram_freq(void);
uint_fast64_t allwnr_t507_get_tcon_lcd0_freq(void);
uint_fast64_t allwnr_t507_get_tcon_lcd1_freq(void);
uint_fast64_t allwnr_t507_get_tcon_tv0_freq(void);
uint_fast64_t allwnr_t507_get_tcon_tv1_freq(void);
uint_fast64_t allwnr_t507_get_hdmi0_freq(void);
uint_fast32_t allwnr_t507_get_hdmi_hdcp_freq(void);
uint_fast32_t allwnr_t507_get_tve0_freq(void);
uint_fast32_t allwnr_t507_get_ahub_freq(void);
uint_fast32_t allwnr_t507_get_gpu_freq(void);
uint_fast32_t allwnr_t507_get_twi_freq(void);
uint_fast32_t allwnr_t507_get_s_twi_freq(void);
uint_fast32_t allwnr_t507_get_uart_freq(void);
uint_fast32_t allwnr_t507_get_spi0_freq(void);
uint_fast32_t allwnr_t507_get_spi1_freq(void);
uint_fast32_t allwnr_t507_get_smhc0_freq(void);
uint_fast32_t allwnr_t507_get_smhc1_freq(void);
uint_fast32_t allwnr_t507_get_smhc2_freq(void);
uint_fast32_t allwnr_t507_get_rtc_freq(void);
uint_fast32_t allwnr_t507_get_lradc_freq(void);

void allwnr_t507_module_pll_spr(volatile uint32_t * reg, volatile uint32_t * pat);	// Set Spread Frequency Mode
void allwnr_t507_module_pll_enable(volatile uint32_t * reg, unsigned N);

#endif /* CPUSTYLE_T507 */

#if CPUSTYLE_T153
uint_fast32_t allwnr_t153_get_arm_freq(void);
uint_fast32_t allwnr_t153_get_uart_freq(void);
uint_fast32_t allwnr_t153_get_twi_freq(void);

#endif /* CPUSTYLE_T153 */

uint_fast32_t allwnr_sid_read(unsigned offs);


void hardware_tim21_initialize(void);

void hardware_dcdcfreq_tim16_ch1_initialize(void);
void hardware_dcdcfreq_tim17_ch1_initialize(void);
void hardware_dcdcfreq_pwm_initialize(unsigned pwmch);	/* Allwinner */
void hardware_dcdcfreq_tioc0a_mtu0_initialize(void);

void hardware_dcdcfreq_tim16_ch1_setdiv(uint_fast32_t v);
void hardware_dcdcfreq_tim17_ch1_setdiv(uint_fast32_t v);
void hardware_dcdcfreq_pwm_setdiv(unsigned pwmch, uint_fast32_t cycle);	/* Allwinner */
void hardware_bl_pwm_set_duty(unsigned pwmch, uint_fast32_t freq, uint_fast32_t duty);
void hardware_dcdcfreq_tioc0a_mtu0_setdiv(uint_fast32_t v);
#define BOARD_PWM_DUTY_MAX 100
uint_fast32_t hardware_dcdc_calcdivider(uint_fast32_t freq);
void dcdcsynctest(void);

uint_fast32_t
calcdivround2(
	uint_fast64_t ref,	/* частота на входе делителя, в герцах. */
	uint_fast64_t freq	/* требуемая частота на выходе делителя, в герцах. */
	);

uint_fast8_t
calcdivider(
	uint_fast32_t divisor, // ожидаемый коэффициент деления всей системы
	uint_fast8_t width,			// количество разрядов в счётчике
	uint_fast16_t taps,			// маска битов - выходов прескалера. 0x01 - означает bypass, 0x02 - делитель на 2... 0x400 - делитель на 1024
	unsigned * dvalue,		// Значение для записи в регистр сравнения делителя
	uint_fast8_t substract);

typedef struct freqsrc_tag
{
	unsigned sel;
	uint_fast64_t clk;
} freqsrc_t;

uint_fast8_t
calcdividerselect(
	uint_fast32_t freq, // желаемая частота на выходе
	const freqsrc_t * tbl,
	size_t n,
	uint_fast8_t width,			// количество разрядов в счётчике
	uint_fast32_t taps,			// маска битов - выходов прескалера. 0x01 - означает bypass, 0x02 - делитель на 2... 0x400 - делитель на 1024
	unsigned * dvalue,		// Значение для записи в регистр сравнения делителя
	unsigned * sel,		// выбраный источник
	uint_fast8_t substract);


#if CPUSTYLE_AT91SAM7S

	// Параметры функции calcdivider().
	enum
	{
		AT91SAM7_TIMER_WIDTH = 16,	AT91SAM7_TIMER_TAPS = (1024 | 128 | 32 | 8 | 2),
		AT91SAM7_UART_BRGR_WIDTH = 16,	AT91SAM7_UART_BRGR_TAPS = (16),	// Регистр UART_BRGR не требует уменьшения на 1
		AT91SAM7_USART_BRGR_WIDTH = 16,	AT91SAM7_USART_BRGR_TAPS = (16 | 8),	// Регистр US_BRGR не требует уменьшения на 1
		AT91SAM7_PITPIV_WIDTH = 20,	AT91SAM7_PITPIV_TAPS = (16),	// Periodic Interval Timer (PIT)
		AT91SAM7_TWI_WIDTH = 8,	AT91SAM7_TWI_TAPS = (255),	// I2C interface (TWI) используется MCLK / 2
		AT91SAM7_ADC_PRESCAL_WIDTH = 6, AT91SAM7_ADC_PRESCAL_TAPS = 2,	// используется MCLK / 2
		//
		AT91SAM7_fillPAD
	};

	// Mask: AT91C_TC_CLKS
	static const unsigned long tc_cmr_clks [] =
	{
		AT91C_TC_CLKS_TIMER_DIV1_CLOCK, // is a TCxCLK = MCLK / 2
		AT91C_TC_CLKS_TIMER_DIV2_CLOCK, // is a TCxCLK = MCLK / 8
		AT91C_TC_CLKS_TIMER_DIV3_CLOCK, // is a TCxCLK = MCLK / 32
		AT91C_TC_CLKS_TIMER_DIV4_CLOCK, // is a TCxCLK = MCLK / 128
		AT91C_TC_CLKS_TIMER_DIV5_CLOCK, // is a TCxCLK = MCLK / 1024
	};

#elif CPUSTYLE_STM32F || CPUSTYLE_STM32MP1

	// Параметры функции calcdivider().
	//
	// В stm32 три вида таймеров - General-purpose (2..5, 9..14), Advanced-control (1 & 8) & Basic (6 & 7)
	enum
	{
		//STM32F_GP_TIMER_WIDTH = 16,	STM32F_GP_TIMER_TAPS = (65535), // General-purpose timers
		// 32-bit timer: TIM2 on STM32F3xxx, TIM2 and TIM5 on STM32F4xxx
		//STM32F_AC_TIMER_WIDTH = 16,	STM32F_AC_TIMER_TAPS = (65535), // Advanced-control timers
		//STM32F_BA_TIMER_WIDTH = 16,	STM32F_BA_TIMER_TAPS = (65535), // Basic timers

		// General-purpose timers (TIM2/TIM3/TIM4/TIM5)
#if CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX || CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
		STM32F_TIM2_TIMER_WIDTH = 32,	STM32F_TIM2_TIMER_TAPS = (65535), // General-purpose timers TIM2 and TIM5 on CPUSTYLE_STM32F4XX
		STM32F_TIM5_TIMER_WIDTH = 32,	STM32F_TIM5_TIMER_TAPS = (65535), // General-purpose timers TIM2 and TIM5 on CPUSTYLE_STM32F4XX
#else /* CPUSTYLE_STM32F4XX */
		STM32F_TIM2_TIMER_WIDTH = 16,	STM32F_TIM2_TIMER_TAPS = (65535), // General-purpose timers TIM2 and TIM5 on CPUSTYLE_STM32F4XX
		STM32F_TIM5_TIMER_WIDTH = 16,	STM32F_TIM5_TIMER_TAPS = (65535), // General-purpose timers TIM2 and TIM5 on CPUSTYLE_STM32F4XX
#endif /* CPUSTYLE_STM32F4XX */
		STM32F_TIM1_TIMER_WIDTH = 16,	STM32F_TIM1_TIMER_TAPS = (65535),
		STM32F_TIM3_TIMER_WIDTH = 16,	STM32F_TIM3_TIMER_TAPS = (65535),
		STM32F_TIM4_TIMER_WIDTH = 16,	STM32F_TIM4_TIMER_TAPS = (65535),

		STM32F_SPIBR_WIDTH = 0,	STM32F_SPIBR_TAPS = (256 | 128 | 64 | 32 | 16 | 8 | 4 | 2),

		// LTDC dot clock parameters
		STM32F_LTDC_DIV_WIDTH = 3, // valid values for RCC_PLLSAICFGR_PLLSAIR: 2..7
			STM32F_LTDC_DIV_TAPS = (16 | 8 | 4 | 2),	// valid values for RCC_DCKCFGR_PLLSAIDIVR: 0: /2, 1: /4, 2: /8, 3: /16

		//STM32F103_BRGR_WIDTH = 16,	STM32F103_BRGR_TAPS = (16 | 8),	// Регистр US_BRGR не требует уменьшения на 1
		//STM32F103_PITPIV_WIDTH = 20,	STM32F103_PITPIV_TAPS = (16),	// Periodic Interval Timer (PIT)
		//STM32F103_TWI_WIDTH = 8,	STM32F103_TWI_TAPS = (255),	// I2C interface (TWI)
		//STM32F103_ADC_PRESCAL_WIDTH = 8, STM32F103_ADC_PRESCAL_TAPS = 2,	// используется MCLK / 2
		//
		STM32F_fillPAD
	};

#elif CPUSTYLE_ATSAM3S || CPUSTYLE_ATSAM4S

	// Параметры функции calcdivider().
	enum
	{
		ATSAM3S_TIMER_WIDTH = 16,	ATSAM3S_TIMER_TAPS = (1024 | 128 | 32 | 8 | 2),
		ATSAM3S_UART_BRGR_WIDTH = 16,	ATSAM3S_UART_BRGR_TAPS = (16),	// Регистр US_BRGR не требует уменьшения на 1
		ATSAM3S_USART_BRGR_WIDTH = 16,	ATSAM3S_USART_BRGR_TAPS = (16 | 8),	// Регистр US_BRGR не требует уменьшения на 1
		ATSAM3S_PITPIV_WIDTH = 20,	ATSAM3S_PITPIV_TAPS = (16),	// Periodic Interval Timer (PIT)
		ATSAM3S_TWI_WIDTH = 8,	ATSAM3S_TWI_TAPS = (255),	// I2C interface (TWI)
		ATSAM3S_ADC_PRESCAL_WIDTH = 8, ATSAM3S_ADC_PRESCAL_TAPS = 2,	// используется MCLK / 2
		//
		ATSAM3S_fillPAD
	};

	// Mask: AT91C_TC_CLKS
	static const unsigned long tc_cmr_tcclks [] =
	{
		TC_CMR_TCCLKS_TIMER_CLOCK1, // is a TCxCLK = MCLK / 2
		TC_CMR_TCCLKS_TIMER_CLOCK2, // is a TCxCLK = MCLK / 8
		TC_CMR_TCCLKS_TIMER_CLOCK3, // is a TCxCLK = MCLK / 32
		TC_CMR_TCCLKS_TIMER_CLOCK4, // is a TCxCLK = MCLK / 128
		TC_CMR_TCCLKS_TIMER_CLOCK5, // is a TCxCLK = MCLK / 1024
	};

#elif CPUSTYLE_XC7Z

	enum
	{
		XC7Z_FPGAx_CLK_WIDTH = 6,	XC7Z_FPGAx_CLK_TAPS = (32 | 16 | 8 | 4 | 2 | 1),	// FPGA0_CLK_CTRL
		XC7Z_SPI_BR_WIDTH = 0, XC7Z_SPI_BR_TAPS = (256 | 128 | 64 | 32 | 16 | 8 | 4)
	};

#elif (CPUSTYLE_T113 || CPUSTYLE_F133 || CPUSTYLE_A64 || CPUSTYLE_T507 || CPUSTYLE_V3S || CPUSTYLE_H3 || CPUSTYLE_A133 || CPUSTYLE_A733)
	enum
	{
		ALLWNR_TIMER_WIDTH = 32, ALLWNR_TIMER_TAPS = (128 | 64 | 32 | 16 | 8 | 4 | 2 | 1),
		ALLWNR_PWM_WIDTH = 8, ALLWNR_PWM_TAPS = (512 | 256 | 128 | 64 | 32 | 16 | 8 | 4 | 2),
		ALLWNT113_I2Sx_CLK_WIDTH = 5, ALLWNT113_I2Sx_CLK_TAPS = ( 8 | 4 | 2 | 1 ),
		ALLWNT113_AudioCodec_CLK_WIDTH = 5, ALLWNT113_AudioCodec_CLK_TAPS = ( 8 | 4 | 2 | 1 ),
		ALLWNT113_AudioHUB_CLK_WIDTH = 0, ALLWNT113_AudioHUB_CLK_TAPS = ( 8 | 4 | 2 | 1 ),
		ALLWNT113_DMIC_CLK_WIDTH = 5, ALLWNT113_DMIC_CLK_TAPS = ( 8 | 4 | 2 | 1 ),
		ALLWNT_SPI_CLK_WIDTH = 4, ALLWNT_SPI_CLK_TAPS = ( 8 | 4 | 2 | 1),	// CCU register
		ALLWNT_SPI_CCI_WIDTH = 8, ALLWNT_SPI_CCI_TAPS = 1,	// SPI register
		ALLWNR_TCONTV_WIDTH = 4, ALLWNR_TCONTV_TAPS = (8 | 4 | 2 | 1), // t113: TCONTV_CLK_REG, t507: TCON_TV0_CLK_REG, TCON_TV1_CLK_REG
		ALLWNT113_TCONLCD_WIDTH = 4, ALLWNT113_TCONLCD_TAPS = (8 | 4 | 2 | 1), // TCONLCD_CLK_REG - T507 can not use
		ALLWNT113_DSI_WIDTH = 4, ALLWNT113_DSI_TAPS = (1), // DSI_CLK_REG
		//
		ALLWNT113_pad
	};

#elif CPUSTYLE_R7S721

	struct spcr_spsr_tag { uint_fast8_t scemr, scsmr; };

	extern const struct spcr_spsr_tag scemr_scsmr [];

	enum
	{
		R7S721_SCIF_SCBRR_WIDTH = 8,	R7S721_SCIF_SCBRR_TAPS = (2048 | 1024 | 512 | 256 | 128 | 64 | 32 | 16 ),	// Регистр SCIFx.SCBRR требует уменьшение на 1
		R7S721_RSPI_SPBR_WIDTH = 8,		R7S721_RSPI_SPBR_TAPS = (16 | 8 | 4 | 2),
	};

	uint_fast32_t
	calcdivround_p1clock(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		);

#else
	//#warning Undefined CPUSTYLE_XXX
#endif

// Timestamp counter (one for all CPU cores)
typedef uint64_t hwtimcount_t;
typedef uint_fast64_t hwtimcountfast_t;
hwtimcountfast_t timestamp_getticks(void);
hwtimcountfast_t timestamp_getmask(void);
hwtimcountfast_t timestamp_getfreq(void);

//	Функции для программных ожиданий
//	const hwtimcountfast_t t0 = timestamp_get_delta(0);
//	const hwtimcountfast_t dt = timestamp_get_ms(100);	// количество тактов до срабатывания
//	do {
//		val = hdmi_read(hdmi, HDMI_PHY_STAT0);
//		if (!(val & HDMI_PHY_TX_PHY_LOCK))
//			return 0;
//
//	} while (timestamp_get_delta(t0) < dt);

hwtimcountfast_t timestamp_get_delta(hwtimcountfast_t start);	// получение интервала, прошедшего с момента start
hwtimcountfast_t timestamp_get_us(uint_fast32_t timeUS);
hwtimcountfast_t timestamp_get_ms(uint_fast32_t timeMS);

// Debug core clocks counter
#if defined(__aarch64__) || (defined (__CORTEX_A)) || (defined(__riscv) && (__riscv_xlen == 64))
	typedef uint64_t dbgcount_t;
	typedef uint_fast64_t dbgcountfast_t;
#else
	typedef uint32_t dbgcount_t;
	typedef uint_fast32_t dbgcountfast_t;
#endif
dbgcountfast_t cpu_getdebugticks(void);	// получение из аппаратного счетчика монотонно увеличивающегося кода
dbgcountfast_t cpu_getdebugticksfreq(void);	// получение частоты, с которой инкрементируется счетчик
dbgcountfast_t cpu_getdebugticksmask(void);	// получение маски на разрядность аппаратного счётчика

int thread_userwait(int (checkready)(void * ctx, hwtimcountfast_t tn));

#include "mslist.h"
#include <limits.h>
#define TASK_AFFINITY_ALL (UINT_MAX)

#if CPUSTYLE_A733 && (HARDWARE_NCORES >= 7)
	#define TTASK_AFFINITY_AUDIOPROC ((1U << 6) | (1U << 7))
#else
#define TTASK_AFFINITY_AUDIOPROC TASK_AFFINITY_ALL
#endif

void task_scheduler_initialize(void);
void task_scheduler_start(void);
void tasks_print(void);

void * thread_create_user(int (*fn)(void * ctx), void * ctx, void * rambase, unsigned ramsize, unsigned affinity, const char * name);
void * thread_create_board(int (*fn)(void * ctx), void * ctx, void * rambase, unsigned ramsize, unsigned affinity, const char * name);
void * thread_create_system(int (*fn)(void * ctx), void * ctx, void * rambase, unsigned ramsize, unsigned affinity, const char * name);
void * thread_create_realtime(int (*fn)(void * ctx), void * ctx, void * rambase, unsigned ramsize, unsigned affinity, const char * name);
void thread_yield(void);	// хотим завершить выполнение кванта, не дожидаясь прерывания

#define LOCAL_WAITINFINITY UINT32_MAX
// wait expected state of variable
// return non-zero: timeout error
// timeMS may be LOCAL_WAITINFINITY
int local_wait8mask(volatile const uint8_t * flag, uint_fast8_t mask, uint_fast8_t state, uint_fast32_t timeMS);
int local_wait8mask2(volatile const uint8_t * flag, uint_fast8_t mask, uint_fast8_t state, uint_fast8_t errstate, uint_fast32_t timeMS);
int local_wait32mask(volatile const uint32_t * flag, uint_fast32_t mask, uint_fast32_t state, uint_fast32_t timeMS);
int local_wait32mask2(volatile const uint32_t * flag, uint_fast32_t mask, uint_fast32_t state, uint_fast32_t errstate, uint_fast32_t timeMS);

// wait non-zero state of variable
// return non-zero: timeout error
// timeMS may be LOCAL_WAITINFINITY
int local_waitevent(volatile uint8_t * flag, uint_fast32_t timeMS);

void local_delay_us(uint_fast32_t timeUS);	// may be LOCAL_WAITINFINITY
void local_delay_ms(uint_fast32_t timeMS);	// may be LOCAL_WAITINFINITY

enum ticker_mode
{
	TICKERMD_PERIODIC,
	TICKERMD_TIMEOUT,	// Дошли до времени - сработали, поставили на INFINITY
	TICKERMD_MANUAL
};

typedef struct ticker_tag
{
	LIST_ENTRY item;
	hwtimcount_t t0;
	hwtimcount_t td;
	void (* cb)(void *);
	void * ctx;
	enum ticker_mode mode;
	char name [32];
	void * guard;
} ticker_t;

struct dpcobj_tag;
void ticker_initialize(ticker_t * p, uint_fast32_t timeMS, void (* cb)(void *), void * ctx, const char * name);
void ticker_timeout_init(ticker_t * p, uint_fast32_t timeMS, void (* cb)(void *), void * ctx, const char * name);
void ticker_timeout_restart(ticker_t * p, uint_fast32_t timeMS);
void ticker_initialize_user(ticker_t * p, uint_fast32_t timeMS, struct dpcobj_tag * dpc, const char * name);
void ticker_initialize_user_display(ticker_t * p, uint_fast32_t timeMS, dpcobj_t * dpc, const char * name);	// DPC будет вызываться на ядре board_dpc_display_coreid()
//void ticker_initialize_ext(ticker_t * p, uint_fast32_t timeMS, void (* cb)(void *), void * ctx, enum ticker_mode mode);
void ticker_setperiod(ticker_t * p, uint_fast32_t timeMS);	/* изменение периода запущенного тикера */
void ticker_start(ticker_t * p);	/* начало интервала в случае TICKERMD_MANUAL */
void ticker_add(ticker_t * p);
void ticker_remove(ticker_t * p);

typedef struct adcdone_tag
{
	LIST_ENTRY item;
	void (* cb)(void *);
	void * ctx;
} adcdone_t;

void adcdone_initialize(adcdone_t * p, void (* cb)(void *), void * ctx);
void adcdone_add(adcdone_t * p);
void adcdone_del(adcdone_t * p);

void sysinit_boot_disconnect(void);
void sysinit_pll_initialize(int forced);	// PLL initialize
void sysinit_perfmeter_initialize(void);	// на каждом CORE
void sysinit_hwtimer_initialize(void);	// на каждом CORE
void sysinit_timestamp_initialize(void);	// Один счётчик на весь чип
portholder_t build_adc_mask(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* INC_CLOCKS_H_ */
