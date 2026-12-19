/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2021, Ha Thach (tinyusb.org)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

#include "hardware.h"
#include "formats.h"
#include "gpio.h"
#include "clocks.h"


#if WITHUSBHW


#if WITHUSBHOST_HIGHSPEEDULPI
#if CPUSTYLE_XC7Z && defined (WITHUSBHW_EHCI)
// https://xilinx.github.io/embeddedsw.github.io/usbps/doc/html/api/xusbps__hw_8h.html

//	USB ULPI Viewport Register (ULPIVIEW) bit positions.
#define XUSBPS_ULPIVIEW_DATWR_MASK   	0x000000FF	// 	ULPI Data Write. More...
#define	XUSBPS_ULPIVIEW_DATWR_SHIFT		0
#define XUSBPS_ULPIVIEW_DATRD_MASK   	0x0000FF00	// 	ULPI Data Read. More...
#define XUSBPS_ULPIVIEW_DATRD_SHIFT	   	8			// 	ULPI Data Address. More...
#define XUSBPS_ULPIVIEW_ADDR_MASK   	0x00FF0000	// 	ULPI Data Address. More...
#define XUSBPS_ULPIVIEW_ADDR_SHIFT	   	16			// 	ULPI Data Address. More...
#define XUSBPS_ULPIVIEW_PORT_MASK   	0x07000000	// 	ULPI Port Number. More...
#define XUSBPS_ULPIVIEW_SS_MASK   		0x08000000	// 	ULPI Synchronous State. More...
#define XUSBPS_ULPIVIEW_RW_MASK   		0x20000000	// 	ULPI Read/Write Control. More...
#define XUSBPS_ULPIVIEW_RUN_MASK   		0x40000000	// 	ULPI Run. More...
#define XUSBPS_ULPIVIEW_WU_MASK   		0x80000000	// 	ULPI Wakeup. More...

static void ulpi_reg_write(uint_fast8_t addr, uint_fast8_t data)
{
	XUSBPS_Registers * const USBx = EHCIxToUSBx(WITHUSBHW_EHCI);

	USBx->ULPIVIEW = (USBx->ULPIVIEW & ~ (XUSBPS_ULPIVIEW_ADDR_MASK | XUSBPS_ULPIVIEW_DATWR_MASK | XUSBPS_ULPIVIEW_RUN_MASK | XUSBPS_ULPIVIEW_RW_MASK)) |
			XUSBPS_ULPIVIEW_RW_MASK | 	// Select write direction
			(((uint_fast32_t) addr << XUSBPS_ULPIVIEW_ADDR_SHIFT) & XUSBPS_ULPIVIEW_ADDR_MASK) |
			(((uint_fast32_t) data << XUSBPS_ULPIVIEW_DATWR_SHIFT) & XUSBPS_ULPIVIEW_DATWR_MASK) |
			0;

	USBx->ULPIVIEW |= XUSBPS_ULPIVIEW_RUN_MASK;

	while ((USBx->ULPIVIEW & XUSBPS_ULPIVIEW_RUN_MASK) != 0)
		;
}

static uint_fast8_t ulpi_reg_read(uint_fast8_t addr)
{
	XUSBPS_Registers * const USBx = EHCIxToUSBx(WITHUSBHW_EHCI);

	USBx->ULPIVIEW = (USBx->ULPIVIEW & ~ (XUSBPS_ULPIVIEW_ADDR_MASK | XUSBPS_ULPIVIEW_DATWR_MASK | XUSBPS_ULPIVIEW_RUN_MASK | XUSBPS_ULPIVIEW_RW_MASK)) |
			(((uint_fast32_t) addr << XUSBPS_ULPIVIEW_ADDR_SHIFT) & XUSBPS_ULPIVIEW_ADDR_MASK) |
			0;

	USBx->ULPIVIEW |= XUSBPS_ULPIVIEW_RUN_MASK;

	while ((USBx->ULPIVIEW & XUSBPS_ULPIVIEW_RUN_MASK) != 0)
		;

	return (USBx->ULPIVIEW & XUSBPS_ULPIVIEW_DATRD_MASK) >> XUSBPS_ULPIVIEW_DATRD_SHIFT;
}
#endif /* CPUSTYLE_XC7Z */
/*
 * https://electronix.ru/forum/topic/179658-stm32h725-v-lqfp100-kto-to-zapuskal-s-vneshney-fizikoy-usb-hs-ulpi/?do=findComment&comment=1911585
 *
	Чтобы USB334x определялся как high-speed нужно в регистре DCFG выставить в 1 бит XCVRDLY.
	Без этого оно определяется как full-speed (причина описана в errata USB3340, решение найдено на буржуйских форумах).
	Для F2xx, F4xx, F7xx все то же самое, причем этот бит в заголовочном файле CMSIS не описан,
	хотя в руководстве пользователя F7xx, H7xx он есть.
*/

void ulpi_chip_initialize(void)
{
	//return;
	// USB3340
	ulpi_reg_read(0x16);	/* Scratch Register - dummy read */

	// Address = 00h (read only) Vendor ID Low = 0x24
	// Address = 01h (read only) Vendor ID High = 0x04
	// Address = 02h (read only) Product ID Low = 0x09
	// Address = 03h (read only)  Product ID High = 0x00
	const uint_fast8_t v0 = ulpi_reg_read(0x00);
	const uint_fast8_t v1 = ulpi_reg_read(0x01);
	const uint_fast8_t v2 = ulpi_reg_read(0x02);
	const uint_fast8_t v3 = ulpi_reg_read(0x03);
	const uint_fast16_t vid = v1 * 256 + v0;
	const uint_fast16_t pid = v3 * 256 + v2;
	PRINTF("ulpi_chip_initialize: ULPI chip: VendorID=%04X, productID=%04X\n", (unsigned) vid, (unsigned) pid);

	ulpi_reg_write(0x16, 0xE5);	/* Scratch Register - dummy read */

//	if (vid != 0x0424 || pid != 0x0009)
//		return;

	//	7.1.1.5 Function Control
	//	Address = 04-06h (read), 04h (write), 05h (set), 06h (clear)
	//ulpi_reg_write(0x06, 0x03);	/* Function Control - XcvrSelect[1:0] = 00 00b: Enables HS transceiver */

}

void ulpi_chip_sethost(uint_fast8_t state)
{
	// USB3340
	return;

	// Address = 00h (read only) Vendor ID Low = 0x24
	// Address = 01h (read only) Vendor ID High = 0x04
	// Address = 02h (read only) Product ID Low = 0x09
	// Address = 03h (read only)  Product ID High = 0x00
	const uint_fast8_t v0 = ulpi_reg_read(0x00);
	const uint_fast8_t v1 = ulpi_reg_read(0x01);
	const uint_fast8_t v2 = ulpi_reg_read(0x02);
	const uint_fast8_t v3 = ulpi_reg_read(0x03);
	const uint_fast16_t vid = v1 * 256 + v0;
	const uint_fast16_t pid = v3 * 256 + v2;
	//PRINTF("ulpi_chip_sethost: ULPI chip: VendorID=%04X, productID=%04X\n", (unsigned) vid, (unsigned) pid);

	if (vid != 0x0424 || pid != 0x0009)
		return;

	//	7.1.1.7 OTG Control
	//	Address = 0A-0Ch (read), 0Ah (write), 0Bh (set), 0Ch (clear
	// 7.1.2.1 Carkit Control
	// Address = 19-1Bh (read), 19h (write), 1Ah (set), 1Bh (clear)

	if (state)
	{
		// Tie ID down
		ulpi_reg_write(0x0C, (0x01 << 0));	// Clear IdPullup bit
		ulpi_reg_write(0x1A, (0x01 << 1));	// Set IdGndDrv bit
	}
	else
	{
		// Tie ID up
		ulpi_reg_write(0x1B, (0x01 << 1));	// Clear IdGndDrv bit
		ulpi_reg_write(0x0B, (0x01 << 0));	// Set IdPullup bit
	}
	//PRINTF("ULPI chip: reg19=%02X\n", ulpi_reg_read(0x19));
}

void ulpi_chip_debug(void)
{
	PRINTF("sts=%08X, portsc=%08X\n", EHCIxToUSBx(WITHUSBHW_EHCI)->ISR, EHCIxToUSBx(WITHUSBHW_EHCI)->PORTSCR1);
	return;
	PRINTF("Function Control (0x04): %02X\n", 	ulpi_reg_read(0x04));
	PRINTF("Interface Control (0x07): %02X\n", 	ulpi_reg_read(0x07));
	PRINTF("OTG Control (0x0A): %02X\n", 		ulpi_reg_read(0x0A));
	PRINTF("USB Interrupt Enable Rising  (0x0D): %02X\n", ulpi_reg_read(0x0D));
	PRINTF("USB Interrupt Enable Falling  (0x10): %02X\n", ulpi_reg_read(0x10));
	PRINTF("USB Interrupt Status  (0x13): %02X\n", ulpi_reg_read(0x13));
	PRINTF("USB Interrupt Latch  (0x14): %02X\n", ulpi_reg_read(0x14));
	PRINTF("Debug  (0x15): %02X\n", ulpi_reg_read(0x15));
	PRINTF("Scratch Register  (0x16): %02X\n", ulpi_reg_read(0x16));
	PRINTF("Carkit Control  (0x19): %02X\n", ulpi_reg_read(0x19));
	PRINTF("Carkit Interrupt Enable  (0x1D): %02X\n", ulpi_reg_read(0x1D));
	PRINTF("Carkit Interrupt Status  (0x20): %02X\n", ulpi_reg_read(0x20));
	PRINTF("Carkit Interrupt Latch  (0x21): %02X\n", ulpi_reg_read(0x21));
	PRINTF("HS Compensation Register  (0x31): %02X\n", ulpi_reg_read(0x31));
	PRINTF("USB-IF Charger Detection  (0x32): %02X\n", ulpi_reg_read(0x32));
	PRINTF("Headset Audio Mode  (0x32): %02X\n", ulpi_reg_read(0x33));
}

void ulpi_chip_vbuson(uint_fast8_t state)
{
	return;
	// USB3340

	// Address = 00h (read only) Vendor ID Low = 0x24
	// Address = 01h (read only) Vendor ID High = 0x04
	// Address = 02h (read only) Product ID Low = 0x09
	// Address = 03h (read only)  Product ID High = 0x00
	const uint_fast8_t v0 = ulpi_reg_read(0x00);
	const uint_fast8_t v1 = ulpi_reg_read(0x01);
	const uint_fast8_t v2 = ulpi_reg_read(0x02);
	const uint_fast8_t v3 = ulpi_reg_read(0x03);
	const uint_fast16_t vid = v1 * 256 + v0;
	const uint_fast16_t pid = v3 * 256 + v2;
	//PRINTF("ulpi_chip_vbuson: ULPI chip: VendorID=%04X, productID=%04X\n", (unsigned) vid, (unsigned) pid);

//	if (vid != 0x0424 || pid != 0x0009)
//		return;

	//	7.1.1.7 OTG Control
	//	Address = 0A-0Ch (read), 0Ah (write), 0Bh (set), 0Ch (clear)
	//PRINTF("ULPI chip: reg0A=%02X\n", ulpi_reg_read(0x0A));
	if (state)
		ulpi_reg_write(0x0B, (0x01 << 6));	// Set DrvVbusExternal bit
	else
		ulpi_reg_write(0x0C, (0x01 << 6));	// Clear DrvVbusExternal bit
	PRINTF("ULPI chip: reg0A=%02X\n", ulpi_reg_read(0x0A));

}

#endif /* WITHUSBHOST_HIGHSPEEDULPI */


#if CPUSTYLE_XC7Z

XUSBPS_Registers * EHCIxToUSBx(void * p)
{
    XUSBPS_Registers * const USBx = (WITHUSBHW_EHCI == EHCI0) ? USB0 : USB1;
    return USBx;
}

#elif (CPUSTYLE_A64)

//USBPHYC_TypeDef * EHCIxToUSBPHYC(void * p)
//{
//	USBPHYC_TypeDef * const PHYCx = (WITHUSBHW_EHCI == USBEHCI1) ? USBPHY1 : USBPHY0;
//    return PHYCx;
//}

//	PHY 0x1c1b800 before:
//	01C1B800  00000000 00000001 00000000 00000000 00000002 00000000 023438E4 00000053
//	PHY 0x1c1b800 after:
//	01C1B800  00000701 00000001 00000000 00000000 00000000 00000000 023438E4 00000053

void SetupHostUsbPhyc(USBPHYC_TypeDef * phy)
{
#if 0
	volatile uint32_t * base = (volatile uint32_t *) phy;

	PRINTF("PHY %p before:\n", phy);
	printhex32((uintptr_t) phy, phy, 0x20);
	base [0] = 0x00000701;	// 0x000 !!!! влияет
//	base [1] = 0x00000001;	// 0x004
//	base [2] = 0x00000000;	// 0x008
//	base [3] = 0x00000000;	// 0x00C
	base [4] = 0x00000000;	// 0x010 !!!! влияет
//	base [5] = 0x00000000;	// 0x014
//	base [6] = 0x023438e6;	// 0x018
//	base [7] = 0x00000053;	// 0x01C

	phy->HCI_ICR = 0x00000701;
	phy->REG_10 = 0x00000000;
	PRINTF("PHY %p after:\n", phy);
	printhex32((uintptr_t) phy, phy, 0x20);
#endif

	phy->HCI_ICR = 0x00000701;
	phy->PHY_CTRL = 0x00000000;

	return;
	phy->HCI_ICR |= (UINT32_C(1) << 0);

//	phy->HCI_ICR |= (UINT32_C(1) << 1);			// С этим битом не видит connect HSIC - This meaning is only valid when the controller is HCI1
//	phy->HCI_ICR |= (UINT32_C(1) << 17);

	phy->HCI_ICR |= (UINT32_C(1) << 20);		// EHCI HS force

	phy->HCI_ICR |= (0x0Fu << 8);	//

	//PRINTF("phy->HCI_ICR: %08X\n", (unsigned) phy->HCI_ICR);
}

#elif CPUSTYLE_T507

//USBPHYC_TypeDef * EHCIxToUSBPHYC(void * p)
//{
//	USBPHYC_TypeDef * const PHYCx = (WITHUSBHW_EHCI == USBEHCI1) ? USBPHY1 : USBPHY0;
//    return PHYCx;
//}


//	PHY 0x5310800 before:
//	05310800  00000000 00000001 00000000 00000000 00000000 00000000 023438E4 00000053
//	PHY 0x5310800 after:
//	05310800  00000701 00000001 00000000 00000000 00000000 00000000 023438E4 00000053
//	PHY 0x5311800 before:
//	05311800  00000000 00000101 00000000 00000000 00000008 00000000 023438E4 00000053
//	PHY 0x5311800 after:
//	05311800  00000701 00000001 00000000 00000000 00000000 00000000 023438E4 00000053

void SetupHostUsbPhyc(USBPHYC_TypeDef * phy)
{
	//PRINTF("SetupHostUsbPhyc: phy=%p\n", phy);
	//PRINTF("before: %p->USB_CTRL=0x%08X\n", phy, (unsigned) phy->USB_CTRL);
#if 0
	volatile uint32_t * base = (volatile uint32_t *) phy;

	PRINTF("PHY %p before:\n", phy);
	printhex32((uintptr_t) phy, phy, 0x20);
	base [0] = 0x00000701;	// 0x000
//	base [1] = 0x00000001;	// 0x004
//	base [2] = 0x00000000;	// 0x008
//	base [3] = 0x00000000;	// 0x00C
	base [4] = 0x00000000;	// 0x010
//	base [5] = 0x00000000;	// 0x014
//	base [6] = 0x023438e6;	// 0x018
//	base [7] = 0x00000053;	// 0x01C
	PRINTF("PHY %p after:\n", phy);
	printhex32((uintptr_t) phy, phy, 0x20);
#endif
	phy->USB_CTRL = 0x00000701;
	phy->PHY_CTRL = 0x00000000;

	// EHCI0: phy->USB_CTRL

	//phy->USB_CTRL = 0x4300CC01;
	//USBPHYC1->USB_CTRL &= ~ (UINT32_C(1) << 0);	// 1: Enable UTMI interface, disable ULPI interface, 0: Enable ULPI interface, disable UTMI interface
	phy->USB_CTRL |= (UINT32_C(1) << 0);	// 1: Enable UTMI interface, disable ULPI interface, 0: Enable ULPI interface, disable UTMI interface
	//phy->USB_CTRL |= (UINT32_C(1) << 28);	// DMA Transfer Status Enable
	//phy->USB_CTRL |= (UINT32_C(1) << 1);	// EHCI HS force required ?
	//phy->USB_CTRL |= (UINT32_C(1) << 20);	// EHCI HS force - resulted LOW speed
	//PRINTF("after: %p->USB_CTRL=0x%08X\n", phy, (unsigned) phy->USB_CTRL);
}


#elif (CPUSTYLE_T113 || CPUSTYLE_F133) && defined (WITHUSBHW_EHCI)

USBPHYC_TypeDef * EHCIxToUSBPHYC(void * p)
{
	USBPHYC_TypeDef * const PHYCx = (WITHUSBHW_EHCI == USBEHCI1) ? USBPHY1 : USBPHY0;
    return PHYCx;
}

#endif /* CPUSTYLE_XC7Z */

/* Вызываем после выполнения reset контроллера */
void USBH_POSTRESET_INIT(void)
{
#if CPUSTYLE_XC7Z
	XUSBPS_Registers * const USBx = EHCIxToUSBx(WITHUSBHW_EHCI);


	USBx->MODE = (USBx->MODE & ~ (0x0003)) |
		//0x02 |		// IDLE
		0x03 |		// HOST
		0;

#endif /* CPUSTYLE_XC7Z */
}

#if CPUSTYLE_ALLWINNER
#include "src/ehci/usbh_core.h"

extern usbh_host_t g_usbh_host0;

static void USBH_OHCI_IRQHandler(void)
{
	usbh_ohci_irq_handler(&g_usbh_host0);
}

static void USBH_EHCI_IRQHandler(void)
{
	usbh_ehci_irq_handler(&g_usbh_host0);
}
#else
static void USBH_OHCI_IRQHandler(void)
{
#if TUP_USBIP_OHCI && defined (WITHUSBHW_OHCI)
	hcd_int_handler(BOARD_TUH_RHPORT, 1);
#endif
}

static void USBH_EHCI_IRQHandler(void)
{
#if TUP_USBIP_EHCI && defined (WITHUSBHW_EHCI)
	hcd_int_handler(BOARD_TUH_RHPORT, 1);
#endif
}
#endif

#if CPUSTYLE_A733
#include <stdint.h>

/* База блока HCI/PHY обёртки USB1 (USB1_EHCI_BASE + 0x800) */
#ifndef USBPHYC1_BASE
#define USBPHYC1_BASE                 (0x04200000UL + 0x0800UL)
#endif

#ifndef USBPHYC1
#define USBPHYC1                      ((USBPHYC_TypeDef *)USBPHYC1_BASE)
#endif

/* Биты HCI_ICR (offset 0x000) */
#define USBPHYC_HCI_ICR_ULPI_BYPASS_Pos     0U
#define USBPHYC_HCI_ICR_ULPI_BYPASS_Msk     (1UL << USBPHYC_HCI_ICR_ULPI_BYPASS_Pos)
#define USBPHYC_HCI_ICR_AHB_INCRX_ALIGN_Pos 8U
#define USBPHYC_HCI_ICR_AHB_INCRX_ALIGN_Msk (1UL << USBPHYC_HCI_ICR_AHB_INCRX_ALIGN_Pos)
#define USBPHYC_HCI_ICR_AHB_INCR4_Pos       9U
#define USBPHYC_HCI_ICR_AHB_INCR4_Msk       (1UL << USBPHYC_HCI_ICR_AHB_INCR4_Pos)
#define USBPHYC_HCI_ICR_AHB_INCR8_Pos       10U
#define USBPHYC_HCI_ICR_AHB_INCR8_Msk       (1UL << USBPHYC_HCI_ICR_AHB_INCR8_Pos)

/* Биты HCI_PHY_CTRL (offset 0x010) */
#define USBPHYC_HCI_PHY_CTRL_SIDDQ_Pos      3U
#define USBPHYC_HCI_PHY_CTRL_SIDDQ_Msk      (1UL << USBPHYC_HCI_PHY_CTRL_SIDDQ_Pos)

/* Маска поля калибровки в HCI_PHY_TUNE (offset 0x020) */
#define USBPHYC_HCI_PHY_TUNE_TRIM_Msk       0x000000FFUL

/* Смещение и битовое поле калибровки USB1 внутри слова eFuse (уточните по DTB/BSP) */
#ifndef SID_USB_TRIM_OFFSET
#define SID_USB_TRIM_OFFSET           0x0000UL
#endif

#ifndef SID_USB1_TRIM_Pos
#define SID_USB1_TRIM_Pos             0U
#endif

#ifndef SID_USB1_TRIM_Msk
#define SID_USB1_TRIM_Msk             0x000000FFUL
#endif

uint32_t a733_sid_read_usb1_trim(void)
{
    uint32_t raw;

    /* Если смещение не задано (0), не перезаписываем заводской дефолт HCI_PHY_TUNE */
    if (SID_USB_TRIM_OFFSET == 0UL)
    {
        return 0UL;
    }

    raw = allwnr_sid_read(SID_USB_TRIM_OFFSET);
    return (raw >> SID_USB1_TRIM_Pos) & SID_USB1_TRIM_Msk;
}

void a733_usb1_phy_init(void)
{
    uint32_t trim;

    /* 1. Включить тактирование USB1 PHY, EHCI1, OHCI1 и снять их reset в CCU */
//    a733_ccu_usb1_enable();
//    a733_udelay(20U);

    /* 2. Вывести аналоговую часть UTMI PHY из режима SIDDQ (power-down) */
    USBPHYC1->HCI_PHY_CTRL &= ~USBPHYC_HCI_PHY_CTRL_SIDDQ_Msk;
    local_delay_us(50U);

    /* 3. Отключить режим HSIC (порт работает как обычный UTMI USB 2.0) */
    USBPHYC1->HCI_HSIC_CTRL = 0UL;

    /* 4. Включить UTMI bypass и burst-режимы шины AHB/MBUS */
    USBPHYC1->HCI_ICR |= USBPHYC_HCI_ICR_ULPI_BYPASS_Msk |
                         USBPHYC_HCI_ICR_AHB_INCRX_ALIGN_Msk |
                         USBPHYC_HCI_ICR_AHB_INCR4_Msk |
                         USBPHYC_HCI_ICR_AHB_INCR8_Msk;

    /* 5. Применить заводскую калибровку из SID, если значение ненулевое */
    trim = a733_sid_read_usb1_trim();
    if (trim != 0UL)
    {
        USBPHYC1->HCI_PHY_TUNE =
            (USBPHYC1->HCI_PHY_TUNE & ~USBPHYC_HCI_PHY_TUNE_TRIM_Msk) |
            (trim & USBPHYC_HCI_PHY_TUNE_TRIM_Msk);
    }

    /* 6. Подать питание 5 В на VBUS разъёма USB1 */
//    a733_usb1_vbus_set(1);
//    a733_udelay(100U);
}


#define USB1_BASE               0x04200000u
#define SUNXI_USB_PMU_IRQ_EN    (USB1_BASE + 0x800u)
#define SUNXI_HCI_PHY_CTRL      (USB1_BASE + 0x810u)
#define SUNXI_HCI_PHY_TUNE      (USB1_BASE + 0x818u)
#define SUNXI_HCI_UTMI_STATUS   (USB1_BASE + 0x824u)

#define HCI_PHY_CTRL_SIDDQ_BIT  (1u << 3)

#define readl(addr)     (*((volatile uint32_t  *)(addr)))
#define writel(v, addr) (*((volatile uint32_t  *)(addr)) = (uint32_t)(v))

void usbphyc1_init(void)
{
    uint32_t val;

    /* 1. В CCU (до доступа к 0x04200xxx):
     *    - включить clk_usb_sys_ahb и hosc (24 МГц) для USB1
     *    - снять reset_hci для EHCI1/OHCI1
     *    - включить clk_bus_hci для EHCI1 (и clk_ohci при использовании OHCI1)
     */
    local_delay_us(10);

    /* 2. Снять SIDDQ (бит 3) в 0x04200810 */
    val = readl(SUNXI_HCI_PHY_CTRL);
    val &= ~HCI_PHY_CTRL_SIDDQ_BIT;
    writel(val, SUNXI_HCI_PHY_CTRL);

    /* 3. В CCU снять reset_phy (shared reset для USB1 PHY) */
    local_delay_us(10);

    /* 4. Записать тюнинг младших 12 бит в 0x04200818 (как в рабочем дампе: 0x8C6) */
    val = readl(SUNXI_HCI_PHY_TUNE);
    val = (val & ~0x00000FFFu) | 0x000008C6u;
    writel(val, SUNXI_HCI_PHY_TUNE);

    /* 5. Включить passby для SUN60IW2: биты 15, 11, 9, 8, 0 -> 0x00008B01 */
    val = readl(SUNXI_USB_PMU_IRQ_EN);
    val |= (1u << 15) | (1u << 11) | (1u << 9) | (1u << 8) | (1u << 0);
    writel(val, SUNXI_USB_PMU_IRQ_EN);

    /* 6. Подать внешнее питание VBUS 5 В на порт USB1 (GPIO / регулятор) */
}
#define CCU_BASE                 0x02002000u
#define CCU_MSI_LITE2_REG        (CCU_BASE + 0x05A4u)
#define CCU_AHB_GATE_SW_CFG      (CCU_BASE + 0x05C0u)
#define CCU_USB1_CLK_REG         (CCU_BASE + 0x1308u)
#define CCU_USB1_BGR_REG         (CCU_BASE + 0x130Cu)
#define CCU_USB_REF_CLK_REG      (CCU_BASE + 0x1340u)

#define AHB_MASTER_KEY_VALUE     0x010000FFu

#define USB1_EHCI_BASE           0x04200000u
#define USB1_HCI_ICR             (USB1_EHCI_BASE + 0x800u)
#define USB1_HCI_PHY_CTRL        (USB1_EHCI_BASE + 0x810u)
#define USB1_HCI_PHY_TUNE        (USB1_EHCI_BASE + 0x818u)
#define USB1_HCI_UTMI_STATUS     (USB1_EHCI_BASE + 0x824u)

static inline void set_bits(uintptr_t addr, uint32_t mask)
{
    writel(readl(addr) | mask, addr);
}

static inline void clr_bits(uintptr_t addr, uint32_t mask)
{
    writel(readl(addr) & ~mask, addr);
}

void sun60iw2_usb1_phy_init(void)
{
    uint32_t val;

    /* 1. Общие гейты (если ещё не подняты USB0): msi_lite2, usb_sys_ahb, usb_ref (24 МГц) */
    set_bits(CCU_MSI_LITE2_REG, 1u << 0);
    writel((readl(CCU_AHB_GATE_SW_CFG) | (1u << 9)) | AHB_MASTER_KEY_VALUE,
           CCU_AHB_GATE_SW_CFG);
    set_bits(CCU_USB_REF_CLK_REG, 1u << 31);

    /* 2. Снять сбросы EHCI1/OHCI1 и открыть гейты шины + CLK_USB1 (пока RST_USB_1_PHY_RSTN ещё 0) */
    set_bits(CCU_USB1_BGR_REG, (1u << 20) | (1u << 16));
    set_bits(CCU_USB1_BGR_REG, (1u << 4)  | (1u << 0));
    set_bits(CCU_USB1_CLK_REG, (1u << 31));
    local_delay_us(10);

    /* 3. Очистить SIDDQ (бит 3) в 0x04200810 */
    clr_bits(USB1_HCI_PHY_CTRL, 1u << 3);

    /* 4. Снять сброс USB1 PHY: RST_USB_1_PHY_RSTN = BIT(30) в 0x02003308 */
    set_bits(CCU_USB1_CLK_REG, 1u << 30);
    local_delay_us(10);

    /* 5. Подстройка младших 12 бит 0x04200818 как в рабочем дампе (0x8C6) */
    val = readl(USB1_HCI_PHY_TUNE);
    val = (val & ~0x00000FFFu) | 0x000008C6u;
    writel(val, USB1_HCI_PHY_TUNE);

    /* 6. Passby для sun60iw2: биты 15, 11 (INCR16), 9 (INCR4), 8 (INCRX_ALIGN), 0 -> 0x00008B01 */
    set_bits(USB1_HCI_ICR, (1u << 15) | (1u << 11) | (1u << 9) | (1u << 8) | (1u << 0));
}

#endif /* CPUSTYLE_A733 */

// Host clocks intialize
void ohciehci_clk_init(void)
{
#if defined (WITHUSBHW_EHCI) || defined (WITHUSBHW_OHCI)
#if CPUSTYLE_T507

	CCU->USB0_CLK_REG |= 0x20000000;	// @0x0A70 was: 0x40000000

	CCU->USB2_CLK_REG |= 0x60000000;	// WAS: 0 - USBPHY2RST, SCLK_GATING _USBPHY2
	CCU->USB_BGR_REG |= 0x00400040; // WAS 01000100 - USBEHCI2_RST USBEHCI2_GATING

	const unsigned OHCIx_12M_SRC_SEL = 1;	// OHCI3_12M_SRC_SEL 01: 12M divided from 24 MHz

	{
		// PHY2 enable
		CCU->USB2_CLK_REG = (CCU->USB2_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
		CCU->USB2_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY2_RST
		CCU->USB2_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY2
		SetupHostUsbPhyc(USBPHYC2);
	}

	if (0)
	{

	}
	else if (WITHUSBHW_EHCI == USB20_HOST0_EHCI)
	{
		const unsigned ix = 0;
		// EHCI0/OHCI0
		arm_hardware_disable_handler(USB20_OTG_DEVICE_IRQn);
		arm_hardware_disable_handler(USB20_HOST0_OHCI_IRQn);
		arm_hardware_disable_handler(USB20_HOST0_EHCI_IRQn);

		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG_RST

#if 1//defined WITHUSBHW_EHCI
		CCU->USB_BGR_REG |= (UINT32_C(1) << (4 + ix));	// USBEHCI0_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (20 + ix));	// USBEHCI0_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (20 + ix));	// USBEHCI0_RST

		CCU->USB_BGR_REG |= (UINT32_C(1) << (0 + ix));	// USBOHCI0_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (16 + ix));	// USBOHCI0_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (16 + ix));	// USBOHCI0_RST
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 31);	// SCLK_GATING_OHCI0
#endif

		CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST
		CCU->USB0_CLK_REG = (CCU->USB0_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY0_RST
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0

		SetupHostUsbPhyc(USBPHYC0);

		arm_hardware_set_handler_system(USB20_HOST0_OHCI_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USB20_HOST0_EHCI_IRQn, USBH_EHCI_IRQHandler);
	}
	else if (WITHUSBHW_EHCI == USB20_HOST1_EHCI)
	{
		const unsigned ix = 1;
		// EHCI1/OHCI1
		arm_hardware_disable_handler(USB20_HOST1_OHCI_IRQn);
		arm_hardware_disable_handler(USB20_HOST1_EHCI_IRQn);

		CCU->USB_BGR_REG |= (UINT32_C(1) << (4 + ix));	// USBEHCI1_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (20 + ix));	// USBEHCI1_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (20 + ix));	// USBEHCI1_RST

		CCU->USB_BGR_REG |= (UINT32_C(1) << (0 + ix));	// USBOHCI1_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (16 + ix));	// USBOHCI1_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (16 + ix));	// USBOHCI1_RST

		CCU->USB1_CLK_REG |= (UINT32_C(1) << 31);	// SCLK_GATING_OHCI1

		CCU->USB1_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY1_RST
		CCU->USB1_CLK_REG = (CCU->USB1_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
		CCU->USB1_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY1_RST
		CCU->USB1_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY1

		SetupHostUsbPhyc(USBPHYC1);

		arm_hardware_set_handler_system(USB20_HOST1_OHCI_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USB20_HOST1_EHCI_IRQn, USBH_EHCI_IRQHandler);
	}
	else if (WITHUSBHW_EHCI == USB20_HOST2_EHCI)
	{
		const unsigned ix = 2;
		// EHCI2/OHCI2
		arm_hardware_disable_handler(USB20_HOST2_OHCI_IRQn);
		arm_hardware_disable_handler(USB20_HOST2_EHCI_IRQn);

#if defined WITHUSBHW_EHCI
		CCU->USB_BGR_REG |= (UINT32_C(1) << (4 + ix));	// USBEHCI2_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (20 + ix));	// USBEHCI2_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (20 + ix));	// USBEHCI2_RST
#endif
#if defined WITHUSBHW_OHCI
		CCU->USB_BGR_REG |= (UINT32_C(1) << (0 + ix));	// USBOHCI2_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (16 + ix));	// USBOHCI2_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (16 + ix));	// USBOHCI2_RST
		CCU->USB2_CLK_REG |= (UINT32_C(1) << 31);	// SCLK_GATING_OHCI2
#endif

		//CCU->USB2_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY2_RST
		CCU->USB2_CLK_REG = (CCU->USB2_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
		CCU->USB2_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY2_RST
		CCU->USB2_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY2

		SetupHostUsbPhyc(USBPHYC2);

		arm_hardware_set_handler_system(USB20_HOST2_OHCI_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USB20_HOST2_EHCI_IRQn, USBH_EHCI_IRQHandler);
	}
	else if (WITHUSBHW_EHCI == USB20_HOST3_EHCI)
	{
		const unsigned ix = 3;
		// EHCI3/OHCI3
		arm_hardware_disable_handler(USB20_HOST3_OHCI_IRQn);
		arm_hardware_disable_handler(USB20_HOST3_EHCI_IRQn);

#if defined WITHUSBHW_EHCI
		CCU->USB_BGR_REG |= (UINT32_C(1) << (4 + ix));	// USBEHCI3_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (20 + ix));	// USBEHCI3_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (20 + ix));	// USBEHCI3_RST
#endif
#if defined WITHUSBHW_OHCI
		CCU->USB_BGR_REG |= (UINT32_C(1) << (0 + ix));	// USBOHCI3_GATING
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << (16 + ix));	// USBOHCI3_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << (16 + ix));	// USBOHCI3_RST
		CCU->USB3_CLK_REG |= (UINT32_C(1) << 31);	// SCLK_GATING_OHCI3
#endif

		CCU->USB3_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY3_RST
		CCU->USB3_CLK_REG = (CCU->USB3_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
		CCU->USB3_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY3_RST
		CCU->USB3_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY3

		SetupHostUsbPhyc(USBPHYC3);

		arm_hardware_set_handler_system(USB20_HOST3_OHCI_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USB20_HOST3_EHCI_IRQn, USBH_EHCI_IRQHandler);
	}

#elif CPUSTYLE_A64

//	PRINTF("allwnr_a64_get_pll_hsic_freq()=%" PRIuFAST32 "\n", allwnr_a64_get_pll_hsic_freq());
//	PRINTF("allwnr_a64_get_mbus_freq()=%" PRIuFAST32 "\n", allwnr_a64_get_mbus_freq());
//	PRINTF("allwnr_a64_get_pll_ddr0_freq()=%" PRIuFAST64 "\n", allwnr_a64_get_pll_ddr0_freq());

	// xfel boot
	//	USBPHY_CFG_REG: 00000101
	//	BUS_CLK_GATING_REG0: 00800000
	//	BUS_SOFT_RST_REG0: 00800000

	CCU->USBPHY_CFG_REG = (CCU->USBPHY_CFG_REG & ~ (
			(UINT32_C(3) << 16) |	// SCLK_GATING_OHCI - 11:OTG-OHCI and OHCI0 Clock is ON
			(UINT32_C(1) << 11) |
			(UINT32_C(1) << 10) |
			(UINT32_C(1) << 2) |
			0)) |
		(UINT32_C(3) << 16) |	// SCLK_GATING_OHCI - 11:OTG-OHCI and OHCI0 Clock is ON
		//(UINT32_C(1) << 11) |	// SCLK_GATING_12M  Gating Special 12M Clock For HSIC
		//(UINT32_C(1) << 10) |	// SCLK_GATING_HSIC Gating Special Clock For HSIC
		(UINT32_C(1) << 2) |	// USBHSIC_RST
		0;

	const unsigned OHCIx_12M_SRC_SEL = 0u;	// 00: 12M divided from 48M, 01: 12M divided from 24M, 10: LOSC

	if ((void *) WITHUSBHW_EHCI == USBEHCI0)
	{
		//PRINTF("Enable USBEHCI0 clocks\n");
		ASSERT((void *) WITHUSBHW_EHCI == USBEHCI0);	/* host and usb-otg port */

		CCU->USBPHY_CFG_REG = (CCU->USBPHY_CFG_REG & ~ (
				(3u << 20) |	// OHCI0_12M_SRC_SEL
				(UINT32_C(1) << 8) |	// SCLK_GATING_USBPHY0 - xfel boot setup
				(UINT32_C(1) << 0) |	// USBPHY0_RST
				0)) |
			(OHCIx_12M_SRC_SEL << 20) |	// OHCI0_12M_SRC_SEL
			(UINT32_C(1) << 8) |	// SCLK_GATING_USBPHY0 - xfel boot setup
			(UINT32_C(1) << 0) |	// USBPHY0_RST - xfel boot setup
			0;

		CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 23);	// USB-OTG-Device_RST

		CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 28);	// USB-OTG-OHCI_GATING.
		CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 24);	// USB-OTG-EHCI_GATING.
		//CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 23);	// USB-OTG-Device_GATING.	- xfel boot setup

		CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 28);	// USB-OTG-OHCI_RST.
		CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 24);	// USB-OTG-EHCI_RST
		//CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 23);	// USB-OTG-Device_RST.	- xfel boot setup

		SetupHostUsbPhyc(USBPHY0);

		arm_hardware_set_handler_system(USBOHCI0_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USBEHCI0_IRQn, USBH_EHCI_IRQHandler);
	}
	else
	{
		//PRINTF("Enable USBEHCI1 clocks\n");
		ASSERT((void *) WITHUSBHW_EHCI == USBEHCI1);	/* host-only port */

		CCU->USBPHY_CFG_REG = (CCU->USBPHY_CFG_REG & ~ (
				(3u << 22) |	// OHCI1_12M_SRC_SEL
				(UINT32_C(1) << 9) |
				(UINT32_C(1) << 1) |
				0)) |
			(OHCIx_12M_SRC_SEL << 22) |	// OHCI1_12M_SRC_SEL
			(UINT32_C(1) << 9) |	// SCLK_GATING_USBPHY1
			(UINT32_C(1) << 1) |	// USBPHY1_RST
			0;

		CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 29);	// USBOHCI0_GATING.
		CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 25);	// USBEHCI0_GATING.

		CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 29);	// USB-OHCI0_RST.
		CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 25);	// USB-EHCI0_RST.

		SetupHostUsbPhyc(USBPHY1);

		arm_hardware_set_handler_system(USBOHCI1_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USBEHCI1_IRQn, USBH_EHCI_IRQHandler);
	}

#elif (CPUSTYLE_T113 || CPUSTYLE_F133)

	//PRINTF("From boot: allwnr_t113_get_peripll2x_freq=%" PRIuFAST32 "\n", allwnr_t113_get_peripll2x_freq());

	// DCXO24M -> PLL_PERI
	// 0, 1 - work. 2 - not work
	const unsigned ohci_src = 0x01u; 	// 00: 12M divided from 48 MHz 01: 12M divided from 24 MHz 10: RTC_32K
	if ((void *) WITHUSBHW_EHCI == USBEHCI0)
	{
		arm_hardware_disable_handler(USB0_EHCI_IRQn);
		arm_hardware_disable_handler(USB0_OHCI_IRQn);
		// Turn off USBOTG0
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG0_RST
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 8);	// USBOTG0_GATING

		CCU->USB_BGR_REG |= (UINT32_C(1) << 4);	// USBEHCI0_GATING
		CCU->USB_BGR_REG |= (UINT32_C(1) << 0);	// USBOHCI0_GATING

		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 20);	// USBEHCI0_RST
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 16);	// USBOHCI0_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << 20);	// USBEHCI0_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << 16);	// USBOHCI0_RST

		// Enable
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 31);	// USB0_CLKEN - Gating Special Clock For OHCI0
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY0_RSTN

		// OHCI0 12M Source Select
		CCU->USB0_CLK_REG = (CCU->USB0_CLK_REG & ~ (0x03u << 24)) |
			(ohci_src << 24) | 	// 00: 12M divided from 48 MHz 01: 12M divided from 24 MHz 10: RTC_32K
			0;

		USBOTG0->PHY_OTGCTL &= ~ (UINT32_C(1) << 0); 	// Host mode. Route phy0 to EHCI/OHCI

		arm_hardware_set_handler_system(USB0_OHCI_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USB0_EHCI_IRQn, USBH_EHCI_IRQHandler);

	}
	else if ((void *) WITHUSBHW_EHCI == USBEHCI1)
	{
		// "правильный" канал
		arm_hardware_disable_handler(USB1_EHCI_IRQn);
		arm_hardware_disable_handler(USB1_OHCI_IRQn);

		CCU->USB_BGR_REG |= (UINT32_C(1) << 5);	// USBEHCI1_GATING
		CCU->USB_BGR_REG |= (UINT32_C(1) << 1);	// USBOHCI1_GATING

		CCU->USB1_CLK_REG |= (UINT32_C(1) << 31);	// USB1_CLKEN Gating Special Clock For OHCI1
		CCU->USB1_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY1_RSTN

		// OHCI0 12M Source Select
		CCU->USB1_CLK_REG = (CCU->USB1_CLK_REG & ~ (0x03 << 24)) |
			(ohci_src << 24) | 	// 00: 12M divided from 48 MHz 01: 12M divided from 24 MHz 10: RTC_32K
			0;

		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 17);	// USBOHCI1_RST
		CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 21);	// USBEHCI1_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << 21);	// USBEHCI1_RST
		CCU->USB_BGR_REG |= (UINT32_C(1) << 17);	// USBOHCI1_RST
		arm_hardware_set_handler_system(USB1_OHCI_IRQn, USBH_OHCI_IRQHandler);
		arm_hardware_set_handler_system(USB1_EHCI_IRQn, USBH_EHCI_IRQHandler);

	}
	else
	{
		ASSERT(0);
	}

	if ((void *) WITHUSBHW_EHCI == USBEHCI0)
	{
		// USBPHY0

		// https://github.com/guanglun/r329-linux/blob/d6dced5dc9353fad5319ef5fb84e677e2b9a96b4/arch/arm64/boot/dts/allwinner/sun50i-r329.dtsi#L462
		//	/* A83T specific control bits for PHY0 */
		//	#define PHY_CTL_VBUSVLDEXT		BIT(5)
		//	#define PHY_CTL_SIDDQ			BIT(3)
		//	#define PHY_CTL_H3_SIDDQ		BIT(1)

		USBPHY0->USB_CTRL = 0x4300FC00;	// после запуска из QSPI было 0x40000000
		// Looks like 9.6.6.24 0x0810 PHY Control Register (Default Value: 0x0000_0008)
		//USB0_PHY->PHY_CTRL = 0x20;			// после запуска из QSPI было 0x00000008 а из загрузчика 0x00020
		USBPHY0->PHY_CTRL &= ~ (UINT32_C(1) << 3);		// PHY_CTL_SIDDQ
		USBPHY0->PHY_CTRL |= (UINT32_C(1) << 5);		// PHY_CTL_VBUSVLDEXT
		USBPHY0->USB_CTRL |= (UINT32_C(1) << 0);		// 1: Enable UTMI interface, disable ULPI interface


	}
	else if ((void *) WITHUSBHW_EHCI == USBEHCI1)
	{
		// "правильный" канал
		// USBPHY1

		USBPHY1->USB_CTRL |= (UINT32_C(1) << 0);	// 1: Enable UTMI interface, disable ULPI interface
		USBPHY1->USB_CTRL |=
				(UINT32_C(1) << 11) |	// 1: Use INCR16 when appropriate
				(UINT32_C(1) << 10) |	// 1: Use INCR8 when appropriate
				(UINT32_C(1) << 9) |	// 1: Use INCR4 when appropriate
				(UINT32_C(1) << 8) |	// 1: Start INCRx burst only on burst x-align address Note: This bit must enable if any bit of bit[11:9] is enabled
				0;

		USBPHY1->PHY_CTRL &= ~ (UINT32_C(1) << 3); 	// SIDDQ 0: Write 0 to enable phy
//		USBPHY1->USB_SPDCR = (USBPHY1->USB_SPDCR & ~ ((0x03u << 0) | 0) |
//			(0x02u << 0) |
//			0;

	}
	else
	{
		ASSERT(0);
	}


#elif CPUSTYLE_STM32MP1

	USBD_EHCI_INITIALIZE();
	RCC->MP_AHB6ENSETR = RCC_MP_AHB6ENSETR_USBHEN;
	(void) RCC->MP_AHB6ENSETR;
	RCC->MP_AHB6LPENSETR = RCC_MP_AHB6LPENSETR_USBHLPEN;
	(void) RCC->MP_AHB6LPENSETR;

	{
		/* SYSCFG clock enable */
		RCC->MP_APB3ENSETR = RCC_MP_APB3ENSETR_SYSCFGEN;
		(void) RCC->MP_APB3ENSETR;
		RCC->MP_APB3LPENSETR = RCC_MP_APB3LPENSETR_SYSCFGLPEN;
		(void) RCC->MP_APB3LPENSETR;
		/*
		 * Interconnect update : select master using the port 1.
		 * MCU interconnect (USBH) = AXI_M1, AXI_M2.
		 */
		//SYSCFG->ICNR |= SYSCFG_ICNR_AXI_M1;
		(void) SYSCFG->ICNR;
		//SYSCFG->ICNR |= SYSCFG_ICNR_AXI_M2;
		(void) SYSCFG->ICNR;
	}

	USB_HS_PHYCInit();

	arm_hardware_set_handler_system(USBH_OHCI_IRQn, USBH_OHCI_IRQHandler);
	arm_hardware_set_handler_system(USBH_EHCI_IRQn, USBH_EHCI_IRQHandler);

#elif CPUSTYLE_XC7Z

		XUSBPS_Registers * const USBx = EHCIxToUSBx(WITHUSBHW_EHCI);
		enum {  SRCSEL_SHIFT = 4 };
		const unsigned SRCSEL_MASK = (7u << SRCSEL_SHIFT);
		if (WITHUSBHW_EHCI == EHCI0)
		{
			enum { usbIX = 0 };
			//PRINTF("HAL_EHCI_MspInit: EHCI0\n");

			SCLR->SLCR_UNLOCK = 0x0000DF0DU;
			SCLR->APER_CLK_CTRL |= (UINT32_C(1) << (usbIX + 2));	// APER_CLK_CTRL.USB0_CPU_1XCLKACT

			SCLR->USB0_CLK_CTRL = (SCLR->USB0_CLK_CTRL & ~ SRCSEL_MASK) |
				(0x04uL << SRCSEL_SHIFT) |	// SRCSEL
				0;
			(void) SCLR->USB0_CLK_CTRL;

	#if WITHUSBHOST_HIGHSPEEDULPI
			ulpi_chip_initialize();
			ulpi_chip_sethost(1);
			TARGET_USBFS_VBUSON_SET(1);
			//ulpi_chip_debug();
	#endif /* WITHUSBHOST_HIGHSPEEDULPI */

			SCLR->USB_RST_CTRL |= (UINT32_C(1) << usbIX);
			(void) SCLR->USB_RST_CTRL;
			SCLR->USB_RST_CTRL &= ~ (UINT32_C(1) << usbIX);
			(void) SCLR->USB_RST_CTRL;

			//USBH_POSTRESET_INIT();

			arm_hardware_set_handler_system(USB0_IRQn, USBH_EHCI_IRQHandler);
		}
		else if (WITHUSBHW_EHCI == EHCI1)
		{
			enum { usbIX = 1 };
			//PRINTF("HAL_EHCI_MspInit: EHCI1\n");

			SCLR->SLCR_UNLOCK = 0x0000DF0DU;
			SCLR->APER_CLK_CTRL |= (UINT32_C(1) << (usbIX + 2));	// APER_CLK_CTRL.USB1_CPU_1XCLKACT

			SCLR->USB1_CLK_CTRL = (SCLR->USB1_CLK_CTRL & ~ SRCSEL_MASK) |
				(0x04uL << SRCSEL_SHIFT) |	// SRCSEL
				0;
			(void) SCLR->USB1_CLK_CTRL;

	#if WITHUSBHOST_HIGHSPEEDULPI
			ulpi_chip_initialize();
			ulpi_chip_sethost(1);
			TARGET_USBFS_VBUSON_SET(1);
			//ulpi_chip_debug();
	#endif /* WITHUSBHOST_HIGHSPEEDULPI */

			SCLR->USB_RST_CTRL |= (UINT32_C(1) << usbIX);
			(void) SCLR->USB_RST_CTRL;
			SCLR->USB_RST_CTRL &= ~ (UINT32_C(1) << usbIX);
			(void) SCLR->USB_RST_CTRL;

			//USBH_POSTRESET_INIT();

			arm_hardware_set_handler_system(USB1_IRQn, USBH_EHCI_IRQHandler);
		}
		else
		{
			ASSERT(0);
		}

#elif CPUSTYLE_A133
	#warning CPUSTYLE_A133 To be done

#elif CPUSTYLE_A733
	#warning CPUSTYLE_A733 To be done
	const unsigned ix = WITHUSBHW_EHCI_IX;	// 0 - EHCI0/OHCI0
	switch (ix)
	{
	case 0:
		//arm_hardware_disable_handler(USB0_DEVICE_IRQn);
		arm_hardware_disable_handler(USB0_EHCI_IRQn);
		arm_hardware_disable_handler(USB0_OHCI_IRQn);
		break;
	case 1:
		arm_hardware_disable_handler(USB1_EHCI_IRQn);
		arm_hardware_disable_handler(USB1_OHCI_IRQn);
		break;
	}

	{
		CCU->USB0_USB1_REF_CLK_REG |= (UINT32_C(1) << 31);
		CCU->USB2_BGR_REG |= (UINT32_C(1) << 16);	// USB2_RST
		CCU->USB2_U3_UTMI_CLK_REG |= (UINT32_C(1) << 31);
		//CCU->USB3_BGR_REG |= (UINT32_C(1) << 16);	// USB2_RST
	}
    // TODO: add enable clocks
	switch (ix)
	{
	case 0:
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 31);	// USB0_CLKEN
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USB0_PHY_RSTN

		CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 8);	// USB0_DEVICE_GATING.
		CCU->USB0_BGR_REG |= (UINT32_C(1) << 20);	// USB0_EHCI_RST
		CCU->USB0_BGR_REG |= (UINT32_C(1) << 4);	// USB0_EHCI_GATING
		CCU->USB0_BGR_REG |= (UINT32_C(1) << 16);	// USB0_OHCI_RST
		CCU->USB0_BGR_REG |= (UINT32_C(1) << 0);	// USB0_OHCI_GATING
		break;
	case 1:
		CCU->USB1_CLK_REG |= (UINT32_C(1) << 31);	// USB1_CLKEN
		CCU->USB1_CLK_REG |= (UINT32_C(1) << 30);	// USB1_PHY_RSTN

		CCU->USB1_BGR_REG |= (UINT32_C(1) << 20);	// USB1_EHCI_RST
		CCU->USB1_BGR_REG |= (UINT32_C(1) << 4);	// USB1_EHCI_GATING
		CCU->USB1_BGR_REG |= (UINT32_C(1) << 16);	// USB1_OHCI_RST
		CCU->USB1_BGR_REG |= (UINT32_C(1) << 0);	// USB1_OHCI_GATING
		break;
	}
    // TODO: add phy enable clocks
	//printhex32(USBPHYC1_BASE, USBPHYC1, 64);
	switch (ix)
	{
	case 0:
		break;
	case 1:
		printhex32_titled(USBPHYC1_BASE, USBPHYC1, 64, "USBPHYC1 before init");
		//	USBPHYC1 before init @ 0000000004200800:
		//	04200800: 00000000 00000101 00000000 00000000 00034818 00000000 063333D4 00000053
		//	04200820: 00240000 00000004 00000003 00000000 00400011 00000000 00000000 00000000
		//USBPHYC1->USB_CTRL |= (UINT32_C(1) << 0);	// ULPI_BYPASS
//		a733_usb1_phy_init();
//		printhex32_titled(USBPHYC1_BASE, USBPHYC1, 64, "USBPHYC1 after init v0");
		//USBPHYC0->HCI_PHY_CTRL = 	0x00034830;	// pffset=0x010
		//PRINTHEX32(* USBPHYC1);
		//	printhex32(USBPHYC1_BASE, USBPHYC1, 64);
		// work system
		//	0x0000000004200800: 0x00008b01 0x00000101 0x00000000 0x00000000
		//	0x0000000004200810: 0x00034810 0x00000000 0x063338c6 0x00000053
		//	0x0000000004200820: 0x00240000 0x00000008 0x00000003 0x00000000
		//	0x0000000004200830: 0x00400011 0x00000000 0x00000000 0x00000000

		//usbphyc1_init();
		sun60iw2_usb1_phy_init();
//		USBPHYC1->HCI_ICR =     	0x00008b00;	// pffset=0x000
//		local_delay_ms(10);
//		USBPHYC1->HCI_ICR =     	0x00008b01;	// pffset=0x000
//		local_delay_ms(10);
//		USBPHYC1->HCI_PHY_CTRL = 	0x00034810;	// pffset=0x010
//		local_delay_ms(10);
//
//		//* (volatile uint32_t *) (USBPHYC1_BASE + 0x010) = 0x00034810;
//		uint32_t val = * (volatile uint32_t *) (USBPHYC1_BASE + 0x010);
//		val &= ~(1u << 3);
//		* (volatile uint32_t *) (USBPHYC1_BASE + 0x010) = val;
//
//		local_delay_ms(10);
//
//		* (volatile uint32_t *) (USBPHYC1_BASE + 0x000) = 0x00008b01;
//		local_delay_ms(10);
//
//		//* (volatile uint32_t *) (USBPHYC1_BASE + 0x018) = 0x063338c6;
//		local_delay_ms(10);
//		* (volatile uint32_t *) (USBPHYC1_BASE + 0x024) = 0x00000008;
//

		/* 1. Снять только сброс MBUS у MSI_LITE2 (не трогая остальные биты и USB0) */
		writel(readl(0x020025A4u) | (1u << 17), 0x020025A4u);

		/* 2. Изолированный перезапуск только USB1 PHY (USB0 не затрагивается) */
		writel(readl(0x04200810u) & ~(1u << 3), 0x04200810u); /* SIDDQ = 0 */
		writel(0x80000000u, 0x02003308u);                     /* RST_USB_1_PHY_RSTN = 0, CLK_USB1 = 1 */
		local_delay_us(20);
		writel(0xC0000000u, 0x02003308u);                     /* RST_USB_1_PHY_RSTN = 1, CLK_USB1 = 1 */
		local_delay_us(50);

//		local_delay_ms(10);
		if (local_wait32mask(& USBPHYC1->HCI_PHY_STATUS, 0x08, 0x08, 100))
			TP();
		printhex32_titled(USBPHYC1_BASE, USBPHYC1, 64, "USBPHYC1 after init");
		// [    0.390663] sunxi-cadence-combophy 6c00000.serdes: Sub System Version v2.0.0
		//	upported - enabled, mode - V2i_plat-6b00000.phy:[INFO]: resistance calibration s
		//	ccess0.390949] sunxi:phy_sunxi_plat-6b00000.phy:[INFO]: phy provider register su
		//PRINTHEX32(* USB1_EHCI);
		break;
	}
	arm_hardware_set_handler_system(WITHUSBHW_EHCI_IRQ, USBH_EHCI_IRQHandler);
	arm_hardware_set_handler_system(WITHUSBHW_OHCI_IRQ, USBH_OHCI_IRQHandler);

#else

	#warning ohciehci_clk_init Not implemented for CPUSTYLE_xxxxx

#endif
#endif /* defined (WITHUSBHW_EHCI) || defined (WITHUSBHW_OHCI) */
}

#endif /* WITHUSBHW */

