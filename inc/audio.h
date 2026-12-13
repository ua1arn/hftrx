/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#ifndef AUDIO_H_INCLUDED
#define AUDIO_H_INCLUDED

#include "hardware.h"
#include "dspdefines.h"

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if WITHUSEDUALWATCH
	#define NTRX 2	/* количество трактов приемника. */
#else /* WITHUSEDUALWATCH */
	#define NTRX 1	/* количество трактов приемника. */
#endif /* WITHUSEDUALWATCH */


enum
{
	BOARD_WTYPE_BLACKMAN_HARRIS,
	BOARD_WTYPE_BLACKMAN_HARRIS_MOD,
	BOARD_WTYPE_BLACKMAN_HARRIS_3TERM,
	BOARD_WTYPE_BLACKMAN_HARRIS_3TERM_MOD,
	BOARD_WTYPE_BLACKMAN_HARRIS_4TERM,
	BOARD_WTYPE_BLACKMAN_HARRIS_7TERM,
	BOARD_WTYPE_BLACKMAN_NUTTALL,
	BOARD_WTYPE_NUTTALL,		// Nuttall window, continuous first derivative
	BOARD_WTYPE_HAMMING,
	BOARD_WTYPE_HANN,
	BOARD_WTYPE_RECTANGULAR,
	//
	BOARD_WTYPE_count
};

void fir_design_windowbuff(FLOAT_t *dWindow, int iCoefNum, int wtype);	// подготовка буфера с оконной функцией

//#define BOARD_WTYPE_FILTERS BOARD_WTYPE_BLACKMAN_HARRIS_4TERM
//#define BOARD_WTYPE_SPECTRUM BOARD_WTYPE_NUTTALL	// такой же тип окна испольуется по умолчанию в HDSDR

// Ограничение алгоритма генерации параметров фильтра - нечётное значение Ntap.
// Кроме того, для функций фильтрации с использованием симметрии коэффициентов, требуется кратность 2 половины Ntap

#define NtapValidate(n)	((unsigned) (n) / 8 * 8 + 1)	/* Гарантируется пригодность для симметричного фильтра */
#define NtapHalf(n)	((unsigned) (n) / 2 + 1)

#if WITHDSPLOCALRXFIR || WITHDSPLOCALTXFIR

	/* Фильтрация квадратур осуществляется процессором */

	#if CPUSTYLE_R7S721
		#define Ntap_rx_SSB_IQ	NtapValidate(241)	// SSB/CW filters: complex numbers, floating-point implementation
		#define Ntap_tx_SSB_IQ	NtapValidate(241)	// SSB/CW TX filter: complex numbers, floating-point implementation

		#define Ntap_tx_MIKE	NtapValidate(105)	// single samples, floating point implementation
		#define	Ntap_rx_AUDIO	NtapValidate(241)

	#elif CPUSTYLE_STM32MP1 || CPUSTYLE_XC7Z || CPUSTYLE_T113 || CPUSTYLE_F133 || CPUSTYLE_T507 || CPUSTYLE_A64 || CPUSTYLE_H3 || CPUSTYLE_RK356X || CPUSTYLE_BROADCOM

		#define Ntap_rx_SSB_IQ	NtapValidate(241)	// SSB/CW filters: complex numbers, floating-point implementation
		#define Ntap_tx_SSB_IQ	NtapValidate(241)	// SSB/CW TX filter: complex numbers, floating-point implementation

		#define Ntap_tx_MIKE	NtapValidate(241)	// single samples, floating point implementation
		#define	Ntap_rx_AUDIO	NtapValidate(241)

	#elif CPUSTYLE_STM32F7XX
		#define Ntap_rx_SSB_IQ	NtapValidate(241)	// SSB/CW filters: complex numbers, floating-point implementation
		#define Ntap_tx_SSB_IQ	NtapValidate(241)	// SSB/CW TX filter: complex numbers, floating-point implementation

		#define Ntap_tx_MIKE	NtapValidate(105)	// single samples, floating point implementation
		#define	Ntap_rx_AUDIO	NtapValidate(241)

	#else
		#define Ntap_rx_SSB_IQ	NtapValidate(181)	// SSB/CW filters: complex numbers, floating-point implementation
		#define Ntap_tx_SSB_IQ	NtapValidate(181)	// SSB/CW TX filter: complex numbers, floating-point implementation

		#define Ntap_tx_MIKE	NtapValidate(105)	// single samples, floating point implementation
		#define	Ntap_rx_AUDIO	NtapValidate(241)

	#endif

#else /* WITHDSPLOCALRXFIR || WITHDSPLOCALTXFIR */

	/* Фильтрация квадратур осуществляется FPGA */

	#if CPUSTYLE_T113 || CPUSTYLE_T507 || CPUSTYLE_A733 || CPUSTYLE_H3 || CPUSTYLE_A64 || CPUSTYLE_XC7Z || CPUSTYLE_RK356X || CPUSTYLE_BROADCOM
		#define Ntap_rx_SSB_IQ	NtapValidate(511)	// SSB/CW RX filters: Wiver filters - for WITHDSPLOCALRXFIR
		#define Ntap_tx_SSB_IQ	NtapValidate(511)	// SSB/CW TX filter: Wiver filters - for WITHDSPLOCALTXFIR

		#define	Ntap_rx_AUDIO	NtapValidate(1023)
		#define Ntap_tx_MIKE	NtapValidate(1023)	// tx equalizer, tx filter

	#elif CPUSTYLE_STM32MP1 || CPUSTYLE_F133
		#define Ntap_rx_SSB_IQ	NtapValidate(511)	// SSB/CW RX filters: Wiver filters - for WITHDSPLOCALRXFIR
		#define Ntap_tx_SSB_IQ	NtapValidate(511)	// SSB/CW TX filter: Wiver filters - for WITHDSPLOCALTXFIR

		#define	Ntap_rx_AUDIO	NtapValidate(1023)
		#define Ntap_tx_MIKE	NtapValidate(511)

	#else /* CPUSTYLE_STM32MP1 */
		#define Ntap_rx_SSB_IQ	NtapValidate(511)	// SSB/CW RX filters: Wiver filters - for WITHDSPLOCALRXFIR
		#define Ntap_tx_SSB_IQ	NtapValidate(511)	// SSB/CW TX filter: Wiver filters - for WITHDSPLOCALTXFIR

		#define	Ntap_rx_AUDIO	NtapValidate(511)
		#define Ntap_tx_MIKE	NtapValidate(511)

	#endif /* CPUSTYLE_STM32MP1 */

#endif /* WITHDSPLOCALRXFIR || WITHDSPLOCALTXFIR */

// audio filters

#if WITHCODEC1_WHBLOCK_DUPLEX_MASTER

	/* работа со встроенным кодеком Allwinner t113-s3 */
	/* параметры входного/выходного адаптеров */
	#define WITHADAPTERCODEC1WIDTH	20		// 1 бит знак и 19 бит значащих
	#define WITHADAPTERCODEC1SHIFT	12		// количество незанятых битов справа.
	typedef int32_t aubufv_t;

#elif CODEC1_FRAMEBITS == 64

	/* параметры входного/выходного адаптеров */
	#define WITHADAPTERCODEC1WIDTH	24		// 1 бит знак и 23 бит значащих
	#define WITHADAPTERCODEC1SHIFT	8		// количество незанятых битов справа.
	typedef int32_t aubufv_t;

#elif CODEC1_FRAMEBITS == 32

	/* параметры входного/выходного адаптеров */
	#define WITHADAPTERCODEC1WIDTH	16		// 1 бит знак и 15 бит значащих
	#define WITHADAPTERCODEC1SHIFT	0		// количество незанятых битов справа.
	typedef int16_t aubufv_t;

#else /* CODEC1_FRAMEBITS == 64 */

	//#error Unsupported CODEC1_FRAMEBITS value
	typedef int32_t aubufv_t;

#endif /* CODEC1_FRAMEBITS == 64 */

#define WITHADAPTERHDMIWIDTH 24
#define WITHADAPTERHDMISHIFT 8
typedef int32_t hdmi48bufv_t;

#if defined (DDS1_TYPE) && (DDS1_TYPE == DDS_TYPE_FPGA_NONE)
	// заглушка
	/* параметры входного/выходного адаптеров */
	// IF RX
	#define WITHADAPTERIFADCWIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERIFADCSHIFT	0		// количество незанятых битов справа.
	// RTS96
	#define WITHADAPTERRTS96_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS96_SHIFT	0		// количество незанятых битов справа.
	// RTS192
	#define WITHADAPTERRTS192_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS192_SHIFT	0		// количество незанятых битов справа.
	// IF TX
	#define WITHADAPTERIFDACWIDTH	16		// 1 бит знак и 15 бит значащих
	#define WITHADAPTERIFDACSHIFT	0		// количество незанятых битов справа.
	typedef int32_t IFADCvalue_t;
	typedef int16_t IFDACvalue_t;

#elif defined (DDS1_TYPE) && DDS1_TYPE == DDS_TYPE_FPGAV1
	// DDS_TYPE_FPGAV1 - Quartus project

	// CIC 1 (1/128) decimator parameters in DDC path
	#define DDC_CIC1_STAGES     9
	#define DDC_CIC1_DELAY      1
	#define DDC_CIC1_DECIMATION 128

	// CIC 2 (1/20) decimator parameters in DDC path
	#define DDC_CIC2_STAGES     9
	#define DDC_CIC2_DELAY      1
	#define DDC_CIC2_DECIMATION 20

	// Parameters of the single CIC interpolator (1/2560) in DUC path
	#define DUC_CIC_STAGES     9
	#define DUC_CIC_DELAY      1
	#define DUC_CIC_INTERP     2560
	// калибровка делается при использовании параметра WITHTXCPATHCALIBRATE
	// проверяить и на телеграфе - на отсутствие выбросов при манипуляции

	#define HARDWARE_DUCSCALE	(0.600)	// на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора

	/* параметры входного/выходного адаптеров */
	// IF RX
	#define WITHADAPTERIFADCWIDTH	28		// 1 бит знак и 27 бит значащих
	#define WITHADAPTERIFADCSHIFT	0		// количество незанятых битов справа.
	// RTS96
	#define WITHADAPTERRTS96_WIDTH	28		// 1 бит знак и 27 бит значащих
	#define WITHADAPTERRTS96_SHIFT	0		// количество незанятых битов справа.
	// RTS192
	#define WITHADAPTERRTS192_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS192_SHIFT	0		// количество незанятых битов справа.
	// IF TX
	#define WITHADAPTERIFDACWIDTH	28		// 1 бит знак и 27 бит значащих
	#define WITHADAPTERIFDACSHIFT	0		// количество незанятых битов справа.
	typedef int32_t IFADCvalue_t;
	typedef int32_t IFDACvalue_t;

	// Параметры фильтров в случае использования FPGA с фильтром на квадратурных каналах
	//#define Ntap_trxi_IQ		1535	// Фильтр в FPGA (1024+512-1)
	#define Ntap_trxi_IQ		1023	// Фильтр в FPGA
	#define HARDWARE_COEFWIDTH	24		// Разрядность коэффициентов. format is S0.23

	#define FPGADECIMATION (DDC_CIC1_DECIMATION * DDC_CIC2_DECIMATION)
	#define FPGADIVIDERATIO 5		// Делитель DUCDDC_FREQ для получения сигнала BCLK - тактирование обмена с процессором
	#define EXTI2S_FREQ (DUCDDC_FREQ / FPGADIVIDERATIO)
	#define EXTSAI_FREQ (DUCDDC_FREQ / FPGADIVIDERATIO)

	#define ARMI2SMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))
	#define ARMSAIMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))

#elif CPUSTYLE_XC7Z || CPUSTYLE_RK356X || CPUSTYLE_BROADCOM
	/* параметры входного/выходного адаптеров */
	// IF RX
	#define WITHADAPTERIFADCWIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERIFADCSHIFT	0		// количество незанятых битов справа.
	// RTS96
	#define WITHADAPTERRTS96_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS96_SHIFT	0		// количество незанятых битов справа.
	// RTS192
	#define WITHADAPTERRTS192_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS192_SHIFT	0		// количество незанятых битов справа.
	// IF TX
	#define WITHADAPTERIFDACWIDTH	16		// 1 бит знак и 15 бит значащих
	#define WITHADAPTERIFDACSHIFT	0		// количество незанятых битов справа.
	typedef int32_t IFADCvalue_t;
	typedef int16_t IFDACvalue_t;

#elif (CPUSTYLE_T113 || CPUSTYLE_F133 || CPUSTYLE_T507) && WITHDSPEXTDDC && (WITHDSPLOCALTXFIR || WITHDSPLOCALRXFIR)
	/* параметры входного/выходного адаптеров */
	// IF RX
	#define WITHADAPTERIFADCWIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERIFADCSHIFT	0		// количество незанятых битов справа.
	// RTS96
	#define WITHADAPTERRTS96_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS96_SHIFT	0		// количество незанятых битов справа.
	// RTS192
	#define WITHADAPTERRTS192_WIDTH	32		// 1 бит знак и 31 бит значащих
	#define WITHADAPTERRTS192_SHIFT	0		// количество незанятых битов справа.
	// IF TX
	#define WITHADAPTERIFDACWIDTH	32		// 1 бит знак и 15 бит значащих
	#define WITHADAPTERIFDACSHIFT	0		// количество незанятых битов справа.
	typedef int32_t IFADCvalue_t;
	typedef int32_t IFDACvalue_t;

#else /* CPUSTYLE_XC7Z */

#endif /* CPUSTYLE_XC7Z */

#if CPUSTYLE_XC7Z || CPUSTYLE_RK356X || CPUSTYLE_BROADCOM
	// DUCDDC_FREQ = REFERENCE_FREQ * DDS1_CLK_MUL
	#if (WITHDSPEXTFIR || WITHDSPEXTDDC) && DIRECT_122M88_X1
		// Параметры фильтров в случае использования FPGA с фильтром на квадратурных каналах
		//#define Ntap_trxi_IQ		1535	// Фильтр в FPGA (1024+512-1)
		#define Ntap_trxi_IQ		1023	// Фильтр в FPGA
		#define HARDWARE_COEFWIDTH	32		// Разрядность коэффициентов. format is S0.31

		// CIC (1/2560) decimator parameters in DDC path
		#define DDC_CIC1_STAGES     9
		#define DDC_CIC1_DELAY      1
		#define DDC_CIC1_DECIMATION 2560

		// Parameters of the single CIC interpolator (1/2560) in DUC path
		#define DUC_CIC_STAGES     9
		#define DUC_CIC_DELAY      1
		#define DUC_CIC_INTERP     2560


		// калибровка делается при использовании параметра WITHTXCPATHCALIBRATE
		//#define HARDWARE_DUCSCALE	(0.88)	// stages=8, на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора
		#define HARDWARE_DUCSCALE	(0.71)	// stages=9, на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора

		#define FPGADECIMATION 2560	// должно быть кратно 256

		#define ARMI2SMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))	// 48 kHz
		#define ARMSAIMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))	// 48 kHz

	#elif (WITHDSPEXTFIR || WITHDSPEXTDDC) && DIRECT_61M440_X1
		// Параметры фильтров в случае использования FPGA с фильтром на квадратурных каналах
		//#define Ntap_trxi_IQ		1535	// Фильтр в FPGA (1024+512-1)
		#define Ntap_trxi_IQ		1023	// Фильтр в FPGA
		#define HARDWARE_COEFWIDTH	32		// Разрядность коэффициентов. format is S0.31
		// калибровка делается при использовании параметра WITHTXCPATHCALIBRATE
		//#define HARDWARE_DUCSCALE	(0.88)	// stages=8, на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора
		#define HARDWARE_DUCSCALE	(0.71)	// stages=9, на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора

		#define FPGADECIMATION 1280	// должно быть кратно 256

		#define ARMI2SMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))	// 48 kHz
		#define ARMSAIMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))	// 48 kHz

	#elif (WITHDSPEXTFIR || WITHDSPEXTDDC)
		// Параметры фильтров в случае использования FPGA с фильтром на квадратурных каналах
		//#define Ntap_trxi_IQ		1535	// Фильтр в FPGA (1024+512-1)
		#define Ntap_trxi_IQ		1023	// Фильтр в FPGA
		#define HARDWARE_COEFWIDTH	24		// Разрядность коэффициентов. format is S0.23
		// калибровка делается при использовании параметра WITHTXCPATHCALIBRATE
		//#define HARDWARE_DUCSCALE	(0.88)	// stages=8, на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора
		#define HARDWARE_DUCSCALE	(0.71)	// stages=9, на сколько уменьшаем от возможного выходной код для предотвращения переполнения выходлного сумматора

		#define FPGADECIMATION 1024	// должно быть кратно 256

		#define ARMI2SMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))	// 48 kHz
		#define ARMSAIMCLK	(DUCDDC_FREQ / (FPGADECIMATION / 256))	// 48 kHz

	#elif (WITHDSPEXTFIR || WITHDSPEXTDDC) && (! defined (ARMI2SMCLK) && ! defined (ARMSAIMCLK))

	#endif /* CPUSTYLE_XC7Z */
#endif /* CCPUSTYLE_XC7Z || CPUSTYLE_RK356X || CPUSTYLE_BROADCOM */

#if defined (FPGADECIMATION) && WITHI2SCLOCKFROMPIN
	#define ARMI2SMCLKX(scale)	((int32_t) (DUCDDC_FREQ * (uint_fast64_t) (scale) / FPGADECIMATION))
#else /* WITHDSPEXTFIR && WITHI2SCLOCKFROMPIN */
	#define ARMI2SMCLKX(scale)	((int32_t) (ARMSAIMCLK * (uint_fast64_t) (scale) / 256))
#endif /* WITHDSPEXTFIR && WITHI2SCLOCKFROMPIN */

#define SAII2SDIVIDER 256	// Обязательный делитель входного тактирования SAI в STM32
#define ARMSAIRATE		(ARMSAIMCLK / SAII2SDIVIDER)	// SAI sample rate (FPGA/IF CODEC side)

#define ARMI2SRATE			((int32_t) (ARMI2SMCLK / SAII2SDIVIDER))	// I2S sample rate audio codec (human side)
#define ARMI2SRATEX(scale)	((int32_t) (ARMI2SMCLKX((scale))))	// I2S sample rate audio codec (human side)

#define ARMI2SRATE100		((int32_t) (ARMI2SRATEX(100)))

/////////////////
typedef struct adapter_tag
{
	FLOAT_t inputK;
	FLOAT_t outputK;
	FLOAT_t outputKexact;
	int leftbit;
	int rightspace;
	int lshift32;	// input conversion
	int rshift32;
	const char * name;
} adapter_t;

typedef struct transform_tag
{
	int lshift32;
	int rshift32;
	int lshift64;
	int rshift64;
} transform_t;

FLOAT_t adpt_input(const adapter_t * adp, int32_t v);
int32_t adpt_output(const adapter_t * adp, FLOAT_t v);
int32_t adpt_outputexact(const adapter_t * adp, FLOAT_t v);	// точное преобразование между внешними целочисленными представлениями.
void adpt_initialize(adapter_t * adp, int leftbit, int rightspace, const char * name);
int32_t transform_do32(const transform_t * tfm, int32_t v); // точное преобразование между внешними целочисленными представлениями.
int64_t transform_do64(const transform_t * tfm, int64_t v); // точное преобразование между внешними целочисленными представлениями.
void transform_initialize(transform_t * tfm, const adapter_t * informat, const adapter_t * outformat);

#if defined CODEC1_TYPE
	extern adapter_t afcodecrx;	/* от микрофона */
	extern adapter_t afcodectx;	/* к наушникам */
#endif /* defined CODEC1_TYPE */

#if defined CODEC2_TYPE
	extern adapter_t ifcodecrx;	/* канал от FPGA к процессору */
	extern adapter_t ifcodectx;	/* канал от процессора к FPGA */
	extern adapter_t ifspectrumin96;	/* канал от FPGA к процессору */
	extern adapter_t ifspectrumin192;	/* канал от FPGA к процессору */
#endif /* defined CODEC2_TYPE */

#if WITHVITA49RX
	extern adapter_t vita49rx;	/* канал передачи в поток vita-49 */
	extern transform_t rts96tovita49;
#endif /* WITHVITA49RX */
#if WITHVITA49RX
	extern adapter_t vita49tx;	/* канал получения данных из потока vita-49 для пердачи в эфир */
	extern transform_t vita49torts96;
#endif /* WITHVITA49RX */

/* AGC */


typedef struct agcstate
{
	FLOAT_t  agcfastcap;	// разница после выпрямления
	FLOAT_t  agcslowcap;	// разница после выпрямления
	unsigned agchangticks;	// сколько сэмплов надо сохранять agcslowcap неизменным.
} agcstate_t;

// Параметры временных характеристик АРУ
typedef struct agctime_tag
{
	// Временные парметры АРУ

	// постоянные времени цепи АРУ для реакции на импульсные помехи (быстрая АРУ).
	FLOAT_t dischargespeedfast;	//0.02f;	// 1 - мгновенно, 0 - никогда
	FLOAT_t	chargespeedfast;

	// постоянные времени основного фильтра АРУ -  время заряды должно быть того же порядка, что и разряд цепи быстрой АРУ
	FLOAT_t chargespeedslow;		//0.05f;	// 1 - мгновенно, 0 - никогда
	FLOAT_t dischargespeedslow;	// 1 - мгновенно, 0 - никогда
	unsigned hungticks;				// сколько сэмплов надо сохранять agcslowcap неизменным.
} agctime_t;

// Параметры амплитудных характеристик АРУ
typedef struct agclevel_tag
{
	uint8_t agcoff;	// признак отключения АРУ
	// Амплитудные параметры АРУ
	FLOAT_t agcfence;	// с какого уровня сигнала наступает точка пергиба АРУ
	FLOAT_t gainlimit_ratio;				// Максимальное усиление в разах по напряжению, допустимое для АРУ
	FLOAT_t	mininput_ratio;
	FLOAT_t levelfence_ratio;				// Максимальнное значение на выхоле АРУ
	FLOAT_t agcfactor;				// Параметр при вычислении "спортивной" АРУ
} agclevel_t;


typedef struct agcparams
{
	agctime_t times;	// Параметры временных характеристик АРУ
	agclevel_t levels;	// Параметры амплитудных характеристик АРУ
} agcparams_t;

FLOAT_t ratio2db(FLOAT_t ratio);
FLOAT_t db2ratio(FLOAT_t valueDBb);

void agc_state_init(agcstate_t * __restrict st, const agclevel_t * __restrict agcp);
void agc_state_initialize0(agcstate_t * __restrict st, FLOAT_t level);
void agc_parameters_init(agcparams_t * agcp, uint_fast32_t sr);
void agc_parameters_pwrpeaks_init(agctime_t * agcp, uint_fast32_t sr);
void agc_parameters_peaks_init(agctime_t * agcp, uint_fast32_t sr);
void agc_perform(agcstate_t * st, const agctime_t * agcp, FLOAT_t sample);
FLOAT_t agc_result_fast(const agcstate_t * st);
FLOAT_t agc_result_slow(const agcstate_t * st);

unsigned audiorec_getwidth(void);

uint_fast8_t modem_getnextbit(
	uint_fast8_t suspend	// передавать модему ещё рано - не полностью завершено формирование огибающей
	 );
// обработка бита на приёме
void
modem_frames_decode(
	uint_fast8_t v
	);

uint_fast8_t getsampmlemike(FLOAT32P_t * v);			/* получить очередной оцифрованый сэмпл с микрофона */
uint_fast8_t getsampmleusb(FLOAT32P_t * v);				/* получить очередной оцифрованый сэмпл с USB UAC OUT после ресэмплигнга */
uint_fast8_t getsampmlefromrxbt(FLOAT32P_t * v);				/* получить очередной оцифрованый сэмпл с BT AUDIO после ресэмплигнга */
uint_fast8_t getsampmleusbmike(FLOAT32P_t * v);

//#endif /* WITHINTEGRATEDDSP */


FLOAT_t get_lout(void); // тестовые функции
FLOAT_t get_rout(void);

void prog_dsplreg(void);
void prog_fltlreg(void);
void prog_codec1reg(void);
void prog_codecreg_update(void);		// услолвное обновление регистров аудио кодека
void prog_dsplreg_update(void);
void prog_fltlreg_update(void);
void board_dsp1regchanged(void);
void prog_codec1reg(void);
void filters_update_rx(uint_fast8_t pathi);

void board_set_trxpath(uint_fast8_t v);	/* Тракт, к которому относятся все последующие вызовы. При перередаяе используется индекс 0 */

void board_set_mik1level(uint_fast16_t v);	/* усиление микрофонного усилителя */
void board_set_agcrate(uint_fast8_t v);	/* на n децибел изменения входного сигнала 1 дБ выходного. UINT8_MAX - "плоская" АРУ */
void board_set_agc_t0(uint_fast8_t v);	/* подстройка параметра АРУ */
void board_set_agc_t1(uint_fast8_t v);	/* подстройка параметра АРУ */
void board_set_agc_t2(uint_fast8_t v);	/* подстройка параметра АРУ */
void board_set_agc_t4(uint_fast8_t v);	/* подстройка параметра АРУ */
void board_set_agc_thung(uint_fast8_t v);	/* подстройка параметра АРУ */
void board_set_agc_scale(uint_fast8_t v);	/* подстройка параметра АРУ */
void board_set_squelch_level(uint_fast8_t v);	/* уровень открывания шумоподавителя */
void board_set_notch_freq(uint_fast16_t n);	/* частота NOTCH фильтра */
void board_set_notch_width(uint_fast16_t n);	/* полоса NOTCH фильтра */
void board_set_notch_mode(uint_fast8_t n);	/* включение NOTCH фильтра */
void board_set_cwedgetime(uint_fast8_t n);	/* Время нарастания/спада огибающей телеграфа при передаче - в 1 мс */
void board_set_sidetonelevel(uint_fast8_t n);	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
void board_set_moniflag(uint_fast8_t n);	/* разрешение самопрослушивания */
void board_set_cwssbtx(uint_fast8_t v);	/* разрешение передачи телеграфа как тона в режиме SSB */
void board_set_subtonelevel(uint_fast8_t n);	/* Уровень сигнала CTCSS в процентах - 0%..100% */
void board_set_nfmdeviation(int_fast16_t n);	/* deviation */
void board_set_amdepth(uint_fast8_t n);		/* Глубина модуляции в АМ - 0..100% */
void board_set_swaprts(uint_fast8_t v);	/* если используется конвертор на Rafael Micro R820T - требуется инверсия спектра */
void board_set_lo6(int_fast32_t f);
void board_set_fullbw6(int_fast16_t f);	/* Установка частоты среза фильтров ПЧ в алгоритме Уивера - параметр полная полоса пропускания */
void board_set_flttransition(uint_fast16_t n);	/* Ширина переходной полосы */
void board_set_aflowcutrx(int_fast16_t v);		/* Нижняя частота среза фильтра НЧ */
void board_set_afhighcutrx(int_fast16_t v);	/* Верхняя частота среза фильтра НЧ */
void board_set_afwide(uint_fast8_t n);		/* Обработка использует фильтр с центральной частотой и полосой (0) или пвры частот */
void board_set_aflowcuttx(int_fast16_t v);		/* Нижняя частота среза фильтра НЧ */
void board_set_afhighcuttx(int_fast16_t v);	/* Верхняя частота среза фильтра НЧ */
void board_set_afgain(uint_fast16_t gainL, uint_fast16_t gainR);	// Параметр для регулировки уровня на выходе аудио-ЦАП
void board_set_ifgain(uint_fast16_t v);	// Параметр для регулировки усиления ПЧ/ВЧ
void board_set_agcfence10(int_fast16_t v);	// Точка пергиба характеристики АРУ
void board_set_skipfilteraf(uint_fast8_t n);
void board_set_specpeakhold01rx(uint_fast8_t v);	// задержка индикатора мозности приёма в 0.1 с
void board_set_specpeakhold01tx(uint_fast8_t v);	// задержка индикатора мозности пердачи в 0.1 с

void board_set_dspmode(uint_fast8_t mode, uint_fast8_t txmode);	// Параметр для установки режима работы приёмника A/передатчика A
void board_set_lineinput(uint_fast8_t n);	// Включение line input (rear panel mini-din 6 pin input) вместо микрофона
void board_set_lineamp(uint_fast16_t v);	// Параметр для регулировки уровня на входе аудио-ЦАП при работе с LINE IN
void board_set_txaudio(uint_fast8_t v);	// Альтернативные источники сигнала при передаче
void board_set_mikeboost20db(uint_fast8_t n);	// Включение предусилителя за микрофоном
void board_set_afmute(uint_fast8_t n);	// Отключение звука
void board_set_mikeequal(uint_fast8_t n);	// включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)
void board_set_mikeequalparam(unsigned band, int_fast32_t gain);	// Эквалайзер НЧ тракта передатчика
void board_set_mikeagc(uint_fast8_t n, uint_fast8_t gain);		/* Включение программной АРУ перед модулятором */
void board_set_mikeacomp(uint_fast8_t v);	/* Compressor */
void board_set_afresponcerx(int_fast8_t v);	/* изменение тембра звука в канале приемника */
void board_set_afresponcetx(int_fast8_t v);	/* изменение тембра звука в канале передатчика */
void board_set_mikehclip(uint_fast8_t gmikehclip);	/* Ограничитель */
void board_set_reverb(uint_fast8_t greverb, uint_fast8_t greverbdelay, uint_fast8_t greverbloss); /* ревербератор */
void board_set_compressor(uint_fast8_t attack, uint_fast8_t release, uint_fast8_t hold, uint_fast8_t gain, uint_fast8_t threshold);

void board_set_uacplayer(uint_fast8_t v);	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
void board_set_btaudioplayer(uint_fast8_t v);	/* BT AUDIO */
void board_set_datatx(uint_fast8_t v);	/* автоматическое изменение источника при появлении звука со стороны компьютера */
void board_set_usb_ft8cn(uint_fast8_t v);	/* совместимость VID/PID для работы с программой FT8CN */
void board_set_usb_hs(uint_fast8_t v);	/* Использование USB HS dvtcn USB FS */

void hftrx_init(void);
int ctcss_squelch(void);
uint_fast8_t modems_get_ptt(void);

#if WITHINTEGRATEDDSP

	// Нормирование уровня сигнала к шкале
	// возвращает значения от 0 до ymax включительно
	// 0 - минимальный сигнал, ymax - максимальный
	int dsp_mag2y(FLOAT_t mag, int ymax, int_fast16_t topdb, int_fast16_t bottomdb);
	int dsp_power2y(int_fast16_t power, int ymax, int_fast16_t topdb, int_fast16_t bottomdb);
	FLOAT_t ratio2db(FLOAT_t ratio);	// Преобразовать отношение напряжений выраженное в "разах" к децибелам.
	FLOAT_t db2ratio(FLOAT_t valueDBb);	// Преобразовать отношение выраженное в децибелах к "разам" отношения напряжений.

#endif /* WITHINTEGRATEDDSP */

int_fast32_t dsp_get_ifreq(void);		/* Получить значение входной ПЧ для обработки DSP */
int_fast32_t dsp_get_sampleraterx(void);	/* Получить значение частоты выборок выходного потока DSP */
int_fast32_t dsp_get_sampleraterxscaled(uint_fast8_t scale);	/* Получить значение частоты выборок выходного потока DSP */
int_fast32_t dsp_get_sampleratetx(void);	/* Получить значение частоты выборок входного потока DSP */
int_fast32_t dsp_get_samplerate100(void);	/* Получить значение частоты выборок выходного потока DSP */

int_fast32_t dsp_get_samplerateuacin_audio48(void);		// UAC IN samplerate
int_fast32_t dsp_get_samplerateuacin_RTS96(void);		// UAC IN samplerate
int_fast32_t dsp_get_samplerateuacin_RTS192(void);		// UAC IN samplerate
int_fast32_t dsp_get_samplerateuacin_rts(void);			// RTS samplerate
int_fast32_t dsp_get_samplerateuacout(void);			// UAC OUT samplerate

uint_fast8_t dsp_getsmeter(uint_fast8_t * tracemax, uint_fast8_t lower, uint_fast8_t upper);	/* получить значение от АЦП s-метра */
uint_fast16_t dsp_getsmeter10(uint_fast16_t * tracemax, uint_fast16_t lower, uint_fast16_t upper, uint_fast8_t pathi);	/* получить значение от АЦП s-метра */
int_fast16_t dsp_rssi10(int_fast16_t * tracemax, uint_fast8_t pathi);	/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */
uint_fast8_t dsp_getvox(uint_fast8_t fullscale);	/* получить значение от детектора VOX */
uint_fast8_t dsp_getavox(uint_fast8_t fullscale);	/* получить значение от детектора Anti-VOX */
uint_fast8_t dsp_getmikeadcoverflow(void); /* получения признака переполнения АЦП микрофонного тракта */
int_fast16_t dsp_agcfence10(void);	/* получить значение точки перегиба АРУ в 0.1 дБмВт */

void dsp_speed_diagnostics(void);	/* DSP speed test */
void beginstamp(void);
void endstamp(void);
void beginstamp2(void);
void endstamp2(void);
void beginstamp3(void);
void endstamp3(void);

void buffers_diagnostics(void);
void audio_diagnostics(void);
void dtmftest(void);
void dsp_recalceq_coeffs_rx_AUDIO(uint_fast8_t pathi, FLOAT_t * dCoeff, int iCoefNum);	// calculate full array of coefficients

void elfill_dmabufferuacin48(FLOAT_t ch0, FLOAT_t ch1);
void elfill_dmabuffer32tx(FLOAT_t ch0, FLOAT_t ch1, int32_t v3);
void elfill_dmabuffer16tx(FLOAT_t ch0, FLOAT_t ch1);
void elfill_dmabufferhdmi48tx(FLOAT_t ch0, FLOAT_t ch1);
void elfill_recordswav48(FLOAT_t ch0, FLOAT_t ch1);
void elfill_dmabufferusbhostout48(FLOAT_t ch0, FLOAT_t ch1);

void elfill_dmabuffer16rx_raw(aubufv_t ch0, aubufv_t ch1);	/* Перенос из FPGA PIPE в формируемый буфер виртуального кодекв */

uint_fast8_t elfetch_dmabufferuacout48(FLOAT_t * dest);
uint_fast8_t elfetch_dmabuffer16rx(FLOAT_t * dest);
//uint_fast8_t elfetch_dmabuffer16moni(FLOAT_t * dest);

// Сторона 48 кГц
uint_fast8_t elfetch_dmabufferbtout48(FLOAT_t * dest);
void elfill_dmabufferbtin48(FLOAT_t ch0, FLOAT_t ch1);

/* Сервис очереди сэмплов */
void elfill_dmabufferrx16rec(FLOAT_t ch0, FLOAT_t ch1);
void elfill_dmabuffermoni16(FLOAT_t ch0, FLOAT_t ch1);
uint_fast8_t voicerec16_get(FLOAT32P_t * v);
uint_fast8_t voicemoni16_get(FLOAT32P_t * v);

uint_fast8_t elfetch_dmabufferbtin8k2ch(int16_t * dest);	// посэмпловая выборка с частотой 8000
//uint_fast8_t elfetch_dmabufferbtin8k(int16_t * dest);

void modem_initialze(void);
uint_fast8_t modem_get_ptt(void);

/* Интерфейс к AF кодеку */
typedef struct codec1if_tag
{
	uint_fast8_t (* clocksneed)(void);	/* требуется ли подача тактирования для инициадизации кодека */
	void (* stop) (void);
	void (* initialize) (void (* io_control)(uint_fast8_t on), uint_fast8_t master);
	void (* setvolume) (uint_fast16_t gainL, uint_fast16_t gainR, uint_fast8_t mute, uint_fast8_t mutespk);	/* Установка громкости на наушники */
	void (* setlineinput) (uint_fast8_t linein, uint_fast8_t mikeboost20db, uint_fast16_t mikegain, uint_fast16_t linegain);	/* Выбор LINE IN как источника для АЦП вместо микрофона */
	void (* setprocparams) (uint_fast8_t procenable, const uint_fast8_t * gains);	/* параметры обработки звука с микрофона (эхо, эквалайзер, ...) */
	const char * label;									/* Название кодека (всегда последний элемент в структуре) */
} codec1if_t;

const codec1if_t * board_getaudiocodecif(void);		// получить интерфейс управления кодеком в сторону оператора

/* Интерфейс к IF кодеку */
typedef struct codec2if_tag
{
	uint_fast8_t (* clocksneed)(void);	/* требуется ли подача тактирования для инициадизации кодека */
	void (* initialize) (void (* io_control)(uint_fast8_t on), uint_fast8_t master);
	const char * label;
} codec2if_t;

const codec2if_t * board_getfpgacodecif(void);		// получить интерфейс управления кодеком для получения данных о радиосигнале

/* загрузка коэффициентов FIR фильтра в FPGA */
void board_fpga_fir_initialize(void);
void board_reload_fir(uint_fast8_t ifir, const FLOAT_t * const kf, unsigned Ntap, unsigned CWidth); /* Выдача рассчитанных параметров фильтра в FPGA (симметричные).если апаратура требует только LOCAL обработки, сделать заглушку */

/* Получение пары (левый и правый) сжмплов для воспроизведения через аудиовыход трансивера.
 * Возврат 0, если нет ничего для воспроизведения.
 */
uint_fast8_t takewavsample(FLOAT32P_t * rv, uint_fast8_t suspend);
void recordsampleSD(FLOAT_t left, FLOAT_t right);
void recordsampleUAC(FLOAT_t left, FLOAT_t right);
void recordsampleHOSTUAC(FLOAT_t left, FLOAT_t right);
void savemonistereo(FLOAT_t ch0, FLOAT_t ch1);

void dsp_fillphones(unsigned nsamples);			// перед передачей по DMA в аудиокодек

typedef FLOAT_t speexel_t;
uint_fast8_t takespeexready(speexel_t * * dest, uint_fast32_t timeMS);
void releasespeexbuffer(speexel_t * t);
speexel_t * allocatespeexbuffer(void);
void savespeexbuffer(speexel_t * t);

typedef struct subscribefloat_tag
{
	LIST_ENTRY item;
	void * ctx;
	void (* cb)(void * ctx, FLOAT_t ch0, FLOAT_t ch1);
} subscribefloat_t;

typedef struct subscribefint_tag
{
	LIST_ENTRY item;
	void * ctx;
	void (* cb)(void * ctx, int_fast32_t ch0, int_fast32_t ch1);
} subscribeint32_t;

typedef struct deliverylist_tag
{
	LIST_ENTRY head;
	LCLSPINLOCK_t listlock;
	IRQL_t irql;
} deliverylist_t;

#if WITHIF4DSP
/* irqlv - на каком уровне IRQL_t будут вызываться фуекции подписавшихся */
void deliverylist_initialize(deliverylist_t * list, IRQL_t irqlv);

void deliveryfloat(deliverylist_t * head, FLOAT_t ch0, FLOAT_t ch1);
void deliveryfloat_buffer(deliverylist_t * head, const FLOAT_t * ch0, const FLOAT_t * ch1, unsigned n);
void deliveryint(deliverylist_t * head, int_fast32_t ch0, int_fast32_t ch1);

void subscribefloat(deliverylist_t * head, subscribefloat_t * target, void * ctx, void (* pfn)(void * ctx, FLOAT_t ch0, FLOAT_t ch1));
void unsubscribefloat(deliverylist_t * head, subscribefloat_t * target);
void subscribeint32(deliverylist_t * head, subscribeint32_t * target, void * ctx, void (* pfn)(void * ctx, int_fast32_t ch0, int_fast32_t ch1));
void unsubscribeint32(deliverylist_t * head, subscribeint32_t * target);

extern deliverylist_t rtstargetsint;	// выход обработчика DMA приема от FPGA
extern deliverylist_t speexoutfloat;	// выход speex и фильтра
extern deliverylist_t afdemodoutfloat;	// выход приемника
extern deliverylist_t speexinfloat;	// вход speex


//void dsp_step32rx(const IFADCvalue_t * buff);	// RX
//void dsp_extbuffer32rts(const IFADCvalue_t * buff);	// RX
void dsp_extbuffer32wfm(const IFADCvalue_t * buff);	// RX
void inject_testsignals(IFADCvalue_t * dbuff);
void savedemod_to_AF_proc(FLOAT_t left, FLOAT_t right);	// Сохранение сэмплов с выхода демодулятора
FLOAT_t rxdmaproc(uint_fast8_t pathi, IFADCvalue_t iv, IFADCvalue_t qv);
void rxdmaprocISB(uint_fast8_t pathi, IFADCvalue_t iv, IFADCvalue_t qv, FLOAT_t * usb, FLOAT_t * lsb);
int isISBMode(uint_fast8_t pathi);

enum {
	AF_EQUALIZER_BANDS = 3,		// число полос
	AF_EQUALIZER_BASE = 8,		// предел регулировки
	AF_EQUALIZER_LOW = 400,		// частота нижней полосы
	AF_EQUALIZER_MID = 1500,	// частота средней полосы
	AF_EQUALIZER_HIGH = 2700	// частота верхней полосы
};
#endif /* WITHIF4DSP */

#if WITHINTEGRATEDDSP


/*
 * Object-oriented NFM Signaling Module for hftrx
 *
 * Target path structure encapsulation using hfrxpath_t object abstraction.
 * Pure C numeric conversions without double promotion.
 * Localization via static bindings.
 */

/* NFM PLL demodulator state structure */
typedef struct {
    FLOAT_t phase;       /* Phase of the numeric controlled oscillator (NCO) */
    FLOAT_t freq;        /* Integral component of the loop filter */
    FLOAT_t kp;          /* Proportional gain of the PLL loop */
    FLOAT_t ki;          /* Integral gain of the PLL loop */
    FLOAT_t lock_avg;    /* Smoothed loop lock indicator (Lock Detector) */
} nfm_pll_t;

/* NFM De-emphasis filter state structure (1st order IIR) */
typedef struct {
    FLOAT_t b0;          /* Filter coefficient b0 */
    FLOAT_t b1;          /* Filter coefficient b1 */
    FLOAT_t a1;          /* Filter coefficient a1 */
    FLOAT_t x1;          /* Delay element for input state x[n-1] */
    FLOAT_t y1;          /* Delay element for output state y[n-1] */
    FLOAT_t denom;
} nfm_deemph_t;

/* CIC Decimator state structure (2nd order, optimized for M=45) */
typedef struct {
    FLOAT_t integrator1;         /* First integrator stage running at 48 kHz */
    FLOAT_t integrator2;         /* Second integrator stage running at 48 kHz */
    FLOAT_t comb1_delay;         /* First comb stage delay element running at 1066 Hz */
    FLOAT_t comb2_delay;         /* Second comb stage delay element running at 1066 Hz */
    uint32_t decimation_counter; /* Downsampling rate counter (0 to 44) */
} ctcss_cic_t;

/* CTCSS Goertzel detector state structure */
typedef struct {
    FLOAT_t coeff;       /* Feedback coefficient */
    FLOAT_t q0;          /* State variable q[n] */
    FLOAT_t q1;          /* State variable q[n-1] */
    FLOAT_t q2;          /* State variable q[n-2] */
    uint32_t count;      /* Current sample index in the block */
    uint32_t block_size; /* Block size N (defines integration window, e.g., 160) */
} ctcss_goertzel_t;

/* DCS Detector state structure */
typedef struct {
    FLOAT_t dcs_integrator;    /* Integrate samples for bit slicing */
    int32_t phase_accumulator; /* Precise NCO phase for clock recovery */
    uint32_t bit_buffer;       /* Shift register for 23 received bits */
    FLOAT_t prev_sample;       /* Last sample for edge detection */
} dcs_detector_t;

typedef uint32_t ncoftw_t;
typedef int32_t ncoftwi_t;

#define NCOFTWBITS 32	// количество битов в ncoftw_t
#define FTWROUND(ftw) ((uint32_t) (ftw))
#define FTWAF001(freq) ((ncoftwi_t) (((int_fast64_t) (freq) << NCOFTWBITS) / ARMI2SRATE100))
#define FTWAF(freq) ((ncoftwi_t) (((int_fast64_t) (freq) << NCOFTWBITS) / (int_fast64_t) ARMI2SRATE))

// Convert ncoftw_t to q31 argument for arm_sin_cos_q31
// The Q31 input value is in the range [-1 0.999999] and is mapped to a degree value in the range [-180 179].
#define FTW2_SINCOS_Q31(angle) ((ncoftwi_t) (angle))
// Convert ncoftw_t to q31 argument for arm_sin_q31
// The Q31 input value is in the range [0 +0.9999] and is mapped to a radian value in the range [0 2*M_PI).
#define FTW2_COS_Q31(angle) ((q31_t) ((((ncoftw_t) (angle)) + 0x80000000) / 2))
#define FAST_Q31_2_FLOAT(val) ((q31_t) (val) / (FLOAT_t) 2147483648)



//////////////////////////
/// IIR

#define BIQUAD_COEFF_IN_STAGE 5													  // coefficients in manual Notch filter order

#define IIR_BIQUAD_MAX_SECTIONS 15
#define IIR_BIQUAD_SECTION_ORDER 2

typedef struct iir_filter {
    int sections;
    int sect_ord;
    double a[IIR_BIQUAD_MAX_SECTIONS * (IIR_BIQUAD_SECTION_ORDER + 1)];
    double b[IIR_BIQUAD_MAX_SECTIONS * (IIR_BIQUAD_SECTION_ORDER + 1)];
    double d[(IIR_BIQUAD_MAX_SECTIONS + 1) * IIR_BIQUAD_SECTION_ORDER];
    double x [333];
} iir_filter_t;

void biquad_create(iir_filter_t *filter, unsigned sect_num);
void fill_biquad_coeffs(iir_filter_t *filter, FLOAT_t *coeffs);

void biquad_zero(iir_filter_t *filter);
void biquad_init_lowpass(iir_filter_t *filter, FLOAT_t fs, FLOAT_t f);
void biquad_init_bandpass(iir_filter_t *filter, FLOAT_t fs, FLOAT_t f1, FLOAT_t f2);
void biquad_init_bandstop(iir_filter_t *filter, FLOAT_t fs, FLOAT_t f1, FLOAT_t f2);
void biquad_init_highpass(iir_filter_t *filter, FLOAT_t fs, FLOAT_t f);
void iir_freq_resp(iir_filter_t *filter, FLOAT_t *hcomplex, FLOAT_t fs, FLOAT_t f);

enum { AMDSTAGES = 7, AMDOUT_IDX = (3 * AMDSTAGES) };


typedef struct
{
	//int run;
	//int buff_size;					// buffer size
	//FLOAT_t *in_buff;					// pointer to input buffer
	//FLOAT_t *out_buff;				// pointer to output buffer
	//int mode;							// demodulation mode
	//FLOAT_t sample_rate;				// sample rate
	FLOAT_t dc;							// dc component in demodulated output
	ncoftwi_t omegai_min;					// pll - minimum lock check parameter
	ncoftwi_t omegai_max;					// pll - maximum lock check parameter
	ncoftwi_t phsi;						// pll - phase accumulator
	ncoftwi_t omegai;						// pll - locked pll frequency
	ncoftwi_t fil_outi;					// pll - filter output
	int64_t g1i, g2i;					// pll - filter gain parameters

	FLOAT_t mtauR;						// carrier removal multiplier
	FLOAT_t onem_mtauR;					// 1.0 - carrier_removal_multiplier
	FLOAT_t mtauI;						// carrier insertion multiplier
	FLOAT_t onem_mtauI;					// 1.0 - carrier_insertion_multiplier

	FLOAT_t a [3 * AMDSTAGES + 3];		// Filter a variables
	FLOAT_t b [3 * AMDSTAGES + 3];		// Filter b variables
	FLOAT_t c [3 * AMDSTAGES + 3];		// Filter c variables
	FLOAT_t d [3 * AMDSTAGES + 3];		// Filter d variables
	FLOAT_t c0 [AMDSTAGES];				// Filter coefficients - path 0
	FLOAT_t c1 [AMDSTAGES];				// Filter coefficients - path 1
	FLOAT_t dsI;						// delayed sample, I path
	FLOAT_t dsQ;						// delayed sample, Q path
	FLOAT_t dc_insert;					// dc component to insert in output
	int sbmode;						// sideband mode
	//int levelfade;					// Fade Leveler switch
} amdemod_t;

#ifndef _ISB_H_
#define _ISB_H_

#include <stdint.h>

#define ISB_FIR_TAPS            257
#define ISB_DELAY_LEN           128  /* Bounded strictly to (ISB_FIR_TAPS - 1) / 2 */

/**
 * @brief Isolated structure for sample-by-sample Independent Sideband (ISB) Demodulator.
 * Contains internal lookup matrices and historical delay lines for 90-degree phase splitting.
 */
typedef struct {
    /* Circular history registers buffers for real-time streaming convolution */
    FLOAT_t buffer_q[ISB_FIR_TAPS];  /* History buffer for the imaginary Q-channel */
    FLOAT_t buffer_i[ISB_DELAY_LEN]; /* Line delay buffer to sync the real I-channel phase */

    uint32_t wr_idx_q;               /* Write pointer index for Q-channel history buffer */
    uint32_t wr_idx_i;               /* Write pointer index for I-channel delay buffer */

    /* Pre-calculated static FIR coefficients for the 90-degree Hilbert transformer */
    FLOAT_t hilbert_taps[ISB_FIR_TAPS];
} isb_demodulator_t;

/* ========================================================================== */
/* ISB DEMODULATOR INTERFACE EXPORTED API PROTOTYPES                          */
/* ========================================================================== */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief GLOBAL ISB INITIALIZER: Clears buffers and pre-calculates Hilbert FIR filter coefficients.
 * @param self Pointer to the active isolated ISB demodulator context.
 */
void dsp_isb_rx_init(isb_demodulator_t * const self);

/**
 * @brief MAIN EXPORT LAYER: Processes one complex IQ sample and extracts independent LSB/USB audio outputs.
 * Executed sample-by-sample inside the hot path sound card DMA interrupt handler.
 *
 * @param self Pointer to the active isolated ISB demodulator context.
 * @param in_i Input real quadrature component (I) from the LPF filtered down-converter.
 * @param in_q Input imaginary quadrature component (Q) from the LPF filtered down-converter.
 * @param out_usb Output pointer to return extracted Upper Sideband (USB) voice sample.
 * @param out_lsb Output pointer to return extracted Lower Sideband (LSB) voice sample.
 */
void dsp_isb_rx_process_sample(
    isb_demodulator_t * const self,
    const FLOAT_t in_i,
    const FLOAT_t in_q,
    FLOAT_t * const out_usb,
    FLOAT_t * const out_lsb);

#ifdef __cplusplus
}
#endif

#endif /* _ISB_H_ */

#include "rtty.h"
#include "ofdm_bpsk.h"

typedef struct {
    nfm_pll_t demodulator;
    nfm_deemph_t audio_filter;

    ctcss_cic_t cic_decimator;
    ctcss_goertzel_t ctcss_det;
    dcs_detector_t dcs_det;

	uint8_t ctcss_squelch_open;
    uint8_t dcs_squelch_open;
    uint16_t dcs_target_code;
} nfm_rx_t;


typedef struct {
	// Фильтр для квадратурных каналов приёмника (floating point).
	FLOAT_t FIRCoef_rx_SSB_IQ [Ntap_rx_SSB_IQ];
	FLOAT_t window_buf [Ntap_rx_SSB_IQ];
	FLOAT32P_t fir_x [Ntap_rx_SSB_IQ * 2];
	uint_fast16_t fir_head;// = 0;
} local_rx_iq_fir_t;

typedef struct {
	// буфер с сохранёнными значениями сэмплов
	FLOAT_t FIRCoef_tx_SSB_IQ [Ntap_tx_SSB_IQ];
	FLOAT_t window_buf [Ntap_tx_SSB_IQ];
	FLOAT32P_t fir_x [Ntap_tx_SSB_IQ * 2];
	uint_fast16_t fir_head;// = 0;
} local_tx_iq_fir_t;

struct mikeclipparams
{
	FLOAT_t mickecliplevelp;// = + 1;	/* positive limit */
	FLOAT_t mickeclipleveln;// = - 1;	/* negative limit */
	FLOAT_t mickeclipscale;// = 1;
};


typedef struct fader_tag
{
	unsigned pos;		// 0..enveloplen	0 - минимальный сигнал на выходе, enveloplen - максимальный
	int_fast8_t (* getIn)(void);	// функция получения входного состояния
	unsigned (* getEnvelopLength)(void);	// функция получения длительности формируемой огибающей
} fader_t;

/* Complete RX Signal Path Object Model for hftrx */
typedef struct {
	const void * sign1;

	fader_t rxFader;
	// NFM
	nfm_rx_t nfm_rx;
    FLOAT_t manualsquelch;

    ncoftw_t anglestep_aflorx;
    ncoftw_t angle_aflorx;

    amdemod_t samdetector;	/* AM demodulator */


    agcparams_t rxsmeterparams;
    agcstate_t rxsmeterstate;	// На каждый приёмник
    agcstate_t rxagcstate;	// На каждый приёмник
    agcparams_t rxagcparams;

    isb_demodulator_t isb_rx;
	rtty_receiver_t rtty_rx;
	ofdm_modem_rx_t ofdm_rx;

	adapter_t nfmdemod;		/* Преобразование выхода demodulator_FM() */
#if WITHDSPLOCALRXFIR
	local_rx_iq_fir_t rx_iq_fir;
#endif /* WITHDSPLOCALRXFIR */

	const void * sign2;
} hfrxpath_t;

/* Complete TX Signal Path Object Model for hftrx */
typedef struct {
	const void * sign1;

	fader_t shapeSidetone;
	fader_t shapeTXEnvelop;
	fader_t shapeCWSSBEnvelop;
	fader_t shapeMoni;

	unsigned enveloplen0;// = NSAITICKS(5) + 1;	/* Изменяется через меню. */

    ncoftw_t anglestep_aflotx;
    ncoftw_t angle_aflotx;

	ncoftw_t gnfmdeviationftw;// = FTWAF(7500);	// 7.5 kHz (-7.5..+7.5) deviation

	rtty_transmitter_t rtty_tx;
	ofdm_modem_tx_t ofdm_tx;

#if WITHDSPLOCALTXFIR
	// Фильтр для квадратурных каналов передатчика (floating point).
	local_tx_iq_fir_t tx_iq_fir;
#endif /* WITHDSPLOCALTXFIR */

	agcstate_t txagcstate;
	agcparams_t mikeagcparams;	// постоянные времени системы АРУ

	struct mikeclipparams mcp;
	const void * sign2;
} hftxpath_t;


hfrxpath_t * hftrx_rxgetpathA(void);
hftxpath_t * hftrx_txgetpath(void);

void modem_init(void);

void modem_spool(void * ctx);
void modem_send(uint_fast8_t c);
void modem_fill(hfrxpath_t * path, IFADCvalue_t * buff);
void modem_parse(hfrxpath_t * path, const IFADCvalue_t * buff);

void modem_test(void);
FLOAT32P_t xget_float_monofreq(void);	// modem test LO quadratures

void process_dmabuffer32rx(const IFADCvalue_t * buff);

#endif /* WITHINTEGRATEDDSP */

#if __STDC__

#define MAXFLOAT	3.40282347e+38F
#define M_LN2		_M_LN2

#define M_E		2.7182818284590452354
#define M_LOG2E		1.4426950408889634074
#define M_LOG10E	0.43429448190325182765
#define M_LN10		2.30258509299404568402
#define M_PI		3.14159265358979323846
#define M_PI_2		1.57079632679489661923
#define M_PI_4		0.78539816339744830962
#define M_1_PI		0.31830988618379067154
#define M_2_PI		0.63661977236758134308
#define M_2_SQRTPI	1.12837916709551257390
#define M_SQRT2		1.41421356237309504880
#define M_SQRT1_2	0.70710678118654752440

#define M_TWOPI         (M_PI * 2.0)
#define M_3PI_4		2.3561944901923448370E0
#define M_SQRTPI        1.77245385090551602792981
#define M_LN2LO         1.9082149292705877000E-10
#define M_LN2HI         6.9314718036912381649E-1
#define M_SQRT3	1.73205080756887719000
#define M_IVLN10        0.43429448190325182765 /* 1 / log(10) */
#define M_LOG2_E        _M_LN2
#define M_INVLN2        1.4426950408889633870E0  /* 1 / log(2) */

#endif /* __STDC__ */

/* установка параметров приемника, передаваемых чрез I2S канал в FPGA */
uint_fast32_t dspfpga_get_nco1(void);
uint_fast32_t dspfpga_get_nco2(void);
uint_fast32_t dspfpga_get_nco3(void);
uint_fast32_t dspfpga_get_nco4(void);
uint_fast32_t dspfpga_get_ncorts(void);

extern volatile phase_t mirror_nco1;
extern volatile phase_t mirror_nco2;
extern volatile phase_t mirror_nco3;
extern volatile phase_t mirror_nco4;
extern volatile phase_t mirror_ncorts;

// Эквалайзер НЧ тракта передатчика
//	• НЧ-блок: 100 Гц, 200 Гц, 300 Гц
//	• СЧ-блок: 600 Гц, 1000 Гц (1 кГц), 1400 Гц
//	• ВЧ-блок: 1900 Гц, 2400 Гц, 2900 Гц, 3400 Гц (последняя полоса работает, только если включена расширенная передача ESSB).

#define BOARD_AFPROC_BANDS 	10
#define EQUALIZERBASE 12	// -12..+12
// ARMSAIRATE - sample rate IF кодека в герцах
#define NSAITICKS(t_ms) ((uint_fast16_t) (((uint_fast32_t) (t_ms) * ARMSAIRATE + 500) / 1000))
#define NSAITICKS2(t_ms, sr) ((uint_fast16_t) (((uint_fast32_t) (t_ms) * (sr) + 500) / 1000))
unsigned hamradio_get_rxfadertime(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* AUDIO_H_INCLUDED */
