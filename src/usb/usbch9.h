/* $Id$ */
/*
*   usbch9.h
*
*   Def's for USB device communications stack - "Standard Request" layer,
*   conforming to USB 2.0 specification, Chapter 9.
*
*   Adapted from Philips PDIUSBD12 firmware library (CHAP_9.H)
*   MJB Nov.2005
*/


#ifndef __CHAP_9_H__
#define __CHAP_9_H__

#include "hardware.h"

#define UNICODE_ENGLISH     (0x0409)    /* US_English (Ref: USB_LANGIDs.pdf) */


#if CPUSTYLE_R7S721
	//  Renesas parameters
	#define HARDWARE_USBD_PIPE_ISOC_OUT	1	// ISOC OUT Аудиоданные от компьютера в TRX - D0FIFOB0
	#define HARDWARE_USBD_PIPE_ISOC_IN	2	// ISOC IN Аудиоданные в компьютер из TRX - D0FIFOB1

	#define HARDWARE_USBD_PIPE_CDC_INT	6	//
	#define HARDWARE_USBD_PIPE_CDC_INTb	7	//

	#define HARDWARE_USBD_PIPE_CDC_OUT	3	// CDC OUT Данные ком-порта от компьютера в TRX
	#define HARDWARE_USBD_PIPE_CDC_IN	4	// CDC IN Данные ком-порта в компьютер из TRX
	#define HARDWARE_USBD_PIPE_CDC_OUTb	14	// CDC OUT - без передачи данных
	#define HARDWARE_USBD_PIPE_CDC_INb	15	// CDC IN - без передачи данных
	#define HARDWARE_USBD_PIPE_RNDIS_OUT	12	// RNDIS OUT Данные RNDIS от компьютера в TRX
	#define HARDWARE_USBD_PIPE_RNDIS_IN		13	// RNDIS IN Данные RNDIS в компьютер из TRX
	#define HARDWARE_USBD_PIPE_RNDIS_INT	8	//

	/* совпадает с RNDIS */
	#define HARDWARE_USBD_PIPE_CDCEEM_OUT	12	// CDC EEM OUT Данные ком-порта от компьютера в TRX
	#define HARDWARE_USBD_PIPE_CDCEEM_IN	13	// CDC EEM IN Данные ком-порта в компьютер из TRX

#endif /* CPUSTYLE_R7S721 */

// STM32F429:
//	valid EPs: dcp, 0x01/0x81, 0x02/0x82, 0x03/0x83 
// STM32F446, STM32F746:
//	valid EPs: dcp, 0x01/0x81, 0x02/0x82, 0x03/0x83, 0x04/0x84, 0x05/0x85

// IN and INT Endpoints allocation
enum
{
	ep0inxxx = 0x80,

#if WITHUSBRNDIS
	USBD_EP_RNDIS_NOTIFY,
	USBD_EP_RNDIS_IN,
#endif /* WITHUSBRNDIS */

#if WITHUSBUACIN
	USBD_EP_AUDIO_IN,	// ISOC IN Аудиоданные в компьютер из TRX
	#if (WITHRTS96 || WITHRTS192) && WITHUSBUACIN2
		USBD_EP_RTS_IN,	// ISOC IN Аудиоданные в компьютер из TRX
	#endif /* (WITHRTS96 || WITHRTS192) && WITHUSBUACIN2 */
#endif /* WITHUSBUACIN */
#if WITHUSBUACOUT && WITHUAC2
	//USBD_EP_AUDIO_IN_FB,	// ISOC OUT Аудиоданные от компьютера в TRX
#endif /* WITHUSBUACOUT */

#if WITHUSBCDCACM
		USBD_EP_CDCACM_IN,		// CDC IN Данные ком-порта в компьютер из TRX
	#if ! WITHUSBCDCACM_NOINT
			USBD_EP_CDCACM_NOTIFY,		// CDC INT состояние ком-порта в компьютер из TRX
	#endif /* ! WITHUSBCDCACM_NOINT */
		USBD_EP_CDCACM_INlast = USBD_EP_CDCACM_IN + WITHUSBCDCACM_N * 2 - 1,
#endif /* WITHUSBCDCACM */

#if WITHUSBCDCEEM
	USBD_EP_CDCEEM_IN,	// CDC IN Данные ком-порта в компьютер из TRX
#endif /* WITHUSBCDCEEM */

#if WITHUSBCDCECM
	USBD_EP_CDCECM_NOTIFY,	// CDC INT События ком-порта в компьютер из TRX
	USBD_EP_CDCECM_IN,	// CDC IN Данные ком-порта в компьютер из TRX
#endif /* WITHUSBCDCECM */

#if WITHUSBCDCNCM
	USBD_EP_CDCNCM_NOTIFY,	// CDC INT События ком-порта в компьютер из TRX
	USBD_EP_CDCNCM_IN,	// CDC IN Данные ком-порта в компьютер из TRX
#endif /* WITHUSBCDCNCM */

#if WITHUSBHID
	//USBD_EP_HIDMOUSE_NOTIFY,	// HID INT События манипулятора в компьютер из TRX
	USBD_EP_HIDKEYBOARD_NOTIFY,	// HID INT События манипулятора в компьютер из TRX
#endif /* WITHUSBHID */

#if WITHUSBDFU
		/* no endpoints need */
#endif /* WITHUSBDFU */

#if WITHUSBDMTP
	USBD_EP_MTP_NOTIFY,	// MTP INT События в компьютер из TRX
	USBD_EP_MTP_IN,		// MTP IN Данные в компьютер из TRX
#endif /* WITHUSBDMTP */

#if WITHUSBDMSC
	USBD_EP_MSC_IN,
#endif /* WITHUSBDMSC */
	//
	epincount
};

// OUT Endpoints allocation
enum
{
	ep0outxxx = 0x00,
#if ! CPUSTYLE_ALLWINNER
	// Если нет раздельной нумерации IN и OUT endpoints - продолжаем сквозную
	epoutbase = (epincount - 1) & 0x7F,
#endif /* ! CPUSTYLE_ALLWINNER */

#if WITHUSBRNDIS
	USBD_EP_RNDIS_OUT,
#endif /* WITHUSBRNDIS */

#if WITHUSBUACOUT
	USBD_EP_AUDIO_OUT,	// ISOC OUT Аудиоданные от компьютера в TRX
#endif /* WITHUSBUACOUT */

#if WITHUSBCDCACM
	USBD_EP_CDCACM_OUT,	// CDC OUT Данные ком-порта от компьютера в TRX
	USBD_EP_CDCACM_OUTlast = USBD_EP_CDCACM_OUT + (WITHUSBCDCACM_N * 1) - 1,
#endif /* WITHUSBCDCACM */

#if WITHUSBCDCEEM
	USBD_EP_CDCEEM_OUT,	// CDC OUT Данные ком-порта от компьютера в TRX
#endif /* WITHUSBCDCEEM */

#if WITHUSBCDCECM
	USBD_EP_CDCECM_OUT,	// CDC OUT Данные ком-порта от компьютера в TRX
#endif /* WITHUSBCDCECM */

#if WITHUSBCDCNCM
	USBD_EP_CDCNCM_OUT,	// CDC OUT Данные ком-порта от компьютера в TRX
#endif /* WITHUSBCDNECM */

#if WITHUSBHID
#endif /* WITHUSBHID */

#if WITHUSBDFU
		/* no endpoints need */
#endif /* WITHUSBDFU */

#if WITHUSBDMTP
	USBD_EP_MTP_OUT,	// MTP OUT Данные от компьютера в TRX
#endif /* WITHUSBDMTP */

#if WITHUSBDMSC
	USBD_EP_MSC_OUT,
#endif /* WITHUSBDMSC */
	//
	epoutcount
};


//#elif CPUSTYLE_STM32F4XX || CPUSTYLE_STM32F7XX
//#else
//	#error Unsupported USB hardware 
//#endif

enum
{
	UACOFFS_OUT48,
	UACOFFS_IN48,
	UACOFFS_IN48_OUT48,
	UACOFFS_IN48_INRTS,
	UACOFFS_INRTS,
	//
	UACOFFS_count
};

// Descriptor IDs
// Идентификаторы могут быть произвольными числами (кроме нуля)
// Применена автоматическая нумерация терминалов в каждой цепочке.
enum
{
	TERMINAL_ID_UNDEFINED = 0,

	// Не индексируем по offset
	TERMINAL_ID_SELECTOR_6,	// Input selector - вынесено из-за неудобства использования: значение проверяется

	// Иидкусируеися по offset - далее ничего нет
	TERMINAL_ID_indexbase,

	TERMINAL_ID_USBSTREAM,
	TERMINAL_ID_CLKMULTIPLIER,
	TERMINAL_ID_CLKSOURCE,
	TERMINAL_ID_FU2a_IN,		// UAC2
	TERMINAL_ID_FU2b_IN,		// UAC2
	TERMINAL_ID_FU2a_OUT,		// UAC2
	TERMINAL_ID_FU2b_OUT,		// UAC2

	TERMINAL_ID_FU1a_IN,	// UAC1
	TERMINAL_ID_FU1b_IN,		// UAC1
	TERMINAL_ID_FU1a_OUT,		// UAC1
	TERMINAL_ID_FU1b_OUT,		// UAC1

	TERMINAL_ID_count_unused
};

#define UACTEix(base, offset) ((base) + (offset) * (TERMINAL_ID_count_unused - TERMINAL_ID_indexbase))

#define TERMINAL_ID_SELECTOR_6_INPUTS 2

#define WITHPLAINDESCROPTOR	1		/* не используется множество конфигураций */

#if WITHPLAINDESCROPTOR

#if WITHUSBUAC
	#if WITHUSBUACIN2
		//#define INTERFACE_UAC_count 2	/* количество интерфейсов в одном UAC */
	#else /* WITHUSBUACIN2 */
		//#define INTERFACE_UAC_count 3	/* количество интерфейсов в одном UAC */
	#endif /* WITHUSBUACIN2 */
#endif /* WITHUSBUAC */

/* Последовательность функций в данном enum должна соответствовать порядку использования в fill_Configuration_main_group */
enum interfaces_tag
{

#if WITHUSBDFU
	/* Переместить интерфейс DFU в область меньших номеров. Утилита dfu-util 0.9 не работает с DFU на интерфейсе с индексом 10 */
	INTERFACE_DFU_CONTROL,		/* DFU control Interface */
#endif /* WITHUSBDFU */

#if WITHUSBCDCACM
	// функция виртуального последовательного порта
	INTERFACE_CDC_base,
	INTERFACE_CDC_CONTROL = INTERFACE_CDC_base,	/* CDC ACM control Interface */
	INTERFACE_CDC_DATA,		/* CDC ACM data Interface */
	INTERFACE_CDC_last = INTERFACE_CDC_base + WITHUSBCDCACM_N * 2 - 1,
#endif /* WITHUSBCDCACM */

#if WITHUSBUAC
	#if WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUTRENESAS
		// функция звукового устройства
		/* совмещённое усройство ввода/вывода (и спектр измененем параметров устройства) */
		INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out control interface */
		INTERFACE_AUDIO_MIKE,		/* USB Microphone Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
		#define INTERFACE_AUDIO_CONTROL_SPK 2222
		//#define INTERFACE_AUDIO_CONTROL_RTS 2223
		INTERFACE_AUDIO_SPK,			/* USB Speaker Standard AS Interface Descriptor - Audio Streaming Zero Bandwith */
	#elif WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUT
		// версия с совмещённым устройством IN/OUT
		INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out / transmitter input control interface */
		INTERFACE_AUDIO_MIKE,		/* USB Microphone Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
		INTERFACE_AUDIO_SPK,			/* USB Speaker Standard AS Interface Descriptor - Audio Streaming Zero Bandwith */
		#define INTERFACE_AUDIO_CONTROL_SPK 2222
		#if (WITHRTS96 || WITHRTS192) && WITHUSBUACIN2
			INTERFACE_AUDIO_CONTROL_RTS,		/* AUDIO spectrum control interface */
			INTERFACE_AUDIO_RTS,		/* USB spectrum Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
		#endif /* (WITHRTS96 || WITHRTS192) && WITHUSBUACIN2 */
	#else /* WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUT */
		#if WITHUSBUACIN2
			INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out control interface */
			INTERFACE_AUDIO_MIKE,		/* USB receiver output  Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
			INTERFACE_AUDIO_CONTROL_RTS,		/* AUDIO spectrum control interface */
			INTERFACE_AUDIO_RTS,		/* USB spectrum Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
		#elif WITHUSBUACIN
			INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out control interface */
			INTERFACE_AUDIO_MIKE,		/* USB Microphone Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
		#endif
		#if WITHUSBUACOUT
			INTERFACE_AUDIO_CONTROL_SPK,		/* AUDIO transmitter input control interface */
			INTERFACE_AUDIO_SPK,			/* USB Speaker Standard AS Interface Descriptor - Audio Streaming Zero Bandwith */
		#endif /* WITHUSBUACOUT */
	#endif /* WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUT */
#endif /* WITHUSBUAC */

#if WITHUSBRNDIS
	// функция сетевой платы
	INTERFACE_RNDIS_CONTROL,	/* RNDIS control Interface */
	INTERFACE_RNDIS_DATA,		/* RNDIS data Interface */
#endif /* WITHUSBRNDIS */

#if WITHUSBCDCEEM
	// функция сетевой платы
	INTERFACE_CDCEEM_DATA,	/* CDC ECM/CDC EEM data Interface */
#endif /* WITHUSBCDCEEM */

#if WITHUSBCDCECM
	// функция сетевой платы
	INTERFACE_CDCECM_CONTROL,	/* CDC ECM control Interface */
	INTERFACE_CDCECM_DATA,	/* CDC ECM/CDC EEM data Interface */
#endif /* WITHUSBCDCECM */

#if WITHUSBCDCNCM
	// функция сетевой платы
	INTERFACE_CDCNCM_CONTROL,	/* CDC ECM control Interface */
	INTERFACE_CDCNCM_DATA,	/* CDC ECM/CDC EEM data Interface */
#endif /* WITHUSBCDCNCM */

#if WITHUSBHID
	// функция HID
	INTERFACE_HID_CONTROL,	/* HID control Interface */
#endif /* WITHUSBHID */

#if WITHUSBDMTP
	INTERFACE_MTP_CONTROL,	/* MTP control Interface */
#endif /* WITHUSBDMTP */

#if WITHUSBDMSC
	INTERFACE_MSC_CONTROL,
#endif /* WITHUSBDMSC */
	// 
	INTERFACE_count				/* Значение для configuration descriptor */
};

#if ! WITHUSBCDCACM_NOINT

	#define USBD_CDCACM_NOTIFY_EP(base, offset) ((base) + (offset) * 2)
	#define USBD_CDCACM_OFFSET_BY_NOTIFY_EP(ep, base) (((ep) - (base)) / 2)

	#define USBD_CDCACM_IN_EP(base, offset) ((base) + (offset) * 2)
	#define USBD_CDCACM_OFFSET_BY_IN_EP(ep, base) (((ep) - (base)) / 2)

#else /* ! WITHUSBCDCACM_NOINT */

	#define USBD_CDCACM_IN_EP(base, offset) ((base) + (offset) * 1)
	#define USBD_CDCACM_OFFSET_BY_IN_EP(ep, base) (((ep) - (base)) / 1)

#endif /* ! WITHUSBCDCACM_NOINT */

#define USBD_CDCACM_OUT_EP(base, offset) ((base) + (offset) * 1)
#define USBD_CDCACM_OFFSET_BY_OUT_EP(ep, base) (((ep) - (base)) / 1)
#define USBD_CDCACM_OFFSET_BY_IFV(ifv) (((ifv) - INTERFACE_CDC_base) / 2)	/* получить номер порта по номеру интерфейса */

#define USBD_CDCACM_IFC(base, offset) ((base) + (offset) * INTERFACE_CDCACM_count)

#else /* WITHPLAINDESCROPTOR */

	#if WITHUSBRNDIS
		enum
		{

			INTERFACE_RNDIS_CONTROL,	/* RNDIS control Interface */
			INTERFACE_RNDIS_DATA,		/* RNDIS data Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBRNDIS */
	#if WITHUSBUAC
		enum
		{
		#if WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUTRENESAS
			// функция звукового устройства
			/* совмещённое усройство ввода/вывода (и спектр измененем параметров устройства) */
			INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out control interface */
			INTERFACE_AUDIO_MIKE,		/* USB Microphone Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
			#define INTERFACE_AUDIO_CONTROL_SPK 2222
			//#define INTERFACE_AUDIO_CONTROL_RTS 2223
			INTERFACE_AUDIO_SPK,			/* USB Speaker Standard AS Interface Descriptor - Audio Streaming Zero Bandwith */
		#elif WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUT
			// версия с совмещённым устройством IN/OUT
			INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out / transmitter input control interface */
			INTERFACE_AUDIO_MIKE,		/* USB Microphone Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
			INTERFACE_AUDIO_SPK,			/* USB Speaker Standard AS Interface Descriptor - Audio Streaming Zero Bandwith */
			#define INTERFACE_AUDIO_CONTROL_SPK 2222
			#if WITHRTS96 || WITHRTS192
				INTERFACE_AUDIO_CONTROL_RTS,		/* AUDIO spectrum control interface */
				INTERFACE_AUDIO_RTS,		/* USB spectrum Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
			#endif /* WITHRTS96 || WITHRTS192 */
		#else /* WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUT */
			#if WITHUSBUACIN2
				INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out control interface */
				INTERFACE_AUDIO_MIKE,		/* USB receiver output  Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
				INTERFACE_AUDIO_CONTROL_RTS,		/* AUDIO spectrum control interface */
				INTERFACE_AUDIO_RTS,		/* USB spectrum Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
			#elif WITHUSBUACIN
				INTERFACE_AUDIO_CONTROL_MIKE,		/* AUDIO receiever out control interface */
				INTERFACE_AUDIO_MIKE,		/* USB Microphone Standard AS Interface Descriptor (Alt. Set. 0) (CODE == 3)*/ //zero-bandwidth interface
			#endif
			#if WITHUSBUACOUT
				INTERFACE_AUDIO_CONTROL_SPK,		/* AUDIO transmitter input control interface */
				INTERFACE_AUDIO_SPK,			/* USB Speaker Standard AS Interface Descriptor - Audio Streaming Zero Bandwith */
			#endif /* WITHUSBUACOUT */
		#endif /* WITHUSBUACIN && WITHUSBUACOUT && WITHUSBUACINOUT */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBUAC */
	#if WITHUSBCDCACM
		enum
		{

			INTERFACE_CDC_base,
			INTERFACE_CDC_CONTROL = INTERFACE_CDC_base,	/* CDC ACM control Interface */
			INTERFACE_CDC_DATA,		/* CDC ACM data Interface */
			INTERFACE_CDC_last = INTERFACE_CDC_base + WITHUSBCDCACM_N * 2 - 1,
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBCDCACM */
	#if WITHUSBCDCEEM
		enum
		{
			INTERFACE_CDCEEM_DATA,		/* CDC ECM/CDC EEM data Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBCDCEEM */
	#if WITHUSBCDCECM
		enum
		{
			INTERFACE_CDCECM_CONTROL,	/* CDC ECM control Interface */
			INTERFACE_CDCECM_DATA,		/* CDC ECM/CDC EEM data Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBCDCECM */
	#if WITHUSBCDCNCM
		enum
		{
			INTERFACE_CDCNCM_CONTROL,	/* CDC ECM control Interface */
			INTERFACE_CDCNCM_DATA,		/* CDC ECM/CDC EEM data Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBCDCNCM */
	#if WITHUSBHID
		enum
		{
			INTERFACE_HID_CONTROL,	/* HID control Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBHID */
	#if WITHUSBDMTP
		enum
		{
			INTERFACE_MTP_CONTROL,	/* MTP control Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBDMTP */

	#if WITHUSBDMSC
		enum
		{
			INTERFACE_MSC_CONTROL,	/* MSC control Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBDMSC */

	#if WITHUSBDFU
		enum
		{
			INTERFACE_DFU_CONTROL,		/* DFU control Interface */
			//
			INTERFACE_count				/* Значение для configuration descriptor */
		};
	#endif /* WITHUSBDFU */

	enum
	{
		UNUSED_cfgidx = 0,
		// sequence of IDs should be same as used in usbd_descriptors_initialize
		CDCECM_cfgidx = 1,
		RNDIS_cfgidx = 2,
		//
		UNUSED2_cfgidx
	};

	//#define INTERFACE_count 4 //(MAX(INTERFACE_RNDIS_count, INTERFACE_CDCECM_count))

#endif /* WITHPLAINDESCROPTOR */

#define INTERFACE_CDCACM_count 2	/* количество интерфейсов в одном CDC - control & data */
#define INTERFACE_CDCEEM_count 1	/* количество интерфейсов в одном CDC EEM */
#define INTERFACE_CDCECM_count 2	/* количество интерфейсов в одном CDC ECM */
#define INTERFACE_CDCNCM_count 2	/* количество интерфейсов в одном CDC NCM */
#define INTERFACE_HID_count 1	/* количество интерфейсов в одном HID */
#define INTERFACE_RNDIS_count 2	/* количество интерфейсов в одном RNDIS */
#define INTERFACE_DFU_count 1	/* количество интерфейсов в одном DFU */
#define INTERFACE_MTP_count 1	/* количество интерфейсов в одном MTP */
#define INTERFACE_MSC_count 1	/* количество интерфейсов в одном MSC */

//#define INTERFACE_UAC_count (INTERFACE_AUDIO_last - INTERFACE_AUDIO_CONTROL_SPK)

enum
{
	UACINALT_NONE = 0,
#if WITHUSBUACIN
	UACINALT_AUDIO48,
#if ! WITHUSBUACIN2
	#if WITHRTS96
		UACINALT_RTS96,
	#endif /* WITHRTS96 */
	#if WITHRTS192
		UACINALT_RTS192,
	#endif /* WITHRTS192 */
#endif /* ! WITHUSBUACIN2 */
#endif /* WITHUSBUACIN */
	//
	UACINALT_top
};

enum
{
	UACINRTSALT_NONE = 0,
#if WITHUSBUACIN2
	#if WITHRTS96
		UACINRTSALT_RTS96,
	#endif /* WITHRTS96 */
	#if WITHRTS192
		UACINRTSALT_RTS192,
	#endif /* WITHRTS192 */
#endif /* WITHUSBUACIN2 */
	//
	UACINRTSALT_top
};

enum
{
	UACOUTALT_NONE = 0,
#if WITHUSBUACOUT
	UACOUTALT_AUDIO48,
#endif /* WITHUSBUACOUT */
	//
	UACOUTALT_top
};


// Конфигурация потоков в Input Terminal Descriptor
// bNrChannels в 4.3.2.1 Input Terminal Descriptor образуется подсчетом битов в данном поле
// Может быть использовано AUDIO_CHANNEL_M
#define UACIN_CONFIG_IN48 			(AUDIO_CHANNEL_L | AUDIO_CHANNEL_R)
#define UACIN_CONFIG_INRTS 			(AUDIO_CHANNEL_L | AUDIO_CHANNEL_R)
#define UACIN_CONFIG_IN48_INRTS 	(AUDIO_CHANNEL_L | AUDIO_CHANNEL_R)
#define UACOUT_CONFIG_OUT48 		(AUDIO_CHANNEL_L | AUDIO_CHANNEL_R)

// количество каналов в дескрипторах формата потока
#define UACIN_FMT_CHANNELS_AUDIO48			2	// приём стерео
#define UACIN_FMT_CHANNELS_AUDIO48_RTS		2	// при совмещении аудио и I/Q всегда стерео
#define UACIN_FMT_CHANNELS_RTS96 2				// I/Q всегда стерео
#define UACIN_FMT_CHANNELS_RTS192 2				// I/Q всегда стерео

#if WITHUABUACOUTAUDIO48MONO
	// количество каналов в дескрипторах формата потока
	#define UACOUT_FMT_CHANNELS_AUDIO48	1	// передача - моно
#else /* WITHUABUACOUTAUDIO48MONO */
	// количество каналов в дескрипторах формата потока
	#define UACOUT_FMT_CHANNELS_AUDIO48	2	// передача - стерео
#endif /* WITHUABUACOUTAUDIO48MONO */

/*
    For full-/high-speed isochronous endpoints, this value
    must be in the range from 1 to 16. The bInterval value
    is used as the exponent for a 2^(bInterval-1) value; e.g.,
    a bInterval of 4 means a period of 8 (2^(4-1))."

  */

#define CDC_NOTIFY_PERIOD_FS	255
#define CDC_NOTIFY_PERIOD_HS	0x0B // (1024 microframes)

#define HSINTERVAL_1MS 4    // endpoint descriptor parameters - для обеспечения 1 ms периода
#define FSINTERVAL_1MS 1

#define HSINTERVAL_8MS 7    // endpoint descriptor parameters - для обеспечения 10 ms периода
#define FSINTERVAL_8MS 8

#define HSINTERVAL_32MS 9    // endpoint descriptor parameters - для обеспечения 32 ms периода
#define FSINTERVAL_32MS 32

#define HSINTERVAL_256MS 12    // endpoint descriptor parameters - для обеспечения 255 ms периода (interrupt endpoint for CDC)
#define FSINTERVAL_255MS 255

#if WITHUSBDEV_HSDESC
	/* вариант передачи с периодом 0.5 мс */
	#define OUTSAMPLES_AUDIO48	24 /* количество сэмплов за SOF в UAC OUT */
	#define UAC_GROUPING_DMAC 1	/* Во сколько раз реже происходит прерывание по буферу обмена - увеличение размера буфера DMA */

	#define HSINTERVAL_AUDIO48 3	// 1 - 125 uS, 2 - 250 uS, 3 - 500 uS 4 - 1 mS
	#define HSINTERVAL_RTS96 3
	#define HSINTERVAL_RTS192 3

	#define FSINTERVAL_AUDIO48 1
	#define FSINTERVAL_RTS96 1
	#define FSINTERVAL_RTS192 1

#elif WITHUSBDEV_HSDESC
/* вариант передачи с периодом 1 мс */
	#define OUTSAMPLES_AUDIO48	48 /* количество сэмплов за SOF в UAC OUT */
	#define UAC_GROUPING_DMAC 1 /* Во сколько раз реже происходит прерывание по буферу обмена - увеличение размера буфера DMA */

	#define HSINTERVAL_AUDIO48 4	// 1 - 125 uS, 2 - 250 uS, 3 - 500 uS 4 - 1 mS
	#define HSINTERVAL_RTS96 4
	#define HSINTERVAL_RTS192 4

	#define FSINTERVAL_AUDIO48 1
	#define FSINTERVAL_RTS96 1
	#define FSINTERVAL_RTS192 1

#else /* WITHUSBDEV_HSDESC */
	#define OUTSAMPLES_AUDIO48	48 /* количество сэмплов за милисекунду в UAC OUT */
	#define UAC_GROUPING_DMAC 1 /* Во сколько раз реже происходит прерывание по буферу обмена - увеличение размера буфера DMA */

	#define HSINTERVAL_AUDIO48 1	// dummy parameter
	#define HSINTERVAL_RTS96 1		// dummy parameter
	#define HSINTERVAL_RTS192 1		// dummy parameter

	#define FSINTERVAL_AUDIO48 1
	#define FSINTERVAL_RTS96 1
	#define FSINTERVAL_RTS192 1

#endif /* WITHUSBDEV_HSDESC */

/* Разрядности сэмплов в каналах USB AUDIO устрйоств. UACIN - в компьютер, UACOUT - из компьютера */
#if ! defined (UACOUT_AUDIO48_SAMPLEBYTES)
	#define UACOUT_AUDIO48_SAMPLEBYTES	2	/* должны быть 2, 3 или 4 */
#endif /* ! defined (UACOUT_AUDIO48_SAMPLEBYTES) */

#if ! defined (UACIN_AUDIO48_SAMPLEBYTES)
	#define UACIN_AUDIO48_SAMPLEBYTES	2	/* должны быть 2, 3 или 4 */
#endif /* ! defined (UACIN_AUDIO48_SAMPLEBYTES) */

#if ! defined (UACIN_RTS96_SAMPLEBYTES)
	#define UACIN_RTS96_SAMPLEBYTES	3	/* должны быть 2, 3 или 4 */
#endif /* ! defined (UACIN_RTS96_SAMPLEBYTES) */

#if ! defined (UACIN_RTS192_SAMPLEBYTES)
	#if CPUSTYLE_R7S721
		#define UACIN_RTS192_SAMPLEBYTES	4	/* должны быть 2, 3 или 4 */
	#else /* CPUSTYLE_R7S721 */
		#define UACIN_RTS192_SAMPLEBYTES	3	/* должны быть 2, 3 или 4 */
	#endif /* CPUSTYLE_R7S721 */
#endif /* ! defined (UACIN_RTS192_SAMPLEBYTES) */

#define UAC_DATASIZE(n, ss, ch) ((n) * (ss) * (ch))

// Получить размер для программирования FIFO endpoint - с учетом разбивки на микрофреймы
// See also encodeMaxPacketSize function
#define EPUF_Adj(n) ((n) <= 1024 ? (n) : (n) < 2048 ? ((n) + 1) / 2 : ((n) + 2) / 3)

/* xxx_DMAC - Размры буферов ендпоинт в байтах */
// Добавление единицы к размеру для UACOUT и UACIN требуется для нормальной работы UAC2 устройства.
#if WITHUAC2

	#define UACOUT_AUDIO48_DATASIZE		UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 1, UACOUT_AUDIO48_SAMPLEBYTES, UACOUT_FMT_CHANNELS_AUDIO48)
	#define UACOUT_AUDIO48_DATASIZE_DMAC EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 0, UACOUT_AUDIO48_SAMPLEBYTES, UACOUT_FMT_CHANNELS_AUDIO48))

	#define UACIN_AUDIO48_DATASIZE 		UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 1, UACIN_AUDIO48_SAMPLEBYTES, UACIN_FMT_CHANNELS_AUDIO48)
	#define UACIN_AUDIO48_DATASIZE_DMAC EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 0, UACIN_AUDIO48_SAMPLEBYTES, UACIN_FMT_CHANNELS_AUDIO48))

	#define UACIN_RTS96_DATASIZE 		UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 2 + 1, UACIN_RTS96_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS96)
	#define UACIN_RTS96_DATASIZE_DMAC 	EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 2 + 0, UACIN_RTS96_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS96))

	#define UACIN_RTS192_DATASIZE 		UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 4 + 1, UACIN_RTS192_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS192)
	#define UACIN_RTS192_DATASIZE_DMAC 	EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 4 + 0, UACIN_RTS192_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS192))

#else /* WITHUAC2 */

	// Добавление единицы к размеру для UACOUT и UACIN требуется для нормальной работы UAC2 устройства.
	#define UACOUT_AUDIO48_DATASIZE		UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 0, UACOUT_AUDIO48_SAMPLEBYTES, UACOUT_FMT_CHANNELS_AUDIO48)
	#define UACOUT_AUDIO48_DATASIZE_DMAC EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 0, UACOUT_AUDIO48_SAMPLEBYTES, UACOUT_FMT_CHANNELS_AUDIO48))

	#define UACIN_AUDIO48_DATASIZE 		UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 0, UACIN_AUDIO48_SAMPLEBYTES, UACIN_FMT_CHANNELS_AUDIO48)
	#define UACIN_AUDIO48_DATASIZE_DMAC EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 + 0, UACIN_AUDIO48_SAMPLEBYTES, UACIN_FMT_CHANNELS_AUDIO48))

	#define UACIN_RTS96_DATASIZE 		UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 2 + 0, UACIN_RTS96_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS96)
	#define UACIN_RTS96_DATASIZE_DMAC 	EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 2 + 0, UACIN_RTS96_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS96))

	#define UACIN_RTS192_DATASIZE 		UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 4 + 0, UACIN_RTS192_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS192)
	#define UACIN_RTS192_DATASIZE_DMAC 	EPUF_Adj(UAC_DATASIZE(OUTSAMPLES_AUDIO48 * 4 + 0, UACIN_RTS192_SAMPLEBYTES, UACIN_FMT_CHANNELS_RTS192))

#endif /* WITHUAC2 */


// USB HOST UAC definitions
#define USBHOUTSAMPLES_AUDIO48	48 /* количество сэмплов за милисекунду в UAC IN/OUT */
#define USBHUACOUT_AUDIO48_SAMPLEBYTES 2
#define USBHUACIN_AUDIO48_SAMPLEBYTES 2

#define USBHUACOUT_AUDIO48_DATASIZE		UAC_DATASIZE(USBHOUTSAMPLES_AUDIO48 + 0, \
										USBHUACOUT_AUDIO48_SAMPLEBYTES, USBHUACOUT_FMT_CHANNELS_AUDIO48)
#define USBHUACOUT_AUDIO48_DATASIZE_DMAC EPUF_Adj(UAC_DATASIZE(USBHOUTSAMPLES_AUDIO48 + 0, \
										USBHUACOUT_AUDIO48_SAMPLEBYTES, USBHUACOUT_FMT_CHANNELS_AUDIO48))

#define USBHUACIN_AUDIO48_DATASIZE 		UAC_DATASIZE(USBHOUTSAMPLES_AUDIO48 + 0, \
										USBHUACIN_AUDIO48_SAMPLEBYTES, USBHUACIN_FMT_CHANNELS_AUDIO48)
#define USBHUACIN_AUDIO48_DATASIZE_DMAC EPUF_Adj(UAC_DATASIZE(USBHOUTSAMPLES_AUDIO48 + 0, \
										USBHUACIN_AUDIO48_SAMPLEBYTES, USBHUACIN_FMT_CHANNELS_AUDIO48))

#define USBHUAC_GROUPING_DMAC 1

#if WITHUSBDMSC
	#if WITHUSBDEV_HSDESC && CPUSTYLE_ALLWINNER && 1
		#define MSC_DATA_MAX_PACKET_SIZE_HS 512
		#define MSC_DATA_MAX_PACKET_SIZE_FS 64
		#define MSC_DATA_MAX_PACKET_SIZE			MSC_DATA_MAX_PACKET_SIZE_HS
	#else /* WITHUSBDEV_HSDESC */
		#define MSC_DATA_MAX_PACKET_SIZE_HS 64
		#define MSC_DATA_MAX_PACKET_SIZE_FS 64
		#define MSC_DATA_MAX_PACKET_SIZE			MSC_DATA_MAX_PACKET_SIZE_FS
	#endif /* WITHUSBDEV_HSDESC */
#endif /* WITHUSBDMSC */

#if WITHUSBCDCACM
#if ! WITHUSBCDCACM_NOINT
	#define VIRTUAL_COM_PORT_NOTIFY_SIZE 			10
#endif /* ! WITHUSBCDCACM_NOINT */
	#if WITHUSBDEV_HSDESC && CPUSTYLE_ALLWINNER && 0
		#define VIRTUAL_COM_PORT_IN_DATA_SIZE			USB_OTG_HS_MAX_PACKET_SIZE
		#define VIRTUAL_COM_PORT_OUT_DATA_SIZE			USB_OTG_HS_MAX_PACKET_SIZE
	#else /* WITHUSBDEV_HSDESC */
		#define VIRTUAL_COM_PORT_IN_DATA_SIZE			64U
		#define VIRTUAL_COM_PORT_OUT_DATA_SIZE			64U
	#endif /* WITHUSBDEV_HSDESC */
#endif /* WITHUSBCDCACM */

#if WITHUSBDMTP
	#define MTP_HS_BINTERVAL 0x0AU
	#define MTP_FS_BINTERVAL 0x10U
#if WITHUSBDEV_HSDESC
	#define MTP_DATA_MAX_PACKET_SIZE                   512U         /* Endpoint IN & OUT Packet size */
#else
#define MTP_DATA_MAX_PACKET_SIZE                       64U         /* Endpoint IN & OUT Packet size */
#endif
	#define MTP_CMD_PACKET_SIZE                        64U // 28U         /* Control Endpoint Packet size */
#endif /* WITHUSBDMTP */

#if WITHUSBHID
	/* наличие одного из определений выбирает нужный тип HID DEVICE */
	//#define HIDMOUSE_NOTIFY_DATA_SIZE 4
	#define HIDKEYBOARD_NOTIFY_DATA_SIZE 64
#endif /* WITHUSBHID */

#if WITHUSBCDCEEM
	#if WITHUSBDEV_HSDESC
		#define USBD_CDCEEM_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
	#else /* WITHUSBDEV_HSDESC */
		#define USBD_CDCEEM_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
	#endif /* WITHUSBDEV_HSDESC */
#endif /* WITHUSBCDCEEM */

#if WITHUSBCDCECM
	#define USBD_CDCECM_NOTIFY_SIZE	64	// interrupt data - AN00131:-USB-CDC-ECM-Class-for-Ethernet-over-USB(2.0.2rc1).pdf says 64
	#if WITHUSBDEV_HSDESC
		#define USBD_CDCECM_IN_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
		#define USBD_CDCECM_OUT_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
	#else /* WITHUSBDEV_HSDESC */
		#define USBD_CDCECM_IN_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
		#define USBD_CDCECM_OUT_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
	#endif /* WITHUSBDEV_HSDESC */
#endif /* WITHUSBCDCECM */

#if WITHUSBCDCNCM
	#define USBD_CDCNCM_NOTIFY_SIZE	8
	#if WITHUSBDEV_HSDESC
		#define USBD_CDCNCM_IN_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
		#define USBD_CDCNCM_OUT_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
	#else /* WITHUSBDEV_HSDESC */
		#define USBD_CDCNCM_IN_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
		#define USBD_CDCNCM_OUT_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
	#endif /* WITHUSBDEV_HSDESC */
#endif /* WITHUSBCDCNCM */

#if WITHUSBRNDIS
	#define USBD_RNDIS_NOTIFY_SIZE	8	// interrupt data
	#if WITHUSBDEV_HSDESC
		#define USBD_RNDIS_IN_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
		#define USBD_RNDIS_OUT_BUFSIZE			USB_OTG_HS_MAX_PACKET_SIZE
	#else /* WITHUSBDEV_HSDESC */
		#define USBD_RNDIS_IN_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
		#define USBD_RNDIS_OUT_BUFSIZE			USB_OTG_FS_MAX_PACKET_SIZE
	#endif /* WITHUSBDEV_HSDESC */
#endif /* WITHUSBRNDIS */

#endif  /* __CHAP_9_H__ */
