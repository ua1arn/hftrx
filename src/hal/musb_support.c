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

#include "src/musb/musb_dev.h"

extern musb_dev_t g_musb_dev0;

static void usb_device_irq_handler(void)
{
	musb_irq_handler(& g_musb_dev0);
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
	//#warning CPUSTYLE_A733 To be done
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

	if (0)
	{
	    const uint32_t ahb_master_key = 0x010000FFu;
	    /* 1. Common gates and resets (leave USB0 device registers untouched) */
	    CCU->MSI_LITE2_BGR_REG |= (1u << 17) | (1u << 16) | (1u << 0);
	    CCU->AHB_MAT_CLK_GATING_REG =
	        (CCU->AHB_MAT_CLK_GATING_REG | (1u << 9)) | ahb_master_key;
	    CCU->USB0_USB1_REF_CLK_REG |= (1u << 31);
	}
	if (0)
	{
		volatile uint32_t *const syscfg_res = (volatile uint32_t *) 0x03000160u;

		//printhex32_titled(0x03000000, (void *) 0x03000000, 512, "baremetal 0x03000000 before");
		syscfg_res[0] = 0x00C83532u;
		syscfg_res[1] = 0x00C80000u;
		syscfg_res[2] = 0x00C80000u;
		syscfg_res[3] = 0x00000080u;
		//printhex32_titled(0x03000000, (void *) 0x03000000, 512, "baremetal 0x03000000 after init");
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
	    /* 2. Deassert EHCI1/OHCI1 resets, open bus gates and CLK_USB1; hold PHY1 reset */
	    CCU->USB1_BGR_REG |= (1u << 20) | (1u << 16);
	    CCU->USB1_BGR_REG |= (1u << 4)  | (1u << 0);
	    CCU->USB1_CLK_REG = (CCU->USB1_CLK_REG & ~(1u << 30)) | (1u << 31);
	    local_delay_us(10);

	    /* 3. Clear SIDDQ (bit 3) at 0x04200810, then pulse RST_USB_1_PHY_RSTN (bit 30) */
	    USBPHYC1->HCI_PHY_CTRL &= ~(1u << 3);
	    CCU->USB1_CLK_REG = (1u << 31);
	    local_delay_us(20);
	    CCU->USB1_CLK_REG = (1u << 31) | (1u << 30);
	    local_delay_us(50);
		break;
	}
    // TODO: add phy enable clocks
	//printhex32(USBPHYC1_BASE, USBPHYC1, 64);
	switch (ix)
	{
	case 0:
		break;
	case 1:

		//printhex32_titled(USBPHYC1_BASE, USBPHYC1, 64, "USBPHYC1 before init");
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

	    uint32_t val;



	    /* 4. Update low 12 bits at 0x04200818 (HCI_HSIC_CTRL in header) to 0x8C6 */
	    val = USBPHYC1->HCI_HSIC_CTRL;
	    val = (val & ~0x00000FFFu) | 0x000008C6u;
	    USBPHYC1->HCI_HSIC_CTRL = val;

	    /* 5. Enable sun60iw2 passby bits (15, 11 = INCR16, 9 = INCR4, 8 = INCRX_ALIGN, 0) */
	    USBPHYC1->HCI_ICR |= (1u << 15) | (1u << 11) | (1u << 9) | (1u << 8) | (1u << 0);
//	    USBPHYC1->HCI_ICR = 0x00008301;
//	    USBPHYC1->HCI_HSIC_CTRL = 0x063333D4;

	    if (local_wait32mask(&USBPHYC1->HCI_PHY_STATUS, 0x08u, 0x08u, 100))
	        TP();

	    //printhex32_titled(USBPHYC1_BASE, USBPHYC1, 64, "USBPHYC1 after init");

		// [    0.390663] sunxi-cadence-combophy 6c00000.serdes: Sub System Version v2.0.0
		//	upported - enabled, mode - V2i_plat-6b00000.phy:[INFO]: resistance calibration s
		//	ccess0.390949] sunxi:phy_sunxi_plat-6b00000.phy:[INFO]: phy provider register su
		//PRINTHEX32(* USB1_EHCI);
		break;
	}
	arm_hardware_set_handler_system(WITHUSBHW_EHCI_IRQ, USBH_EHCI_IRQHandler);
	arm_hardware_set_handler_system(WITHUSBHW_OHCI_IRQ, USBH_OHCI_IRQHandler);
	if (0)
	{
		CCU->SERDES_PHY_CFG_CLK_REG |= (UINT32_C(1) << 31);
		CCU->COMBPHY0_CLK_REG |= (UINT32_C(1) << 31);	// COMBPHY0_CLK_GATING.
		CCU->COMBPHY1_CLK_REG |= (UINT32_C(1) << 31);	// COMBPHY1_CLK_GATING.
		printhex32_titled(COMBPHY0_BASE, COMBPHY0, 4096, "COMBPHY0");
		printhex32_titled(COMBPHY1_BASE, COMBPHY1, 4096, "COMBPHY1");
//		printhex32_titled(0x06C01000, (void *) 0x06C01000, 4096, "0x06C01000");
//		printhex32_titled(0x06C02000, (void *) 0x06C02000, 4096, "0x06C02000");

	}
#else

	#warning ohciehci_clk_init Not implemented for CPUSTYLE_xxxxx

#endif
#endif /* defined (WITHUSBHW_EHCI) || defined (WITHUSBHW_OHCI) */
}

void musb_clk_init(void)
{
#if 0

#elif CPUSTYLE_T507

	//printhex32_titled(USB20_OTG_PHYC_BASE, USB20_OTG_PHYC, 64, "USB20_OTG_PHYC");
	//	USBPHYC0 @ 0000000005101800: (xfel)
	//	05101800: 00000000 00000001 00000000 00000000 00000008 00000000 023438E4 00000053
	//	05101820: 00240000 00000000 00000003 00000000 00010001 00000000 00000000 00000000
	//	USBPHYC0 @ 05101800: (sd boot)
	//	05101800: 00000000 00000001 00000000 00000000 00000008 00000000 023438E4 00000053
	//	05101820: 00240000 00000000 00000003 00000000 00010001 00000000 00000000 00000000
//
//	// Отличия в CCU
////	CCU->SMHC2_CLK_REG = 0;
////	CCU->SMHC_BGR_REG = 0;
//
//	CCU->USB0_CLK_REG |= 0x20000000;	// @0x0A70 was: 0x40000000
//
//	CCU->USB2_CLK_REG |= 0x60000000;	// WAS: 0 - USBPHY2RST, SCLK_GATING _USBPHY2
//	CCU->USB_BGR_REG |= 0x00400040; // WAS 01000100 - USBEHCI2_RST USBEHCI2_GATING

	{
		CCU->USB0_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0 @0x0A70 was: 0x40000000

		CCU->USB2_CLK_REG |= 0x60000000;	// WAS: 0 - USBPHY2RST, SCLK_GATING _USBPHY2
		CCU->USB_BGR_REG |= 0x00400040; // WAS 01000100 - USBEHCI2_RST USBEHCI2_GATING

		const unsigned OHCIx_12M_SRC_SEL = 1;	// OHCI3_12M_SRC_SEL 01: 12M divided from 24 MHz
		{
			// PHY2 enable - обязательно требуется для работы USBOTG
			CCU->USB2_CLK_REG = (CCU->USB2_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
			CCU->USB2_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY2_RST
			CCU->USB2_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY2
			SetupHostUsbPhyc(USBPHYC2); // обязательно требуется для работы USBOTG
		}
		//printhex32_titled(USBPHYC0_BASE, USBPHYC0, 64, "USBPHYC0");
		//	USBPHYC0 @ 0000000005101800: (XFEL)
		//	05101800: 00000000 00000001 00000000 00000000 00000008 00000000 023438E4 00000053
		//	05101820: 00240000 00000000 00000003 00000000 00010001 00000000 00000000 00000000
		//	USBPHYC0 @ 05101800: (SD BOOT)
		//	05101800: 00000000 00000001 00000000 00000000 00000008 00000000 023438E4 00000053
		//	05101820: 00240000 00000000 00000003 00000000 00010001 00000000 00000000 00000000
		if (1)
		{
			// PHY0 enable
			//CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST
			CCU->USB0_CLK_REG = (CCU->USB0_CLK_REG & ~ (UINT32_C(0x03) << 24)) | (OHCIx_12M_SRC_SEL << 24);
			CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY0_RST
			CCU->USB0_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0

			//SetupHostUsbPhyc(USBPHYC0);
		}

	}
	arm_hardware_disable_handler(USB20_HOST0_OHCI_IRQn);
	arm_hardware_disable_handler(USB20_HOST0_EHCI_IRQn);
	arm_hardware_disable_handler(USB20_OTG_DEVICE_IRQn);

	CCU->USB_BGR_REG |= (UINT32_C(1) << 8);	// USBOTG_GATING
	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG_RST
	CCU->USB_BGR_REG |= (UINT32_C(1) << 24);	// USBOTG_RST

	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 31);	// SCLK_GATING_OHCI0
	//CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST
	CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY0_RST

	//USB20_OTG_PHYC->USB_CTRL = UINT32_C(0x4300CC01);	// младший бит не влияет... вообще ничего не влияет
	//USBPHYC0->USB_CTRL =  UINT32_C(0x4300CC00);	// влияет!

	arm_hardware_set_handler_system(USB20_OTG_DEVICE_IRQn, usb_device_irq_handler);


	// Work
	//	USB20_OTG_PHYC_BASE:
	//	05100400  4300CC00 00000000 00000000 00000000 00000022 00000000 023438E4 00000000
	//	05100420  00000001 00000008 00000000 00000000 00000000 00000000 00000000 00000000
	//	05100440  00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
	//	05100460  00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
	// bad
	//	USB20_OTG_PHYC_BASE:
	//	05100400  40000000 00000000 00000000 00000000 00000002 00000000 023438E4 00000000
	//	05100420  00000001 00000004 00000000 00000000 00000000 00000000 00000000 00000000
	//	05100440  00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
	//	05100460  00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
	USB20_OTG_PHYC->USB_CTRL = 0x4300CC00;
	USB20_OTG_PHYC->PHY_CTRL = 0x00000022;
	USB20_OTG_PHYC->HSIC_PHY_tune3 = 0x00000008;

//	PRINTF("USB20_OTG_PHYC_BASE:\n");
//	printhex32(USB20_OTG_PHYC_BASE, USB20_OTG_PHYC, 128);
//	PRINTF("USBPHYC0:\n");
//	printhex32(USBPHYC0_BASE, USBPHYC0, 128);

//	PRINTF("CCU:\n");
//	printhex32(CCU_BASE, CCU, sizeof * CCU);

#elif CPUSTYLE_A64

	//	Allwinner USB DRD support (musb_otg)
	//
	//	Allwinner USB DRD is based on the Mentor USB OTG controller, with a
	//	different register layout and a few missing registers.
	// Turn off EHCI0
//	PRINTF("1 HAL_PCD_MspInit: USBx->PHY_CTRL=%08lX\n", USBx->PHY_CTRL);
//	PRINTF("1 HAL_PCD_MspInit: USBx->USB_CTRL=%08lX\n", USBx->USB_CTRL);
//	PRINTF("1 HAL_PCD_MspInit: CCU->USB0_CLK_REG=%08lX\n", CCU->USB0_CLK_REG);

    arm_hardware_disable_handler(USBOTG0_IRQn);
    arm_hardware_disable_handler(USBEHCI0_IRQn);
    arm_hardware_disable_handler(USBOHCI0_IRQn);

//    PRINTF("USBPHY_CFG_REG = %08X\n", CCU->USBPHY_CFG_REG);

    CCU->USBPHY_CFG_REG &= ~ (1u << 8);	// SCLK_GATING_USBPHY0
    CCU->USBPHY_CFG_REG &= ~ (1u << 0);	// USBPHY0_RST
	// Turn on USBOTG0
    CCU->USBPHY_CFG_REG |= (1u << 8);	// SCLK_GATING_USBPHY0
    CCU->USBPHY_CFG_REG |= (1u << 0);	// USBPHY0_RST

    //CCU->USBPHY_CFG_REG |= (1u << 2);	// USBHSIC_RST ???

	CCU->BUS_SOFT_RST_REG0 &= ~ (1u << 29);	// USB-OHCI0_RST.
	CCU->BUS_SOFT_RST_REG0 &= ~ (1u << 25);	// USB-EHCI0_RST.

	CCU->BUS_CLK_GATING_REG0 &= ~ (1u << 29);	// USBOHCI0_GATING.
	CCU->BUS_CLK_GATING_REG0 &= ~ (1u << 25);	// USBEHCI0_GATING.

	CCU->BUS_CLK_GATING_REG0 |= (1u << 23);	// USB-OTG-Device_GATING.
	CCU->BUS_SOFT_RST_REG0 |= (1u << 23);	// USB-OTG-Device_RST.


	arm_hardware_set_handler_system(USBOTG0_IRQn, usb_device_irq_handler);

	// https://github.com/abmwine/FreeBSD-src/blob/86cb59de6f4c60abd0ea3695ebe8fac26ff0af44/sys/dev/usb/controller/musb_otg_allwinner.c
	// https://github.com/abmwine/FreeBSD-src/blob/86cb59de6f4c60abd0ea3695ebe8fac26ff0af44/sys/dev/usb/controller/musb_otg.c

	// https://github.com/guanglun/r329-linux/blob/d6dced5dc9353fad5319ef5fb84e677e2b9a96b4/arch/arm64/boot/dts/allwinner/sun50i-r329.dtsi#L462
	//	/* A83T specific control bits for PHY0 */
	//	#define PHY_CTL_VBUSVLDEXT		BIT(5)
	//	#define PHY_CTL_SIDDQ			BIT(3)
	//	#define PHY_CTL_H3_SIDDQ		BIT(1)

//	USBOTG0->PHY_OTGCTL |= (1uL << 0); 	// Device mode. Route phy0 to OTG0
//
//	USBOTG0->USB_ISCR = 0;//0x4300FC00;	// после запуска из QSPI было 0x40000000
//	// Looks like 9.6.6.24 0x0810 PHY Control Register (Default Value: 0x0000_0008)
//	//USB0_PHY->PHY_CTRL = 0x20;		// после запуска из QSPI было 0x00000008 а из загрузчика 0x00020
//	USBOTG0->PHY_CTRL &= ~ (1uL << 3);	// PHY_CTL_SIDDQ
//	USBOTG0->PHY_CTRL |= (1uL << 5);	// PHY_CTL_VBUSVLDEXT
//    PRINTF("USBPHY_CFG_REG = %08X\n", CCU->USBPHY_CFG_REG);

#elif CPUSTYLE_T113 || CPUSTYLE_F133
	//	Allwinner USB DRD support (musb_otg)
	//
	//	Allwinner USB DRD is based on the Mentor USB OTG controller, with a
	//	different register layout and a few missing registers.
	// Turn off EHCI0
//	PRINTF("1 HAL_PCD_MspInit: USBx->PHY_CTRL=%08lX\n", USBx->PHY_CTRL);
//	PRINTF("1 HAL_PCD_MspInit: USBx->USB_CTRL=%08lX\n", USBx->USB_CTRL);
//	PRINTF("1 HAL_PCD_MspInit: CCU->USB0_CLK_REG=%08lX\n", CCU->USB0_CLK_REG);

    arm_hardware_disable_handler(USB0_DEVICE_IRQn);
    arm_hardware_disable_handler(USB0_EHCI_IRQn);
    arm_hardware_disable_handler(USB0_OHCI_IRQn);

	CCU->USB_BGR_REG &= ~ (1uL << 16);	// USBOHCI0_RST
	CCU->USB_BGR_REG &= ~ (1uL << 20);	// USBEHCI0_RST
	CCU->USB_BGR_REG &= ~ (1uL << 24);	// USBOTG0_RST

	CCU->USB_BGR_REG &= ~ (1uL << 0);	// USBOHCI0_GATING
	CCU->USB_BGR_REG &= ~ (1uL << 4);	// USBEHCI0_GATING

	// Turn on USBOTG0
	CCU->USB_BGR_REG |= (1uL << 8);	// USBOTG0_GATING
	CCU->USB_BGR_REG &= ~ (1uL << 24);	// USBOTG0_RST Assert
	CCU->USB_BGR_REG |= (1uL << 24);	// USBOTG0_RST De-assert

	// Enable
	CCU->USB0_CLK_REG &= ~ (1uL << 31);	// USB0_CLKEN - Gating Special Clock For OHCI0 0: Clock is OFF

	CCU->USB0_CLK_REG &= ~ (1uL << 30);	// USBPHY0_RSTN Assert
	CCU->USB0_CLK_REG |= (1uL << 30);	// USBPHY0_RSTN De-assert

	// https://github.com/abmwine/FreeBSD-src/blob/86cb59de6f4c60abd0ea3695ebe8fac26ff0af44/sys/dev/usb/controller/musb_otg_allwinner.c
	// https://github.com/abmwine/FreeBSD-src/blob/86cb59de6f4c60abd0ea3695ebe8fac26ff0af44/sys/dev/usb/controller/musb_otg.c
	// work system (boot via XFEL):
	//	04100400: 4300FC00 00000000 00000000 00000000 00000020 00000000 023438E4 00000000
	//	04100420: 00000001 00000000 00000000 00000000 00000000 00000000 00000000 00000000
	//	04100440: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
	// https://github.com/guanglun/r329-linux/blob/d6dced5dc9353fad5319ef5fb84e677e2b9a96b4/arch/arm64/boot/dts/allwinner/sun50i-r329.dtsi#L462
	//	/* A83T specific control bits for PHY0 */
	//	#define PHY_CTL_VBUSVLDEXT		BIT(5)
	//	#define PHY_CTL_SIDDQ			BIT(3)
	//	#define PHY_CTL_H3_SIDDQ		BIT(1)

	USBOTG0->PHY_OTGCTL |= (1uL << 0); 	// Device mode. Route phy0 to OTG0

	USBOTG0->USB_ISCR = 0x4300FC00;	// после запуска из QSPI было 0x40000000
	// Looks like 9.6.6.24 0x0810 PHY Control Register (Default Value: 0x0000_0008)
	//USB0_PHY->PHY_CTRL = 0x20;		// после запуска из QSPI было 0x00000008 а из загрузчика 0x00020
	USBOTG0->PHY_CTRL &= ~ (1uL << 3);	// PHY_CTL_SIDDQ
	USBOTG0->PHY_CTRL |= (1uL << 5);	// PHY_CTL_VBUSVLDEXT

	arm_hardware_set_handler_system(USB0_DEVICE_IRQn, usb_device_irq_handler);

#elif CPUSTYLE_V3S
	//	Allwinner USB DRD support (musb_otg)
	#warning HAL_PCD_MspInit should be implemented

	arm_hardware_disable_handler(USB_DEVICE_IRQn);
	arm_hardware_disable_handler(USB_EHCI_IRQn);
	arm_hardware_disable_handler(USB_OHCI_IRQn);

//	CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 29);	// USBOHCI_GATING
//	CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 26);	// USBEHCI_GATING
	CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 24);	// USB OTG_Device_GATING.

//	CCU->USBPHY_CFG_REG |= (UINT32_C(1) << 16);	// SCLK_GATING_OHCI0
//	CCU->USBPHY_CFG_REG |= (UINT32_C(1) << 8);	// SCLK_GATING_USBPHY0
	CCU->USBPHY_CFG_REG |= (UINT32_C(1) << 0);	// USBPHY0_RST

//	CCU->DRAM_CLK_GATING_REG |= (UINT32_C(1) << 18);	// USB_OHCI_DCLK_GATING
//	CCU->DRAM_CLK_GATING_REG |= (UINT32_C(1) << 17);	// USB_EHCI_DCLK_GATING

//	CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 29);	// USBOHCI_RST
//	CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 26);	// USBEHCI_RST
	CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 24);	// USB_OTG_Device_RST

	// By Ozerot:
	// Исправлено:
	CCU->USBPHY_CFG = 0x101;
	// И добавлено:
	USB->PHY_OTGCTL = 1;

	//	HCI:
	//	01C1A800: 00000000 00000001 00000000 00000000 00000002 00000000 023438E4 00000053
	//	01C1A820: 00240000 00000000

	PRINTF("HCI:\n");
	printhex32(USBPHY_BASE, USBPHY, sizeof * USBPHY);

	arm_hardware_set_handler_system(USB_DEVICE_IRQn, usb_device_irq_handler);

#elif CPUSTYLE_A133
	#warning CPUSTYLE_A133 should be handled

    arm_hardware_disable_handler(USB20_OTG_DEVICE_IRQn);
    arm_hardware_disable_handler(USB20_HOST0_EHCI_IRQn);
    arm_hardware_disable_handler(USB20_HOST0_OHCI_IRQn);

	CCU->USB_BGR_REG |= (UINT32_C(1) << 24);	// USBOTG0_RST
	CCU->USB_BGR_REG |= (UINT32_C(1) << 8);	// USBOTG0_GATING

	CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY0_RST
	CCU->USB0_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0

	arm_hardware_set_handler_system(USB20_OTG_DEVICE_IRQn, usb_device_irq_handler);

#elif CPUSTYLE_A733
	//#warning CPUSTYLE_A733 To be done

    arm_hardware_disable_handler(USB0_DEVICE_IRQn);
    arm_hardware_disable_handler(USB0_EHCI_IRQn);
    arm_hardware_disable_handler(USB0_OHCI_IRQn);

	CCU->USB0_USB1_REF_CLK_REG |= (UINT32_C(1) << 31);

	CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 20);	// USB0_EHCI_RST
	CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 16);	// USB0_OHCI_RST

	CCU->USB0_BGR_REG |= (UINT32_C(1) << 24);	// USB0_DEVICE_RST
	CCU->USB0_BGR_REG |= (UINT32_C(1) << 8);	// USB0_DEVICE_GATING

	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 31);	// USB0_CLKEN Gating Clock for USB0 HOST OHCI
	CCU->USB0_CLK_REG |= (UINT32_C(1) << 30);	// USBPHY0_RST
	CCU->USB0_CLK_REG |= (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0

	arm_hardware_set_handler_system(USB0_DEVICE_IRQn, usb_device_irq_handler);

	//PRINTHEX32(* USBPHYC0);
	USBPHYC0->HCI_ICR = 		0x4300CC00;	// offset=0x000
	USBPHYC0->HCI_PHY_CTRL = 	0x00034830;	// pffset=0x010
//  work
//	04100C00: 4300CC00 00000000 00000000 00000000 00034830 00000000 063333D4 00000000
//	04100C20: 00000001 00000008 00000000 00000000 00000000 00000000 00000000 00000000

// cold sd boot:
//	04100C00: 40000000 00000000 00000000 00000000 00034818 00000000 063333D4 00000000
//	04100C20: 00000001 00000004 00000000 00000000 00000000 00000000 00000000 00000000
	//printhex32(0x04100800, (void *) 0x04100800, 4096);
	if (local_wait32mask(& USBPHYC0->HCI_PHY_STATUS, 0x08, 0x08, 100))
		TP();
	//printhex32(USBPHYC0_BASE, USBPHYC0, 64);

#else
#error Unsupported CPU
#endif
}

void musb_clk_deinit(void)
{
#if 0
#elif CPUSTYLE_T507

	arm_hardware_disable_handler(USB20_OTG_DEVICE_IRQn);

	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG_RST
	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 8);	// USBOTG_GATING

	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST

#elif CPUSTYLE_A64

	arm_hardware_disable_handler(USBOTG0_IRQn);

	CCU->BUS_SOFT_RST_REG0 &= ~ (1u << 23);	// USB-OTG-Device_RST.
	CCU->BUS_CLK_GATING_REG0 &= ~ (1u << 23);	// USB-OTG-Device_GATING.
    CCU->USBPHY_CFG_REG &= ~ (1u << 0);	// USBPHY0_RST
    CCU->USBPHY_CFG_REG &= ~ (1u << 8);	// SCLK_GATING_USBPHY0

#elif CPUSTYLE_T113 || CPUSTYLE_F133

	arm_hardware_disable_handler(USB0_DEVICE_IRQn);

	// Turn on USBOTG0
	CCU->USB_BGR_REG &= ~ (1uL << 24);	// USBOTG0_RST Assert
	CCU->USB_BGR_REG &= ~ (1uL << 8);	// USBOTG0_GATING
	CCU->USB0_CLK_REG &= ~ (1uL << 30);	// USBPHY0_RSTN

#elif CPUSTYLE_V3S
	//	Allwinner USB DRD support (musb_otg)

	CCU->USBPHY_CFG_REG &= ~ (UINT32_C(1) << 0);	// USBPHY0_RST
	CCU->BUS_SOFT_RST_REG0 &= ~ (UINT32_C(1) << 24);	// USB_OTG_Device_RST
	CCU->BUS_CLK_GATING_REG0 &= ~ (UINT32_C(1) << 24);	// USB OTG_Device_GATING.

	arm_hardware_disable_handler(USB_DEVICE_IRQn);

#elif CPUSTYLE_A133
	#warning CPUSTYLE_A133 should be handled
	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 8);	// USBOTG0_GATING

	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST
	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0
	CCU->USB_BGR_REG &= ~ (UINT32_C(1) << 24);	// USBOTG0_RST

	arm_hardware_disable_handler(USB20_OTG_DEVICE_IRQn);

#elif CPUSTYLE_A733
	//#warning CPUSTYLE_A733 To be done

    arm_hardware_disable_handler(USB0_DEVICE_IRQn);
    arm_hardware_disable_handler(USB0_EHCI_IRQn);
    arm_hardware_disable_handler(USB0_OHCI_IRQn);

	CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 20);	// USB0_EHCI_RST
	CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 16);	// USB0_OHCI_RST

	CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 24);	// USB0_DEVICE_RST
	CCU->USB0_BGR_REG &= ~ (UINT32_C(1) << 8);	// USB0_DEVICE_GATING

	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 31);	// USB0_CLKEN Gating Clock for USB0 HOST OHCI
	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 30);	// USBPHY0_RST
	CCU->USB0_CLK_REG &= ~ (UINT32_C(1) << 29);	// SCLK_GATING_USBPHY0
#else
#error Unsupported CPU
#endif
}


#endif /* WITHUSBHW */

