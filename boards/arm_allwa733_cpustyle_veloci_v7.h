/* $Id$ */
/* board-specific CPU attached signals */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

// Трансивер с DSP обработкой "Веорсираптор" на процессоре Allwinner T507
// Rrfboard_v7.pcb Allwinner A733, 2xUSB, NAU8822L и FPGA EP4CE22E22I7N
// HelperBoard A733 Core Board

#ifndef ARM_ALW_A733_CPU_VELOCI_V7_H_INCLUDED
#define ARM_ALW_A733_CPU_VELOCI_V7_H_INCLUDED 1

#define WITHSPI16BIT	1	/* возможно использование 16-ти битных слов при обмене по SPI */
#define WITHSPI32BIT	1	/* возможно использование 32-ти битных слов при обмене по SPI */
#define WITHSPIHW 		1	/* Использование аппаратного контроллера SPI */

//#define WIHSPIDFSW	1	/* программное обслуживание DATA FLASH */
//#define WIHSPIDFOVERSPI 1	/* Для работы используется один из обычных каналов SPI */
//#define WIHSPIDFHW		1	/* аппаратное обслуживание DATA FLASH */
//#define WIHSPIDFHW2BIT	1	/* аппаратное обслуживание DATA FLASH с поддержкой QSPI подключения по 2-м проводам */
//#define WIHSPIDFHW4BIT	1	/* аппаратное обслуживание DATA FLASH с поддержкой QSPI подключения по 4-м проводам */

//#define WITHDMA2DHW		1	/* Использование DMA2D для формирования изображений	- у STM32MP1 его нет */

#define DMABUFCLUSTER 	7    // Прерывания по приему от IF CODEC или FPGA RX должны происходить не реже 1 раз в милисекунду (чтобы USB работать могло) */
#define DMABUFSCALE		1    // внутрений параметр, указывает, на сколько реже будут происходить прерывания по обмену буфрами от остальны каналов по отношению к приему от FPGA

#if WITHDEBUG
	#define WITHDEBUG_UART0	1
	#define WITHUART0HW	1		/* отлдочный порт */
#endif /* WITHDEBUG */

//#define WITHUART2HW_FIFO	1	/* испольование FIFO */
#define WITHUART2HW	1		/* mini din8	*/
//#define WITHCAT_UART2 1

#if WITHMGLOOP
	#define WITHMGLOOP_UART2 1
	#define WITHCAT_CDC		1	/* использовать виртуальный последовательный порт на USB соединении */
#else /* WITHMGLOOP */
	#define WITHCAT_MUX 1		/* переключаемый USB UAC или UART канал управления. */
#endif /* WITHMGLOOP */

// OHCI at USB1HSFSP2_BASE
////#define WITHUSBHW_OHCI ((struct ohci_registers *) USB1HSFSP2_BASE)


#if 1//WITHISBOOTLOADER

	#define WITHSDRAM_AXP318	1	/* PL0 PMU-SCK, PL1 PMU-SDA, AXP318 power management chip */

	#define PMIC_I2C_W (0x36 << 1)	// 7bit: 0x36/0x37
	#define PMIC_I2C_R (PMIC_I2C_W | 0x01)

	int board_helperboard_a733_axp318w_initialize(void);

	/* Контроллер питания AXP313 */
	#define BOARD_PMIC_INITIALIZE() do { \
		board_helperboard_a733_axp318w_initialize(); \
	} while (0)
#endif /* WITHISBOOTLOADER */

#if WITHISBOOTLOADER

	#define WITHSDRAMHW	1		/* В процессоре есть внешняя память */

	#define BOARD_CONFIG_DRAM_TYPE SUNXI_DRAM_TYPE_LPDDR5
	#define CONFIG_DRAM_CLK 2400
	#define CONFIG_SUNXI_DRAM_A733_LPDDR5 1

	// szbaijie HelperBoard 1.2 with LPDDR4
	#define xBOARD_DDR_PHY_INIT_DATA \
		0x02, 0x00, 0x17, 0x05, 0x04, 0x19, 0x06, 0x07, \
		0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, \
		0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x01, \
		0x18, 0x03, 0x1a


	// Also need WITHUSESDCARD
	#define WITHSDHCHW	1		/* Hardware SD HOST CONTROLLER */
	#define WITHSDHC0HW	1		/* TF CARD */
	//#define WITHSDHC1HW	1		/* SDIO */
	//#define WITHSDHC2HW	1		/* EMMC */

	//#define WITHLTDCHW		1	/* Наличие контроллера дисплея с framebuffer-ом */
	//#define WITHGPUHW	1	/* Graphic processor unit */
	#define WITHUSBHW	1	/* Используется встроенная в процессор поддержка USB */

	#define WITHUSBHW_DEVICE	USB0_DEVICE	/* на этом устройстве поддерживается функциональность DEVICE	*/
	#define WITHUSBDEV_VBUSSENSE	1		/* используется предопределенный вывод OTG_VBUS */
	#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
	//#define WITHUSBDEV_HIGHSPEEDULPI	1	// ULPI
	#define WITHUSBDEV_HIGHSPEEDPHYC	1	// UTMI -> USB0_DP & USB0_DM
	//#define WITHUSBDEV_DMAENABLE 1
	#if WITHFUSBDFS
	//#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
	#elif WITHFUSBDHS
	#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
	#else
	#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
	#endif
	//#define WITHUSBDEV_HIGHSPEEDULPI	1	// ULPI
	#define WITHUSBDEV_HIGHSPEEDPHYC	1	// UTMI -> USB0_DP & USB0_DM
	//#define WITHUSBDEV_DMAENABLE 1

	//#define WITHUSBHW_EHCI		USB1_EHCI
	//#define WITHUSBHW_EHCI_IRQ	USB1_EHCI_IRQn
	//#define WITHUSBHW_EHCI_IX	1
	//
	//#define WITHUSBHW_OHCI		USB1_OHCI
	//#define WITHUSBHW_OHCI_IRQ	USB1_OHCI_IRQn
	//#define WITHUSBHW_OHCI_IX	1

	#define WITHUSBHOST_HIGHSPEEDPHYC	1	// UTMI -> USB1_DP & USB1_DM
	#define WITHEHCIHW_EHCIPORT 0	// 0 - use 1st PHY port
	#define WITHOHCIHW_OHCIPORT 0


	#define WITHCAT_CDC		1	/* использовать виртуальный последовательный порт на USB соединении */
	#define WITHMODEM_CDC	1

	//#define WITHUSBUAC		1	/* использовать виртуальную звуковую плату на USB соединении */
	//#define WITHUSBUACIN2		1	/* формируются три канала передачи звука */
	//#define WITHUABUACOUTAUDIO48MONO	1	/* для уменьшения размера буферов в endpoints */

	#define WITHUSBCDCACM		1	/* ACM использовать виртуальный последовательный порт на USB соединении */
	#define WITHUSBCDCACM_N	2	/* количество виртуальных последовательных портов */

	//#define WITHUSBHID	1	/* HID использовать Human Interface Device на USB соединении */
	//#define WITHUSBDFU	1	/* DFU USB Device Firmware Upgrade support */

	//#define WITHUSBWCID	1

	//#define WITHLWIP 1
	//#define WITHUSBCDCEEM	1	/* EEM использовать Ethernet Emulation Model на USB соединении */
	//#define WITHUSBCDCECM	1	/* ECM использовать Ethernet Control Model на USB соединении */
	//#define WITHUSBRNDIS	1	/* RNDIS использовать Remote NDIS на USB соединении */

#else /* WITHISBOOTLOADER */

	#define WITHTWIHW 	1	/* Использование аппаратного контроллера TWI (I2C) */


	//#define WITHETHHW 1	/* Hardware Ethernet controller */

	// Also need WITHUSESDCARD
	#define WITHSDHCHW	1		/* Hardware SD HOST CONTROLLER */
	#define WITHSDHC0HW	1		/* TF CARD */
	//#define WITHSDHC1HW	1		/* SDIO */
	//#define WITHSDHC2HW	1		/* EMMC */

	//#define WITHDCDCFREQCTL	1		// Имеется управление частотой преобразователей блока питания
	#define WITHBLPWMCTL	1		// Имеется управление яркостью подсветки дисплея через PWM

#if ! LCDMODE_DUMMY
	#define WITHMDMAHW		1	/* Использование G2D для формирования изображений */
	#define WITHLTDCHW		1	/* Наличие контроллера дисплея с framebuffer-ом */
	#define WITHFLATLINK 1	/* Работа с TFT панелью через интерфйс LVDS	*/
	//#define WITHGPUHW	1	/* Graphic processor unit - Mali G31 MP2 (Panfrost)*/
	//#define WITHHDMITVHW 1	/* HDMI hardware output */
	//#define WITHLTDCHWVBLANKIRQ 1	/* Смена framebuffer по прерыванию */
	#define TARGETCPU_OVRT_VBLANK 	(1u << 4)		// CPU #0 - отличающийся от CPU для телеграфного ключа
	#define WITHLTDCHWVBLANKIRQ_CPU TARGETCPU_OVRT_VBLANK	/* CPU отличающийся от CPU для телеграфного ключа */
#endif

	#if WITHINTEGRATEDDSP

		#define WITHFPGAPIPE_CODEC1 1	/* Интерфейс к FPGA, транзитом в аудио кодек через I2S0 */
		#define WITHFPGAPIPE_RTS96 WITHRTS96	/* в том же фрейме идут квадратуры RTS96 */
		#define WITHFPGAPIPE_RTS192 WITHRTS192	/* в том же фрейме идут квадратуры RTS192 */
		#define WITHFPGAPIPE_NCORX0 1	/* управление частотой приемника 1 */
		#define WITHFPGAPIPE_NCORX1 1	/* управление частотой приемника 2 */
		#define WITHFPGAPIPE_NCORTS 1	/* управление частотой приемника панорамы */
		#define WITHFPGAPIPE_FPGASTATUS 1	/* получение состояния от FPGA через I2S канал */

		#define WITHI2S0HW	1	/* I2S0 - 16-ти канальный канал обмена с FPGA */
		#define WITHI2S1HW	(1 && WITHHDMITVHW)	/* Использование I2S1 - звук через HDMI */
		//#define WITHI2S2HW	1	/* Использование I2S2 - FPGA или IF codec	*/

//		#define WITHAPBIFMAP_RX 0, 1, 1, 2	// Используемые каналы AHUB_APBIF_RX для I2S0, I2S1, I2S2, I2S3.
//		#define WITHAPBIFMAP_TX 0, 1, 1, 2	// Используемые каналы AHUB_APBIF_TX для I2S0, I2S1, I2S2, I2S3.

		//#define HARDWARE_I2S0HW_USEDMA 0	// test

		//#define WITHCODEC1_WHBLOCK_DUPLEX_MASTER	1	/* встороенный в процессор кодек */
		//#define WITHFPGAIF_I2S0_DUPLEX_MASTER	1		/* Обмен с FPGA через I2S0 */
		//#define WITHCODEC1_I2S1_DUPLEX_MASTER	1		/* Обмен с аудиокодеком через I2S1 */
		//#define WITHFPGAIF_I2S2_DUPLEX_MASTER	1		/* Обмен с FPGA через I2S2 */
		#define WITHFPGAIF_I2S0_DUPLEX_SLAVE	1		/* Обмен с FPGA через I2S0 */
		//#define WITHCODEC1_I2S1_DUPLEX_SLAVE	1		/* Обмен с аудиокодеком через I2S1 */
		//#define WITHFPGAIF_I2S2_DUPLEX_SLAVE	1		/* Обмен с FPGA через I2S2 */
		#define WITHCODEC2_HDMI_DUPLEX_MASTER	(1 && WITHHDMITVHW)		/* Канал выдачи в HDMI */
	#endif /* WITHINTEGRATEDDSP */

	#define WITHUSBHW	1	/* Используется встроенная в процессор поддержка USB */

	#define WITHUSBHW_DEVICE	USB0_DEVICE	/* на этом устройстве поддерживается функциональность DEVICE	*/
	#define WITHUSBDEV_VBUSSENSE	1		/* используется предопределенный вывод OTG_VBUS */
	#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
	//#define WITHUSBDEV_HIGHSPEEDULPI	1	// ULPI
	#define WITHUSBDEV_HIGHSPEEDPHYC	1	// UTMI -> USB0_DP & USB0_DM
	//#define WITHUSBDEV_DMAENABLE 1
#if WITHFUSBDFS
	//#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
#elif WITHFUSBDHS
	#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
#else
	#define WITHUSBDEV_HSDESC	1			/* Требуется формировать дескрипторы как для HIGH SPEED */
#endif
	//#define WITHUSBDEV_HIGHSPEEDULPI	1	// ULPI
	#define WITHUSBDEV_HIGHSPEEDPHYC	1	// UTMI -> USB0_DP & USB0_DM
	//#define WITHUSBDEV_DMAENABLE 1

//	#define WITHUSBHW_HOST		USBOTG0
//	#define WITHUSBDEV_HIGHSPEEDPHYC	1	// UTMI -> USB0_DP & USB0_DM
//	#define WITHUSBHOST_DMAENABLE 1

	
	#define WITHUSBHW_HOST	1

	#if 1
		#define WITHUSBHW_EHCI		USB1_EHCI
		#define WITHUSBHW_EHCI_IRQ	USB1_EHCI_IRQn
		#define WITHUSBHW_EHCI_IX	1

		#define WITHUSBHW_OHCI		USB1_OHCI
		#define WITHUSBHW_OHCI_IRQ	USB1_OHCI_IRQn
		#define WITHUSBHW_OHCI_IX	1
	#endif

	#define WITHUSBHOST_HIGHSPEEDPHYC	1	// UTMI -> USB1_DP & USB1_DM
	#define WITHEHCIHW_EHCIPORT 0	// 0 - use 1st PHY port
	#define WITHOHCIHW_OHCIPORT 0

//	#define WITHCAT_CDC		1	/* использовать виртуальный последовательный порт на USB соединении */
//	#define WITHMODEM_CDC	1

	#if WITHINTEGRATEDDSP
		#if WITHLWIP && ! WITHETHHW
			//#define WITHUSBCDCEEM	1	/* EEM использовать Ethernet Emulation Model на USB соединении */
			//#define WITHUSBCDCECM	1	/* ECM использовать Ethernet Control Model на USB соединении */
			//#define WITHUSBRNDIS	1	/* RNDIS использовать Remote NDIS на USB соединении */
			#define WITHUSBCDCNCM	1	/* Network Control Model - NCM */
		#elif WITHUSBDEV_HSDESC

			#define WITHUAC2		1	/* UAC2 support */
			#define UACOUT_AUDIO48_SAMPLEBYTES	3	/* должны быть 2, 3 или 4 */
			#define UACIN_AUDIO48_SAMPLEBYTES	3	/* должны быть 2, 3 или 4 */
			#define UACIN_RTS96_SAMPLEBYTES		4	/* должны быть 2, 3 или 4 */
			#define UACIN_RTS192_SAMPLEBYTES	4	/* должны быть 2, 3 или 4 */

			#define WITHUSBUACINOUT	1	/* совмещённое усройство ввода/вывода (без спектра) */
			#define WITHUSBUACOUT		1	/* использовать виртуальную звуковую плату на USB соединении */
			#if WITHRTS96 || WITHRTS192
				#define WITHUSBUACIN	1
				#define WITHUSBUACIN2		1	/* формируются три канала передачи звука */
			#else /* WITHRTS96 || WITHRTS192 */
				#define WITHUSBUACIN	1
			#endif /* WITHRTS96 || WITHRTS192 */
			//#define WITHUABUACOUTAUDIO48MONO	1	/* для уменьшения размера буферов в endpoints */
		#else /* WITHUSBDEV_HSDESC */

			//#define WITHUAC2		1	/* UAC2 support */
			#define UACOUT_AUDIO48_SAMPLEBYTES	2	/* должны быть 2, 3 или 4 */
			#define UACIN_AUDIO48_SAMPLEBYTES	2	/* должны быть 2, 3 или 4 */
			#define UACIN_RTS96_SAMPLEBYTES		3	/* должны быть 2, 3 или 4 */
			#define UACIN_RTS192_SAMPLEBYTES	3	/* должны быть 2, 3 или 4 */

			#define WITHUSBUACINOUT	1	/* совмещённое усройство ввода/вывода (без спектра) */
			#define WITHUSBUACOUT		1	/* использовать виртуальную звуковую плату на USB соединении */
			#if WITHRTS96 || WITHRTS192
				#define WITHUSBUACIN	1
				#define WITHUSBUACIN2		1	/* формируются три канала передачи звука */
			#else /* WITHRTS96 || WITHRTS192 */
				#define WITHUSBUACIN	1
			#endif /* WITHRTS96 || WITHRTS192 */
			//#define WITHUABUACOUTAUDIO48MONO	1	/* для уменьшения размера буферов в endpoints */
		#endif /* WITHUSBDEV_HSDESC */
	#endif /* WITHINTEGRATEDDSP */

	#define WITHUSBCDCACM		1	/* ACM использовать виртуальный последовательный порт на USB соединении */
	#define WITHUSBCDCACM_N		2	/* количество виртуальных последовательных портов */
	//#define WITHUSBCDCACM_NOINT	1	/* Не использовать NOTIFY endpoint - под Linux не работает */


	#if WITHLWIP && ! WITHETHHW
		#define WITHUSBCDCEEM	1	/* EEM использовать Ethernet Emulation Model на USB соединении */
		//#define WITHUSBCDCECM	1	/* ECM использовать Ethernet Control Model на USB соединении */
		//#define WITHUSBRNDIS	1	/* RNDIS использовать Remote NDIS на USB соединении */
	#endif /* WITHLWIP && ! WITHETHHW */
	//#define WITHUSBHID	1	/* HID использовать Human Interface Device на USB соединении */

	#if WIHSPIDFHW || WIHSPIDFSW || (WITHSDHC2HW && WITHSDHCHW) || (WITHSDHC0HW && WITHSDHCHW)
		#define WITHUSBDFU	1	/* DFU USB Device Firmware Upgrade support */
		#define WITHUSBWCID	1
	#endif /*  WIHSPIDFHW || WIHSPIDFSW || (WITHSDHC2HW && WITHSDHCHW) */

	//#define WITHUSBDMTP	1	/* MTP USB Device */
	//#define WITHUSBDMSC	1	/* MSC USB device */

#endif /* WITHISBOOTLOADER */

#if WITHENCODER

	//	#define GETENCBIT_A 0x02
	//	#define GETENCBIT_B 0x01

	// Выводы подключения енкодера #1
	#define ENCODER_INPUT_PORT	(gpioX_getinputs(GPIOK))
	#define ENCODER_BITB_POS 	10
	#define ENCODER_BITB		(UINT32_C(1) << 11)		// PK11
	#define ENCODER_BITA		(UINT32_C(1) << 10)		// PK10

	// Выводы подключения енкодера #2
	#define ENCODER_SUB_INPUT_PORT	(gpioX_getinputs(GPIOK))
	#define ENCODER_SUB_BITB_POS 	12
	#define ENCODER_SUB_BITB		(UINT32_C(1) << 13)		// PK13
	#define ENCODER_SUB_BITA		(UINT32_C(1) << 12)		// PK12

	// Выводы подключения енкодера ENC1F
	#define ENC1F_INPUT_PORT	(gpioX_getinputs(GPIOC))
	#define ENC1F_BITB_POS 	2
	#define ENC1F_BITA		(UINT32_C(1) << 3)		// PC3
	#define ENC1F_BITB		(UINT32_C(1) << 2)		// PC2

	// Выводы подключения енкодера ENC2F
	#define ENC2F_INPUT_PORT	(gpioX_getinputs(GPIOC))
	//#define ENC2F_BITB_POS 	14
	#define ENC2F_BITA		(UINT32_C(1) << 7)		// PC7
	#define ENC2F_BITB		(UINT32_C(1) << 4)		// PC4

	// Выводы подключения енкодера ENC3F
	#define ENC3F_INPUT_PORT	(gpioX_getinputs(GPIOC))
	#define ENC3F_BITB_POS 	13
	#define ENC3F_BITA		(UINT32_C(1) << 14)		// PC14
	#define ENC3F_BITB		(UINT32_C(1) << 13)		// PC13

	// Выводы подключения енкодера ENC4F
	#define ENC4F_INPUT_PORT	(gpioX_getinputs(GPIOC))
	#define ENC4F_BITB_POS 	15
	#define ENC4F_BITA		(UINT32_C(1) << 16)		// PC16
	#define ENC4F_BITB		(UINT32_C(1) << 15)		// PC15

	/* Определения масок битов для формирования обработчиков прерываний в нужном GPIO */
	#define BOARD_ENCODER_BITS		(ENCODER_BITA | ENCODER_BITB)
	#define BOARD_ENCODER_SUB_BITS	(ENCODER_SUB_BITA | ENCODER_SUB_BITB)
	#define BOARD_ENC1F_BITS		(ENC1F_BITA | ENC1F_BITB)
	#define BOARD_ENC2F_BITS		(ENC2F_BITA | ENC2F_BITB)
	#define BOARD_ENC3F_BITS		(ENC3F_BITA | ENC3F_BITB)
	#define BOARD_ENC4F_BITS		(ENC4F_BITA | ENC4F_BITB)

	#define ENCODER_BITS_GET() 		((ENCODER_INPUT_PORT & BOARD_ENCODER_BITS) >> ENCODER_BITB_POS) //(((ENCODER_INPUT_PORT & ENCODER_BITA) != 0) * GETENCBIT_A + ((ENCODER_INPUT_PORT & ENCODER_BITB) != 0) * GETENCBIT_B)
	#define ENCODER_SUB_BITS_GET() 	((ENCODER_SUB_INPUT_PORT & BOARD_ENCODER_SUB_BITS) >> ENCODER_SUB_BITB_POS) //(((ENCODER_SUB_INPUT_PORT & ENCODER_SUB_BITA) != 0) * GETENCBIT_A + ((ENCODER_SUB_INPUT_PORT & ENCODER_SUB_BITB) != 0) * GETENCBIT_B)

	#define ENC1F_BITS_GET() 		((~ ENC1F_INPUT_PORT & BOARD_ENC1F_BITS) >> ENC1F_BITB_POS) //(((ENC1F_INPUT_PORT & ENC1F_BITA) == 0) * GETENCBIT_A + ((ENC1F_INPUT_PORT & ENC1F_BITB) == 0) * GETENCBIT_B)	// ENC1F
	#define ENC2F_BITS_GET() 		(((ENC2F_INPUT_PORT & ENC2F_BITA) == 0) * GETENCBIT_A + ((ENC2F_INPUT_PORT & ENC2F_BITB) == 0) * GETENCBIT_B)	// ENC2F
	#define ENC3F_BITS_GET() 		((~ ENC3F_INPUT_PORT & BOARD_ENC3F_BITS) >> ENC3F_BITB_POS) //(((ENC3F_INPUT_PORT & ENC3F_BITA) == 0) * GETENCBIT_A + ((ENC3F_INPUT_PORT & ENC3F_BITB) == 0) * GETENCBIT_B)	// ENC3F
	#define ENC4F_BITS_GET() 		((~ ENC4F_INPUT_PORT & BOARD_ENC4F_BITS) >> ENC4F_BITB_POS) //(((ENC4F_INPUT_PORT & ENC4F_BITA) == 0) * GETENCBIT_A + ((ENC4F_INPUT_PORT & ENC4F_BITB) == 0) * GETENCBIT_B)	// ENC4F

	#define ENCODER_ENC1F_INITIALIZE() do { \
		static einthandler_t eh; \
		/* ENC1F - прерывания по заднему фронту на фазу A */ \
		arm_hardware_pioc_altfn20(BOARD_ENC1F_BITS, GPIO_CFG_EINT); \
		arm_hardware_pioc_updown(BOARD_ENC1F_BITS, BOARD_ENC1F_BITS, 0); \
		einthandler_initialize(& eh, BOARD_ENC1F_BITS, spool_encinterrupts4_cw, & encoder_ENC1F); \
		arm_hardware_pioc_onchangeinterrupt(BOARD_ENC1F_BITS, BOARD_ENC1F_BITS, BOARD_ENC1F_BITS, ENCODER_PRIORITY, ENCODER_TARGETCPU, & eh); \
	} while (0)
	#define ENCODER_ENC2F_INITIALIZE() do { \
		static einthandler_t eh; \
		/* ENC2F - прерывания по заднему фронту на фазу A */ \
		arm_hardware_pioc_altfn20(BOARD_ENC2F_BITS, GPIO_CFG_EINT); \
		arm_hardware_pioc_updown(BOARD_ENC2F_BITS, BOARD_ENC2F_BITS, 0); \
		einthandler_initialize(& eh, BOARD_ENC2F_BITS, spool_encinterrupts4_cw, & encoder_ENC2F); \
		arm_hardware_pioc_onchangeinterrupt(BOARD_ENC2F_BITS, BOARD_ENC2F_BITS, BOARD_ENC2F_BITS, ENCODER_PRIORITY, ENCODER_TARGETCPU, & eh); \
	} while (0)
	#define ENCODER_ENC3F_INITIALIZE() do { \
		static einthandler_t eh; \
		/* ENC3F - прерывания по заднему фронту на фазу A */ \
		arm_hardware_pioc_altfn20(BOARD_ENC3F_BITS, GPIO_CFG_EINT); \
		arm_hardware_pioc_updown(BOARD_ENC3F_BITS, BOARD_ENC3F_BITS, 0); \
		einthandler_initialize(& eh, BOARD_ENC3F_BITS, spool_encinterrupts4_cw, & encoder_ENC3F); \
		arm_hardware_pioc_onchangeinterrupt(BOARD_ENC3F_BITS, BOARD_ENC3F_BITS, BOARD_ENC3F_BITS, ENCODER_PRIORITY, ENCODER_TARGETCPU, & eh); \
	} while (0)
	#define ENCODER_ENC4F_INITIALIZE() do { \
		static einthandler_t eh; \
		/* ENC4F - прерывания по заднему фронту на фазу A */ \
		arm_hardware_pioc_altfn20(BOARD_ENC4F_BITS, GPIO_CFG_EINT); \
		arm_hardware_pioc_updown(BOARD_ENC4F_BITS, BOARD_ENC4F_BITS, 0); \
		einthandler_initialize(& eh, BOARD_ENC4F_BITS, spool_encinterrupts4_cw, & encoder_ENC4F); \
		arm_hardware_pioc_onchangeinterrupt(BOARD_ENC4F_BITS, BOARD_ENC4F_BITS, BOARD_ENC4F_BITS, ENCODER_PRIORITY, ENCODER_TARGETCPU, & eh); \
	} while (0)

	#define ENCODER_ENCMAIN_INITIALIZE() do { \
		static einthandler_t eh; \
		/* Main tuning knob - прерывания на обе фазы */ \
		arm_hardware_piok_altfn20(BOARD_ENCODER_BITS, GPIO_CFG_EINT); \
		arm_hardware_piok_updown(BOARD_ENCODER_BITS, BOARD_ENCODER_BITS, 0); \
		einthandler_initialize(& eh, BOARD_ENCODER_BITS, spool_encinterrupts_ccw, & encoder1); \
		arm_hardware_piok_onchangeinterrupt(BOARD_ENCODER_BITS, BOARD_ENCODER_BITS, BOARD_ENCODER_BITS, ENCODER_PRIORITY, ENCODER_TARGETCPU, & eh); \
	} while (0)
	#define ENCODER_ENCSECOND_INITIALIZE() do { \
		static einthandler_t eh; \
		/* Second tuning knob - прерывания на обе фазы */ \
		arm_hardware_piok_altfn20(BOARD_ENCODER_SUB_BITS, GPIO_CFG_EINT); \
		arm_hardware_piok_updown(BOARD_ENCODER_SUB_BITS, BOARD_ENCODER_SUB_BITS, 0); \
		einthandler_initialize(& eh, BOARD_ENCODER_SUB_BITS, spool_encinterrupts_ccw, & encoder_sub); \
		arm_hardware_piok_onchangeinterrupt(BOARD_ENCODER_SUB_BITS, BOARD_ENCODER_SUB_BITS, BOARD_ENCODER_SUB_BITS, ENCODER_PRIORITY, ENCODER_TARGETCPU, & eh); \
	} while (0)

	#define ENCODER_INITIALIZE() do { \
		/* Разным валкодерам на одном GPIO нельзя назначать разные приоритеты */ \
		ENCODER_ENCMAIN_INITIALIZE(); \
		ENCODER_ENCSECOND_INITIALIZE(); \
		ENCODER_ENC1F_INITIALIZE(); \
		ENCODER_ENC2F_INITIALIZE(); \
		ENCODER_ENC3F_INITIALIZE(); \
		ENCODER_ENC4F_INITIALIZE(); \
	} while (0)

#endif /* WITHENCODER */

// WITHI2S0HW
#define I2S0HW_INITIALIZE(master) do { \
		/*arm_hardware_piob_altfn20(UINT32_C(1) << 4,	GPIO_CFG_AF3); */ /* PB4 I2S0-MCLK	*/ \
		arm_hardware_piob_altfn20(UINT32_C(1) << 6,	GPIO_CFG_AF3); /* PB6 I2S0-LRCK	*/ \
		arm_hardware_piob_altfn20(UINT32_C(1) << 5,	GPIO_CFG_AF3); /* PB5 I2S0-BCLK	*/ \
		arm_hardware_piob_altfn20(UINT32_C(1) << 7,	GPIO_CFG_AF3); /* PB7 I2S0-DOUT0 to FPGA */ \
		arm_hardware_piob_altfn20(UINT32_C(1) << 8,	GPIO_CFG_AF3); /* PB8 I2S0-DIN0 from FPGA */ \
	} while (0)
#define HARDWARE_I2S0HW_DIN 0	/* DIN0 used */
#define HARDWARE_I2S0HW_DOUT 0	/* DOUT0 used */

/* HDMI */
#define I2S1HW_INITIALIZE(master) do { \
	} while (0)

#define HARDWARE_I2S1HW_DIN 0	/* stub */
#define HARDWARE_I2S1HW_DOUT 0	/* stub */

/* Распределение битов в ARM контроллерах */

#if (WITHCAT && WITHCAT_UART2)
	// CAT control lines
	//#define FROMCAT_TARGET_PIN_RTS		(gpioX_getinputs(GPIOA))
	//#define FROMCAT_BIT_RTS				(UINT32_C(1) << 11)	/* PA11 сигнал RTS от FT232RL	*/

	/* манипуляция от порта RS-232, сигнал PPS от GPS/GLONASS/GALILEO модуля */
	//#define FROMCAT_TARGET_PIN_DTR		(gpioX_getinputs(GPIOA))
	//#define FROMCAT_BIT_DTR				(UINT32_C(1) << 12)	/* PA12 сигнал DTR от FT232RL	*/

	/* манипуляция от порта RS-232 */
	#define FROMCAT_DTR_INITIALIZE() do { \
		} while (0)

	/* переход на передачу от порта RS-232 */
	#define FROMCAT_RTS_INITIALIZE() do { \
		} while (0)

#endif /* (WITHCAT && WITHCAT_UART2) */

#if (WITHCAT && WITHCAT_CDC)

	// CAT data lites
	// RXD at PA10, TXD at PA9

	// CAT control lines
	//#define FROMCAT_TARGET_PIN_RTS		(gpioX_getinputs(GPIOA)) // was PINA
	//#define FROMCAT_BIT_RTS				(UINT32_C(1) << 11)	/* сигнал RTS от FT232RL	*/

	/* манипуляция от порта RS-232, сигнал PPS от GPS/GLONASS/GALILEO модуля */
	//#define FROMCAT_TARGET_PIN_DTR		(gpioX_getinputs(GPIOA)) // was PINA
	//#define FROMCAT_BIT_DTR				(UINT32_C(1) << 12)	/* сигнал DTR от FT232RL	*/

	/* манипуляция от виртуального CDC порта */
	#define FROMCAT_DTR_INITIALIZE() do { \
		} while (0)

	/* переход на передачу от виртуального CDC порта*/
	#define FROMCAT_RTS_INITIALIZE() do { \
		} while (0)

#endif /* (WITHCAT && WITHCAT_CDC) */


#if (WITHCAT && WITHCAT_MUX && WITHUART2HW)

	////////////////////////////////////
	// CAT функции работают через UART2
	// Вызывается из user-mode программы
	#define HARDWARE_CAT_INITIALIZE() do { \
			hardware_uart2_initialize(0, 9600, 8, 0, 0, CATSTOPEXT); \
		} while (0)
	// Вызывается из user-mode программы
	#define HARDWARE_CAT_SET_SPEED(baudrate) do { \
			hardware_uart2_set_speed(baudrate); \
		} while (0)

	// вызывается из обработчика перерываний (или из user-mode программы) для получения состояния RTS
	#define HARDWARE_CAT_GET_RTS() (board_get_catmux() == BOARD_CATMUX_USBCDC ? usbd_cdc1_getrts() : 0)
	// вызывается из обработчика перерываний (или из user-mode программы) для получения состояния DTR
	#define HARDWARE_CAT_GET_DTR() (board_get_catmux() == BOARD_CATMUX_USBCDC ? usbd_cdc1_getdtr() : 0)
	// вызывается из обработчика перерываний (или из user-mode программы) для получения состояния RTS
	#define HARDWARE_CAT2_GET_RTS() (board_get_catmux() == BOARD_CATMUX_USBCDC ? usbd_cdc2_getrts() : 0)
	// вызывается из обработчика перерываний (или из user-mode программы) для получения состояния DTR
	#define HARDWARE_CAT2_GET_DTR() (board_get_catmux() == BOARD_CATMUX_USBCDC ? usbd_cdc2_getdtr() : 0)

	// вызывается из обработчика прерываний UART2
	// с принятым символом
	#define HARDWARE_UART2_ONRXCHAR(c) do { \
		if (board_get_catmux() == BOARD_CATMUX_DIN8) { \
			cat2_parsechar(c); \
		} else { \
			hardware_uart2_enablerx(0); \
		} \
	} while (0)
	// вызывается из обработчика прерываний UART2
	#define HARDWARE_UART2_ONOVERFLOW() do { \
		if (board_get_catmux() == BOARD_CATMUX_DIN8) { \
			cat2_rxoverflow(); \
		} else { \
			hardware_uart2_enablerx(0); \
		} \
	} while (0)
	// вызывается из обработчика прерываний UART2
	// по готовности передатчика
	#define HARDWARE_UART2_ONTXCHAR(ctx) do { \
		if (board_get_catmux() == BOARD_CATMUX_DIN8) { \
			cat2_sendchar(ctx); \
		} else { \
			hardware_uart2_enabletx(0); \
		} \
	} while (0)
	// вызывается из обработчика прерываний UART2
	// по окончании передачи (сдвиговый регистр передатчика пуст)
	#define HARDWARE_UART2_ONTXDONE(ctx) do { \
		if (board_get_catmux() == BOARD_CATMUX_DIN8) { \
			cat2_txdone(ctx); \
		} \
	} while (0)
	////////////////////////////////////
	// CAT функции работают через виртуальный USB последовательный порт
	// вызывается из state machie протокола CAT или NMEA (в прерываниях)
	// для управления разрешением последующих вызовов прерывания
	#define HARDWARE_CAT_ENABLETX(v) do { \
		if (board_get_catmux() == BOARD_CATMUX_USBCDC) { \
			hardware_uart2_enabletx(0); \
			usbd_cdc_enabletx(v); \
		} else if (board_get_catmux() == BOARD_CATMUX_BTSPP) { \
			hardware_uart2_enabletx(0); \
			btspp_enabletx(v); \
		} else { \
			usbd_cdc_enabletx(0); \
			hardware_uart2_enabletx(v); \
		} \
	} while (0)
	// вызывается из state machie протокола CAT или NMEA (в прерываниях)
	// для управления разрешением последующих вызовов прерывания
	#define HARDWARE_CAT_ENABLERX(v) do { \
		usbd_cdc_enablerx(v); \
		btspp_enablerx(v); \
		hardware_uart2_enablerx(v); \
	} while (0)
	// вызывается из state machie протокола CAT или NMEA (в прерываниях)
	// для передачи символа
	#define HARDWARE_CAT_TX(ctx, c) do { \
		if (board_get_catmux() == BOARD_CATMUX_USBCDC) { \
			usbd_cdc_tx((ctx), (c)); \
			hardware_uart2_enabletx(0); \
		} else if (board_get_catmux() == BOARD_CATMUX_BTSPP) { \
			btspp_tx((ctx), (c)); \
			hardware_uart2_enabletx(0); \
		} else { \
			usbd_cdc_enabletx(0); \
			hardware_uart2_tx((ctx), (c)); \
		} \
	} while (0)

	// вызывается из обработчика прерываний CDC
	// с принятым символом
	#define HARDWARE_CDC_ONRXCHAR(offset, c) do { \
		if (board_get_catmux() == BOARD_CATMUX_USBCDC) \
			cat2_parsechar(c); \
		} while (0)
	// вызывается из обработчика прерываний CDC
	// произошёл разрыв связи при работе по USB CDC
	#define HARDWARE_CDC_ONDISCONNECT() do { \
		if (board_get_catmux() == BOARD_CATMUX_USBCDC) \
			cat2_disconnect(); \
		} while (0)
	// вызывается из обработчика прерываний CDC
	// по готовности передатчика
	#define HARDWARE_CDC_ONTXCHAR(offset, ctx) do { \
		if (board_get_catmux() == BOARD_CATMUX_USBCDC) \
			cat2_sendchar(ctx); \
		} while (0)

	////////////////////////////////////

	// вызывается из обработчика прерываний BTSPP
	// с принятым символом
	#define HARDWARE_BTSPP_ONRXCHAR(offset, c) do { \
		if (board_get_catmux() == BOARD_CATMUX_BTSPP) \
			cat2_parsechar(c); \
		} while (0)
	// вызывается из обработчика прерываний BTSPP
	// произошёл разрыв связи при работе по USB BTSPP
	#define HARDWARE_BTSPP_ONDISCONNECT() do { \
		if (board_get_catmux() == BOARD_CATMUX_BTSPP) \
			cat2_disconnect(); \
		} while (0)
	// вызывается из обработчика прерываний BTSPP
	// по готовности передатчика
	#define HARDWARE_BTSPP_ONTXCHAR(offset, ctx) do { \
		if (board_get_catmux() == BOARD_CATMUX_BTSPP) \
			cat2_sendchar(ctx); \
		} while (0)

	////////////////////////////////////
	/* манипуляция от виртуального CDC порта */
	#define FROMCAT_DTR_INITIALIZE() do { \
		} while (0)

	/* переход на передачу от виртуального CDC порта*/
	#define FROMCAT_RTS_INITIALIZE() do { \
		} while (0)

#else /* (WITHCAT && WITHCAT_MUX && WITHUART2HW) */

	void user_uart2_onrxchar(uint_fast8_t c);
	void user_uart2_ontxchar(void * ctx);

	#define HARDWARE_UART2_ONRXCHAR(c) do { user_uart2_onrxchar((c)); } while (0)
	#define HARDWARE_UART2_ONTXCHAR(ctx) do { user_uart2_ontxchar((ctx)); } while (0)

#endif /* (WITHCAT && WITHCAT_MUX && WITHUART2HW) */

#if WITHSDHCHW && WITHSDHC0HW
	// SD CARD
	#define USERFIRSTSBLOCK 0

	// HelerBoard T505 ports:
	// SMHC0: SDC0 - TF CARD
	// SMHC1: SDC1 - SDIO
	// SMHC2: SDC2 - eMMC
	// SMHC3: SDC3 - eMMC
	#define EMMCHARD_FREQ (allwnr_a733_get_smhc0_freq())

	#define	SMHCHARD_IX 0	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_PTR SMHC0	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_BASE SMHC0_BASE	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_CCU_CLK_REG (CCU->SMHC0_CLK_REG)	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_CCU_BGR_REG (CCU->SMHC0_BGR_REG)	/* 0 - SMHC0, 1: SMHC1... */
	#define SMHCHARD_FREQ (allwnr_a733_get_smhc0_freq())
	#define WITHSDHCHW4BIT	1	/* Hardware SD HOST CONTROLLER в 4-bit bus width */

	#define HARDWARE_SDIO_INITIALIZE() do { \
		gpioX_prog(GPIOF, UINT32_C(1) << 3, GPIO_CFG_AF2, GPIO_DRV_3, GPIO_PULL_UP);	/* PF3 - SDC0_CMD	*/ \
		gpioX_prog(GPIOF, UINT32_C(1) << 2, GPIO_CFG_AF2, GPIO_DRV_3, GPIO_PULL_UP);	/* PF2 - SDC0_CK	*/ \
		gpioX_prog(GPIOF, UINT32_C(1) << 1, GPIO_CFG_AF2, GPIO_DRV_3, GPIO_PULL_UP);	/* PF1 - SDC0_D0	*/ \
		gpioX_prog(GPIOF, UINT32_C(1) << 0, GPIO_CFG_AF2, GPIO_DRV_3, GPIO_PULL_UP);	/* PF0 - SDC0_D1	*/ \
		gpioX_prog(GPIOF, UINT32_C(1) << 5, GPIO_CFG_AF2, GPIO_DRV_3, GPIO_PULL_UP);	/* PF5 - SDC0_D2	*/ \
		gpioX_prog(GPIOF, UINT32_C(1) << 4, GPIO_CFG_AF2, GPIO_DRV_3, GPIO_PULL_UP);	/* PF4 - SDC0_D3	*/ \
	} while (0)
	/* отключить процессор от SD карты - чтобы при выполнении power cycle не возникало фантомное питание через сигналы управления. */
	#define HARDWARE_SDIO_HANGOFF()	do { \
		arm_hardware_piof_inputs(UINT32_C(1) << 3);	/* PF3 - SDC0_CMD	*/ \
		arm_hardware_piof_inputs(UINT32_C(1) << 2);	/* PF2 - SDC0_CK	*/ \
		arm_hardware_piof_inputs(UINT32_C(1) << 1);	/* PF1 - SDC0_D0	*/ \
		arm_hardware_piof_inputs(UINT32_C(1) << 0);	/* PF0 - SDC0_D1	*/ \
		arm_hardware_piof_inputs(UINT32_C(1) << 5);	/* PF5 - SDC0_D2	*/ \
		arm_hardware_piof_inputs(UINT32_C(1) << 4);	/* PF4 - SDC0_D3	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 3, 0, UINT32_C(1) << 3);	/* PF3 - SDC0_CMD	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 2, 0, UINT32_C(1) << 2);	/* PF2 - SDC0_CK	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 1, 0, UINT32_C(1) << 1);	/* PF1 - SDC0_D0	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 0, 0, UINT32_C(1) << 0);	/* PF0 - SDC0_D1	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 5, 0, UINT32_C(1) << 5);	/* PF5 - SDC0_D2	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 4, 0, UINT32_C(1) << 4);	/* PF4 - SDC0_D3	*/ \
	} while (0)

	#define HARDWARE_SDIO_CD_BIT	(UINT32_C(1) << 6)	/* PF6 - SDC0_DET */

	#define HARDWARE_SDIOSENSE_INITIALIZE()	do { \
			arm_hardware_piof_inputs(HARDWARE_SDIO_CD_BIT); /* PF6 - SDC0_DET */ \
			arm_hardware_piof_updown(HARDWARE_SDIO_CD_BIT, HARDWARE_SDIO_CD_BIT, 0); \
	} while (0)


	#define HARDWARE_SDIOSENSE_CD() ((gpioX_getinputs(GPIOF) & HARDWARE_SDIO_CD_BIT) == 0)	/* == 0: no disk. получить состояние датчика CARD PRESENT */
	#define HARDWARE_SDIOSENSE_WP() 0//((gpioX_getinputs(GPIOF) & HARDWARE_SDIO_WP_BIT) != 0)	/* != 0: write protected получить состояние датчика CARD WRITE PROTECT */

	/* если питание SD CARD управляется прямо с процессора */
	#define HARDWARE_SDIOPOWER_INITIALIZE()	do { \
		} while (0)
	/* parameter on not zero for powering SD CARD */
	#define HARDWARE_SDIOPOWER_SET(on) do { \
	} while (0)

#elif WITHSDHCHW && WITHSDHC1HW
	// SDIO
	#define USERFIRSTSBLOCK 0

	// HelerBoard T505 ports:
	// SMHC0: SDC0 - TF CARD
	// SMHC1: SDC1 - SDIO
	// SMHC2: SDC2 - eMMC

	#define	SMHCHARD_IX 1	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_PTR SMHC1	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_BASE SMHC1_BASE	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_CCU_CLK_REG (CCU->SMHC1_CLK_REG)	/* 0 - SMHC0, 1: SMHC1... */
	#define SMHCHARD_FREQ (allwnr_a733_get_smhc1_freq())
	#define WITHSDHCHW4BIT	1	/* Hardware SD HOST CONTROLLER в 4-bit bus width */

	// Additional lines to module TL8189FQB2 (Realtek RTL8189FTV based) :
	// PG11 - WL_WAKE_AP 	- pin 13 WL Wake-up host (GPIOB2) - to host
	// PG13 - WL_REG_ON		- pin 12 (tied to GND) Power key (L=OFF, H=ON)
	// PG14 - AP_WAKE_BT 	- pin 06 Host wake (GPIOB5) - from host
	// PG12 - BT_WAKE_AP	- pin 07 WL Wake-up (GPIOB2) - to host
	// PH4 - BT-RST-N		- pin 34 (tied to +3.3) - from host
	// PG10	- AP-CK32KO		- pin 24 (tied to +3.3) (not connected to CPU)

	#define HARDWARE_SDIO_INITIALIZE() do { \
		arm_hardware_piog_outputs(UINT32_C(1) << 13, 1 * UINT32_C(1) << 13); /* PG13 WL_REG_ON */ \
		arm_hardware_piog_altfn50(UINT32_C(1) << 1, GPIO_CFG_AF2);	/* PG1 - SDC1_CMD	*/ \
		arm_hardware_piog_altfn50(UINT32_C(1) << 0, GPIO_CFG_AF2);	/* PG0 - SDC1_CK	*/ \
		arm_hardware_piog_altfn50(UINT32_C(1) << 2, GPIO_CFG_AF2);	/* PG2 - SDC1_D0	*/ \
		arm_hardware_piog_altfn50(UINT32_C(1) << 3, GPIO_CFG_AF2);	/* PG3 - SDC1_D1	*/ \
		arm_hardware_piog_altfn50(UINT32_C(1) << 4, GPIO_CFG_AF2);	/* PG4 - SDC1_D2	*/ \
		arm_hardware_piog_altfn50(UINT32_C(1) << 5, GPIO_CFG_AF2);	/* PG5 - SDC1_D3	*/ \
	} while (0)
	/* отключить процессор от SD карты - чтобы при выполнении power cycle не возникало фантомное питание через сигналы управления. */
	#define HARDWARE_SDIO_HANGOFF()	do { \
	} while (0)

	#define HARDWARE_SDIOSENSE_INITIALIZE()	do { \
	} while (0)


	#define HARDWARE_SDIOSENSE_CD() 1 /* == 0: no disk. получить состояние датчика CARD PRESENT */
	#define HARDWARE_SDIOSENSE_WP() 0 /* != 0: write protected получить состояние датчика CARD WRITE PROTECT */

	/* если питание SD CARD управляется прямо с процессора */
	#define HARDWARE_SDIOPOWER_INITIALIZE()	do { \
		} while (0)
	/* parameter on not zero for powering SD CARD */
	#define HARDWARE_SDIOPOWER_SET(on) do { \
	} while (0)

#elif WITHSDHCHW && WITHSDHC2HW
	// eMMC
	#define USERFIRSTSBLOCK 0

	// HelerBoard T505 ports:
	// SMHC0: SDC0 - TF CARD
	// SMHC1: SDC1 - SDIO
	// SMHC2: SDC2 - eMMC

	#define	SMHCHARD_IX 2	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_PTR SMHC2	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_BASE SMHC2_BASE	/* 0 - SMHC0, 1: SMHC1... */
	#define	SMHCHARD_CCU_CLK_REG (CCU->SMHC2_CLK_REG)	/* 0 - SMHC0, 1: SMHC1... */
	#define SMHCHARD_FREQ (allwnr_a733_get_smhc2_freq())
	
	#define HARDWARE_SDIO_INITIALIZE() do { \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 6, GPIO_CFG_AF3);	/* PC6 - SDC2_CMD	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 5, GPIO_CFG_AF3);	/* PC5 - SDC2_CLK	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 10, GPIO_CFG_AF3);	/* PC10 - SDC2_D0	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 13, GPIO_CFG_AF3);	/* PC13 - SDC2_D1	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 15, GPIO_CFG_AF3);	/* PC15 - SDC2_D2	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 8, GPIO_CFG_AF3);	/* PC8 - SDC2_D3	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 9, GPIO_CFG_AF3);	/* PC9 - SDC2_D4	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 11, GPIO_CFG_AF3);	/* PC11 - SDC2_D5	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 14, GPIO_CFG_AF3);	/* PC14 - SDC2_D6	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 16, GPIO_CFG_AF3);	/* PC16 - SDC2_D7	*/ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 0, GPIO_CFG_AF3); /* PC0 - SDC2_DS */ \
		arm_hardware_pioc_altfn20(UINT32_C(1) << 1, GPIO_CFG_AF3); /* PC1 - SDC2_RST */ \
		arm_hardware_piof_updown(UINT32_C(1) << 10, 1 * UINT32_C(1) << 10, 0 * UINT32_C(1) << 6);	/* PC10 - SDC2_D0	*/ \
		arm_hardware_piof_updown(UINT32_C(1) << 6, 1 * UINT32_C(1) << 6, 0 * UINT32_C(1) << 6);	/* PC6 - SDC2_CMD	*/ \
	} while (0)
	/* отключить процессор от SD карты - чтобы при выполнении power cycle не возникало фантомное питание через сигналы управления. */
	#define HARDWARE_SDIO_HANGOFF()	do { \
	} while (0)

	#define HARDWARE_SDIOSENSE_INITIALIZE()	do { \
	} while (0)


	#define HARDWARE_SDIOSENSE_CD() 1 /* == 0: no disk. получить состояние датчика CARD PRESENT */
	#define HARDWARE_SDIOSENSE_WP() 0 /* != 0: write protected получить состояние датчика CARD WRITE PROTECT */

	/* если питание SD CARD управляется прямо с процессора */
	#define HARDWARE_SDIOPOWER_INITIALIZE()	do { \
		} while (0)
	/* parameter on not zero for powering SD CARD */
	#define HARDWARE_SDIOPOWER_SET(on) do { \
	} while (0)

#endif /* WITHSDHCHW */

	#define BOARD_SDCARD_DISCONNECT() do { \
		arm_hardware_piof_altfn50(UINT32_C(1) << 2, GPIO_CFG_IODISABLE);	/* PF2 - SDC0_CK (UART0-TX AF3)	*/ \
		arm_hardware_piof_altfn50(UINT32_C(1) << 4, GPIO_CFG_IODISABLE);	/* PF4 - SDC0_D3 (UART0-RX AF3) */ \
		arm_hardware_piof_altfn50(UINT32_C(1) << 1, GPIO_CFG_AF3);	/* PF1 - SDC0_D0 TDI	*/ \
		arm_hardware_piof_altfn50(UINT32_C(1) << 0, GPIO_CFG_AF3);	/* PF0 - SDC0_D1 TMS	*/ \
		arm_hardware_piof_altfn50(UINT32_C(1) << 5, GPIO_CFG_AF3);	/* PF5 - SDC0_D2 TCK	*/ \
		arm_hardware_piof_altfn50(UINT32_C(1) << 3, GPIO_CFG_AF3);	/* PF3 - SDC0_CMD TDO	*/ \
	} while (0)

#if 0
	/* Module BA7 interface */
	#define HOSTBB_PTTTOMODEM_BIT  (UINT32_C(1) << 8)		// PE8 - PTT_IN to modem
	#define HOSTBB_PTTFROMMODEM_BIT  (UINT32_C(1) << 10)	// PE9 - PTT_OUT from modem
	#define HOSTBB_RESET_BIT  (UINT32_C(1) << 1)			// PE1 - RESET OUT
	#define HOSTBB_MOD_INT_BIT  (UINT32_C(1) << 10)			// PA10 - HOST_MOD_INT

	#define HOSTBB_INITIALIZE() do { \
		arm_hardware_pioe_inputs(HOSTBB_PTTFROMMODEM_BIT); /* set as input with pull-up */ \
		arm_hardware_pioe_updown(HOSTBB_PTTFROMMODEM_BIT, HOSTBB_PTTFROMMODEM_BIT, 0); \
		arm_hardware_pioe_opendrain(HOSTBB_PTTTOMODEM_BIT, HOSTBB_PTTTOMODEM_BIT); /* open drain */ \
		arm_hardware_pioe_opendrain(HOSTBB_RESET_BIT, 0 * HOSTBB_RESET_BIT); /* open drain */ \
		local_delay_ms(10); \
		arm_hardware_pioe_opendrain(HOSTBB_RESET_BIT, 1 * HOSTBB_RESET_BIT); /* open drain */ \
	} while (0)
	#define HOSTBB_GET_PTT() (0)
#else
	#define HOSTBB_INITIALIZE() do { \
	} while (0)
	#define HOSTBB_GET_PTT() (0)
#endif

#if WITHTX

	#define HARDWARE_GET_TXDISABLE() (board_fpgastatus_gettxdisable())

	// +++
	#define PTT_BIT_PTT					(UINT32_C(1) << 3)		// PL3 - PTT_FRONT
	#define PTT3_BIT_PTT				(UINT32_C(1) << 11)		// PD11 - Rear panel PTT

	// FT-710 specific bits
	#define DAKY_BIT_PTT				(UINT32_C(1) << 13)		// PD13 - READ DAKY
	#define HARDWARE_GET_DAKY()			((gpioX_getinputs(GPIOD) & DAKY_BIT_PTT) == 0)
	#define SHIFT_BIT_PTT				(UINT32_C(1) << 12)		// PD12 - READ SHIFT
	#define HARDWARE_GET_SHIFT() ((gpioX_getinputs(GPIOD) & SHIFT_BIT_PTT) == 0)

	// получить бит запроса оператором перехода на пердачу
	#define HARDWARE_GET_PTT() ( \
			(s_gpioX_getinputs(S_GPIOL) & PTT_BIT_PTT) == 0 || /* PL3 - PTT_FRONT */ \
			(gpioX_getinputs(GPIOD) & PTT3_BIT_PTT) == 0 || /* rear PTT */ \
			HOSTBB_GET_PTT() || \
			0 \
		)
	#define PTT_INITIALIZE() do { \
			s_gpioX_prog(S_GPIOL, PTT_BIT_PTT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); \
			/*gpioX_prog(GPIOD, PTT2_BIT_PTT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); */\
			gpioX_prog(GPIOD, PTT3_BIT_PTT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP);	/* PD11 - Rear panel PTT */ \
			gpioX_prog(GPIOD, DAKY_BIT_PTT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); /* PD13 - READ DAKY */ \
			gpioX_prog(GPIOD, SHIFT_BIT_PTT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); /* PD11 - PD12 - READ SHIFT */ \
		} while (0)
	// ---

	// External TUNE input - PJ23
	// Никуда не идёт

	#define TUNE_BIT_TUNE				(UINT32_C(1) << 23)		// PJ23
	#define HARDWARE_GET_TUNE() ((gpioX_getinputs(GPIOJ) & TUNE_BIT_TUNE) == 0)
	#define TUNE_INITIALIZE() do { \
			gpioX_prog(GPIOJ, TUNE_BIT_TUNE, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); 	/* PJ23 External TUNE request */ \
		} while (0)

#else /* WITHTX */

	#define TXDISABLE_INITIALIZE() do { \
		} while (0)
	#define PTT_INITIALIZE() do { \
		} while (0)
	#define TUNE_INITIALIZE() do { \
		} while (0)
#endif /* WITHTX */

#if WITHELKEY
	// Electronic key inputs
	#define ELKEY_BIT_LEFT				(UINT32_C(1) << 15)		// PD15
	#define ELKEY_BIT_RIGHT				(UINT32_C(1) << 16)		// PD16

	#define HARDWARE_GET_ELKEY_LEFT() 	((gpioX_getinputs(GPIOD) & ELKEY_BIT_LEFT) == 0)
	#define HARDWARE_GET_ELKEY_RIGHT() 	((gpioX_getinputs(GPIOD) & ELKEY_BIT_RIGHT) == 0)

	#define ELKEY_INITIALIZE() do { \
		gpioX_prog(GPIOD, ELKEY_BIT_LEFT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); 	/* PD15 Left side */ \
		gpioX_prog(GPIOD, ELKEY_BIT_RIGHT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); 	/* PD16 Right side */ \
	} while (0)

#endif /* WITHELKEY */

// IOUPDATE = PA15
//#define SPI_IOUPDATE_PORT_C(v)	do { GPIOA->BSRR = BSRR_C(v); (void) GPIOA->BSRR; } while (0)
//#define SPI_IOUPDATE_PORT_S(v)	do { GPIOA->BSRR = BSRR_S(v); (void) GPIOA->BSRR; } while (0)
//#define SPI_IOUPDATE_BIT		(UINT32_C(1) << 15)	// * PA15

#if WITHSPIHW
	// Набор определений для работы без внешнего дешифратора
	#define OE_CTL1_BIT	(UINT32_C(1) << 13)	/* PE13 */
	//#define targetdataflash 0xFF
	#define targetnone 0x00

	// Для выяснения допустимых скоростей смотрим SPIHARD_CCU_CLK_SRC_SEL_VAL

	#define FPGALOADER_SPEEDC SPIC_SPEED25M
	#define FPGAREG_V1_SPEEDC SPIC_SPEED25M
	#define SPIDF_SPEEDC 		SPIC_SPEED10M
	#define NVRAM_SPEEDC 		SPIC_SPEED10M
	#define CTLREG_SPEEDC		SPIC_SPEED400k

	#define targetctl1		(UINT32_C(1) << 11)		// PE11 board control registers chain
	#define targetnvram		(UINT32_C(1) << 15)		// PK15 NVRAM FM25W256
	#define targetadck		(UINT32_C(1) << 17)		// PK17 on-board ADC MCP3208-BI/SL chip select (KEYBOARD) ADC2CS
	#define targetxad2		(UINT32_C(1) << 16)		// PK16 ext2 external SPI device (PA BOARD ADC) CSEXT2
	#define targetfpga1gate	(UINT32_C(1) << 14)		// PE14 data gate for all FPGA SPI operations (0: active)
	#define targetfpga1only	(UINT32_C(1) << 2)		// PB2 FPGA control registers CS1
	#define targetfpga1		(targetfpga1only | targetfpga1gate)

	/* Вызывается до выдачи chip select */
	#define HARDWARE_SPI_CONNECT() do { \
	} while (0)
	/* Select specified chip. */
	#define SPI_CS_ASSERT(target) do { \
		switch (target) { \
		/*case targetdataflash: { gpioX_setstate(GPIOI, SPDIF_NCS_BIT, 0 * (SPDIF_NCS_BIT)); } break; *//* PC3 SPI0_CS */ \
		case targetctl1: { gpioX_setstate(GPIOE, (target), 0 * (target)); } break; \
		case targetnvram: { gpioX_setstate(GPIOK, (target), 0 * (target)); } break; \
		case targetadck: { gpioX_setstate(GPIOK, (target), 0 * (target)); } break; \
		case targetxad2: { gpioX_setstate(GPIOK, (target), 0 * (target)); } break; \
		case targetfpga1gate: { gpioX_setstate(GPIOE, (target), 0 * (target)); } break; \
		case targetfpga1only: { gpioX_setstate(GPIOB, (target), 0 * (target)); } break; \
		case targetfpga1: { gpioX_setstate(GPIOE, (targetfpga1gate), 0 * (targetfpga1gate)); gpioX_setstate(GPIOB, (targetfpga1only), 0 * (targetfpga1only)); } break; \
		case targetnone: { } break; /* FPGA image loader */ \
		} \
	} while (0)

	/* Unelect specified chip. */
	#define SPI_CS_DEASSERT(target)	do { \
		switch (target) { \
		/*case targetdataflash: { gpioX_setstate(GPIOI, SPDIF_NCS_BIT, 1 * (SPDIF_NCS_BIT)); } break; *//* PC3 SPI0_CS */ \
		case targetctl1: { gpioX_setstate(GPIOE, targetctl1, 1 * targetctl1); gpioX_setstate(GPIOE, OE_CTL1_BIT, 0 * OE_CTL1_BIT); } break; \
		case targetnvram: { gpioX_setstate(GPIOK, (target), 1 * (target)); } break; \
		case targetadck: { gpioX_setstate(GPIOK, (target), 1 * (target)); } break; \
		case targetxad2: { gpioX_setstate(GPIOK, (target), 1 * (target)); } break; \
		case targetfpga1gate: { gpioX_setstate(GPIOE, (target), 1 * (target)); } break; \
		case targetfpga1only: { gpioX_setstate(GPIOB, (target), 1 * (target)); } break; \
		case targetfpga1: { gpioX_setstate(GPIOE, (targetfpga1gate), 1 * (targetfpga1gate)); gpioX_setstate(GPIOB, (targetfpga1only), 1 * (targetfpga1only)); } break; \
		case targetnone: { } break; /* FPGA image loader */ \
		} \
	} while (0)

	/* Perform delay after assert or de-assert specific CS line */
	#define SPI_CS_DELAY(target) do { \
		switch (target) { \
		case targetnvram: break; /* NVRAM FM25W256 */ \
		case targetadck: break; /* on-board ADC */ \
		case targetfpga1gate: break; /* data gate for all FPGA SPI operations (0: active) */ \
		case targetfpga1only: break; /* FPGA control registers CS1 */ \
		case targetfpga1: break; /* FPGA control registers CS1 */ \
		case targetxad2: local_delay_us(5); break; /* external SPI device (PA BOARD ADC) */ \
		case targetctl1: local_delay_us(5); break; /* board control registers chain */ \
		case targetnone: break; \
		default: local_delay_us(1); break; \
		} \
	} while (0)

	#define SPI_SPEED_OVERRIDE(target, speed) \
			((target) == targetxad2 ? SPIC_SPEED400k : \
				(target) == targetadck ? SPIC_SPEED1M : \
			(speed) \
			)

	/* инициализация линий выбора периферийных микросхем */
	#define SPI_ALLCS_INITIALIZE() do { \
		PRINTF("SPI_ALLCS_INITIALIZE:\n"); \
		gpioX_setstate(GPIOK, targetxad2, 1 * targetxad2); /*  */ \
		if (gpioX_checkcfg(GPIOE, OE_CTL1_BIT, GPIO_CFG_OUT)) break; /* preventing power hang-off */ \
		PRINTF("SPI_ALLCS_INITIALIZE 2:\n"); \
		\
		gpioX_setstate(GPIOE, OE_CTL1_BIT, 1 * OE_CTL1_BIT); /*  */ \
		gpioX_prog(GPIOE, OE_CTL1_BIT, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
		\
		gpioX_setstate(GPIOK, targetnvram, 1 * targetnvram); /*  */ \
		gpioX_prog(GPIOK, targetnvram, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
		\
		gpioX_setstate(GPIOE, targetctl1, 1 * targetctl1); /*  */ \
		gpioX_prog(GPIOE, targetctl1, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
		\
		gpioX_setstate(GPIOK, targetadck, 1 * targetadck); /*  */ \
		gpioX_prog(GPIOK, targetadck, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
		\
		gpioX_setstate(GPIOK, targetxad2, 1 * targetxad2); /*  */ \
		gpioX_prog(GPIOK, targetxad2, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
		\
		gpioX_setstate(GPIOB, targetfpga1only, 1 * targetfpga1only); /*  */ \
		gpioX_prog(GPIOB, targetfpga1only, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
		\
		gpioX_setstate(GPIOE, targetfpga1gate, 1 * targetfpga1gate); /*  */ \
		gpioX_prog(GPIOE, targetfpga1gate, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_NONE); /*  */ \
	} while (0)
	/* разрешение обмена с FPGA  использованием SPI */
	#define TARGET_FPGA_GATE(_on) do { \
		 gpioX_setstate(GPIOE, targetfpga1gate, ! (_on) * targetfpga1gate); \
	} while (0)

	// MOSI & SCK port
	#define	SPI_SCLK_BIT			(UINT32_C(1) << 5)	// PL5 S_SPI0_CLK
	#define	SPI_MOSI_BIT			(UINT32_C(1) << 6)	// PL6 S_SPI0_MOSI
	#define	SPI_MISO_BIT			(UINT32_C(1) << 7)	// PL7 S_SPI0_MISO

	/* Выводы соединения с QSPI BOOT NOR FLASH */
	//#define SPDIF_SCLK_BIT (UINT32_C(1) << 2)	// PC2 SPI0_CLK
	//#define SPDIF_NCS_BIT (UINT32_C(1) << 3)	// PC3 SPI0_CS
	//#define SPDIF_MOSI_BIT (UINT32_C(1) << 4)	// PC4 SPI0_MOSI
	//#define SPDIF_MISO_BIT (UINT32_C(1) << 5)	// PC5 SPI0_MISO
	//#define SPDIF_D2_BIT (UINT32_C(1) << 6)		// PC6 SPI0_WP/D2
	//#define SPDIF_D3_BIT (UINT32_C(1) << 7)		// PC7 SPI0_HOLD/D3

	#define	SPIHARD_CCU_CLK_REG (S_PRCM->S_SPI_CLK_REG)
	#define	SPIHARD_CCU_BGR_REG (S_PRCM->S_SPI_BGR_REG)
	#define SPIHARD_CCU_CLK_SRC_SEL_VAL 0x00	/* A733: 0X00: osc24m */
	#define HARDWARE_SPI_FREQ (allwnr_a733_get_s_spi_freq())

	#define	SPIHARD_PTR S_SPI	/* 0 - SPI0, 1: SPI1... */
	#define	SPIDFHARD_PTR SPIHARD_PTR
	#define SPIDFHARD_IX SPIHARD_IX

	#define HARDWARE_FPGA_LOADER_SPIHARD_PTR SPIHARD_PTR
	#define HARDWARE_FPGA_FIR_SPIHARD_PTR SPIHARD_PTR

	// сделать зависящим от target
	#define SPI_GET_PTR(target) SPIHARD_PTR//((targetnone == (target)) ? HARDWARE_FPGA_LOADER_SPIHARD_PTR : SPIHARD_PTR )

	#define HARDWARE_S_SPI0_INITIALIZE() do { \
		s_gpioX_prog(S_GPIOL, SPI_SCLK_BIT, GPIO_CFG_AF4, GPIO_DRV_3, GPIO_PULL_NONE); 	/* PL5 SPI1_CLK */ \
		s_gpioX_prog(S_GPIOL, SPI_MOSI_BIT, GPIO_CFG_AF4, GPIO_DRV_3, GPIO_PULL_NONE); 	/* PL6 SPI1_MOSI */ \
		s_gpioX_prog(S_GPIOL, SPI_MISO_BIT, GPIO_CFG_AF4, GPIO_DRV_3, GPIO_PULL_NONE); 	/* PL7 S_SPI0_MISO */ \
	} while (0)
	#define WITHSSPI0HW	1	// Use S_SPI

#endif /* WITHSPIHW */

// WITHUART0HW
#define HARDWARE_UART0_INITIALIZE() do { \
		gpioX_prog(GPIOB, UINT32_C(1) << 0, GPIO_CFG_AF3, GPIO_DRV_1, GPIO_PULL_NONE); 	/* PB0 UART0_TX */ \
		gpioX_prog(GPIOB, UINT32_C(1) << 1, GPIO_CFG_AF3, GPIO_DRV_0, GPIO_PULL_UP); 	/* PB1 UART0_RX - pull-up RX data */ \
	} while (0)

// WITHUART2HW
// Используется периферийный контроллер последовательного порта UART2 (rear panel) */
#define HARDWARE_UART2_INITIALIZE() do { \
		gpioX_prog(GPIOJ, UINT32_C(1) << 26, GPIO_CFG_AF5, GPIO_DRV_1, GPIO_PULL_NONE); /* PJ26 UART2-TX */ \
		gpioX_prog(GPIOJ, UINT32_C(1) << 27, GPIO_CFG_AF5, GPIO_DRV_0, GPIO_PULL_UP); 	/* PJ27 UART2-RX - pull-up RX data */ \
	} while (0)

#if WITHKEYBOARD


	#define TARGET_POWERBTN_BIT (UINT32_C(1) << 24)	// PJ24 - ~POWERON_CPU signal
	#define TARGET_POWERBTN_GET	((gpioX_getinputs(GPIOJ) & TARGET_POWERBTN_BIT) == 0)

	#define HARDWARE_KBD_INITIALIZE() do { \
			gpioX_prog(GPIOJ, TARGET_POWERBTN_BIT, GPIO_CFG_IN, GPIO_DRV_0, GPIO_PULL_UP); 	/* PJ24: pull-up button */ \
		} while (0)

#else /* WITHKEYBOARD */

	#define HARDWARE_KBD_INITIALIZE() do { \
		} while (0)

#endif /* WITHKEYBOARD */

#if 1
	#define WITHTWIHW 	1	/* Использование аппаратного контроллера TWI (I2C) */
	#define WITHSTWI0HW 1	// S_TWI0

	// PMU control
	// PL0 S_TWI0_SCK
	// PL1 S_TWI0_SDL
	#define TARGET_S_TWI_TWCK		(UINT32_C(1) << 0)
	#define TARGET_S_TWI_TWD		(UINT32_C(1) << 1)
	// Сброс подчинённых устройств
	#define	HARDWARE_S_TWI0_RESET() do { \
		const uint_fast32_t SDA = TARGET_S_TWI_TWD; \
		const uint_fast32_t SCL = TARGET_S_TWI_TWCK; \
		s_gpioX_setstate(S_GPIOL, SDA, 0); \
		s_gpioX_setstate(S_GPIOL, SCL, 0); \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL1 - S_TWI0_SDA */ \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL0 - S_TWI0_SCK */ \
		local_delay_us(10); \
		if (! (s_gpioX_getinputs(S_GPIOL) & SCL)) break; \
		unsigned i; for (i = 0; i < 9; ++ i) { \
			s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_UP); /* PL0 - S_TWI0_SCK */ \
			local_delay_us(10); \
			s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL0 - S_TWI0_SCK */ \
			local_delay_us(10); \
			if (s_gpioX_getinputs(S_GPIOL) & SDA) break; \
		} \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_UP); /* PL0 - S_TWI0_SCK */ \
		local_delay_us(10); \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_UP); /* PL1 - S_TWI0_SDA */ \
		local_delay_us(10); \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL1 - S_TWI0_SCK */ \
		local_delay_us(10); \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL0 - S_TWI0_SDA */ \
		local_delay_us(10); \
	} while (0)
	// Инициализация битов портов ввода-вывода для аппаратной реализации I2C
	// присоединение выводов к периферийному устройству
	#define	HARDWARE_S_TWI0_INITIALIZE() do { \
		const uint_fast32_t SDA = TARGET_S_TWI_TWD; \
		const uint_fast32_t SCL = TARGET_S_TWI_TWCK; \
		HARDWARE_S_TWI0_RESET(); \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_AF2, GPIO_DRV_1, GPIO_PULL_UP); /* PL0 - S_TWI0_SCK */ \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_AF2, GPIO_DRV_1, GPIO_PULL_UP); /* PL1 - S_TWI0_SDA */ \
	} while (0)
	#define	TWIHARD_S_TWI0_FREQ (allwnr_a733_get_s_twi_freq()) // APBS2_CLK allwnr_a733_get_apb2_freq() or allwnr_a733_get_apbs2_freq()
	#define TWIHARD_S_PTR S_TWI0
#endif

#if 1
	#define WITHTWIHW 	1	/* Использование аппаратного контроллера TWI (I2C) */
	#define WITHSTWI1HW 1	// S_TWI1

	// PL8 S_TWI1-SCK
	// PL9 S_TWI1-SDA
	#define TARGET_TWI_TWCK		(UINT32_C(1) << 8)
	#define TARGET_TWI_TWD		(UINT32_C(1) << 9)

	// Сброс подчинённых устройств
	#define	HARDWARE_S_TWI1_RESET() do { \
		const uint_fast32_t SDA = TARGET_TWI_TWD; \
		const uint_fast32_t SCL = TARGET_TWI_TWCK; \
		s_gpioX_setstate(S_GPIOL, SDA, 0); \
		s_gpioX_setstate(S_GPIOL, SCL, 0); \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL9 - TWI1_SDA */ \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL8 - TWI1_SCK */ \
		local_delay_us(10); \
		if (! (s_gpioX_getinputs(S_GPIOL) & SCL)) break; \
		unsigned i; for (i = 0; i < 9; ++ i) { \
			s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_UP); /* PL8 - TWI1_SCK */ \
			local_delay_us(10); \
			s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL8 - TWI0_SCK */ \
			local_delay_us(10); \
			if (s_gpioX_getinputs(S_GPIOL) & SDA) break; \
		} \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_UP); /* PL8 - TWI1_SCK */ \
		local_delay_us(10); \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_OUT, GPIO_DRV_1, GPIO_PULL_UP); /* PL9 - TWI1_SDA */ \
		local_delay_us(10); \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL8 - TWI1_SCK */ \
		local_delay_us(10); \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_IN, GPIO_DRV_1, GPIO_PULL_UP); /* PL9 - TWI1_SDA */ \
		local_delay_us(10); \
	} while (0)
	// Инициализация битов портов ввода-вывода для аппаратной реализации I2C
	// присоединение выводов к периферийному устройству
	#define	HARDWARE_S_TWI1_INITIALIZE() do { \
		const uint_fast32_t SDA = TARGET_TWI_TWD; \
		const uint_fast32_t SCL = TARGET_TWI_TWCK; \
		HARDWARE_S_TWI1_RESET(); \
		s_gpioX_prog(S_GPIOL, SCL, GPIO_CFG_AF2, GPIO_DRV_1, GPIO_PULL_UP); /* PL8 - S_TWI1_SCK */ \
		s_gpioX_prog(S_GPIOL, SDA, GPIO_CFG_AF2, GPIO_DRV_1, GPIO_PULL_UP); /* PL9 - S_TWI1_SDA */ \
	} while (0)
	#define	TWIHARD_S_TWI1_FREQ (allwnr_a733_get_twi_freq()) // APBS2_CLK allwnr_a733_get_apb2_freq() or allwnr_a733_get_apbs2_freq()
	#define	TWIHARD_PTR S_TWI1

#endif /* WITHTWISW || WITHTWIHW */

#if 1//WITHFPGAWAIT_AS || WITHFPGALOAD_PS

	/* outputs */
	#define FPGA_NCONFIG_PORT_S(v)	do { gpioX_setstate(GPIOB, (v), !! (1) * (v)); local_delay_us(5); } while (0)
	#define FPGA_NCONFIG_PORT_C(v)	do { gpioX_setstate(GPIOB, (v), !! (0) * (v)); local_delay_us(5); } while (0)
	#define FPGA_NCONFIG_BIT		(UINT32_C(1) << 10)	/* PB10 bit connected to nCONFIG pin ALTERA FPGA */

	/* inputs */
	#define FPGA_CONF_DONE_INPUT	gpioX_getinputs(GPIOB)
	#define FPGA_CONF_DONE_BIT		(UINT32_C(1) << 4)	/* PB4 bit connected to CONF_DONE pin ALTERA FPGA */

	#define FPGA_NSTATUS_INPUT		gpioX_getinputs(GPIOB)
	#define FPGA_NSTATUS_BIT		(UINT32_C(1) << 9)	/* PB9 bit connected to NSTATUS pin ALTERA FPGA */

	#define FPGA_INIT_DONE_INPUT	gpioX_getinputs(GPIOB)
	#define FPGA_INIT_DONE_BIT		(UINT32_C(1) << 3)	/* PB3 bit connected to INIT_DONE pin ALTERA FPGA */

	/* Инициадизация выводов GPIO процессора для получения состояния и управлением загрузкой FPGA */
	#define HARDWARE_FPGA_LOADER_INITIALIZE() do { \
			arm_hardware_pioe_outputs20m(targetfpga1gate, 1 * targetfpga1gate); /* PE14 */ \
			arm_hardware_piob_outputs(FPGA_NCONFIG_BIT, FPGA_NCONFIG_BIT); \
			arm_hardware_piob_inputs(FPGA_NSTATUS_BIT); \
			arm_hardware_piob_inputs(FPGA_CONF_DONE_BIT); \
			arm_hardware_piob_inputs(FPGA_INIT_DONE_BIT); \
			local_delay_us(5); \
		} while (0)

	/* необходимость функции под вопросом (некоторые FPGA не грузятся с этой процедурой) */
	#define HARDWARE_FPGA_RESET() do { \
		board_fpga_loader_initialize(); \
		board_fpga_reset(); \
	} while (0)

	/* Проверяем, проинициализировалась ли FPGA (вошла в user mode). */
	/*
		After the option bit to enable INIT_DONE is programmed into the device (during the first
		frame of configuration data), the INIT_DONE pin goes low.
		When initialization is complete, the INIT_DONE pin is released and pulled high. 
		This low-to-high transition signals that the device has entered user mode.
	*/
	#define HARDWARE_FPGA_IS_USER_MODE() ((FPGA_INIT_DONE_INPUT & FPGA_INIT_DONE_BIT) != 0)
#else

	/* необходимость функции под вопросом (некоторые FPGA не грузятся с этой процедурой) */
	#define HARDWARE_FPGA_RESET() do { \
		board_fpga_loader_initialize(); \
		board_fpga_reset(); \
	} while (0)

#endif /* WITHFPGAWAIT_AS || WITHFPGALOAD_PS */

#if 1
	// Биты доступа к массиву коэффициентов FIR фильтра в FPGA

	// FPGA PIN_23
	#define TARGET_FPGA_FIR_CS_PORT_C(v)	do { gpioX_setstate(GPIOD, (v), !! (0) * (v)); local_delay_us(1); } while (0) // do { GPIOC->BSRR = BSRR_C(v); (void) GPIOC->BSRR; } while (0)
	#define TARGET_FPGA_FIR_CS_PORT_S(v)	do { gpioX_setstate(GPIOD, (v), !! (1) * (v)); local_delay_us(1); } while (0) // do { GPIOC->BSRR = BSRR_S(v); (void) GPIOC->BSRR; } while (0)
	#define TARGET_FPGA_FIR_CS_BIT (UINT32_C(1) << 19)	/* PD19 - fir CS ~FPGA_FIR_CLK */

	// FPGA PIN_8
	#define TARGET_FPGA_FIR1_WE_PORT_C(v)	do { gpioX_setstate(GPIOD, (v), !! (0) * (v)); local_delay_us(1); } while (0) // do { GPIOD->BSRR = BSRR_C(v); (void) GPIOD->BSRR; } while (0)
	#define TARGET_FPGA_FIR1_WE_PORT_S(v)	do { gpioX_setstate(GPIOD, (v), !! (1) * (v)); local_delay_us(1); } while (0) // do { GPIOD->BSRR = BSRR_S(v); (void) GPIOD->BSRR; } while (0)
	#define TARGET_FPGA_FIR1_WE_BIT (UINT32_C(1) << 17)	/* PD17 - fir1 WE */

	// FPGA PIN_7
	#define TARGET_FPGA_FIR2_WE_PORT_C(v)	do { gpioX_setstate(GPIOD, (v), !! (0) * (v)); local_delay_us(1); } while (0) // do { GPIOD->BSRR = BSRR_C(v); (void) GPIOD->BSRR; } while (0)
	#define TARGET_FPGA_FIR2_WE_PORT_S(v)	do { gpioX_setstate(GPIOD, (v), !! (1) * (v)); local_delay_us(1); } while (0) // do { GPIOD->BSRR = BSRR_S(v); (void) GPIOD->BSRR; } while (0)
	#define TARGET_FPGA_FIR2_WE_BIT (UINT32_C(1) << 18)	/* PD18 - fir2 WE */

	#define TARGET_FPGA_FIR_INITIALIZE() do { \
			arm_hardware_piod_outputs2m(TARGET_FPGA_FIR1_WE_BIT, TARGET_FPGA_FIR1_WE_BIT); \
			arm_hardware_piod_outputs2m(TARGET_FPGA_FIR2_WE_BIT, TARGET_FPGA_FIR2_WE_BIT); \
			arm_hardware_piod_outputs2m(TARGET_FPGA_FIR_CS_BIT, TARGET_FPGA_FIR_CS_BIT); \
		} while (0)
#endif

#if 0
	/* получение состояния переполнения АЦП */
	#define TARGET_FPGA_OVF_INPUT		gpioX_getinputs(GPIOE)
	#define TARGET_FPGA_OVF_BIT			(UINT32_C(1) << 1)	// PE1
	#define TARGET_FPGA_OVF_GET			((TARGET_FPGA_OVF_INPUT & TARGET_FPGA_OVF_BIT) == 0)	// 1 - overflow active
	#define TARGET_FPGA_OVF_INITIALIZE() do { \
				arm_hardware_pioe_inputs(TARGET_FPGA_OVF_BIT); \
			} while (0)
#else
	#define TARGET_FPGA_OVF_GET			(board_fpgastatus_getovf())
#endif

#if WITHCPUDACHW
	/* включить нужные каналы */
	#define HARDWARE_DAC_INITIALIZE() do { \
			DAC1->CR = DAC_CR_EN1; /* DAC1 enable */ \
		} while (0)
	#define HARDWARE_DAC_ALC(v) do { /* вывод 12-битного значения на ЦАП - канал 1 */ \
			DAC1->DHR12R1 = (v); /* DAC1 set value */ \
		} while (0)

#else /* WITHCPUDACHW */
	#define HARDWARE_DAC_INITIALIZE() do { \
		} while (0)

#endif /* WITHCPUDACHW */

#if WITHUSBHW

	#define	USBD_HS_FS_INITIALIZE() do { \
	} while (0)
	#define	USBD_HS_ULPI_INITIALIZE() do { \
	} while (0)
	#define	USBD_EHCI_INITIALIZE() do { \
	} while (0)

#else /* WITHUSBHW */

	#define	USBD_EHCI_INITIALIZE() do { \
	} while (0)

#endif /* WITHUSBHW */

#if WITHISBOOTLOADER
	#define	HARDWARE_DCDC_INITIALIZE() do { \
	} while (0)
#elif WITHDCDCFREQCTL
	// ST ST1S10 Synchronizable switching frequency from 400 kHz up to 1.2 MHz
	#define WITHHWDCDCFREQMIN 400000L
	#define WITHHWDCDCFREQMAX 1200000L
	#define HARDWARE_DCDC_PWMCH 5	/* PWM5 */

	// PA12 - DC-DC synchro output
	// PWM5 AF2
	#define	HARDWARE_DCDC_INITIALIZE() do { \
		hardware_dcdcfreq_pwm_initialize(HARDWARE_DCDC_PWMCH); \
		arm_hardware_pioa_altfn2m((UINT32_C(1) << 12), GPIO_CFG_AF2); /* PA12 - PWM5 */ \
	} while (0)
	#define HARDWARE_DCDC_SETDIV(f) do { \
		hardware_dcdcfreq_pwm_setdiv(HARDWARE_DCDC_PWMCH, f); \
	} while (0)
#else /* WITHDCDCFREQCTL */
	#define	HARDWARE_DCDC_INITIALIZE() do { \
	} while (0)
	#define HARDWARE_DCDC_SETDIV(f) do { \
		(void) (f); \
	} while (0)
#endif /* WITHDCDCFREQCTL */

#if WITHBLPWMCTL
	/* Управление яркостью подсветки через выход PWN */
	#define WITHLCDBACKLIGHTOFF	1	// Имеется управление включением/выключением подсветки дисплея
	#define WITHLCDBACKLIGHT	1	// Имеется управление яркостью дисплея
	#define WITHLCDBACKLIGHTMIN	1	// Нижний предел регулировки (показываемый на дисплее)
	#define WITHLCDBACKLIGHTMAX	5	// Верхний предел регулировки (показываемый на дисплее)
	#define WITHLCDBACKLIGHTDEF	5	// значение яркости по уиолчанию
	//#define WITHKBDBACKLIGHT	1	// Имеется управление подсветкой клавиатуры
	/* установка яркости и включение/выключение преобразователя подсветки */
	/* Яркость Управлятся через PWM */
	#define HARDWARE_BL_PWMCH 4	/* PWM0-4 */
	#define HARDWARE_BL_FREQ 	10000	/* Частота PWM управления подсветкой */
	#define	HARDWARE_BL_INITIALIZE() do { \
		const portholder_t ENmask = (UINT32_C(1) << 22); /* PD22 */ \
		hardware_dcdcfreq_pwm_initialize(HARDWARE_BL_PWMCH); \
		arm_hardware_piod_altfn2m(ENmask, GPIO_CFG_AF2); /* PD22 - PWM0-4 */ \
	} while (0)
	// en: 0/1, level=WITHLCDBACKLIGHTMIN..WITHLCDBACKLIGHTMAX
	// level=WITHLCDBACKLIGHTMIN не приводит к выключениию подсветки
	#define HARDWARE_BL_SET(en, level) do { \
		hardware_bl_pwm_set_duty(HARDWARE_BL_PWMCH, HARDWARE_BL_FREQ, !! (en) * (level) * BOARD_PWM_DUTY_MAX / WITHLCDBACKLIGHTMAX); \
		arm_hardware_piod_altfn50(UINT32_C(1) << 0, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD0 LVDS0_V0P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 1, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD1 LVDS0_V0N */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 2, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD2 LVDS0_V1P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 3, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD3 LVDS0_V1N */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 4, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD4 LVDS0_V2P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 5, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD5 LVDS0_V2N */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 6, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD6 LVDS0_CKP */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 7, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD7 LVDS0_CKN */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 8, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD8 LVDS0_V3P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 9, (en) ? GPIO_CFG_AF3 : GPIO_CFG_IODISABLE); 	/* PD9 LVDS0_V3N */ \
	} while (0)

#else /* WITHBLPWMCTL */

	/* Аналоговое управление яркостью подсветки */
	/* Заглушка для работы без дисплея */
	#define WITHLCDBACKLIGHTMIN	0
	#define WITHLCDBACKLIGHTMAX	1	// Верхний предел регулировки (показываемый на дисплее)
	/* BL0: PA12. BL1: PA11, EN: PD28  */
	#define	HARDWARE_BL_INITIALIZE() do { \
		const portholder_t ENmask = (UINT32_C(1) << 22); /* PD22 */ \
		arm_hardware_piod_outputs(ENmask, 1 * ENmask); /* PD22 - PWM0-4 */ \
	} while (0)

	/* установка яркости и включение/выключение преобразователя подсветки */
	/* LCD_BL_ADJ0: PA12, LCD_BL_ADJ1: PA11, LCD_BL_ENABLE:PD28 */
	/* level: начиная от WITHLCDBACKLIGHTMIN */
	#define HARDWARE_BL_SET(en, level) do { \
		const portholder_t ENmask = (UINT32_C(1) << 22); /* PD22 */ \
		gpioX_setstate(GPIOD, ENmask, !! (en) * ENmask); \
	} while (0)

#endif /* WITHBLPWMCTL */

#if WITHLTDCHW

	// LCD FRM Control Register (Default Value: 0x0000_0000)
	//#define TCON_FRM_MODE_VAL 0//((UINT32_C(1) << 31) | (UINT32_C(1) << 6) | (UINT32_C(0) << 5) | (UINT32_C(1) << 4))	// 16 bit panel connected
	#define TCON_FRM_MODE_VAL 0//((UINT32_C(1) << 31) | (UINT32_C(0) << 6) | (UINT32_C(0) << 5)| (UINT32_C(0) << 4))	// 18 bit panel connected
	//#define TCON_FRM_MODE_VAL 0	// 24 bit panel

	/* demode values: 0: static signal, 1: DE controlled */
	#define HARDWARE_LTDC_INITIALIZE(demode) do { \
	} while (0)

	/* управление состоянием сигнала DISP панели */
	/* demode values: 0: static signal, 1: DE controlled */
	#define HARDWARE_LTDC_SET_DISP(state) do { \
	} while (0)

	#define LCD_LVDS_IF_REG_VALUE ( \
		(UINT32_C(1) << 31) |	/* LCD_LVDS_EN */ \
		(UINT32_C(0) << 30) |	/* LCD_LVDS_LINK: 0: single link */ \
		(! UINT32_C(1) << 27) |	/* LCD_LVDS_MODE 1: JEIDA mode (0 for THC63LVDF84B converter) */ \
		(UINT32_C(0) << 26) |	/* LCD_LVDS_BITWIDTH 0: 24-bit */ \
		(UINT32_C(1) << 20) |	/* LCD_LVDS_CLK_SEL 1: LCD CLK */ \
		0 * (UINT32_C(1) << 25) |		/* LCD_LVDS_DEBUG_EN */ \
		0 * (UINT32_C(1) << 24) |		/* LCD_LVDS_DEBUG_MODE */ \
		0 * (UINT32_C(1) << 4) |				/* LCD_LVDS_CLK_POL: 0: reverse, 1: normal */ \
		0 * 0x0F * (UINT32_C(1) << 0) |		/* LCD_LVDS_DATA_POL: 0: reverse, 1: normal */ \
		0)

	#define HARDWARE_LVDS_INITIALIZE() do { \
		arm_hardware_piod_altfn50(UINT32_C(1) << 0, GPIO_CFG_AF3); 	/* PD0 LVDS0_V0P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 1, GPIO_CFG_AF3); 	/* PD1 LVDS0_V0N */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 2, GPIO_CFG_AF3); 	/* PD2 LVDS0_V1P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 3, GPIO_CFG_AF3); 	/* PD3 LVDS0_V1N */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 4, GPIO_CFG_AF3); 	/* PD4 LVDS0_V2P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 5, GPIO_CFG_AF3); 	/* PD5 LVDS0_V2N */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 6, GPIO_CFG_AF3); 	/* PD6 LVDS0_CKP */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 7, GPIO_CFG_AF3); 	/* PD7 LVDS0_CKN */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 8, GPIO_CFG_AF3); 	/* PD8 LVDS0_V3P */ \
		arm_hardware_piod_altfn50(UINT32_C(1) << 9, GPIO_CFG_AF3); 	/* PD9 LVDS0_V3N */ \
	} while (0)

	#define HARDWARE_HDMI_INITIALIZE() do { \
	} while (0)

	#if WITHHDMITVHW
		//	CON_TV0 controls HDMI interface
		//	CON_TV1 controls eDP interface
		#define	TCONTV_IX 0	/* 0 - TCON_TV0, 1: TCON_TV1 */
		#define	TCONTV_DEPORT TG_DE2TCONTV0	/*  */
		#define	TCONTV_PTR TCON_TV0	/* 0 - TCON_TV0, 1: TCON_TV0 */
		//#define	TCONTV_CCU_CLK_REG (CCU->TCON_TV0_CLK_REG)	/* 0 - TCON_LCD0, 1: TCON_LCD1, 2: TCON_TV0, 3: TCON_TV1 */
		#define	TCONTV_CCU_BGR_REG (CCU->TCONTV0_BGR_REG)	/* 0 - TCON_TV0, 1: TCON_TV1 */
		#define TCONTV_IRQ TCON_TV0_IRQn
		#define TCONTV_GINT0_REG (TCON_TV0->TV_GINT0_REG)
		#define BOARD_TCONTVFREQ (allwnr_a733_get_tcon_tv0_freq())
		#define RTMIXIDTV 2	/* 1 or 2 for RTMIX0 or RTMIX1:  DE_PORT1->TCON_TV0, DE_PORT0->TCON_LCD0 */
	#endif
	#if 1
		// LCD
		#define	TCONLCD_IX 0	/* 0 - TCON_LCD0, 1: TCON_LCD1 */
		#define	TCONLCD_DEPORT TG_DE2TCONLCD0	/*  */
		#define	TCONLCD_PTR TCON_LCD0	/* 0 - TCON_LCD0, 1: TCON_LCD1 */
		#define	TCONLCD_CCU_CLK_REG (CCU->TCON_LCD0_CLK_REG)	/* 0 - TCON_LCD0, 1: TCON_LCD1 */
		#define	TCONLCD_CCU_BGR_REG (CCU->TCON_LCD_BGR_REG)	/* 0 - TCON_LCD0, 1: TCON_LCD1 */
		#define BOARD_TCONLCDFREQ (allwnr_a733_get_v0_tconlcd0_freq())
		#define TCONLCD_IRQ TCON0_LCD0_IRQn
		#define TCONLCD_GINT0_REG (TCON_LCD0->LCD_GINT0_REG)
		#define TCONLCD_LVDSIX 0	/* 0: LVDS0 - если выполнять инициализацию DSI1 - будут программироваться выходы PD10..PD19 вне зависимости от GPIO */
		#define RTMIXIDLCD 1	/* 1 or 2 for RTMIX0 or RTMIX1:  DE_PORT1->TCON_TV0, DE_PORT0->TCON_LCD0 */
	#endif

	#if 0
		#define	TVENCODER_IX 0	/* 0 -TVE0 */
		#define	TVENCODER_PTR TVE0	/* 0 - TVE0 */
		#define	TVENCODER_BASE TVE0_BASE	/* 0 - TVE0 */
		#define	TVE_CCU_CLK_REG (CCU->TVE0_CLK_REG)	/* 0 - TVE0, 1: TVE1 */
		#define	TVE_CCU_BGR_REG (CCU->TVE_BGR_REG)	/* 0 - TVE0, 1: TVE1 */
		#define BOARD_TVEFREQ (allwnr_a733_get_tve0_freq())
	#endif

#endif /* WITHLTDCHW */


#if defined (TSC1_TYPE) && (TSC1_TYPE == TSC_TYPE_STMPE811)

	void stmpe811_interrupt_handler(void * ctx);

	#define BOARD_STMPE811_INT_PIN (UINT32_C(1) << 4)		/* PL4 : TSC interrupt */

	#define BOARD_STMPE811_INT_CONNECT() do { \
		static einthandler_t h; \
		arm_hardware_piol_inputs(BOARD_STMPE811_INT_PIN); \
		arm_hardware_piol_updown(BOARD_STMPE811_INT_PIN, BOARD_STMPE811_INT_PIN, 0); \
		arm_hardware_piol_onchangeinterrupt(BOARD_STMPE811_INT_PIN, 1 * BOARD_STMPE811_INT_PIN, 0 * BOARD_STMPE811_INT_PIN, ARM_SYSTEM_PRIORITY, TARGETCPU_SYSTEM, & h, stmpe811_interrupt_handler); \
	} while (0)
#endif /* defined (TSC1_TYPE) && (TSC1_TYPE == TSC_TYPE_STMPE811) */

#define BOARD_BLINK_BIT (UINT32_C(1) << 2)	// PL2 BOOT_LED
#define BOARD_FRONT_RED_BIT (UINT32_C(1) << 12)	// PL12 FRONTLED_RED
#define BOARD_FRONT_GREEN_BIT (UINT32_C(1) << 13)	// PL13 FRONTLED_GREEN

#define BOARD_BLINK_INITIALIZE() do { \
	enum { state = 1 }; \
	s_gpioX_prog(S_GPIOL, BOARD_BLINK_BIT, GPIO_CFG_OUT, GPIO_DRV_3, GPIO_PULL_NONE); \
	s_gpioX_prog(S_GPIOL, BOARD_FRONT_RED_BIT, GPIO_CFG_OUT, GPIO_DRV_3, GPIO_PULL_NONE); \
	s_gpioX_prog(S_GPIOL, BOARD_FRONT_GREEN_BIT, GPIO_CFG_OUT, GPIO_DRV_3, GPIO_PULL_NONE); \
	s_gpioX_setstate(S_GPIOL, BOARD_BLINK_BIT, !! (state) * BOARD_BLINK_BIT); \
	s_gpioX_setstate(S_GPIOL, BOARD_FRONT_RED_BIT, !! (state) * BOARD_FRONT_RED_BIT); \
	s_gpioX_setstate(S_GPIOL, BOARD_FRONT_GREEN_BIT, !! (state) * BOARD_FRONT_GREEN_BIT); \
} while (0)

#define BOARD_BLINK_SETSTATE(state) do { \
	s_gpioX_setstate(S_GPIOL, BOARD_BLINK_BIT, !! (state) * BOARD_BLINK_BIT); \
	s_gpioX_setstate(S_GPIOL, BOARD_FRONT_RED_BIT, !! (state) * BOARD_FRONT_RED_BIT); \
	s_gpioX_setstate(S_GPIOL, BOARD_FRONT_GREEN_BIT, !! (state) * BOARD_FRONT_GREEN_BIT); \
} while (0)

/* для тестов загрузчика */
#define BOARD_BLINK_INITIALIZE_UNSAFE() do { \
	s_gpioX_progUnsafe(S_GPIOL, BOARD_BLINK_BIT, GPIO_CFG_OUT, GPIO_DRV_3, GPIO_PULL_NONE); \
	s_gpioX_progUnsafe(S_GPIOL, BOARD_FRONT_RED_BIT, GPIO_CFG_OUT, GPIO_DRV_3, GPIO_PULL_NONE); \
	s_gpioX_progUnsafe(S_GPIOL, BOARD_FRONT_GREEN_BIT, GPIO_CFG_OUT, GPIO_DRV_3, GPIO_PULL_NONE); \
} while (0)

	/* для тестов загрузчика */
#define BOARD_BLINK_SETSTATE_UNSAFE(state) do { \
	s_gpioX_setstateUnsafe(S_GPIOL, BOARD_BLINK_BIT, !! (state) * BOARD_BLINK_BIT); \
	s_gpioX_setstateUnsafe(S_GPIOL, BOARD_FRONT_RED_BIT, !! (state) * BOARD_FRONT_RED_BIT); \
	s_gpioX_setstateUnsafe(S_GPIOL, BOARD_FRONT_GREEN_BIT, !! (state) * BOARD_FRONT_GREEN_BIT); \
} while (0)

#define BOARD_FRONT_RED_SETSTATE(state) do { \
	s_gpioX_setstate(S_GPIOL, BOARD_FRONT_RED_BIT, !! (state) * BOARD_FRONT_RED_BIT); \
} while (0)

#define BOARD_FRONT_GREEN_SETSTATE(state) do { \
	s_gpioX_setstate(S_GPIOL, BOARD_FRONT_GREEN_BIT, !! (state) * BOARD_FRONT_GREEN_BIT); \
} while (0)

/* запрос на вход в режим загрузчика */
#define BOARD_IS_USERBOOT() (board_getadc_unfiltered_u8(KI0, 0, 15) == 0)	/* проверка нажатия кнопки ATT/PRE */

#if WITHETHHW
	#define RTL8211F_PHY_ADDR           1  // Зависит от аппаратной схемы (обычно 1)
	#define HARDWARE_ETH_INITIALIZE() do { \
		const portholder_t NRSTB = UINT32_C(1) << 16; /* PH16 PHYRSTB */ \
		const unsigned a = RTL8211F_PHY_ADDR; \
		\
		arm_hardware_pioh_outputs(UINT32_C(1) << 10, !! (a & 0x01) * UINT32_C(1) << 10); 	/* PH10 PHYAD0 RGMII0_RXD3 */ \
		arm_hardware_pioh_outputs(UINT32_C(1) << 12, !! (a & 0x02) * UINT32_C(1) << 12); 	/* PH12 PHYAD1 RGMII0_RXCK */ \
		arm_hardware_pioh_outputs(UINT32_C(1) << 2, !! (a & 0x04) * UINT32_C(1) << 2); 		/* PH2 PHYAD2 RGMII0_RXCTL */ \
		arm_hardware_pioh_outputs(UINT32_C(1) << 11, 0 * UINT32_C(1) << 11); 	/* PH11 PLLOFF RGMII0_RXD2 */ \
		arm_hardware_pioh_outputs(UINT32_C(1) << 0, 0 * UINT32_C(1) << 0); 		/* PH0 TXDLY RGMII0_RXD1 */ \
		arm_hardware_pioh_outputs(UINT32_C(1) << 1, 1 * UINT32_C(1) << 1); 		/* PH1 RXDLY RGMII0_RXD0 */ \
		\
		arm_hardware_pioh_outputs(NRSTB, 0 * NRSTB); /* PH16 PHYRSTB */ \
		local_delay_ms(15); /* For a complete PHY reset, this pin must be asserted low for at least 10ms */ \
		arm_hardware_pioh_outputs(NRSTB, 1 * NRSTB); /* PH16 PHYRSTB */ \
		local_delay_ms(75); /* For a complete PHY reset, this pin must be asserted low for at least 10ms */ \
		\
		arm_hardware_pioh_altfn50(UINT32_C(1) << 10, GPIO_CFG_AF5); 	/* PH10 RGMII0_RXD3 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 11, GPIO_CFG_AF5); 	/* PH11 RGMII0_RXD2 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 0, GPIO_CFG_AF5); 		/* PH0 RGMII0_RXD1 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 1, GPIO_CFG_AF5); 		/* PH1 RGMII0_RXD0 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 12, GPIO_CFG_AF5); 	/* PH12 RGMII0_RXCK */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 2, GPIO_CFG_AF5); 		/* PH2 RGMII0_RXCTL */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 13, GPIO_CFG_AF5); 	/* PH13 RGMII0_TXD3 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 14, GPIO_CFG_AF5); 	/* PH14 RGMII0_TXD2 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 4, GPIO_CFG_AF5); 		/* PH4 RGMII0_TXD1 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 5, GPIO_CFG_AF5); 		/* PH5 RGMII0_TXD0 */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 6, GPIO_CFG_AF5); 		/* PH6 RGMII0_TXCK */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 7, GPIO_CFG_AF5); 		/* PH7 RGMII0_TXCTL */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 3, GPIO_CFG_AF5); 		/* PH3 RGMII0_CLKIN */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 8, GPIO_CFG_AF5); 		/* PH8 MDC */ \
		arm_hardware_pioh_altfn50(UINT32_C(1) << 9, GPIO_CFG_AF5); 		/* PH9 MDIO */ \
		arm_hardware_pioh_updown(UINT32_C(1) << 8, UINT32_C(1) << 8, 0); /* PH8 MDC */ \
		arm_hardware_pioh_updown(UINT32_C(1) << 9, UINT32_C(1) << 9, 0); /*  PH9 MDIO */ \
		\
	} while (0)
	// T507:
	// 	EMAC0: 10/100/1000 Mbps Ethernet port with RGMII and RMII interfaces;
	// 	EMAC1: 10/100 Mbps Ethernet port with RMII interface
	#define HARDWARE_EMAC_IX 0	// 0: EMAC0, 1: EMAC1
	#define HARDWARE_EMAC_PTR EMAC0
	#define HARDWARE_EMAC_EPHY_CLK_REG (SYS_CFG->EMAC_EPHY_CLK_REG0)
	#define HARDWARE_EMAC_IRQ EMAC0_IRQn

#endif /* WITHETHHW */

/* макроопределение, которое должно включить в себя все инициализации */
#define	HARDWARE_INITIALIZE() do { \
	arm_hardware_pioh_outputs(UINT32_C(1) << 4, 0 * UINT32_C(1) << 4); /* PH4 - BT-RST-N		- pin 34 (tied to +3.3) - from host */ \
	/* HARDWARE_FPGA_RESET(); */ \
	/*BOARD_SDCARD_DISCONNECT(); */\
	BOARD_BLINK_INITIALIZE(); \
	HARDWARE_KBD_INITIALIZE(); \
	/*HARDWARE_DAC_INITIALIZE(); */\
	HARDWARE_BL_INITIALIZE(); \
	HARDWARE_DCDC_INITIALIZE(); \
	/*TXDISABLE_INITIALIZE(); */ \
	TUNE_INITIALIZE(); \
	USBD_EHCI_INITIALIZE(); \
	HOSTBB_INITIALIZE(); \
} while (0)

// TUSB parameters
#define TUP_DCD_ENDPOINT_MAX    6

#endif /* ARM_ALW_A733_CPU_VELOCI_V7_H_INCLUDED */
