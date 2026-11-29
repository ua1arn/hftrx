/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"	// for debug prints
#include "board.h"
#include "audio.h"
#include "buffers.h"
#include "audio_reverb.h"
#include "audio_compressor.h"
#include "display/display.h"

#include "codecs.h"
#include "keyboard.h"	// dtmf
#include "jtty_modem.h"

#include <limits.h>
#include <string.h>
#include <math.h>
#include <atomic>

#include "dspdefines.h"

//#define WITHDOUBLEFIRCOEFS 1

#if 0
	#ifdef __ARM_FP
		#warning Avaliable __ARM_FP
		#if __ARM_FP & 0x02
			#warning Avaliable __ARM_FP - half
		#endif
		#if __ARM_FP & 0x04
			#warning Avaliable __ARM_FP - single
		#endif
		#if __ARM_FP & 0x08
			#warning Avaliable __ARM_FP - double
		#endif
		#ifdef __ARM_FEATURE_FMA
			#warning Avaliable __ARM_FEATURE_FMA
		#endif
	#endif
	#ifdef __ARM_FP_FAST
		#warning __ARM_FP_FAST
	#endif
	#ifdef __ARM_FEATURE_UNALIGNED
		#warning __ARM_FEATURE_UNALIGNED
	#endif
	#ifdef __ARM_FEATURE_DSP
		#warning Avaliable__ARM_FEATURE_DSP
	#endif
	#ifdef __ARM_FP_FAST
		#warning Avaliable __ARM_FP_FAST
	#endif
	#ifdef __ARM_NEON
		#warning Avaliable __ARM_NEON
	#endif
	#ifdef __ARM_NEON_FP
		#warning Avaliable __ARM_NEON_FP
	#endif
	#ifdef FP_FAST_FMA
		#warning Avaliable FP_FAST_FMA
	#endif
	#ifdef FP_FAST_FMAF
		#warning Avaliable FP_FAST_FMAF
	#endif
	#ifdef __ARM_ACLE
		#warning Avaliable __ARM_ACLE
	#endif

	#if __ARM_ARCH_7A__
		#warning Avaliable __ARM_ARCH_7A__
	#endif /* __ARM_ARCH_7A__ */

	#if __ARM_ARCH_8A__
		#warning Avaliable __ARM_ARCH_8A__
	#endif /* __ARM_ARCH_8A__ */
#endif

#ifdef __ARM_ACLE
	#include <arm_acle.h>
#endif /* __ARM_ACLE */

//#if __ARM_NEON
//	#include <arm_neon.h>
//#endif /* __ARM_NEON */


///////////////////////////////////////
//

static uint_fast16_t 	glob_ifgain = BOARD_IFGAIN_MIN;
static int_fast16_t 	glob_agcfence10 = - 73 * 10;
static uint_fast8_t		glob_skipfilteraf;

static uint_fast8_t 	glob_dspmodes [2] = { DSPCTL_MODE_IDLE, DSPCTL_MODE_IDLE, };
static uint_fast8_t 	glob_dsptxmode = DSPCTL_MODE_IDLE;
static uint_fast8_t 	glob_specpeakhold01rx = 20;	// 2 secounda
static uint_fast8_t 	glob_specpeakhold01tx = 20;	// 2 secounda
static uint_fast8_t		glob_agcrate [2] = { 20, 20 }; //10	// 10 дБ изменение входного на 1 дБ выходного
static uint_fast8_t 	glob_agc_scale [2] = { 100, 100 }; // scale в процентах - Для эксперементов по улучшению приема АМ
static uint_fast8_t 	glob_agc_t0 [2] = { 0, 0 }; // chargespeedfast в милисекундах
static uint_fast8_t 	glob_agc_t1 [2] = { 95, 95 }; // chargespeedslow в милисекундах
static uint_fast8_t 	glob_agc_t2 [2] = { 2, 2 };	// dischargespeedslow в сотнях милисекунд (0.1 секунды)
static uint_fast8_t 	glob_agc_thung [2] = { 3, 3 };	// 0.3 S
static uint_fast8_t 	glob_agc_t4 [2] = { 120, 120 }; // dischargespeedfast в милисекундах

static int_fast16_t 	glob_aflowcutrx [2] = { 300, 300 } ;		// Частота низкочастотного среза полосы пропускания (в 10 Гц дискретах)
static int_fast16_t 	glob_afhighcutrx [2] = { 3400, 3400 };	// Частота высокочастотного среза полосы пропускания (в 100 Гц дискретах)
static uint_fast8_t 	glob_afwiderx [2];
static int_fast16_t		glob_fullbw6 [2] = { 1000, 1000 };		/* Частота среза фильтров ПЧ в алгоритме Уивера */
static int_fast32_t		glob_lo6 [2] = { 0, 0 };
static uint_fast16_t 	glob_flttransition [2] = { 0, 0 };
static int_fast16_t 	glob_gainnfmrx [2] = { 100, 100 };
static int_fast8_t		glob_afresponcesrx [2];	// изменение тембра звука в канале приёмника - на Samplerate/2 АЧХ становится на столько децибел

static uint_fast8_t 	glob_squelch_level;

static int_fast16_t 	glob_aflowcuttx = 300 ;		// Частота низкочастотного среза полосы пропускания (в 10 Гц дискретах)
static int_fast16_t 	glob_afhighcuttx = 3400;	// Частота высокочастотного среза полосы пропускания (в 100 Гц дискретах)
static int_fast8_t		glob_afresponcetx;	// изменение тембра звука в канале передатчика - на Samplerate/2 АЧХ становится на столько децибел

static uint_fast8_t 	glob_wnb;	// Noise blanker enable (NB)
static int_fast16_t 	glob_wnbfence10;	// 0.1 dB step noise blanker fence (dbFS)

// codec-related parameters
static uint_fast16_t 	glob_afgainL;
static uint_fast16_t 	glob_afgainR;
static uint_fast8_t 	glob_afmute;	/* отключить звук в наушниках и динамиках */
static uint_fast8_t		glob_lineinput;	/* используется line input вместо микрофона */
static uint_fast8_t 	glob_mikeboost20db;	/* Включение усилителя 20 дБ за микрофоном */
static uint_fast8_t		glob_mikeagc = 1;	/* Включение программной АРУ перед модулятором */
static uint_fast8_t		glob_mikeagcgain = 40;	/* предел усиления в АРУ */
static uint_fast8_t		glob_mikehclip;			/* Ограничитель (0 - не действует, 90 – ограничение наступает на 10 процентах от полной амплитуды) */
static uint_fast8_t 	glob_mikeequal;	// Включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)

#if WITHCOMPRESSOR
static uint_fast8_t		glob_compattack;
static uint_fast8_t		glob_comprelease;
static uint_fast8_t		glob_comphold;
static uint_fast8_t		glob_compgain;
static uint_fast8_t		glob_compthreshold;
#endif /* WITHCOMPRESSOR */

static uint_fast8_t 	glob_mikecomp;

#if WITHREVERB
	static uint_fast8_t glob_reverb;		/* ревербератор */
	static uint_fast8_t glob_reverbdelay = 50;		/* ревербератор - задержка (%) */
	static uint_fast8_t glob_reverbloss = 30;		/* ревербератор - ослабление db на возврате */
#endif /* WITHREVERB */

static uint_fast16_t 	glob_lineamp = WITHLINEINGAINMAX;
static uint_fast16_t	glob_mik1level = WITHMIKEINGAINMAX;
static uint_fast8_t 	glob_txaudio = BOARD_TXAUDIO_MIKE;	// при SSB/AM/FM передача с тестовых источников

#if WITHNOTCHONOFF || WITHNOTCHFREQ
static uint_fast16_t 	glob_notch_freq = 1000;	/* частота NOTCH фильтра */
static uint_fast16_t	glob_notch_width = 500;	/* полоса NOTCH фильтра */
static uint_fast8_t 	glob_notch_mode = BOARD_NOTCH_OFF;		/* включение NOTCH фильтра */
#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */

static uint_fast8_t 	glob_cwedgetime = 4;		/* CW Rise Time (in 1 ms discrete) */
static uint_fast8_t 	glob_sidetonelevel = 10;	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
static uint_fast8_t 	glob_moniflag = 1;		/* Уровень сигнала самопрослушивания в процентах - 0%..100% */
static uint_fast8_t		glob_cwssbtx = 1;		/* разрешение передачи телеграфа как тона в режиме SSB */
#if WITHIF4DSP
static uint_fast8_t 	glob_subtonelevel = 0;	/* Уровень сигнала CTCSS в процентах - 0%..100% */
static uint_fast8_t 	glob_amdepth = 30;		/* Глубина модуляции в АМ - 0..100% */
static int_fast16_t 	glob_fmdeviation = 3500;
static int_fast32_t		glob_DUCscale = BOARDDUCSCALEDENOM;	/* используется при калибровке параметров интерполятора */
static uint_fast8_t 	glob_dspagc = BOARD_AGCCODE_ON;
#endif /* WITHIF4DSP */
static uint_fast16_t	glob_digiscale = 100;	/* Увеличение усиления при передаче в цифровых режимах */
static uint_fast16_t	glob_ssbcale = 100;	/* Увеличение усиления при передаче в SSB */
static uint_fast16_t	glob_cwscale = 100;	/* Увеличение усиления при передаче в CW */
static uint_fast8_t 	glob_digigainmax = 96;

static int_fast16_t		glob_fsadcpower10 = 0;	// мощность, соответствующая full scale от IF ADC с точностью 0.1 дБмВт

static uint_fast8_t		glob_modem_mode;		// применяемая модуляция
static uint_fast32_t	glob_modem_speed100 = 3125;	// скорость передачи с точностью 1/100 бод

static int_fast32_t 	glob_rtty_baudrate10 = 500;	// 50.0
static int_fast32_t 	glob_rtty_shift = 450;	// 450 Hz
static uint_fast8_t 	glob_rtty_inverted = 1;

static uint_fast8_t		glob_mainsubrxmode = BOARD_RXMAINSUB_A_A;	// Левый/правый, A - main RX, B - sub RX

static uint_fast8_t		glob_dsploudspeaker_off;

static uint_fast8_t		glob_swaprts;		// управление боковой выхода спектроанализатора

static volatile uint_fast8_t uacoutplayer;	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
static volatile uint_fast8_t btaudioplayer;	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
static volatile uint_fast8_t datavox;	/* автоматическое изменение источника при появлении звука со стороны компьютера */

#if WITHINTEGRATEDDSP

/* Static allocation for dual-receive independent tracks */
static hfrxpath_t rx_paths [2];
static hftxpath_t tx_path;

hfrxpath_t * hftrx_rxgetpathA(void)
{
	return & rx_paths [0];
}

hftxpath_t * hftrx_txgetpath(void)
{
	return & tx_path;
}

static uint_fast8_t istxreplacedusbactive(void)
{
#if WITHUSBHW && WITHUSBUACOUT
	return (datavox != 0 && buffers_get_uacoutactive() != 0);
#else /* WITHUSBHW && WITHUSBUACOUT */
	return 0;
#endif /* WITHUSBHW && WITHUSBUACOUT */
}

static uint_fast8_t istxreplacedbtactive(void)
{
#if WITHUSEUSBBT && WITHUSEUSBBTAUDIO
	return (datavox != 0 && buffers_get_btoutactive() != 0);
#else /* WITHUSEUSBBT */
	return 0;
#endif /* WITHUSEUSBBTT */
}


// 0..1
static FLOAT_t peakshapef(unsigned shapePos, unsigned enveloplen)	/* shapePos: от 0 до enveloplen0 включительно. */
{
	const q31_t halfcircle = INT32_MAX / 2;
	// The Q31 input value is in the range [0 +0.9999] and is mapped to a radian value in the range [0 2*M_PI).
	const q31_t cosv = arm_cos_q31((int_fast64_t) shapePos * halfcircle / enveloplen);
	const FLOAT_t v = ((FLOAT_t) 1 - FAST_Q31_2_FLOAT(cosv)) * (FLOAT_t) 0.5;	// todo: use arm_q31_to_float
	return v;
}

static void fader_init(fader_t * fader, int_fast8_t (* getIn)(void), unsigned (* getEnvelopLength)(void))
{
	fader->pos = 0;
	fader->getIn = getIn;
	fader->getEnvelopLength = getEnvelopLength;
}

static int fader_shapeCompeted(fader_t * fader)
{
	return fader->pos >= fader->getEnvelopLength();
}

// 0..1
static FLOAT_t fader_shapeStep(fader_t * fader)
{
	const unsigned pos = fader->pos;
	const unsigned enveloplen = fader->getEnvelopLength();
	/* при регулировке длительности нарастания/спада из меню текущая позиция не корректируется */
	if (fader->pos >= enveloplen)
		fader->pos = enveloplen;

	const FLOAT_t v = peakshapef(pos, enveloplen);

	if (fader->getIn())
		fader->pos = pos >= enveloplen ? enveloplen : (pos + 1);
	else
		fader->pos = pos == 0 ? 0 : (pos - 1);
	return v;
}

// Определения для работ по оптимизации быстродействия
#if WITHDEBUG && 0

	// stm32f746, no dualwatch:
	//	dtcount=0, dtmax=0, dtlast=0, dtcount2=41807716, dtmax2=1244, dtlast2=739, dtcount3=41806755, dtmax3=1446, dtlast3=916
	// R7S721xxx, Neon, dualwatch:
	//	dtcount=0, dtmax=0, dtlast=0, dtcount2=15890107, dtmax2=1119, dtlast2=590, dtcount3=31778668, dtmax3=1169, dtlast3=723
	// R7S721xxx, no Neon, dualwatch:
	// dtcount=0, dtmax=0, dtlast=0, dtcount2=184728, dtmax2=1461, dtlast2=911, dtcount3=367872, dtmax3=1169, dtlast3=713

	static volatile uint_fast32_t dtmax = 0, dtlast = 0, dtcount = 0;
	static volatile uint_fast32_t dtmax2 = 0, dtlast2 = 0, dtcount2 = 0;
	static volatile uint_fast32_t dtmax3 = 0, dtlast3 = 0, dtcount3 = 0;
	static uint_fast32_t perft = 0;
	static uint_fast32_t perft2 = 0;
	static uint_fast32_t perft3 = 0;

	static void debug_cleardtmax(void)
	{
		dtmax = 0;
		dtmax2 = 0;
		dtmax3 = 0;
	}

	#define BEGIN_STAMP() do { \
			perft = cpu_getdebugticks(); \
		} while (0)

	#define END_STAMP() do { \
			const uint_fast32_t t2 = cpu_getdebugticks(); \
			if (perft < t2) \
			{ \
				const uint_fast32_t vdt = t2 - perft; \
				dtlast = vdt; /* текущее значение длительности */ \
				if (vdt > dtmax) \
					dtmax = vdt; /* максимальное значение длительности */ \
				++ dtcount; \
			} \
		} while (0)

	#define BEGIN_STAMP2() do { \
			perft2 = cpu_getdebugticks(); \
		} while (0)

	#define END_STAMP2() do { \
			const uint_fast32_t t2 = cpu_getdebugticks(); \
			if (perft2 < t2) \
			{ \
				const uint_fast32_t vdt = t2 - perft2; \
				dtlast2 = vdt; /* текущее значение длительности */ \
				if (vdt > dtmax2) \
					dtmax2 = vdt; /* максимальное значение длительности */ \
				++ dtcount2; \
			} \
		} while (0)

	#define BEGIN_STAMP3() do { \
			perft3 = cpu_getdebugticks(); \
		} while (0)

	#define END_STAMP3() do { \
			const uint_fast32_t t2 = cpu_getdebugticks(); \
			if (perft3 < t2) \
			{ \
				const uint_fast32_t vdt = t2 - perft3; \
				dtlast3 = vdt; /* текущее значение длительности */ \
				if (vdt > dtmax3) \
					dtmax3 = vdt; /* максимальное значение длительности */ \
				++ dtcount3; \
			} \
		} while (0)


	//static uint32_t dd [4];
	/* DSP speed test */
	void dsp_speed_diagnostics(void)
	{
		//PRINTF(PSTR("data=%08lX,%08lX,%08lX,%08lX\n"), dd [0], dd [1], dd [2], dd [3]);
		PRINTF(PSTR("dtcount=%" PRIuFAST32 ", dtmax=%" PRIuFAST32 ", dtlast=%" PRIuFAST32 ", "), dtcount, dtmax, dtlast);
		PRINTF(PSTR("dtcount2=%" PRIuFAST32 ", dtmax2=%" PRIuFAST32 ", dtlast2=%" PRIuFAST32 ", "), dtcount2, dtmax2, dtlast2);
		PRINTF(PSTR("dtcount3=%" PRIuFAST32 ", dtmax3=%" PRIuFAST32 ", dtlast3=%" PRIuFAST32 "\n"), dtcount3, dtmax3, dtlast3);
	}

#else /* WITHDEBUG */

	#define BEGIN_STAMP() do { \
		} while (0)

	#define END_STAMP() do { \
		} while (0)

	#define BEGIN_STAMP2() do { \
		} while (0)

	#define END_STAMP2() do { \
		} while (0)

	#define BEGIN_STAMP3() do { \
		} while (0)

	#define END_STAMP3() do { \
		} while (0)

	static void debug_cleardtmax(void)
	{
	}

	void dsp_speed_diagnostics(void)
	{
	}

#endif /* WITHDEBUG */

void beginstamp(void)
{
	BEGIN_STAMP();
}

void endstamp(void)
{
	END_STAMP();
}

void beginstamp2(void)
{
	BEGIN_STAMP2();
}

void endstamp2(void)
{
	END_STAMP2();
}

void beginstamp3(void)
{
	BEGIN_STAMP3();
}

void endstamp3(void)
{
	END_STAMP3();
}



static FLOAT_t wiver_window_buf [Ntap_trxi_IQ];
static FLOAT_t rx_audio_window_buf [Ntap_rx_AUDIO];
static FLOAT_t tx_mike_window_buf [Ntap_tx_MIKE];

static FLOAT_t txlevelfenceAM = (FLOAT_t) 1 / 2;

static FLOAT_t txlevelfenceSSB = (FLOAT_t) 1 / 2;
static FLOAT_t txlevelfenceDIGI = (FLOAT_t) 1 / 2;

static FLOAT_t txlevelfenceNFM = (FLOAT_t) 1 / 2;
static FLOAT_t txlevelfenceBPSK = (FLOAT_t) 1 / 2;
static FLOAT_t txlevelfenceCW = (FLOAT_t) 1 / 2;

//static uint_fast8_t gwprof = 0;	// work profile - индекс конфигурационной информации, испольуемый для работы */
//static uint_fast8_t globDSPMode [NPROF] [2] = { { DSPCTL_MODE_IDLE, DSPCTL_MODE_IDLE }, { DSPCTL_MODE_IDLE, DSPCTL_MODE_IDLE } };

/* --- Struct Defs for Single EQ Band --- */
typedef struct {
    int32_t f_center;   /* Center frequency of the band in Hz */
    int32_t bandwidth;  /* Bandwidth width in Hz */
    int32_t gain_db;    /* Gain/attenuation value in decibels (e.g., +6.0, -4.5) */
} eq_band_t;

// Эквалайзер НЧ тракта передатчика
//	• НЧ-блок: 100 Гц, 200 Гц, 300 Гц
//	• СЧ-блок: 600 Гц, 1000 Гц (1 кГц), 1400 Гц
//	• ВЧ-блок: 1900 Гц, 2400 Гц, 2900 Гц, 3400 Гц (последняя полоса работает, только если включена расширенная передача ESSB).
static eq_band_t tx_eq [] =
{
		{	.f_center = 100, .bandwidth = 100, .gain_db = 0,	},
		{	.f_center = 200, .bandwidth = 140, .gain_db = 0,	},
		{	.f_center = 300, .bandwidth = 200, .gain_db = 0,	},
		{	.f_center = 600, .bandwidth = 210, .gain_db = 0,	},
		{	.f_center = 1000, .bandwidth = 420, .gain_db = 0,	},
		{	.f_center = 1400, .bandwidth = 700, .gain_db = 0,	},
		{	.f_center = 1900, .bandwidth = 980, .gain_db = 0,	},
		{	.f_center = 2400, .bandwidth = 1340, .gain_db = 0,	},
		{	.f_center = 2900, .bandwidth = 2050, .gain_db = 0,	},
		{	.f_center = 3400, .bandwidth = 2400 , .gain_db = 0,	},
};

/* Параметры АМ модулятора */
static FLOAT_t amshapesignalHALF;
static FLOAT_t amcarrierHALF;

static FLOAT_t shapeTXEnvelopStep(hftxpath_t * const txpath);	// 0..1
static FLOAT_t shapeCWSSBEnvelopStep(hftxpath_t * const txpath);	// 0..1
static uint_fast8_t getTxShapeNotComplete(hftxpath_t * const txpath);

static FLOAT32P_t getsampmlemike2(void);
static FLOAT32P_t getsampmleusb2(void);
static FLOAT32P_t getsampmlebt2(void);

static int getRxGate(void);	/* разрешение работы тракта в режиме приёма */


#if 0
/* $Id$ */
/*
 * JTTY (4-GFSK) TX Modulator and RX Demodulator
 * Adapted for hftrx / CMSIS-DSP architecture
 *
 * Conventions:
 *  - No standard header includes (relies on dspdefines.h / arm_math.h types)
 *  - Uses FLOAT_t, COMPLEX_t, ARM_MORPH, COSF, SINF, EXPF, SQRTF, FMAXF, FMINF, ROUNDF
 *  - Separate TX and RX contexts (no mutable global state)
 *  - All functions and constants declared static
 *  - Constants and non-modified variables marked const
 *  - Boolean values stored as int
 */

/* ============================================================================
 * Common Physical & Protocol Constants
 * ============================================================================ */

#define JTTY_SYMBOL_RATE            31.25
#define JTTY_TONE_SPACING_HZ        31.25
#define JTTY_GAUSS_BT               0.5
#define JTTY_GAUSS_SPAN_SYMS        3U
#define JTTY_MAX_FIR_TAPS           512U

/* Frame structure: 9 sync symbols + 50 data symbols = 59 symbols (1.888 s) */
#define JTTY_FRAME_SYMBOLS          59U
#define JTTY_SYNC_SYMBOLS           9U
#define JTTY_DATA_SYMBOLS           50U
#define JTTY_PAYLOAD_BITS           50U

/* Ring buffer sizes for ASCII TX/RX queues */
#define JTTY_TX_ASCII_FIFO_SIZE     128U
#define JTTY_RX_ASCII_FIFO_SIZE     128U

/* RX internal decimated sample rate: 64 samples per 32 ms symbol -> 31.25 Hz/bin */
#define JTTY_RX_INT_FS              2000.0
#define JTTY_RX_FFT_SIZE            64U
#define JTTY_RX_OVERSAMPLE          4U      /* Step = 16 samples (8 ms = 1/4 symbol) */
#define JTTY_RX_STEP_SAMPLES        (JTTY_RX_FFT_SIZE / JTTY_RX_OVERSAMPLE)
#define JTTY_RX_HIST_LEN            (JTTY_FRAME_SYMBOLS * JTTY_RX_OVERSAMPLE)

/* AFC search range in FFT bins around center frequency (+/- 4 bins = +/- 125 Hz) */
#define JTTY_AFC_HALF_BINS          4

/* Convolutional code parameters (K=7, rate 1/2, G1=0171, G2=0133) */
#define JTTY_VITERBI_STATES         64U
#define JTTY_VITERBI_POLY1          0x79U
#define JTTY_VITERBI_POLY2          0x5BU

/* 4-FSK Sync sequence (9 symbols, values 0..3) */
static const uint8_t jtty_sync_vec [JTTY_SYNC_SYMBOLS] = { 0U, 2U, 3U, 1U, 2U, 0U, 3U, 1U, 0U };

/* ============================================================================
 * Common Helper Functions
 * ============================================================================ */

/* Clamp FLOAT_t value into [min_val, max_val] using FMAXF and FMINF */
static FLOAT_t jtty_clamp(const FLOAT_t val, const FLOAT_t min_val, const FLOAT_t max_val)
{
    return FMINF(FMAXF(val, min_val), max_val);
}

/* Map ASCII character to 6-bit JTTY free-text alphabet (0..63) */
static uint8_t jtty_ascii_to_6bit(const char ch)
{
    if ((ch >= '0') && (ch <= '9'))
    {
        return (uint8_t) (ch - '0');          /* 0..9 */
    }
    if ((ch >= 'A') && (ch <= 'Z'))
    {
        return (uint8_t) (ch - 'A' + 10);     /* 10..35 */
    }
    if ((ch >= 'a') && (ch <= 'z'))
    {
        return (uint8_t) (ch - 'a' + 10);     /* Upper-case fold */
    }
    switch (ch)
    {
        case ' ': return 36U;
        case '+': return 37U;
        case '-': return 38U;
        case '.': return 39U;
        case '/': return 40U;
        case '?': return 41U;
        case ',': return 42U;
        case '!': return 43U;
        case '=': return 44U;
        case ':': return 45U;
        default:  return 36U; /* Space fallback */
    }
}

/* Map 6-bit JTTY code back to ASCII character */
static char jtty_6bit_to_ascii(const uint8_t code)
{
    const uint8_t c = code & 0x3FU;
    if (c <= 9U)
    {
        return (char) ('0' + c);
    }
    if (c <= 35U)
    {
        return (char) ('A' + (c - 10U));
    }
    switch (c)
    {
        case 36U: return ' ';
        case 37U: return '+';
        case 38U: return '-';
        case 39U: return '.';
        case 40U: return '/';
        case 41U: return '?';
        case 42U: return ',';
        case 43U: return '!';
        case 44U: return '=';
        case 45U: return ':';
        default:  return ' ';
    }
}

/* Compute CRC-12 over 38 payload bits */
static uint16_t jtty_crc12(const uint64_t data38)
{
    uint16_t crc = 0U;
    uint32_t i;
    for (i = 0U; i < 38U; ++i)
    {
        const uint16_t bit = (uint16_t) ((data38 >> (37U - i)) & 1ULL);
        const uint16_t msb = (crc >> 11U) & 1U;
        crc = (uint16_t) ((crc << 1U) & 0x0FFFU);
        if ((msb ^ bit) != 0U)
        {
            crc ^= 0x080FU;
        }
    }
    return crc;
}

/* Compute parity of 7-bit shift register masked by generator polynomial */
static uint8_t jtty_parity7(const uint8_t val)
{
    uint8_t v = val;
    v ^= (uint8_t) (v >> 4U);
    v ^= (uint8_t) (v >> 2U);
    v ^= (uint8_t) (v >> 1U);
    return (uint8_t) (v & 1U);
}

/* ============================================================================
 * TX Modulator (ASCII FIFO -> 59-Symbol Frame -> Gaussian FIR -> Continuous IQ)
 * ============================================================================ */

typedef struct
{
    FLOAT_t sample_rate;
    FLOAT_t samples_per_symbol;
    FLOAT_t sample_counter;

    FLOAT_t center_freq_hz;
    FLOAT_t tone_spacing_hz;
    FLOAT_t phase_acc;

    int is_active;

    /* Ring buffer for incoming ASCII characters */
    char ascii_fifo [JTTY_TX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;

    /* Current 59-symbol frame buffer */
    uint8_t frame_syms [JTTY_FRAME_SYMBOLS];
    uint32_t sym_idx;

    /* CMSIS-DSP Gaussian pulse shaping FIR */
    ARM_MORPH(arm_fir_instance) gauss_fir;
    FLOAT_t fir_coeffs [JTTY_MAX_FIR_TAPS];
    FLOAT_t fir_state [JTTY_MAX_FIR_TAPS + 1U];
    uint32_t fir_num_taps;
} jtty_tx_ctx_t;

/* Generate normalized Gaussian FIR impulse response coefficients */
static void jtty_tx_init_gaussian_fir(jtty_tx_ctx_t * const ctx)
{
    const uint32_t sps = (uint32_t) ROUNDF(ctx->sample_rate / JTTY_SYMBOL_RATE);
    uint32_t taps = sps * JTTY_GAUSS_SPAN_SYMS;

    if ((taps % 2U) == 0U)
    {
        taps += 1U;
    }
    if (taps > JTTY_MAX_FIR_TAPS)
    {
        taps = JTTY_MAX_FIR_TAPS;
    }
    ctx->fir_num_taps = taps;

    /* alpha = sqrt(ln(2)/2) / BT */
    const FLOAT_t alpha = 0.5887050112577373 / JTTY_GAUSS_BT;
    const FLOAT_t half_span = (FLOAT_t) (taps - 1U) * 0.5;
    FLOAT_t sum = 0.0;
    uint32_t i;

    for (i = 0U; i < taps; ++i)
    {
        const FLOAT_t t_norm = ((FLOAT_t) i - half_span) / (FLOAT_t) sps;
        const FLOAT_t x = (3.14159265358979323846 * t_norm) / alpha;
        const FLOAT_t coeff = EXPF(-2.0 * x * x);
        ctx->fir_coeffs [i] = coeff;
        sum += coeff;
    }

    if (sum > 0.0)
    {
        const FLOAT_t inv_sum = 1.0 / sum;
        for (i = 0U; i < taps; ++i)
        {
            ctx->fir_coeffs [i] *= inv_sum;
        }
    }

    for (i = 0U; i < (taps + 1U); ++i)
    {
        ctx->fir_state [i] = 0.0;
    }

    ARM_MORPH(arm_fir_init)(&ctx->gauss_fir, (uint16_t) taps, ctx->fir_coeffs, ctx->fir_state, 1U);
}

/* Pack up to 6 ASCII characters from FIFO into a 59-symbol JTTY frame */
static int jtty_tx_build_next_frame(jtty_tx_ctx_t * const ctx)
{
    if (ctx->fifo_head == ctx->fifo_tail)
    {
        return 0; /* FIFO empty */
    }

    /* Pack 6 characters (36 bits) + 2 control bits = 38 bits */
    uint64_t payload38 = 0ULL;
    uint32_t chars_packed = 0U;
    uint32_t i;

    for (i = 0U; i < 6U; ++i)
    {
        uint8_t code6 = 36U; /* Default space padding */
        if (ctx->fifo_head != ctx->fifo_tail)
        {
            const char ch = ctx->ascii_fifo [ctx->fifo_tail];
            ctx->fifo_tail = (ctx->fifo_tail + 1U) % JTTY_TX_ASCII_FIFO_SIZE;
            code6 = jtty_ascii_to_6bit(ch);
            chars_packed += 1U;
        }
        payload38 = (payload38 << 6U) | (uint64_t) code6;
    }

    /* Bit 1: Free-text frame type (1), Bit 0: EOM flag (1 if FIFO is now empty) */
    const uint64_t is_eom = (ctx->fifo_head == ctx->fifo_tail) ? 1ULL : 0ULL;
    payload38 = (payload38 << 2U) | 0x02ULL | is_eom;

    /* Append 12-bit CRC -> 50 bits total */
    const uint16_t crc = jtty_crc12(payload38);
    const uint64_t frame50 = (payload38 << 12U) | (uint64_t) crc;

    /* Rate 1/2 Convolutional Encoder (K=7, G1=0171, G2=0133) -> 100 bits -> 50 Gray dibits */
    uint8_t conv_reg = 0U;
    uint8_t data_dibits [JTTY_DATA_SYMBOLS];

    for (i = 0U; i < JTTY_PAYLOAD_BITS; ++i)
    {
        const uint8_t in_bit = (uint8_t) ((frame50 >> (49U - i)) & 1ULL);
        conv_reg = (uint8_t) (((conv_reg << 1U) | in_bit) & 0x7FU);

        const uint8_t p1 = jtty_parity7(conv_reg & JTTY_VITERBI_POLY1);
        const uint8_t p2 = jtty_parity7(conv_reg & JTTY_VITERBI_POLY2);

        const uint8_t dibit = (uint8_t) ((p1 << 1U) | p2);
        data_dibits [i] = (uint8_t) (dibit ^ (dibit >> 1U));
    }

    /* Assemble 59-symbol frame: [9 sync symbols] + [50 data symbols] */
    for (i = 0U; i < JTTY_SYNC_SYMBOLS; ++i)
    {
        ctx->frame_syms [i] = jtty_sync_vec [i];
    }
    for (i = 0U; i < JTTY_DATA_SYMBOLS; ++i)
    {
        ctx->frame_syms [JTTY_SYNC_SYMBOLS + i] = data_dibits [i];
    }

    ctx->sym_idx = 0U;
    return (chars_packed > 0U) ? 1 : 0;
}

/* Initialize JTTY TX context */
static void jtty_tx_init(jtty_tx_ctx_t * const ctx, const FLOAT_t sample_rate, const FLOAT_t center_freq_hz)
{
    ctx->sample_rate = sample_rate;
    ctx->samples_per_symbol = sample_rate / JTTY_SYMBOL_RATE;
    ctx->sample_counter = 0.0;
    ctx->center_freq_hz = center_freq_hz;
    ctx->tone_spacing_hz = JTTY_TONE_SPACING_HZ;
    ctx->phase_acc = 0.0;
    ctx->is_active = 0;
    ctx->fifo_head = 0U;
    ctx->fifo_tail = 0U;
    ctx->sym_idx = JTTY_FRAME_SYMBOLS;

    jtty_tx_init_gaussian_fir(ctx);
}

/* Push an ASCII character into the TX queue (returns 1 on success, 0 if full) */
static int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch)
{
    const uint32_t next_head = (ctx->fifo_head + 1U) % JTTY_TX_ASCII_FIFO_SIZE;
    if (next_head == ctx->fifo_tail)
    {
        return 0;
    }
    ctx->ascii_fifo [ctx->fifo_head] = ch;
    ctx->fifo_head = next_head;

    if (ctx->is_active == 0)
    {
        if (jtty_tx_build_next_frame(ctx) != 0)
        {
            ctx->sample_counter = 0.0;
            ctx->is_active = 1;
        }
    }
    return 1;
}

/* Query whether TX modulator is currently sending symbols (for external envelope control) */
static int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx)
{
    return ctx->is_active;
}

/* Called at sample_rate; outputs constant-envelope I/Q pair (envelope applied externally) */
static COMPLEX_t jtty_tx_process_sample(jtty_tx_ctx_t * const ctx)
{
    COMPLEX_t iq_out = { 0.0, 0.0 };

    if (ctx->is_active == 0)
    {
        return iq_out;
    }

    const uint8_t sym = ctx->frame_syms [ctx->sym_idx] & 0x03U;

    ctx->sample_counter += 1.0;
    if (ctx->sample_counter >= ctx->samples_per_symbol)
    {
        ctx->sample_counter -= ctx->samples_per_symbol;
        ctx->sym_idx += 1U;

        if (ctx->sym_idx >= JTTY_FRAME_SYMBOLS)
        {
            if (jtty_tx_build_next_frame(ctx) == 0)
            {
                ctx->is_active = 0;
                return iq_out;
            }
        }
    }

    const FLOAT_t sym_offset = ((FLOAT_t) sym - 1.5) * ctx->tone_spacing_hz;
    FLOAT_t shaped_freq = 0.0;
    ARM_MORPH(arm_fir)(&ctx->gauss_fir, &sym_offset, &shaped_freq, 1U);

    const FLOAT_t inst_freq = ctx->center_freq_hz + shaped_freq;
    const FLOAT_t two_pi = 6.28318530717958647692;
    const FLOAT_t pi = 3.14159265358979323846;

    ctx->phase_acc += (two_pi * inst_freq) / ctx->sample_rate;
    if (ctx->phase_acc > pi)
    {
        ctx->phase_acc -= two_pi;
    }
    else if (ctx->phase_acc < -pi)
    {
        ctx->phase_acc += two_pi;
    }

    iq_out.i = jtty_clamp(COSF(ctx->phase_acc), -1.0, 1.0);
    iq_out.q = jtty_clamp(SINF(ctx->phase_acc), -1.0, 1.0);

    return iq_out;
}

/* ============================================================================
 * RX Demodulator (Decimation -> CFFT -> AFC Search -> Soft Viterbi -> CRC-12)
 * ============================================================================ */

typedef struct
{
    FLOAT_t ext_sample_rate;
    FLOAT_t center_freq_hz;

    /* NCO and Integrate & Dump decimator from ext_sample_rate down to 2000 Hz */
    FLOAT_t nco_phase;
    FLOAT_t nco_step;
    FLOAT_t decim_ratio;
    FLOAT_t decim_phase;
    COMPLEX_t decim_acc;
    uint32_t decim_count;

    /* Sliding 64-sample complex buffer at 2000 Hz */
    COMPLEX_t ring_buf [JTTY_RX_FFT_SIZE];
    uint32_t ring_idx;
    uint32_t step_counter;

    /* CMSIS-DSP CFFT instance and scratch buffer (interleaved I/Q) */
    ARM_MORPH(arm_cfft_instance) cfft_inst;
    FLOAT_t fft_buf [JTTY_RX_FFT_SIZE * 2U];
    FLOAT_t win_table [JTTY_RX_FFT_SIZE];

    /* Circular history of 64-bin power spectra (236 quarter-symbol steps) */
    FLOAT_t spec_hist [JTTY_RX_HIST_LEN][JTTY_RX_FFT_SIZE];
    uint32_t hist_idx;
    uint32_t cooldown_steps;

    /* Last locked AFC frequency offset in Hz */
    FLOAT_t afc_offset_hz;

    /* Output ASCII ring buffer */
    char ascii_fifo [JTTY_RX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;
} jtty_rx_ctx_t;

static void jtty_rx_push_char(jtty_rx_ctx_t * const ctx, const char ch)
{
    const uint32_t next_head = (ctx->fifo_head + 1U) % JTTY_RX_ASCII_FIFO_SIZE;
    if (next_head != ctx->fifo_tail)
    {
        ctx->ascii_fifo [ctx->fifo_head] = ch;
        ctx->fifo_head = next_head;
    }
}

/* Read decoded ASCII character from RX FIFO (-1 if empty) */
static int jtty_rx_get_char(jtty_rx_ctx_t * const ctx)
{
    if (ctx->fifo_head == ctx->fifo_tail)
    {
        return -1;
    }
    const char ch = ctx->ascii_fifo [ctx->fifo_tail];
    ctx->fifo_tail = (ctx->fifo_tail + 1U) % JTTY_RX_ASCII_FIFO_SIZE;
    return (int) (uint8_t) ch;
}

/* Query current AFC frequency offset in Hz */
static FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx)
{
    return ctx->afc_offset_hz;
}

/* Initialize JTTY RX context */
static void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz)
{
    const FLOAT_t two_pi = 6.28318530717958647692;
    uint32_t i;
    uint32_t b;

    ctx->ext_sample_rate = ext_sample_rate;
    ctx->center_freq_hz = center_freq_hz;

    /* Shift center_freq_hz so nominal 4-FSK tones {0,1,2,3} fall onto FFT bins {0,1,2,3} */
    const FLOAT_t base_shift_hz = center_freq_hz - (1.5 * JTTY_TONE_SPACING_HZ);
    ctx->nco_phase = 0.0;
    ctx->nco_step = (two_pi * base_shift_hz) / ext_sample_rate;

    ctx->decim_ratio = ext_sample_rate / JTTY_RX_INT_FS;
    ctx->decim_phase = 0.0;
    ctx->decim_acc.i = 0.0;
    ctx->decim_acc.q = 0.0;
    ctx->decim_count = 0U;

    ctx->ring_idx = 0U;
    ctx->step_counter = 0U;
    ctx->hist_idx = 0U;
    ctx->cooldown_steps = 0U;
    ctx->afc_offset_hz = 0.0;
    ctx->fifo_head = 0U;
    ctx->fifo_tail = 0U;

    /* Initialize 64-point CFFT from CMSIS-DSP */
    ARM_MORPH(arm_cfft_init)(&ctx->cfft_inst, JTTY_RX_FFT_SIZE);

    /* Hamming window to suppress spectral leakage */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const FLOAT_t arg = (two_pi * (FLOAT_t) i) / (FLOAT_t) (JTTY_RX_FFT_SIZE - 1U);
        ctx->win_table [i] = 0.54 - (0.46 * COSF(arg));
        ctx->ring_buf [i].i = 0.0;
        ctx->ring_buf [i].q = 0.0;
    }

    for (i = 0U; i < JTTY_RX_HIST_LEN; ++i)
    {
        for (b = 0U; b < JTTY_RX_FFT_SIZE; ++b)
        {
            ctx->spec_hist [i][b] = 0.0;
        }
    }
}

/* 64-state Soft-Decision Viterbi Decoder (K=7, rate 1/2)
 * llr_msb and llr_lsb: positive = bit '1' more likely, negative = bit '0' more likely
 */
static uint64_t jtty_viterbi_decode(const FLOAT_t * const llr_msb, const FLOAT_t * const llr_lsb)
{
    FLOAT_t path_metric [JTTY_VITERBI_STATES];
    FLOAT_t next_metric [JTTY_VITERBI_STATES];
    uint64_t survivor_path [JTTY_VITERBI_STATES];
    uint64_t next_path [JTTY_VITERBI_STATES];
    uint32_t s;
    uint32_t step;

    path_metric [0] = 0.0;
    survivor_path [0] = 0ULL;
    for (s = 1U; s < JTTY_VITERBI_STATES; ++s)
    {
        path_metric [s] = -1.0e12;
        survivor_path [s] = 0ULL;
    }

    for (step = 0U; step < JTTY_PAYLOAD_BITS; ++step)
    {
        const FLOAT_t m_msb = llr_msb [step];
        const FLOAT_t m_lsb = llr_lsb [step];

        for (s = 0U; s < JTTY_VITERBI_STATES; ++s)
        {
            next_metric [s] = -1.0e12;
            next_path [s] = 0ULL;
        }

        for (s = 0U; s < JTTY_VITERBI_STATES; ++s)
        {
            if (path_metric [s] <= -0.5e12)
            {
                continue;
            }

            uint32_t in_bit;
            for (in_bit = 0U; in_bit < 2U; ++in_bit)
            {
                const uint8_t reg7 = (uint8_t) ((s << 1U) | in_bit);
                const uint32_t next_state = (uint32_t) (reg7 & 0x3FU);

                const uint8_t c1 = jtty_parity7(reg7 & JTTY_VITERBI_POLY1);
                const uint8_t c2 = jtty_parity7(reg7 & JTTY_VITERBI_POLY2);

                const FLOAT_t bm1 = (c1 != 0U) ? m_msb : -m_msb;
                const FLOAT_t bm2 = (c2 != 0U) ? m_lsb : -m_lsb;
                const FLOAT_t cand_metric = path_metric [s] + bm1 + bm2;

                if (cand_metric > next_metric [next_state])
                {
                    next_metric [next_state] = cand_metric;
                    next_path [next_state] = (survivor_path [s] << 1U) | (uint64_t) in_bit;
                }
            }
        }

        for (s = 0U; s < JTTY_VITERBI_STATES; ++s)
        {
            path_metric [s] = next_metric [s];
            survivor_path [s] = next_path [s];
        }
    }

    uint32_t best_state = 0U;
    FLOAT_t best_metric = path_metric [0];
    for (s = 1U; s < JTTY_VITERBI_STATES; ++s)
    {
        if (path_metric [s] > best_metric)
        {
            best_metric = path_metric [s];
            best_state = s;
        }
    }

    return survivor_path [best_state];
}

/* Search AFC offset across FFT bins, compute soft LLR metrics, decode Viterbi & check CRC-12 */
static void jtty_rx_search_and_decode(jtty_rx_ctx_t * const ctx)
{
    int best_bin_offset = 0;
    FLOAT_t best_snr = 0.0;
    int bin_off;

    /* 1. AFC Frequency Search across candidate bin offsets */
    for (bin_off = -JTTY_AFC_HALF_BINS; bin_off <= JTTY_AFC_HALF_BINS; ++bin_off)
    {
        FLOAT_t sig_sum = 0.0;
        FLOAT_t noise_sum = 0.0;
        uint32_t s;

        for (s = 0U; s < JTTY_SYNC_SYMBOLS; ++s)
        {
            const uint8_t expected_tone = jtty_sync_vec [s];
            uint32_t t;
            for (t = 0U; t < 4U; ++t)
            {
                const uint32_t fft_bin = (uint32_t) ((int) t + bin_off + (int) JTTY_RX_FFT_SIZE) % JTTY_RX_FFT_SIZE;
                FLOAT_t e_sym = 0.0;
                uint32_t q;
                for (q = 0U; q < JTTY_RX_OVERSAMPLE; ++q)
                {
                    const uint32_t h_idx = (ctx->hist_idx + (s * JTTY_RX_OVERSAMPLE) + q) % JTTY_RX_HIST_LEN;
                    e_sym += ctx->spec_hist [h_idx][fft_bin];
                }

                if (t == expected_tone)
                {
                    sig_sum += e_sym;
                }
                else
                {
                    noise_sum += e_sym;
                }
            }
        }

        if (noise_sum > 0.0)
        {
            const FLOAT_t snr_est = sig_sum / (noise_sum * 0.3333333);
            if (snr_est > best_snr)
            {
                best_snr = snr_est;
                best_bin_offset = bin_off;
            }
        }
    }

    /* Threshold check before running Viterbi decoder */
    if (best_snr < 2.8)
    {
        return;
    }

    /* 2. Extract 50 data symbol energies at locked AFC offset and compute soft LLR */
    FLOAT_t llr_msb [JTTY_DATA_SYMBOLS];
    FLOAT_t llr_lsb [JTTY_DATA_SYMBOLS];
    uint32_t d;

    for (d = 0U; d < JTTY_DATA_SYMBOLS; ++d)
    {
        const uint32_t sym_pos = JTTY_SYNC_SYMBOLS + d;
        FLOAT_t e_tone [4] = { 0.0, 0.0, 0.0, 0.0 };
        uint32_t t;

        for (t = 0U; t < 4U; ++t)
        {
            const uint32_t fft_bin = (uint32_t) ((int) t + best_bin_offset + (int) JTTY_RX_FFT_SIZE) % JTTY_RX_FFT_SIZE;
            uint32_t q;
            for (q = 0U; q < JTTY_RX_OVERSAMPLE; ++q)
            {
                const uint32_t h_idx = (ctx->hist_idx + (sym_pos * JTTY_RX_OVERSAMPLE) + q) % JTTY_RX_HIST_LEN;
                e_tone [t] += ctx->spec_hist [h_idx][fft_bin];
            }
            /* Convert power to amplitude metric using SQRTF from dspdefines.h */
            e_tone [t] = SQRTF(FMAXF(0.0, e_tone [t]));
        }

        /* Gray code mapping:
         * tone 0 -> bits 00
         * tone 1 -> bits 01
         * tone 2 -> bits 11
         * tone 3 -> bits 10
         */
        const FLOAT_t p_msb1 = FMAXF(e_tone [2], e_tone [3]);
        const FLOAT_t p_msb0 = FMAXF(e_tone [0], e_tone [1]);
        const FLOAT_t p_lsb1 = FMAXF(e_tone [1], e_tone [2]);
        const FLOAT_t p_lsb0 = FMAXF(e_tone [0], e_tone [3]);

        llr_msb [d] = jtty_clamp(p_msb1 - p_msb0, -100.0, 100.0);
        llr_lsb [d] = jtty_clamp(p_lsb1 - p_lsb0, -100.0, 100.0);
    }

    /* 3. Run 64-state Soft-Decision Viterbi Decoder */
    const uint64_t decoded50 = jtty_viterbi_decode(llr_msb, llr_lsb);
    const uint64_t payload38 = (decoded50 >> 12U) & 0x3FFFFFFFFFULL;
    const uint16_t rx_crc12 = (uint16_t) (decoded50 & 0x0FFFU);

    /* 4. Validate CRC-12 to eliminate false decodes */
    if (jtty_crc12(payload38) != rx_crc12)
    {
        return;
    }

    /* Valid frame decoded: update AFC readout and unpack 6 ASCII characters */
    ctx->afc_offset_hz = (FLOAT_t) best_bin_offset * JTTY_TONE_SPACING_HZ;

    const uint64_t chars36 = (payload38 >> 2U);
    uint32_t c;
    for (c = 0U; c < 6U; ++c)
    {
        const uint8_t code6 = (uint8_t) ((chars36 >> ((5U - c) * 6U)) & 0x3FU);
        jtty_rx_push_char(ctx, jtty_6bit_to_ascii(code6));
    }

    /* Suppress duplicate decodes on adjacent quarter-symbol steps */
    ctx->cooldown_steps = (JTTY_FRAME_SYMBOLS - 2U) * JTTY_RX_OVERSAMPLE;
}

/* Execute 64-point CFFT via CMSIS-DSP on current window and push power spectrum to history */
static void jtty_rx_process_fft_step(jtty_rx_ctx_t * const ctx)
{
    uint32_t i;
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const uint32_t r_idx = (ctx->ring_idx + i) % JTTY_RX_FFT_SIZE;
        const FLOAT_t w = ctx->win_table [i];
        ctx->fft_buf [2U * i]        = ctx->ring_buf [r_idx].i * w;
        ctx->fft_buf [(2U * i) + 1U] = ctx->ring_buf [r_idx].q * w;
    }

    /* Forward complex FFT (ifftFlag = 0, bitReverseFlag = 1) */
    ARM_MORPH(arm_cfft)(&ctx->cfft_inst, ctx->fft_buf, 0U, 1U);

    /* Store bin magnitudes squared into circular spectral history */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const FLOAT_t re = ctx->fft_buf [2U * i];
        const FLOAT_t im = ctx->fft_buf [(2U * i) + 1U];
        ctx->spec_hist [ctx->hist_idx][i] = (re * re) + (im * im);
    }

    ctx->hist_idx = (ctx->hist_idx + 1U) % JTTY_RX_HIST_LEN;

    if (ctx->cooldown_steps > 0U)
    {
        ctx->cooldown_steps -= 1U;
    }
    else
    {
        jtty_rx_search_and_decode(ctx);
    }
}

/* Process one incoming RX I/Q sample at external sample_rate */
static void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const COMPLEX_t iq_in)
{
    const FLOAT_t two_pi = 6.28318530717958647692;
    const FLOAT_t pi = 3.14159265358979323846;

    /* 1. Frequency shift to place lowest nominal JTTY tone at bin 0 */
    const FLOAT_t lo_i = COSF(ctx->nco_phase);
    const FLOAT_t lo_q = -SINF(ctx->nco_phase);

    ctx->nco_phase += ctx->nco_step;
    if (ctx->nco_phase > pi)
    {
        ctx->nco_phase -= two_pi;
    }
    else if (ctx->nco_phase < -pi)
    {
        ctx->nco_phase += two_pi;
    }

    const COMPLEX_t shifted =
    {
        (iq_in.i * lo_i) - (iq_in.q * lo_q),
        (iq_in.i * lo_q) + (iq_in.q * lo_i)
    };

    /* 2. Integrate & Dump decimator from ext_sample_rate down to 2000 Hz */
    ctx->decim_acc.i += shifted.i;
    ctx->decim_acc.q += shifted.q;
    ctx->decim_count += 1U;
    ctx->decim_phase += 1.0;

    if (ctx->decim_phase >= ctx->decim_ratio)
    {
        ctx->decim_phase -= ctx->decim_ratio;

        const FLOAT_t inv_cnt = 1.0 / FMAXF(1.0, (FLOAT_t) ctx->decim_count);
        ctx->ring_buf [ctx->ring_idx].i = ctx->decim_acc.i * inv_cnt;
        ctx->ring_buf [ctx->ring_idx].q = ctx->decim_acc.q * inv_cnt;
        ctx->ring_idx = (ctx->ring_idx + 1U) % JTTY_RX_FFT_SIZE;

        ctx->decim_acc.i = 0.0;
        ctx->decim_acc.q = 0.0;
        ctx->decim_count = 0U;

        /* 3. Trigger 64-point FFT every 16 decimated samples (8 ms = 1/4 symbol) */
        ctx->step_counter += 1U;
        if (ctx->step_counter >= JTTY_RX_STEP_SAMPLES)
        {
            ctx->step_counter = 0U;
            jtty_rx_process_fft_step(ctx);
        }
    }
}

#endif


#if 0
static FLOAT_t peekvalf(uint32_t a)
{
	const ncoftw_t mask = (1UL << (TABLELOG2 - 2)) - 1;
	const ncoftw_t quoter = 1UL << (TABLELOG2 - 2);
	const ncoftw_t index = a & mask;
	switch (a >> (TABLELOG2 - 2))	 // получить номер квадранта по индексу в таблице
	{
	case 0: return sintable4f_fs [index];
	case 1: return sintable4f_fs [quoter - index];
	case 2: return - sintable4f_fs [index];
	case 3: return - sintable4f_fs [quoter - index];
	}
	return 0;
}
#endif

static FLOAT_t getsinf(ncoftw_t angle)
{
	FLOAT_t v;
	const q31_t sinv = arm_sin_q31(FTW2_COS_Q31(angle));
	//v = FAST_Q31_2_FLOAT(sinv);	// todo: use arm_q31_to_float
	//arm_q31_to_float(& sinv, & v, 1);
	v = FAST_Q31_2_FLOAT(sinv);
	return v;
}

static FLOAT_t getcosf(ncoftw_t angle)
{
	FLOAT_t v;
	const q31_t cosv = arm_cos_q31(FTW2_COS_Q31(angle));
	//v = FAST_Q31_2_FLOAT(cosv);	// todo: use arm_q31_to_float
	//arm_q31_to_float(& cosv, & v, 1);
	v = FAST_Q31_2_FLOAT(cosv);
	return v;
}

static FLOAT32P_t getsincosf(ncoftw_t angle)
{
	FLOAT32P_t v;
	//q31_t sincosv [2];
#if 1
	const q31_t sinv = arm_sin_q31(FTW2_COS_Q31(angle));
	const q31_t cosv = arm_cos_q31(FTW2_COS_Q31(angle));
#else
	arm_sin_cos_q31(FTW2_SINCOS_Q31(angle), & sincosv [0], & sincosv [1]);
	// at index 0 all fine
	// at index 1 with sidetones
#endif
	//arm_q31_to_float(sincosv, v.ivqv, 2);
	v.IV = FAST_Q31_2_FLOAT(sinv);
	v.QV = FAST_Q31_2_FLOAT(cosv);
	return v;
}

//////////////////////////////////////////


static ncoftw_t anglestep_modulation = FTWAF001(10);	/* 0.1 s period */
static ncoftw_t angle_modulation;

static ncoftw_t anglestep_lout = FTWAF(700), anglestep_rout = FTWAF(500);
static ncoftw_t angle_lout, angle_rout;

static ncoftw_t anglestep_lout2 = FTWAF(5600), anglestep_rout2 = FTWAF(6300);
static ncoftw_t angle_lout2, angle_rout2;

// test IQ frequency
static ncoftw_t anglestep_monofreq = FTWAF(0);
static ncoftw_t angle_monofreq;

// test IQ frequency
static ncoftw_t anglestep_monofreq2 = FTWAF(5600);
static ncoftw_t angle_monofreq2;

// test IQ frequency
static FLOAT32P_t get_float_monofreq(void)
{
	const FLOAT32P_t v = getsincosf(angle_monofreq);
	angle_monofreq = FTWROUND(angle_monofreq + anglestep_monofreq);
	return v;
}

// test IQ frequency
static FLOAT32P_t get_float_monofreq2(void)
{
	const FLOAT32P_t v = getsincosf(angle_monofreq2);
	angle_monofreq2 = FTWROUND(angle_monofreq2 + anglestep_monofreq2);
	return v;
}

FLOAT_t get_rout(void)
{
    // Формирование значения для ROUT
	const FLOAT_t v = getcosf(angle_rout);
	angle_rout = FTWROUND(angle_rout + anglestep_rout);
	return v;
}

FLOAT_t get_lout(void)
{
	// Формирование значения для LOUT
	const FLOAT_t v = getcosf(angle_lout);
	angle_lout = FTWROUND(angle_lout + anglestep_lout);
	return v;
}

FLOAT_t get_modulation(void)
{
	// Формирование значения для LOUT
	const FLOAT_t v = getcosf(angle_modulation);
	angle_modulation = FTWROUND(angle_modulation + anglestep_modulation);
	return v;
}


// test IQ frequency
static ncoftw_t xanglestep_monofreq = FTWAF(12000);
static ncoftw_t xangle_monofreq;

// modem test LO quadratures
FLOAT32P_t xget_float_monofreq(void)
{
	const FLOAT32P_t v = getsincosf(xangle_monofreq);
	xangle_monofreq = FTWROUND(xangle_monofreq + xanglestep_monofreq);
	return v;
}

//////////////////////////////////////////
/// получение тона для самоконтроля телеграфа (или озвучки клавиш)
static ncoftw_t anglestep_sidetone;
static ncoftw_t angle_sidetone;

static FLOAT_t get_float_sidetone(void)
{
	const FLOAT_t v = getcosf(angle_sidetone);
	angle_sidetone = FTWROUND(angle_sidetone + anglestep_sidetone);
	return v;
}


//////////////////////////////////////////
/// получение тона для замещения передачи SSB телеграфом
///
static ncoftw_t anglestep_sidetonetxssb;
static ncoftw_t angle_sidetonetxssb;

static FLOAT_t get_float_sidetonetxssb(hftxpath_t * const txpath)
{
	const FLOAT_t v = getcosf(angle_sidetonetxssb);
	angle_sidetonetxssb = FTWROUND(angle_sidetonetxssb + anglestep_sidetonetxssb);
	return v;
}

//////////////////////////////////////////
/// получение тона для формирования ctcss
static ncoftw_t anglestep_subtone;
static ncoftw_t angle_subtone;

static FLOAT_t get_float_subtone(hftxpath_t * const txpath)
{
	const FLOAT_t v = getcosf(angle_subtone);
	angle_subtone = FTWROUND(angle_subtone + anglestep_subtone);
	return v;
}

//////////////////////////////////////////
static ncoftw_t anglestep_toneout = FTWAF(700);
static ncoftw_t angle_toneout;

static FLOAT_t get_singletonefloat(void)
{
	// Формирование значения для LOUT
	const FLOAT_t v = getcosf(angle_toneout);
	angle_toneout = FTWROUND(angle_toneout + anglestep_toneout);
	return v;
}

// двухтональный генератор для настройки
// параметры частот

// American (AT&T)
// dial tone 350 and 440 Hz
//static ncoftw_t anglestep_af1 = FTWAF(440);
//static ncoftw_t anglestep_af2 = FTWAF(350);

// Dual tone signal generator for SSB TX IMD3 tests - 1200 Hz spacing
// Document: Procedure Manual 2011 with page breaks.pdf, page 16
static ncoftw_t anglestep_af1 = FTWAF(700);
static ncoftw_t anglestep_af2 = FTWAF(1900);

static ncoftw_t angle_af1;
static ncoftw_t angle_af2;

// двухтональный генератор для настройки
static FLOAT_t get_dualtonefloat(void)
{
	// Формирование значения выборки
	const FLOAT_t v1 = getcosf(angle_af1);
	const FLOAT_t v2 = getcosf(angle_af2);
	angle_af1 = FTWROUND(angle_af1 + anglestep_af1);
	angle_af2 = FTWROUND(angle_af2 + anglestep_af2);
	return (v1 + v2) / 2;
}

// Dual tone signal generator for SSB TX IMD3 tests - 200 Hz spacing
static ncoftw_t anglestep_af1_02k = FTWAF(1500);
static ncoftw_t anglestep_af2_02k = FTWAF(1700);

static ncoftw_t angle_af1_02k;
static ncoftw_t angle_af2_02k;

// двухтональный генератор для настройки - разнос 200 Гц
static FLOAT_t get_dualtonefloat02k(void)
{
	// Формирование значения выборки
	const FLOAT_t v1 = getcosf(angle_af1_02k);
	const FLOAT_t v2 = getcosf(angle_af2_02k);
	angle_af1_02k = FTWROUND(angle_af1_02k + anglestep_af1_02k);
	angle_af2_02k = FTWROUND(angle_af2_02k + anglestep_af2_02k);
	return (v1 + v2) / 2;
}


// установить частоту, закрыть тракт на время прохождения сигнала через фильтр
static void nco_setlo6rx_ftw(hfrxpath_t * const path, ncoftw_t ftw, uint_fast8_t dspmode, unsigned rxfirdelay)
{
	// частота устанавливается сразу
	path->anglestep_aflorx = ftw;
}

// установить частоту, закрыть тракт на время прохождения сигнала через фильтр
static void nco_setlo6tx_ftw(hftxpath_t * const path, ncoftw_t ftw, uint_fast8_t dspmode, unsigned txfirdelay)
{
	// частота устанавливается сразу
	path->anglestep_aflotx = ftw;
}

// Получение квадратурных значений для данной частоты со смещением фазы
// Returned is a full scale value
static FLOAT32P_t get_float_aflotx_delta(hftxpath_t * const path, int32_t deltaftw)
{
	const ncoftw_t angle = path->angle_aflotx;
	const FLOAT32P_t v = getsincosf(angle);
	path->angle_aflotx = FTWROUND(angle + path->anglestep_aflotx + deltaftw);
	return v;
}

// Получение квадратурных значений для данной частоты
// Returned is a full scale value
static FLOAT32P_t get_float_aflorx(hfrxpath_t * const path)
{
	const ncoftw_t angle = path->angle_aflorx;
	const FLOAT32P_t v = getsincosf(angle);
	path->angle_aflorx = FTWROUND(angle + path->anglestep_aflorx);
	return v;
}

/////

// AI-generated code

/**
 * @brief  Generates a single-pass Bandpass FIR filter with an integrated variable-band parametric equalizer
 *         using a fixed number of taps, a pre-calculated window buffer, and precisely normalized
 *         to strict unity gain (0 dB inside the passband) based on a locked mid-band grid node.
 *
 * @param  h                 Pointer to target array for calculated coefficients (allocated size must be >= num_taps).
 * @param  preformed_window  Pointer to the pre-calculated window coefficients (size must be >= num_taps).
 * @param  num_taps          Fixed length of the FIR filter (Must be an ODD number for Type 1 Linear Phase).
 * @param  fs                The operational audio sampling frequency in Hz.
 * @param  f1                Start frequency of the fixed main passband in Hz.
 * @param  f2                End frequency of the fixed main passband in Hz.
 * @param  eq_bands          Pointer to the array containing configurations of equalizer bands.
 * @param  num_bands         Variable number of active parametric equalizer bands to process.
 * @return None
 */
static void calculate_bpf_with_variable_eq(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f1, const FLOAT_t f2, const eq_band_t *const eq_bands, const int num_bands) {
    const FLOAT_t alpha = (num_taps - 1) / 2;
    const FLOAT_t delta_omega = (2 * M_PI) / num_taps;
    const int half_taps = (num_taps + 1) / 2;

    /* Step 1: Synthesize un-windowed (raw) symmetric FIR coefficients using frequency sampling */
    for (int n = 0; n < half_taps; n++) {
        FLOAT_t sum = 0;
        const FLOAT_t n_minus_alpha = n - alpha;

        for (int k = 0; k < num_taps; k++) {
            FLOAT_t freq = k * fs / num_taps;

            /* Mirror spectrum points located above the Nyquist threshold */
            if (freq > fs / 2) {
                freq = fs - freq;
            }

            FLOAT_t h_target = 0;

            /* Check if the current frequency bin is inside the main Bandpass limits */
            if (freq >= f1 && freq <= f2) {
                /* Initialize base linear gain at 1 (equivalent to 0 dB flat response inside the BPF) */
                FLOAT_t total_gain_linear = 1;

                /* Aggregate the response curves of all variable individual equalizer bands */
                for (int b = 0; b < num_bands; b++) {
                    const FLOAT_t f_c = eq_bands[b].f_center;
                    const FLOAT_t f_w = eq_bands[b].bandwidth;

                    if (f_w > 0) {
                        /* Calculate standard bell-shape (Gaussian distribution) scaling metric */
                        const FLOAT_t distance = (freq - f_c) / (f_w / 2);
                        const FLOAT_t bell_shape = EXPF(-0.5 * distance * distance);

                        /* Convert the current band's gain value from logarithmic dB to linear scaling factor */
                        // db2ratio(gainDb) - 1
                        const FLOAT_t band_gain_linear = POWF(10, (FLOAT_t) eq_bands[b].gain_db / 20) - 1;

                        /* Superimpose the linear delta scaled by the curve shape into total response */
                        total_gain_linear += band_gain_linear * bell_shape;
                    }
                }

                /* Clip illegal negative values to guarantee stable filter constraints */
                if (total_gain_linear < 0) {
                    total_gain_linear = 0;
                }

                h_target = total_gain_linear;
            }

            /* Accumulate harmonic weight via IDFT containing pure linear phase orientation */
            if (h_target > 0) {
                sum += h_target * COSF(delta_omega * k * n_minus_alpha);
            }
        }

        /* Store raw coefficients symmetrically directly into the output buffer */
        h[n] = sum / num_taps;
        h[num_taps - 1 - n] = h[n];
    }

    /* Step 2: Apply the preformed window via optimized vector multiplication from CMSIS-DSP */
    ARM_MORPH(arm_mult)(h, preformed_window, h, num_taps);

    /* Step 3: Precise Unity-Gain Normalization at the physical mid-band grid node */
    const FLOAT_t f_mid = (f1 + f2) / 2;

    /* Lock onto the closest stable integer DFT bin index near the center of the passband */
    const int k_mid = (int)(f_mid * num_taps / fs + 0.5);
    const FLOAT_t omega_grid_mid = delta_omega * k_mid;

    FLOAT_t real_part = 0;

    /* Evaluate the absolute system transmission factor precisely at this stable grid node */
    for (int n = 0; n < num_taps; n++) {
        real_part += h[n] * COSF(omega_grid_mid * (n - alpha));
    }

    const FLOAT_t actual_passband_gain = FABSF(real_part);

    /* Enforce strict unity reference target (1.0 equals 0 dB standard transmission) */
    const FLOAT_t reference_unity_gain = 1;

    /* Compensate gain losses only if a valid active spectrum area is captured */
    if (actual_passband_gain > 0) {
        const FLOAT_t scale_factor = reference_unity_gain / actual_passband_gain;

        /* Re-scale the entire FIR impulse map using optimized hardware vectors */
        ARM_MORPH(arm_scale)(h, scale_factor, h, num_taps);
    }
}

/**
 * @brief  Generates a single-pass Bandpass FIR filter with a linear magnitude slope and linear phase,
 *         perfectly normalized to strict unity gain (0 dB inside the core passband) relative to
 *         the baseline channel level, avoiding any gain shifts during dynamic slope adjustments.
 *
 * @param  h                 Pointer to target array for calculated coefficients (allocated size must be >= num_taps).
 * @param  preformed_window  Pointer to the pre-calculated window coefficients (size must be >= num_taps).
 * @param  num_taps          Fixed length of the FIR filter (Must be an ODD number for Type 1 Linear Phase).
 * @param  fs                The operational audio sampling frequency in Hz.
 * @param  f1                Start frequency of the passband in Hz.
 * @param  f2                End frequency of the passband in Hz.
 * @param  a1                Target linear amplitude at f1 frequency point.
 * @param  a2                Target linear amplitude at f2 frequency point.
 * @return None
 */
static void calculate_sloped_bpf(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f1, const FLOAT_t f2, const FLOAT_t a1, const FLOAT_t a2) {
    const FLOAT_t alpha = (num_taps - 1) / 2;
    const FLOAT_t delta_omega = (2 * M_PI) / num_taps;
    const int half_taps = (num_taps + 1) / 2;

    /* Step 1: Synthesize un-windowed (raw) symmetric FIR coefficients using frequency sampling */
    for (int n = 0; n < half_taps; n++) {
        FLOAT_t sum = 0;
        const FLOAT_t n_minus_alpha = n - alpha;

        for (int k = 0; k < num_taps; k++) {
            FLOAT_t freq = k * fs / num_taps;

            /* Mirror spectrum points located above the Nyquist threshold */
            if (freq > fs / 2) {
                freq = fs - freq;
            }

            /* Define target amplitude using piecewise-linear function (slope in passband) */
            FLOAT_t h_target = 0;
            if (freq >= f1 && freq <= f2) {
                h_target = a1 + (a2 - a1) * (freq - f1) / (f2 - f1);
            }

            /* Accumulate harmonic weight via IDFT containing pure linear phase orientation */
            if (h_target > 0) {
                sum += h_target * COSF(delta_omega * k * n_minus_alpha);
            }
        }

        /* Store raw coefficients symmetrically directly into the output buffer */
        h[n] = sum / num_taps;
        h[num_taps - 1 - n] = h[n];
    }

    /* Step 2: Apply the preformed window via optimized vector multiplication from CMSIS-DSP */
    ARM_MORPH(arm_mult)(h, preformed_window, h, num_taps);

    /* Step 3: Precise Unity-Gain Normalization at the physical mid-band grid node */
    const FLOAT_t f_mid = (f1 + f2) / 2;

    /* Lock onto the closest stable integer DFT bin index near the center of the passband */
    const int k_mid = (int)(f_mid * num_taps / fs + 0.5);
    const FLOAT_t omega_grid_mid = delta_omega * k_mid;

    FLOAT_t real_part = 0;

    /* Evaluate the absolute system transmission factor precisely at this stable grid node */
    for (int n = 0; n < num_taps; n++) {
        real_part += h[n] * COSF(omega_grid_mid * (n - alpha));
    }

    const FLOAT_t actual_passband_gain = FABSF(real_part);

    /* Enforce strict unity reference target (1.0 equals 0 dB standard transmission) */
    const FLOAT_t reference_unity_gain = 1;

    /* Compensate gain losses only if a valid active spectrum area is captured */
    if (actual_passband_gain > 0) {
        const FLOAT_t scale_factor = reference_unity_gain / actual_passband_gain;

        /* Re-scale the entire FIR impulse map using optimized hardware vectors */
        ARM_MORPH(arm_scale)(h, scale_factor, h, num_taps);
    }
}

/**
 * @brief  Generates a single-pass bandpass FIR filter with adjustable transition width (slope steepness)
 *         for the left and right skirts independently, using a fixed number of taps and a pre-calculated window buffer.
 *         Operates without any output normalization block.
 *
 * @param  h               Pointer to target array for calculated coefficients (allocated size must be >= num_taps).
 * @param  preformed_window  Pointer to the pre-calculated window coefficients (size must be >= num_taps).
 * @param  num_taps        Fixed length of the FIR filter (Must be an ODD number for Type 1 Linear Phase).
 * @param  fs              The operational audio sampling frequency in Hz.
 * @param  f1              Start frequency of the ideal passband in Hz.
 * @param  f2              End frequency of the ideal passband in Hz.
 * @param  w1_trans        Width of the left transition band in Hz (Smaller value = Steeper left slope).
 * @param  w2_trans        Width of the right transition band in Hz (Smaller value = Steeper right slope).
 * @return None
 */
static void calculate_variable_slope_bpf(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f1, const FLOAT_t f2, const FLOAT_t w1_trans, const FLOAT_t w2_trans) {
    const FLOAT_t alpha = (num_taps - 1) / 2;
    const FLOAT_t delta_omega = (2 * M_PI) / num_taps;
    const int half_taps = (num_taps + 1) / 2;

    /* Absolute frequency boundaries for the transition bands */
    const FLOAT_t stop1 = f1 - w1_trans;
    const FLOAT_t stop2 = f2 + w2_trans;

    /* Step 1: Synthesize un-windowed (raw) symmetric FIR coefficients using frequency sampling */
    for (int n = 0; n < half_taps; n++) {
        FLOAT_t sum = 0;
        const FLOAT_t n_minus_alpha = n - alpha;

        for (int k = 0; k < num_taps; k++) {
            FLOAT_t freq = k * fs / num_taps;

            /* Mirror spectrum points located above the Nyquist threshold */
            if (freq > fs / 2) {
                freq = fs - freq;
            }

            /* Synthesize magnitude response with custom sloped transition edges */
            FLOAT_t h_target = 0;

            if (freq >= f1 && freq <= f2) {
                /* Pure passband area */
                h_target = 1;
            }
            else if (freq >= stop1 && freq < f1 && w1_trans > 0) {
                /* Left transition band (Linear interpolation to control slope steepness) */
                h_target = (freq - stop1) / w1_trans;
            }
            else if (freq > f2 && freq <= stop2 && w2_trans > 0) {
                /* Right transition band (Linear interpolation to control slope steepness) */
                h_target = (stop2 - freq) / w2_trans;
            }

            /* Accumulate harmonic weight via IDFT containing pure linear phase orientation */
            if (h_target > 0) {
                sum += h_target * COSF(delta_omega * k * n_minus_alpha);
            }
        }

        /* Store raw coefficients symmetrically directly into the output buffer */
        h[n] = sum / num_taps;
        h[num_taps - 1 - n] = h[n];
    }

    /* Step 2: Apply the preformed window via optimized vector multiplication from CMSIS-DSP */
    ARM_MORPH(arm_mult)(h, preformed_window, h, num_taps);
}

/**
 * @brief  Generates a single-pass Low-Pass FIR filter with adjustable transition width (slope steepness)
 *         using a pre-calculated window buffer, fully normalized to unity gain (0 dB at DC) via FABSF,
 *         and protected against clipping using a secondary peak limit check.
 *
 * @param  h                 Pointer to target array for calculated coefficients (allocated size must be >= num_taps).
 * @param  preformed_window  Pointer to the pre-calculated window coefficients (size must be >= num_taps).
 * @param  num_taps          Fixed length of the FIR filter (Must be an ODD number for Type 1 Linear Phase).
 * @param  fs                The operational audio sampling frequency in Hz.
 * @param  f_cutoff          Cutoff frequency of the ideal passband in Hz.
 * @param  w_trans           Width of the transition band in Hz (Smaller value = Steeper filter slope).
 * @return None
 */
static void calculate_variable_slope_lpf(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f_cutoff, const FLOAT_t w_trans) {
    const FLOAT_t alpha = (num_taps - 1) / 2;
    const FLOAT_t delta_omega = (2 * M_PI) / num_taps;
    const int half_taps = (num_taps + 1) / 2;

    /* Absolute frequency boundary for the stopband */
    const FLOAT_t f_stop = f_cutoff + w_trans;

    /* Step 1: Synthesize un-windowed (raw) symmetric FIR coefficients using frequency sampling */
    for (int n = 0; n < half_taps; n++) {
        FLOAT_t sum = 0;
        const FLOAT_t n_minus_alpha = n - alpha;

        for (int k = 0; k < num_taps; k++) {
            FLOAT_t freq = k * fs / num_taps;

            /* Mirror spectrum points located above the Nyquist threshold */
            if (freq > fs / 2) {
                freq = fs - freq;
            }

            /* Synthesize magnitude response with custom sloped transition edge */
            FLOAT_t h_target = 0;

            if (freq <= f_cutoff) {
                /* Pure passband area */
                h_target = 1;
            }
            else if (freq > f_cutoff && freq <= f_stop && w_trans > 0) {
                /* Transition band (Linear interpolation to control slope steepness) */
                h_target = (f_stop - freq) / w_trans;
            }

            /* Accumulate harmonic weight via IDFT containing pure linear phase orientation */
            if (h_target > 0) {
                sum += h_target * COSF(delta_omega * k * n_minus_alpha);
            }
        }

        /* Store raw coefficients symmetrically directly into the output buffer */
        h[n] = sum / num_taps;
        h[num_taps - 1 - n] = h[n];
    }

    /* Step 2: Apply the preformed window via optimized vector multiplication from CMSIS-DSP */
    ARM_MORPH(arm_mult)(h, preformed_window, h, num_taps);

    /* Step 3: Normalize the final coefficients to ensure unity gain (0 dB at DC) */
    FLOAT_t dc_gain_sum = 0;

    /* Use arm_accumulate from CMSIS-DSP as a universal function to compute vector elements sum */
    ARM_MORPH(arm_accumulate)(h, num_taps, &dc_gain_sum);

    /* Apply absolute value macro FABSF to safeguard against phase inversion */
    dc_gain_sum = FABSF(dc_gain_sum);

    /* Prevent division by zero if the filter is completely muted */
    if (dc_gain_sum > 0) {
        /* Scale all coefficients by 1 / dc_gain_sum using optimized CMSIS-DSP vector scaling */
        const FLOAT_t scale_factor = 1 / dc_gain_sum;
        ARM_MORPH(arm_scale)(h, scale_factor, h, num_taps);
    }

    /* Step 4: Secondary peak normalization protection check to prevent any output saturation */
    FLOAT_t max_val = 0;
    uint32_t max_idx = 0;

    ARM_MORPH(arm_max)(h, num_taps, &max_val, &max_idx);

    if (max_val > 1) {
        const FLOAT_t anti_clip_scale = 1 / max_val;
        ARM_MORPH(arm_scale)(h, anti_clip_scale, h, num_taps);
    }
}

/**
 * @brief Computes LPF coefficients for DDC path with droop compensation for CIC decimators.
 *
 * @param h                 Output buffer for calculated FIR impulse response (size: num_taps).
 * @param preformed_window  Pre-calculated smoothing window array (size: num_taps).
 * @param num_taps          Number of FIR taps (filter length).
 * @param fs                Output sampling rate passed dynamically (e.g., 48000).
 * @param f_cutoff          LPF cutoff frequency (e.g., up to 12000).
 * @param w_trans           Filter transition bandwidth.
 */
void calculate_variable_slope_ddc_lpf(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f_cutoff, const FLOAT_t w_trans) {

    ASSERT(num_taps < 1024);
    const uint32_t fft_size = (num_taps <= 512) ? 1024 : 2048;

    ARM_MORPH(arm_cfft_instance) ready_cfft;
    ARM_MORPH(arm_cfft_init)(&ready_cfft, fft_size);

    // Complex spectrum buffer (interleaved Real/Imag)
    FLOAT_t fft_buffer[2048 * 2];

    const FLOAT_t freq_step = fs / (FLOAT_t)fft_size;
    const FLOAT_t f_stop = f_cutoff + w_trans;

    const FLOAT_t M1 = (FLOAT_t)DDC_CIC1_DECIMATION;
    const FLOAT_t D1 = (FLOAT_t)DDC_CIC1_DELAY;
    const FLOAT_t N1 = (FLOAT_t)DDC_CIC1_STAGES;

#ifdef DDC_CIC2_DECIMATION
    const FLOAT_t M2 = (FLOAT_t)DDC_CIC2_DECIMATION;
    const FLOAT_t D2 = (FLOAT_t)DDC_CIC2_DELAY;
    const FLOAT_t N2 = (FLOAT_t)DDC_CIC2_STAGES;
#endif

    // Step 1: Synthesize target frequency response with inverse CIC compensation
    for (uint32_t i = 0; i < fft_size; i++)
    {
        FLOAT_t f = i * freq_step;

        if (f > fs / 2) {
            f = fs - f;
        }

        if (f <= f_stop)
        {
            FLOAT_t amplitude = 0;

            if (f <= f_cutoff) {
                amplitude = 1;
            } else {
                amplitude = 1 - ((f - f_cutoff) / w_trans);
            }

            // 1st CIC stage response
            FLOAT_t arc1 = M_PI * f * D1 / fs;
            FLOAT_t arc1_in = M_PI * f * M1 * D1 / fs;
            FLOAT_t h_cic1 = 1;

            if (arc1 > 1e-7) {
                FLOAT_t sin_out = SINF(arc1);
                FLOAT_t sin_in  = SINF(arc1_in / M1);
                if (FABSF(sin_in) > 1e-7) {
                    h_cic1 = POWF(sin_out / (M1 * sin_in), N1);
                }
            }

            FLOAT_t h_total_dec = h_cic1;

#ifdef DDC_CIC2_DECIMATION
            // Conditional compile for the 2nd CIC stage response
            FLOAT_t arc2 = M_PI * f * D2 / fs;
            FLOAT_t arc2_in = M_PI * f * M2 * D2 / fs;
            FLOAT_t h_cic2 = 1;

            if (arc2 > 1e-7) {
                FLOAT_t sin_out = SINF(arc2);
                FLOAT_t sin_in  = SINF(arc2_in / M2);
                if (FABSF(sin_in) > 1e-7) {
                    h_cic2 = POWF(sin_out / (M2 * sin_in), N2);
                }
            }
            h_total_dec *= h_cic2;
#endif

            // Avoid division by zero/noise amplification at the filter edges
            if (h_total_dec < 0.01) {
                h_total_dec = 0.01;
            }

            fft_buffer[2 * i]     = amplitude / h_total_dec;
            fft_buffer[2 * i + 1] = 0;
        }
        else
        {
            fft_buffer[2 * i]     = 0;
            fft_buffer[2 * i + 1] = 0;
        }
    }

    // Step 2: Compute IFFT via ARM_MORPH macro wrapper
    ARM_MORPH(arm_cfft)(&ready_cfft, (FLOAT_t *)fft_buffer, 1, 1);

    // Step 3: Shift time origin to center the impulse response and apply window
    const uint32_t half_taps = num_taps / 2;
    FLOAT_t window_sum = 0;

    for (int n = 0; n < num_taps; n++)
    {
        int32_t idx = n - (int32_t)half_taps;
        if (idx < 0) {
            idx += fft_size;
        }

        FLOAT_t raw_tap = fft_buffer[2 * idx];
        h[n] = raw_tap * preformed_window[n];
        window_sum += h[n];
    }

    // Step 4: Normalize coefficients for unity gain at DC (0 Hz)
    if (FABSF(window_sum) > 1e-5)
    {
        const FLOAT_t norm_factor = 1 / window_sum;
        for (int n = 0; n < num_taps; n++) {
            h[n] *= norm_factor;
        }
    }
}

/**
 * @brief Computes LPF coefficients for DUC path with brick-wall response and single-stage CIC pre-compensation.
 *
 * @param h                 Output buffer for calculated FIR impulse response (size: num_taps).
 * @param preformed_window  Pre-calculated smoothing window array (size: num_taps).
 * @param num_taps          Number of FIR taps (filter length).
 * @param fs                Input sampling rate before interpolation passed dynamically (e.g., 48000).
 * @param f_cutoff          LPF cutoff frequency (e.g., 12000 for wideband signals).
 */
void calculate_duc_lpf(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f_cutoff) {

    ASSERT(num_taps < 1024);
    const uint32_t fft_size = (num_taps <= 512) ? 1024 : 2048;

    ARM_MORPH(arm_cfft_instance) ready_cfft;
    ARM_MORPH(arm_cfft_init)(&ready_cfft, fft_size);

    // Complex spectrum buffer of fixed size for IFFT processing
    FLOAT_t fft_buffer[2048 * 2];

    const FLOAT_t freq_step = fs / (FLOAT_t)fft_size;

    const FLOAT_t L = (FLOAT_t)DUC_CIC_INTERP;
    const FLOAT_t D = (FLOAT_t)DUC_CIC_DELAY;
    const FLOAT_t N = (FLOAT_t)DUC_CIC_STAGES;

    // Step 1: Synthesize target frequency response (brick-wall mask with pre-emphasis)
    for (uint32_t i = 0; i < fft_size; i++)
    {
        FLOAT_t f = i * freq_step;

        if (f > fs / 2) {
            f = fs - f;
        }

        // Strict rectangular filtering up to f_cutoff (~12 kHz)
        if (f <= f_cutoff)
        {
            // Calculate frequency response of the single stage CIC interpolator (x2560)
            FLOAT_t arc = M_PI * f * D / fs;
            FLOAT_t arc_in = M_PI * f * L * D / fs;
            FLOAT_t h_cic = 1;

            if (arc > 1e-7) {
                FLOAT_t sin_out = SINF(arc);
                FLOAT_t sin_in  = SINF(arc_in / L);
                if (FABSF(sin_in) > 1e-7) {
                    h_cic = POWF(sin_out / (L * sin_in), N);
                }
            }

            if (h_cic < 0.01) {
                h_cic = 0.01;
            }

            // Apply inverse CIC droop compensation directly inside the LPF passband
            fft_buffer[2 * i]     = 1 / h_cic;
            fft_buffer[2 * i + 1] = 0;
        }
        else
        {
            fft_buffer[2 * i]     = 0;
            fft_buffer[2 * i + 1] = 0;
        }
    }

    // Step 2: Compute IFFT via ARM_MORPH macro wrapper
    ARM_MORPH(arm_cfft)(&ready_cfft, (FLOAT_t *)fft_buffer, 1, 1);

    // Step 3: Shift time origin to center the impulse response and apply window
    const uint32_t half_taps = num_taps / 2;
    FLOAT_t window_sum = 0;

    for (int n = 0; n < num_taps; n++)
    {
        int32_t idx = n - (int32_t)half_taps;
        if (idx < 0) {
            idx += fft_size;
        }

        FLOAT_t raw_tap = fft_buffer[2 * idx];
        h[n] = raw_tap * preformed_window[n];
        window_sum += h[n];
    }

    // Step 4: Normalize coefficients for unity gain at DC (0 Hz)
    if (FABSF(window_sum) > 1e-5)
    {
        const FLOAT_t norm_factor = 1 / window_sum;
        for (int n = 0; n < num_taps; n++) {
            h[n] *= norm_factor;
        }
    }
}

/**
 * @brief  Generates a single-pass Bandpass FIR filter with a fixed brick-wall main passband
 *         and an integrated dynamically adjustable brick-wall Notch filter.
 *         Windowed and optimized via CMSIS-DSP.
 *
 * @param  h               Pointer to target array for calculated coefficients (allocated size must be >= num_taps).
 * @param  preformed_window  Pointer to the pre-calculated window coefficients (size must be >= num_taps).
 * @param  num_taps        Fixed length of the FIR filter (Must be an ODD number for Type 1 Linear Phase).
 * @param  fs              The operational audio sampling frequency in Hz.
 * @param  f1              Start frequency of the fixed main passband in Hz.
 * @param  f2              End frequency of the fixed main passband in Hz.
 * @param  f_notch         Center frequency of the integrated notch filter in Hz.
 * @param  w_notch         Width of the adjustable brick-wall notch suppression band in Hz.
 * @return None
 */
static void calculate_fixed_bpf_with_adjustable_notch(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps, const FLOAT_t fs, const FLOAT_t f1, const FLOAT_t f2, const FLOAT_t f_notch, const FLOAT_t w_notch) {
    const FLOAT_t alpha = (num_taps - 1) / 2;
    const FLOAT_t delta_omega = (2 * M_PI) / num_taps;
    const int half_taps = (num_taps + 1) / 2;

    /* Absolute frequency boundaries for the integrated Notch suppression */
    const FLOAT_t notch_start = f_notch - w_notch / 2;
    const FLOAT_t notch_end = f_notch + w_notch / 2;

    /* Step 1: Synthesize un-windowed (raw) symmetric FIR coefficients using frequency sampling */
    for (int n = 0; n < half_taps; n++) {
        FLOAT_t sum = 0;
        const FLOAT_t n_minus_alpha = n - alpha;

        for (int k = 0; k < num_taps; k++) {
            FLOAT_t freq = k * fs / num_taps;

            /* Mirror spectrum points located above the Nyquist threshold */
            if (freq > fs / 2) {
                freq = fs - freq;
            }

            /* Check if the frequency falls within the main passband but outside the notch gap */
            FLOAT_t h_target = 0;
            if (freq >= f1 && freq <= f2) {
                if (freq < notch_start || freq > notch_end) {
                    h_target = 1;
                }
            }

            /* Accumulate harmonic weight via IDFT containing pure linear phase orientation */
            if (h_target > 0) {
                sum += h_target * COSF(delta_omega * k * n_minus_alpha);
            }
        }

        /* Store raw coefficients symmetrically directly into the output buffer */
        h[n] = sum / num_taps;
        h[num_taps - 1 - n] = h[n];
    }

    /* Step 2: Apply the preformed window via optimized vector multiplication from CMSIS-DSP */
    ARM_MORPH(arm_mult)(h, preformed_window, h, num_taps);
}

/**
 * @brief  Generates a linear-phase passthrough (all-pass flat) FIR filter using a pre-calculated window.
 *         Maintains identical group delay to active filter modes to avoid phase discontinuities.
 *
 * @param  h                 Pointer to target array for calculated coefficients (allocated size must be >= num_taps).
 * @param  preformed_window  Pointer to the pre-calculated window coefficients (size must be >= num_taps).
 * @param  num_taps          Fixed length of the FIR filter (Must be an ODD number for Type 1 Linear Phase).
 * @return None
 */
static void calculate_passthrough_fir(FLOAT_t *const h, const FLOAT_t *const preformed_window, const int num_taps) {
    const int half_taps = (num_taps + 1) / 2;
    const int center_tap = num_taps / 2;

    /* Step 1: Synthesize a pure Kronecker delta impulse at the exact spatial center of the FIR array */
    for (int n = 0; n < half_taps; n++) {
        if (n == center_tap) {
            h[n] = 1;
        } else {
            h[n] = 0;
        }

        /* Enforce symmetry layout architecture across the mirrored indices */
        h[num_taps - 1 - n] = h[n];
    }

    /* Step 2: Apply the preformed window via optimized vector multiplication from CMSIS-DSP */
    ARM_MORPH(arm_mult)(h, preformed_window, h, num_taps);
}


/* расчёт паарметров - частота для функций постоения фильтров */
#define GETNORMFREQ(freq)	((freq) * 2 / (FLOAT_t) ARMSAIRATE)
#define GETNORMFREQAUDIO(freq)	((freq) * 2 / (FLOAT_t) ARMI2SRATE)
#define GETNORMFREQAUDIOL(freq)	((freq) * 2 / (double) ARMI2SRATE)

static FLOAT_t fir_design_normfreq(int freq)
{
	return GETNORMFREQAUDIO(freq);
}

// Расчёт фильтра нижних частот
// Расчёт фильтра без наложения оконной функции
static void fir_design_lowpass(FLOAT_t *dCoeff, int iCoefNum, int iCoefNumLimited, FLOAT_t m_fCutHigh)
{
	const int iHalfLen = (iCoefNum - 1) / 2;
	const int iHalfLenLimited = (iCoefNumLimited - 1) / 2;
	//float dCoeff [iHalfLen + 1];	/* Use GCC extension */
	int iCnt;

	/*------------------*/
	/*  Lowpass filter  */
	/*------------------*/

	dCoeff [iHalfLen] = m_fCutHigh;
	for (iCnt = 1; iCnt <= iHalfLenLimited; iCnt ++)
	{
		const FLOAT_t a = (FLOAT_t) M_PI * iCnt;
		const FLOAT_t k = SINF(m_fCutHigh * a) / a;
		dCoeff [iHalfLen - iCnt] = k;
		dCoeff [iHalfLen + iCnt] = k;
	}
}

// Без наложения оконной функции
static void fir_design_bandpass(FLOAT_t * dCoeff, int iCoefNum,FLOAT_t fCutLow, FLOAT_t fCutHigh)
{
	const int iHalfLen = (iCoefNum - 1) / 2;
	int iCnt;

	dCoeff [iHalfLen] = fCutHigh - fCutLow;
	for (iCnt = 1; iCnt <= iHalfLen; iCnt ++)
	{
		const FLOAT_t a = (FLOAT_t) M_PI_2 * iCnt;	// M_PI_2 - constant pi/2
		const FLOAT_t k = SINF((fCutHigh - fCutLow) * a) *
										 COSF((fCutHigh + fCutLow) * a) / a;
		dCoeff [iHalfLen - iCnt] = k;
		dCoeff [iHalfLen + iCnt] = k;
	}
}

//////////////////////////////////////////

#if ! WITHDSPEXTDDC

static RAMDTCM const ncoftw_t anglestep_iflo = (1U << (NCOFTWBITS - 2));	// установить частоту в 1/4 sample rate
static RAMDTCM ncoftw_t angle_iflo = 0;


// Получение квадратурных значений для данной частоты
static FLOAT32P_t get_float4_iflo(void)
{
	static const FLOAT_t sintable4f [4] = { + 0, + 1, + 0, - 1 };
	FLOAT32P_t v;
	v.IV = (sintable4f [(angle_iflo) >> 30]);
	v.QV = (sintable4f [(angle_iflo + 0x40000000uL) >> 30]);
	angle_iflo = FTWROUND(angle_iflo + anglestep_iflo);
	return v;
}

#endif /* ! WITHDSPEXTDDC */

//////////////////////////////////////////

//////////////////////////////////////////

#if 1

// функции для замены стандартной библиотеки

#define FP_OPER 1		/* FPU op code error			*/
#define FP_ZDIV 2		/* FPU divide by zero			*/
#define FP_FTOI 3		/* FPU float to integer conv error	*/
#define FP_OFLO 4		/* FPU overflow				*/
#define FP_UFLO 5		/* FPU underflow			*/
#define FP_UDEF 6		/* FPU undefined variable (-0)		*/
#define FP_BIGI 7		/* Atof input too large			*/
#define FP_BADC 8		/* Bad character in atof input string	*/
#define FP_NESQ 9		/* Square root of negative number	*/
#define FP_LEXP	10		/* Exp argument too large		*/
#define FP_SEXP 11		/* Exp argument too small		*/
#define FP_NLOG 12		/* Log argument zero or negative	*/
#define FP_TANE 13		/* Argument of tan too large		*/
#define FP_TRIG 14		/* Argument of sin/cos too large	*/
#define FP_ATAN 15		/* Atan2 arguments both zero		*/
#define FP_COTE 16		/* Argument of cotan too small		*/
#define FP_ARSC 17		/* Bad argument for asin/acos		*/
#define FP_SINH 18		/* Argument of sinh too large		*/
#define FP_COSH 19		/* Argument of cosh too large		*/
#define FP_POWN 20		/* Negative argument in pow		*/
#define FP_POWO 21		/* Result of pow overflows		*/
#define FP_POWU 22		/* Result of pow underflows		*/

#define LOG_HUGE ((FLOAT_t) 0.880296919311130543E+02)	/* log of HUGE		*/
#define LOG_TINY ((FLOAT_t) -0.887228391116729997E+02)	/* log of TINY		*/

#define LOGBE2 ((FLOAT_t) 0.69314718055994530942)	/* log of 2 to base e		*/
#define LOGB2E ((FLOAT_t) 1.44269504088896341)	/* log of e to base 2		*/

#define HUGE ((FLOAT_t) 0.170141183460469230E+39)   /* largest no = 2**+127     */


static void CMEMSGF(int erno, FLOAT_t * datap)
{
	* datap = 0;
}


// tnx UA3REO
FLOAT_t local_log10(FLOAT_t x)
{
	FLOAT_t Y, F;
	int e;

	F = FREXPF(FABSF(x), & e);
	Y = (FLOAT_t) 1.23149591368684;
	Y *= F;
	Y += (FLOAT_t) -4.11852516267426;
	Y *= F;
	Y += (FLOAT_t) 6.02197014179219;
	Y *= F;
	Y += (FLOAT_t) -3.13396450166353;
	Y += e;
	return (Y * (FLOAT_t) 0.3010299956639812);
}
#if 0

FLOAT_t local_log(FLOAT_t x)
{
	static const FLOAT_t C1 = ((FLOAT_t) 0.693359375);		/* C1 + C2 should represent log 2 to	*/
	static const FLOAT_t C2 = ((FLOAT_t) -2.12194440054690583e-4);	/* more than machine precision	*/

	static const FLOAT_t a0 = -0.641249434237455811e+2;
	static const FLOAT_t a1 =  0.163839435630215342e+2;
	static const FLOAT_t a2 = -0.789561128874912573e+0;
	static const FLOAT_t b0 = -0.769499321084948798e+3;
	static const FLOAT_t b1 =  0.312032220919245328e+3;
	static const FLOAT_t b2 = -0.356679777390346462e+2;

    FLOAT_t a, b, f, r, w, z;
    int n;

    if (x <= (FLOAT_t)0.0) 
	{
		CMEMSGF(FP_NLOG, &x);
		if (x == (FLOAT_t)0.0)
			return(-HUGE);
		else
			x = -x;
	}

    f = FREXPF(x, &n);
    if (f > M_SQRT1_2) 
	{
		a = (f - (FLOAT_t)0.5) - (FLOAT_t)0.5;
		b = f * (FLOAT_t)0.5 + (FLOAT_t)0.5;
    }
    else 
	{
		n--;
		a = f - (FLOAT_t)0.5;
		b = a * (FLOAT_t)0.5 + (FLOAT_t)0.5;
    }
    z = a / b;
    w = z * z;
    a = (a2 * w + a1) * w + a0;
    b = ((w + b2) * w + b1) * w + b0;
    r = z + z * w * a / b;
    z = n;
    return ((z * C2 + r) + z * C1);
}
#endif

// from ftp://ftp.update.uu.se/pub/pdp11/rt/cmath/pow.c
#if 0
#define MAXEXP 2031		/* (MAX_EXP * 16) - 1			*/
#define MINEXP (-2047)		/* (MIN_EXP * 16) - 1			*/

FLOAT_t local_pow(FLOAT_t x, FLOAT_t y)
{

	static const FLOAT_t a1[] = {
		1.0,
		0.95760328069857365,
		0.91700404320467123,
		0.87812608018664974,
		0.84089641525371454,
		0.80524516597462716,
		0.77110541270397041,
		0.73841307296974966,
		0.70710678118654752,
		0.67712777346844637,
		0.64841977732550483,
		0.62092890603674203,
		0.59460355750136054,
		0.56939431737834583,
		0.54525386633262883,
		0.52213689121370692,
		0.50000000000000000
	};
	static const FLOAT_t a2[] = {
		 0.24114209503420288E-17,
		 0.92291566937243079E-18,
		-0.15241915231122319E-17,
		-0.35421849765286817E-17,
		-0.31286215245415074E-17,
		-0.44654376565694490E-17,
		 0.29306999570789681E-17,
		 0.11260851040933474E-17
	};

	static const FLOAT_t p1 = 0.833333333333332114e-1;
	static const FLOAT_t p2 = 0.125000000005037992e-1;
	static const FLOAT_t p3 = 0.223214212859242590e-2;
	static const FLOAT_t p4 = 0.434457756721631196e-3;
	static const FLOAT_t q1 = 0.693147180559945296e0;
	static const FLOAT_t q2 = 0.240226506959095371e0;
	static const FLOAT_t q3 = 0.555041086640855953e-1;
	static const FLOAT_t q4 = 0.961812905951724170e-2;
	static const FLOAT_t q5 = 0.133335413135857847e-2;
	static const FLOAT_t q6 = 0.154002904409897646e-3;
	static const FLOAT_t q7 = 0.149288526805956082e-4;
	static const FLOAT_t k = 0.442695040888963407;

    FLOAT_t g, r, u1, u2, v, w, w1, w2, y1, y2, z;
    int iw1, m, p;

    if (y == 0)
		return 1;
    if (x <= 0) 
	{
		if (x == 0) 
		{
			if (y > 0)
				return(x);
			CMEMSGF(FP_POWO, &y);
			return(HUGE);
		}
		else 
		{
			CMEMSGF(FP_POWN, &x);
			x = -x;
		}
    }
    g = FREXPF(x, &m);
    p = 0;
    if (g <= a1[8])
	p = 8;
    if (g <= a1[p + 4])
	p += 4;
    if (g <= a1[p + 2])
	p += 2;
    p++;
    z = ((g - a1[p]) - a2[p / 2]) / (g + a1[p]);
    z += z;
    v = z * z;
    r = (((p4 * v + p3) * v + p2) * v + p1) * v * z;
    r += k * r;
    u2 = (r + z * k) + z;
    u1 = (FLOAT_t)0.0625 * (FLOAT_t)(16 * m - p);
    y1 = (FLOAT_t)0.0625 * (FLOAT_t)((int)(16 * y));
    y2 = y - y1;
    w = u2 * y + u1 * y2;
    w1 = (FLOAT_t)0.0625 * (FLOAT_t)((int)(16 * w));
    w2 = w - w1;
    w = w1 + u1 * y1;
    w1 = (FLOAT_t)0.0625 * (FLOAT_t)((int)(16 * w));
    w2 += (w - w1);
    w = (FLOAT_t)0.0625 * (FLOAT_t)((int)(16 * w2));
    iw1 = 16 * (w1 + w);
    w2 -= w;
    while (w2 > 0) 
	{
		iw1++;
		w2 -= (FLOAT_t) 0.0625;
    }
    if (iw1 > MAXEXP) 
	{
		CMEMSGF(FP_POWO, &y);
		return(HUGE);
    }
    if (iw1 < MINEXP) 
	{
		CMEMSGF(FP_POWU, &y);
		return(0);
    }
    m = iw1 / 16;
    if (iw1 >= 0)
	m++;	
    p = 16 * m - iw1;
    z = ((((((q7*w2 + q6)*w2 + q5)*w2 + q4)*w2 + q3)*w2 + q2)*w2 + q1)*w2;
    z = a1[p] + a1[p] * z;
    return LDEXPF(z, m);

}
#endif

// from: ftp://ftp.update.uu.se/pub/pdp11/rt/cmath/exp.c


FLOAT_t local_exp(FLOAT_t x)
{
	static const FLOAT_t EPS2 = ((FLOAT_t) 6.93889401e-18);	/* exp(eps) = 1.0 to m/c precision	*/
	static const FLOAT_t C1 = ((FLOAT_t) 0.693359375);		/* C1 + C2 should represent log 2 to	*/

	static const FLOAT_t C2 = ((FLOAT_t) -2.12194440054690583e-4);	/* more than machine precision	*/
	static const FLOAT_t p0 = 0.249999999999999993e0;
	static const FLOAT_t p1 = 0.694360001511792852e-2;
	static const FLOAT_t p2 = 0.165203300268279130e-4;
	static const FLOAT_t q0 = 0.5;
	static const FLOAT_t q1 = 0.555538666969001188e-1;
	static const FLOAT_t q2 = 0.495862884905441294e-3;

    FLOAT_t g, gp, q, xn, z;
    int n;

/* check for exponent too large, if so print argument and return large no */
    if (x >= LOG_HUGE){
		CMEMSGF(FP_LEXP, & x);
		return(HUGE);
    }
/* check for exponent underflow, if so call error system (set at warning
   level) and return zero */
    if (x < LOG_TINY){
		CMEMSGF(FP_SEXP, & x);
		return (0);
    }
    if (x < EPS2 && x > - EPS2)
		return 1;
    z = x * LOGB2E;
    if (z < 0)
		n = z - (FLOAT_t)0.5;
    else
		n = z + (FLOAT_t)0.5;
    xn = n;
    g = (x - xn * C1) - xn * C2;
    z = g * g;
    gp = ((p2 * z + p1) * z + p0) * g;
    q = (q2 * z + q1) * z + q0;
    return(LDEXPF((FLOAT_t) 0.5 + gp / (q - gp), ++n));
}

#endif


//////////////////////////////////////////

// Нормирование уровня сигнала к шкале
// возвращает значения от 0 до ymax включительно
// 0 - минимальный сигнал, ymax - максимальный
int dsp_power2y(
	int_fast16_t power,		/* мощность для отображения */
	int ymax,
	int_fast16_t topdb,		/* мощность - верхний предел спектроанализатора */
	int_fast16_t bottomdb		/* мощность - нижний предел спектроанализатора */
	)
{
	const int drange = topdb - bottomdb;
	const int y = ((int_fast32_t) (topdb - power) * ymax / drange);

	if (y > ymax)
		return ymax;
	if (y < 0)
		return 0;
	return y;
}

// Нормирование уровня сигнала к шкале
// возвращает значения от 0 до ymax включительно
// 0 - минимальный сигнал, ymax - максимальный
int dsp_mag2y(
	FLOAT_t mag,
	int ymax,
	int_fast16_t topdb,		/* верхний предел спектроанализатора */
	int_fast16_t bottomdb		/* нижний предел спектроанализатора */
	)
{
	const FLOAT_t drange = topdb - bottomdb;
	const int y = ymax - (int) ((topdb - ratio2db(mag)) * ymax / drange);

	if (y > ymax)
		return ymax;
	if (y < 0)
		return 0;
	return y;
}

void dsp_cfft(const ARM_MORPH(arm_cfft_instance) * S, FLOAT_t * p, uint_fast8_t ifftFlag)
{
#if ARM_MATH_NEON
	FLOAT_t outBuff [S->fftLen * 2];
	ARM_MORPH(arm_cfft)(S, p, outBuff, NULL, ifftFlag);
	ARM_MORPH(arm_copy)(p, outBuff, ARRAY_SIZE(outBuff));
#else /* ARM_MATH_NEON */
	ARM_MORPH(arm_cfft)(S, p, ifftFlag, /* bitReverseFlag */ 1);
#endif /* ARM_MATH_NEON */
}
#endif /* WITHINTEGRATEDDSP */


#if WITHINTEGRATEDDSP || 1


// интегрирующее звено.
// v1 - current value, v2 - charger value
// R2 by series with capacitor
// chargespeed 0: никогда, 1: мгновенно
// Большим значениям сигнала соответствуют более положительные значения.

static void charge2(FLOAT_t * vcap, FLOAT_t vinput, FLOAT_t chargespeed)
{
	* vcap += (vinput - * vcap) * chargespeed;
}

// детектор АРУ - поддерживает выходное значение пропорционально сигналу
// со всеми положенными задержками на срабатывание/отпускание

void
agc_perform(agcstate_t * st, const agctime_t * agcp, FLOAT_t sample)
{
	if (st->agcfastcap < sample)
	{
		// быстрая цепь АРУ
		// заряжается в соответствии с параметром agcp->chargespeedfast
		charge2(& st->agcfastcap, sample, agcp->chargespeedfast);
	}
	else
	{
		// быстрая цепь АРУ
		// разряд со скоростью agcp->dischargespeedfast
		charge2(& st->agcfastcap, sample, agcp->dischargespeedfast);
	}

	// медленная цепь АРУ
	// hang time processing
	if (st->agcslowcap < st->agcfastcap)	// требуется заряд slow цепи
	{
		// заряжается
		charge2(& st->agcslowcap, st->agcfastcap, agcp->chargespeedslow);
		st->agchangticks = agcp->hungticks;
	}
	else if (st->agcslowcap > st->agcfastcap)	// требуется заряд slow цепи
	{
		if (st->agchangticks == 0)
		{
			// разряжается
			charge2(& st->agcslowcap, st->agcfastcap, agcp->dischargespeedslow);
		}
		else
		{
			// Ждем окончания hang time
			st->agchangticks -= 1;
		}
	}
	else
	{
		// не меняется значение
		st->agchangticks = agcp->hungticks;
	}
}

FLOAT_t agc_result_slow(const agcstate_t * st)
{
	const FLOAT_t v = FMAXF(st->agcfastcap, st->agcslowcap);	// разница после ИЛИ

	return v;
}

FLOAT_t agc_result_fast(const agcstate_t * st)
{
	const FLOAT_t v = st->agcfastcap;

	return v;
}

//////////////////////////////////////////

// Преобразовать отношение напряжений выраженное в "разах" к децибелам.

FLOAT_t ratio2db(FLOAT_t ratio)
{
	return LOG10F(ratio) * 20;
}

// Преобразовать отношение выраженное в децибелах к "разам" отношения напряжений.

FLOAT_t db2ratio(FLOAT_t valueDBb)
{
	return POWF(10, (valueDBb) / 20);
}

// Расчёт коэффициента для работы в дискретном времени системы АРУ.
// вызывается на каждый сэмпл с АЦП - частота ARMSAIRATE в герцах.
// Аргумент: постоянная времени цепи в секундах
// Результат: 1 - мгновенно, 0 - никогда

static FLOAT_t MAKETAU(FLOAT_t t, uint_fast32_t sr)
{
	if (t == 0)
		return 1;

	const FLOAT_t samplerate = sr;	// 48 kHz
	const FLOAT_t step = POWF((FLOAT_t) M_SQRT1_2, 1 / (t * samplerate));
	//const FLOAT_t step = EXPF(- 1 / (t * samplerate));

	return 1 - step;
}

// Результат: 1 - мгновенно
static FLOAT_t MAKETAU0(void)
{
	return 1;
}


/////////////
// agc +++

static FLOAT_t agc_calcagcfactor(uint_fast8_t rate)
{
	return - (1 - 1 / (FLOAT_t) rate);
}

void agc_levels_init(agclevel_t * self)
{
	self->agcoff = 0;

	self->gainlimit_ratio = db2ratio(60);
	self->mininput_ratio = db2ratio(WITHMINFSPOWER);
	self->levelfence_ratio = 1;
	self->agcfactor = agc_calcagcfactor(10);
	self->agcfence = 1;

	//PRINTF(PSTR("agc_parameters_init: dischargespeedfast=%f, chargespeedfast=%f\n"), agcp->dischargespeedfast, agcp->chargespeedfast);
}

void agc_times_init(agctime_t * self, uint_fast32_t sr)
{
	const FLOAT_t tauFAST = MAKETAU((FLOAT_t) 1 / 10, sr);
	const FLOAT_t tauZERO = MAKETAU0();

	self->chargespeedfast = tauZERO;
	self->dischargespeedfast = tauFAST;

	self->chargespeedslow = tauFAST;
	self->dischargespeedslow = MAKETAU((FLOAT_t) 2 / 10, sr);

	self->hungticks = NSAITICKS2(300, sr);			// 0.3 seconds
}

// Начальная установка  параметров АРУ приёмника

void agc_parameters_init(agcparams_t * agcp, uint_fast32_t sr)
{
	agc_levels_init(& agcp->levels);
	agc_times_init(& agcp->times, sr);
}

// Отображение пиков и линии спектра - временные параметры
void agc_parameters_peaks_init(agctime_t * agcp, uint_fast32_t sr)
{
	agc_times_init(agcp, sr);
	const FLOAT_t tauFAST = MAKETAU((FLOAT_t) 1 / 10, sr);
	const FLOAT_t tauZERO = MAKETAU0();

	agcp->chargespeedfast = tauFAST;
	agcp->dischargespeedfast = tauFAST;

	agcp->chargespeedslow = tauFAST;
	agcp->dischargespeedslow = MAKETAU((FLOAT_t) 1, sr);
	agcp->hungticks = NSAITICKS2((FLOAT_t) glob_specpeakhold01rx / 10, sr);			// 2 second

	//PRINTF(PSTR("agc_parameters_init: dischargespeedfast=%f, chargespeedfast=%f\n"), agcp->dischargespeedfast, agcp->chargespeedfast);
}

// Отображение индикатора мощности - временные параметры
void agc_parameters_pwrpeaks_init(agctime_t * agcp, uint_fast32_t sr)
{
	agc_times_init(agcp, sr);
	const FLOAT_t tauFAST = MAKETAU((FLOAT_t) 1 / 10, sr);
	const FLOAT_t tauZERO = MAKETAU0();

	agcp->chargespeedfast = tauFAST;
	agcp->dischargespeedfast = tauFAST;
	agcp->chargespeedslow = tauFAST;
	agcp->dischargespeedslow = MAKETAU((FLOAT_t) 1, sr);
	agcp->hungticks = NSAITICKS2((FLOAT_t) glob_specpeakhold01tx / 10, sr);			// 2 second

	//PRINTF(PSTR("agc_parameters_init: dischargespeedfast=%f, chargespeedfast=%f\n"), agcp->dischargespeedfast, agcp->chargespeedfast);
}
#endif /* WITHINTEGRATEDDSP */


#if WITHINTEGRATEDDSP

// Установка параметров АРУ приёмника

static void rxagc_parameters_update(hfrxpath_t * const path, agcparams_t * const agcp, FLOAT_t gainlimit_ratio, FLOAT_t agcfence, uint_fast8_t pathi)
{
	const uint_fast32_t sr = ARMSAIRATE;
	agclevel_t * const p = & agcp->levels;
	agctime_t * const t = & agcp->times;
	const uint_fast8_t flatgain = glob_agcrate [pathi] == UINT8_MAX;

	t->chargespeedfast = MAKETAU((int) glob_agc_t0 [pathi] * (FLOAT_t) 0.001, sr);	// в милисекундах
	t->dischargespeedfast = MAKETAU((int) glob_agc_t4 [pathi] * (FLOAT_t) 0.001, sr);	// в милисекундах
	t->chargespeedslow = MAKETAU((int) glob_agc_t1 [pathi] * (FLOAT_t) 0.001, sr);	// в милисекундах
	t->dischargespeedslow = MAKETAU((int) glob_agc_t2 [pathi] * (FLOAT_t) 0.1, sr);	// в сотнях милисекунд (0.1 секунды)
	t->hungticks = NSAITICKS2(glob_agc_thung [pathi] * 100, sr);			// в сотнях милисекунд (0.1 секунды)

	p->agcoff = (glob_dspagc == BOARD_AGCCODE_OFF);
	p->gainlimit_ratio = gainlimit_ratio;
	p->levelfence_ratio = (int) glob_agc_scale [pathi] * (FLOAT_t) 0.01;	/* Для эксперементов по улучшению приема АМ */
	p->agcfactor = flatgain ? (FLOAT_t) -1 : agc_calcagcfactor(glob_agcrate [pathi]);
	p->agcfence = agcfence;

	//PRINTF(PSTR("rxagc_parameters_update: dischargespeedfast=%f, chargespeedfast=%f\n"), agcp->dischargespeedfast, agcp->chargespeedfast);
}


// Установка параметров S-метра приёмника

static void smeter_parameters_update(agcparams_t * const agcp, const uint_fast32_t sr)
{
	agclevel_t * const p = & agcp->levels;
	agctime_t * const t = & agcp->times;

	t->chargespeedfast = MAKETAU((FLOAT_t) 0.1, sr);	// 100 mS
	t->dischargespeedfast = MAKETAU((FLOAT_t) 0.1, sr);	// 100 mS
	t->chargespeedslow = MAKETAU((FLOAT_t) 0.1, sr);	// 100 mS
	t->dischargespeedslow = MAKETAU((FLOAT_t) 0.4, sr);	// 400 mS
	t->hungticks = NSAITICKS2(1000, sr);			// в сотнях милисекунд (1 секунда)

	p->agcoff = 0;
	p->gainlimit_ratio = db2ratio(60);
	p->agcfactor = (FLOAT_t) -1;
	p->agcfence = 1;	// Точка перегиба АРУ на максимальном сигнале

	//PRINTF(PSTR("rxagc_parameters_update: dischargespeedfast=%f, chargespeedfast=%f\n"), agcp->dischargespeedfast, agcp->chargespeedfast);
}

// Начальная установка параметров АРУ микрофонного тракта передатчика

static void mikeagc_parameters_init(agcparams_t * agcp, const uint_fast32_t sr)
{
	agclevel_t * const p = & agcp->levels;
	agctime_t * const t = & agcp->times;
	agc_levels_init(p);
	agc_times_init(t, sr);

	t->chargespeedfast = MAKETAU0();
	t->dischargespeedfast = MAKETAU((FLOAT_t) 0.100, sr);
	t->chargespeedslow = MAKETAU((FLOAT_t) 0.200, sr);
	t->dischargespeedslow = MAKETAU((FLOAT_t) 0.200, sr);
	t->hungticks = NSAITICKS2(300, sr);			// 0.3 seconds

	p->agcoff = 0;
	p->gainlimit_ratio = db2ratio(60);
	p->mininput_ratio = db2ratio(WITHMINFSPOWER);
	p->levelfence_ratio = txlevelfenceSSB * (FLOAT_t) 1.5;
	p->agcfactor = (FLOAT_t) - 1;
	p->agcfence = 1;
}

// Установка параметров АРУ передатчика

static void mikeagc_parameters_update(agcparams_t * const agcp, FLOAT_t gainlimit_ratio)
{
	agclevel_t * const p = & agcp->levels;

	p->agcoff = glob_mikeagc == 0;
	p->gainlimit_ratio = gainlimit_ratio;
	p->levelfence_ratio = txlevelfenceSSB * (FLOAT_t) 1.5;
}


#endif /* WITHINTEGRATEDDSP */

#if WITHINTEGRATEDDSP

///////////////////////////

static FLOAT_t mikeinlevel;
static FLOAT_t VOXDISCHARGE;
static FLOAT_t VOXCHARGE = 0;

//static FLOAT_t dvoxlevel;
//static FLOAT_t DVOXDISCHARGE;
//static FLOAT_t DVOXCHARGE = 0;

// Возвращает значения 0..255
uint_fast8_t dsp_getvox(uint_fast8_t fullscale)
{
	unsigned v = FMAXF(mikeinlevel, 0) * fullscale;	// масшабирование к 0..255
	return v > fullscale ? fullscale : v;
}

// Возвращает значения 0..255
uint_fast8_t dsp_getavox(uint_fast8_t fullscale)
{
	return fullscale / 8;
}

static void voxmeter_initialize(hftxpath_t * const txpath)
{
	const uint_fast32_t sr = ARMI2SRATE;
	VOXCHARGE = MAKETAU0();	// Пиковый детектор со временем заряда 0
	VOXDISCHARGE = MAKETAU((FLOAT_t) 0.02, sr);	// Пиковый детектор со временем разряда 0.02 секунды

//	DVOXCHARGE = MAKETAU0();	// Пиковый детектор со временем заряда 0
//	DVOXDISCHARGE = MAKETAU((FLOAT_t) 0.02, sr);	// Пиковый детектор со временем разряда 0.02 секунды
}

/////////////////////////////
// Формирование аудиопотока к оператору
//

#if 0
/* Фильтр, использующий сгенерированные MATLAB таблицы параметров.
 * Tnx to RX9CIM
 */
static FLOAT_t iir_filter(
	FLOAT_t new_sample, 
	FLOAT_t (* aWHistory) [2], 
	const FLOAT_t (* aNUM) [3], const FLOAT_t (* aDEN) [3]
	)
{
	int i;
	for (i = 0; i < MWSPT_NSEC; i ++)
	{
		FLOAT_t buf = new_sample;
		int j;
		for (j = 1; j < DL_lpf_1550 [i]; j ++)
		{
			buf -= aDEN[i][j] * aWHistory [i][j - 1];
		}
		buf /= aDEN[i][0];
		new_sample = buf * aNUM [i][0];
		for (j = 1; j < NL_lpf_1550 [i]; j ++)
		{  
			new_sample += aNUM[i][j] * aWHistory [i] [j - 1];
		}
		aWHistory [i] [1] = aWHistory [i] [0];
		aWHistory [i] [0] = buf;
	}
	return new_sample;
}
#endif

#if 0
// debug function
static void writecoefs(const int_fast32_t * lCoeff, int iCoefNum)
{
	PRINTF(PSTR("# iCoefNum = %i\n"), iCoefNum);
	const int iHalfLen = (iCoefNum - 1) / 2;
	int i;
	for (i = 0; i <= iHalfLen; ++ i)
	{
		PRINTF(PSTR("%ld\n"), lCoeff [i]);
	}
	i -= 1;
	for (; -- i >= 0; )
	{
		PRINTF(PSTR("%ld\n"), lCoeff [i]);
	}
	PRINTF(PSTR("# end\n"));
}
#endif

/*-----------------------------------*/

// float32 * float32 -> float32
#if 1
static FLOAT32P_t scalepair(FLOAT32P_t a, FLOAT_t b)
{
	FLOAT32P_t r;
	ARM_MORPH(arm_scale)(a.ivqv, b, r.ivqv, 2);
	return r;
}
#else
static FLOAT32P_t scalepair(FLOAT32P_t a, FLOAT_t b)
{
    a.IV *= b;
    a.QV *= b;
    return a;
}
#endif


static void ARM_MORPH(localwindow_hamming)(FLOAT_t * w, int nTaps)
{
	fir_design_windowbuff(w, nTaps, BOARD_WTYPE_HAMMING);
}

static void ARM_MORPH(localwindow_harris)(FLOAT_t * w, int nTaps)
{
	// BOARD_WTYPE_BLACKMAN_HARRIS
	// BOARD_WTYPE_BLACKMAN_HARRIS_7TERM
	fir_design_windowbuff(w, nTaps, BOARD_WTYPE_BLACKMAN_HARRIS_7TERM);
}

#if WITHDSPEXTDDC


#if WITHDSPLOCALRXFIR
// Фильтр квадратурных каналов приёмника A
// Используется в случае внешнего DDCV
static RAMFUNC_NONILINE FLOAT32P_t filter_firp_rx_SSB_IQ(local_rx_iq_fir_t * const self, FLOAT32P_t NewSample)
{
	const FLOAT_t * const k = self->FIRCoef_rx_SSB_IQ;
	enum { Ntap = Ntap_rx_SSB_IQ, NtapHalf = Ntap / 2 };
	// буфер с сохранёнными значениями сэмплов

	// shift the old samples
	// fir_head -  Начало обрабатываемой части буфера
	// fir_head + Ntap -  Позиция за концом обрабатываемого буфера
	self->fir_head = (self->fir_head == 0) ? (Ntap - 1) : (self->fir_head - 1);
	self->fir_x [self->fir_head] = self->fir_x [self->fir_head + Ntap] = NewSample;

	uint_fast16_t bh = self->fir_head + NtapHalf;			// Начало обрабатываемой части буфера
	uint_fast16_t bt = bh;	// Позиция за концом обрабатываемого буфера
    // Calculate the new output
	uint_fast16_t n = NtapHalf;
	// Выборка в середине буфера
	FLOAT32P_t v = scalepair(self->fir_x [bh], k [n]);            // sample at middle of buffer
	do
	{
		{
			const FLOAT_t kv = k [-- n];
			v.IV += kv * (self->fir_x [-- bh].IV + self->fir_x [++ bt].IV);
			v.QV += kv * (self->fir_x [bh].QV + self->fir_x [bt].QV);
		}
		{
			const FLOAT_t kv = k [-- n];
			v.IV += kv * (self->fir_x [-- bh].IV + self->fir_x [++ bt].IV);
			v.QV += kv * (self->fir_x [bh].QV + self->fir_x [bt].QV);
		}
	}
	while (n != 0);

    return v;
}

void local_rx_iq_fir_init(local_rx_iq_fir_t * self) {
	//ARM_MORPH(arm_blackman_harris_92db)(self->window_buf, Ntap_rx_SSB_IQ);
    ARM_MORPH(localwindow_harris)(self->window_buf, Ntap_rx_SSB_IQ);
	self->fir_head = 0;
	ARM_MORPH(arm_fill)(0, self->fir_x[0].ivqv, 2 * ARRAY_SIZE(self->fir_x));
}

#else  /* WITHDSPEXTDDC */

#if WITHDSPLOCALRXFIR
// Приёмник
// Фильтр (floating point) для квадратурных сигналов. Оптимизация под multiplier 0 1 0 -1.
// Speed tests: DT=145 (129), ntaps=481

static RAMFUNC_NONILINE FLOAT32P_t filter_fir4_rx_SSB_IQ(FLOAT32P_t NewSample, uint_fast8_t useI) 
{
	const FLOAT_t * const k = FIRCoef_rx_SSB_IQ [gwprof];
	enum { Ntap = Ntap_rx_SSB_IQ, NtapHalf = Ntap / 2 };
	FLOAT32P_t rv;

	// буфер с сохранёнными значениями сэмплов
	static RAMDTCM FLOAT32P_t x [Ntap * 2]; // input samples (force CCM allocation)
	static RAMDTCM uint_fast16_t fir_head = 0;		// позиция записи в буфер в последний раз

	// shift the old samples
	// fir_head -  Начало обрабатываемой части буфера
	// fir_head + Ntap -  Позиция за концом обрабатываемого буфера
	fir_head = (fir_head == 0) ? (Ntap - 1) : (fir_head - 1);
	const uint_fast16_t fir_tail = fir_head + Ntap;
	// Calculate the new output

	uint_fast16_t n;
	if (useI != 0)
	{
		// Если текущий == 0 - его и все через один игнорируем
		x [fir_head].IV = NewSample.IV;
		x [fir_tail].IV = NewSample.IV;
		//
		// Суммирование I
		//
		// Выборка в середине буфера
		rv.IV = k [NtapHalf] * x [fir_head + NtapHalf].IV;
		uint_fast16_t bh = fir_head;	// Начало обрабатываемой части буфера
		uint_fast16_t bt = fir_tail;	// Позиция за концом обрабатываемого буфера
		// NewSample.QV здесь равно 0 - можно не суммировать
		n = 0;
		do
		{	
			// Вычисляем I
			// 1_23 * 1_31 = 1_54. Это после умножения на FIRCoef.
			rv.IV += k [n ++] * (x [bh ++].IV + x [-- bt].IV);
			// Пропускаем Q
			++ n;
			++ bh;
			-- bt;
		}
		while (n < NtapHalf);
		//
		// Суммирование Q
		//
		rv.QV = 0;
		bh = fir_head;			// Начало обрабатываемой части буфера
		bt = fir_tail;			// Позиция за концом обрабатываемого буфера
		n = 0;
		do
		{	
			// Пропускаем I
			++ n;
			++ bh;
			-- bt;
			// Вычисляем Q
			// 1_23 * 1_31 = 1_54. Это после умножения на FIRCoef.
			rv.QV += k [n ++] * (x [bh ++].QV + x [-- bt].QV);
		}
		while (n < NtapHalf);
	}
	else
	{
		// Если текущий == 0 - его и все через один игнорируем
		x [fir_head].QV = NewSample.QV;
		x [fir_tail].QV = NewSample.QV;
		//
		// Суммирование Q
		//
		// Выборка в середине буфера
		rv.QV = k [NtapHalf] * x [fir_head + NtapHalf].QV;
		uint_fast16_t bh = fir_head;	// Начало обрабатываемой части буфера
		uint_fast16_t bt = fir_tail;	// Позиция за концом обрабатываемого буфера
		// NewSample.IV здесь равно 0 - можно не суммировать
		n = 0;
		do
		{	
			// Вычисляем Q
			// 1_23 * 1_31 = 1_54. Это после умножения на FIRCoef.
			rv.QV += k [n ++] * (x [bh ++].QV + x [-- bt].QV);
			// Пропускаем I
			++ n;
			++ bh;
			-- bt;
		}
		while (n < NtapHalf);
		//
		// Суммирование I
		//
		rv.IV = 0;
		bh = fir_head;			// Начало обрабатываемой части буфера
		bt = fir_tail;			// Позиция за концом обрабатываемого буфера
		n = 0;
		do
		{	
			// Пропускаем Q
			++ n;
			++ bh;
			-- bt;
			// Вычисляем I
			// 1_23 * 1_31 = 1_54. Это после умножения на FIRCoef.
			rv.IV += k [n ++] * (x [bh ++].IV + x [-- bt].IV);
		}
		while (n < NtapHalf);
	}
    return rv;
}
#endif

#if WITHDSPLOCALTXFIR

// Фильтр квадратурных каналов передатчика. Оптимизация под multiplier 0 1 0 -1.
// Результаты интересуют не все, а в зависимости от useI
static RAMFUNC_NONILINE FLOAT32P_t filter_fir4_tx_SSB_IQ(FLOAT32P_t NewSample, uint_fast8_t useI) 
{
	const FLOAT_t * const k = FIRCoef_tx_SSB_IQ [gwprof];
	enum { Ntap = Ntap_tx_SSB_IQ, NtapHalf = Ntap / 2 };
	// буфер с сохранёнными значениями сэмплов
	static RAMDTCM FLOAT32P_t x [Ntap * 2]; // input samples (force CCM allocation)
	static RAMDTCM uint_fast16_t fir_head = 0;

	// shift the old samples
	// fir_head -  Начало обрабатываемой части буфера
	// fir_head + Ntap -  Позиция за концом обрабатываемого буфера
	fir_head = (fir_head == 0) ? (Ntap - 1) : (fir_head - 1);

	// Если текущий == 0 - его и все через один игнорируем
	uint_fast16_t bh = fir_head;			// Начало обрабатываемой части буфера
	uint_fast16_t bt = fir_head + Ntap;	// Позиция за концом обрабатываемого буфера
    // Calculate the new output
    x [bh] = NewSample;
    x [bt] = NewSample;
	uint_fast16_t n = 0;
	FLOAT32P_t v = { { 0, 0 }, };
	if (useI != 0)
	{
		// На выходе интересует только I
		do
		{	
			v.IV += k [n ++] * (x [bh ++].IV + x [-- bt].IV);
			v.IV += k [n ++] * (x [bh ++].IV + x [-- bt].IV);
		}
		while (n < NtapHalf);
		// Выборка в середине буфера
		v.IV += k [NtapHalf] * x [bh].IV;
	}
	else
	{
		// На выходе интересует только Q
		do
		{	
			v.QV += k [n ++] * (x [bh ++].QV + x [-- bt].QV);
			v.QV += k [n ++] * (x [bh ++].QV + x [-- bt].QV);
		}
		while (n < NtapHalf);
		// Выборка в середине буфера
		v.QV += k [NtapHalf] * x [bh].QV;
	}

    return v;
}
#endif /* WITHDSPLOCALTXFIR */

#endif /* WITHDSPEXTDDC */

#endif /* WITHDSPEXTDDC */

#if WITHDSPLOCALTXFIR
// Фильтр квадратурных каналов передатчика
// Используется в случае внешнего DUC
static RAMFUNC_NONILINE FLOAT32P_t filter_firp_tx_SSB_IQ(local_tx_iq_fir_t * self, FLOAT32P_t NewSample)
{
	const FLOAT_t * const k = self->FIRCoef_tx_SSB_IQ;
	enum { Ntap = Ntap_tx_SSB_IQ, NtapHalf = Ntap / 2 };

	// shift the old samples
	// fir_head -  Начало обрабатываемой части буфера
	// fir_head + Ntap -  Позиция за концом обрабатываемого буфера
	self->fir_head = (self->fir_head == 0) ? (Ntap - 1) : (self->fir_head - 1);
	self->fir_x [self->fir_head] = self->fir_x [self->fir_head + Ntap] = NewSample;

	uint_fast16_t bh = self->fir_head + NtapHalf;			// Начало обрабатываемой части буфера
	uint_fast16_t bt = bh;	// Позиция за концом обрабатываемого буфера
    // Calculate the new output
	uint_fast16_t n = NtapHalf;
	// Выборка в середине буфера
	FLOAT32P_t v = scalepair(self->fir_x [bh], k [n]);            // sample at middle of buffer
	do
	{
		{
			const FLOAT_t kv = k [-- n];
			v.IV += kv * (self->fir_x [-- bh].IV + self->fir_x [++ bt].IV);
			v.QV += kv * (self->fir_x [bh].QV + self->fir_x [bt].QV);
		}
		{
			const FLOAT_t kv = k [-- n];
			v.IV += kv * (self->fir_x [-- bh].IV + self->fir_x [++ bt].IV);
			v.QV += kv * (self->fir_x [bh].QV + self->fir_x [bt].QV);
		}
	}
	while (n != 0);

    return v;
}

void local_tx_iq_fir_init(local_tx_iq_fir_t * self) {
	self->fir_head = 0;
	//ARM_MORPH(arm_blackman_harris_92db)(self->window_buf, Ntap_tx_SSB_IQ);
	ARM_MORPH(localwindow_harris)(self->window_buf, Ntap_tx_SSB_IQ);
	ARM_MORPH(arm_fill)(0, self->fir_x [0].ivqv, 3 * ARRAY_SIZE(self->fir_x));
}

#endif /* WITHDSPLOCALTXFIR */


enum { tx_MIKE_blockSize = DMABUFFSIZE32RX / DMABUFFSTEP32RX };	/* В заваисимости от того, из обработчика какого прерывания вызывается dsp_processtx */

static FLOAT_t tx_firEQcoeff [Ntap_tx_MIKE];
static ARM_MORPH(arm_fir_instance) tx_fir_instance;
static FLOAT_t tx_fir_state [tx_MIKE_blockSize - 1 + Ntap_tx_MIKE];

static uint_fast8_t isdspmoderx(uint_fast8_t dspmode)
{
	return dspmode > DSPCTL_MODE_RX_BASE && dspmode < DSPCTL_MODE_RX_TOP;
}

static uint_fast8_t isdspmodetx(uint_fast8_t dspmode)
{
	return dspmode > DSPCTL_MODE_TX_BASE && dspmode < DSPCTL_MODE_TX_TOP;
}

static int inside(int low, int val, int high)
{
	if (low > val)
		return low;
	if (high < val)
		return high;
	return val;
}
#if WITHDSPEXTDDC

// Кэш-память параметров FPGA
typedef struct fpgawiver_tag
{
	FLOAT_t dCoeff [Ntap_trxi_IQ];	// расчитываем тут
	// параметры, по которым расчитывали
	//uint8_t dspmode;// = glob_dspmodes [pathi];
	uint16_t fullbw6;// = audio_validatebw6(glob_fullbw6 [pathi]);
	uint16_t transition;// = glob_flttransition [pathi];	/* переходная полоса фильтра */

} fpgawiver_t;

void fpgawiver_init(fpgawiver_t * self)
{
	//self->dspmode = UINT8_MAX;
	self->fullbw6 = UINT16_MAX;
	self->transition = UINT16_MAX;
}

static void fpgawiver_normalize(FLOAT_t * dCoeff, unsigned ntap)
{
	if (1)
	{
		// нормировние усиления на постоянном токе к 1
		FLOAT_t sum;
		ARM_MORPH(arm_accumulate)(dCoeff, Ntap_trxi_IQ, & sum);
		sum = FABSF(sum);
		if (sum > 1e-6)
			ARM_MORPH(arm_scale)(dCoeff, 1 / sum, dCoeff, Ntap_trxi_IQ);
	}
	if (1)
	{
		// Предотвращение выхода значений коэффициентов за пределы [-1..+1]
		const FLOAT_t fence = db2ratio(- 0.5);
		FLOAT_t minv, maxv;
		ARM_MORPH(arm_min_no_idx)(dCoeff, Ntap_trxi_IQ, & minv);
		ARM_MORPH(arm_max_no_idx)(dCoeff, Ntap_trxi_IQ, & maxv);
		const FLOAT_t lim = FMAXF(FABSF(minv), FABSF(maxv));
		if (lim > fence)
			ARM_MORPH(arm_scale)(dCoeff, 1 / lim, dCoeff, Ntap_trxi_IQ);
	}
}

// вывести в FPGA коэффициенты FIR фильтров
void fpgawiver_send(const fpgawiver_t * self, uint_fast8_t pathi)
{
	// загрузка коэффициентов фильтра в FPGA (если апаратура требует только LOCAL обработки, сделать заглушку).
	// Загрузка pass trough в фильтр требуется если тестируется локальная обработка
	//writecoefs(FIRCoef_trxi_IQ, Ntap_trxi_IQ);	/* печать коэффициентов фильтра */
	board_reload_fir(pathi, self->dCoeff, Ntap_trxi_IQ, HARDWARE_COEFWIDTH);
}

static void fpgawiver_design_tx(
	fpgawiver_t * self,
	uint_fast16_t fullbw6,
	uint_fast16_t transition
	)
{
	const FLOAT_t fs = ARMSAIRATE;
	if (self->fullbw6 == fullbw6 && self->transition == transition)
		return;
	self->fullbw6 = fullbw6;
	self->transition = transition;
	//

	const int cutfreq = fullbw6 / 2;
#if 0
	fir_design_lowpass(self->dCoeff, Ntap_trxi_IQ, Ntap_trxi_IQ, fir_design_normfreq(cutfreq));
	ARM_MORPH(arm_mult)(self->dCoeff, wiver_window_buf, dCoeff, Ntap_trxi_IQ);
#else
	calculate_duc_lpf(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, cutfreq);
#endif
	fpgawiver_normalize(self->dCoeff, Ntap_trxi_IQ);

#if WITHDSPLOCALRXFIR
	#if WITHDSPEXTDDC
		// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
		calculate_passthrough_fir(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ);
	#endif /* WITHDSPEXTDDC */
#endif /* WITHDSPLOCALRXFIR */
#if WITHDSPLOCALTXFIR
	{
	    hftxpath_t * const txpath = & tx_path;
	    //hfrxpath_t * const path = & rx_paths[pathi];
		local_tx_iq_fir_t * const fir = & txpath->tx_iq_fir;
		calculate_duc_lpf(fir->FIRCoef_tx_SSB_IQ, fir->window_buf, Ntap_tx_SSB_IQ, fs, cutfreq);
		ARM_MORPH(arm_scale)(fir->FIRCoef_tx_SSB_IQ, 2, fir->FIRCoef_tx_SSB_IQ, Ntap_tx_SSB_IQ);
	}
	#if WITHDSPEXTDDC
		// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
		calculate_passthrough_fir(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ);
	#endif /* WITHDSPEXTDDC */
#endif /* WITHDSPLOCALTXFIR */


}

static void fpgawiver_design_rx(
	fpgawiver_t * self,
	uint_fast16_t fullbw6,
	uint_fast16_t transition)
{
	const FLOAT_t fs = ARMSAIRATE;
	if (self->fullbw6 == fullbw6 && self->transition == transition)
		return;
	self->fullbw6 = fullbw6;
	self->transition = transition;
	//

	const int cutfreq = fullbw6 / 2;
#if 0
	fir_design_lowpass(self->dCoeff, Ntap_trxi_IQ, Ntap_trxi_IQ, fir_design_normfreq(cutfreq));
	ARM_MORPH(arm_mult)(self->dCoeff, wiver_window_buf, dCoeff, Ntap_trxi_IQ);
#else
	calculate_variable_slope_ddc_lpf(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, cutfreq, transition);
#endif
	fpgawiver_normalize(self->dCoeff, Ntap_trxi_IQ);

#if WITHDSPLOCALRXFIR
	{
		//hftxpath_t * const txpath = & tx_path;
	    hfrxpath_t * const path = & rx_paths[pathi];
		local_rx_iq_fir_t * const fir = & path->rx_iq_fir;
		calculate_variable_slope_ddc_lpf(fir->FIRCoef_rx_SSB_IQ, fir->window_buf, Ntap_rx_SSB_IQ, fs, cutfreq, transition);
		ARM_MORPH(arm_scale)(fir->FIRCoef_rx_SSB_IQ, 2, fir->FIRCoef_rx_SSB_IQ, Ntap_rx_SSB_IQ);
	}
	#if WITHDSPEXTDDC
		// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
		calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
	#endif /* WITHDSPEXTDDC */
#endif /* WITHDSPLOCALRXFIR */
#if WITHDSPLOCALTXFIR
	#if WITHDSPEXTDDC
		// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
		calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
	#endif /* WITHDSPEXTDDC */
#endif /* WITHDSPLOCALTXFIR */


}

static void fpgawiver_design_bypass(
	fpgawiver_t * self,
	uint_fast16_t fullbw6,
	uint_fast16_t transition)
{
	const FLOAT_t fs = ARMSAIRATE;
	if (self->fullbw6 == fullbw6 && self->transition == transition)
		return;
	self->fullbw6 = fullbw6;
	self->transition = transition;

	//

	const FLOAT_t fbypascut = fs * 4 / 10;
	// make bypass filter
#if 0
	fir_design_lowpass(self->dCoeff, Ntap_trxi_IQ, Ntap_trxi_IQ, fir_design_normfreq(fbypascut));
	ARM_MORPH(arm_mult)(self->dCoeff, wiver_window_buf, dCoeff, Ntap_trxi_IQ);
#else
	calculate_passthrough_fir(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ);
//	if (tx)
//		calculate_duc_lpf(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, fbypascut);
//	else
//		calculate_variable_slope_ddc_lpf(self->dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, fbypascut, 0);
#endif
	fpgawiver_normalize(self->dCoeff, Ntap_trxi_IQ);

#if WITHDSPLOCALRXFIR
	if (isdspmoderx(dspmode))
	{
	    //hftxpath_t * const txpath = & tx_path;
	    hfrxpath_t * const path = & rx_paths[pathi];
		local_rx_iq_fir_t * const fir = & path->rx_iq_fir;
		calculate_passthrough_fir(fir->FIRCoef_rx_SSB_IQ, fir->window_buf, Ntap_rx_SSB_IQ);
	}
	#if WITHDSPEXTDDC
		// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
		calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
	#endif /* WITHDSPEXTDDC */
#endif /* WITHDSPLOCALRXFIR */
#if WITHDSPLOCALTXFIR
	if (isdspmodetx(dspmode))
	{
	    hftxpath_t * const txpath = & tx_path;
	    //hfrxpath_t * const path = & rx_paths[pathi];
		local_tx_iq_fir_t * const fir = & txpath->tx_iq_fir;
		calculate_passthrough_fir(fir->FIRCoef_tx_SSB_IQ, fir->window_buf, Ntap_tx_SSB_IQ);
	}
	#if WITHDSPEXTDDC
		// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
		calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
	#endif /* WITHDSPEXTDDC */
#endif /* WITHDSPLOCALTXFIR */
}

// предрасчитанные параметры фильтров
static fpgawiver_t fpgawivers_rx [2];	// indxed by pathi
static fpgawiver_t fpgawiver_tx;
static fpgawiver_t fpgawiver_bypass;

static void fpgawivers_init(void)
{
	fpgawiver_init(& fpgawivers_rx [0]);
	fpgawiver_init(& fpgawivers_rx [1]);
	fpgawiver_init(& fpgawiver_tx);
	fpgawiver_init(& fpgawiver_bypass);

	const FLOAT_t fs = ARMSAIRATE;
	const FLOAT_t fbypascut = fs * 4 / 10;
	fpgawiver_design_bypass(& fpgawiver_bypass, fbypascut, 0);
}
#endif /* WITHDSPEXTDDC */

///////////////////

static int_fast16_t audio_validatebw6(int_fast16_t n)
{
	const int_fast16_t bw6limit = ARMSAIRATE / 2;
	return (n == INT16_MAX || n < bw6limit) ? n : INT16_MAX;
}

// Установка параметров тракта приёмника/или передатчика - с общей частью тракта
static void audio_setup_wiver(const uint_fast8_t pathi, uint_fast8_t tx)
{
	const uint_fast8_t dspmode = glob_dspmodes [pathi];
	const uint_fast16_t fullbw6 = audio_validatebw6(glob_fullbw6 [pathi]);
	const uint_fast16_t transition = glob_flttransition [pathi];	/* переходная полоса фильтра */

	if (fullbw6 == INT16_MAX || dspmode == DSPCTL_MODE_TX_NFM)
	{
		// todo: использованть LPF с коррекцией CIC
		fpgawiver_send(& fpgawiver_bypass, pathi);
	}
	else if (tx)
	{
		const uint_fast16_t fullbw6 = audio_validatebw6(glob_fullbw6 [pathi]);
		const uint_fast16_t transition = glob_flttransition [pathi];	/* переходная полоса фильтра */
		fpgawiver_design_tx(& fpgawiver_tx, fullbw6, 0);
		fpgawiver_send(& fpgawiver_tx, 0);
	}
	else
	{
		const uint_fast16_t fullbw6 = audio_validatebw6(glob_fullbw6 [pathi]);
		const uint_fast16_t transition = glob_flttransition [pathi];	/* переходная полоса фильтра */
		fpgawiver_design_rx(& fpgawivers_rx [pathi], fullbw6, transition);
		fpgawiver_send(& fpgawivers_rx [pathi], pathi);
	}
	//return;
    //hftxpath_t * const txpath = & tx_path;
    //hfrxpath_t * const path = & rx_paths[pathi];

	const FLOAT_t fs = ARMSAIRATE;
	//FLOAT_t dCoeff [Ntap_trxi_IQ];	// расчитываем тут


//#if WITHDSPEXTDDC
//	const FLOAT_t rxfiltergain = 1;
//	const FLOAT_t txfiltergain = 1;
//#else /* WITHDSPEXTDDC */
//	const FLOAT_t rxfiltergain = 2;	// Для IQ фильтра можно так - для компенсации 0.5 усиления из-за перемножителя перед ним.
//	const FLOAT_t txfiltergain = 2;	// Для IQ фильтра можно так - для компенсации 0.5 усиления из-за перемножителя перед ним.
//#endif /* WITHDSPEXTDDC */

	//PRINTF(PSTR("audio_setup_wiver: construct lowpass pathi=%u, fullbw6=%u, tx=%d\n"), (unsigned) pathi, (unsigned) fullbw6, (int) tx);
	if (fullbw6 == INT16_MAX || dspmode == DSPCTL_MODE_TX_NFM)
	{
		const FLOAT_t fbypascut = fs * 4 / 10;
		// make bypass filter
//#if 0
//		fir_design_lowpass(dCoeff, Ntap_trxi_IQ, Ntap_trxi_IQ, fir_design_normfreq(fbypascut));
//		ARM_MORPH(arm_mult)(dCoeff, wiver_window_buf, dCoeff, Ntap_trxi_IQ);
//#else
//		//calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
//		if (tx)
//			calculate_duc_lpf(dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, fbypascut);
//		else
//			calculate_variable_slope_ddc_lpf(dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, fbypascut, 0);
//#endif
	#if WITHDSPLOCALRXFIR
		if (isdspmoderx(dspmode))
		{
		    //hftxpath_t * const txpath = & tx_path;
		    hfrxpath_t * const path = & rx_paths[pathi];
			local_rx_iq_fir_t * const fir = & path->rx_iq_fir;
			calculate_passthrough_fir(fir->FIRCoef_rx_SSB_IQ, fir->window_buf, Ntap_rx_SSB_IQ);
		}
		#if WITHDSPEXTDDC
			// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
			calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
		#endif /* WITHDSPEXTDDC */
	#endif /* WITHDSPLOCALRXFIR */
	#if WITHDSPLOCALTXFIR
		if (isdspmodetx(dspmode))
		{
		    hftxpath_t * const txpath = & tx_path;
		    //hfrxpath_t * const path = & rx_paths[pathi];
			local_tx_iq_fir_t * const fir = & txpath->tx_iq_fir;
			calculate_passthrough_fir(fir->FIRCoef_tx_SSB_IQ, fir->window_buf, Ntap_tx_SSB_IQ);
		}
		#if WITHDSPEXTDDC
			// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
			calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
		#endif /* WITHDSPEXTDDC */
	#endif /* WITHDSPLOCALTXFIR */
	}
	else
	{
		const int cutfreq = fullbw6 / 2;
//#if 0
//		fir_design_lowpass(dCoeff, Ntap_trxi_IQ, Ntap_trxi_IQ, fir_design_normfreq(cutfreq));
//		ARM_MORPH(arm_mult)(dCoeff, wiver_window_buf, dCoeff, Ntap_trxi_IQ);
//#else
//		if (tx)
//			calculate_duc_lpf(dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, cutfreq);
//		else
//			calculate_variable_slope_ddc_lpf(dCoeff, wiver_window_buf, Ntap_trxi_IQ, fs, cutfreq, transition);
//#endif

	//	PRINTF(PSTR("audio_setup_wiver: construct filter glob_fullbw6[%u]=%u\n"), (unsigned) pathi, (unsigned) glob_fullbw6 [pathi]);

	#if WITHDSPLOCALRXFIR
		if (isdspmoderx(dspmode))
		{
			//hftxpath_t * const txpath = & tx_path;
		    hfrxpath_t * const path = & rx_paths[pathi];
			local_rx_iq_fir_t * const fir = & path->rx_iq_fir;
			calculate_variable_slope_ddc_lpf(fir->FIRCoef_rx_SSB_IQ, fir->window_buf, Ntap_rx_SSB_IQ, fs, cutfreq, transition);
			ARM_MORPH(arm_scale)(fir->FIRCoef_rx_SSB_IQ, 2, fir->FIRCoef_rx_SSB_IQ, Ntap_rx_SSB_IQ);
		}
		#if WITHDSPEXTDDC
			// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
			calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
		#endif /* WITHDSPEXTDDC */
	#endif /* WITHDSPLOCALRXFIR */
	#if WITHDSPLOCALTXFIR
		if (isdspmodetx(dspmode))
		{
		    hftxpath_t * const txpath = & tx_path;
		    //hfrxpath_t * const path = & rx_paths[pathi];
			local_tx_iq_fir_t * const fir = & txpath->tx_iq_fir;
			calculate_duc_lpf(fir->FIRCoef_tx_SSB_IQ, fir->window_buf, Ntap_tx_SSB_IQ, fs, cutfreq);
			ARM_MORPH(arm_scale)(fir->FIRCoef_tx_SSB_IQ, 2, fir->FIRCoef_tx_SSB_IQ, Ntap_tx_SSB_IQ);
		}
		#if WITHDSPEXTDDC
			// если есть и внешний и внутренний фильтр - внешний перводится в режим passtrough - для тестирования
			calculate_passthrough_fir(dCoeff, wiver_window_buf, Ntap_trxi_IQ);
		#endif /* WITHDSPEXTDDC */
	#endif /* WITHDSPLOCALTXFIR */

	}

	// Диагностика
#if 0
	{
		int q = 0;
		int i;
		int n = Ntap_trxi_IQ / 2 + 1;
		//PRINTF("FIR Filter Ntap=%u gain=%f\n", Ntap_trxi_IQ, testgain_float_DC(dCoeff_trx_IQ, Ntap_trxi_IQ));
		PRINTF("//FIR Filter Ntap=%u\n", Ntap_trxi_IQ);
		PRINTF("static const FLOAT_t fixarray [] = {\n");
		for (i = 0; i < n; ++ i)
		{
			PRINTF("%f, /* %d src=%d */\n", dCoeff [i], q ++, i);
		}
		i -= 1;
		for (; -- i >= 0;)
		{
			PRINTF("%f, /* %d src=%d */\n", dCoeff [i], q ++, i);
		}
		PRINTF("};\n");
	}
#endif
#if 0
	{
		int q = 0;
		int i;
		//PRINTF("FIR Filter Ntap=%u gain=%f\n", Ntap_trxi_IQ, testgain_float_DC(dCoeff_trx_IQ, Ntap_trxi_IQ));
		PRINTF("//FIR Filter Ntap=%u\n", Ntap_trxi_IQ);
		PRINTF("static const FLOAT_t fixarray [] = {\n");
		for (i = 0; i < Ntap_trxi_IQ; ++ i)
		{
			PRINTF("%f, /* %d src=%d */\n", dCoeff [i], q ++, i);
		}
		PRINTF("};\n");
	}
#endif

//#if WITHDSPEXTDDC
//
//	// загрузка коэффициентов фильтра в FPGA (если апаратура требует только LOCAL обработки, сделать заглушку).
//	// Загрузка pass trough в фильтр требуется если тестируется локальная обработка
//	//writecoefs(FIRCoef_trxi_IQ, Ntap_trxi_IQ);	/* печать коэффициентов фильтра */
//	board_reload_fir(pathi, dCoeff, Ntap_trxi_IQ, HARDWARE_COEFWIDTH);
//	//board_reload_fir(pathi, fixarray, Ntap_trxi_IQ, HARDWARE_COEFWIDTH);
//#endif /* WITHDSPEXTDDC */
}

// Установка параметров тракта передатчика
static void audio_setup_txfir(uint_fast8_t dspmode)
{
	const FLOAT_t fs = ARMI2SRATE;
	switch (dspmode)	// 0 - для передатчика
	{
	case DSPCTL_MODE_TX_BPSK:
		// 15-ти герцовый ФНЧ перед модулятором - из "канонического" описания модуляции в статье в QEX July/Aug 1999 7 - x9907003.pdf
		calculate_variable_slope_lpf(tx_firEQcoeff, tx_mike_window_buf, Ntap_tx_MIKE, fs, 150, 0);
		break;

	// Голосовые режимиы
	case DSPCTL_MODE_TX_ISB:
	case DSPCTL_MODE_TX_NFM:
	case DSPCTL_MODE_TX_SSB:
	case DSPCTL_MODE_TX_AM:
	case DSPCTL_MODE_TX_FREEDV:
		//PRINTF(PSTR("1 audio_setup_txfir: construct bandpass %u..%u (slope=%d)\n"), (unsigned) glob_aflowcuttx, (unsigned) glob_afhighcuttx, (int) glob_afresponcetx);
#if 0
		fir_design_bandpass(tx_firEQcoeff, Ntap_tx_MIKE, fir_design_normfreq(glob_aflowcuttx), fir_design_normfreq(glob_afhighcuttx));
		ARM_MORPH(arm_mult)(tx_firEQcoeff, tx_mike_window_buf, tx_firEQcoeff, Ntap_tx_MIKE);
		break;
#else
		if (glob_mikeequal)
			calculate_bpf_with_variable_eq(tx_firEQcoeff, tx_mike_window_buf, Ntap_tx_MIKE, fs, glob_aflowcuttx, glob_afhighcuttx, tx_eq, ARRAY_SIZE(tx_eq));
		else
			calculate_sloped_bpf(tx_firEQcoeff, tx_mike_window_buf, Ntap_tx_MIKE, fs, glob_aflowcuttx, glob_afhighcuttx, 1, db2ratio(glob_afresponcetx));
		break;
#endif

	case DSPCTL_MODE_TX_DIGI:
	case DSPCTL_MODE_TX_RTTY:
		//PRINTF(PSTR("2 audio_setup_txfir: construct bandpass %u..%u (slope=%d)\n"), (unsigned) glob_aflowcuttx, (unsigned) glob_afhighcuttx, (int) glob_afresponcetx);
		calculate_sloped_bpf(tx_firEQcoeff, tx_mike_window_buf, Ntap_tx_MIKE, fs, glob_aflowcuttx, glob_afhighcuttx, 1, db2ratio(glob_afresponcetx));
	break;

	// в режиме приема или в режимах передачи без микрофона - ничего не делаем
	default:
		//PRINTF(PSTR("3 audio_setup_txfir: construct bypass\n"));
		calculate_passthrough_fir(tx_firEQcoeff, tx_mike_window_buf, Ntap_tx_MIKE);
		break;
	}

}

// установить частоты среза тракта ПЧ
// Вызывается из пользовательской программы, но может быть вызвана и до инициализации DSP - вызывается из updateboard.
static void audio_setup_lo6_rx(uint_fast8_t pathi)
{
    hfrxpath_t * const path = & rx_paths[pathi];
    //globDSPMode  [pathi] = glob_dspmodes [pathi];
    const uint_fast8_t dspmode = glob_dspmodes [pathi];

	const int lo6 = - glob_lo6 [pathi];
	//PRINTF("audio_setup_lo6_rx: pathi=%u, lo6=%d\n", (unsigned) pathi, lo6);
	const ncoftw_t lo6_ftw = FTWAF(lo6);
#if WITHDSPEXTRXFIR
	const unsigned txfirdelay = 2 * Ntap_trxi_IQ / 2;
#elif WITHDSPLOCALTXFIR
	const unsigned txfirdelay = 2 * Ntap_tx_SSB_IQ / 2;
#endif
#if WITHDSPEXTRXFIR
	const unsigned rxfirdelay = 2 * Ntap_trxi_IQ / 2;
#elif WITHDSPLOCALTXFIR
	const unsigned rxfirdelay = 2 * Ntap_rx_SSB_IQ / 2;
#endif
	nco_setlo6rx_ftw(path, lo6_ftw, dspmode, rxfirdelay);
}

// установить частоты среза тракта ПЧ
// Вызывается из пользовательской программы, но может быть вызвана и до инициализации DSP - вызывается из updateboard.
static void audio_setup_lo6_tx(void)
{
    hftxpath_t * const txpath = & tx_path;
    //globDSPMode  [pathi] = glob_dspmodes [pathi];
    const uint_fast8_t dspmode = glob_dspmodes [0];

	const int lo6 = - glob_lo6 [0];
	//PRINTF("audio_setup_lo6_tx: lo6=%d\n", lo6);
	const ncoftw_t lo6_ftw = FTWAF(lo6);
#if WITHDSPEXTRXFIR
	const unsigned txfirdelay = 2 * Ntap_trxi_IQ / 2;
#elif WITHDSPLOCALTXFIR
	const unsigned txfirdelay = 2 * Ntap_tx_SSB_IQ / 2;
#endif
	nco_setlo6tx_ftw(txpath, lo6_ftw, dspmode, txfirdelay);
}

// calculate full array of coefficients
// Зависят от glob_dspmodes, glob_aflowcutrx, glob_afhighcutrx, glob_afresponcesrx
void dsp_recalceq_coeffs_rx_AUDIO(uint_fast8_t pathi, FLOAT_t * dCoeff, int iCoefNum)
{
    hfrxpath_t * const path = &rx_paths[pathi];
	const FLOAT_t fs = ARMI2SRATE;
	const int cutfreqlow = glob_aflowcutrx [pathi];
	const int cutfreqhigh = glob_afhighcutrx [pathi];
	const int transition2 = glob_flttransition [pathi];
	const int transition1 = (transition2 > cutfreqlow) ? cutfreqlow : transition2;
	const int_fast8_t targetdb = glob_afresponcesrx [pathi];
	//PRINTF("dsp_recalceq_coeffs_rx_AUDIO: pathi=%d: transition1=%d, low=%d, high=%d, transition2=%d\n", pathi, transition1, cutfreqlow, cutfreqhigh, transition2);
	ASSERT(Ntap_rx_AUDIO == iCoefNum);	/* проверяем на несогласованность параметров */
	ASSERT((iCoefNum % 2) == 1);
	if (glob_skipfilteraf)
	{
		calculate_passthrough_fir(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO);
		return;
	}
	switch (glob_dspmodes [pathi])
	{
	case DSPCTL_MODE_RX_DSB:
	case DSPCTL_MODE_RX_SAM:
	case DSPCTL_MODE_RX_WFM:
	case DSPCTL_MODE_RX_AM:
	case DSPCTL_MODE_RX_SSB:
	case DSPCTL_MODE_TX_SSB:
	case DSPCTL_MODE_RX_ISB:
	case DSPCTL_MODE_RX_FREEDV:
	case DSPCTL_MODE_RX_NFM:
	case DSPCTL_MODE_RX_RTTY:
	case DSPCTL_MODE_TX_RTTY:
#if 0
		fir_design_bandpass(dCoeff, iCoefNum, fir_design_normfreq(cutfreqlow), fir_design_normfreq(cutfreqhigh));
		ARM_MORPH(arm_mult)(dCoeff, rx_audio_window_buf, dCoeff, iCoefNum);
		break;
#else
		if (! glob_afwiderx [pathi])
		{
			// audio - полосовой фильтр на телеграфную полосу
			calculate_variable_slope_bpf(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO, fs, cutfreqlow, cutfreqhigh, transition1, transition2);
		}
		else if (glob_notch_mode == BOARD_NOTCH_MANUAL)
		{
			// audio with notch
			calculate_fixed_bpf_with_adjustable_notch(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO, fs, cutfreqlow, cutfreqhigh, glob_notch_freq, glob_notch_width);
		}
		else
		{
			// audio
			calculate_sloped_bpf(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO, fs, cutfreqlow, cutfreqhigh, 1, db2ratio(targetdb));
			// EQUALIZER TEST
			//calculate_bpf_with_variable_eq(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO, fs, cutfreqlow, cutfreqhigh, tx_eq, ARRAY_SIZE(tx_eq));

		}
		break;
#endif

	case DSPCTL_MODE_TX_CW:
		break;

	case DSPCTL_MODE_RX_DRM:
		// audio
		// В этом режиме фильтр не используется
		calculate_passthrough_fir(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO);		// сигнал через НЧ фильтр не проходит
		break;

	// в режиме передачи
	default:
		calculate_passthrough_fir(dCoeff, rx_audio_window_buf, Ntap_rx_AUDIO);		// сигнал через НЧ фильтр не проходит
		break;
	}
}

#if WITHMODEM

// RX
// ---------

static uint_fast32_t g_TxBitFreqFTW = 0;


// Возвращает не-0 каждые 32 мс (31.25 Гц) - вызывается с частотой ARMI2SRATE
static int bpsk31_phase_tick(void)
{
	static uint_fast32_t bps31_tx_bitrateNCO;
	auto uint_fast32_t old = bps31_tx_bitrateNCO;
	return ((bps31_tx_bitrateNCO += g_TxBitFreqFTW) < old);
}

// return 0/1 for 0/M_PI
static 
uint_fast8_t 
pbsk_get_phase(
	uint_fast8_t suspend	// передавать модему ещё рано - не полностью завершено формирование огибающей
	)
{
	static uint_fast8_t phase;

	if (bpsk31_phase_tick() && modem_getnextbit(suspend))
	{
		phase = ! phase;
	}
	return phase;
}

static uint_fast8_t	glob_modemmode;		// применяемая модуляция (bpsk/qpsk)
static uint_fast32_t	glob_modemspeed100;	// скорость передачи с точностью 1/100 бод

static uint16_t m_RxBitPhase;
static uint16_t g_RxBitFreqFTW;

// демодулятор BPSK
static void demod_bpsk2_symbol(int_fast32_t i, int_fast32_t q, int level)
{
	static int_fast32_t oldi, oldq;
	const int_fast64_t dot = (int_fast64_t) oldi * i + (int_fast64_t) oldq * q;
	const int_fast8_t bitv = ! (dot > 0);
	modem_frames_decode(bitv);

	oldi = i;
	oldq = q;
}




static void demod_bpsk(int_fast32_t RxSin, int_fast32_t RxCos)
{

	enum 
	{
		BITFILTERLENGTH = 16,	// не трогать
	};

	typedef long SAMPLEHOLDER_T;
		//saved values for bit synchronization filter taps
	static RAMDTCM SAMPLEHOLDER_T m_RxAmpFil [BITFILTERLENGTH];

	{	
		const SAMPLEHOLDER_T ISum = RxSin;
		const SAMPLEHOLDER_T QSum = RxCos;

		int	level = 30;
		long ampl = (ISum >> 16) * (ISum >> 16) + (QSum >> 16) * (QSum >> 16);

		// логарифм по основнияю 2
		while (ampl > 0)
		{
			level += 1;
			ampl >>= 1;
		}

		//Select 1 of 16
		const int BitPhaseInt = m_RxBitPhase >> 12;
		ASSERT(BitPhaseInt < BITFILTERLENGTH);
		m_RxAmpFil [BitPhaseInt] = (SAMPLEHOLDER_T)level;

		int i;
		ampl = 0;
		for (i = 0; i < BITFILTERLENGTH/2; i += 1)
		{
			ampl += m_RxAmpFil[i] - m_RxAmpFil [i + (BITFILTERLENGTH/2)];
		}

		//The correction is the amplitude times a synchronization gain, which is empirical.
		const long BitPhaseCorrection = (long) (ampl * 4);

		long NextSymPhase;	//long enough to contain the 17th bit when 16 bit adds overflow
		NextSymPhase = (long)m_RxBitPhase + (long) g_RxBitFreqFTW - BitPhaseCorrection;
		m_RxBitPhase = (unsigned short)NextSymPhase;

		if (NextSymPhase > 0xFFFF)
		{
			//We're at the centre of the bit:  31.25 Hz
			demod_bpsk2_symbol(ISum, QSum, level);
		}
	}
}

/////////////////////////////
// Интерфейсная функция демодулятора
// Вызыается с частотой ARMI2SRATE герц
// iq - квадратура, полученная от радиотракта

static void modem_demod_iq(FLOAT32P_t iq)
{
	switch (glob_modemmode)
	{
	case 0:
		// BPSK
		demod_bpsk(iq.IV, iq.QV);
		break;
	case 1:
		// QPSK
		//demod_qpsk(iq.IV, iq.QV);
		break;
	}
}
// Интерфейсная функция модулятора
// Вызыается с частотой ARMI2SRATE герц
// версия для высокоскоростных модемов
static int modem_get_tx_b(
	uint_fast8_t suspend	// передавать модему ещё рано - не полностью завершено формирование огибающей
	)
{

	return pbsk_get_phase(suspend);	
}
// Интерфейсная функция модулятора
// Вызыается с частотой ARMI2SRATE герц
// версия для низкоскоростных модемов
static FLOAT32P_t modem_get_tx_iq(
	uint_fast8_t suspend	// передавать модему ещё рано - не полностью завершено формирование огибающей
	)
{
	switch (glob_modemmode)
	{
	case 0:
		// BPSK
		{
			const int_fast32_t ph = (1 - pbsk_get_phase(suspend) * 2);
			const FLOAT32P_t iq = { { ph, ph } };
			return iq;
		}
	case 1:
		// QPSK
		{
			const FLOAT32P_t iq = { { 1, 0 } };
			return iq;
		}
	default:
		{
			const FLOAT32P_t iq = { { 1, 0 } };
			return iq;
		}

	}
}


static void modem_set_tx_speed(uint_fast32_t speed100)
{
	// TX
	g_TxBitFreqFTW = ((uint_fast64_t) speed100 << 32) / (ARMI2SRATE100);
}

static void modem_set_rx_speed(uint_fast32_t speed100)
{
	// RX
	g_RxBitFreqFTW = (((uint_fast64_t) speed100 << 16) / (ARMI2SRATE100));
}


/* Установить скорость, параметр с точностью 1/100 бод */
static void 
modem_set_speed(uint_fast32_t speed100)
{
	if (glob_modemspeed100 != speed100)
	{
		glob_modemspeed100 = speed100;

		modem_set_tx_speed(speed100);
		modem_set_rx_speed(speed100);
	}
}

/* Установить модуляцию для модема */
void modem_set_mode(uint_fast8_t modemmode)
{
	if (glob_modemmode != modemmode)
	{
		glob_modemmode = modemmode;	
	}
}
#endif /* WITHMODEM */

static void modem_update(void)
{
#if WITHMODEM
	modem_set_speed(glob_modem_speed100);
	modem_set_mode(glob_modem_mode);

	PRINTF(PSTR("modem_update: modem_speed100=%d.%02d, modem_mode=%d\n"), (int) (glob_modem_speed100 / 100), (int) (glob_modem_speed100 % 100), (int) glob_modem_mode);
#endif /* WITHMODEM */
}
///////////////////////

static RAMDTCM FLOAT_t precalc_agclogof10 = 1;

void agc_state_initialize0(agcstate_t * __restrict st, FLOAT_t level)
{
	st->agcfastcap = level;
	st->agcslowcap = level;
	st->agchangticks = 0;
}

void agc_state_init(agcstate_t * __restrict st, const agclevel_t * __restrict agcp)
{
	const FLOAT_t f0_ratio = agcp->levelfence_ratio;
	const FLOAT_t m0_ratio = agcp->mininput_ratio;
	const FLOAT_t siglevel_ratio = 0;
	const FLOAT_t level_ratio = FMINF(FMAXF(m0_ratio, siglevel_ratio), f0_ratio);	// работаем в диапазоне от 1 до f
	const FLOAT_t ratio = (agcp->agcoff ? m0_ratio : level_ratio) / f0_ratio;

	const FLOAT_t streingth_log = LOGF(ratio);

	agc_state_initialize0(st, streingth_log);
}

// TODO: eliminate LOGF
// are equal:
//gain = valelout / adjsig * POWF(10.0f, log10f(adjsig / valelin) * agcfactor);
//gain = valelout / adjsig * POWF(adjsig / valelin, agcfactor);

// Для работы функции agc_perform требуется siglevel, больше значения которого
// соответствуют большим уровням сигнала. может быть отрицательным
static FLOAT_t agccalcstrength_log(const agclevel_t * const agcp, FLOAT_t siglevel_ratio)
{
	const FLOAT_t f0_ratio = agcp->levelfence_ratio;
	const FLOAT_t m0_ratio = agcp->mininput_ratio;
	const FLOAT_t level_ratio = FMINF(FMAXF(m0_ratio, siglevel_ratio), f0_ratio);	// работаем в диапазоне от 1 до levelfence
	const FLOAT_t ratio = (agcp->agcoff ? m0_ratio : level_ratio) / f0_ratio;

	const FLOAT_t streingth_log = LOGF(ratio);
	return streingth_log;
}

// По отфильтрованому в соответствии с заданными временныме параметрами показатлю
// силы сигнала получаем требуемое усиление (в разах отношения напряжений).
static FLOAT_t agccalcgain_log(const agclevel_t * const agcp, FLOAT_t streingth)
{
	const FLOAT_t gain0 = POWF((FLOAT_t) M_E, streingth * agcp->agcfactor);
	// реализация "спортивной" АРУ
	// Увеличению сигнала на glob_agcrate децибел должно соответствовать
	// увеличение выхода приёмника на 1 децибел
	const FLOAT_t gain = FMINF(agcp->gainlimit_ratio, gain0);
	return gain;
}

// По отфильтрованому в соответствии с заданными временныме параметрами показатлю
// силы сигнала получаем относительный уровень (логарифмированный)
static FLOAT_t agc_calcstrengthlog10(FLOAT_t streingth)
{
	return streingth / precalc_agclogof10;	// уже логарифмировано
}

static FLOAT_t agc_rcalcstrengthlog10(FLOAT_t v)
{
	return v * precalc_agclogof10;	// уже логарифмировано
}

static FLOAT_t agc_getsigpower(
	FLOAT32P_t sampleiq
	)
{
	const FLOAT_t sample = (FLOAT_t) sampleiq.IV * sampleiq.IV + (FLOAT_t) sampleiq.QV * sampleiq.QV;
	return sample;
}


// TODO: remove WITHDACOUTDSPAGC
static void agc_tx_initialize(hftxpath_t * const txpath)
{
	// Установка параметров АРУ передатчика
	const uint_fast32_t sr = ARMI2SRATE;
	// Микрофон всегда с flatgain=1
	mikeagc_parameters_init(& txpath->mikeagcparams, sr);
	agc_state_init(& txpath->txagcstate, & txpath->mikeagcparams.levels);
}

static void agc_rx_initialize(hfrxpath_t * const path, uint_fast32_t const sr)
{
	// Установка параметров АРУ приёмника
    agc_parameters_init(& path->rxagcparams, sr);
	agc_state_init(& path->rxagcstate, & path->rxagcparams.levels);
	// s-meter
	agc_parameters_init(& path->rxsmeterparams, sr);
	agc_state_init(& path->rxsmeterstate, & path->rxsmeterparams.levels);
}

// АРУ вперёд для floaing-point тракта
// получение измеренного уровня сигнала
static FLOAT_t agc_measure_float(
	hfrxpath_t * const path,
	FLOAT_t siglevel0
	)
{
	//BEGIN_STAMP3();

	const agcparams_t * const agcp = & path->rxagcparams;
	agcstate_t * const st = & path->rxagcstate;
	BEGIN_STAMP();
	const FLOAT_t strength_log = agccalcstrength_log(& agcp->levels, siglevel0);	// получение логарифмического хначения уровня сигнала
	END_STAMP();

	// показ S-метра
	agc_perform(& path->rxsmeterstate, & path->rxsmeterparams.times, strength_log);	// измеритель уровня сигнала

	//BEGIN_STAMP();
	agc_perform(st, & agcp->times, strength_log);	// измеритель уровня сигнала
	//END_STAMP();

	//END_STAMP3();
	return agc_result_slow(st);
}

// АРУ вперёд для floaing-point тракта
// получение усиления
static FLOAT_t agc_getgain_float(
	hfrxpath_t * const path,
	FLOAT_t fltstrengthslow
	)
{
	const agcparams_t * const agcp = & path->rxagcparams;

	//BEGIN_STAMP();
	const FLOAT_t gain = agccalcgain_log(& agcp->levels, fltstrengthslow);
	//END_STAMP();

	return gain;
}

static int agc_levelsquelchopen(
	hfrxpath_t * const path,
	FLOAT_t fltstrengthslow
	)
{
	return fltstrengthslow > path->manualsquelch;
}

// Функция для S-метра - получение десятичного логарифма уровня сигнала от FS
/* Вызывается из user-mode программы */
static FLOAT_t agc_forvard_getstreigthlog10(
	FLOAT_t * tracemax,
	uint_fast8_t pathi
	)
{
    hfrxpath_t * const path = &rx_paths[pathi];
	agcstate_t * const st = & path->rxsmeterstate;

	const FLOAT_t fltstrengthfast = agc_result_fast(st);	// измеритель уровня сигнала
	const FLOAT_t fltstrengthslow = agc_result_slow(st);	// измеритель уровня сигнала
	* tracemax = agc_calcstrengthlog10(fltstrengthslow);
	FLOAT_t r = agc_calcstrengthlog10(fltstrengthfast);

	return r;
}

// return: Значение в dBm
static int computeslevel_1(
	FLOAT_t dbFS	// десятичный логарифм уровня сигнала от FS
	)
{
	return (dbFS * 200 + (glob_fsadcpower10 + 5)) / 10;
}

// return: десятичный логарифм уровня сигнала от FS (dbFS)
static FLOAT_t revcomputeslevel_10(
	int power	// Значение в 0.1 dBm
	)
{
	return (FLOAT_t) (power - glob_fsadcpower10) / 200;
}

// Значение в десятых долях dBm
static int computeslevel_10(
	FLOAT_t dbFS	// десятичный логарифм уровня сигнала от FS
	)
{
	return (dbFS * 200 + (glob_fsadcpower10 + 5));
}

/* получить значение уровня сигнала в децибелах, отступая от upper */
/* -73.01dBm == 50 uV rms == S9 */
/* Вызывается из user-mode программы */
uint_fast8_t 
dsp_getsmeter(uint_fast8_t * tracemax, uint_fast8_t lower, uint_fast8_t upper)
{
	const uint_fast8_t pathi = 0;	// тракт, испольуемый для показа s-метра
	FLOAT_t tmaxf;
	int level = upper + computeslevel_1(agc_forvard_getstreigthlog10(& tmaxf, pathi));
	int tmax = upper + computeslevel_1(tmaxf);

	if (tmax > (int) upper)
		tmax = upper;
	else if (tmax < (int) lower)
		tmax = lower;

	if (level > (int) upper)
		level = upper;
	else if (level < (int) lower)
		level = lower;

	* tracemax = tmax;
	return level;
}
/* получить значение уровня сигнала в децибелах, отступая от upper */
/* -73.01dBm == 50 uV rms == S9 */
/* Вызывается из user-mode программы */
uint_fast16_t
dsp_getsmeter10(uint_fast16_t * tracemax, uint_fast16_t lower, uint_fast16_t upper, uint_fast8_t pathi)
{
	FLOAT_t tmaxf;
	int level = upper + computeslevel_10(agc_forvard_getstreigthlog10(& tmaxf, pathi));
	int tmax = upper + computeslevel_10(tmaxf);

	if (tmax > (int) upper)
		tmax = upper;
	else if (tmax < (int) lower)
		tmax = lower;

	if (level > (int) upper)
		level = upper;
	else if (level < (int) lower)
		level = lower;

	* tracemax = tmax;
	return level;
}

/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */
int_fast16_t dsp_rssi10(int_fast16_t * tracemax, uint_fast8_t pathi)
{
	FLOAT_t tmaxf;
	const int_fast16_t rssi10 = computeslevel_10(agc_forvard_getstreigthlog10(& tmaxf, pathi));
	int_fast16_t tracemaxi10 = computeslevel_10(tmaxf);
	tracemaxi10 = rssi10 > tracemaxi10 ? rssi10 : tracemaxi10;	// защита от рассогласования значений
	* tracemax = tracemaxi10;
	return rssi10;
}

// todo: fix this
// получить значение, используемое в системе АРУ
// по абсолютной мощности е единицах дБмВт

static FLOAT_t agclevel_from_abspower10(int_fast16_t abspower10)
{
	// Обратное от computeslevel_1
	FLOAT_t powerv = revcomputeslevel_10(abspower10);	// десятичный логарифм уровня сигнала от FS (dbFS)
	// Обратное от agc_calcstrengthlog10
	FLOAT_t v = agc_rcalcstrengthlog10(powerv);
	return v;
}

/* получить значение точки перегиба АРУ в 0.1 дБмВт. INT16_MAX - отклбючено */
int_fast16_t dsp_agcfence10(void)
{
	return glob_agcfence10;
}

// ару и компрессор микрофона
// На входе уже нормированный к txlevelfenceSSB сигнал
static FLOAT_t txmikeagc(hftxpath_t * const txpath, FLOAT_t vi)
{
	const agcparams_t * const agcp = & txpath->mikeagcparams;
	if (agcp->levels.agcoff == 0)
	{
		const FLOAT_t siglevel0 = FABSF(vi);
		agcstate_t * const st = & txpath->txagcstate;

		agc_perform(st, & agcp->times, agccalcstrength_log(& agcp->levels, siglevel0));	// измеритель уровня сигнала
		const FLOAT_t gain = agccalcgain_log(& agcp->levels, agc_result_slow(st));
		vi *= gain;
	}
	if (1)
	{
		const FLOAT_t fence = 0.9;
		vi = FMAXF(FMINF(vi, fence), - fence);
	}
	return vi;
}

// Ограничитель
static FLOAT_t txmikeclip(hftxpath_t * const txpath, FLOAT_t vi)
{
	struct mikeclipparams * const mcp = & txpath->mcp;
	const FLOAT_t levelp = mcp->mickecliplevelp;
	const FLOAT_t leveln = mcp->mickeclipleveln;
	if (vi > levelp)
		vi = levelp;
	else if (vi < leveln)
		vi = leveln;
	vi *= mcp->mickeclipscale;

	return vi;
}

/* получения признака переполнения АЦП микрофонного тракта - вызывается из user mode */
uint_fast8_t dsp_getmikeadcoverflow(void)
{
    hftxpath_t * const txpath = & tx_path;
	agcstate_t * const st = & txpath->txagcstate;
	const FLOAT_t FS = txpath->mikeagcparams.levels.levelfence_ratio;	// txlevelfenceSSB
	return st->agcslowcap >= FS * db2ratio((FLOAT_t) - 1);
}

// agc ---


static void samdetector_init(amdemod_t * a)
{
	a->phsi = 0;
	a->fil_outi = 0;
	a->omegai = 0;

	//fade leveler
	a->dc = 0;
	a->dc_insert = 0;

	//sideband separation
	a->c0 [0] = (FLOAT_t) -0.328201924180698;
	a->c0 [1] = (FLOAT_t) -0.744171491539427;
    a->c0 [2] = (FLOAT_t) -0.923022915444215;
    a->c0 [3] = (FLOAT_t) -0.978490468768238;
    a->c0 [4] = (FLOAT_t) -0.994128272402075;
    a->c0 [5] = (FLOAT_t) -0.998458978159551;
    a->c0 [6] = (FLOAT_t) -0.999790306259206;

    a->c1 [0] = (FLOAT_t) -0.0991227952747244;
    a->c1 [1] = (FLOAT_t) -0.565619728761389;
    a->c1 [2] = (FLOAT_t) -0.857467122550052;
    a->c1 [3] = (FLOAT_t) -0.959123933111275;
    a->c1 [4] = (FLOAT_t) -0.988739372718090;
    a->c1 [5] = (FLOAT_t) -0.996959189310611;
    a->c1 [6] = (FLOAT_t) -0.999282492800792;
}


static void
samdetector_create(
	amdemod_t * a,
	//int run,
	//int mode,
	//int levelfade,
	int sbmode,
	//int sample_rate,
	int fmin,
	int fmax,
	FLOAT_t zeta,		// pll - damping factor; as coded, must be <=1.0
	FLOAT_t omegaN,		// pll - natural frequency
	FLOAT_t tauR,		// carrier removal time constant
	FLOAT_t tauI		// carrier insertion time constant
	)
{
	FLOAT_t g1, g2;						// pll - filter gain parameters
	FLOAT_t knorm = POWF(2, NCOFTWBITS);
	const FLOAT_t sample_rate = (FLOAT_t) ARMSAIRATE;
	//a->run = run;
	//a->mode = mode;
	//a->levelfade = levelfade;
	a->sbmode = sbmode;

	a->omegai_min = FTWAF(fmin);
	a->omegai_max = FTWAF(fmax);
	g1 = 1 - EXPF(- 2 * omegaN * zeta / sample_rate);
	g2 = - g1 + 2 * (1 - EXPF(- omegaN * zeta / sample_rate) * COSF(omegaN / sample_rate * SQRTF(1 - zeta * zeta)));

	a->g1i = g1 * knorm;	// 2^32
	a->g2i = g2 * knorm;	// 2^32

	// carrier removal
	a->mtauR = EXPF(- 1 / (sample_rate * tauR));
	a->onem_mtauR = 1 - a->mtauR;
	a->mtauI = EXPF(- 1 / (sample_rate * tauI));
	a->onem_mtauI = 1 - a->mtauI;

	samdetector_init(a);
}

#if 0
static void
flush_amd(amdemod_t * a)
{
	a->dc = 0;
	a->dc_insert = 0;
}
#endif

static FLOAT_t omega2ftw_k1; // = POWF(2, NCOFTWBITS);
#define OMEGA2FTWI(angle) ((ncoftwi_t) ((FLOAT_t) (angle) * omega2ftw_k1 / (FLOAT_t) M_TWOPI))	// angle in radians -pi..+pi to signed version of ftw_t

// Демодуляция SAM
static FLOAT_t
demodulator_SAM(
	amdemod_t * const a,
	FLOAT32P_t vp1
	)
{
	// taken from Warren PrattВґs WDSP, 2016
	// http://svn.tapr.org/repos_sdr_hpsdr/trunk/W5WC/PowerSDR_HPSDR_mRX_PS/Source/wdsp/samdetector.c

	FLOAT_t audio;	// выходной сэмпл (ненормированное значение).
	FLOAT_t corr [2];
	ncoftwi_t deti;
	ncoftwi_t del_outi;
	FLOAT_t ai, bi, aq, bq;
	FLOAT_t ai_ps, bi_ps, aq_ps, bq_ps;

	const FLOAT32P_t vco0 = getsincosf(a->phsi);
	ai = vp1.IV * vco0.QV;
	bi = vp1.IV * vco0.IV;
	aq = vp1.QV * vco0.QV;
	bq = vp1.QV * vco0.IV;

	if (a->sbmode != 0)
	{
		int j;

		a->a [0] = a->dsI;
		a->b [0] = bi;
		a->c [0] = a->dsQ;
		a->d [0] = aq;
		a->dsI = ai;
		a->dsQ = bq;

		for (j = 0; j < AMDSTAGES; ++ j)
		{
			const int k = 3 * j;
			a->a [k + 3] = a->c0 [j] * (a->a [k] - a->a [k + 5]) + a->a [k + 2];
			a->b [k + 3] = a->c1 [j] * (a->b [k] - a->b [k + 5]) + a->b [k + 2];
			a->c [k + 3] = a->c0 [j] * (a->c [k] - a->c [k + 5]) + a->c [k + 2];
			a->d [k + 3] = a->c1 [j] * (a->d [k] - a->d [k + 5]) + a->d [k + 2];
		}
		ai_ps = a->a [AMDOUT_IDX];
		bi_ps = a->b [AMDOUT_IDX];
		bq_ps = a->c [AMDOUT_IDX];
		aq_ps = a->d [AMDOUT_IDX];

		for (j = AMDOUT_IDX + 2; j > 0; j--)
		{
			a->a [j] = a->a [j - 1];
			a->b [j] = a->b [j - 1];
			a->c [j] = a->c [j - 1];
			a->d [j] = a->d [j - 1];
		}
	}
	else
	{
		ai_ps = 0;
		bi_ps = 0;
		bq_ps = 0;
		aq_ps = 0;

	}

	corr [0] = + ai + bq;
	corr [1] = - bi + aq;

	switch (a->sbmode)
	{
	default:
	case 0:	//both sidebands
		{
			audio = corr [0];
			break;
		}
	case 1:	//LSB
		{
			audio = (ai_ps - bi_ps) + (aq_ps + bq_ps);
			break;
		}
	case 2:	//USB
		{
			audio = (ai_ps + bi_ps) - (aq_ps - bq_ps);
			break;
		}
	}

	if (0/*a->levelfade*/)
	{
		a->dc = a->mtauR * a->dc + a->onem_mtauR * audio;
		a->dc_insert = a->mtauI * a->dc_insert + a->onem_mtauI * corr[0];
		audio += a->dc_insert - a->dc;
	}

	if ((corr [0] == 0) && (corr [1] == 0))
		corr [0] = 1;

	deti = OMEGA2FTWI(ATAN2F(corr [1], corr [0]));	// - M_PI .. + M_PI
	a->omegai += (a->g2i * deti) >> 32;
	if (a->omegai < a->omegai_min)
		a->omegai = a->omegai_min;
	else if (a->omegai > a->omegai_max)
		a->omegai = a->omegai_max;

	del_outi = a->fil_outi;
	a->fil_outi = (int32_t) ((a->g1i * deti) >> 32) + a->omegai;
	a->phsi += del_outi;	/* "заворот" по модулю M_TWOPI автоматически обеспечивается целочисленным переполнением */

	return audio;
}

typedef struct {
    // Настройки и состояние компрессора
    FLOAT_t threshold_db;
    FLOAT_t ratio_factor;
    FLOAT_t attack_coef;
    FLOAT_t release_coef;
    FLOAT_t makeup_linear;
    FLOAT_t envelope_db;

    // Настройки и состояние Noise Gate
    FLOAT_t gate_threshold_db;  // Будет адаптироваться автоматически
    FLOAT_t gate_range_db;
    FLOAT_t gate_attack_coef;
    FLOAT_t gate_release_coef;
    FLOAT_t gate_gain_db;

    // Переменные блока автокалибровки шума
    FLOAT_t noise_floor_est_db; // Текущая оценка уровня фонового шума
    FLOAT_t auto_cal_speed_up;  // Скорость подстройки вверх (медленно)
    FLOAT_t auto_cal_speed_dn;  // Скорость подстройки вниз (быстро)
    FLOAT_t gate_safety_margin; // Запас над уровнем шума (например, +6.0f дБ)
} HF_SpeechProcessor_t;

static HF_SpeechProcessor_t tx_proc;

/**
 * Инициализация комплексного речевого процессора передатчика
 */
void HF_SpeechProcessor_Init(FLOAT_t sample_rate,
                             FLOAT_t comp_threshold_db, FLOAT_t comp_ratio,
                             FLOAT_t comp_attack_ms, FLOAT_t comp_release_ms, FLOAT_t comp_makeup_db,
                             FLOAT_t gate_range_db, FLOAT_t gate_attack_ms, FLOAT_t gate_release_ms)
{
    // Инициализация компрессора
    tx_proc.threshold_db  = comp_threshold_db;
    tx_proc.ratio_factor  = (1.0f / comp_ratio) - 1.0f;
    tx_proc.attack_coef   = EXPF(-1.0f / (sample_rate * (comp_attack_ms / 1000.0f)));
    tx_proc.release_coef  = EXPF(-1.0f / (sample_rate * (comp_release_ms / 1000.0f)));
    tx_proc.makeup_linear = POWF(10.0f, comp_makeup_db / 20.0f);
    tx_proc.envelope_db   = -100.0f;

    // Инициализация Noise Gate
    tx_proc.gate_range_db     = gate_range_db;
    tx_proc.gate_attack_coef  = EXPF(-1.0f / (sample_rate * (gate_attack_ms / 1000.0f)));
    tx_proc.gate_release_coef = EXPF(-1.0f / (sample_rate * (gate_release_ms / 1000.0f)));
    tx_proc.gate_gain_db      = gate_range_db;

    // Параметры автоматического детектора шума
    tx_proc.noise_floor_est_db = -50.0f; // Начальное предположение (средний шум)
    tx_proc.gate_threshold_db  = -44.0f; // Шум + запас
    tx_proc.gate_safety_margin = 6.0f;   // Порог открытия ставится на 6 дБ выше шума

    // Коэффициенты фильтра адаптации (постоянные времени ~1..2 секунды)
    tx_proc.auto_cal_speed_up = EXPF(-1.0f / (sample_rate * 2.0f)); // Медленный подъем (чтобы речь не сбивала)
    tx_proc.auto_cal_speed_dn = EXPF(-1.0f / (sample_rate * 0.5f)); // Быстрый спуск к реальному дну шума
}

/**
 * Адаптивный речевой процессор (Sample-by-sample)
 */
FLOAT_t HF_SpeechProcessor_Process(FLOAT_t in_sample)
{
    // 1. Измерение модуля мгновенной амплитуды
    FLOAT_t abs_sample = FABSF(in_sample);
    if (abs_sample < 1e-5f) {
        abs_sample = 1e-5f;
    }

    // 2. Расчет уровня сигнала в дБ
    FLOAT_t input_db = 20.0f * LOG10F(abs_sample);

    // 3. Фильтрация логарифмической огибающей основного сигнала
    if (input_db > tx_proc.envelope_db) {
        tx_proc.envelope_db = tx_proc.attack_coef * tx_proc.envelope_db +
                              (1.0f - tx_proc.attack_coef) * input_db;
    } else {
        tx_proc.envelope_db = tx_proc.release_coef * tx_proc.envelope_db +
                              (1.0f - tx_proc.release_coef) * input_db;
    }

    // =========================================================================
    // БЛОК АВТОМАТИЧЕСКОЙ КАЛИБРОВКИ ШУМА (BACKGROUND NOISE TRACKER)
    // =========================================================================
    // Детектор «минимума»: если текущая огибающая ниже нашей оценки шума,
    // значит мы нашли реальную паузу, и оценка быстро падает вниз.
    // Если огибающая выше — оценка медленно дрейфует вверх на случай, если шум в шеке вырос.
    if (tx_proc.envelope_db < tx_proc.noise_floor_est_db) {
        tx_proc.noise_floor_est_db = tx_proc.auto_cal_speed_dn * tx_proc.noise_floor_est_db +
                                     (1 - tx_proc.auto_cal_speed_dn) * tx_proc.envelope_db;
    } else {
        tx_proc.noise_floor_est_db = tx_proc.auto_cal_speed_up * tx_proc.noise_floor_est_db +
                                     (1 - tx_proc.auto_cal_speed_up) * tx_proc.envelope_db;
    }

    // Ограничиваем разумные пределы шума (чтобы при полной тишине гейт не ушел в ноль)
    if (tx_proc.noise_floor_est_db < -70.0f) {
        tx_proc.noise_floor_est_db = -70.0f;
    }

    // Автоматический пересчет порога открытия: уровень шума + гистерезис (запас безопасности)
    tx_proc.gate_threshold_db = tx_proc.noise_floor_est_db + tx_proc.gate_safety_margin;

    // =========================================================================
    // БЛОК 1: LOGIC NOISE GATE (DOWNWARD EXPANDER)
    // =========================================================================
    FLOAT_t target_gate_gain_db = 0;

    if (tx_proc.envelope_db < tx_proc.gate_threshold_db) {
        // Сигнал ниже динамического порога шума — мягко экспандируем (2:1)
        target_gate_gain_db = (tx_proc.envelope_db - tx_proc.gate_threshold_db) * 2.0f;
        if (target_gate_gain_db < tx_proc.gate_range_db) {
            target_gate_gain_db = tx_proc.gate_range_db;
        }
    } else {
        target_gate_gain_db = 0.0f; // Гейт полностью открыт для полезной речи
    }

    // Сглаживание траектории коэффициента гейта (исключение щелчков в эфире)
    if (target_gate_gain_db > tx_proc.gate_gain_db) {
        tx_proc.gate_gain_db = tx_proc.gate_attack_coef * tx_proc.gate_gain_db +
                               (1 - tx_proc.gate_attack_coef) * target_gate_gain_db;
    } else {
        tx_proc.gate_gain_db = tx_proc.gate_release_coef * tx_proc.gate_gain_db +
                               (1 - tx_proc.gate_release_coef) * target_gate_gain_db;
    }

    FLOAT_t gate_gain_linear = POWF(10, tx_proc.gate_gain_db / 20);
    FLOAT_t gated_sample = in_sample * gate_gain_linear;

    // =========================================================================
    // БЛОК 2: SPEECH COMPRESSOR & MAKEUP GAIN
    // =========================================================================
    FLOAT_t gain_reduction_db = 0.0f;

    if (tx_proc.envelope_db > tx_proc.threshold_db) {
        gain_reduction_db = tx_proc.ratio_factor * (tx_proc.envelope_db - tx_proc.threshold_db);
    }

    FLOAT_t comp_gain_linear = POWF(10.0f, gain_reduction_db / 20.0f);
    FLOAT_t out_sample = gated_sample * (comp_gain_linear * tx_proc.makeup_linear);

    return out_sample;
}


/**
 * Инициализация звукового тракта передачи (вызывается один раз при старте трансивера)
 */
void TX_Audio_System_Init(void)
{
    // Предположим, частота дискретизации нашего DSP-тракта составляет 16 кГц
    const FLOAT_t AUDIO_SAMPLE_RATE = dsp_get_sampleratetx();

    /*
      Параметры инициализации речевого процессора для КВ-трансивера:
      -------------------------------------------------------------------------
      1. AUDIO_SAMPLE_RATE  = 16000.0f  (Частота дискретизации, Гц)
      2. comp_threshold_db  = -20.0f    (Порог компрессии: -20 дБ от полной шкалы)
      3. comp_ratio         = 4.0f      (Степень сжатия 4:1 — классика для плотной речи)
      4. comp_attack_ms     = 2.0f      (Атака компрессора 2 мс — мгновенный перехват пиков)
      5. comp_release_ms    = 100.0f    (Восстановление 100 мс — сглаживание по слогам)
      6. comp_makeup_db     = 10.0f     (Makeup Gain +10 дБ — жестко поднимаем среднюю мощность)
      7. gate_range_db      = -18.0f    (Паузы приглушаем на 18 дБ — шум УМ полностью уйдет)
      8. gate_attack_ms     = 1.5f      (Атака гейта 1.5 мс — открытие без пропуска первой буквы)
      9. gate_release_ms    = 200.0f    (Отпускание гейта 200 мс — плавное закрытие в паузах)
    */
    HF_SpeechProcessor_Init(
        AUDIO_SAMPLE_RATE,
        -20.0f, 4.0f, 2.0f, 100.0f, 10.0f, // Параметры компрессора
        -18.0f, 1.5f, 200.0f               // Параметры Noise Gate
    );

    // Дополнительная инициализация аппаратных блоков (кодек, прерывания)...
}

/**
 * Пример обработчика прерывания АЦП / Аудио-кодека (вызывается на каждый сэмпл)
 * Входные данные от кодека обычно приходят в формате целых чисел (например, int16_t или int32_t)
 */
//void  AUDIO_Codec_Tx_IRQHandler(void)
//{
//    // 1. Получаем «сырой» отсчет из входного буфера кодека/АЦП (например, 16-битный с микрофона)
//    int16_t raw_mic_sample = AUDIO_Get_Mic_Sample();
//
//    // 2. Нормализуем значение в масштаб FLOAT_t [-1.0f ... +1.0f], требуемый для DSP
//    FLOAT_t dsp_input = (FLOAT_t)raw_mic_sample / 32768.0f;
//
//    // 3. Выполняем сквозную обработку (Адаптивный Noise Gate + Компрессия + Makeup)
//    // Функция выполнится максимально быстро благодаря макросам из dspdefines.h
//    FLOAT_t dsp_output = HF_SpeechProcessor_Process(dsp_input);
//
//    // 4. Переводим обработанный сигнал обратно в целочисленный формат для ЦАП / Модулятора
//    // Включаем жесткое ограничение (Clipping), чтобы не допустить переполнения сетки int16_t
//    FLOAT_t scaled_output = dsp_output * 32767.0f;
//
//    if (scaled_output > 32767.0f)  scaled_output = 32767.0f;
//    if (scaled_output < -32768.0f) scaled_output = -32768.0f;
//
//    int16_t tx_output_sample = (int16_t)scaled_output;
//
//    // 5. Отправляем готовый сэмпл в тракт формирования SSB/AM или напрямую в ЦАП передатчика
//    AUDIO_Send_To_Modulator(tx_output_sample);
//}

static FLOAT_t mixsamples(FLOAT_t s1, FLOAT_t s2, FLOAT_t s1volume)
{
	const FLOAT_t s2volume = 1 - s1volume;
	return s1 * s1volume + s2 * s2volume;
}

/* Значения 0..1 */

static FLOAT_t sidetonevolume = 0; //(glob_sidetonelevel / (FLOAT_t) 100);

static FLOAT_t subtonevolume = 0; //(glob_subtonelevel / (FLOAT_t) 100);

// Здесь значение выборки в диапазоне, допустимом для кодека
static FLOAT_t injectsidetone(FLOAT_t v, FLOAT_t sdtn)
{
	if (uacoutplayer || btaudioplayer)
		return sdtn;
	return mixsamples(sdtn, v, sidetonevolume);
//	const FLOAT_t mainvolumerx = 1 - sidetonevolume;
//	return v * mainvolumerx + sdtn * sidetonevolume;
}

// sdtn, moni: значение выборки в диапазоне, допустимом для кодека
// shape: 0..1: 0 - monitor, 1 - sidetone
static FLOAT_t mixmonitor(FLOAT_t shape, FLOAT_t sdtn, FLOAT_t moni)
{
	if (uacoutplayer || btaudioplayer)
		return moni;
	return mixsamples(sdtn, moni * (int) glob_moniflag, shape);
//	return sdtn * shape + moni * glob_moniflag * (1 - shape);
}

// Здесь значение выборки в диапазоне, допустимом для кодека
static FLOAT_t injectsubtone(FLOAT_t v, FLOAT_t ctcss)
{
	return mixsamples(ctcss, v, subtonevolume);
//	const FLOAT_t mainvolumetx = 1 - subtonevolume;
//	return v * mainvolumetx + ctcss * subtonevolume;
}

// Поддержка генерации белого шума
static uint_fast32_t local_random(uint_fast32_t num)
{

	static uint_fast32_t rand_val = UINT32_C(123456);

	if (rand_val & UINT32_C(0x80000000))
		rand_val = (rand_val << 1);
	else	
		rand_val = (rand_val << 1) ^ UINT32_C(0x201051);

	return (rand_val % num);
}

// генератор шума для настройки
static FLOAT_t get_noisefloat(void)
{
	const uint_fast32_t middle = UINT32_MAX / 2;
	// Формирование значения выборки
	return ((int32_t) local_random(middle * 2) - (int32_t) middle) / (FLOAT_t) middle;
}

/* При необходимости добавить в самопрослушивание пердаваемый SSB сигнал */
static void monimux(
	uint_fast8_t dspmode,
	FLOAT32P_t * moni,		/* здесь может быть пара сэмплов от USB */
	const FLOAT_t * ssbtx
	)
{
	if (isdspmoderx(dspmode))
		return;
	switch (dspmode)
	{
	case DSPCTL_MODE_TX_DIGI:
	case DSPCTL_MODE_TX_SSB:
	case DSPCTL_MODE_TX_AM:
	case DSPCTL_MODE_TX_NFM:
	case DSPCTL_MODE_TX_FREEDV:
		if (glob_txaudio != BOARD_TXAUDIO_USB && glob_txaudio != BOARD_TXAUDIO_BT && ! istxreplacedusbactive() && ! istxreplacedbtactive())
		{
			moni->IV = * ssbtx;
			moni->QV = * ssbtx;
		}
		moni->IV = * ssbtx;
		moni->QV = * ssbtx;
		break;

	case DSPCTL_MODE_TX_RTTY:
	default:
		break;
	}
}

// VOX detector и разрядная цепь
// Поддержка работы VOX
static void voxmeasure(FLOAT_t v)
{
	const FLOAT_t vi0f = FABSF(v);
	charge2(& mikeinlevel, vi0f, (mikeinlevel < vi0f) ? VOXCHARGE : VOXDISCHARGE);
}

// return audio sample in range [- 1.. + 1]
static FLOAT_t mikeinmux(
	hftxpath_t * const txpath,
	uint_fast8_t dspmode,
	FLOAT32P_t * moni
	)
{
	const uint_fast8_t digitx = (dspmode == DSPCTL_MODE_TX_DIGI);
	const FLOAT_t txlevelXXX = (digitx || istxreplacedusbactive() || istxreplacedbtactive()) ? txlevelfenceDIGI : txlevelfenceSSB;
	const FLOAT32P_t vi0airpmike = getsampmlemike2();	// с микрофона (или 0, если ещё не запустился) */
	const FLOAT32P_t vi0pairusb = getsampmleusb2();	// с usb (или 0, если ещё не запустился) */
	const FLOAT32P_t vi0pairbt = getsampmlebt2();	// с BT (или 0, если ещё не запустился) */

	// Цепочка обработки сигнала с микрофона - работает всегда
	FLOAT_t vi0fmike = vi0airpmike.IV;
	vi0fmike = txmikeagc(txpath, vi0fmike * txlevelXXX);	// АРУ
	if (glob_mikecomp)
	{
		vi0fmike = HF_SpeechProcessor_Process(vi0fmike);				// компрессор
	}
	else
	{
		vi0fmike = txmikeclip(txpath, vi0fmike);				// Ограничитель
	}
#if WITHREVERB
	vi0fmike = audio_reverb_calc(vi0fmike);				// Ревербератор
#endif /* WITHREVERB */
#if WITHCOMPRESSOR
	vi0fmike = audio_compressor_calc(vi0fmike);		// Компрессор
#endif /* WITHCOMPRESSOR */
	if (1)
	{
		const FLOAT_t fence = 0.9;
		vi0fmike = FMAXF(FMINF(vi0fmike, fence), - fence);
	}

	voxmeasure(vi0fmike);	// Поддержка работы VOX

	switch (dspmode)
	{
	case DSPCTL_MODE_TX_BPSK:
		return txlevelfenceBPSK;	// постоянная составляющая с максимальным уровнем
	case DSPCTL_MODE_TX_RTTY:
		return txlevelfenceBPSK;

	case DSPCTL_MODE_TX_CW:
		return txlevelfenceCW;	// постоянная составляющая с максимальным уровнем

	case DSPCTL_MODE_TX_DIGI:
	case DSPCTL_MODE_TX_SSB:
	case DSPCTL_MODE_TX_AM:
	case DSPCTL_MODE_TX_NFM:
	case DSPCTL_MODE_TX_FREEDV:
		switch (glob_txaudio)
		{
		default:
			// источник - LINE IN
		case BOARD_TXAUDIO_LINE:
		case BOARD_TXAUDIO_MIKE:
			if (istxreplacedusbactive())
				goto txfromusb;
			if (istxreplacedbtactive())
				goto txfrombt;
			//vi0fmike = get_rout();		// Тест - синусоида 700 герц амплитуы (-1..+1)
			// источник - микрофон
			moni->IV = vi0fmike;
			moni->QV = vi0fmike;
			return vi0fmike;

		case BOARD_TXAUDIO_USB:
			txfromusb:
			// источник - USB
			moni->IV = vi0pairusb.IV;
			moni->QV = vi0pairusb.QV;
			return vi0pairusb.IV * txlevelXXX;

		case BOARD_TXAUDIO_BT:
			txfrombt:
			// источник - BT
			moni->IV = vi0pairbt.IV;
			moni->QV = vi0pairbt.QV;
			return vi0pairbt.IV * txlevelXXX;

		case BOARD_TXAUDIO_NOISE:
			// источник - шум
			return get_noisefloat() * txlevelXXX;	// шум

		case BOARD_TXAUDIO_2TONE:
			// источник - двухтоновый сигнал
			return get_dualtonefloat() * txlevelXXX;		// источник сигнала - двухтональный генератор для настройки

		case BOARD_TXAUDIO_2T02k:
			// источник - двухтоновый сигнал
			return get_dualtonefloat02k() * txlevelXXX;		// источник сигнала - двухтональный генератор для настройки

		case BOARD_TXAUDIO_1TONE:
			// источник - синусоидальный сигнал
			return get_singletonefloat() * txlevelXXX;

		case BOARD_TXAUDIO_MUTE:
			return 0;
		}

	default:
		// В режиме приёма или bypass ничего не делаем.
		if (uacoutplayer)
		{
			* moni = vi0pairusb;
		}
		else if (btaudioplayer)
		{
			* moni = vi0pairbt;
		}
		else
		{
			moni->IV = 0;
			moni->QV = 0;
		}
		return 0;
	}
}

/* получить I/Q пару для передачи в up-converter */
static FLOAT32P_t baseband_modulator(
	hftxpath_t * const txpath,
	FLOAT_t vi,
	uint_fast8_t dspmode,
	int32_t * deltanfm
	)
{
	const FLOAT_t shape = shapeTXEnvelopStep(txpath);	// 0..1 - огибающая
	switch (dspmode)
	{
	default:
		{
			* deltanfm = 0;
			const FLOAT32P_t vfb = { { 0, 0 } };
			// В режиме приёма ничего не делаем.
			return vfb;
		}

	case DSPCTL_MODE_TX_BPSK:
		{
			* deltanfm = 0;
			FLOAT32P_t vfb;
			dsp_ofdm_tx_process_sample(& txpath->ofdm_tx, & vfb.IV, & vfb.QV);
			return vfb;
		}

	#if WITHMODEM
	case DSPCTL_MODE_TX_BPSK:
		{
			* deltanfm = 0;
				// высокоскоростной модем. Фильтр baseband на выходе не нужен
				const int txb = modem_get_tx_b(getTxShapeNotComplete());
		#if WITHMODEMIQLOOPBACK
				const int_fast32_t ph = (1 - txb * 2);
				const FLOAT32P_t iq = { { ph, ph } };
				modem_demod_iq(iq);	// debug loopback
		#endif /* WITHMODEMIQLOOPBACK */
				const int vv = txb ? 0 : - 1;	// txiq[63] управляет инверсией сигнала переж АЦП
				const FLOAT32P_t iqr = { { vv, vv } };
				return iqr;

		}
		{
			// add done inside processafadcsampleiq
			const FLOAT32P_t vfb = scalepair(modem_get_tx_iq(getTxShapeNotComplete()), txlevelfenceBPSK * shape);
		#if WITHMODEMIQLOOPBACK
				modem_demod_iq(vfb);	// debug loopback
		#endif /* WITHMODEMIQLOOPBACK */
			return vfb;
		}
	#endif /* WITHMODEM */

	case DSPCTL_MODE_TX_CW:
	case DSPCTL_MODE_TX_DIGI:
	case DSPCTL_MODE_TX_SSB:
	case DSPCTL_MODE_TX_FREEDV:
		{
			* deltanfm = 0;
			// vi - audio sample in range [- txlevelfence.. + txlevelfence]
			const FLOAT32P_t vfb = scalepair(get_float_aflotx_delta(txpath, 0), vi * shape);
			return vfb;
		}
	case DSPCTL_MODE_TX_RTTY:
		{
			* deltanfm = 0;
			FLOAT32P_t vfb;
			dsp_rtty_tx_process_sample(& txpath->rtty_tx, & vfb.IV, & vfb.QV);
			return vfb;
		}
	case DSPCTL_MODE_TX_AM:
		{
			* deltanfm = 0;
			// vi - audio sample in range [- txlevelfenceSSB.. + txlevelfenceSSB]
			// input range: of vi: (- IFDACMAXVAL) .. (+ IFDACMAXVAL)
			const FLOAT_t peak = amcarrierHALF + vi * amshapesignalHALF;
			const FLOAT32P_t vfb = scalepair(get_float_aflotx_delta(txpath, 0), peak * shape);
			return vfb;
		}

	case DSPCTL_MODE_TX_NFM:
		{
			// vi - audio sample in range [- txlevelfence.. + txlevelfence]
#if 1
			* deltanfm = 0;//nfmftw(glob_fmdeviation * vi / txlevelfenceSSB);
			const int32_t deltaftw = (int64_t) (int32_t) txpath->gnfmdeviationftw * vi / txlevelfenceSSB;	// Учитывается нормирование источника звука
#else
			* deltanfm = glob_fmdeviation * 100 * vi;
			const int32_t deltaftw = 0;//(int64_t) (int32_t) gnfmdeviationftw * vi / txlevelfenceSSB;	// Учитывается нормирование источника звука
#endif
			const FLOAT32P_t vfb = scalepair(get_float_aflotx_delta(txpath, deltaftw), txlevelfenceNFM * shape);
			return vfb;
		}
	}
}

//
// Todo: Use FLT_EPSILON (DBL_EPSILON)
// See also: https://randomascii.wordpress.com/2012/02/25/comparing-floating-point-numbers-2012-edition/
#if 0

// http://www.vcl.salk.edu/~micah/FM/FM.html micah@salk.edu
// To make the code faster you can change the ATAN2F to the following:

// Fast approximate arctan2 code posted by Jim Shima
static FLOAT_t arctan2(FLOAT_t y, FLOAT_t x)
{
	FLOAT_t angle;
	//const float abs_y = y >= 0 ? y : - y;
	const FLOAT_t abs_y = FABSF(y);
	if (x >= 0)
	{
		const FLOAT_t r = (x - abs_y) / (x + abs_y + 1e-40f); // add 1e-40 to prevent 0/0 condition
		angle = (FLOAT_t) 0.1963 * r * r * r - (FLOAT_t) 0.9817 * r + (FLOAT_t) M_PI_4;
	} else {
		const float r = (x + abs_y) / (abs_y - x);
		angle = (FLOAT_t) 0.1963 * r * r * r - (FLOAT_t) 0.9817 * r + 3 * (FLOAT_t) M_PI_4;
	}
	if (y < 0) 
		return - angle;     // negate if in quad III or IV
	else 
		return angle;
}
#endif

///////////////////
/// AI-generated

/* Squelch threshold configuration constants */
#define SQUELCH_OPEN_NUM      45
#define SQUELCH_CLOSE_NUM     30
#define SQUELCH_DENOM         100

/* DCS Configuration constants */
#define DCS_PHASE_MAX         1000
#define DCS_PHASE_STEP         126
#define DCS_BITS_COUNT          23

/**
 * PLL Initialization
 */
static void nfm_pll_init(nfm_pll_t *pll, FLOAT_t sample_rate, FLOAT_t bandwidth) {
    pll->phase = 0;
    pll->freq = 0;
    pll->lock_avg = 0;

    FLOAT_t omega = (2 * M_PI * bandwidth) / sample_rate;
    FLOAT_t zeta = M_SQRT1_2;

    FLOAT_t d = 1 + 2 * zeta * omega + omega * omega;
    pll->kp = (2 * zeta * omega) / d;
    pll->ki = (omega * omega) / d;
}

/**
 * Single sample processing of IQ quadrature and PLL NFM demodulation
 * @return    - Demodulated audio sample value (radians per sample)
 */
static FLOAT_t nfm_pll_process_sample(nfm_pll_t *pll, FLOAT_t I, FLOAT_t Q) {
    FLOAT_t mag = SQRTF(I * I + Q * Q);

    if (mag < (FLOAT_t) 1 / 1000000) {
        pll->lock_avg = (pll->lock_avg * 99) / 100;
        return 0;
    }

    I = I / mag;
    Q = Q / mag;

    FLOAT_t sin_nco = SINF(pll->phase);
    FLOAT_t cos_nco = COSF(pll->phase);

    FLOAT_t phase_error = Q * cos_nco - I * sin_nco;
    FLOAT_t lock_indicator = I * cos_nco + Q * sin_nco;

    pll->freq = pll->freq + pll->ki * phase_error;
    FLOAT_t frequency_deviation = pll->freq + pll->kp * phase_error;

    pll->phase = pll->phase + frequency_deviation;

    if (pll->phase > M_PI) {
        pll->phase = pll->phase - 2 * M_PI;
    } else if (pll->phase < -M_PI) {
        pll->phase = pll->phase + 2 * M_PI;
    }

    pll->lock_avg = (pll->lock_avg * 995) / 1000 + (lock_indicator * 5) / 1000;

    return frequency_deviation;
}

/**
 * De-emphasis Filter Initialization
 */
static void nfm_deemph_init(nfm_deemph_t *filter, FLOAT_t sample_rate) {
    filter->x1 = 0;
    filter->y1 = 0;

    FLOAT_t tau = (FLOAT_t)750 / 1000000;	// 750 uS
    FLOAT_t alpha = 2 * tau * sample_rate;
    FLOAT_t denom = 1 + alpha;

    filter->b0 = 1 / denom;
    filter->b1 = 1 / denom;
    filter->a1 = (1 - alpha) / denom;
    filter->denom = denom;
}

/**
 * Single sample processing through De-emphasis filter
 */
static FLOAT_t nfm_deemph_process_sample(nfm_deemph_t *filter, FLOAT_t in) {
    FLOAT_t out = filter->b0 * in + filter->b1 * filter->x1 - filter->a1 * filter->y1;
    filter->x1 = in;
    filter->y1 = out;
    return out * filter->denom;
}

/**
 * CTCSS and DCS Shared CIC Decimator Initialization
 */
static void ctcss_decimator_init(ctcss_cic_t *dec) {
    dec->integrator1 = 0;
    dec->integrator2 = 0;
    dec->comb1_delay = 0;
    dec->comb2_delay = 0;
    dec->decimation_counter = 0;
}

/**
 * CTCSS Goertzel Detector Initialization for Decimation M=45
 */
static void ctcss_detector_init(ctcss_goertzel_t *det, uint32_t target_freq_x10, uint32_t block_size, FLOAT_t sample_rate) {
    det->q0 = 0;
    det->q1 = 0;
    det->q2 = 0;
    det->count = 0;
    det->block_size = block_size;

    FLOAT_t k = (FLOAT_t)(1) / 2 + (FLOAT_t)((block_size * target_freq_x10 * 45) / (sample_rate * 10));
    FLOAT_t omega = (2 * M_PI * k) / block_size;
    det->coeff = 2 * COSF(omega);
}

/**
 * Standard 23-bit Golay (23,12) cyclic redundancy check for DCS
 */
static uint8_t dcs_validate_golay(uint32_t word) {
    uint32_t c = word & 0x7FFFFF;
    for (uint8_t i = 0; i < 12; i++) {
        if (c & 0x400000) {
            c = c ^ 0xC65;
        }
        c = c << 1;
    }
    return (c == 0);
}

/**
 * Extracts the 9-bit actual octal code from the verified 23-bit DCS word
 */
static uint16_t dcs_extract_code(uint32_t word) {
    uint16_t raw_bits = (uint16_t)((word >> 11) & 0x1FF);
    uint16_t octal = 0;
    octal = octal + ((raw_bits >> 0) & 7);
    octal = octal + (((raw_bits >> 3) & 7) * 10);
    octal = octal + (((raw_bits >> 6) & 7) * 100);
    return octal;
}

/**
 * Forcibly resets the internal states of the specified context self
 */
static void ctcss_detector_reset(nfm_rx_t *self) {
    ctcss_decimator_init(&self->cic_decimator);

    self->ctcss_det.q0 = 0;
    self->ctcss_det.q1 = 0;
    self->ctcss_det.q2 = 0;
    self->ctcss_det.count = 0;

    self->dcs_det.dcs_integrator = 0;
    self->dcs_det.phase_accumulator = 0;
    self->dcs_det.bit_buffer = 0;
    self->dcs_det.prev_sample = 0;

    self->ctcss_squelch_open = 0;
    self->dcs_squelch_open = 0;

    /* FIX: Clear de-emphasis delay lines to instantly recover from any NaN state */
    self->audio_filter.x1 = 0;
    self->audio_filter.y1 = 0;
}

/**
 * Checks if the NFM carrier is captured by the PLL loop using hysteresis
 */
static uint8_t is_nfm_carrier_present(nfm_rx_t *self) {
    FLOAT_t threshold;

    if (self->ctcss_squelch_open || self->dcs_squelch_open) {
        threshold = (FLOAT_t)SQUELCH_CLOSE_NUM / SQUELCH_DENOM;
        if (self->demodulator.lock_avg > threshold) return 1;
    } else {
        threshold = (FLOAT_t)SQUELCH_OPEN_NUM / SQUELCH_DENOM;
        if (self->demodulator.lock_avg > threshold) return 1;
    }

    return 0;
}

/**
 * Processes a single 1000 Hz sample through the Goertzel algorithm
 */
static void process_ctcss_detector_sample(nfm_rx_t *self, FLOAT_t sample) {
    self->ctcss_det.q0 = self->ctcss_det.coeff * self->ctcss_det.q1 - self->ctcss_det.q2 + sample;
    self->ctcss_det.q2 = self->ctcss_det.q1;
    self->ctcss_det.q1 = self->ctcss_det.q0;

    self->ctcss_det.count = self->ctcss_det.count + 1;

    if (self->ctcss_det.count >= self->ctcss_det.block_size) {
        self->ctcss_det.count = 0;

        FLOAT_t magnitude_sq = self->ctcss_det.q1 * self->ctcss_det.q1 +
                               self->ctcss_det.q2 * self->ctcss_det.q2 -
                               self->ctcss_det.coeff * self->ctcss_det.q1 * self->ctcss_det.q2;

        FLOAT_t threshold = (FLOAT_t)5 / 10000;

        if (magnitude_sq > threshold) {
            self->ctcss_squelch_open = 1;
        } else {
            self->ctcss_squelch_open = 0;
        }

        self->ctcss_det.q0 = 0;
        self->ctcss_det.q1 = 0;
        self->ctcss_det.q2 = 0;
    }
}

/**
 * Processes a single decimated sample through the internal NCO DCS loop
 */
static void process_dcs_sample(nfm_rx_t *self, FLOAT_t sample) {
    if ((sample > 0 && self->dcs_det.prev_sample <= 0) || (sample <= 0 && self->dcs_det.prev_sample > 0)) {
        self->dcs_det.phase_accumulator = 0;
    }
    self->dcs_det.prev_sample = sample;

    self->dcs_det.dcs_integrator = self->dcs_det.dcs_integrator + sample;
    self->dcs_det.phase_accumulator = self->dcs_det.phase_accumulator + DCS_PHASE_STEP;

    if (self->dcs_det.phase_accumulator >= DCS_PHASE_MAX) {
        self->dcs_det.phase_accumulator = self->dcs_det.phase_accumulator - DCS_PHASE_MAX;

        uint8_t current_bit = 0;
        if (self->dcs_det.dcs_integrator > 0) {
            current_bit = 1;
        }
        self->dcs_det.dcs_integrator = 0;

        self->dcs_det.bit_buffer = ((self->dcs_det.bit_buffer << 1) | current_bit) & 0x7FFFFF;

        uint32_t test_word = self->dcs_det.bit_buffer;
        for (uint8_t shift = 0; shift < DCS_BITS_COUNT; shift++) {
            if (dcs_validate_golay(test_word)) {
                uint16_t detected_code = dcs_extract_code(test_word);

                if (detected_code == self->dcs_target_code) {
                    self->dcs_squelch_open = 1;
                    return;
                }
            }
            uint32_t bit22 = (test_word >> 22) & 1;
            test_word = ((test_word << 1) | bit22) & 0x7FFFFF;
        }
    }
}

/**
 * Pushes a single 48 kHz audio sample into the self-specific decimation chain
 */
static void push_to_ctcss_decimator(nfm_rx_t *self, FLOAT_t raw_audio) {
    self->cic_decimator.integrator1 = self->cic_decimator.integrator1 + raw_audio;
    self->cic_decimator.integrator2 = self->cic_decimator.integrator2 + self->cic_decimator.integrator1;

    self->cic_decimator.decimation_counter = self->cic_decimator.decimation_counter + 1;

    if (self->cic_decimator.decimation_counter >= 45) {
        self->cic_decimator.decimation_counter = 0;

        FLOAT_t comb1_out = self->cic_decimator.integrator2 - self->cic_decimator.comb1_delay;
        self->cic_decimator.comb1_delay = self->cic_decimator.integrator2;

        FLOAT_t comb2_out = comb1_out - self->cic_decimator.comb2_delay;
        self->cic_decimator.comb2_delay = comb1_out;

        FLOAT_t decimated_sample = comb2_out / 2025;

        process_ctcss_detector_sample(self, decimated_sample);
        process_dcs_sample(self, decimated_sample);
    }
}

/**
 * Main object-oriented entrance point for NFM RX stream execution
 * @param pathi Context index: 0 for Main RX track, 1 for Sub RX track
 */
static FLOAT_t hftrx_nfm_rx_process_sample(nfm_rx_t * const self, FLOAT_t sample_i, FLOAT_t sample_q) {

    /* 1. Demodulate complex IQ into frequency deviation */
    FLOAT_t raw_audio = nfm_pll_process_sample(&self->demodulator, sample_i, sample_q);

    /* 2. Process carrier gating and low frequency signaling tracking paths */
    if (is_nfm_carrier_present(self)) {
        push_to_ctcss_decimator(self, raw_audio);
    } else {
        ctcss_detector_reset(self);
    }

    /* 3. Apply standard de-emphasis response curve mapping */
    FLOAT_t voice_audio = nfm_deemph_process_sample(&self->audio_filter, raw_audio);
    return raw_audio;
    /* 4. Output normalized to 1.5x matching deviation criteria levels */
    return (voice_audio * 3) / 2;
}


/**
 * Path-specific object parameter dynamic initialization
 * Performs state clearing and loads calibrated constants into structural fields.
 */
static void hftrx_nfm_path_init(nfm_rx_t * const self, FLOAT_t sample_rate, FLOAT_t bandwidth, uint32_t target_ctcss_x10, uint16_t target_dcs) {

    /* Clear and prepare tracking oscillators and filters */
    nfm_pll_init(&self->demodulator, sample_rate, bandwidth);
    nfm_deemph_init(&self->audio_filter, sample_rate);
    ctcss_decimator_init(&self->cic_decimator);

    /* Pre-calculate Goertzel coefficients matching strict M=45 sampling constraints */
    ctcss_detector_init(&self->ctcss_det, target_ctcss_x10, 160, sample_rate);

    /* Map digital DCS configuration values */
    self->dcs_target_code = target_dcs;
    self->dcs_det.dcs_integrator = 0;
    self->dcs_det.phase_accumulator = 0;
    self->dcs_det.bit_buffer = 0;
    self->dcs_det.prev_sample = 0;

    /* Enforce safe start gate positions */
    self->ctcss_squelch_open = 0;
    self->dcs_squelch_open = 0;
}

/**
 * Global self settings integration bridge
 * Fetches the current hardware configuration for the specified track index
 * and maps system parameters directly into the object-oriented NFM workspace.
 * @param pathi Context index: 0 for Main RX track, 1 for Sub RX track
 */
static void hftrx_nfm_path_update_from_global(nfm_rx_t * const self) {
    /*
     * Base sample rate for internal NFM demodulator processing.
     * Fixed at 48000 Hz according to transceiver hardware configuration criteria.
     */
    FLOAT_t base_sample_rate = ARMSAIRATE;

    /*
     * Target IF/Audio bandwidth for Narrowband FM.
     * Nominally 4000 Hz or 5000 Hz based on standard channel separation grids.
     */
    FLOAT_t target_bandwidth = 4000;

    /*
     * Fetching properties from global structures.
     * Replace 'global_submode_settings' with the exact structure instance
     * or macro used in your hftrx hardware profile layout (e.g., matching the current pathi).
     */
    uint32_t current_ctcss_x10 = 885; /* Example fallback: default to 88.5 Hz if unset */
    uint16_t current_dcs_code = 23;   /* Example fallback: default to DCS 023 if unset */

    /*
     * Context check: dynamic re-mapping can be implemented here
     * to pull configuration matching Main RX (pathi == 0) or Sub RX (pathi == 1).
     *
     * Example of hftrx-like abstraction integration:
     * current_ctcss_x10 = global_rx_channels[pathi].ctcss_freq_x10;
     * current_dcs_code   = global_rx_channels[pathi].dcs_octal_code;
     */

    /* Trigger object-oriented track engine workspace reinitialization */
    hftrx_nfm_path_init(self, base_sample_rate, target_bandwidth, current_ctcss_x10, current_dcs_code);
}

////////////
/// WNB
///

static FLOAT_t wnb_maxv = 1;
static FLOAT_t wnb_minv = - 1;

static void setNBfence(int dB)
{
	const FLOAT_t fence = db2ratio(dB);
	wnb_maxv = fence;
	wnb_minv = - fence;
}


// ПРИЁМ
// Обрабатывается floating point квадратура
// При необходимости применяется АРУ
// Возвращается сэмпл - выход детектора
// return audio sample in range [- 1 .. + 1]
static FLOAT_t baseband_demodulator(
	hfrxpath_t * const path,
	FLOAT32P_t vp0f,					// Квадратурные значения выборки
	const uint_fast8_t dspmode
	)
{
	if (glob_wnb)
	{
		// TODO: complete implementation
		// Noise blanker processing
		if (vp0f.IV > wnb_maxv)
			vp0f.IV = 0;
		else if (vp0f.IV < wnb_minv)
			vp0f.IV = 0;
		if (vp0f.QV > wnb_maxv)
			vp0f.QV = 0;
		else if (vp0f.QV < wnb_minv)
			vp0f.QV = 0;
	}

	FLOAT_t r;
	switch (dspmode)
	{
	default:
		// режим передачи, в RX_ISB сюда не попадаем
		{
			r = 0;	
			//r = (pathi != 0 ? get_rout() : get_lout()) * (FLOAT_t) 0.9;
		}
		break;

	case DSPCTL_MODE_RX_RTTY:
		dsp_rtty_rx_process_sample(& path->rtty_rx, vp0f.IV, vp0f.QV, dsp_rttyrxcharacter);
		/* audio output */
	case DSPCTL_MODE_RX_DSB:
	case DSPCTL_MODE_RX_SSB:
	case DSPCTL_MODE_RX_DRM:
	case DSPCTL_MODE_RX_FREEDV:
		{
			// use floating point
			const FLOAT_t sigpower = agc_getsigpower(vp0f);
			const FLOAT_t fltstrengthslow = agc_measure_float(path, SQRTF(sigpower));
			const FLOAT_t gain = agc_getgain_float(path, fltstrengthslow);
			const FLOAT32P_t vp1 = scalepair(vp0f, gain);
			const FLOAT32P_t af = get_float_aflorx(path);	// средняя частота выходного спектра
			r = (vp1.QV * af.QV + vp1.IV * af.IV); // переносим на выходную частоту ("+" - без инверсии).
			//r = (pathi != 0 ? get_rout() : get_lout()) * (FLOAT_t) 0.9;
			//r = af.IV * 0.9f;
			r *= agc_levelsquelchopen(path, fltstrengthslow);
		}
		break;

	case DSPCTL_MODE_RX_BPSK:
		dsp_ofdm_rx_process_sample(& path->ofdm_rx, vp0f.IV, vp0f.QV);
		r = 0;
		break;

#if WITHMODEM
	case DSPCTL_MODE_RX_BPSK:
		if (pathi == 0)
		{
			const FLOAT_t sigpower = agc_getsigpower(vp0f);
			/*const FLOAT_t fltstrengthslow = */ agc_measure_float(path, SQRTF(sigpower));
			//const FLOAT_t gain = agc_getgain_float(path, fltstrengthslow);
			//INT32P_t vp0i32;
			//path->saved_delta_fi = demodulator_FM(path, vp0f, sigpower);	// погрешность настройки - требуется фильтровать ФНЧ
			modem_demod_iq(vp0f);
		}
		r = 0;
		break;
#endif /* WITHMODEM */

	case DSPCTL_MODE_RX_NFM:
		{
			// Демодуляция NBFM
			const FLOAT_t sigpower = agc_getsigpower(vp0f);
			const FLOAT_t fltstrengthslow = agc_measure_float(path, SQRTF(sigpower));

#if 1
			const FLOAT_t sample = hftrx_nfm_rx_process_sample(& path->nfm_rx, vp0f.IV, vp0f.QV);
#else
			//const FLOAT_t gain = agc_getgain_float(path, fltstrengthslow);
			path->saved_delta_fi = demodulator_FM(path, vp0f, sigpower);	// погрешность настройки - требуется фильтровать ФНЧ
			//const int fdelta10 = ((int64_t) saved_delta_fi [pathi] * ARMSAIRATE * 10) >> 32;	// Отклнение частоты в 0.1 герц единицах
			// значение для прослушивания
			// 0.707 == M_SQRT1_2
			const FLOAT_t sample = adpt_input(& path->nfmdemod, path->saved_delta_fi);
#endif
			r = sample * (ctcss_squelch() && agc_levelsquelchopen(path, fltstrengthslow));
		}
		break;

	case DSPCTL_MODE_RX_AM:
		{
			/* AM demodulation */
			// Здесь, имея квадратурные сигналы vp1.IV и vp1.QV, начинаем демодуляции
			const FLOAT_t sigpower = agc_getsigpower(vp0f);
			const FLOAT_t fltstrengthslow = agc_measure_float(path, SQRTF(sigpower));
			const FLOAT_t gain = agc_getgain_float(path, fltstrengthslow);
			const FLOAT32P_t vp1 = scalepair(vp0f, gain);
			// Демодуляция АМ
			const FLOAT_t sample = SQRTF(vp1.IV * vp1.IV + vp1.QV * vp1.QV);// * (FLOAT_t) 0.5; //M_SQRT1_2;
			//path->saved_delta_fi = demodulator_FM(path, vp0f, sigpower);	// погрешность настройки - требуется фильтровать ФНЧ
			r = sample * agc_levelsquelchopen(path, fltstrengthslow);
		}
		break;

	case DSPCTL_MODE_RX_WFM:
		r = 0;
		break;

	case DSPCTL_MODE_RX_SAM:
		{
			/* synchronous AM demodulation */
			// Здесь, имея квадратурные сигналы vp1.IV и vp1.QV, начинаем демодуляции
			const FLOAT_t sigpower = agc_getsigpower(vp0f);
			const FLOAT_t fltstrengthslow = agc_measure_float(path, SQRTF(sigpower));
			const FLOAT_t gain = agc_getgain_float(path, fltstrengthslow);
			const FLOAT32P_t vp1 = scalepair(vp0f, gain);
			//const FLOAT_t sample = SQRTF(vp1.IV * vp1.IV + vp1.QV * vp1.QV) * (FLOAT_t) 0.5; //M_SQRT1_2;
			//path->saved_delta_fi = demodulator_FM(path, vp0f, sigpower);	// погрешность настройки - требуется фильтровать ФНЧ
			// Демодуляция SАМ
			const FLOAT_t sample = demodulator_SAM(& path->samdetector, vp1);
			r = sample * agc_levelsquelchopen(path, fltstrengthslow);
		}
		break;
	}
	return r;
}

#if WITHDSPEXTDDC

int isISBMode(uint_fast8_t pathi)
{
	return glob_dspmodes [pathi] == DSPCTL_MODE_RX_ISB;
}

// ПРИЁМ ISB
void rxdmaprocISB(uint_fast8_t pathi, IFADCvalue_t iv, IFADCvalue_t qv, FLOAT_t * usb, FLOAT_t * lsb)
{
    hfrxpath_t * const path = & rx_paths [pathi];

	FLOAT32P_t vp0f = { { adpt_input(& ifcodecrx, iv), adpt_input(& ifcodecrx, qv) } };
	// use floating point
	const FLOAT_t sigpower = agc_getsigpower(vp0f);
	const FLOAT_t fltstrengthslow = agc_measure_float(path, SQRTF(sigpower));
	const FLOAT_t gain = agc_getgain_float(path, fltstrengthslow);
	const FLOAT32P_t vp1 = scalepair(vp0f, gain);

	/* прием независимых боковых полос */
	dsp_isb_rx_process_sample(& path->isb_rx, vp1.IV, vp1.QV, usb, lsb);
}

// ПРИЁМ остальных режимов
// Обрабатывается 32-х битная квадратура
// Возвращается сэмпл - выход детектора
// return audio sample in range [- 1 .. + 1]
static FLOAT_t processifadcsampleIQ(
	hfrxpath_t * const path,
	IFADCvalue_t iv0,	// Квадратурные значения выборки
	IFADCvalue_t qv0,	// Квадратурные значения выборки
	uint_fast8_t dspmode	)
{
#if WITHDSPLOCALRXFIR
	if (isdspmoderx(dspmode))
	{
		FLOAT32P_t vp0 = { { adpt_input(& ifcodecrx, iv0), adpt_input(& ifcodecrx, qv0) } };
		// BEGIN_STAMP();

		vp0 = filter_firp_rx_SSB_IQ(& path->rx_iq_fir, vp0);

		//END_STAMP();
		return baseband_demodulator(path, vp0, dspmode);
	}
	else
	{
		return 0;
	}
#else /* WITHDSPLOCALRXFIR */
	FLOAT32P_t vp0 = { { adpt_input(& ifcodecrx, iv0), adpt_input(& ifcodecrx, qv0) } };
	return baseband_demodulator(path, vp0, dspmode);
#endif /* WITHDSPLOCALRXFIR */
}

#else /* WITHDSPEXTDDC */

// ПРИЁМ
// Обрабатывается 24-х битное число.
// Возвращается сэмпл - выход детектора
// return audio sample in range [- 1 .. + 1]
static FLOAT_t processifadcsamplei(
	hfrxpath_t * const path,
	IFADCvalue_t v1,
	uint_fast8_t dspmode
	)
{
	const uint_fast8_t pathi = 0;

	if (isdspmoderx(dspmode))
	{
		// down-converter с 12 кГц на zero IF
		const FLOAT32P_t if_lo = get_float4_iflo();
		BEGIN_STAMP();
		const FLOAT32P_t vp0 = filter_fir4_rx_SSB_IQ(scalepair(if_lo, adpt_input(& ifcodecrx, v1)), if_lo.IV != 0); // частота 12 кГц - 1/4 частоты выборок АЦП - можно воспользоваться целыми значениями.
		END_STAMP();
		return baseband_demodulator(path, vp0, dspmode, rxFade);
	}
	else
	{
		return 0;
	}
}


#endif /* WITHDSPEXTDDC */

/* получить очередной оцифрованый сэмпл с микрофона. */
static FLOAT32P_t getsampmlemike2(void)
{
	FLOAT32P_t v;
#if WITHSENDWAV
	if (takewavsample(& v, getTxShapeNotComplete()) != 0)
	{
		FLOAT32P_t dummy;
		getsampmlemike(& dummy);
	}
	else
#endif /* WITHSENDWAV */
	if (getsampmlemike(& v) == 0)
	{
		v.IV = 0;
		v.QV = 0;
	}
	return v;
}

/* получить очередной оцифрованый сэмпл с USB AUDIO канала. */
static FLOAT32P_t getsampmleusb2(void)
{
	FLOAT32P_t v;
	if (getsampmleusb(& v) == 0)
	{
		v.IV = 0;
		v.QV = 0;
	}
	return v;
}

/* получить очередной оцифрованый сэмпл с USB AUDIO канала. */
static FLOAT32P_t getsampmlebt2(void)
{
	FLOAT32P_t v;
	if (getsampmlebt(& v) == 0)
	{
		v.IV = 0;
		v.QV = 0;
	}
	return v;
}

// Taken from https://stackoverflow.com/questions/11930594/calculate-atan2-without-std-functions-or-c99

// Approximates atan(x) normalized to the [-1,1] range
// with a maximum error of 0.1620 degrees.
#if 0
static float normalized_atan( float x )
{
    static const uint32_t sign_mask = 0x80000000;
    static const float b = 0.596227f;

    // Extract the sign bit
    uint32_t ux_s  = sign_mask & * (uint32_t *) & x;

    // Calculate the arctangent in the first quadrant
    float bx_a = fabsf( b * x );
    float num = bx_a + x * x;
    float atan_1q = num / ( 1.f + bx_a + num );

    // Restore the sign bit
    uint32_t atan_2q = ux_s | * (uint32_t *) & atan_1q;
    return * (float *) & atan_2q;
}
#endif
// Approximates atan2(y, x) normalized to the [0,4] range
// with a maximum error of 0.1620 degrees

static float normalized_atan2( float ay, float ax )
{
	union u
	{
		uint32_t i;
		float f;
	};

	union u ux, uy;
	ux.f = ax;
	uy.f = ay;

    static const uint32_t sign_mask = 0x80000000;
    static const float b = (float) 0.596227;

    // Extract the sign bits
    uint32_t ux_s  = sign_mask & ux.i;
    uint32_t uy_s  = sign_mask & uy.i;

    // Determine the quadrant offset
    float q = (float)( ( ~ux_s & uy_s ) >> 29 | ux_s >> 30 ); 

    // Calculate the arctangent in the first quadrant
    float bxy_a = fabsf( b * ux.f * uy.f );
    float num = bxy_a + uy.f * uy.f;
    float atan_1q =  num / ( ux.f * ux.f + bxy_a + num );

    union u atan_1qs;
    atan_1qs.f = atan_1q;

    // Translate it to the proper quadrant
    union u uatan_2qs;
    uatan_2qs.i = (ux_s ^ uy_s) | atan_1qs.i;
    return q + uatan_2qs.f;
}

static FLOAT_t
demod_WFM(
	int32_t i,
	int32_t q
	)
{
	i = (i << (32 - WITHADAPTERRTS96_WIDTH - WITHADAPTERRTS96_SHIFT)) >> (32 - WITHADAPTERRTS96_WIDTH);
	q = (q << (32 - WITHADAPTERRTS96_WIDTH - WITHADAPTERRTS96_SHIFT)) >> (32 - WITHADAPTERRTS96_WIDTH);

	if (i == 0 && q == 0)
		i = 1;

	static int prev_fi = 0;

	const int fi = ((int16_t) (0x4000 * normalized_atan2(q, i)));	//  returns a value in the range –pi to pi radians, using the signs of both parameters to determine the quadrant of the return value.

	const int d_fi = (int16_t) (fi - prev_fi);
	prev_fi = fi;

	return d_fi;
}

// Сохранение сэмплов с выхода демодулятора
void savedemod_to_AF_proc(FLOAT_t left, FLOAT_t right)
{
#if 0
	// для тестирования шумоподавителя.
	//const FLOAT_t tone = get_lout() * 0.9f;
	left = get_lout();
	right = get_rout();
#endif
	deliveryfloat(& afdemodoutfloat, left, right);
}

#if WITHDSPEXTDDC && defined (DMABUF32RXWFM0Q)
// Обработка полученного от DMA буфера с выборками или квадратурами (или двухканальный приём).
// Вызывается на ARM_REALTIME_PRIORITY уровне.
void dsp_extbuffer32wfm(const int32_t * buff)
{
	const uint_fast8_t pathi = 0;
	ASSERT(buff != NULL);
	ASSERT(gwprof < NPROF);
	const uint_fast8_t dspmodeA = globDSPMode [gwprof] [pathi];
	unsigned i;

	//memcpy(dd, buff, sizeof dd);

	if (dspmodeA == DSPCTL_MODE_RX_WFM)
	{
		for (i = 0; i < DMABUFFSIZE32RX; i += DMABUFFSTEP32RX)
		{
			// Детектор
			const FLOAT_t a0 = demod_WFM(buff [i + DMABUF32RXWFM0I], buff [i + DMABUF32RXWFM0Q]);
			const FLOAT_t a1 = demod_WFM(buff [i + DMABUF32RXWFM1I], buff [i + DMABUF32RXWFM1Q]);
			const FLOAT_t a2 = demod_WFM(buff [i + DMABUF32RXWFM2I], buff [i + DMABUF32RXWFM2Q]);
			const FLOAT_t a3 = demod_WFM(buff [i + DMABUF32RXWFM3I], buff [i + DMABUF32RXWFM3Q]);

			//const FLOAT_t left = get_lout();
			const FLOAT_t left = (a0 + a1 + a2 + a3) / 4;
			savedemod_to_AF_proc(left, left);

			// Измеритель уровня
			const FLOAT32P_t p0 = { { buff [i + DMABUF32RXWFM0I], buff [i + DMABUF32RXWFM0Q] } };
			const FLOAT_t l0 = SQRTF(agc_getsigpower(p0));
			const FLOAT32P_t p1 = { { buff [i + DMABUF32RXWFM1I], buff [i + DMABUF32RXWFM1Q] } };
			const FLOAT_t l1 = SQRTF(agc_getsigpower(p1));
			const FLOAT32P_t p2 = { { buff [i + DMABUF32RXWFM2I], buff [i + DMABUF32RXWFM2Q] } };
			const FLOAT_t l2 = SQRTF(agc_getsigpower(p2));
			const FLOAT32P_t p3 = { { buff [i + DMABUF32RXWFM3I], buff [i + DMABUF32RXWFM3Q] } };
			const FLOAT_t l3 = SQRTF(agc_getsigpower(p3));

			agc_measure_float(& rx_paths [pathi], FMAXF(FMAXF(l0, l1), FMAXF(l2, l3)) / 2);
		}
	}
}

#endif /* WITHDSPEXTDDC */

// перед передачей по DMA в аудиокодек
//  Здесь ответвляются потоки в USB и для записи на SD CARD
// realtime level
void dsp_fillphones(unsigned nsamples)
{
	enum { L = 0, R = 1 };
	//ASSERT(gwprof < NPROF);
    hftxpath_t * const txpath = & tx_path;
	const uint_fast8_t dspmodeA = glob_dspmodes [0];
	unsigned i;
	while (nsamples --)
	{
		FLOAT32P_t b;
		FLOAT32P_t voice;
		FLOAT32P_t moni;
		const FLOAT_t moniShape = fader_shapeStep(& txpath->shapeMoni);	// Устранение щелчков на приеме при переходе на передачу
		const FLOAT_t sdtnenvelop = fader_shapeStep(& txpath->shapeSidetone);	// 0..1: 0 - monitor, 1 - sidetone
		const FLOAT_t sdtnv = get_float_sidetone();
		ASSERT(sdtnenvelop >= 0 && sdtnenvelop <= 1);
		ASSERT(sdtnv >= - 1 && sdtnv <= + 1);
		if (voicerec16_get(& voice) == 0)
		{
			voice.IV =  0;	// левый канал
			voice.QV = 0; 	// правый канал
		}
		// Использование данных.
		if (voicemoni16_get(& moni) == 0)
		{
			moni.IV =  0;	// левый канал
			moni.QV = 0; 	// правый канал
		}

		/* Замещаем звук из мониторинга на sidetone пропорционально огибающей */
		const FLOAT_t moniL = mixmonitor(sdtnenvelop, sdtnv, moni.IV);
		const FLOAT_t moniR = mixmonitor(sdtnenvelop, sdtnv, moni.QV);

		FLOAT_t left = voice.IV;
		FLOAT_t right = voice.QV;
		//
#if WITHWAVPLAYER
		{
			FLOAT32P_t dual;

			if (takewavsample(& dual, 0) != 0)
			{
				left = dual.IV;
				right = dual.QV;
			}
		}
#elif WITHLFM
		// Обеспечиваем прослушивание стерео
#else /*  */
		if (dspmodeA == DSPCTL_MODE_RX_ISB)
		{

		}
		else
		{
			switch (glob_mainsubrxmode)
			{
			case BOARD_RXMAINSUB_A_A:
				right = left;		// Для предотвращения посылки по USB данных от неинициализированного тракта приёмника B
				break;
			case BOARD_RXMAINSUB_B_B:
				left = right;
				break;
			}
		}
#endif /*  */
		const FLOAT_t recleft = mixsamples(moniL, left, moniShape);
		const FLOAT_t recright = mixsamples(moniR, right, moniShape);
		recordsampleSD(recleft, recright);	// Запись самоконтроля и самопрослушки
		recordsampleUAC(recleft, recright);	// Запись самоконтроля и самопрослушки

		// добавляем самопрослушивание
		left = mixsamples(0, left, moniShape);
		right = mixsamples(0, right, moniShape);


#if WITHLFM
		b.ivqv [L] = left;
		b.ivqv [R] = right;
#else /* */
		if (dspmodeA == DSPCTL_MODE_RX_ISB)
		{
			b.ivqv [L] = left;	// USB
			b.ivqv [R] = right;	// LSB
		}
		else
		{
			switch (glob_mainsubrxmode)
			{
			default:
				// for debug
				b.ivqv [L] = left;
				b.ivqv [R] = right;
				break;
			case BOARD_RXMAINSUB_A_A:
				// left:A/right:A
				b.ivqv [L] = injectsidetone(left, moniL);
				b.ivqv [R] = injectsidetone(right, moniR);
				break;
			case BOARD_RXMAINSUB_A_B:
				// left:A/right:B
				b.ivqv [L] = injectsidetone(left, moniL);
				b.ivqv [R] = injectsidetone(right, moniR);
				break;
			case BOARD_RXMAINSUB_B_A:
				// left:B/right:A
				b.ivqv [L] = injectsidetone(right, moniL);
				b.ivqv [R] = injectsidetone(left, moniR);
				break;
			case BOARD_RXMAINSUB_B_B:
				// left:B/right:B
				b.ivqv [L] = injectsidetone(left, moniL);
				b.ivqv [R] = injectsidetone(right, moniR);
				break;
			case BOARD_RXMAINSUB_TWO:
				// left, right:A+B
				{
					const FLOAT_t sumv = ((FLOAT_t) left + right) / 2;
					b.ivqv [L] = injectsidetone(sumv, moniL);
					b.ivqv [R] = injectsidetone(sumv, moniR);
				}
				break;
			}
	#endif /*  */
	#if 0
			b.IV = get_lout();
			b.QV = get_rout();
	#endif
		}
		elfill_dmabuffer16tx(b.IV, b.QV);
#if WITHHDMITVHW
		elfill_dmabufferhdmi48tx(b.IV, b.QV);
#endif /* WITHHDMITVHW */
#if WITHUSEUSBBT && WITHUSEUSBBTAUDIO
		elfill_dmabufferbtin48(b.IV, b.QV);
#endif /* WITHUSEUSBBT */
	}
}

// Тестирование - заменить приянтые квадратуры синтезированными
void inject_testsignals(IFADCvalue_t * const dbuff)
{
#ifdef DMABUF32RX0I
	static FLOAT_t simlevelRX = (FLOAT_t) 0.0000001;	// -140 dBFS
	static FLOAT_t simlevelspec = (FLOAT_t) 0.05;	// -6 dBFS
	const FLOAT_t modulation = get_modulation() > 0;
	// приёмник
	const FLOAT32P_t simval = scalepair(get_float_monofreq(), simlevelRX * modulation);	// frequency
	dbuff [DMABUF32RX0I] = adpt_outputexact(& ifcodecrx, simval.IV);
	dbuff [DMABUF32RX0Q] = adpt_outputexact(& ifcodecrx, simval.QV);

#if WITHRTS96
	// панорама
	// previous - oldest
	const FLOAT32P_t simval0 = scalepair(get_float_monofreq2(), simlevelspec * modulation);	// frequency2
	dbuff [DMABUF32RXRTS0I] = adpt_outputexact(& ifspectrumin96, simval0.IV);
	dbuff [DMABUF32RXRTS0Q] = adpt_outputexact(& ifspectrumin96, simval0.QV);

	// current	- newest
	const FLOAT32P_t simval1 = scalepair(get_float_monofreq2(), simlevelspec * modulation);	// frequency2
	dbuff [DMABUF32RXRTS1I] = adpt_outputexact(& ifspectrumin96, simval1.IV);
	dbuff [DMABUF32RXRTS1Q] = adpt_outputexact(& ifspectrumin96, simval1.QV);
#endif /* WITHRTS96 */

#endif
}

/* выборка nsamples tx_MIKE_blockSize семплов из источников звука и формирование потока на передатчик */
/* В заваисимости от того, из обработчика какого прерывания вызывается dsp_processtx - меняем tx_MIKE_blockSize */
void dsp_processtx(unsigned nsamples0)
{
	const uint_fast8_t pathi = 0;
    //hfrxpath_t * const path = & rx_paths [pathi];
    hftxpath_t * const txpath = & tx_path;
	ASSERT(tx_MIKE_blockSize == nsamples0);
	unsigned i;

	const uint_fast8_t dspmodeA = glob_dspmodes [pathi];
	/* обработка передачи */
	FLOAT_t txfirbuff [tx_MIKE_blockSize];
	FLOAT32P_t monitorbuff [tx_MIKE_blockSize];
	/* заполнение буфера сэмплами от микрофона или USB */
	for (i = 0; i < tx_MIKE_blockSize; ++ i)
	{
		monitorbuff [i].IV = 0;
		monitorbuff [i].QV = 0;
		txfirbuff [i] = mikeinmux(txpath, dspmodeA, & monitorbuff [i]);	// AGC, reverb, compressor - are here
		if (1)
		{
			const FLOAT_t fence = 0.9;
			txfirbuff [i] = FMAXF(FMINF(txfirbuff [i], fence), - fence);
		}
	}
	/* формирование АЧХ перед модулятором */
	ARM_MORPH(arm_fir)(& tx_fir_instance, txfirbuff, txfirbuff, tx_MIKE_blockSize);

	/* Передача */
	for (i = 0; i < tx_MIKE_blockSize; ++ i)
	{
		const FLOAT_t shapecwssb = shapeCWSSBEnvelopStep(txpath);
		const FLOAT_t cwssbtone = get_float_sidetonetxssb(txpath) * txlevelfenceSSB;
		const FLOAT_t ctcss = get_float_subtone(txpath) * txlevelfenceSSB;
		monimux(dspmodeA, & monitorbuff [i], & txfirbuff [i]);	/* При необходимости добавить в самопрослушивание самоконтроль ключа и пердаваемый SSB сигнал */
		savemonistereo(monitorbuff [i].IV, monitorbuff [i].QV);	/* Самопрослушивание (сигнал SSB берется после фильтра) */
		FLOAT_t v = txfirbuff [i];
		if (dspmodeA == DSPCTL_MODE_TX_SSB && glob_cwssbtx != 0)
		{
			v = v * (1 - shapecwssb) + (cwssbtone * shapecwssb);	/* Заменяем передаваемый сигнал на тон пропорционально огибающей. */
		}
		int32_t deltanfm;
		FLOAT32P_t vfb = baseband_modulator(txpath, injectsubtone(v, ctcss), dspmodeA, & deltanfm);	// Передатчик - формирование одного сэмпла (пары I/Q).

#if WITHDSPLOCALTXFIR
		/* работа без FIR фильтра в FPGA */
		vfb = filter_firp_tx_SSB_IQ(& txpath->tx_iq_fir, vfb);
#endif /* WITHDSPLOCALTXFIR */

//		vfb.IV = 0;
//		vfb.QV = 0;

#if WITHDSPEXTDDC
		//deltanfm = 0;
		elfill_dmabuffer32tx(vfb.IV, vfb.QV, deltanfm);	// Запись в поток к передатчику I/Q значений.

#else /* WITHDSPEXTDDC */
		const FLOAT32P_t v_if = get_float4_iflo();	// частота 12 кГц - 1/4 частоты выборок АЦП - можно воспользоваться целыми значениями.
		const FLOAT32P_t e1 = filter_fir4_tx_SSB_IQ(vfb, v_if.IV != 0);		// 1.85 kHz - фильтр имеет усиление 2.0
		const FLOAT_t r = (e1.QV * v_if.QV + e1.IV * v_if.IV);	// переносим на выходную частоту ("+" - без инверсии).
		// Интерфейс с ВЧ - одноканальный ADC/DAC
		elfill_dmabuffer32tx(r, 0);	// Запись в поток к передатчику I/Q значений.
#endif /* WITHDSPEXTDDC */

	}
}


// Calculate window function (blackman-harris, hamming, rectangular)
// https://www.edn.com/windowing-functions-improve-fft-results-part-i/
// https://en.wikipedia.org/wiki/Window_function
// https://www.weisang.com/en/documentation/fourierspectrumtaperingwindows_en/

static FLOAT_t fir_design_window(int iCnt, int iCoefNum, int wtype)
{
	const FLOAT_t n = iCoefNum - 1;
	const FLOAT_t a = (FLOAT_t) M_TWOPI * iCnt / n;
	const FLOAT_t a2 = 2 * (FLOAT_t) M_TWOPI * iCnt / n;	// для повышения точности умножение перенесено до деления
	const FLOAT_t a3 = 3 * (FLOAT_t) M_TWOPI * iCnt / n;	// для повышения точности умножение перенесено до деления
	const FLOAT_t a4 = 4 * (FLOAT_t) M_TWOPI * iCnt / n;	// для повышения точности умножение перенесено до деления
	const FLOAT_t a5 = 5 * (FLOAT_t) M_TWOPI * iCnt / n;	// для повышения точности умножение перенесено до деления
	const FLOAT_t a6 = 6 * (FLOAT_t) M_TWOPI * iCnt / n;	// для повышения точности умножение перенесено до деления

	switch (wtype)
	{
	default:
	case BOARD_WTYPE_BLACKMAN_HARRIS:
		// Blackman-Harris (same as MATLAB)
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.35875
				- (FLOAT_t) 0.48829 * COSF(a)
				+ (FLOAT_t) 0.14128 * COSF(a2)
				- (FLOAT_t) 0.01168 * COSF(a3)
				);
			return w;
		}
	case BOARD_WTYPE_BLACKMAN_HARRIS_MOD:
		// Modified Blackman-Harris (classic)
		// http://nsg.sourceforge.net/doc/windows/winfuns_code.php
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.35872
				- (FLOAT_t) 0.48832 * COSF(a)
				+ (FLOAT_t) 0.14128 * COSF(a2)
				- (FLOAT_t) 0.01168 * COSF(a3)
				);	// blackman-harris
			return w;
		}
	case BOARD_WTYPE_BLACKMAN_HARRIS_3TERM:
		// Blackman-Harris 3-term
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.42323
				- (FLOAT_t) 0.49755 * COSF(a)
				+ (FLOAT_t) 0.07922 * COSF(a2)
				);	// blackman-harris
			return w;
		}
	case BOARD_WTYPE_BLACKMAN_HARRIS_3TERM_MOD:
		// Blackman-Harris 3-term
		// in https://www.dsprelated.com/freebooks/sasp/Three_Term_Blackman_Harris_Window.html
		// 0.4243801 0.4973406 0.0782793
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.4243801
				- (FLOAT_t) 0.4973406 * COSF(a)
				+ (FLOAT_t) 0.0782793 * COSF(a2)
				);	// blackman-harris
			return w;
		}
	case BOARD_WTYPE_BLACKMAN_HARRIS_4TERM:
		// Blackman-Harris (4-term)
		// Cos4 Blackman-Harris -74dB W=4
		// 0.40217-0.49703*cos(2*π*i/(n-1))+0.09892*cos(4*π*i/(n-1))-0.00188*cos(6*π*i/(n-1)), i=0..n-1
		// https://www.edn.com/windowing-functions-improve-fft-results-part-ii/
		// 0.40217, 0.49703, 0.09892, and 0.00188.
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.40217
				- (FLOAT_t) 0.49703 * COSF(a)
				+ (FLOAT_t) 0.09892 * COSF(a2)
				- (FLOAT_t) 0.00188 * COSF(a3)
				);
			return w;
		}
	case BOARD_WTYPE_BLACKMAN_HARRIS_7TERM:
		// Blackman-Harris 7-term
		// На float с одинарной точностью не имеет смысла переходить с BOARD_WTYPE_BLACKMAN_HARRIS
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.27105140069342
				- (FLOAT_t) 0.43329793923448 * COSF(a)
				+ (FLOAT_t) 0.21812299954311 * COSF(a2)
				- (FLOAT_t) 0.06592544638803 * COSF(a3)
				+ (FLOAT_t) 0.01081174209837 * COSF(a4)
				- (FLOAT_t) 0.00077658482522 * COSF(a5)
				+ (FLOAT_t) 0.00001388721735 * COSF(a6)
			);
			return w;
		}
	case BOARD_WTYPE_BLACKMAN_NUTTALL:
		// Blackman-Nuttall
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.3635819
				- (FLOAT_t) 0.4891775 * COSF(a)
				+ (FLOAT_t) 0.1365995 * COSF(a2)
				- (FLOAT_t) 0.0106411 * COSF(a3)
				);
			return w;
		}
	case BOARD_WTYPE_NUTTALL:
		// Nuttall window, continuous first derivative
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.355768
				- (FLOAT_t) 0.487396 * COSF(a)
				+ (FLOAT_t) 0.144232 * COSF(a2)
				- (FLOAT_t) 0.012604 * COSF(a3)
				);
			return w;
		}
	case BOARD_WTYPE_HAMMING:
		// Hamming
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.54
				- (FLOAT_t) 0.46 * COSF(a)
				);
			return w;
		}
	case BOARD_WTYPE_HANN:
		// Hann
		{
			const FLOAT_t w = (
				+ (FLOAT_t) 0.5
				- (FLOAT_t) 0.5 * COSF(a)
				);
			return w;
		}
	case BOARD_WTYPE_RECTANGULAR:
		// rectangular
		{
			const FLOAT_t w = 1;
			return w;
		}
	}
}


// подготовка буфера с оконной функцией
void fir_design_windowbuff(FLOAT_t *dWindow, int iCoefNum, int wtype)
{
#if 0
	// в этом случае внеполосные излучения
	switch (wtype)
	{
	case BOARD_WTYPE_NUTTALL:
		ARM_MORPH(arm_nuttall4b)(dWindow, iCoefNum);
		break;
	case BOARD_WTYPE_BLACKMAN_HARRIS_7TERM:
		ARM_MORPH(arm_blackman_harris_92db)(dWindow, iCoefNum);
		break;
	default:
		ASSERT(0);
		break;
	}
#else
	int iCnt;

    //ASSERT((iCoefNum % 2) == 1);
    for (iCnt = 0; iCnt < iCoefNum; iCnt ++)
	{
		dWindow [iCnt] = fir_design_window(iCnt, iCoefNum, wtype);
	}
#endif
}
//#include "isb.h"


/**
 * @brief SUB-FUNCTION: Computes the zeroth-order modified Bessel function of the first kind I0(x).
 * Uses a fast converging power series expansion optimized for baremetal systems.
 *
 * @param x Input variable of the Bessel function expansion.
 * @return FLOAT_t Returns the computed I0(x) value.
 */
static FLOAT_t dsp_isb_sub_bessel_i0(const FLOAT_t x)
{
    FLOAT_t sum = 1.0;
    FLOAT_t ds = 1.0;
    FLOAT_t d = 0.0;

    /* Power series iteration up to 25 terms secures absolute phase convergence limits */
    for (uint32_t i = 1; i <= 25; i++)
    {
        d += 2.0;
        ds *= (x * x) / (d * d);
        sum += ds;

        /* Stop processing once the delta increment drops below the noise floor */
        if (ds < (sum * 1e-7))
        {
            break;
        }
    }
    return sum;
}

/**
 * @brief SUB-FUNCTION: Generates a high-rejection Kaiser window vector layout on-the-fly.
 * Bounds the output coefficients within strict Nyquist ranges via FMAXF and FMINF functions.
 *
 * @param p_dst Destination reference pointer to store computed window weights.
 * @param num_samples Total length of the window array (typically ISB_FIR_TAPS).
 * @param beta Sharpness shape factor parameter (beta = 7.865 targets more than -80 dB attenuation).
 */
static void dsp_isb_sub_generate_kaiser(
    FLOAT_t * const p_dst,
    const uint32_t num_samples,
    const FLOAT_t beta)
{
    const FLOAT_t i0_beta = dsp_isb_sub_bessel_i0(beta);
    const FLOAT_t inv_num_samples_minus_1 = 1.0 / (FLOAT_t)(num_samples - 1);

    for (uint32_t n = 0; n < num_samples; n++)
    {
        /* Calculate precise relative displacement index centered around the midpoint axis */
        const FLOAT_t term = 2.0 * (FLOAT_t)n * inv_num_samples_minus_1 - 1.0;
        const FLOAT_t argument = beta * SQRTF(FMAXF(0.0, 1.0 - term * term));

        const FLOAT_t raw_weight = dsp_isb_sub_bessel_i0(argument) / i0_beta;

        /* Enforce strict amplitude protection boundaries via finite math helper macros */
        p_dst[n] = FMAXF(0.0, FMINF(raw_weight, 1.0));
    }
}

/**
 * @brief GLOBAL ISB INITIALIZER: Generates windowed Hilbert coefficients via CMSIS-DSP vectors.
 * Calculates static 129-tap FIR table once at boot time with no runtime math overhead.
 *
 * @param self Pointer to the active isolated ISB demodulator context.
 */
void dsp_isb_rx_init(isb_demodulator_t * const self)
{
    self->wr_idx_q = 0;
    self->wr_idx_i = 0;

    /* 1. Clear memory history registers tracking buffers */
	ARM_MORPH(arm_fill)(0, self->buffer_q, ISB_FIR_TAPS);
	ARM_MORPH(arm_fill)(0, self->buffer_i, ISB_DELAY_LEN);

    const int32_t mid = (ISB_FIR_TAPS - 1) / 2; /* Midpoint index = 64 */

    /* Dedicated temporary buffer to pre-calculate the complete window function array */
    FLOAT_t window_weights[ISB_FIR_TAPS];

    /* 2. PRE-CALCULATE THE SMOOTHING WINDOW ARRAY VIA CMSIS-DSP NEON CORE */
//    ARM_MORPH(arm_hamming)(window_weights, ISB_FIR_TAPS);
//    ARM_MORPH(arm_hanning)(window_weights, ISB_FIR_TAPS);
//    dsp_isb_sub_generate_kaiser(window_weights, ISB_FIR_TAPS, 9.0);
//    dsp_isb_sub_generate_blackman_harris(window_weights, ISB_FIR_TAPS);
    //ARM_MORPH(arm_blackman_harris_92db)(window_weights, ISB_FIR_TAPS);
    ARM_MORPH(localwindow_harris)(window_weights, ISB_FIR_TAPS);

    /* 3. GENERATE THE CRrisp 90-DEGREE HILBERT PHASE SHIFTER IMPULSE RESPONSE */
    for (int32_t n = 0; n < ISB_FIR_TAPS; n++)
    {
        const int32_t k = n - mid;

        if (k == 0)
        {
            self->hilbert_taps[n] = 0;
        }
        else if ((k % 2) == 0)
        {
            /* All even coefficients of the ideal Hilbert transform are mathematically zero */
            self->hilbert_taps[n] = 0;
        }
        else
        {
            /* Ideal mathematical infinite impulse response step */
            const FLOAT_t ideal_h = 2 / (M_PI * (FLOAT_t)k);

            /* Modulate ideal step response with the pre-calculated CMSIS-DSP window weight */
            self->hilbert_taps[n] = ideal_h * window_weights[n];
        }
    }
}

/**
 * @brief MAIN EXPORT LAYER: High-speed sample-by-sample phase-splitting convolution engine.
 */
void dsp_isb_rx_process_sample(
    isb_demodulator_t * const self,
    const FLOAT_t in_i,
    const FLOAT_t in_q,
    FLOAT_t * const out_usb,
    FLOAT_t * const out_lsb)
{
    /* 1. Push incoming IQ coordinates straight into the circular registers ring */
    self->buffer_q[self->wr_idx_q] = in_q;

    /* Fetch historical delayed real sample to preserve absolute phase alignment */
    const FLOAT_t delayed_i = self->buffer_i[self->wr_idx_i];
    self->buffer_i[self->wr_idx_i] = in_i;

    /* 2. Execute convolution with the half-taps skipping optimization */
    FLOAT_t q_90 = 0;
    const uint32_t curr_idx = self->wr_idx_q;

    /* Iterate only odd coefficients because even taps are mathematically zero */
    for (uint32_t n = 1; n < ISB_FIR_TAPS; n += 2)
    {
        /* Map linear filter index straight to internal circular ring tracking memory pointer */
        const uint32_t ring_ptr = (curr_idx + n) >= ISB_FIR_TAPS ? (curr_idx + n) - ISB_FIR_TAPS : (curr_idx + n);

        q_90 += self->buffer_q[ring_ptr] * self->hilbert_taps[n];
    }

    /* 3. Combine phase aligned component channels via Weaver/Williams method */
    /* USB = Delayed_I(t) + Q_90(t) */
    /* LSB = Delayed_I(t) - Q_90(t) */
    *out_usb = delayed_i + q_90;
    *out_lsb = delayed_i - q_90;

    /* 4. Step ring buffers indices safely with boundary reset wrap rules */
    self->wr_idx_q++;
    if (self->wr_idx_q >= ISB_FIR_TAPS) self->wr_idx_q = 0;

    self->wr_idx_i++;
    if (self->wr_idx_i >= ISB_DELAY_LEN) self->wr_idx_i = 0;
}

// Приём одного радиоприёмника. ISB создаёт два независимых канала - надо что-то придумать.
FLOAT_t rxdmaproc(uint_fast8_t pathi, IFADCvalue_t iv, IFADCvalue_t qv)
{
    hfrxpath_t * const path = & rx_paths [pathi];

	//ASSERT(gwprof < NPROF);
	const uint_fast8_t tx = isdspmodetx(glob_dspmodes [0]);
	//const uint_fast8_t dspmode = tx ? DSPCTL_MODE_IDLE : glob_dspmodes [pathi];
	const uint_fast8_t dspmode = glob_dspmodes [pathi];
	/* отсрочка установки частоты lo6 на время прохождения сигнала через FPGA FIR - аосле смены частоты LO1 */
	const FLOAT_t rxFade = fader_shapeStep(& path->rxFader);

#if WITHDSPEXTDDC

	return rxFade * processifadcsampleIQ(path, iv, qv, dspmode);

#else /* WITHDSPEXTDDC */

	return rxFade * processifadcsamplei(path, iv * rxgate, dspmode);

#endif /* WITHDSPEXTDDC */
}

#if 0

///--------------------https://analogtrx.com/SMF/index.php?topic=475.0

#define EQ_STAGES 1					 // order of the biquad of the equalizer filter
#define BIQUAD_COEFF_IN_STAGE 5			 // coefficients in manual Notch filter order

//EQ RX
static FLOAT_t EQ_RX_LOW_0_FILTER_State[2 * EQ_STAGES];
static FLOAT_t EQ_RX_LOW_1_FILTER_State[2 * EQ_STAGES];
static FLOAT_t EQ_RX_MID_0_FILTER_State[2 * EQ_STAGES];
static FLOAT_t EQ_RX_MID_1_FILTER_State[2 * EQ_STAGES];
static FLOAT_t EQ_RX_MID_2_FILTER_State[2 * EQ_STAGES];
static FLOAT_t EQ_RX_HIG_0_FILTER_State[2 * EQ_STAGES];
static FLOAT_t EQ_RX_HIG_1_FILTER_State[2 * EQ_STAGES];

static FLOAT_t EQ_RX_LOW_0_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];
static FLOAT_t EQ_RX_LOW_1_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];
static FLOAT_t EQ_RX_MID_0_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];
static FLOAT_t EQ_RX_MID_1_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];
static FLOAT_t EQ_RX_MID_2_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];
static FLOAT_t EQ_RX_HIG_0_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];
static FLOAT_t EQ_RX_HIG_1_FILTER_Coeffs[BIQUAD_COEFF_IN_STAGE * EQ_STAGES];

static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_LOW_0_FILTER = {EQ_STAGES, EQ_RX_LOW_0_FILTER_State, EQ_RX_LOW_0_FILTER_Coeffs};
static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_LOW_1_FILTER = {EQ_STAGES, EQ_RX_LOW_1_FILTER_State, EQ_RX_LOW_1_FILTER_Coeffs};
static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_MID_0_FILTER = {EQ_STAGES, EQ_RX_MID_0_FILTER_State, EQ_RX_MID_0_FILTER_Coeffs};
static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_MID_1_FILTER = {EQ_STAGES, EQ_RX_MID_1_FILTER_State, EQ_RX_MID_1_FILTER_Coeffs};
static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_MID_2_FILTER = {EQ_STAGES, EQ_RX_MID_2_FILTER_State, EQ_RX_MID_2_FILTER_Coeffs};
static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_HIG_0_FILTER = {EQ_STAGES, EQ_RX_HIG_0_FILTER_State, EQ_RX_HIG_0_FILTER_Coeffs};
static ARM_MORPH(arm_biquad_cascade_df2T_instance) EQ_RX_HIG_1_FILTER = {EQ_STAGES, EQ_RX_HIG_1_FILTER_State, EQ_RX_HIG_1_FILTER_Coeffs};

// RX Equalizer
static void doRX_EQ(FLOAT_t *buffer, uint32_t blockSize)
{
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_LOW_0_FILTER, buffer, buffer, blockSize);
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_LOW_1_FILTER, buffer, buffer, blockSize);
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_MID_0_FILTER, buffer, buffer, blockSize);
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_MID_1_FILTER, buffer, buffer, blockSize);
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_MID_2_FILTER, buffer, buffer, blockSize);
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_HIG_0_FILTER, buffer, buffer, blockSize);
	ARM_MORPH(arm_biquad_cascade_df2T)(&EQ_RX_HIG_1_FILTER, buffer, buffer, blockSize);
}

// automatic calculation of the Biquad filter
static void calcBiquadR(FLOAT_t FsRatio, FLOAT_t Q, FLOAT_t peakGain, FLOAT_t *outCoeffs)
{
	FLOAT_t a0, a1, a2, b1, b2, norm;
    const FLOAT_t V = db2ratio(FABSF(peakGain));
    const FLOAT_t K = TANF(M_PI * FsRatio);
    if (peakGain >= 0) {
        norm = 1 / (1 + 1 / Q * K + K * K);
        a0 = (1 + V / Q * K + K * K) * norm;
        a1 = 2 * (K * K - 1) * norm;
        a2 = (1 - V / Q * K + K * K) * norm;
        b1 = a1;
        b2 = (1 - 1 / Q * K + K * K) * norm;
    } else {
        norm = 1 / (1.0f + V / Q * K + K * K);
        a0 = (1 + 1 / Q * K + K * K) * norm;
        a1 = 2 * (K * K - 1) * norm;
        a2 = (1 - 1 / Q * K + K * K) * norm;
        b1 = a1;
        b2 = (1 - V / Q * K + K * K) * norm;
    }

    //save coefficients
    outCoeffs[0] = a0;
    outCoeffs[1] = a1;
    outCoeffs[2] = a2;
    outCoeffs[3] = -b1;
    outCoeffs[4] = -b2;
}

// RX Equalizer
void rxEqIni(void)
{
    ///(частота, 24000Гц, Q, db, коэффиценты)
    const FLOAT_t sr = ARMI2SRATE;

    calcBiquadR(250 / sr, 0.5f, 0.0f, EQ_RX_LOW_0_FILTER_Coeffs);
    calcBiquadR(400 / sr, 0.5f, 0.0f, EQ_RX_LOW_1_FILTER_Coeffs);
    calcBiquadR(1000 / sr, 1.0f, 7.0f, EQ_RX_MID_0_FILTER_Coeffs);
    calcBiquadR(1350 / sr, 1.0f, 2.0f, EQ_RX_MID_1_FILTER_Coeffs);
    calcBiquadR(1800 / sr, 1.0f, 1.0f, EQ_RX_MID_2_FILTER_Coeffs);
    calcBiquadR(2000 / sr, 1.5f, -2.0f, EQ_RX_HIG_0_FILTER_Coeffs);
    calcBiquadR(2400 / sr, 1.5f, -3.0f, EQ_RX_HIG_1_FILTER_Coeffs);

}
  ///eq  FRAME_SIZE=1024, pOutLms-массив оцифровки
 ///      doRX_EQ((float32_t *) pOutLms, FRAME_SIZE);
#endif


static uint_fast8_t txgateInput;
//static uint_fast8_t rxgateflag;
static uint_fast8_t shapeCWSSBSidetoneInpit;
static uint_fast8_t shapeSidetoneInpit;

/* разрешение работы тракта в режиме приёма */
static int getRxGateOpen(void)
{
	return seq_rxfaderopen();
	//return ! txgateInput && rxgateflag;
}

static unsigned getShapeEnvelop0(void)
{
	return hftrx_txgetpath()->enveloplen0;
}

static int getshapeSidetoneInpit(void)
{
	return shapeSidetoneInpit;
}

static int getsTXEnvelopInpit(void)
{
	return txgateInput;
}

// Формирование огибающей для передачи
// 0..1
static FLOAT_t shapeTXEnvelopStep(hftxpath_t * const txpath)
{
	return fader_shapeStep(& txpath->shapeTXEnvelop);
}

static int getshapeCWSSBSidetoneInpit(void)
{
	return shapeCWSSBSidetoneInpit;
}

// Формирование огибающей для передачи
// 0..1
static FLOAT_t shapeCWSSBEnvelopStep(hftxpath_t * const txpath)
{
	return fader_shapeStep(& txpath->shapeCWSSBEnvelop);
}

// Возврат признака того, что передавать модему ещё рано - не полностью завершено формирование огибающей
static uint_fast8_t getTxShapeNotComplete(hftxpath_t * const txpath)
{
	return ! fader_shapeCompeted(& txpath->shapeTXEnvelop);
}

// манипуляция и переключение на передачу
// вызывается из SYSTEM обработчика прерываний
void dsp_txpath_set(portholder_t txpathstate, uint_fast8_t sdtnkeydown)
{
#if WITHINTEGRATEDDSP
	txgateInput = (txpathstate & (TXGFV_TX_CW | TXGFV_TX_SSB | TXGFV_TX_AM | TXGFV_TX_NFM)) != 0;
	//rxgateflag = (txpathstate & (TXGFV_RX)) != 0;
	shapeCWSSBSidetoneInpit = sdtnkeydown;
#endif /* WITHINTEGRATEDDSP */
//	PRINTF("%u", shapeCWSSBSidetoneInpit);
}

//////////////////////////////////////////
///


#if WITHDSPEXTDDC && WITHRTS96
// использование данных о спектре, передаваемых в общем фрейме
static void
saverts96pair(const IFADCvalue_t * buff)
{
	// формирование отображения спектра
	// если используется конвертор на Rafael Micro R820T - требуется инверсия спектра
	if (glob_swaprts != 0)
	{
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS0Q],	// previous
			buff [DMABUF32RXRTS0I]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS1Q],	// current
			buff [DMABUF32RXRTS1I]
			);
	}
	else
	{
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS0I],	// previous
			buff [DMABUF32RXRTS0Q]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS1I],	// current
			buff [DMABUF32RXRTS1Q]
			);
	}
}

#endif /* WITHDSPEXTDDC && WITHRTS96 */

#if WITHDSPEXTDDC && WITHRTS192
// использование данных о спектре, передаваемых в общем фрейме
static void
saverts192quad(const IFADCvalue_t * buff)
{
	// формирование отображения спектра
	// если используется конвертор на Rafael Micro R820T - требуется инверсия спектра
	if (glob_swaprts != 0)
	{
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS0Q],	// previous
			buff [DMABUF32RXRTS0I]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS1Q],	// previous
			buff [DMABUF32RXRTS1I]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS2Q],	// previous
			buff [DMABUF32RXRTS2I]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS3Q],	// current
			buff [DMABUF32RXRTS3I]
			);
	}
	else
	{
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS0I],	// previous
			buff [DMABUF32RXRTS0Q]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS1I],	// previous
			buff [DMABUF32RXRTS1Q]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS2I],	// previous
			buff [DMABUF32RXRTS2Q]
			);
		deliveryint(
			& rtstargetsint,
			buff [DMABUF32RXRTS3I],	// current
			buff [DMABUF32RXRTS3Q]
			);
	}
}
#endif /* WITHDSPEXTDDC && WITHRTS192 */

#if WITHSEQTEST

// Проверка качества линии передачи от FPGA
static int32_t seqNext [DMABUFFSTEP32RX];
static uint_fast8_t  seqNextValid [DMABUFFSTEP32RX];
static int seqErrors;
static int seqTotal;
static int seqDone;

enum { MAXSEQHIST = DMABUFCLUSTER + 5 };

static int32_t seqHist [MAXSEQHIST] [DMABUFFSTEP32RX];
static const void * seqHistP [MAXSEQHIST];
static unsigned seqPos;
static unsigned seqAfterError;
static unsigned seqValidateSkip;
static int iMAX, qMAX, deltaMAX;
static int32_t seqPresent, seqExpected;

static volatile int historyStop;
static const int testSlot = 2;
static void historyUserPrint(void * ctx)
{
	PRINTF("seqErrors=%d, seqTotal=%d, seqPresent=%08X, seqExpected=%08X\n", seqErrors, seqTotal, (unsigned) seqPresent, (unsigned) seqExpected);
	//PRINTF("iMAX=%d(0x%08X), qMAX=%d(0x%08X), deltaMAX=%d\n", iMAX, iMAX, qMAX, qMAX, deltaMAX);
	unsigned i;
	for (i = 0; i < MAXSEQHIST; ++ i)
	{
		unsigned ix = ((MAXSEQHIST - 1) - i + seqPos) % MAXSEQHIST;
		PRINTF("hist %02d @%p :", i, seqHistP [ix]);
		unsigned col;
		for (col = 0; col < DMABUFFSTEP32RX; ++ col)
			PRINTF("%08X ", (unsigned) seqHist [ix] [col]);
		PRINTF("\n");
	}
//	seqValidateSkip = 0;
	seqAfterError = 0;
	seqErrors = 0;
	seqNextValid [testSlot] = 0;
	seqPos = 0;
	memset(seqHist, 0xE5, sizeof seqHist);
	historyStop = 0;
}

static dpcobj_t userprintdpc;
static void historyPrint(void)
{
	historyStop = 1;
	dpcobj_initialize(& userprintdpc, historyUserPrint, NULL, "userprintdpc");
	board_dpc_call(& userprintdpc, 0);

}
// Save data for history
static void historySave(const int32_t * base)
{
	if (historyStop)
		return;
	seqPos = (seqPos == 0) ? MAXSEQHIST - 1 : seqPos - 1;
	//memcpy(seqHist [seqPos], base, sizeof seqHist [seqPos]);
	unsigned col;
	for (col = 0; col < DMABUFFSTEP32RX; ++ col)
		seqHist [seqPos] [col] = base [col];
	seqHistP [seqPos] = base;
}

static void rangeValidate(const int32_t * b)
{
	if (historyStop)
		return;
	int32_t i = b [DMABUF32RX0I] << 4;
	int32_t q = b [DMABUF32RX0Q] << 4;
	const int32_t delta = INT32_MAX / 100;
	do
	{
		if (i > delta)
			break;
		if (q > delta)
			break;
		if (i < - delta)
			break;
		if (q < - delta)
			break;
		return;
	} while (0);

	iMAX = i, qMAX = q, deltaMAX = delta;
	historyPrint();
}

static void validateSeq(uint_fast8_t slot)
{
	if (historyStop)
		return;
	if (seqValidateSkip < 6000)
	{
		++ seqValidateSkip;
		return;
	}

	// Was error, record tail
	if (seqAfterError)
	{
		if (-- seqAfterError == 0)
		{
			historyPrint();
		}
		return;
	}

	if (seqDone)
		return;

	const int32_t v = seqHist [seqPos] [slot];
	if (seqNextValid [slot])
	{
		if (seqNext [slot] != v)
		{
			seqPresent = v;
			seqExpected = seqNext [slot];
			++ seqErrors;
			seqAfterError = 4;	// Еще четыре фрейма и стоп
		}
		++ seqTotal;
	}
	seqNextValid [slot] = 1;
	seqNext [slot] = v + 1;
}
#endif

#if WITHDEBUG && defined (DMABUFF32RX_ADCTEST_C0)
// ADC lines test (with FPGA firmware support)

static uint32_t v0_array [1024];
static unsigned v0_count;
static unsigned v0_skip;

static void savetestadc(IFADCvalue_t v0, IFADCvalue_t v1)
{
	const unsigned N = ARRAY_SIZE(v0_array);
	unsigned i;
	uint_fast32_t results;
	uint_fast32_t shorted;	// bit0: short d0-d1. bit1: short d1-d2

	ASSERT(v0 == v1);
	if (v0_skip < 128000)
	{
		++ v0_skip;
		return;
	}
	if (v0_count < N)
	{
		v0_array [v0_count] = v0;
		++ v0_count;
		return;
	}
	// Analyze
	// tied to VCC/GND lines diagnostics
	results = 0;
	for (i = 1; i < N; ++ i)
	{
		const uint32_t diffs = v0_array [i - 1] ^ v0_array [i];
		results |= diffs;
	}
	// shorted lines diagnostics
	shorted = ~ UINT32_C(0);
	for (i = 0; i < N; ++ i)
	{
		unsigned bitpos;
		for (bitpos = 0; bitpos < 15; ++ bitpos)
		{
			unsigned state = (v0_array [i] >> bitpos) & 0x03;
			switch (state)
			{
			case 0x00:
			case 0x03:
				break;
			default:
				shorted &= ~ (UINT32_C(1) << bitpos);
				break;
			}
		}
	}
	PRINTF("ADC lines stable: 0x%04X [", (unsigned) (0xFFFF & ~ results));
	for (i = 0; i < 16; ++ i)
	{
		uint_fast32_t mask = UINT32_C(1) << i;
		if (results & mask)
			continue;
		PRINTF("D%u ", i);
	}
	PRINTF("]\n");
	PRINTF("ADC lines same: 0x%04X [", (unsigned) (shorted & 0x7FFF));
	for (i = 0; i < 15; ++ i)
	{
		uint_fast32_t mask = UINT32_C(1) << i;
		if (shorted & mask)
		{
			PRINTF("D%u-D%u ", i, i + 1);
		}
	}
	PRINTF("]\n");
	//printhex32(0, v0_array, sizeof v0_array);
	for (;;)
		;
}
#endif /* WITHDEBUG && WITHFPGAPIPE_CODEC1 */

void process_dmabuffer32rx(const IFADCvalue_t * buff)
{
	unsigned i;
#if WITHFPGAPIPE_FPGASTATUS
	/* получение состояния от FPGA через I2S канал */
	board_savefpgastatus(buff [DMABUFF32RX_STATUS0], buff [DMABUFF32RX_STATUS1]);
#endif /* WITHFPGAPIPE_FPGASTATUS */
#if 0 && WITHDEBUG && defined (DMABUFF32RX_ADCTEST_C0)
	savetestadc(buff [DMABUFF32RX_ADCTEST_C0], buff [DMABUFF32RX_ADCTEST_C1]);
#endif /* WITHDEBUG && defined (DMABUFF32RX_ADCTEST_C0) */
	for (i = 0; i < DMABUFFSIZE32RX; i += DMABUFFSTEP32RX)
	{
		const IFADCvalue_t * const b = buff + i;
		//
#if WITHSEQTEST
	historySave(b);	// Save data for history
//	rangeValidate(b);
	if (0)
	{
		// Проверка качества линии передачи от FPGA
		uint_fast8_t slot;
		for (slot = 0; slot < DMABUFFSTEP32RX; ++ slot)
			validateSeq(slot);
	}
	else if (1)
	{
		validateSeq(testSlot);
	}
#endif
#if 0
	//modem_fill(path, (IFADCvalue_t *) b);
	//modem_parse((path, b);
#endif
#if 0
		// Тестирование - заменить приянтые квадратуры синтезированными
		inject_testsignals((IFADCvalue_t *) b);
#endif
#if WITHRTS96
		saverts96pair(b);	// использование данных о спектре, передаваемых в общем фрейме
#elif WITHRTS192
		saverts192quad(b);	// использование данных о спектре, передаваемых в общем фрейме
#endif /* WITHRTS96 */

#if WITHDSPEXTDDC
#if WITHUSEDUALWATCH
		if (isISBMode(0))
		{
			FLOAT_t left, right;
			rxdmaprocISB(0, b [DMABUF32RX0I], b [DMABUF32RX0Q], & left, & right);
			savedemod_to_AF_proc(left, right);
		}
		else
		{
			FLOAT_t left = rxdmaproc(0, b [DMABUF32RX0I], b [DMABUF32RX0Q]);
			FLOAT_t right = rxdmaproc(1, b [DMABUF32RX1I], b [DMABUF32RX1Q]);
			savedemod_to_AF_proc(left, right);
		}
#else /* WITHUSEDUALWATCH */
		FLOAT_t left = rxdmaproc(0, b [DMABUF32RX0I], b [DMABUF32RX0Q]);
		savedemod_to_AF_proc(left, left);
#endif /* WITHUSEDUALWATCH */
#else /* WITHDSPEXTDDC */
		// обработка IF4
		FLOAT_t left = rxdmaproc(0, b [DMABUF32RX], 0);
		savedemod_to_AF_proc(left, left);
#endif /* WITHDSPEXTDDC */
#if WITHFPGAPIPE_CODEC1
		//elfill_dmabuffer16rx(adpt_input(& afcodecrx, b [DMABUFF32RX_CODEC1_LEFT]), adpt_input(& afcodecrx, b [DMABUFF32RX_CODEC1_RIGHT]));
		elfill_dmabuffer16rx_raw(b [DMABUFF32RX_CODEC1_LEFT], b [DMABUFF32RX_CODEC1_RIGHT]);
#endif /* WITHFPGAPIPE_CODEC1 */
	}

#if WITHWFM
	dsp_extbuffer32wfm(p->buff);
#endif /* WITHWFM */
}

//////////////////////////////////////////

/* после изменения набора формируемых звуков - обновление программирования таймера. */
void hardware_sounds_disable(void)
{
	shapeSidetoneInpit = 0;	// Для отработки shape
}

// called from interrupt or with disabled interrupts
// всегда включаем генерацию выходного сигнала
void hardware_sounds_setfreq(
	uint_fast8_t prei,		// returned value from hardware_calc_sound_params
	unsigned value
	)
{
	anglestep_sidetone = value;
	shapeSidetoneInpit = 1;	// Для отработки shape

}

void dsp_sidetone_setfreq(uint_least16_t tonefreq01)	/* tonefreq01 - частота в десятых долях герца. . */
{
	anglestep_sidetonetxssb = FTWAF001(tonefreq01 * 10u);	// В сотых долях герца


}
// return code: prescaler
uint_fast8_t
hardware_calc_sound_params(
	uint_least16_t tonefreq01,	/* tonefreq01 - частота в десятых долях герца. Минимум - 400 герц (определено набором команд CAT). */
	unsigned * pvalue)
{
	* pvalue = FTWAF001(tonefreq01 * 10u);	// В сотых долях герца
	return 0;
}

/* Получить значение входной ПЧ для обработки DSP */
int_fast32_t
dsp_get_ifreq(void)
{
#if WITHDSPEXTDDC
	return 0;
#else /* WITHDSPEXTDDC */
	return ARMSAIRATE / 4;
#endif /* WITHDSPEXTDDC */
}

/* Получить значение частоты выборок выходного потока DSP */
int_fast32_t
dsp_get_sampleraterx(void)
{
	return ARMI2SRATE;
}

/* Получить значение частоты выборок выходного потока DSP, увеличенное в scale раз */
int_fast32_t
dsp_get_sampleraterxscaled(uint_fast8_t scale)
{
	return ARMI2SRATEX(scale);
}

/* Получить значение частоты выборок входного потока DSP */
int_fast32_t
dsp_get_sampleratetx(void)
{
	return ARMI2SRATE;
}

/* Получить значение частоты выборок выходного потока DSP */
int_fast32_t
dsp_get_samplerate100(void)
{
	return ARMI2SRATE100;
}

// Печать принятых через любой модем символов
static void modems_spool(void * ctx)
{
	(void) ctx;

	uint8_t c;
	const int flag =
			dsp_rtty_rx_pop_char(& rx_paths [0].rtty_rx, & c) ||
			dsp_rtty_rx_pop_char(& rx_paths [1].rtty_rx, & c) ||
			dsp_ofdm_rx_pop_char(& rx_paths [0].ofdm_rx, & c) ||
			dsp_ofdm_rx_pop_char(& rx_paths [1].ofdm_rx, & c) ||
			0;

	if (flag)
	{
		dbg_putchar(c);
		//PRINTF("0x%02X ", (uint8_t) c);
		display_vtty_putchar(c);

	}
//	if (rtty_rx_byte_debug(self, & c))
//	{
//		dbg_putchar(c);
//	}
	//printf("integrator=%f, dc_bias=%f\n", rx_stream.detector.pll_integrator, rx_stream.detector.dc_bias);
}

#include <ctype.h>

void modemsendchar(char c)
{
	hftxpath_t * const txpath = & tx_path;
	const int uc = (unsigned char) toupper((unsigned char) c);
	display_vtty_putchar(c);
	switch (glob_dspmodes [0])
	{
	case DSPCTL_MODE_TX_RTTY:
		dsp_rtty_tx_push_char(& txpath->rtty_tx, uc);
		break;
	case DSPCTL_MODE_TX_BPSK:
		dsp_ofdm_tx_push_char(& txpath->ofdm_tx, uc);
		break;
	}
}

/**
 * @brief Инициализация OFDM подсистемы трансивера для канала 3.1 кГц.
 * Настраивает тракт на максимальную скорость 125 Бод в полосе 300..3112 Гц.
 */
void radio_ofdm_modem_configure(hfrxpath_t * const self)
{
    hftxpath_t * const txpath = hftrx_txgetpath();
    const uint32_t sample_rate      = ARMI2SRATE;    /* Частота дискретизации аудиокодека */
    const uint32_t fft_length       = 256;      /* Размер полезного окна интегрирования */
    const uint32_t cp_length        = 128;      /* Защитный интервал (2.66 мс против многолучевости) */
    const uint32_t tx_window_length = 32;       /* Длина окна приподнятого косинуса (TX_W_LEN) */

    const FLOAT_t output_magnitude  = 0.75f;    /* Амплитудный масштаб выходного IQ-вектора */

    /* 1. Инициализация передающего тракта (модулятора) */
    /* Автоматически сбросит фазы поднесущих и очистит внутреннюю tx_fifo */
    dsp_ofdm_tx_init(
        & txpath->ofdm_tx,
        sample_rate,
        fft_length,
        cp_length,
        tx_window_length,
        output_magnitude
    );

    /* 2. Инициализация приёмного тракта (демодулятора) */
    /* Настраивает следящую сетку и очищает встроенную rx_fifo внутри fsm */
    dsp_ofdm_rx_init(
		& self->ofdm_rx,
        sample_rate,
        fft_length,
        cp_length
    );

    /* Модем аппаратно готов к потоковой обработке отсчётов в DMA прерываниях */
}

static void
hftxpath_init(hftxpath_t * const self)
{
    const uint32_t sample_rate = ARMI2SRATE;
	self->sign1 = self;
	self->sign2 = self;


	fader_init(& self->shapeSidetone, getshapeSidetoneInpit, getShapeEnvelop0);
	fader_init(& self->shapeTXEnvelop, getsTXEnvelopInpit, getShapeEnvelop0);
	fader_init(& self->shapeCWSSBEnvelop, getshapeCWSSBSidetoneInpit, getShapeEnvelop0);
	fader_init(& self->shapeMoni, seq_monifaderopen, hamradio_get_rxfadertime);

	self->angle_aflotx = 0;

	self->gnfmdeviationftw = FTWAF(7500);	// 7.5 kHz (-7.5..+7.5) deviation
	self->enveloplen0 = NSAITICKS(5) + 1;	/* Изменяется через меню. */
	{
		// RTTY
		dsp_rtty_tx_init(& self->rtty_tx, sample_rate, 400, 50, 1);
		dsp_rtty_tx_set_reverse(& self->rtty_tx, 1);
	}

#if WITHDSPLOCALTXFIR
	local_tx_iq_fir_init(& self->tx_iq_fir);
#endif /* WITHDSPLOCALTXFIR */
	voxmeter_initialize(self);
	agc_tx_initialize(self);	// RX and TX parameters
}

static void
hfrxpath_init(hfrxpath_t * const self)
{
    const uint32_t sample_rate = ARMI2SRATE;
	self->sign1 = self;
	self->sign2 = self;

	self->angle_aflorx = 0;
	fader_init(& self->rxFader, getRxGateOpen, hamradio_get_rxfadertime);
	self->manualsquelch = 0;
	{
		// AGC
		agc_rx_initialize(self, sample_rate);	// RX and TX parameters

	}
	{
		// RTTY
		dsp_rtty_rx_init(& self->rtty_rx, sample_rate, 400, 50);
		dsp_rtty_rx_set_reverse(& self->rtty_rx, 1);

	}
	{
		// OFDM BPSK
		radio_ofdm_modem_configure(self);
	}
	{
		// ISB
		dsp_isb_rx_init(& self->isb_rx);
	}
	/* Преобразование выхода demodulator_FM() */
	adpt_initialize(& self->nfmdemod, 32, 0, "nfmdemod");
#if WITHDSPLOCALRXFIR
	local_rx_iq_fir_init(& self->rx_iq_fir);
#endif /* WITHDSPLOCALRXFIR */
}

// Передача параметров в DSP модуль
// Обновление параметров приёмника (кроме фильтров).
static void 
hfrxpath_update(
		hfrxpath_t * const self,
		const uint_fast8_t selfi)				// 0/1: main_RX/sub_RX
{
	// Параметры АРУ приёмника
	{
		const int gainmax = glob_digigainmax;	// Верхний предел регулировки усиления
		const int gainmin = 0;	// Нижний предел регулировки усиления
		const int gaindb = ((gainmax - gainmin) * (int) (glob_ifgain - BOARD_IFGAIN_MIN) / (int) (BOARD_IFGAIN_MAX - BOARD_IFGAIN_MIN)) + gainmin;	// -20..+100 dB
		const FLOAT_t manualrfgain = db2ratio(gaindb);
		// glob_fsadcpower10
		const FLOAT_t agc_agcfence = agclevel_from_abspower10(glob_agcfence10);	// из абсолютного уровня преобразовать в отношение к FS
		
		rxagc_parameters_update(self, & self->rxagcparams, manualrfgain, (FLOAT_t) agc_agcfence, selfi);	// приёмник #0,#1

		//PRINTF("glob_agcfence=%+d, glob_fsadcpower10=%d, agcfence=%f\n", (int) glob_agcfence, (int) glob_fsadcpower10, agc_agcfence);

	}

	// Параметры S-метра приёмника
	{
		smeter_parameters_update(& self->rxsmeterparams, ARMSAIRATE);
	}

	// NFM
	{
        hftrx_nfm_path_update_from_global(& self->nfm_rx);
//		self->saved_delta_fi = 0;
//		self->prev_fi = 0;
	}

	// Параметры SAM приёмника
	{
		const int pll = 4000;
		const int zeta_help = 65;
		const FLOAT_t zeta = (FLOAT_t) zeta_help / (FLOAT_t) 100; // PLL step response: smaller, slower response 1.0 - 0.1
		const FLOAT_t omegaN = 200; // PLL bandwidth 50.0 - 1000.0
		const FLOAT_t tauR = (FLOAT_t) 0.02; // original 0.02;
		const FLOAT_t tauI = (FLOAT_t) 1.4; // original 1.4;  
		samdetector_create(& self->samdetector, 0, - pll, + pll, zeta, omegaN, tauR, tauI);
	}

	hftrx_nfm_path_update_from_global(& self->nfm_rx);

	// Пороговый шумодав (Squelch)
	{
		const agcparams_t * const agcp = & self->rxsmeterparams;

		const FLOAT_t upper_log = agccalcstrength_log(& agcp->levels, agcp->levels.levelfence_ratio);
		const FLOAT_t lower_log = agccalcstrength_log(& agcp->levels, agcp->levels.mininput_ratio);
		self->manualsquelch = (int) glob_squelch_level * (upper_log - lower_log) / SQUELCHMAX + lower_log;
	}

	{
		// RTTY
		dsp_rtty_rx_init(& self->rtty_rx, ARMSAIRATE, glob_rtty_shift, glob_rtty_baudrate10 / (FLOAT_t) 10);
		dsp_rtty_rx_set_reverse(& self->rtty_rx, glob_rtty_inverted);
	}

	{
		// OFDM BPSK
		radio_ofdm_modem_configure(self);
	}
	{
		// ISB
		dsp_isb_rx_init(& self->isb_rx);
	}
	// Noise Blanker (NB)
	setNBfence(glob_wnbfence10);

	// Уровень сигнала самоконтроля
#if WITHWAVPLAYER
	// В этих вариантвх самоконтроля нет.
	sidetonevolume = 0;
#else /* */
	sidetonevolume = (glob_sidetonelevel / (FLOAT_t) 100);
#endif /*  */
}

// Передача параметров в DSP модуль
// Обновление параметров передатчика (кроме фильтров).
static void 
hftxpath_update(hftxpath_t * const txpath)
{
	const FLOAT_t txlevelfence = 1;	// контролировать по отсутствию индикации переполнения DUC при передаче

	const FLOAT_t c1MODES = (FLOAT_t) glob_DUCscale / (BOARDDUCSCALEDENOM * 100);	// предотвращение переполнения в DUC тракте
	const FLOAT_t c1DIGI = c1MODES * glob_digiscale / 100;
	const FLOAT_t c1CW = c1MODES * glob_cwscale / 100;
	const FLOAT_t c1SSB = c1MODES * glob_ssbcale / 100;

	txlevelfenceAM = 	txlevelfence * c1CW;	// Для режимов с lo6=0 - у которых нет подавления нерабочей боковой
	txlevelfenceNFM = 	txlevelfence * c1CW;
	txlevelfenceCW = 	txlevelfence * c1CW;
	txlevelfenceBPSK = 	txlevelfence * c1CW;
	txlevelfenceSSB = 	txlevelfence * c1SSB;
	txlevelfenceDIGI = 	txlevelfence * c1DIGI;
	txlevelfenceBPSK = 	txlevelfence * c1CW;

	// Параметры АРУ микрофона
	mikeagc_parameters_update(& txpath->mikeagcparams, (int) glob_mikeagcgain);
	TX_Audio_System_Init();
	{
		// Настройка ограничителя
		struct mikeclipparams * const mcp = & txpath->mcp;
		const FLOAT_t FS_ratio = txpath->mikeagcparams.levels.levelfence_ratio;	// txlevelfenceSSB
		const FLOAT_t grade = 1 - (glob_mikehclip / (FLOAT_t) 100);
		mcp->mickeclipscale = 1 / grade;
		mcp->mickecliplevelp = FS_ratio * grade;
		mcp->mickeclipleveln = - FS_ratio * grade;
	}
	{
		// компрессор
	#if WITHCOMPRESSOR
		audio_compressor_set_attack(NSAITICKS(glob_compattack));
		audio_compressor_set_release(NSAITICKS(glob_comprelease));
		audio_compressor_set_hold(NSAITICKS(glob_comphold));
		audio_compressor_set_gainreduce(db2ratio(- (int) glob_compgain));
		audio_compressor_set_threshold(db2ratio(- (int) glob_compthreshold));
		audio_compressor_recalc();
	#endif /* WITHCOMPRESSOR */
	}
	{
		// ревербератор
	#if WITHREVERB
		audio_reverb_set_loss(glob_reverb ? db2ratio(- (int) glob_reverbloss) : 0);
		audio_reverb_set_delay(glob_reverbdelay);
	#endif /* WITHREVERB */
	}

	{
		// AM parameters
		const FLOAT_t amshapesignal = (FLOAT_t) (int) glob_amdepth / (100 + (int) glob_amdepth);
		amshapesignalHALF = amshapesignal / 2;
		amcarrierHALF = txlevelfenceAM - txlevelfenceAM * amshapesignal;
	}
	{
		// RTTY

		dsp_rtty_tx_init(& txpath->rtty_tx, ARMSAIRATE, glob_rtty_shift, glob_rtty_baudrate10 / (FLOAT_t) 10, 1);
		dsp_rtty_tx_set_reverse(& txpath->rtty_tx, glob_rtty_inverted);
	}

	subtonevolume = (glob_subtonelevel / (FLOAT_t) 100);

	// Девиация в NFM
	//gnfmdeviationftw = FTWAF(glob_fullbw6 [target_pathi] / 2);
	txpath->gnfmdeviationftw = FTWAF(glob_fmdeviation);
	// CW & sidetone edge
	txpath->enveloplen0 = NSAITICKS(glob_cwedgetime) + 1;		/* количество сэмплов, за которое меняется огибающая */
}

#include "dspdefines.h"
#include "jtty_modem.h"

/* Separate static contexts for RX and TX channels */
static jtty_rx_ctx_t jtty_rx;
static jtty_tx_ctx_t jtty_tx;

/* External TX envelope state (managed by your transceiver hardware/DSP) */
static FLOAT_t tx_ramp_gain = 0.0;

/* Call once during DSP / transceiver initialization */
static void app_jtty_init(const FLOAT_t sample_rate, const FLOAT_t audio_tone_hz)
{
    /* Initialize RX and TX independently (e.g. Fs = 48000 Hz, center = 1500 Hz) */
    jtty_rx_init(&jtty_rx, sample_rate, audio_tone_hz);
    jtty_tx_init(&jtty_tx, sample_rate, audio_tone_hz);
}

/* Example: enqueue a CQ message for transmission */
static void app_jtty_send_cq(void)
{
    /* Automatically padded to 6-char frame boundary */
    (void) jtty_tx_put_string(&jtty_tx, "CQ CQ DE UA1ARN K");
}

/* Call from your main RX sample-by-sample DSP interrupt/callback */
static void app_jtty_rx_sample_handler(const COMPLEX_t rx_iq_in)
{
    jtty_rx_process_sample(&jtty_rx, rx_iq_in);

    /* Drain any newly decoded ASCII characters */
    int ch = jtty_rx_get_char(&jtty_rx);
    while (ch >= 0)
    {
        /* Forward decoded ASCII character (char)ch to GUI / UART / CAT terminal */
        /* terminal_putchar((char) ch); */
        ch = jtty_rx_get_char(&jtty_rx);
    }
}

/* Call from your main TX sample-by-sample DSP interrupt/callback */
static COMPLEX_t app_jtty_tx_sample_handler(const FLOAT_t external_envelope_gain)
{
    COMPLEX_t iq_out = { 0.0, 0.0 };

    /* Check if modulator has active frames in queue (use this to trigger PTT / ramp-up) */
    if (jtty_tx_is_busy(&jtty_tx) != 0)
    {
        const COMPLEX_t raw_iq = jtty_tx_process_sample(&jtty_tx);

        /* Apply your project's existing envelope/ramp shaping */
        iq_out.i = raw_iq.i * external_envelope_gain;
        iq_out.q = raw_iq.q * external_envelope_gain;
    }

    return iq_out;
}

/* вызывается при разрешённых прерываниях. */
void hftrx_init(void)
{
	PRINTF("hftrx_init: ARMI2SRATE=%lu, ARMI2SRATE100=%lu.%02lu\n", (unsigned long) ARMI2SRATE, (unsigned long) (ARMI2SRATE100 / 100), (unsigned long) (ARMI2SRATE100 % 100));
	//PRINTF("DMABUFFSIZE32RX=%d, DMABUFFSTEP32RX=%d\n", (int) DMABUFFSIZE32RX, (int) DMABUFFSTEP32RX);

	//fft_lookup = spx_fft_init(2*SPEEXNN);
#if 0
    //ARM_MORPH(arm_hamming)(tx_mike_window_buf, Ntap_tx_MIKE);
    ARM_MORPH(arm_blackman_harris_92db)(tx_mike_window_buf, Ntap_tx_MIKE);
    ARM_MORPH(arm_blackman_harris_92db)(rx_audio_window_buf, Ntap_rx_AUDIO);
    ARM_MORPH(arm_blackman_harris_92db)(wiver_window_buf, Ntap_trxi_IQ);
#else
    //ARM_MORPH(localwindow_hamming)(tx_mike_window_buf, Ntap_tx_MIKE);
    ARM_MORPH(localwindow_harris)(tx_mike_window_buf, Ntap_tx_MIKE);
    ARM_MORPH(localwindow_harris)(rx_audio_window_buf, Ntap_rx_AUDIO);
    ARM_MORPH(localwindow_harris)(wiver_window_buf, Ntap_trxi_IQ);
#endif

	omega2ftw_k1 = POWF(2, NCOFTWBITS);	// SAM detector support
	precalc_agclogof10 = LOGF(10);	// AGC support


	hftxpath_init(& tx_path);


	{
		uint_fast8_t pathi;
		for (pathi = 0; pathi < NTRX; ++ pathi)
		{
		    hfrxpath_t * const path = & rx_paths [pathi];
		    hfrxpath_init(path);
			hfrxpath_update(path, pathi);
		}
	}

	ARM_MORPH(arm_fir_init)(& tx_fir_instance, Ntap_tx_MIKE, tx_firEQcoeff, tx_fir_state, tx_MIKE_blockSize);

	hftxpath_update(& tx_path);
	fpgawivers_init();

	{
		//const uint_fast8_t spf = ! gwprof;	// индекс профиля для подготовки параметров DSP
		uint_fast8_t pathi;


		for (pathi = 0; pathi < NTRX; ++ pathi)
		{
			// второй фильтр грузится только в режиме приёма (обеспечиватся внешним циклом).
			audio_setup_wiver(pathi, 0);	/* Установка параметров ФНЧ в тракте обработки сигнала алгоритм Уивера */
			audio_setup_lo6_rx(pathi);
		}
		//gwprof = spf;
	}

	{
		static dpcobj_t rttydpcobj;

		dpcobj_initialize(& rttydpcobj, modems_spool, NULL, "rttydpcobj");
		board_dpc_addentry(& rttydpcobj, board_dpc_coreid());

		modem_update();

	}

#if 0
	{
		float32_t vs [4] = { 1, 2, 3, 4 };
		float32x4_t v1 = vld1q_f32(vs);
		float32x4_t v2 = vrev64q_f32(v1);
		// output: neontest: 2 1 4 3
		PRINTF(PSTR("neontest: %d %d %d %d\n"), (int) vgetq_lane_f32(v2, 0), (int) vgetq_lane_f32(v2, 1), (int) vgetq_lane_f32(v2, 2), (int) vgetq_lane_f32(v2, 3));
	}
#endif
}

void 
prog_dsplreg(void)
{
	const uint_fast8_t pathn = isdspmodetx(glob_dspmodes [0]) ? 1 : NTRX;	// при передаче только тракт с идексом 0
	uint_fast8_t pathi;
	for (pathi = 0; pathi < pathn; ++ pathi)
	{
	    hfrxpath_t * const path = & rx_paths [pathi];
		hfrxpath_update(path, pathi);
	}

	hftxpath_update(& tx_path);
}

void 
prog_fltlreg(void)
{
	const uint_fast8_t tx = isdspmodetx(glob_dspmodes [0]);
	// Обновление расчитываемых параметров
	//const uint_fast8_t spf = ! gwprof;	// индекс профиля для подготовки параметров DSP

	audio_setup_txfir(glob_dsptxmode);
	if (tx)
	{
		audio_setup_wiver(0, 1);	/* Установка параметров ФНЧ в тракте обработки сигнала алгоритм Уивера */
		audio_setup_lo6_tx();
	}
	else
	{
		uint_fast8_t pathi;
		for (pathi = 0; pathi < NTRX; ++ pathi)
		{
			audio_setup_wiver(pathi, 0);	/* Установка параметров ФНЧ в тракте обработки сигнала алгоритм Уивера */
			audio_setup_lo6_rx(pathi);
			filters_update_rx(pathi);
		}
	}
	//gwprof = spf;

	modem_update();
}
// UAC IN samplerate
// todo: сделать нормальный расчёт для некруглых значений ARMI2SRATE
int_fast32_t dsp_get_samplerateuacin_audio48(void)
{
	return dsp_get_sampleraterx();
}
// UAC IN samplerate
// todo: сделать нормальный расчёт для некруглых значений ARMI2SRATE
int_fast32_t dsp_get_samplerateuacin_RTS96(void)
{
	return dsp_get_sampleraterxscaled(2);
}

// UAC IN samplerate
// todo: сделать нормальный расчёт для некруглых значений ARMI2SRATE
int_fast32_t dsp_get_samplerateuacin_RTS192(void)
{
	return dsp_get_sampleraterxscaled(4);
}

int_fast32_t dsp_get_samplerateuacin_rts(void)		// RTS samplerate
{
#if WITHRTS192
	return dsp_get_samplerateuacin_RTS192();
#elif WITHRTS96
	return dsp_get_samplerateuacin_RTS96();
#else
	return dsp_get_samplerateuacin_audio48();
#endif
}

#else /* WITHINTEGRATEDDSP */

void 
prog_dsplreg(void)
{
}

void 
prog_fltlreg(void)
{
}


/* Получить значение частоты выборок выходного потока DSP */
int_fast32_t
dsp_get_sampleraterx(void)
{
	return 48000;
}
// UAC IN samplerate
// todo: сделать нормальный расчёт для некруглых значений ARMI2SRATE
int_fast32_t dsp_get_samplerateuacin_audio48(void)
{
	return 48000;
}
// UAC IN samplerate
// todo: сделать нормальный расчёт для некруглых значений ARMI2SRATE
int_fast32_t dsp_get_samplerateuacin_RTS96(void)
{
	return 96000;
}

// UAC IN samplerate
// todo: сделать нормальный расчёт для некруглых значений ARMI2SRATE
int_fast32_t dsp_get_samplerateuacin_RTS192(void)
{
	return 192000;
}

int_fast32_t dsp_get_samplerateuacin_rts(void)		// RTS samplerate
{
	return 96000;
}
/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */
int_fast16_t dsp_rssi10(int_fast16_t * tracemax, uint_fast8_t pathi)
{
	FLOAT_t tmaxf;
	const int_fast16_t rssi10 = 0;
	int_fast16_t tracemaxi10 = 0;
	tracemaxi10 = rssi10 > tracemaxi10 ? rssi10 : tracemaxi10;	// защита от рассогласования значений
	* tracemax = tracemaxi10;
	return rssi10;
}

#endif /* WITHINTEGRATEDDSP */


void 
prog_codec1reg(void)
{
#if defined(CODEC1_TYPE)
	const codec1if_t * const ifc1 = board_getaudiocodecif();
	const uint_fast16_t gainL = glob_afgainL;
	const uint_fast16_t gainR = glob_afgainR;

	// also use glob_mik1level
	ifc1->setvolume(gainL, gainR, glob_afmute, glob_dsploudspeaker_off);
	ifc1->setlineinput(glob_lineinput, glob_mikeboost20db, glob_mik1level, glob_lineamp);
#if defined (BOARD_AFPROC_BANDS) && 0
	//ifc1->setprocparams(glob_mikeequal, glob_codec1_gains);	/* параметры обработки звука с микрофона (эхо, эквалайзер, ...) */
#endif /* defined (BOARD_AFPROC_BANDS) */
#endif /* defined(CODEC1_TYPE) */
}


static uint_fast8_t flag_dsp1reg;	/* признак модификации теневых значений. Требуется вывод в регистры */
static uint_fast8_t flag_flt1reg;	/* признак модификации теневых значений. Требуется вывод в регистры */
static uint_fast8_t flag_codec1reg;	/* признак модификации теневых значений. Требуется вывод в регистры */

void prog_dsplreg_update(void)
{	
	uint_fast8_t f;
	f = flag_dsp1reg;
	flag_dsp1reg = 0;
	if (f != 0)
	{
		prog_dsplreg();
	}
}

void prog_fltlreg_update(void)
{	
	uint_fast8_t f;
	f = flag_flt1reg;
	flag_flt1reg = 0;
	if (f != 0)
	{
		prog_fltlreg();
	}
}

void prog_codecreg_update(void)		// услолвное обновление регистров аудио кодека
{
	uint_fast8_t f;
	f = flag_codec1reg;
	flag_codec1reg = 0;
	if (f != 0)
	{
		prog_codec1reg();
	}
}

/* Установка запроса на обновление сигналов управления */
void
board_dsp1regchanged(void)
{
	flag_dsp1reg = 1; 
}

/* Установка запроса на обновление сигналов управления */
void
board_flt1regchanged(void)
{
	flag_flt1reg = 1; 
}

/* Установка запроса на обновление сигналов управления */
void
board_codec1regchanged(void)
{
	flag_codec1reg = 1; 
}

////////////////////////////////

static uint_fast8_t		target_pathi = 0;			/* Тракт, к которому относятся все последующие вызовы. При перередаяе используется индекс 0 */

/* Тракт, к которому относятся все последующие вызовы. При перередаяе используется индекс 0 */
void board_set_trxpath(uint_fast8_t v)
{
	target_pathi = v;
}


/*	Мощность, соответствующая full scale от IF ADC */
void
board_set_fsadcpower10(int_fast16_t v)
{
	if (glob_fsadcpower10 != v)
	{
		glob_fsadcpower10 = v;
		board_dsp1regchanged();
	}
}

void
board_set_specpeakhold01rx(uint_fast8_t v)
{
	if (glob_specpeakhold01rx != v)
	{
		glob_specpeakhold01rx = v;
		board_dsp1regchanged();
	}
}

void
board_set_specpeakhold01tx(uint_fast8_t v)
{
	if (glob_specpeakhold01tx != v)
	{
		glob_specpeakhold01tx = v;
		board_dsp1regchanged();
	}
}

void
board_set_ifgain(uint_fast16_t v)
{
	if (glob_ifgain != v)
	{
		glob_ifgain = v;
		board_dsp1regchanged();
	}
}

void
board_set_agcfence10(int_fast16_t v)	// Точка пергиба характеристики АРУ. INT16_MAX - отключено
{
	if (glob_agcfence10 != v)
	{
		glob_agcfence10 = v;
		board_dsp1regchanged();
	}
}

void
board_set_agcrate(uint_fast8_t n)	/* на n децибел изменения входного сигнала 1 дБ выходного. UINT8_MAX - "плоская" АРУ */
{
	if (glob_agcrate [target_pathi] != n)
	{
		glob_agcrate [target_pathi] = n;
		board_dsp1regchanged();
	}
}

// scale в процентах
/* Для эксперементов по улучшению приема АМ */
void
board_set_agc_scale(uint_fast8_t n)	/* подстройка параметра АРУ */
{
	if (glob_agc_scale [target_pathi] != n)
	{
		glob_agc_scale [target_pathi] = n;
		board_dsp1regchanged();
	}
}

// chargespeedfast в милисекундах
void
board_set_agc_t0(uint_fast8_t n)	/* подстройка параметра АРУ */
{
	if (glob_agc_t0 [target_pathi] != n)
	{
		glob_agc_t0 [target_pathi] = n;
		board_dsp1regchanged();
	}
}

// chargespeedslow в милисекундах
void
board_set_agc_t1(uint_fast8_t n)	/* подстройка параметра АРУ */
{
	if (glob_agc_t1 [target_pathi] != n)
	{
		glob_agc_t1 [target_pathi] = n;
		board_dsp1regchanged();
	}
}

// dischargespeedslow в сотнях милисекунд (0.1 секунды)
void
board_set_agc_t2(uint_fast8_t n)	/* подстройка параметра АРУ */
{
	if (glob_agc_t2 [target_pathi] != n)
	{
		glob_agc_t2 [target_pathi] = n;
		board_dsp1regchanged();
	}
}

// dischargespeedfast в милисекундах
void
board_set_agc_t4(uint_fast8_t n)	/* подстройка параметра АРУ */
{
	if (glob_agc_t4 [target_pathi] != n)
	{
		glob_agc_t4 [target_pathi] = n;
		board_dsp1regchanged();
	}
}

void
board_set_agc_thung(uint_fast8_t n)	/* подстройка параметра АРУ HUNG TIME */
{
	if (glob_agc_thung [target_pathi] != n)
	{
		glob_agc_thung [target_pathi] = n;
		board_dsp1regchanged();
	}
}

void 
board_set_squelch_level(uint_fast8_t n)	/* уровень открывания шумоподавителя */
{
	if (glob_squelch_level != n)
	{
		glob_squelch_level = n;
		board_dsp1regchanged();
	}
}

#if WITHNOTCHONOFF || WITHNOTCHFREQ

// Работает при BOARD_NOTCH_MANUAL
void 
board_set_notch_freq(uint_fast16_t n)	/* частота NOTCH фильтра */
{
	if (glob_notch_freq != n)
	{
		glob_notch_freq = n;
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}

// Работает при BOARD_NOTCH_MANUAL
void 
board_set_notch_width(uint_fast16_t n)	/* полоса NOTCH фильтра */
{
	if (glob_notch_width != n)
	{
		glob_notch_width = n;
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}

//	#define BOARD_NOTCH_OFF		0
//	#define BOARD_NOTCH_MANUAL	1
//	#define BOARD_NOTCH_AUTO	2
void 
board_set_notch_mode(uint_fast8_t n)	/* включение NOTCH фильтра */
{
	if (glob_notch_mode != n)
	{
		glob_notch_mode = n;
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}

#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */

void 
board_set_sidetonelevel(uint_fast8_t n)	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
{
	if (glob_sidetonelevel != n)
	{
		glob_sidetonelevel = n;
		board_dsp1regchanged();
	}
}

void 
board_set_moniflag(uint_fast8_t v)	/* разрешение самопрослушивания */
{
	const uint_fast8_t n = !! v;
	if (glob_moniflag != n)
	{
		glob_moniflag = n;
		board_dsp1regchanged();
	}
}

void
board_set_cwssbtx(uint_fast8_t v)	/* разрешение передачи телеграфа как тона в режиме SSB */
{
	const uint_fast8_t n = !! v;
	if (glob_cwssbtx != n)
	{
		glob_cwssbtx = n;
		board_dsp1regchanged();
	}
}

void
board_set_cwedgetime(uint_fast8_t n)	/* Время нарастания/спада огибающей телеграфа при передаче - в 1 мс */
{
	if (glob_cwedgetime != n)
	{
		glob_cwedgetime = n;
		board_dsp1regchanged();
	}
}

#if WITHIF4DSP

void
board_set_subtonelevel(uint_fast8_t n)	/* Уровень сигнала CTCSS в процентах - 0%..100% */
{
	if (glob_subtonelevel != n)
	{
		glob_subtonelevel = n;
		board_dsp1regchanged();
	}
}

void 
board_set_amdepth(uint_fast8_t n)	/* Глубина модуляции в АМ - 0..100% */
{
	if (glob_amdepth != n)
	{
		glob_amdepth = n;
		board_dsp1regchanged();
	}
}

void
board_set_nfmdeviation(int_fast16_t n)	/* deviation */
{
	if (glob_fmdeviation != n)
	{
		glob_fmdeviation = n;
		board_dsp1regchanged();
	}
}

void 
board_set_digiscale(uint_fast16_t n)	/* Увеличение усиления при передаче в цифровых режимах */
{
	if (glob_digiscale != n)
	{
		glob_digiscale = n;
		board_dsp1regchanged();
	}
}

void
board_set_cwscale(uint_fast16_t n)	/* Увеличение усиления при передаче в CW, NFM, AM */
{
	if (glob_cwscale != n)
	{
		glob_cwscale = n;
		board_dsp1regchanged();
	}
}

void
board_set_ssbscale(uint_fast16_t n)	/* Увеличение усиления при передаче в SSB */
{
	if (glob_ssbcale != n)
	{
		glob_ssbcale = n;
		board_dsp1regchanged();
	}
}

//void
//board_set_dacscale(uint_fast16_t n)	/* Использование амплитуды сигнала с ЦАП передатчика - 0..100.00% */
//{
//	if (glob_dacscale != n)
//	{
//		glob_dacscale = n;	// BOARDDACSCALEMIN..BOARDDACSCALEMAX
//		board_dsp1regchanged();
//	}
//	//PRINTF("board_set_dacscale = %u\n", (unsigned) glob_dacscale);
//}

void
board_set_DUCscale(int_fast32_t n)	/* 0..10000 используется при калибровке параметров интерполятора */
{
	//PRINTF("board_set_DUCscale:%u\n", (unsigned) n);
	if (glob_DUCscale != n)
	{
		glob_DUCscale = n;
		board_dsp1regchanged();
	}
}

#endif /* WITHIF4DSP */

void
board_set_mik1level(uint_fast16_t n)	/* усиление микрофонного усилителя */
{
	if (glob_mik1level != n)
	{
		glob_mik1level = n;
		board_codec1regchanged();
	}
}

// Параметр для регулировки уровня на выходе аудио-ЦАП
void
board_set_afgain(uint_fast16_t gainL, uint_fast16_t gainR)
{
	if (glob_afgainL != gainL || glob_afgainL != gainR)
	{
		glob_afgainL = gainL;
		glob_afgainR = gainR;
		board_codec1regchanged();
	}
}

// Альтернативные источники сигнала при передаче
void
board_set_txaudio(uint_fast8_t v)
{
	if (glob_txaudio != v)
	{
		glob_txaudio = v;
		board_dsp1regchanged();
	}
}

// Параметр для регулировки уровня на входе аудио-ЦАП при работе с LINE IN
void
board_set_lineamp(uint_fast16_t v)
{
	if (glob_lineamp != v)
	{
		glob_lineamp = v;
		board_codec1regchanged();
	}
}


// Включение line input (rear panel mini-din 6 pin input) вместо микрофона
void
board_set_lineinput(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_lineinput != v)
	{
		glob_lineinput = v;
		board_codec1regchanged();
	}
}

// Включение предусилителя за микрофоном
void
board_set_mikeboost20db(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_mikeboost20db != v)
	{
		glob_mikeboost20db = v;
		board_codec1regchanged();
	}
}

/* Включение программной АРУ перед модулятором */
void
board_set_mikeagc(uint_fast8_t n, uint_fast8_t gain)
{
	const uint_fast8_t v = n != 0;
	if (glob_mikeagc != v || glob_mikeagcgain != gain)
	{
		glob_mikeagc = v;
		glob_mikeagcgain = gain;
		board_dsp1regchanged();
	}
}

void
board_set_mikeacomp(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_mikecomp != v)
	{
		glob_mikecomp = v;
		board_dsp1regchanged();
	}
}

/* Ограничитель в тракте микрофона  (0 - не действует, 90 – ограничение наступает на 10 процентах от полной амплитуды) */
void
board_set_mikehclip(uint_fast8_t v)
{
	if (glob_mikehclip != v)
	{
		glob_mikehclip = v;
		board_dsp1regchanged();
	}
}

void
board_set_skipfilteraf(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_skipfilteraf != v)
	{
		glob_skipfilteraf = v;
		board_flt1regchanged();
	}
}

#if WITHCOMPRESSOR
/* компрессор */
void
board_set_compressor(uint_fast8_t attack, uint_fast8_t release, uint_fast8_t hold, uint_fast8_t gain, uint_fast8_t threshold)
{
	if (glob_compattack != attack || glob_comprelease != release || glob_comphold != hold || glob_compgain != gain || glob_compthreshold != threshold)
	{
		glob_compattack = attack;
		glob_comprelease = release;
		glob_comphold = hold;
		glob_compgain = gain;
		glob_compthreshold = threshold;
		board_dsp1regchanged();
	}
}
#endif /* WITHCOMPRESSOR */

/* ревербератор */
void
board_set_reverb(uint_fast8_t reverb, uint_fast8_t reverbdelay, uint_fast8_t reverbloss)
{
#if WITHREVERB
	if (glob_reverb != reverb || glob_reverbdelay != reverbdelay || glob_reverbloss != reverbloss)
	{
		glob_reverb = reverb;
		glob_reverbdelay = reverbdelay;
		glob_reverbloss = reverbloss;
		board_dsp1regchanged();
	}
#endif /* WITHREVERB */
}

/* изменение тембра звука - на Samplerate/2 АЧХ падает на столько децибел  */
void
board_set_afresponcerx(int_fast8_t v)
{
	if (glob_afresponcesrx [target_pathi] != v)
	{
		glob_afresponcesrx [target_pathi] = v;
		board_flt1regchanged();
	}
}
/* изменение тембра звука - на Samplerate/2 АЧХ падает на столько децибел  */
void
board_set_afresponcetx(int_fast8_t v)
{
	if (glob_afresponcetx != v)
	{
		glob_afresponcetx = v;
		board_flt1regchanged();
	}
}

/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
void board_set_uacplayer(uint_fast8_t v)
{
#if WITHUSBUAC
	uacoutplayer = v;
#endif /* WITHUSBUAC */
}

/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
void board_set_btaudioplayer(uint_fast8_t v)
{
#if WITHUSEUSBBT && WITHUSEUSBBTAUDIO
	btaudioplayer = v;
#endif /* WITHUSEUSBBT */
}

/* автоматическое изменение источника при появлении звука со стороны компьютера */
void board_set_datatx(uint_fast8_t v)
{
#if WITHUSBUAC && WITHTX
	datavox = v;
#endif /* WITHUSBUAC && WITHTX */
}

// включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)
void
board_set_mikeequal(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_mikeequal != v)
	{
		glob_mikeequal = v;
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}
#if WITHINTEGRATEDDSP
// Эквалайзер НЧ тракта передатчика
//	• НЧ-блок: 100 Гц, 200 Гц, 300 Гц
//	• СЧ-блок: 600 Гц, 1000 Гц (1 кГц), 1400 Гц
//	• ВЧ-блок: 1900 Гц, 2400 Гц, 2900 Гц, 3400 Гц (последняя полоса работает, только если включена расширенная передача ESSB).
void board_set_mikeequalparam(unsigned band, int_fast32_t gain)
{
	ASSERT(ARRAY_SIZE(tx_eq) > band);
	if (tx_eq [band].gain_db != gain)
	{
		tx_eq [band].gain_db = gain;
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}

/* отключить звук в наушниках и динамиках */
void
board_set_afmute(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_afmute != v)
	{
		glob_afmute = v;
		board_codec1regchanged();
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}

// Параметр для установки режима работы приёмника A/передатчика A
void
board_set_dspmode(uint_fast8_t mode, uint_fast8_t txmode)
{
	//PRINTF("board_set_dspmode: mode=%d, txmode=%d\n", mode, txmode);
	if (glob_dspmodes [target_pathi] != mode || glob_dsptxmode != txmode)
	{
		glob_dspmodes [target_pathi] = mode;
		glob_dsptxmode = txmode;
		board_flt1regchanged();		// параметры этой функции используются в audio_setup_lo6();
	}
}


void board_set_lo6(int_fast32_t f)
{
	if (glob_lo6 [target_pathi] != f)
	{
		glob_lo6 [target_pathi] = f;
		board_flt1regchanged();
	}
}

/* Установка частоты среза фильтров ПЧ в алгоритме Уивера - параметр полная полоса пропускания */
/* Установка девиации в NFM */
void board_set_fullbw6(int_fast16_t n)
{
	if (glob_fullbw6 [target_pathi] != n)
	{
		glob_fullbw6 [target_pathi] = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

void board_set_flttransition(uint_fast16_t n)	/* Ширина переходной полосы */
{
	if (glob_flttransition [target_pathi] != n)
	{
		glob_flttransition [target_pathi] = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

void 
board_set_aflowcutrx(int_fast16_t n)	/* Нижняя частота среза фильтра НЧ по приему */
{
	if (glob_aflowcutrx [target_pathi] != n)
	{
		glob_aflowcutrx [target_pathi] = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

void 
board_set_afhighcutrx(int_fast16_t n)	/* Верхняя частота среза фильтра НЧ по приему */
{
	if (glob_afhighcutrx [target_pathi] != n)
	{
		glob_afhighcutrx [target_pathi] = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

/* Обработка использует фильтр с центральной частотой и полосой (0) или пвры частот */
void board_set_afwide(uint_fast8_t n)
{
	const uint_fast8_t v = n != 0;
	if (glob_afwiderx [target_pathi] != n)
	{
		glob_afwiderx [target_pathi] = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

void 
board_set_aflowcuttx(int_fast16_t n)	/* Нижняя частота среза фильтра НЧ по передаче */
{
	if (glob_aflowcuttx != n)
	{
		glob_aflowcuttx = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

void 
board_set_afhighcuttx(int_fast16_t n)	/* Верхняя частота среза фильтра НЧ по передаче */
{
	if (glob_afhighcuttx != n)
	{
		glob_afhighcuttx = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

/* диапазон ручной регулировки цифрового усиления - максимальное значение */
void
board_set_digigainmax(uint_fast8_t v)
{
	if (glob_digigainmax != v)
	{
		glob_digigainmax = v;
		board_dsp1regchanged();
	}
}

void
board_set_gainnfmrx(int_fast16_t n)	/* дополнительное усиление по НЧ в режиме приёма NFM */
{
	if (glob_gainnfmrx [target_pathi] != n)
	{
		glob_gainnfmrx [target_pathi] = n;
		board_flt1regchanged();	// параметры этой функции используются в audio_setup_lo6();
	}
}

// скорость передачи с точностью 1/100 бод
void
board_set_modem_speed100(uint_fast32_t v)
{
	if (glob_modem_speed100 != v)
	{
		glob_modem_speed100 = v;
		board_flt1regchanged();
	}
}
#endif

// применяемая модуляция
void
board_set_modem_mode(uint_fast8_t v)
{
	if (glob_modem_mode != v)
	{
		glob_modem_mode = v;
		board_flt1regchanged();
	}
}

void board_set_rtty_parametrs(int_fast32_t baudrate10, int_fast32_t shift, uint_fast8_t inverted)
{
	if (
			glob_rtty_baudrate10 != baudrate10 ||
			glob_rtty_shift != shift ||
			glob_rtty_inverted != inverted ||
			0)
	{
		glob_rtty_baudrate10 = baudrate10;
		glob_rtty_shift = shift;
		glob_rtty_inverted = inverted;

		board_flt1regchanged();
	}
}

// Левый/правый, A - main RX, B - sub RX
void board_set_mainsubrxmode(uint_fast8_t v)
{
	glob_mainsubrxmode = v;
}


/*  */
void
board_set_dsploudspeaker(uint_fast8_t v)
{
#if WITHIF4DSP
	const uint_fast8_t n = !! v;
	if (glob_dsploudspeaker_off != n)
	{
		glob_dsploudspeaker_off = n;
		board_codec1regchanged();
	}
#endif /* WITHIF4DSP */
}

void
board_set_dspagc(uint_fast8_t n)
{
#if WITHIF4DSP
	if (glob_dspagc != n)
	{
		glob_dspagc = n;
		board_dsp1regchanged();
	}
#endif /* WITHIF4DSP */
}

void
board_set_swaprts(uint_fast8_t v)	/* если используется конвертор на Rafael Micro R820T - требуется инверсия спектра */
{
	const uint_fast8_t n = v != 0;
	if (glob_swaprts != n)
	{
		glob_swaprts = n;
		//board_dsp1regchanged();
	}
}


void audio_diagnostics(void)
{
#if 0 && WITHDEBUG
	PRINTF("Mic level x 1k: %f %f (ovf=%d)\n", txagcstate.agcslowcap, txagcstate.agcfastcap, dsp_getmikeadcoverflow());
#endif
}

