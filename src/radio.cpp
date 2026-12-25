/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"

#if 1
#include "buffers.h"
#include "synthcalcs.h"
#include "board.h"
#include "keyboard.h"
#include "encoder.h"
#include "display2.h"
#include "clocks.h"
#include "radio.h"

#include "spi.h"	// bootloader_readimage definition
#include "formats.h"

#include "audio.h"
#include "codecs.h"
#include "bootloader.h"

#include "dspdefines.h"
#include <atomic>

#define WITHCAT_KENWOOD 1
#define WITHCAT_YAESU	1
//#define WITHCAT_ICOM 	1

#define DEFPREAMPSTATE 	0	/* УВЧ по умолчанию включён (1) или выключен (0) */
//#define WITHRPTOFFSET 1
#define WITHAGCMODENONE		1	/* Режимами АРУ с кнопок не управляем */
#ifndef WITHBANDMEMCOUNT
#define WITHBANDMEMCOUNT 2
#endif /* WITHBANDMEMCOUNT */

#define UI_TICKS_PERIOD 50	// ms
#define UINTICKS(v) (((v) + (UI_TICKS_PERIOD - 1)) / UI_TICKS_PERIOD)

#if WITHUSEUSBBT
#include "btstack.h"
#include "bt/btstack_hftrx_audio_spp.h"
#endif /* WITHUSEUSBBT */

#if WITHUSEFATFS
	#include "fatfs/ff.h"
#endif /* WITHUSEFATFS */
#if WITHUSEFATFS
	#include "sdcard.h"
#endif /* WITHUSEFATFS */

#include <string.h>
#include <ctype.h>
#include <math.h>

#include "src/speex/arch.h"
#include "src/speex/speex_preprocess.h"

static uint_fast8_t board_wakeup(void);

static uint_fast8_t catmux_processcatmsg(char c1, char c2, uint_fast8_t hasparam, uint_fast8_t pcount, const uint8_t * catp);
static uint_fast8_t catyaesu_processcatmsg(char c1, char c2, uint_fast8_t hasparam, uint_fast8_t pcount, const uint8_t * catp);
static uint_fast8_t caticom_processcatmsg(char c1, char c2, uint_fast8_t hasparam, uint_fast8_t pcount, const uint8_t * catp);
static uint_fast8_t catkenwood_processcatmsg(char c1, char c2, uint_fast8_t hasparam, uint_fast8_t pcount, const uint8_t * catp);

static void catmux_enable(uint_fast8_t enable);

//static void catmux_parsechar(uint_fast8_t c);
static void catyaesu_parsechar(uint_fast8_t c);
static void caticom_parsechar(uint_fast8_t c);
static void catkenwood_parsechar(uint_fast8_t c);

static void catmux_answer_request(uint_fast8_t i);
static void catyaesu_answer_request(uint_fast8_t i);
static void caticom_answer_request(uint_fast8_t i);
static void catkenwood_answer_request(uint_fast8_t i);

static char catmux_getnextcw(void);
static char catyaesu_getnextcw(void);
static char caticom_getnextcw(void);
static char catkenwood_getnextcw(void);

static void catmux_answer_forming(void);
static void catyaesu_answer_forming(void);
static void caticom_answer_forming(void);
static void catkenwood_answer_forming(void);

void cat2_disconnect(void);
static void catyaesu_disconnect(void);
static void caticom_disconnect(void);
static void catkenwood_disconnect(void);

static void catmux_cattimeout_cb(void * ctx);
static void catyaesu_cattimeout_cb(void * ctx);
static void caticom_cattimeout_cb(void * ctx);
static void catkenwood_cattimeout_cb(void * ctx);

enum
{
	CATSTATE_HALTED,
	CATSTATE_WAITPARAM,		/* состояние ожидания приёма параметра (кончается по приёму ';' */
#if WITHELKEY
	CATSTATE_WAITMORSE,		/* состояние ожидания приёма символа за KY */
#endif /* WITHELKEY */
	CATSTATE_WAITCOMMAND1,	/* состояние ожидания приёма первого байта команды */
	// Для Yaesu принимем 5 байт

	CATSTATE_WAITCOMMAND2 = CATSTATE_WAITCOMMAND1 + 10	/* состояние ожидания приёма второго байта команды */
};

static LCLSPINLOCK_t catsyslock = IRQLSPINLOCK_INIT;
static LCLSPINLOCK_t usbsyslock = IRQLSPINLOCK_INIT;
static uint_fast8_t catstatein = CATSTATE_HALTED;

/* система отказа от передачи при аварийных ситуациях */
typedef struct edgepin_tag
{
	LIST_ENTRY item;
	//uint8_t outstate;	/* результирующее состояние */
	uint8_t prevstate;
	uint8_t posedge;
	uint8_t negedge;
	uint8_t req;
	uint_fast8_t (* getpin)(void);
} edgepin_t;

void edgepin_initialize(LIST_ENTRY * list, edgepin_t * egp, uint_fast8_t (* fn)(void));

typedef enum txreqst_values
{
	TXREQST_RX,	// приём
	TXREQST_TX,	// передача
	TXREQST_TXDATA,	// передача с USB
	TXREQST_TXTONE,	// передача тестового сигнала
	TXREQST_TXAUTOTUNE,	// автонастройка тюнера
	//
	TXREQ_count
} txreqst_t;

typedef struct txreq_tag
{
	LIST_ENTRY edgepins;	/* писок входов, для которых отслеживается состояние */
	edgepin_t edgphandptt;	// тангента/педаль
	edgepin_t edgpcathwptt;	// CAT rts/dtr
	edgepin_t edgpelkeyptt;	// ELKEY activity
	edgepin_t edgpexttune;	// внешний запрос на выдачу несущей

	txreqst_t state;
} txreq_t;

void txreq_initialize(txreq_t * txreqp);
void txreq_process(void);		/* Установка сиквенсору запроса на передачу и работа с аппаратурой	*/

void txreq_reqautotune(txreq_t * txreqp, uint_fast8_t v);	// Выход из режима - txreq_rx
uint_fast8_t txreq_getreqautotune(const txreq_t * txreqp);
uint_fast8_t txreq_gethint(const txreq_t * txreqp);
void txreq_txtone(txreq_t * txreqp);
uint_fast8_t txreq_gettxtone(const txreq_t * txreqp);	/* возвращаем не-0, если есть запрос на tune от пользователя или CAT */
void txreq_mox(txreq_t * txreqp);
uint_fast8_t txreq_get_tx(const txreq_t * txreqp);
void txreq_rx(txreq_t * txreqp, const char * label);	/* переход на приём (сброс всех запросов) */
uint_fast8_t txreq_gettxdata(const txreq_t * txreqp);
void txreq_txdata(txreq_t * txreqp);	// передача с USB

static txreq_t txreqst0;

static uint8_t gtx;	/* текущее состояние прием или передача */

/* обработка сообщений от уровня обработчиков прерываний к user-level функциям.
 * Получение нажатий на клавиатуре
 * */
void
processmessages(
	uint_fast16_t * kbch,
	uint_fast8_t * kbready
	)
{
#if ! WITHISBOOTLOADER
	if (hardware_getshutdown())	// признак провала питания
	{
		display_uninitialize();	// выключаем дисплей
		txreq_rx(& txreqst0, NULL);	// переходим на приём
		for (;;)				// вешаемся...
			;
	}
#endif /* ! WITHISBOOTLOADER */

	watchdog_ping();
#if ! WITHRTOS
	board_dpc_processing();		// обработка отложенного вызова user mode функций для данного ядра
#endif /* ! WITHRTOS */

#if WITHLVGL && WITHLVGLINDEV

	* kbch = KBD_CODE_MAX;
	* kbready = 0;

#else /* WITHLVGL && WITHLVGLINDEV */

	* kbready = kbd_scan(kbch);

#endif /* WITHLVGL && WITHLVGLINDEV */

	uint8_t * buff;
	switch (takemsgready(& buff))
	{
	case MSGT_EMPTY:
		return;

	case MSGT_CAT:
		//board_wakeup();
#if WITHCAT
		{
			// check MSGBUFFERSIZE8 value
			// 12 bytes as parameter
			//PRINTF(PSTR("processmessages: MSGT_CAT\n"));
			if (catmux_processcatmsg(buff [0], buff [1], buff [2], buff [8], buff + 9))
			{
				//display2_needupdate();			/* Обновление дисплея - всё, включая частоту */
			}
		}
#endif /* WITHCAT */
		break;

	default:
		break;
	}
	releasemsgbuffer(buff);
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
	void main_speed_diagnostics(void)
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

	void main_speed_diagnostics(void)
	{
	}

#endif /* WITHDEBUG */

#if WITHRFSG
	#error WITHRFSG now not supported
#endif /* WITHRFSG */

#define NUMLPFADJ 16	/* Коррекция мощности по ФНЧ передачика - количество ФНЧ. */

/* на плату/dsp идут значения в диапазоне BOARDPOWERMIN..BOARDPOWERMAX */
#define WITHPOWERTRIMMIN    5    	// Нижний предел регулировки (показываемый на дисплее)
#define WITHPOWERTRIMMAX    100    	// Верхний предел регулировки (показываемый на дисплее)
#define WITHPOWERTRIMATU    10    	// Значение для работы автотюнера

static int_fast32_t
nextfreq(int_fast32_t oldfreq, int_fast32_t freq,
		int_fast32_t step, int_fast32_t top);
static int_fast32_t
prevfreq(int_fast32_t oldfreq, int_fast32_t freq,
		int_fast32_t step, int_fast32_t bottom);

static uint_fast8_t getdefantenna(uint_fast32_t f);
static uint_fast8_t geteffantenna(uint_fast32_t f);	/* действительно выбранная антенна с учетом ручного или автоматического переключения */
static uint_fast8_t geteffrxantenna(uint_fast32_t f);	/* действительно выбранная антенна с учетом ручного или автоматического переключения */

typedef struct dualctl8_tag
{
	uint8_t value;		/* результирующее знаяение для формирования управляющего воздействия и инфопмирования по CAT */
	uint8_t potvalue;	/* значение после функции гистерезиса от потенциометра */
} dualctl8_t;

typedef struct dualctl16_tag
{
	uint16_t value;	/* результирующее знаяение для формирования управляющего воздействия и инфопмирования по CAT */
	uint16_t potvalue;	/* значение после функции гистерезиса от потенциометра */
} dualctl16_t;

typedef struct dualctl32_tag
{
	uint32_t value;	/* результирующее знаяение для формирования управляющего воздействия и инфопмирования по CAT */
	uint32_t potvalue;	/* значение после функции гистерезиса от потенциометра */
} dualctl32_t;

typedef struct dualctl_tag
{
	const struct paramdefdef * pd;	/* результирующее знаяение для формирования управляющего воздействия и инфопмирования по CAT */
	int_fast32_t potvalue;	/* значение после функции гистерезиса от потенциометра */
} dualctl_t;

#define BRSCALE 1200U

/* скорость 115200 не добавлена из соображений невозможностти точного формирования на atmega
   при частоте генератора 8 МГц
   */
static const uint_fast8_t catbr2int [] =
{
	1200u / BRSCALE,	// 1200
	2400u / BRSCALE,	// 2400
	4800u / BRSCALE,	// 4800
	9600u / BRSCALE,	// 9600
	19200u / BRSCALE,	// 19200
	38400u / BRSCALE,	// 38400
	57600u / BRSCALE,	// 57600
	115200u / BRSCALE,	// 115200
};


static uint8_t gcwpitch10 = 700 / CWPITCHSCALE;	/* тон при приеме телеграфа или самоконтроль (в десятках герц) */

#if WITHRPTOFFSET

	// For instance, a 2-meter repeater might be described as "147.36 with a plus offset",
	// meaning that the repeater transmits on 147.36 MHz and receives on 147.96 MHz,
	// 600 kHz above the output frequency.

	enum { RPTOFFSMIN = 0, RPTOFFSHALF = UINT16_MAX / 2, RPTOFFSMAX = UINT16_MAX };
	static uint16_t rptroffshf1k = (+ 300) + RPTOFFSHALF;		/* Repeater offset HF */
	static uint16_t rptroffsvhf1k = (+ 600) + RPTOFFSHALF;		/* Repeater offset UHF */
	static uint8_t rptrhfenable;		/* Repeater offset HF enable flag */
	static uint8_t rptrvhfenable;		/* Repeater offset VHF enable flag */

	static int_fast32_t getrptoffsbase(void)
	{
		return - RPTOFFSHALF;
	}

#endif /* WITHRPTOFFSET */

#if WITHDSPEXTDDC	/* "Воронёнок" с DSP и FPGA */

#endif /* WITHDSPEXTDDC */

static uint_fast8_t getbankindex_raw(uint_fast8_t pathi);
static uint_fast8_t getbankindex_ab(uint_fast8_t ab);
static uint_fast8_t getbankindex_pathi(uint_fast8_t pathi);
static uint_fast8_t getbankindex_tx(uint_fast8_t tx);
static uint_fast8_t getbankindex_ab_fordisplay(uint_fast8_t ab);
static uint_fast8_t getbankindex_ab_forcontrols(uint_fast8_t ab);
static uint_fast8_t getsubmode(uint_fast8_t bi);		/* bi: vfo bank index */


static const char * getlabelENCFN(const struct paramdefdef * pd)
{
	return pd->encFNlabel;
}

static const char * pd_getlonglabel(const struct paramdefdef * pd)
{
	return pd->label;
}


static const char * pd_getshortlabel(const struct paramdefdef * pd)
{
	return pd->qlabel;
}

/* получение названия редактируемого параметра */
static const char * pd_getenc2label(const struct paramdefdef * pd)
{
	return pd->enc2label;
}

static const struct paramdefdef * getmiddlemenu(uint_fast8_t section, uint_fast8_t * active);
static const struct paramdefdef * getbwmenu(uint_fast8_t section, uint_fast8_t * active);

// Интерфейсные функции доступа к NVRAM
static uint_fast8_t
loadvfy8up(
	nvramaddress_t place,
	uint_fast8_t bottom, uint_fast8_t upper, uint_fast8_t def)	// upper - inclusive limit
{
#if HARDWARE_IGNORENONVRAM
	return def;
#endif /* HARDWARE_IGNORENONVRAM */

	if (place == MENUNONVRAM)
		return def;

	const uint_fast8_t v = restore_i8(place);

	// pre-chechk default value added for mode row switching with same column as default
	if (def > upper || def < bottom)
		def = bottom;

	if (v > upper || v < bottom)
	{
		save_i8(place, def);
		return def;
	}
	return v;
}

// Интерфейсные функции доступа к NVRAM

static uint_fast16_t

loadvfy16up(
	nvramaddress_t place,
	uint_fast16_t bottom, uint_fast16_t upper, uint_fast16_t def)	// upper - inclusive limit
{
#if HARDWARE_IGNORENONVRAM
	return def;
#endif /* HARDWARE_IGNORENONVRAM */

	if (place == MENUNONVRAM)
		return def;

	const uint_fast16_t v = restore_i16(place);

	if (def > upper || def < bottom)
		def = bottom;

	if (v > upper || v < bottom)
	{
		save_i16(place, def);
		return def;
	}
	return v;
}

/* входит ли данный пункт меню в группу разрешённых для показа */
static uint_fast8_t
ismenukinddp(
	const struct paramdefdef * pd,
	uint_fast8_t itemmask
	)
{
	return (pd->qspecial & itemmask) != 0;
}

/* Сохранить параметр после редактирования */
static void
savemenuvalue(
	const struct paramdefdef * pd,
	uint_fast8_t bi
	)
{
	if (ismenukinddp(pd, ITEM_VALUE) && ! ismenukinddp(pd, ITEM_NOINITNVRAM))
	{
		unsigned nvalues;
		const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
		const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
		const ptrdiff_t offs = pd->valoffs(sel);
		const uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
		const uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;

		if (nvram == MENUNONVRAM)
			return;
		if (pv16 != NULL)
		{
			//PRINTF("savemenuvalue %s: *pv16=%u\n", pd->qlabel, (unsigned) * pv16);
			ASSERT3(* pv16 <= pd->qupper, __FILE__, __LINE__, pd_getlonglabel(pd));
			ASSERT3(* pv16 >= pd->qbottom, __FILE__, __LINE__, pd_getlonglabel(pd));
			save_i16(nvram, * pv16);		/* сохраняем отредактированное значение */
		}
		else if (pv8 != NULL)
		{
			//PRINTF("savemenuvalue %s: *pv8=%u\n", pd->qlabel, (unsigned) * pv8);
			ASSERT3(* pv8 <= pd->qupper, __FILE__, __LINE__, pd_getlonglabel(pd));
			ASSERT3(* pv8 >= pd->qbottom, __FILE__, __LINE__, pd_getlonglabel(pd));
			save_i8(nvram, * pv8);		/* сохраняем отредактированное значение */
		}
	}
}

/*
 *  Установить значение параметра и сохранить в nvram
 * - возврат не-0  в случае модификации
 */
static uint_fast8_t
raw_param_setvalue(
	const struct paramdefdef * pd,
	int_fast32_t v,
	uint_fast8_t bi
	)
{
	if (ismenukinddp(pd, ITEM_VALUE))
	{
		unsigned nvalues;
		const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
		const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
		const ptrdiff_t offs = pd->valoffs(sel);
		uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
		uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;
		uint_fast8_t modified = 0;
		// new value validation
		v = v - pd->funcoffs();
		if (v < pd->qbottom)
			v = pd->qbottom;
		else if (v > pd->qupper)
			v = pd->qupper;

		if (pv16 != NULL)
		{
			modified = (int_fast32_t) * pv16 != v;
			* pv16 = v;
		}
		else if (pv8 != NULL)
		{
			modified = (int_fast32_t) * pv8 != v;
			* pv8 = v;
		}
		return modified;
	}
	return 0;
}

uint_fast8_t
param_setvalue(
	const struct paramdefdef * pd,
	int_fast32_t v
	)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	if (raw_param_setvalue(pd, v, bi))
	{
		savemenuvalue(pd, bi);	// ITEM_NOINITNVRAM validation here
		return 1;
	}
	return 0;
}

/*
 *  Установить значение параметра и сохранить в nvram
 * - возврат не-0  в случае модификации
 * Эта функция не сохраняет хначение параметра в nvram
 */
static uint_fast8_t
cat_param_setvalue(
	const struct paramdefdef * pd,
	int_fast32_t v
	)
{
	return param_setvalue(pd, v);
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	return raw_param_setvalue(pd, v, bi);
}

// Минимальное и максимальное значение, которое можно передать в param_setvalue
void
param_getminmax(
	const struct paramdefdef * pd,
	int_fast32_t * pmin,
	int_fast32_t * pmax
	)
{
	if (ismenukinddp(pd, ITEM_VALUE))
	{
		* pmin = pd->qbottom + pd->funcoffs();
		* pmax = pd->qupper + pd->funcoffs();
	}
	else
	{
		ASSERT(0);
		* pmin = 0;
		* pmax = 1;
	}
}

int_fast32_t
param_val(
	const struct paramdefdef * pd
	)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	if (ismenukinddp(pd, ITEM_VALUE))
	{
		unsigned nvalues;
		const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
		//const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel);
		const ptrdiff_t offs = pd->valoffs(sel);
		const uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
		const uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;

		// получение значения для отображения
		if (pv16 != NULL)
		{
			return (int_fast32_t) * pv16 + pd->funcoffs();
		}
		if (pv8 != NULL)
		{
			return (int_fast32_t) * pv8 + pd->funcoffs();
		}
		return pd->qbottom + pd->funcoffs();
	}
	return 0;
}

// Считать значение параметра из nvram
static void
param_load(
	const struct paramdefdef * pd,
	uint_fast8_t bi
	)
{
	if (ismenukinddp(pd, ITEM_VALUE) && ! ismenukinddp(pd, ITEM_NOINITNVRAM))
	{
		unsigned nvalues;
		const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
		const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
		const ptrdiff_t offs = pd->valoffs(sel);
		uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
		uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;

		// Проверка на MENUNONVRAM делается внутри loadvfy16up т loadvfy8up
		if (pv16 != NULL)
		{
			// проверка на MENUNONVRAM уже внутри есть
			* pv16 = loadvfy16up(nvram, pd->qbottom, pd->qupper, * pv16);
		}
		else if (pv8 != NULL)
		{
			// проверка на MENUNONVRAM уже внутри есть
			* pv8 = loadvfy8up(nvram, pd->qbottom, pd->qupper, * pv8);
		}
	}
}

/* выравнивание после перехода на следующую частоту, кратную указаному шагу */
/* freq - новая частота, step - шаг */
static int_fast32_t
nextfreq(int_fast32_t oldfreq, int_fast32_t freq,
		int_fast32_t step, int_fast32_t top)
{
	//const ldiv_t r = ldiv(freq, step);
	//freq -= r.rem;
	freq -= (freq % step);

	if (oldfreq > freq || freq >= top)
		return top - step;

	return freq;
}

/* выравнивание после перехода на предидущую частоту, кратную указаному шагу */
/* freq - новая частота, step - шаг */
static int_fast32_t
prevfreq(int_fast32_t oldfreq, int_fast32_t freq,
		int_fast32_t step, int_fast32_t bottom)
{
	const int_fast32_t rem = (freq % step);
	if (rem != 0)
		freq += (step - rem);
	//const ldiv_t r = ldiv(freq, step);

	//if (r.rem != 0)
	//	freq += (step - r.rem);

	if (oldfreq < freq || freq < bottom)
		return bottom;


	return freq;
}

static int_fast32_t modifyfreq(
		int_fast32_t v,
		int_fast32_t nrotate,	// сколько шагов
		int_fast32_t step, int_fast32_t jumpsize,	// параметры ускорения
		int_fast32_t bottom, int_fast32_t top	// нижний и верхний по значению пределы. top не входит в интервал
		)
{
	if (nrotate < 0)
	{
		/* вращали "вниз" */
		return prevfreq(v, v - (step * jumpsize * - nrotate), step, bottom);
	}
	else if (nrotate > 0)
	{
		/* вращали "вверх" */
		return nextfreq(v, v + (step * jumpsize * nrotate), step, top);
	}
	else
	{
		return v;
	}
}

/* получение следующего числа в диапазоне low..high с "заворотом" */
/* используется при переборе режимов кнопками */
static uint_fast16_t
calc_next(uint_fast16_t v, uint_fast16_t low, uint_fast16_t high)
{
	return (v < low || v >= high) ? low : (v + 1);
}

/* получение предыдущего числа в диапазоне low..high с "заворотом" */
/* используется при переборе режимов кнопками */
static uint_fast16_t
calc_prev(uint_fast16_t v, uint_fast16_t low, uint_fast16_t high)
{
	return (v <= low || v > high) ? high : (v - 1);
}


/* получение предыдущего или следующего числа в диапазоне low..high с "заворотом" */
/* используется при переборе режимов кнопками */
static uint_fast16_t
calc_dir(uint_fast8_t reverse, uint_fast16_t v, uint_fast16_t low, uint_fast16_t high)
{
	return reverse ? calc_prev(v, low, high) : calc_next(v, low, high);
}

static uint_fast16_t
calc_delta(uint_fast16_t v, uint_fast16_t low, uint_fast16_t high, int delta)
{
	while (delta < 0)
	{
		v = calc_prev(v, low, high);
		++ delta;
	}
	while (delta > 0)
	{
		v = calc_next(v, low, high);
		-- delta;
	}
	return v;
}

/* модификация паметра по нажатиям - выбор следующего значения
 * из допустимых (с "заворотом" через границы)
 * - возврат не-0  в случае модификации
 * */
static uint_fast8_t
raw_param_keyclick(const struct paramdefdef * pd, const uint_fast8_t bi)
{
	unsigned nvalues;
	const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
	const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
	const ptrdiff_t offs = pd->valoffs(sel);
	uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
	uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;
	const uint_fast16_t step = (pd->qistep == ISTEPLARGE_1) ? 1 : pd->qistep;

	if (! ismenukinddp(pd, ITEM_VALUE) || step == ISTEP_RO)
		return 0;

	if (pv16)
		* pv16 = calc_next(* pv16, pd->qbottom, pd->qupper);
	else if (pv8)
		* pv8 = calc_next(* pv8, pd->qbottom, pd->qupper);

	savemenuvalue(pd, bi);
	return 1;
}

/* модификация паметра по нажатиям - выбор следующего значения
 * из допустимых (с "заворотом" через границы)
 * - возврат не-0  в случае модификации
 * */
static uint_fast8_t
param_keyclick(const struct paramdefdef * pd)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	if (raw_param_keyclick(pd, bi))
	{
		savemenuvalue(pd, bi);
		return 1;
	}
	return 0;
}

/* модификация паметра по нажатиям - выбор следующего значения
 * из допустимых (с "заворотом" через границы)
 * - возврат не-0  в случае модификации
 * */
static uint_fast8_t
cat_param_keyclick(const struct paramdefdef * pd, uint_fast8_t bi)
{
	return raw_param_keyclick(pd, bi);
}

void appsendchar(char c)
{
	if (board_wakeup())
		return;
	modemsendchar(c);
}

typedef struct keyevent_tag
{
	uint_fast8_t kbready;
	uint_fast16_t kbch;
} keyevent_t;

void keyevent_initialize(keyevent_t * e)
{
	e->kbready = 0;
}

typedef struct knobevent_tag
{
	encoder_t * enc;
	int delta;
	unsigned jumpsize;
	uint8_t lowres;
	int derate;
	int step;
} knobevent_t;

// расчёт делителя импульсов валкодера для заданного шага перестройки и перестройки на оборот
static int_fast32_t calcderate(const encoder_t * enc, int_fast32_t step, int_fast32_t needed)
{
	const int_fast32_t res = encoder_get_actualresolution(enc);
	const int_fast32_t d = (res * step) / needed;
	//PRINTF("d=%i, res=%d, step=%d, needed=%d\n", d, res, step, needed);
	return d ? d : 1;
}

// Оптические
void knobevent_initialize(knobevent_t * e, encoder_t * aenc, int_fast32_t step, int_fast32_t needed)
{
	e->delta = 0;
	e->enc = aenc;
	e->lowres = 0;
	e->derate = calcderate(e->enc, step, needed);
	e->step = step;
}

// трещётки
void knobevent_initialize2(knobevent_t * e, encoder_t * aenc, int aderate)
{
	e->delta = 0;
	e->enc = aenc;
	e->lowres = 1;
	e->derate = aderate;
	e->step = 50;
}

typedef struct mouseevent_tag
{
	int8_t moving;
	int8_t pressed;
	uint16_t x;
	uint16_t y;
} mouseevent_t;

void mouseevent_initialize(mouseevent_t * e)
{
	e->moving = 0;
	e->pressed = 0;
}

typedef struct inputevent_tag
{
	keyevent_t frontkeyevent;
	keyevent_t dtmfkeyevent;
#if WITHENCODER
	knobevent_t encMAIN;
#if WITHENCODER_SUB
	knobevent_t encSUB;
#endif /* WITHENCODER_SUB */
#if WITHENCODER2
	knobevent_t encFN;
#endif /* WITHENCODER2 */
#if WITHENCODER_1F
	knobevent_t encF1;
#endif /* WITHENCODER_1F */
#if WITHENCODER_2F
	knobevent_t encF2;
#endif /* WITHENCODER_2F */
#if WITHENCODER_3F
	knobevent_t encF3;
#endif /* WITHENCODER_3F */
#if WITHENCODER_4F
	knobevent_t encF4;
#endif /* WITHENCODER_4F */
#endif /* WITHENCODER */
	mouseevent_t mouse;
} inputevent_t;


static void wakeup_on_keyevent(keyevent_t * ke)
{
	if (ke->kbready)
	{
		if (board_wakeup() && ke->kbch != KBD_CODE_POWEROFF)
			ke->kbch = KBD_CODE_MAX;	// первое нажатие в спящем режиме игнорируеся и используется только для пробуждения
	}
	else
	{
		ke->kbch = KBD_CODE_MAX;
	}
}

static void wakeup_on_mouse(mouseevent_t * me)
{
	if (me->moving)
	{
		board_wakeup();
	}
	if (me->pressed && board_wakeup())
	{
		me->pressed = 0;	// первое нажатие в спящем режиме игнорируеся и используется только для пробуждения
	}
}

#if WITHENCODER

static void wakeup_on_knobevent(knobevent_t * ke)
{
	if (ke->delta / ke->derate)
	{
		board_wakeup();
	}
}


static int_least16_t event_getRotateAccelerated(knobevent_t * e, uint_fast8_t * jsize)
{
	ASSERT(e->derate);
	const div_t d = div(e->delta, e->derate);
	encoder_pushback(e->enc, d.rem);
	* jsize = e->jumpsize;
	e->delta = 0;
	if (d.quot)
	{
		board_wakeup();
	}
	return d.quot;
}

/* получение "редуцированного" количества прерываний от валкодера.
 * То что осталось после деления на scale, остается в накопителе
 */
static int_fast32_t event_getRotate(knobevent_t * e)
{
	const div_t d = div(e->delta, e->derate);
	encoder_pushback(e->enc, d.rem);
	e->delta = 0;
	if (d.quot)
	{
		board_wakeup();
	}
	return d.quot;
}


/* получение "редуцированного" количества прерываний от валкодера.
 * То что осталось после деления на scale, остается в накопителе
 */
static int_fast32_t event_getRotateReduced(knobevent_t * e, int derate)
{
	ASSERT(derate);
	const div_t d = div(e->delta, e->derate * derate);
	encoder_pushback(e->enc, d.rem);
	e->delta = 0;
	if (d.quot)
	{
		board_wakeup();
	}
	return d.quot;
}

#else /* WITHENCODER */

static uint_fast8_t genc1div = 1;	/* во сколько раз уменьшаем разрешение валкодера. */

#endif /* WITHENCODER */

#if WITHENCODER

// Получить delta для модификации значения параметра в меню в пониженной чувствительности валкодера
static int_fast32_t get_paramvalue_knob_lores(knobevent_t * e)
{
	const int derateMAIN = encoder_get_actualresolution(e->enc) * e->derate / ENCODER_MENU_STEPS;
	const int_fast32_t nrotate = e->lowres ?
		event_getRotate(e) :
		event_getRotateReduced(e, derateMAIN ? derateMAIN : 1);
	return nrotate;
}

// Получить delta для модификации значения параметра в меню в нормальной чувствительности валкодера
static int_fast32_t get_paramvalue_knob_hires(knobevent_t * e)
{
	uint_fast8_t jumpsize_main = 1;
	const int_fast32_t nrotate = e->lowres ?
			event_getRotate(e) :
			event_getRotateAccelerated(e, & jumpsize_main);
	return nrotate * (int) jumpsize_main;
}

/* модификация и сохранение параметра по валкодеру
 * - возврат не-0  в случае модификации */
static uint_fast8_t
param_rotate_knob(const struct paramdefdef * pd, knobevent_t * e, void (* bring)(void))
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	/* редактирование паратметра */
	unsigned nvalues;
	const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
	const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
	const ptrdiff_t offs = pd->valoffs(sel);
	uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
	uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;
	const uint_fast16_t step = (pd->qistep == ISTEPLARGE_1) ?
			ISTEP1 : pd->qistep;
	const int_fast32_t nrotate = (pd->qistep == ISTEPLARGE_1) ?
			get_paramvalue_knob_hires(e) : get_paramvalue_knob_lores(e);

	if (! ismenukinddp(pd, ITEM_VALUE) || step == ISTEP_RO)
		return 0;

	if (nrotate == 0)
		return 0;
	if (bring)
		bring();
	if (nrotate < 0)
	{
		// negative change value
		const uint_fast32_t bottom = pd->qbottom;
		if (pv16 != NULL)
		{
			* pv16 =
				prevfreq(* pv16, * pv16 - (- nrotate * step), step, bottom);
		}
		else
		{
			* pv8 =
				prevfreq(* pv8, * pv8 - (- nrotate * step), step, bottom);
		}
	}
	else
	{
		// positive change value
		const uint_fast32_t upper = pd->qupper;
		if (pv16 != NULL)
		{
			* pv16 =
				nextfreq(* pv16, * pv16 + (nrotate * step), step, upper + (uint_fast32_t) step);
		}
		else
		{
			* pv8 =
				nextfreq(* pv8, * pv8 + (nrotate * step), step, upper + (uint_fast32_t) step);
		}
	}
	savemenuvalue(pd, bi);
	return 1;
}
#endif

/* модификация и сохранение параметра по валкодеру
 * - возврат не-0  в случае модификации */
static uint_fast8_t
param_rotate(const struct paramdefdef * pd, int_fast32_t nrotate)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	/* редактирование паратметра */
	unsigned nvalues;
	const unsigned sel = pd->qselector(& nvalues, bi); // смещение к адресу в NVRAM
	const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
	const ptrdiff_t offs = pd->valoffs(sel);
	uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
	uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;
	const uint_fast16_t step = (pd->qistep == ISTEPLARGE_1) ? 1 : pd->qistep;

	if (! ismenukinddp(pd, ITEM_VALUE) || step == ISTEP_RO)
		return 0;

	if (nrotate == 0)
		return 0;
	if (nrotate < 0)
	{
		// negative change value
		const uint_fast32_t bottom = pd->qbottom;
		if (pv16 != NULL)
		{
			* pv16 =
				prevfreq(* pv16, * pv16 - (- nrotate * step), step, bottom);
		}
		else
		{
			* pv8 =
				prevfreq(* pv8, * pv8 - (- nrotate * step), step, bottom);
		}
	}
	else
	{
		// positive change value
		const uint_fast32_t upper = pd->qupper;
		if (pv16 != NULL)
		{
			* pv16 =
				nextfreq(* pv16, * pv16 + (nrotate * step), step, upper + (uint_fast32_t) step);
		}
		else
		{
			* pv8 =
				nextfreq(* pv8, * pv8 + (nrotate * step), step, upper + (uint_fast32_t) step);
		}
	}
	savemenuvalue(pd, bi);
	return 1;
}

#if WITHCAT

#if WITHCAT // && WITHCAT_KENWOOD

static uint_fast8_t aistate;		/* autoinformation state flag */
static uint_fast8_t rmstate;		/* RM answer state type (1..3) */

// add/remove codes: modify also catanswers table.
enum
{
#if WITHELKEY
	CAT_KY0_INDEX,		// ky0answer()	// обрабатыаем первой для ускорения реакции
	CAT_KY1_INDEX,		// ky1answer()	// обрабатыаем первой для ускорения реакции
	CAT_KS_INDEX,		// ksanswer()
#endif /* WITHELKEY */
	CAT_PS_INDEX,		// psanswer()
	CAT_SM0_INDEX,		// sm0answer()
	CAT_SM9_INDEX,		// sm1answer()
	CAT_RA_INDEX,		// raanswer()
	CAT_PA_INDEX,		// paanswer()
#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2
	CAT_AN_INDEX,		// ananswer()
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */
#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)
	CAT_RM1_INDEX,		// rm1answer()
	CAT_RM2_INDEX,		// rm2answer()
	CAT_RM3_INDEX,		// rm3answer()
#endif /* WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR) */
#if WITHTX && WITHAUTOTUNER
	CAT_AC_INDEX,		// acanswer()
#endif /* WITHTX && WITHAUTOTUNER */
	CAT_ID_INDEX,		// idanswer()
	CAT_FV_INDEX,		// fvanswer()
	CAT_DA_INDEX,		// daanswer()
	CAT_FA_INDEX,		// faanswer()
	CAT_FB_INDEX,		// fbanswer()
	CAT_SP_INDEX,		// spanswer()
	CAT_FR_INDEX,		// franswer()
	CAT_FT_INDEX,		// ftanswer()
	CAT_MD_INDEX,		// mdanswer()
	CAT_TX_INDEX,		// txanswer()
	CAT_RX_INDEX,		// rxanswer()
	CAT_AI_INDEX,		// aianswer()
	CAT_PT_INDEX,		// ptanswer()
	CAT_IF_INDEX,		// ifanswer()
	CAT_FW_INDEX,		// fwanswer()
	CAT_RD_INDEX,		// rdanswer()
	CAT_RU_INDEX,		// ruanswer()
	CAT_RT_INDEX,		// rtanswer()
	CAT_XT_INDEX,		// xtanswer()
#if WITHIF4DSP
	CAT_ZY_INDEX,		// zyanswer()
	CAT_ZZ_INDEX,		// zzanswer()
#endif
#if WITHIF4DSP
	CAT_RG_INDEX,		// rganswer()
	CAT_AG_INDEX,		// aganswer()
	CAT_SQ_INDEX,		// sqanswer()
#endif /* WITHIF4DSP */
#if WITHPOWERTRIM && WITHTX
	CAT_PC_INDEX,		// pcanswer()
#endif /* WITHPOWERTRIM && WITHTX */
#if WITHIF4DSP
	CAT_NR_INDEX,		// nranswer()
#endif /* WITHIF4DSP */
	CAT_BADCOMMAND_INDEX,		// badcommandanswer()
	//
	CAT_MAX_INDEX
};

#endif /* WITHCAT && WITHCAT_KENWOOD */

#if WITHCAT && WITHCAT_KENWOOD

static uint8_t cat_answer_map [CAT_MAX_INDEX];
static uint8_t cat_answerparam_map [CAT_MAX_INDEX];

#endif /* WITHCAT && WITHCAT_KENWOOD */

static uint_fast32_t catsavedbaudrate;	// Скорость, на которую в последний раз был запрограммирован порт.

static void
cat_set_speed(uint_fast32_t baudrate)
{
	/* перепрограммирование вызывает сбой при приёме если идёт передача из контроллера. */
	if (catsavedbaudrate == baudrate)
		return;
	catsavedbaudrate = baudrate;
	HARDWARE_CAT_SET_SPEED(baudrate);
}

#endif /* WITHCAT */

#if WITHNOATTNOPREAMP

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t codeatt;	// признак включения аттенюатора
		uint8_t codepre;	// признак включения предусилителя
		int16_t atten10;	// результирующее затухание
		const char * label;
	}  attmodes [] =
	{
		{ 0, 0, 0, "", },
	};

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },	// три символа нужны для стирания надписи OVF если используется индикация в одном месте с PRE
	};

#elif WITHONEATTONEAMP
	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t codeatt;	// признак включения аттенюатора
		uint8_t codepre;	// признак включения предусилителя
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  attmodes [] =
	{
		{ 0, 0, "", 0  },
		{ 0, 1, "PRE", 0  },
		{ 0, 0, "", 0  },
		{ 1, 0, "ATT", 0  },
	};

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },	// три символа нужны для стирания надписи OVF если используется индикация в одном месте с PRE
	};

#elif WITHPREAMPATT2_6DB
	/* Управление УВЧ и двухкаскадным аттенюатором с затуханиями 0 - 6 - 12 - 18 dB */

	/* строки, выводимые на индикатор для обозначения режимов.
	 */

	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  attmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "6dB", 60 },
		{ 2, "12dB", 120 },
		{ 3, "18dB", 180 },
	};

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "PRE", -120 },
	};

#elif WITHPREAMPATT2_10DB
	/* Управление УВЧ и двухкаскадным аттенюатором с затуханиями 0 - 10 - 20 - 30 dB */

	/* строки, выводимые на индикатор для обозначения режимов.
	 */

	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  attmodes [] =
	{
		{ 0, "", 0  },
		{ 1, "10dB", 100  },
		{ 2, "20dB", 200  },
		{ 3, "30dB", 300  },
	};

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "PRE", -120 },
	};

#elif WITHATT2_6DB
	/* Управление двухкаскадным аттенюатором с затуханиями 0 - 6 - 12 - 18 dB без УВЧ */
	/* строки, выводимые на индикатор для обозначения режимов.
	 */

	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  attmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "6dB", 60 },
		{ 2, "12dB", 120 },
		{ 3, "18dB", 180 },
	};

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },	// три символа нужны для стирания надписи OVF если используется индикация в одном месте с PRE
	};
#elif WITHATT2_10DB
	/* Управление двухкаскадным аттенюатором с затуханиями 0 - 10 - 20 - 30 dB без УВЧ */

	/* строки, выводимые на индикатор для обозначения режимов.
	 */

	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  attmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "10dB", 100  },
		{ 2, "20dB", 200  },
		{ 3, "30dB", 300  },
	};

	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },	// три символа нужны для стирания надписи OVF если используется индикация в одном месте с PRE
	};
#elif WITHATT1PRE1

	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  attmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "ATT", 120 },
	};


	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static const struct {
		uint8_t code;
		const char * label;
		int16_t atten10;	// результирующее затухание
	}  pampmodes [] =
	{
		{ 0, "", 0 },
		{ 1, "PRE", - 120 },
	};
#else
	#error ATT/PREAMP mode undefined
#endif

// парамер меню
static uint8_t gattpresh;	/* корректировка показаний с-метра по включенному аттенюатору и предусилителю */

// вернуть положительное значение в случае необходимости коррекции С-метра на величину аттенюатора
// и отрицательное значение в случае коррекции на величину усиления.
// Возвращаем с точностью 0.1 дБ

static int_fast16_t gerflossdb10(uint_fast8_t xvrtr, uint_fast8_t att, uint_fast8_t pre)
{
	if (gattpresh && ! xvrtr)
	{
		// если не трансвертор и не отключено - корректируем S-meter
		return pampmodes [pre].atten10 + attmodes [att].atten10;
	}
	else
	{
		// без коррекции
		return 0;
	}
}

/* строки, выводимые на индикатор для обозначения режимов.
 */

#if WITHAGCMODEONOFF

	/* перечисление всех возможных режимов АРУ
	 */
	enum {
		AGCMODE_MED = 0,
		AGCMODE_FAST = 0,
		//
		AGCMODE_OFF
		//
		};
	static const struct {
		uint_fast8_t code;
		char label4 [5];
		char label3 [4];
	}  agcmodes [] =
	{
		{ BOARD_AGCCODE_ON,  "AGC", "AGC" },
		{ BOARD_AGCCODE_OFF, "OFF", "OFF" },
	};

#else
	
	/* перечисление всех возможных режимов АРУ
	 */
	enum {
		AGCMODE_SLOW = 0,
		AGCMODE_MED = 0,
		AGCMODE_FAST = 0
		};
//	static const struct {
//		uint_fast8_t code;
//		char label4 [5];
//		char label3 [4];
//	}  agcmodes [] =
//	{
//		{ BOARD_AGCCODE_ON, "", "" },
//	};
#endif

#if WITHANTSELECT1RX
	enum { NANTENNAS = 1 };		// одна антенна с возможным подключением приемной
#elif WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT2
	enum { NANTENNAS = 2 };		// выбираем одну из двух антенн
#else /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */
	enum { NANTENNAS = 1 };		// eдинственная антенна
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */

#if WITHANTSELECT1RX

static const struct {
	uint8_t code;
	const char * label;
}  antmodes [] =
{
	{	0,	"A1" },
};

static const struct {
	uint8_t code;
	const char * label;
}  rxantmodes [] =
{
	{	0,	"" },
	{	1,	"RA" },
};

#elif WITHANTSELECTRX

static const struct {
	uint8_t code;
	const char * label;
}  antmodes [] =
{
	{	0,	"A1" },
	{	1,	"A2" },
};

static const struct {
	uint8_t code;
	const char * label;
}  rxantmodes [] =
{
	{	0,	"" },
	{	1,	"RA" },
};

#elif WITHANTSELECT

static const struct {
	uint8_t code [2];	// RX/TX antenna
	char label5 [6];
}  antmodes [] =
{
#if WITHTX && 0
	{	{ 0, 0, },	"1R-1T" },
	{	{ 1, 1, },	"2R-2T" },
	{	{ 0, 1, },	"1R-2T" },
	{	{ 1, 0, },	"2R-1T" },
#else /* WITHTX */
	{	{ 0, 0, },	"ANT1" },
	{	{ 1, 1, },	"ANT2" },
#endif /* WITHTX */
};
static const struct {
	uint8_t code;
	const char * label;
}  rxantmodes [] =
{
	{	0,	"" },
};

#elif WITHANTSELECT2

static const struct {
	uint8_t code;
	const char * label;
}  antmodes [] =
{
	{	0,	"A1" },
	{	1,	"A2" },
};
#endif /* WITHANTSELECT || WITHANTSELECTRX */

#if WITHPOWERLPHP

static const struct {
	uint8_t code;
	const char * label;
}  pwrmodes [] =
{
	{ BOARDPOWERMIN, "LP" },
	{ BOARDPOWERMAX, "HP" },
};

// HP/LP
static size_t getvaltextpwrmode(char * buff, size_t count, int_fast32_t value)
{
	return local_snprintf_P(buff, count, "%s", pwrmodes [value]);
}

#endif /* WITHPOWERLPHP */

#if WITHNOTCHONOFF || WITHNOTCHFREQ

static const struct {
	uint8_t code;
	const char * label;
}  notchmodes [] =
{
//	{ BOARD_NOTCH_OFF, 		"" },
#if WITHLMSAUTONOTCH
	{ BOARD_NOTCH_AUTO, 	"ANTCH" },
#endif /* WITHLMSAUTONOTCH */
	{ BOARD_NOTCH_MANUAL, 	"NOTCH" },
};

static size_t getvaltextnotchmode(char * buff, size_t count, int_fast32_t value)
{
	switch (notchmodes [value].code)
	{
	default:
	case BOARD_NOTCH_OFF:
		return local_snprintf_P(buff, count, "%s", "OFF");
	case BOARD_NOTCH_MANUAL:
		return local_snprintf_P(buff, count, "%s", "FREQ");
	case BOARD_NOTCH_AUTO:
		return local_snprintf_P(buff, count, "%s", "AUTO");
	}
}

#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */


#if 1//WITHTX && WITHIF4DSP

static const struct {
	uint8_t code;
	const char * label;
}  txaudiosrcs [] =
{
	{ BOARD_TXAUDIO_MIKE, 	"MIKE", },
#if WITHUSBHW && defined (WITHUSBHW_HOST)
	{ BOARD_TXAUDIO_USBMIKE, "U_MIKE", },
#endif /* WITHUSBHW && defined (WITHUSBHW_HOST) */
#if WITHAFCODEC1HAVELINEINLEVEL	/* кодек имеет управление усилением с линейного входа */
	{ BOARD_TXAUDIO_LINE, 	"LINE", },
#endif /* WITHAFCODEC1HAVELINEINLEVEL */
#if WITHUSBHW && WITHUSBUACOUT
	{ BOARD_TXAUDIO_USB, 	"USB", },
#endif /* WITHUSBHW && WITHUSBUACOUT */
#if WITHUSBHW && WITHUSEUSBBT
	{ BOARD_TXAUDIO_BT, 	"BT", },
#endif /* WITHUSBHW && WITHUSEUSBBT */
	{ BOARD_TXAUDIO_2TONE, 	"2TONE", },
	{ BOARD_TXAUDIO_2T02k, 	"2T02k", },
	{ BOARD_TXAUDIO_NOISE, 	"NOISE", },
	{ BOARD_TXAUDIO_1TONE, 	"1TONE", },
	{ BOARD_TXAUDIO_MUTE, 	"MUTE", },
};

#define TXAUDIOSRC_COUNT (ARRAY_SIZE(txaudiosrcs))

static uint_fast8_t findtxaudioindex(uint_fast8_t code)
{
	uint_fast8_t i;

	for (i = 0; i < TXAUDIOSRC_COUNT; ++ i)
	{
		if (txaudiosrcs [i].code == code)
			return i;
	}
	return 0;
}

static size_t getvaltexttxaudio(char * buff, size_t count, int_fast32_t value)
{
	ASSERT(value >= 0 && value < (int) TXAUDIOSRC_COUNT);
	return local_snprintf_P(buff, count, "%s", txaudiosrcs [value].label);
}

#endif /* WITHTX && WITHIF4DSP */

#define PWRMODE_COUNT (sizeof pwrmodes / sizeof pwrmodes [0])
#define NOTCHMODE_COUNT (sizeof notchmodes / sizeof notchmodes [0])
#define PREAMPMODE_COUNT (sizeof pampmodes / sizeof pampmodes [0])
#define ATTMODE_COUNT (sizeof attmodes / sizeof attmodes [0])
#define AGCMODE_COUNT (sizeof agcmodes / sizeof agcmodes [0])
#define MAINSUBRXMODE_COUNT (sizeof mainsubrxmodes / sizeof mainsubrxmodes [0])

#define RXANTMODE_COUNT (sizeof rxantmodes / sizeof rxantmodes [0])
#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2
	#define ANTMODE_COUNT (sizeof antmodes / sizeof antmodes [0])
#else /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */
	#define ANTMODE_COUNT 1
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */

// проверка и приведение в допустимый диапазон значений, считанных из eeprom или принятых по CAT. Или при autosplit
static uint_fast32_t
vfy32up(
	uint_fast32_t v,
	uint_fast32_t bottom, uint_fast32_t upper, uint_fast32_t def)
{

	if (def > upper || def < bottom)
		def = bottom;
	if (v > upper || v < bottom)
		v = def;
	return v;
}

static uint_fast32_t
loadvfy32(
	nvramaddress_t place,
	uint_fast32_t bottom, uint_fast32_t top, uint_fast32_t def)
{
#if HARDWARE_IGNORENONVRAM
	return def;
#endif /* HARDWARE_IGNORENONVRAM */

	if (place == MENUNONVRAM)
		return def;

	const uint_fast32_t v = restore_i32(place);

	if (def >= top || def < bottom)
		def = bottom;

	if (v >= top || v < bottom)
	{
		save_i32(place, def);
		return def;
	}
	return v;
}

#if WITHIF4DSP

// профиль ацдиопроцессора

typedef struct mikproc_tag
{
	uint_fast8_t comp;
	uint_fast8_t complevel;
} mikproc_t;

/* Хранимые в NVRAM параметры обработки сигнала перед модулятором */
struct micproc
{
	uint8_t comp;
	uint8_t complevel;
} __PACKED;	// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

struct micprof_cell
{
	uint_fast8_t level;
	uint_fast8_t clip;
	uint_fast8_t agc;
	uint_fast8_t agcgain;
	uint_fast8_t mikeboost20db;
	uint_fast8_t eq_enable;
	uint8_t eq_params [BOARD_AFPROC_BANDS];
	uint_fast8_t cell_saved;
};

typedef struct micprof_cell	micprof_t;

#if WITHTOUCHGUI
static micprof_t micprof_cells [NMICPROFCELLS];
#endif /* WITHTOUCHGUI */

// индекс номера банка параметров обработки звука для данного режима
enum
{
	TXAPROFIG_CW,
	TXAPROFIG_SSB,
	TXAPROFIG_DIGI,
	TXAPROFIG_AM,
	TXAPROFIG_NFM,
	TXAPROFIG_DRM,
	TXAPROFIG_WFM,
	//
	TXAPROFIG_count
};

static const char * const mikprofiles [] =
{
		"Normal",
		"Forced",
		"Contest",
		"HiFi",
};
//
#define NMICPROFILES (ARRAY_SIZE(mikprofiles))	// оличество профилей управления обработкой звука
//static uint8_t gtxaprofiles [TXAPROFIG_count];	// индекс профиля для группы режимов передачи - значения 0..NMICPROFILES-1

// параметры фильтра на приеме

#define AFRESPONCEBASE 18
#define AFRESPONCEMIN 0
#define AFRESPONCEMAX (AFRESPONCEBASE * 2)	// -24..+24

static int_fast32_t getafresponcebase(void)
{
	return - AFRESPONCEBASE;
}

enum
{
	BWSET_SINGLE,	// параметры полосы пропускания - это одиночные значения полосы пропускания
	BWSET_PAIR		// параметры полосы пропускания - пара нижний срез/верхний срез
};


enum
{
	BWSET_WIDTHS = 3	// максимальное количество полос пропускания в одном bwsetsc_t
};

// индекс банка полос пропускания и коррекции АЧХ для данного режима
enum
{
	BWSETI_CW,
	BWSETI_SSB,
	BWSETI_SSBTX,
	BWSETI_NFMTX,
	BWSETI_DIGI,
	BWSETI_AM,
	BWSETI_NFM,
	BWSETI_DRM,
	BWSETI_WFM,
	//
	BWSETI_count
};

static const char
	strFlashWFM [] = "WFM",
	strFlashWide [] = "WID",
	strFlashMedium [] = "MED",
	strFlashNarrow [] = "NAR",
	strFlashNormal [] = "NOR";


// Частоты перестройки границ полосы пропускания
typedef struct
{
	uint16_t granulationleft;	// дискретность изменения параметра через CAT или меню - used if WITHAMHIGHKBDADJ enabled
	uint16_t granulationright;	// дискретность изменения параметра через CAT или меню - used if WITHAMHIGHKBDADJ enabled
	uint8_t left10_width10_low, left10_width10_high;	// пределы изменения параметров
	uint8_t right100_low, right100_high;	// пределы изменения параметров
} bwlimits_t;

typedef struct
{
	/* константные параметры */
	const bwlimits_t * limits;
	uint8_t bwpropi;	// BWPROPI_xxxx - used if WITHAMHIGHKBDADJ enabled
	uint8_t type;		// BWSET_SINGLE/BWSET_PAIR
	/* параметры, изменяемые через меню */
	uint8_t left10_width10, right100;	/* left выполняет роль width для телеграфных (BWSET_SINGLE) фильтров */
	uint8_t afresponce;	/* наклон АЧХ - на Samplerate/2 АЧХ становится на столько децибел  */
	uint8_t squareness10;	/* Коэффициент прямоугольности */
	uint8_t rxbw100;	/* полоса пропускания радиотракта (или 0 если вычисляется) в сотнях герц */
	uint8_t txbw100;	/* полоса пропускания радиотракта (или 0 если вычисляется), удвоенная девиация для NFM в сотнях герц*/
} bwprop_t;

// Частоты границ полосы пропускания
typedef struct
{
	uint8_t last;		// 0..BWSET_WIDTHS-1
	bwprop_t  * prop [BWSET_WIDTHS];				// частоты и другие свойства фильтров
	const char * labels [BWSET_WIDTHS];	// названия фильтров
} bwsetsc_t;

// Пределы изменения полосы пропускания для меню

#define BWGRANLOW	10		// низкочастотный скат фильтров подстраивается и меню с шагом 10 герц
#define BWGRANHIGH	100		// высокочастотный скат фильтров подстраивается с шагом 100 герц

#define BWCWLEFTMIN (100 / BWGRANLOW)	// 100 Hz..1800 Hz
#define BWCWLEFTMAX (1800 / BWGRANLOW)

#define BWLEFTMIN (50 / BWGRANLOW)	// 50 Hz..700 Hz
#define BWLEFTMAX (700 / BWGRANLOW)

#define BWRIGHTMIN (800 / BWGRANHIGH)	// 0.8 kHz-18 kHz
#define BWRIGHTMAX (18000 / BWGRANHIGH)

// полосы пропускания радиотракта для NFM
#define NBFMWIDTHRX 10000	// полоса тракта для bwprop_nfmnarrow
#define WBFMWIDTHRX 20000	// полоса тракта для bwprop_nfmwide
#define NBFMWIDTHTX 5000	// +/- 2.5 кГц удвоенная девиация для bwprop_nfmnarrow
#define WBFMWIDTHTX 10000	// +/- 5 кГц удвоенная девиация для bwprop_nfmwide

// bwlimits_nfm - left10_width10_low фиксированно 300 герц для работы CTCSS
static const bwlimits_t bwlimits_cw = { 100 / BWGRANLOW, 100 / BWGRANHIGH, BWCWLEFTMIN, BWCWLEFTMAX, 0, 0,  };
static const bwlimits_t bwlimits_am = { 50 / BWGRANLOW, 100 / BWGRANHIGH, BWLEFTMIN, BWLEFTMAX, BWRIGHTMIN, BWRIGHTMAX,  };
static const bwlimits_t bwlimits_ssb = { 50 / BWGRANLOW, 100 / BWGRANHIGH, BWLEFTMIN, BWLEFTMAX, BWRIGHTMIN, BWRIGHTMAX, };
static const bwlimits_t bwlimits_nfm = { 300 / BWGRANLOW, 100 / BWGRANHIGH, 300 / BWGRANLOW, 300 / BWGRANLOW, BWRIGHTMIN, BWRIGHTMAX, };
static const bwlimits_t bwlimits_wfm = { 50 / BWGRANLOW, 100 / BWGRANHIGH, BWLEFTMIN, BWLEFTMAX, BWRIGHTMIN, BWRIGHTMAX, };

// индекс банка полос пропускания для данного режима
enum
{
	BWPROPI_CWNARROW,
	BWPROPI_CWWIDE,
	BWPROPI_SSBWIDE,
	BWPROPI_SSBMEDIUM,
	BWPROPI_SSBNARROW,
	BWPROPI_SSBTX,
	BWPROPI_NFMTX,
	BWPROPI_AMWIDE,
	BWPROPI_AMNARROW,
	BWPROPI_DIGIWIDE,
	BWPROPI_NFMNARROW,
	BWPROPI_NFMWIDE,
	BWPROPI_WFM,
	//
	BWPROPI_count
};

#define AFRESPONCEDEFAULT (- 12)	// наклон АЧХ для голосовых режимов
#define AFRESPONCEWFM (+ 12)	// наклон АЧХ для WFM
#define AFRESPONCETXNFM (+ 12)	// наклон АЧХ для NFM
#define AFRESPONCEFLAT (0)

// Коэффициент прямоугольности фильтра в десятых долях
#define WITHSQUARENESSMIN 10
#define WITHSQUARENESSMAX 60

// Частоты границ полосы пропускания
// эти значения могут модифицироваться через меню
static bwprop_t bwprop_cwnarrow = { & bwlimits_cw, BWPROPI_CWNARROW, BWSET_SINGLE, 200 / BWGRANLOW, 0, AFRESPONCEFLAT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_cwwide = { & bwlimits_cw, BWPROPI_CWWIDE, BWSET_SINGLE, 500 / BWGRANLOW, 0, AFRESPONCEFLAT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_ssbwide = { & bwlimits_ssb, BWPROPI_SSBWIDE, BWSET_PAIR, 300 / BWGRANLOW, 3400 / BWGRANHIGH, AFRESPONCEDEFAULT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_ssbmedium = { & bwlimits_ssb, BWPROPI_SSBMEDIUM, BWSET_PAIR, 300 / BWGRANLOW, 2700 / BWGRANHIGH, AFRESPONCEDEFAULT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_ssbnarrow = { & bwlimits_ssb, BWPROPI_SSBNARROW, BWSET_PAIR, 300 / BWGRANLOW, 2200 / BWGRANHIGH, AFRESPONCEDEFAULT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_ssbtx = { & bwlimits_ssb, BWPROPI_SSBTX, BWSET_PAIR, 300 / BWGRANLOW, 3400 / BWGRANHIGH, AFRESPONCEFLAT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_nfmtx = { & bwlimits_ssb, BWPROPI_SSBTX, BWSET_PAIR, 300 / BWGRANLOW, 3400 / BWGRANHIGH, AFRESPONCETXNFM + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_amwide = { & bwlimits_am, BWPROPI_AMWIDE, BWSET_PAIR, 100 / BWGRANLOW, 9000 / BWGRANHIGH, AFRESPONCEDEFAULT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_amnarrow = { & bwlimits_am, BWPROPI_AMNARROW, BWSET_PAIR, 100 / BWGRANLOW, 4500 / BWGRANHIGH, AFRESPONCEDEFAULT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_digiwide = { & bwlimits_ssb, BWPROPI_DIGIWIDE, BWSET_PAIR, 50 / BWGRANLOW, 5500 / BWGRANHIGH, AFRESPONCEFLAT + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };
static bwprop_t bwprop_nfmnarrow = { & bwlimits_nfm, BWPROPI_NFMNARROW, BWSET_PAIR, 300 / BWGRANLOW, 3400 / BWGRANHIGH, AFRESPONCEDEFAULT + AFRESPONCEBASE, WITHSQUARENESSMIN, NBFMWIDTHRX / BWGRANHIGH, NBFMWIDTHTX / BWGRANHIGH, };
static bwprop_t bwprop_nfmwide = { & bwlimits_nfm, BWPROPI_NFMWIDE, BWSET_PAIR, 300 / BWGRANLOW, 4000 / BWGRANHIGH, AFRESPONCEFLAT + AFRESPONCEBASE, WITHSQUARENESSMIN, WBFMWIDTHRX / BWGRANHIGH, WBFMWIDTHTX / BWGRANHIGH, };
static bwprop_t bwprop_wfm = { & bwlimits_wfm, BWPROPI_WFM, BWSET_PAIR, 100 / BWGRANLOW, 12000 / BWGRANHIGH, AFRESPONCEWFM + AFRESPONCEBASE, WITHSQUARENESSMIN, 0, 0, };

// Способ представления частот и количество профилей полосы пропускания,
// а так же названия полос пропускания для отображения
static const bwsetsc_t bwsetsc [BWSETI_count] =
{
	{ 2, { & bwprop_cwwide, & bwprop_cwnarrow, & bwprop_ssbwide, }, { strFlashWide, strFlashNarrow, strFlashNormal, }, },	// BWSETI_CW
	{ 2, { & bwprop_ssbwide, & bwprop_ssbmedium, & bwprop_ssbnarrow, }, { strFlashWide, strFlashMedium, strFlashNarrow, }, },	// BWSETI_SSB
	{ 0, { & bwprop_ssbtx, }, { strFlashNormal, }, },	// BWSETI_SSBTX
	{ 0, { & bwprop_nfmtx, }, { strFlashNormal, }, },	// BWSETI_NFMTX
	{ 0, { & bwprop_digiwide, }, { strFlashNormal, }, },	// BWSETI_DIGI
	{ 1, { & bwprop_amwide, & bwprop_amnarrow, }, { strFlashWide, strFlashNarrow, }, },	// BWSETI_AM
	{ 1, { & bwprop_nfmnarrow, & bwprop_nfmwide, }, { strFlashNarrow, strFlashWide, }, },	// BWSETI_NFM
	{ 0, { & bwprop_amwide, }, { strFlashNormal, }, },	// BWSETI_DRM
	{ 0, { & bwprop_wfm, }, { strFlashWFM, }, },	// BWSETI_WFM
};

// выбранная полоса пропускания в каждом режиме
static uint8_t bwsetpos [BWSETI_count];

// Используется для обмена с NVRAN параметрами фильтров
static bwprop_t * const bwprops [BWPROPI_count] =
{
	& bwprop_cwnarrow,	// BWPROPI_CWNARROW,
	& bwprop_cwwide,	// BWPROPI_CWWIDE,
	& bwprop_ssbwide,	// BWPROPI_SSBWIDE,
	& bwprop_ssbmedium,	// BWPROPI_SSBMEDIUM,
	& bwprop_ssbnarrow,	// BWPROPI_SSBNARROW
	& bwprop_ssbtx,		// BWPROPI_SSBTX
	& bwprop_nfmtx,		// BWPROPI_NFMTX
	& bwprop_amwide,	// BWPROPI_AMWIDE,
	& bwprop_amnarrow,	// BWPROPI_AMNARROW,
	& bwprop_digiwide,	// BWPROPI_DIGIWIDE,
	& bwprop_nfmnarrow,	// BWPROPI_NFMNARROW,
	& bwprop_nfmwide,	// BWPROPI_NFMWIDE,
	& bwprop_wfm,		// BWPROPI_WFM,
};

// получить тип фильтра
static int_fast16_t
bwseti_getwide(
	uint_fast8_t bwseti
	)
{
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	switch (p->type)
	{
	case BWSET_SINGLE:
		return 0;

	default:
		return 1;
	}
}

// получить наклон АЧХ фильтра
static int_fast8_t
bwseti_getafresponce(
	uint_fast8_t bwseti
	)
{
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	switch (p->type)
	{
	case BWSET_SINGLE:
		return 0;

	default:
		return p->afresponce - AFRESPONCEBASE;
	}
}

// получить полосу пропускания фильтра
static int_fast16_t
bwseti_getwidth(
	uint_fast8_t bwseti
	)
{
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	switch (p->type)
	{
	case BWSET_SINGLE:
		{
			const int_fast16_t width = p->left10_width10 * BWGRANLOW;
			const int_fast16_t width_2 = width / 2;
			const int_fast16_t center = gcwpitch10 * CWPITCHSCALE;
			return (center > width_2) ? width : (center * 2);
		}

	default:
	case BWSET_PAIR:
		return p->right100 * BWGRANHIGH - p->left10_width10 * BWGRANLOW;
	}
}

// получить полосу пропускания NFM редима
static int_fast16_t
bwseti_getnfmbw(
	uint_fast8_t bwseti,
	uint_fast8_t tx
	)
{
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	return (tx ? p->txbw100 : p->rxbw100) * BWGRANHIGH;
}

// получить нижнюю частоту среза фильтра
static int_fast16_t
bwseti_getlow(
	uint_fast8_t bwseti
	)
{
	// gssbtxlowcut10 * BWGRANLOW
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	switch (p->type)
	{
	case BWSET_PAIR:
		return p->left10_width10 * BWGRANLOW;

	default:
	case BWSET_SINGLE:
		{
			const int_fast16_t width = p->left10_width10 * BWGRANLOW;
			const int_fast16_t width2 = width / 2;
			const int_fast16_t center = gcwpitch10 * CWPITCHSCALE;
			return (center > width2) ? (center - width2) : 0;
		}
	}
}

// получить верхнюю частоту среза фильтра
static int_fast16_t
bwseti_gethigh(
	uint_fast8_t bwseti
	)
{
	// gssbtxhighcut100 * BWGRANHIGH
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	switch (p->type)
	{
	case BWSET_PAIR:
		return p->right100 * BWGRANHIGH;

	default:
	case BWSET_SINGLE:
		{
			const int_fast16_t width = p->left10_width10 * BWGRANLOW;
			const int_fast16_t width2 = width / 2;
			const int_fast16_t center = gcwpitch10 * CWPITCHSCALE;
			return (center > width2) ? (center + width2) : (center * 2);
		}
	}
}

// получить код управления сглаживанием скатов фильтра
static int_fast16_t
bwseti_getsquareness10(
	uint_fast8_t bwseti
	)
{
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	return p->squareness10;
}

// индекс набора параметров слухового приема
enum
{
	AGCSETI_SSB,
	AGCSETI_CW,
	AGCSETI_FLAT,	// NFM
	AGCSETI_AM,		// AM, SAM
	AGCSETI_DRM,
	AGCSETI_DIGI,
	//
	AGCSETI_COUNT
};

/* структура хранения параметров в NVRAM */
typedef struct agcseti_tag
{
	/* параметры АРУ по режимам работы */
	uint8_t rate;
	uint8_t t0;
	uint8_t t1;
	uint8_t release10;
	uint8_t t4;
	uint8_t thung10;
} __PACKED agcseti_t;	// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

struct afsetitempl
{
	/* начальные значения параметров АРУ */
	uint8_t rate; 		// = 10;	// на agc_rate дБ изменения входного сигнала 1 дБ выходного
	uint8_t t0; 		// = 0;	// in 1 mS steps. 0=0 mS	charge fast
	uint8_t t1; 		// = 120;	// in 1 mS steps. 120=120 mS	charge slow
	uint8_t release10; 	// = 5;		// in 0.1 S steps. 0.5 S discharge slow
	uint8_t t4; 		// = 50;	// in 1 mS steps. 35=35 mS discharge fast
	uint8_t thung10; 	// = 3;	// 0.1 S hung time (0.3 S recomennded).
	uint8_t scale; 		// = 100;	// 100% - требуемый выход от АРУ
};

#define AGC_RATE_FLAT	192	//(UINT8_MAX - 1)
#define AGC_RATE_SSB	10
#define AGC_RATE_DIGI	3
#define AGC_RATE_DRM	3

static const struct afsetitempl aft [AGCSETI_COUNT] =
{
	//AGCSETI_SSB,
	{
		AGC_RATE_SSB,		// agc_rate
		0,		// agc_t0
		120,	// agc_t1
		5,		// agc_release10
		50,		// agc_t4
		3,		// agc_thung10
		100,	// agc_scale
	},
	//AGCSETI_CW,
	{
		AGC_RATE_SSB,		// agc_rate
		0,		// agc_t0
		120,	// agc_t1
		1,		// agc_release10
		50,		// agc_t4
		1,		// agc_thung10
		100,	// agc_scale
	},
	//AGCSETI_FLAT,
	{
		AGC_RATE_FLAT,		// agc_rate
		0,		// agc_t0
		120,	// agc_t1
		1,		// agc_release10
		50,		// agc_t4
		1,		// agc_thung10
		100,	// agc_scale
	},
	//AGCSETI_AM,
	{
#if 0
		AGC_RATE_FLAT,		// agc_rate
		100,	// agc_t0
		100,	// agc_t1
		1,		// agc_release10
		100,	// agc_t4
		0,		// agc_thung10
		25,		// agc_scale
#else
		AGC_RATE_FLAT,		// agc_rate
		0,		// agc_t0
		120,	// agc_t1
		1,		// agc_release10
		50,		// agc_t4
		1,		// agc_thung10
		100,	// agc_scale
#endif
	},
	//AGCSETI_DRM,
	{
		AGC_RATE_DRM,		// agc_rate
		0,		// agc_t0
		120,	// agc_t1
		1,		// agc_release10
		50,		// agc_t4
		1,		// agc_thung10
		100,	// agc_scale
	},
	//AGCSETI_DIGI,
	{
		AGC_RATE_DIGI,		// agc_rate
		0,		// agc_t0
		120,	// agc_t1
		1,		// agc_release10
		50,		// agc_t4
		1,		// agc_thung10
		100,	// agc_scale
	},
};


typedef struct agcp_tag
{
	uint8_t rate; 		// = 10;	// на gagc_rate дБ изменения входного сигнала 1 дБ выходного
	uint8_t t0; 		// = 0;		// in 1 mS steps. 0=0 mS	charge fast
	uint8_t t1; 		// = 120;	// in 1 mS steps. 120=120 mS	charge slow
	uint8_t release10; // = 5;		// in 0.1 S steps. 0.5 S discharge slow - время разряда медленной цепи АРУ
	uint8_t t4; 		// = 50;	// in 1 mS steps. 35=35 mS discharge fast - время разряда быстрой цепи АРУ
	uint8_t thung10; 	// = 3;	// 0.1 S hung time (0.3 S recomennded).
	uint8_t scale; 	// = 100
} agcp_t;

static agcp_t gagc [AGCSETI_COUNT];

#endif /* WITHIF4DSP */

const struct paramdefdef * const * getmiddlemenu_cw(unsigned * size);
const struct paramdefdef * const * getmiddlemenu_ssb(unsigned * size);
const struct paramdefdef * const * getmiddlemenu_am(unsigned * size);
const struct paramdefdef * const * getmiddlemenu_nfm(unsigned * size);
const struct paramdefdef * const * getmiddlemenu_digi(unsigned * size);
const struct paramdefdef * const * getmiddlemenu_wfm(unsigned * size);

const struct paramdefdef * const * getbwmenu_cw(unsigned * size);
const struct paramdefdef * const * getbwmenu_ssb(unsigned * size);
const struct paramdefdef * const * getbwmenu_am(unsigned * size);
const struct paramdefdef * const * getbwmenu_nfm(unsigned * size);
const struct paramdefdef * const * getbwmenu_digi(unsigned * size);
const struct paramdefdef * const * getbwmenu_wfm(unsigned * size);


#if WITHIF4DSP
	#if (LO4_SIDE == LOCODE_LOWER) || (LO4_SIDE == LOCODE_UPPER) || (LO4_SIDE == LOCODE_INVALID)
		#define DEFAULT_DSP_LO5SIDE	LOCODE_TARGETED	/* Этот гетеродин управляется для получения требуемой боковой */
	#else
		#define DEFAULT_DSP_LO5SIDE	LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#endif
	// "Дятел"
	// Комментарий к "Пиону": Чтоб принимать usb надо чтобы приемник был настроен на 4012 Гц ниже, чтоб нбп - ниже на 7012Гц

	/* XX_PROCESSING_PITCH_XX: В случае наличия DSP процессора за смесительным детектором - на какую частоту переносим (в герцах). */
	/* Режимы, использующие смесительный детектор для слухового приёма, так же относятся к требующим включённого последнего гетеродина. */
	#define	SSB_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	SSB_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	DIGI_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	DIGI_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	BPSK_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	BPSK_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	CW_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	CW_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	CWZ_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	CWZ_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	AM_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	AM_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	SAM_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	SAM_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	NFM_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	NFM_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	DRM_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	DRM_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

	#define	WFM_LO5_SIDE_RX		DEFAULT_DSP_LO5SIDE
	#define	WFM_LO5_SIDE_TX		DEFAULT_DSP_LO5SIDE

#else /* WITHIF4DSP */
	/* XX_PROCESSING_PITCH_XX: В случае наличия DSP процессора за смесительным детектором - на какую частоту переносим (в герцах). */
	/* Режимы, использующие смесительный детектор для слухового приёма, так же относятся к требующим включённого последнего гетеродина. */
	#define	CW_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#define	CW_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */

	#define	CWZ_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#define	CWZ_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */

	#if ATMEGA_CTLSTYLE_V9SF_RX3QSP_H_INCLUDED
		#define	AM_PROCESSING_PITCH_RX		(455000L)	/* переносим на 455 кГц */
		#define	AM_PROCESSING_PITCH_TX		0
		#define	AM_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
		#define	AM_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#else
		#define	AM_PROCESSING_PITCH_RX		0
		#define	AM_PROCESSING_PITCH_TX		0
		#define	AM_LO5_SIDE_RX		LOCODE_INVALID	/* Этого гетеродина нет. */
		#define	AM_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#endif

	#define	SSB_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#define	SSB_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */

	#define	DIGI_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#define	DIGI_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */

	#define	BPSK_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#define	BPSK_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */

	#define	NFM_LO5_SIDE_RX		LOCODE_INVALID	/* Этого гетеродина нет. */
	#define	NFM_LO5_SIDE_TX		LOCODE_LOWER	/* Не выключать третий гетеродин - при NFM используется тот же тракт. */

	#define	DRM_LO5_SIDE_RX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */
	#define	DRM_LO5_SIDE_TX		LOCODE_LOWER	/* При преобразовании на этом гетеродине нет инверсии спектра */

	#define	WFM_LO5_SIDE_RX		LOCODE_INVALID	/* Этого гетеродина нет. */
	#define	WFM_LO5_SIDE_TX		LOCODE_INVALID	/* Этого гетеродина нет. */
#endif /* WITHIF4DSP */
/* шаг настройки для разных режимов приема.
 * После деления на 10 значения должны влезть в 8 бит беззнаковое число.
 */

#define STEP_MINIMAL	10		/* минимальный шаг перестройки */
#define STEP_SSB_HIGH	10		/* шаг для SSB (USB/LSB/CW/CWR) при применении валкдера с большим к-вом шагов */
#define STEP_SSB_LOW	50		/* шаг для SSB (USB/LSB/CW/CWR) при применении валкдера с небольшим к-вом шагов */
#define	STEP_AM_HIGH	100		/* шаг для AM */
#define	STEP_AM_LOW		200		/* шаг для AM */
#define STEP_DRM	1000	/* шаг для DRM */
#define STEP_FM		250		/* шаг для FM */
#define	STEP_CWZ	10		/* шаг для CWZ (калибровка гетеродинов)  */
#define	STEP_WFM_LOW		1000		/* шаг для WFM */
#define	STEP_WFM_HIGH		2500		/* шаг для WFM */

//#define	STEP_GENERAL	100000		/* приращение при перестройке в режиме general coverage */
struct modetempl
{
	uint8_t step10 [2];		/* индексинуется gbigstep */
	int16_t autosplitK;		/* смещение в килогерцах для включения режима autosplit */
	uint8_t nar : 1;			/* разрешение включения НЧ фильтра в этом режиме */
	uint8_t txcw : 1;			/* Включение передачи в обход балансного модулятора */
	uint8_t vox : 1;			/* в этом режиме возможно использование VOX */
	uint8_t wbkin : 1;			/* в этом режиме возможно использование BREAK-IN */
	uint8_t abkin : 1;			/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
	uint8_t mute : 1;			/* в этом режиме запрещён микрофонный усилитель */
	uint8_t wifshift : 1;		/* в этом режиме разрешено использовать параметры IF SHIFT */
	uint8_t wpbt : 1;			/* в этом режиме разрешено использовать параметры PBT */
	uint8_t subtone: 1;		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
	uint8_t lo5side [2];		/* в этом режиме не выключать последний гетеродин (RX и TX)  */
#endif /* ! defined (LO5_SIDE) */
	uint8_t defagcmode;		/* начальный режим АРУ */
#if WITHTX
	portholder_t txgfva [TXGFI_SIZE];	// состояния выходов для разных режимов
	uint8_t sdtnva [TXGFI_SIZE];	// признаки включения самоконтроля для разных режимов
#endif /* WITHTX */
#if WITHIF4DSP
	uint8_t dspmode [2];		// Управление для DSP в режиме приёма и передачи
	uint8_t bwsetis [2];			// индекс банка полос пропускания для данного режима в режиме приёма и передачи
	int16_t bw6s [2];			// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль) в режиме приёма и передачи.
	uint8_t txaudiocode;			// источник звукового сигнала для данного режима (код BOARD_TXAUDIO_xxx)
	uint8_t txaprofgp;		// группа профилей обработки звука
	uint8_t agcseti;			// параметры слухового приема
#else /* WITHIF4DSP */
	uint8_t detector [2];		/* код детектора RX и TX */
#endif /* WITHIF4DSP */
	const struct paramdefdef * const * (* middlemenu)(unsigned * size);	// параметры в middle menu
	const struct paramdefdef * const * (* bwmenu)(unsigned * size);		// параметры регулирвки полосы
	uint8_t miclass;			// для запоминания memory
	const char * label;					// для контроля правильности инициализации структуры
};

enum miclass_tag
{
	MICLASS_CW,
	MICLASS_DIGI,
	MICLASS_PHONE,
	//
	MICLASS_count
};

// modes
// Порядок элементов в этом массиве должен совпадать с элементми enum,
// в котором определён MODE_COUNT
static const struct modetempl mdt [MODE_COUNT] =
{
	/* MODE_CW */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_CW
		1,					/*  смещение в килогерцах для включения режима autosplit */
		1,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		1,		/* TXCW Включение передачи в обход балансного модулятора */
		0,		/* в этом режиме возможно использование VOX */
		1,		/* в этом режиме возможно использование BREAK-IN */
		1, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ CW_LO5_SIDE_RX, CW_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_FAST,	/* начальный режим АРУ для MODE_CW */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TRANS, TXGFV_TX_CW, }, // txgfva для CW
		{ 0, 0, 0, 1 },	// признаки включения самоконтроля для CW
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_SSB, DSPCTL_MODE_TX_CW, },	// Управление для DSP в режиме приёма и передачи - режим узкого фильтра
		{ BWSETI_CW, BWSETI_CW },				// индекс банка полос пропускания для данного режима
		{ 0, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MUTE,		// источник звукового сигнала для данного режима
		TXAPROFIG_CW,				// группа профилей обработки звука
		AGCSETI_CW,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, },		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_cw,
		getbwmenu_cw,
		MICLASS_CW,
		"CW",
	},
	/* MODE_SSB */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_SSB
		5,					/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		1, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		1,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ SSB_LO5_SIDE_RX, SSB_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для SSB
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для SSB
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_SSB, DSPCTL_MODE_TX_SSB, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_SSB, BWSETI_SSBTX, },				// индекс банка полос пропускания для данного режима
		{ 0, 0, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
		TXAPROFIG_SSB,				// группа профилей обработки звука
		AGCSETI_SSB,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, },		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_ssb,
		getbwmenu_ssb,
		MICLASS_PHONE,
		"SSB",
	},
	/* MODE_AM */
	{
		{ STEP_AM_HIGH / 10, STEP_AM_LOW / 10, },	// step for MODE_AM
		5,					/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		1,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		1, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ AM_LO5_SIDE_RX, AM_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_AM */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_AM, TXGFV_TX_AM, }, // txgfva для AM
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для AM
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_AM, DSPCTL_MODE_TX_AM, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_AM, BWSETI_SSBTX, },				// индекс банка полос пропускания для данного режима
		{ 0, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
		TXAPROFIG_AM,				// группа профилей обработки звука
		AGCSETI_AM,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_AM, BOARD_DETECTOR_AM, }, 		/* AM detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_am,
		getbwmenu_am,
		MICLASS_PHONE,
		"AM",
	},
#if WITHSAM
	/* MODE_SAM  synchronous AM demodulation */
	{
		{ STEP_AM_HIGH / 10, STEP_AM_LOW / 10, },	// step for MODE_SAM
		5,					/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		1,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ SAM_LO5_SIDE_RX, SAM_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_AM */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_AM, TXGFV_TX_AM, }, // txgfva для AM
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для AM
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_SAM, DSPCTL_MODE_TX_AM, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_AM, BWSETI_SSBTX, },				// индекс банка полос пропускания для данного режима
		{ 0, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
		TXAPROFIG_AM,				// группа профилей обработки звука
		AGCSETI_AM,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_AM, BOARD_DETECTOR_AM, }, 		/* AM detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_am,
		getbwmenu_am,
		MICLASS_PHONE,
		"SAM",
	},
#endif /* WITHSAM */
	/* MODE_NFM */
	{
		{ STEP_FM / 10, STEP_FM / 10, },	// step for MODE_NFM
		- 600,	/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		1,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		1, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		1,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ NFM_LO5_SIDE_RX, NFM_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_FAST,	/* начальный режим АРУ для MODE_NFM */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_NFM, TXGFV_TX_NFM, }, // txgfva для NFM
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для NFM
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_NFM, DSPCTL_MODE_TX_NFM, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_NFM, BWSETI_NFMTX, },				// индекс банка полос пропускания для данного режима
		{ 0, 0, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
		TXAPROFIG_NFM,				// группа профилей обработки звука
		AGCSETI_FLAT,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_FM, BOARD_DETECTOR_FM, }, 		/* FM detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_nfm,
		getbwmenu_nfm,
		MICLASS_PHONE,
		"NFM",
	},
	/* MODE_DRM */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_DRM
		0,					/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ DRM_LO5_SIDE_RX, DRM_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_DRM */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для DRM
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для DRM
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_DRM, DSPCTL_MODE_TX_SSB, },	// Управление для DSP в режиме приёма и передачи - режим узкого фильтра
		{ BWSETI_DRM, BWSETI_DRM, },				// индекс банка полос пропускания для данного режима
		{ 12000, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MUTE,		// источник звукового сигнала для данного режима
		TXAPROFIG_AM,				// группа профилей обработки звука
		AGCSETI_DRM,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_MUTE, BOARD_DETECTOR_MUTE, },		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_am,
		getbwmenu_am,
		MICLASS_count,
		"DRM",
	},
	/* MODE_CWZ - этот режим при передаче используется во время TUNE. */
	{
		{ STEP_CWZ / 10, STEP_CWZ / 10, },	// step for MODE_CWZ
		0,					/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		1,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		0,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ CWZ_LO5_SIDE_RX, CWZ_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_MED,	/* начальный режим АРУ для MODE_CWZ */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_CW, TXGFV_TX_CW, }, // txgfva для CWZ (TUNE)
		{ 0, 0, 1, 1 },	// признаки включения самоконтроля для CWZ (TUNE)
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_DSB, DSPCTL_MODE_TX_CW, },	// Управление для DSP в режиме приёма и передачи - режим узкого фильтра
		{ BWSETI_SSB, BWSETI_CW, },				// индекс банка полос пропускания для данного режима
		{ 0, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MUTE,		// источник звукового сигнала для данного режима
		TXAPROFIG_SSB,				// группа профилей обработки звука
		AGCSETI_SSB,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_TUNE, },		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_am,
		getbwmenu_am,
		MICLASS_count,
		"CWZ",
	},
#if WITHWFM || WITHMODESETFULLNFMWFM
	/* WFM mode if=10.7 MHz */
	/* MODE_WFM */
	{
		{ STEP_WFM_HIGH / 10, STEP_WFM_LOW / 10, },	// step for MODE_CW
		0,			/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		1,		/* Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		0,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ WFM_LO5_SIDE_RX, WFM_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_FAST,	/* начальный режим АРУ для MODE_NFM */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_CW, TXGFV_TX_CW, }, // txgfva для AM
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для AM
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_WFM, DSPCTL_MODE_TX_SSB, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_WFM, BWSETI_WFM, },				// индекс банка полос пропускания для данного режима
		{ INT16_MAX, INT16_MAX, },	// bypass, фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MUTE,		// источник звукового сигнала для данного режима
		TXAPROFIG_SSB,				// группа профилей обработки звука
		AGCSETI_SSB,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_WFM, BOARD_DETECTOR_WFM, },		/* WFM detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_wfm,
		getbwmenu_wfm,
		MICLASS_count,
		"WFM",
	},
#endif /* WITHWFM || WITHMODESETFULLNFMWFM */
	/* MODE_DIGI */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_SSB
		5,		/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		1,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ SSB_LO5_SIDE_RX, SSB_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для SSB
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для SSB
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_SSB, DSPCTL_MODE_TX_DIGI, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_DIGI, BWSETI_DIGI, },				// индекс банка полос пропускания для данного режима
		{ 0, 0, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
	#if WITHUSBHW && WITHUSBUACOUT
		BOARD_TXAUDIO_USB,		// источник звукового сигнала для данного режима
	#else /* WITHUSBHW && WITHUSBUACOUT */
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
	#endif /* WITHUSBHW && WITHUSBUACOUT */
		TXAPROFIG_DIGI,				// группа профилей обработки звука
		AGCSETI_DIGI,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, },		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_digi,
		getbwmenu_digi,
		MICLASS_DIGI,
		"DIG",
	},
	/* MODE_RTTY */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_CW
		5,			/*  смещение в килогерцах для включения режима autosplit */
		1,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ DIGI_LO5_SIDE_RX, DIGI_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для DIGI
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для DIGI
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_RTTY, DSPCTL_MODE_TX_RTTY, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_DIGI, BWSETI_DIGI, },				// индекс банка полос пропускания для данного режима
		{ 0, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
	#if WITHUSBHW && WITHUSBUACOUT
		BOARD_TXAUDIO_USB,		// источник звукового сигнала для данного режима
	#else /* WITHUSBHW && WITHUSBUACOUT */
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
	#endif /* WITHUSBHW && WITHUSBUACOUT */
		TXAPROFIG_DIGI,				// группа профилей обработки звука
		AGCSETI_DIGI,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, }, 		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_digi,
		getbwmenu_digi,
		MICLASS_count,
		"TTY",
	},
	/* MODE_JTTY */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_CW
		5,			/*  смещение в килогерцах для включения режима autosplit */
		1,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ DIGI_LO5_SIDE_RX, DIGI_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для DIGI
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для DIGI
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_JTTY, DSPCTL_MODE_TX_JTTY, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_DIGI, BWSETI_DIGI, },				// индекс банка полос пропускания для данного режима
		{ 0, 0*INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
	#if WITHUSBHW && WITHUSBUACOUT
		BOARD_TXAUDIO_USB,		// источник звукового сигнала для данного режима
	#else /* WITHUSBHW && WITHUSBUACOUT */
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
	#endif /* WITHUSBHW && WITHUSBUACOUT */
		TXAPROFIG_DIGI,				// группа профилей обработки звука
		AGCSETI_DIGI,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, }, 		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_digi,
		getbwmenu_digi,
		MICLASS_count,
		"JTY",
	},
#if WITHMODEM
	/* MODE_MODEM */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_MODEM
		5,			/*  смещение в килогерцах для включения режима autosplit */
		1,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		0,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ BPSK_LO5_SIDE_RX, BPSK_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для DIGI
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для DIGI
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_BPSK, DSPCTL_MODE_TX_BPSK, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_DIGI, BWSETI_DIGI, },				// индекс банка полос пропускания для данного режима
		{ 0, INT16_MAX, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MUTE,		// источник звукового сигнала для данного режима
		TXAPROFIG_SSB,				// группа профилей обработки звука
		AGCSETI_SSB,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, }, 		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_digi,
		getbwmenu_digi,
		MICLASS_count,
		"MDM",
	},
#endif /* WITHMODEM */
	/* MODE_ISB */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_SSB
		5,					/*  смещение в килогерцах для включения режима autosplit */
		0,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* TXCW Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		0, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		0,		/* в этом режиме запрещён микрофонный усилитель */
		1,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		1,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ SSB_LO5_SIDE_RX, SSB_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для SSB
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для SSB
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_ISB, DSPCTL_MODE_TX_ISB, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_SSB, BWSETI_SSBTX, },				// индекс банка полос пропускания для данного режима
		{ 0, 0, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
	#if WITHUSBHW && WITHUSBUACOUT
		BOARD_TXAUDIO_USB,		// источник звукового сигнала для данного режима
	#else /* WITHUSBHW && WITHUSBUACOUT */
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
	#endif /* WITHUSBHW && WITHUSBUACOUT */
		TXAPROFIG_SSB,				// группа профилей обработки звука
		AGCSETI_SSB,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, },		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_ssb,
		getbwmenu_ssb,
		MICLASS_count,
		"ISB",
	},
#if WITHFREEDV
	/* MODE_FREEDV */
	{
		{ STEP_SSB_HIGH / 10, STEP_SSB_LOW / 10, },	// step for MODE_FREEDV
		5,			/*  смещение в килогерцах для включения режима autosplit */
		1,		/* nar: разрешение включения НЧ фильтра в этом режиме */
		0,		/* Включение передачи в обход балансного модулятора */
		1,		/* в этом режиме возможно использование VOX */
		0,		/* в этом режиме возможно использование BREAK-IN */
		1, 		/* в этом режиме возможно использование BREAK-IN если включён режим SSB TXCW */
		1,		/* в этом режиме запрещён микрофонный усилитель */
		0,		/* в этом режиме разрешено использовать параметры IF SHIFT */
		0,		/* в этом режиме разрешено использовать параметры PBT */
		0,		/* в этом режиме разрешено использовать subtones */
#if ! defined (LO5_SIDE)
		{ BPSK_LO5_SIDE_RX, BPSK_LO5_SIDE_TX, },
#endif /* ! defined (LO5_SIDE) */
		AGCMODE_SLOW,	/* начальный режим АРУ для MODE_SSB */
#if WITHTX
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB, }, // txgfva для DIGI
		{ 0, 0, 0, 0 },	// признаки включения самоконтроля для DIGI
#endif /* WITHTX */
#if WITHIF4DSP
		{ DSPCTL_MODE_RX_FREEDV, DSPCTL_MODE_TX_FREEDV, },	// Управление для DSP в режиме приёма и передачи - режим широкого фильтра
		{ BWSETI_SSB, BWSETI_SSBTX, },				// индекс банка полос пропускания для данного режима
		{ 0, 0, },	// фиксированная полоса пропускания в DSP (if6) для данного режима (если не ноль).
		BOARD_TXAUDIO_MIKE,		// источник звукового сигнала для данного режима
		TXAPROFIG_SSB,				// группа профилей обработки звука
		AGCSETI_SSB,
#else /* WITHIF4DSP */
		{ BOARD_DETECTOR_SSB, BOARD_DETECTOR_SSB, }, 		/* ssb detector used */
#endif /* WITHIF4DSP */
		getmiddlemenu_ssb,
		getbwmenu_ssb,
		MICLASS_count,
		"FDV",
	},
#endif /* WITHFREEDV */
};

/* описатели режимов. код режима - индекс в этом массиве
*/
typedef struct submodeprops_tag
{
	uint_least8_t qflags;		/* флаги подрежима */
	uint_least8_t mode;			/* код семейства режимов */
	uint_least8_t qcatmodecode;		/* Kenwood CAT mode code */
	uint_least8_t ycatmodecode;		/* Yaesu CAT mode code */
	uint_fast16_t qcatwidth;		/* полоса режима, рапортуемая через CAT */
									// The FW command cannot be used in SSB or AM mode (an error tone will sound).

	const char * qlabel;
} submodeprops_t;

/* флаги подрежима */
#define QMODEF_HARDLSB	0x01		// для режимов приема на нижней боковой	 (CWR, LSB)
#define QMODEF_SMARTLSB	0x02	// для режимов приема на нижней боковой	 (CWR, LSB) в зависимости от частоты

// Порядок элементов в этом массиве должен совпадать с элементми enum,
// в котором определён SUBMODE_COUNT
static const submodeprops_t submodes [SUBMODE_COUNT] =
{
#if WITHMODESETSMART
	/* SUBMODE_SSBSMART */
	{
		QMODEF_SMARTLSB,
		MODE_SSB, 	/* индекс семейства режимов */
		0x02,			/* Kenwood CAT mode code */
		0x01,		/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"SSB",
	},
	/* SUBMODE_CWSMART */
	{
		QMODEF_SMARTLSB,
		MODE_CW, 	/* индекс семейства режимов */
		0x03,			/* Kenwood CAT mode code */
		0x02,		/* Yaesu CAT mode code */
		500,		/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"CW",
	},
	/* SUBMODE_CWZSMART */
	{
		QMODEF_SMARTLSB,
		MODE_CWZ, 	/* индекс семейства режимов */
		UINT8_MAX,			/* Kenwood CAT mode code */
		UINT8_MAX,			/* Yaesu CAT mode code */
		500,		/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"CWZ",
	},
	/* SUBMODE_DIGISMART */
	{
		QMODEF_SMARTLSB,
		MODE_DIGI, 	/* индекс семейства режимов */
		0x06,		/* Kenwood CAT mode code */
		0x0A,		/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"DIG",
	},
#else /* WITHMODESETSMART */
	/* SUBMODE_USB */
	{
		0,
		MODE_SSB, 	/* индекс семейства режимов */
		0x02,		/* Kenwood CAT mode code */
		0x01,		/* Yaesu CAT mode code */
		3100,			/* полоса фильтра режима, возвращаемая через CAT */
		"USB",
	},
	/* SUBMODE_LSB */
	{
		QMODEF_HARDLSB,
		MODE_SSB, 	/* индекс семейства режимов */
		0x01,		/* Kenwood CAT mode code */
		0x00,		/* Yaesu CAT mode code */
		3100,			/* полоса фильтра режима, возвращаемая через CAT */
		"LSB",
	},
	/* SUBMODE_CW */
	{
		0,
		MODE_CW, 	/* индекс семейства режимов */
		0x03,			/* Kenwood CAT mode code */
		0x02,		/* Yaesu CAT mode code */
		500,		/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"CW",
	},
	/* SUBMODE_CWR */
	{
		QMODEF_HARDLSB,
		MODE_CW, 	/* индекс семейства режимов */
		0x07,		/* Kenwood CAT mode code */
		0x03,		/* Yaesu CAT mode code */
		500,		/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"CWR",
	},
	/* SUBMODE_CWZ */
	{
		QMODEF_SMARTLSB,
		MODE_CWZ, 	/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code - на этот режим через CAT не переключиться */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
	  	"CWZ",
	},
	/* SUBMODE_AM */
	{
		QMODEF_SMARTLSB,
		MODE_AM, 	/* индекс семейства режимов */
		0x05,		/* Kenwood CAT mode code */
		0x04,		/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"AM",
	},
	#if WITHSAM
	/* SUBMODE_SAM */
	{
		QMODEF_SMARTLSB,
		MODE_SAM, 	/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"SAM",
	},
	#endif /* WITHSAM */
	/* SUBMODE_DRM */
	{
		QMODEF_SMARTLSB,
		MODE_DRM, 	/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code - на этот режим через CAT не переключиться */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"DRM",
	},
	/* SUBMODE_DGL */
	{
		QMODEF_HARDLSB,
		MODE_DIGI, 	/* индекс семейства режимов */
		0x09,		/* Kenwood CAT mode code */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"DGL",
	},
	/* SUBMODE_DGU */
	{
		QMODEF_SMARTLSB,
		MODE_DIGI, 	/* индекс семейства режимов */
		0x06,		/* Kenwood CAT mode code */
		0x0A,		/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"DGU",
	},
#if WITHMODESETFULLNFM || WITHMODESETMIXONLY3NFM || WITHMODESETFULLNFMWFM	// чтобы через CAT не включился этот режтим - если нет - в комментарии.
	/* SUBMODE_NFM */
	{
		QMODEF_SMARTLSB,
		MODE_NFM, 	/* индекс семейства режимов */
		0x04,		/* Kenwood CAT mode code */
		0x08,		/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"NFM",
	},
#endif /* WITHMODESETFULLNFM || WITHMODESETMIXONLY3NFM || WITHMODESETFULLNFMWFM  */
#if WITHWFM || WITHMODESETFULLNFMWFM
	/* SUBMODE_WFM */
	{
		QMODEF_SMARTLSB,
		MODE_WFM, 	/* индекс семейства режимов */
		0x08,		/* Kenwood CAT mode code - придуман мною. В описаниях такого нет. */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"WFM",
	},
#endif /* WITHWFM || WITHMODESETFULLNFMWFM */
#if WITHMODEM
	/* SUBMODE_PSK */
	{
		0,
		MODE_MODEM, /* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code */
		UINT8_MAX,	/* Yaesu CAT mode code */
		500,		/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"PSK",
	},
#endif /* WITHMODEM */
	/* SUBMODE_ISB */
	{
		0,
		MODE_ISB, 	/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code - на этот режим через CAT не переключиться */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
	  	"ISB",
	},
#if WITHFREEDV
	/* SUBMODE_FDV */
	{
		0,
		MODE_FREEDV,/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"FDV",
	},
#endif /* WITHFREEDV */
#if WITHRTTY
	/* SUBMODE_RTTY */
	{
		0,
		MODE_RTTY,/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"TTY",
	},
	/* SUBMODE_JTTY */
	{
		0,
		MODE_JTTY,/* индекс семейства режимов */
		UINT8_MAX,	/* Kenwood CAT mode code */
		UINT8_MAX,	/* Yaesu CAT mode code */
		0,			/* полоса фильтра режима, возвращаемая через Kenwood CAT */
		"JTY",
	},
#endif /* WITHRTTY */
#endif /* WITHMODESETSMART */
};

/* функция работает с кэшем параметров режима работы */
static const struct modetempl *
getmodetempl(uint_fast8_t submode)
{
	return & mdt [submodes [submode].mode];
}


enum
{
	ENCRES_24,
	ENCRES_32,
	ENCRES_64,
	ENCRES_96,
	ENCRES_100,
	ENCRES_128,
	ENCRES_144,
	ENCRES_256,
	ENCRES_300,
	ENCRES_360,
	ENCRES_400,
	ENCRES_600,
	//
	ENCRES_count
};

#define ENCRESSCALE 4

static const uint_fast8_t encresols [ENCRES_count] =
{
	24 / ENCRESSCALE,	// 0
	32 / ENCRESSCALE,	// 1
	64 / ENCRESSCALE,	// 2
	96 / ENCRESSCALE,	// 3
	100 / ENCRESSCALE,	// 4
	128 / ENCRESSCALE,	// 5
	144 / ENCRESSCALE,	// 6
	256 / ENCRESSCALE,	// 7
	300 / ENCRESSCALE,	// 8
	360 / ENCRESSCALE,	// 9
	400 / ENCRESSCALE,	// 10
	600 / ENCRESSCALE,	// 11
};

static size_t getvaltextencres(char * buff, size_t count, int_fast32_t value)
{
	ASSERT(value >= 0 && value < (int) ARRAY_SIZE(encresols));
	return local_snprintf_P(buff, count, "%u", encresols [value] * ENCRESSCALE);
}

#if WITHTOUCHGUI
	#define BANDPAD	0
#else
	#define BANDPAD 15000	/* 15 kHz - запас по сторонам от любительского диапазона */
#endif

#if (FIXSCALE_48M0_X1_DIV256 || (defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI570))) && WITHMODESETSMART
	#define BANDFUSBFREQ	13800000	/* Выше этой частоты по умолчанию используется USB */
#else
	#define BANDFUSBFREQ	9000000	/* Выше этой частоты по умолчанию используется USB */
#endif
/* BANDMIDDLE - граница, по которой происходит разделение двух обзорных диапазонов */
#if defined (BANDMIDDLE)

#elif TUNE_TOP >= 54000000

	#define BANDMIDDLE  32000000 //(29700000 + BANDPAD)
	#define UPPER_DEF	40000000

#elif TUNE_TOP >= 30000000L

	#define BANDMIDDLE	20000000
	#define UPPER_DEF	24000000

#elif TUNE_TOP >= 16000000L

	// Р-143 "Багульник"
	#define BANDMIDDLE	15000000
	#define UPPER_DEF	17000000

#else
	// Р-143 "Багульник"
	#define BANDMIDDLE	12000000
	#define UPPER_DEF	13000000

#endif

#define TUNE_6MBAND	((TUNE_TOP) >= (54000000 + BANDPAD))		// наличие в аппарате диапазона 6 метров
#define TUNE_4MBAND	((TUNE_TOP) >= (70500000 + BANDPAD))		// наличие в аппарате диапазона 4 метра
#define TUNE_2MBAND	((TUNE_TOP) >= (146000000 + BANDPAD))		// наличие в аппарате диапазона 2 метра
#define TUNE_07MBAND	((TUNE_TOP) >= (440000000 + BANDPAD))		// наличие в аппарате диапазона 70 сантиметров

enum
{
	BANDSETF_HAM = 0x00,
	BANDSETF_2M = 0x10,
	BANDSETF_6M = 0x20,
	BANDSETF_4M = 0x30,
	BANDSETF_07M = 0x40,
	BANDSETF_CB = 0x50,
	BANDSETF_ALL = 0x60,	/* диапазон присутствует во всех наборах диапазонов */
	BANDSETF_BCAST = 0x70,	/* вещательный диапазон */
	BANDSETF_HAMWARC = 0x80,
	//
	BANDSET_MASK = 0xf0,
	BANDSET_SUBMODE = 0x0f
};

#if (FLASHEND > 0x7FFF)
#else
#endif

/* частоты хранятся с точностью до герца в 32-х битных переменных */
struct bandrange {
	uint32_t bottom, top;
	uint32_t init;
	uint8_t defsubmode_bandset;
	const char * label;
};

#define BMF(a) (a)		/* получение инициализационного элемента */
#define PEEK_BMF(v) (v)	/* выборка значения для использования */

#if WITHMODESETSMART
	#define BANDMAPSUBMODE_LSB	SUBMODE_SSBSMART
	#define BANDMAPSUBMODE_USB	SUBMODE_SSBSMART
	#define BANDMAPSUBMODE_CW	SUBMODE_CWSMART
	#define BANDMAPSUBMODE_CWR	SUBMODE_CWSMART
	#define BANDMAPSUBMODE_AM	SUBMODE_SSBSMART
	#define BANDMAPSUBMODE_NFM	SUBMODE_NFM
#else /* WITHMODESETSMART */
	#define BANDMAPSUBMODE_LSB	SUBMODE_LSB
	#define BANDMAPSUBMODE_USB	SUBMODE_USB
	#define BANDMAPSUBMODE_CW	SUBMODE_CW
	#define BANDMAPSUBMODE_CWR	SUBMODE_CWR
	#define BANDMAPSUBMODE_AM	SUBMODE_AM
	#define BANDMAPSUBMODE_WFM	SUBMODE_WFM
	#define BANDMAPSUBMODE_NFM	SUBMODE_NFM
#endif /* WITHMODESETSMART */

/*
	60-meter band (all modes - USB):
	5330.5, 5346.5, 5366.5, 5371.5 and 5403.5 kHz

	UK: ~5298..~5408

*/

static struct bandrange  const bandsmap [] =
{
#if FQMODEL_FMRADIO	// 87..108.5 MHz
	{ BMF(89000000), 			BMF(89500000), 			BMF(79000000), 	BANDMAPSUBMODE_WFM | BANDSETF_ALL, "", },				/*  */
	{ BMF(90000000), 			BMF(90500000), 			BMF(90000000), 	BANDMAPSUBMODE_WFM | BANDSETF_ALL, "", },				/*  */
	{ BMF(102000000), 			BMF(102500000), 			BMF(102000000), 	BANDMAPSUBMODE_WFM | BANDSETF_ALL, "", },				/*  */
	/* Далее никаких диапазонов добавлять нельзя - это служебные элементы и их порядок зависит от других частей пронграммы (band_up и band_down). */
	{ BMF(TUNE_BOTTOM), 		BMF(90000000), 			BMF(TUNE_BOTTOM),	BANDMAPSUBMODE_USB | BANDSETF_ALL, "", },				/* обзорный диапазон - HBANDS_COUNT should equal to this index */
	{ BMF(90000000), 			BMF(TUNE_TOP), 				BMF(101400000), 	BANDMAPSUBMODE_USB | BANDSETF_ALL, },					/* обзорный диапазон */
	/* VFOS */
	{ BMF(TUNE_BOTTOM), 		BMF(TUNE_TOP), 				BMF(101400000), 	BANDMAPSUBMODE_USB | BANDSETF_ALL, "", },				/* VFO A - VFOS_BASE should equal to this index */
	{ BMF(TUNE_BOTTOM), 		BMF(TUNE_TOP), 				BMF(101400000), 	BANDMAPSUBMODE_USB | BANDSETF_ALL, "", },				/* VFO B */
#else /* FQMODEL_FMRADIO */
//	{ BMF(135000 - 0), 			BMF(138000 + 0), 			BMF(136000), 		SUBMODE_USB, 						BANDGROUP_COUNT, "", },				/* 135),7-137),8 кГц */
	#if TUNE_BOTTOM <= (153000 - BANDPAD)
	{ BMF(153000 - BANDPAD), 	BMF(279000 + BANDPAD), 	BMF(225000), 		BANDMAPSUBMODE_AM | BANDSETF_ALL, "LW", },				/*  */
	{ BMF(530000 - BANDPAD), 	BMF(1611000 + BANDPAD), 	BMF(1440000), 		BANDMAPSUBMODE_AM | BANDSETF_ALL, "MW", },				/*  */
	#endif
	{ BMF(1810000 - BANDPAD), 	BMF(2000000 + BANDPAD), 	BMF(1810000), 		BANDMAPSUBMODE_LSB | BANDSETF_HAM, "1.8M"},			/* Ukrainian band from freq 1715 kHz */
#if WITHBANDR1BBU
	{ BMF(2793000 - BANDPAD), 	BMF(2793000 + BANDPAD), 	BMF(2793000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
#if WITHBANDR1BBU
	{ BMF(3195000 - BANDPAD), 	BMF(3195000 + BANDPAD), 	BMF(3195000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
#if WITHBANDR1BBU
	{ BMF(3394000 - BANDPAD), 	BMF(3394000 + BANDPAD), 	BMF(3394000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
	{ BMF(3500000 - BANDPAD), 	BMF(3800000 + BANDPAD), 	BMF(3500000),		BANDMAPSUBMODE_LSB | BANDSETF_HAM, "3.5M", },			/*  */
	{ BMF(3900000), 			BMF(4000000), 				BMF(3900000), 		BANDMAPSUBMODE_AM | BANDSETF_BCAST, "75m", },			/*  */
#if WITHBANDR1BBU
	{ BMF(4105000 - BANDPAD), 	BMF(4105000 + BANDPAD), 	BMF(4105000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM,  "4.4M"},
#endif /* WITHBANDR1BBU */
	//{ BMF(4750000), 			BMF(5060000), 				BMF(4750000), 		BANDMAPSUBMODE_AM | BANDSETF_BCAST, "", },				/*  */
#if WITHBANDR1BBU
	{ BMF(4865000 - BANDPAD), 	BMF(4865000 + BANDPAD), 	BMF(4865000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
#if WITHBANDR1BBU
	{ BMF(5090000 - BANDPAD), 	BMF(5090000 + BANDPAD), 	BMF(5090000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
	/*
		Частотный план диапазона 5 MHz ( 60m )
		Диапазон: 5351.5-5.366.5 khz
		1. 5.351.5- CW -полоса 200 hz .
		2. 5.354.0, 5.357.0, 5.360.0, 5.363.0 - ALL MODE полоса 2700 hz.
		3. 5366.0 - weak signal полоса 20 hz.
		На самом деле "цифра" около 5,357,0, CW 5.351.5 и выше SSB около 5.360.0
	*/
	{ BMF(5351500 - BANDPAD), 	BMF(5366500 + BANDPAD), 	BMF(5351500), 		BANDMAPSUBMODE_CW | BANDSETF_HAMWARC, 	"", },		/* 60-meters band */
#if WITHBANDR1BBU
	{ BMF(5415000 - BANDPAD), 	BMF(5415000 + BANDPAD), 	BMF(5415000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
	//{ BMF(5730000), 			BMF(6295000), 				BMF(5730000), 		BANDMAPSUBMODE_AM | BANDSETF_BCAST,  "49m", },		/*  */
#if WITHBANDR1BBU
	{ BMF(5855000 - BANDPAD), 	BMF(5855000 + BANDPAD), 	BMF(5855000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
#if WITHBANDR1BBU
	{ BMF(6855000 - BANDPAD), 	BMF(6855000 + BANDPAD), 	BMF(6855000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
	//{ BMF(6890000), 			BMF(6990000), 				BMF(6890000), 		BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"", },			/*  */
	{ BMF(7000000 - BANDPAD), 	BMF(7200000 + BANDPAD), 	BMF(7000000), 		BANDMAPSUBMODE_LSB | BANDSETF_HAM, 		"7M", },		/* top freq - 7300 in region-2 */
	{ BMF(7200000), 			BMF(7600000), 				BMF(7200000), 		BANDMAPSUBMODE_AM | BANDSETF_BCAST,		"41m", },		/*  */
#if WITHBANDR1BBU
	{ BMF(7745000 - BANDPAD), 	BMF(7745000 + BANDPAD), 	BMF(7745000), 		BANDMAPSUBMODE_USB | BANDSETF_HAM, "4.4M"},
#endif /* WITHBANDR1BBU */
	{ BMF(9250000), 			BMF(9900000), 				BMF(9250000), 		BANDMAPSUBMODE_AM | BANDSETF_BCAST, 	"31m", },		/*  */
	{ BMF(10100000 - BANDPAD), 	BMF(10150000 + BANDPAD), 	BMF(10100000), 	BANDMAPSUBMODE_CW | BANDSETF_HAMWARC, 	"10.1M", },			/*  */
#if (TUNE_TOP) >= (19020000)
	{ BMF(11500000), 			BMF(12160000), 				BMF(11500000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"25m", },		/*  */
	{ BMF(13570000), 			BMF(13870000), 				BMF(13570000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"22m", },		/*  */

	{ BMF(14000000 - BANDPAD),	BMF(14350000 + BANDPAD),	BMF(14000000), 	BANDMAPSUBMODE_USB | BANDSETF_HAM, 		"14M", },	/*  */

	{ BMF(15030000), 			BMF(15800000), 				BMF(15030000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"19m", },		/*  */
	{ BMF(17480000), 			BMF(17900000), 				BMF(17480000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"16m", },		/*  */
	{ BMF(18068000 - BANDPAD), 	BMF(18168000 + BANDPAD), 	BMF(18068000), 	BANDMAPSUBMODE_USB | BANDSETF_HAMWARC, 	"18M", },			/*  */
	{ BMF(18900000), 			BMF(19020000), 				BMF(18900000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"15m", },		/*  */
#endif
#if (TUNE_TOP) >= (21450000 + BANDPAD)
	{ BMF(21000000 - BANDPAD), 	BMF(21450000 + BANDPAD), 	BMF(21000000), 	BANDMAPSUBMODE_USB | BANDSETF_HAM, 		"21M", },		/*  */
#endif
#if (TUNE_TOP) >= (21850000)
	{ BMF(21450000), 			BMF(21850000), 				BMF(21450000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"13m", },		/*  */
#endif /* (TUNE_TOP) >= (21850000) */

#if (TUNE_TOP) >= (29700000 + BANDPAD)
	{ BMF(24890000 - BANDPAD), 	BMF(24990000 + BANDPAD), 	BMF(24890000), 	BANDMAPSUBMODE_USB | BANDSETF_HAMWARC, 	"24M", },			/*  */
	{ BMF(25670000), 			BMF(26100000), 				BMF(25670000), 	BANDMAPSUBMODE_AM | BANDSETF_BCAST,  	"11m", },		/*  */
	{ BMF(26965000 - BANDPAD), 	BMF(27405000 + BANDPAD), 	BMF(27120000), 	BANDMAPSUBMODE_USB | BANDSETF_CB, 		"CB", },		/* Citizens Band 26.9650 MHz to 27.4050 MHz (40 channels) */

	{ BMF(28000000 - BANDPAD), 	BMF(29700000 + BANDPAD), 	BMF(28000000), 	BANDMAPSUBMODE_USB | BANDSETF_HAM, 		"28M", },	/* CW */
#endif

#if WITHBANDR1BBU
	{ BMF(41000000 - BANDPAD), 	BMF(49000000 + BANDPAD), 	BMF(44900000), 	BANDMAPSUBMODE_NFM | BANDSETF_HAM, "LowBand"},
#endif /* WITHBANDR1BBU */
#if TUNE_6MBAND
	{ BMF(50000000 - BANDPAD), 	BMF(54000000 + BANDPAD), 	BMF(50100000), 	BANDMAPSUBMODE_USB | BANDSETF_6M, 		"50M SSB", },			/* 6 meters HAM band */
#endif /* TUNE_6MBAND */

#if TUNE_4MBAND
	{ BMF(70000000 - BANDPAD),	BMF(70500000 + BANDPAD), 			BMF(70000000), 	BANDMAPSUBMODE_USB | BANDSETF_4M, "70M CW", },			/* CW */
#endif /* TUNE_4MBAND */

#if TUNE_2MBAND
	/* next three sections - one band - "2 meter". */
	{ BMF(144000000 - BANDPAD),BMF(146000000 + BANDPAD), 			BMF(144050000), 	BANDMAPSUBMODE_USB | BANDSETF_2M, 		"144M CW", },		/* CW */
#endif /* TUNE_2MBAND */

#if TUNE_07MBAND
	/* next three sections - one band - "0.7 meter". */
	{ BMF(430000000 - BANDPAD),	BMF(440000000 + BANDPAD), 			BMF(430050000), 	BANDMAPSUBMODE_USB | BANDSETF_07M, 		"", },		/* CW */
#endif /* TUNE_2MBAND */
	/* далее никаких диапазонов добавлять нельзя - это служебные элементы и их порядок зависит от других частей пронграммы (band_up и band_down). */
	{ BMF(TUNE_BOTTOM), 		BMF(BANDMIDDLE), 			BMF(9995000), 		BANDMAPSUBMODE_USB | BANDSETF_ALL, 		"", },			/* обзорный диапазон - HBANDS_COUNT should equal to this index */
	{ BMF(BANDMIDDLE), 			BMF(TUNE_TOP), 				BMF(UPPER_DEF), 	BANDMAPSUBMODE_USB | BANDSETF_ALL, 		"", },			/* обзорный диапазон */
	/* VFOS */
	{ BMF(TUNE_BOTTOM), 		BMF(TUNE_TOP), 				BMF(DEFAULTDIALFREQ), BANDMAPSUBMODE_USB | BANDSETF_ALL, 	"", },			/* VFO A - VFOS_BASE should equal to this index */
	{ BMF(TUNE_BOTTOM), 		BMF(TUNE_TOP), 				BMF(DEFAULTDIALFREQ), BANDMAPSUBMODE_USB | BANDSETF_ALL, 	"", },			/* VFO B */
#endif /* FQMODEL_FMRADIO */
};

#define VFOS_COUNT 2	/* два VFO - A и B = BANKINDEX_COUNT */
#define XBANDS_COUNT 2	/* два обзорных диапазона */
#define HBANDS_COUNT ((sizeof bandsmap / sizeof bandsmap [0]) - XBANDS_COUNT - VFOS_COUNT)
#define VFOS_BASE ((sizeof bandsmap / sizeof bandsmap [0]) - VFOS_COUNT)
#define XBANDS_BASE0	(HBANDS_COUNT + 0)	/* первая из двух ячеек с обзорными диапазонами */
#define XBANDS_BASE1	(HBANDS_COUNT + 1)	/* вторая из двух ячеек с обзорными диапазонами */
#define MBANDS_BASE (HBANDS_COUNT + XBANDS_COUNT + VFOS_COUNT)	/* первая ячейка с фиксированными настройками */

enum { BANKINDEX_COUNT = VFOS_COUNT };

static void bandsmap_verify(void)
{
	unsigned i;

	for (i = 0; i < HBANDS_COUNT; ++ i)
	{
		const struct bandrange * const br = & bandsmap [i];
		ASSERT(br->bottom < br->top);
		ASSERT(br->bottom <= br->init);
		ASSERT(br->init < br->top);

		if (i < (HBANDS_COUNT - 1))
		{
			const struct bandrange * const bn = & bandsmap [i + 1];
			if (br->top <= bn->bottom)
			{

			}
			else
			{
				PRINTF("Overlapped %u: %u-%u (%u) and %u-%u (%u)\n", i, (unsigned) br->bottom, (unsigned) br->top, (unsigned) br->init, (unsigned) bn->bottom, (unsigned) bn->top, (unsigned) bn->init);
			}
		}
	}
}

#if WITHSWLMODE

	#if ! defined (NVRAM_TYPE) || ! defined (NVRAM_END)
		#error NVRAM_TYPE or NVRAM_END not defined here
	#endif

	#if NVRAM_END <= 511
		#define MBANDS_COUNT	21	/* количество ячеек фиксированных частот */
		typedef uint_fast8_t vindex_t;
	#elif NVRAM_END <= 4095
		#define MBANDS_COUNT	100 //150	/* количество ячеек фиксированных частот */
		typedef uint_fast8_t vindex_t;
	#else
		#define MBANDS_COUNT	1000 // (254 - MBANDS_BASE)	/* количество ячеек фиксированных частот */
		typedef uint_fast16_t vindex_t;
	#endif

#elif WITHTOUCHGUI

	#define MBANDS_COUNT	memory_cells_count	/* количество ячеек фиксированных частот */
		typedef unsigned vindex_t;

#else

	#define MBANDS_COUNT	1	/* количество ячеек фиксированных частот */
	typedef uint_fast8_t vindex_t;

#endif	/* WITHSWLMODE */

static vindex_t getfreqband(const uint_fast32_t freq, uint_fast8_t bandset_no_check);

/* получение индекса хранения VFO в памяти в зависимости от текущего режима расстройки
   - в режиме приема
*/
static vindex_t
getvfoindex(uint_fast8_t bi)
{
	ASSERT(bi < 2);
	return VFOS_BASE + bi;
}

/* получение человекопонятного названия диапазона */
const char *
get_band_label3(unsigned b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	ASSERT(b < ARRAY_SIZE(bandsmap));
	return bandsmap [b].label;
}

/* интерфейсная функция доступа к параметра диапазона */
static uint_fast32_t
get_band_bottom(vindex_t b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	ASSERT(b < ARRAY_SIZE(bandsmap));
	return PEEK_BMF(bandsmap [b].bottom);
}

/* интерфейсная функция доступа к параметра диапазона */
static uint_fast32_t
get_band_top(vindex_t b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	ASSERT(b < ARRAY_SIZE(bandsmap));
	return PEEK_BMF(bandsmap [b].top);
}

/* интерфейсная функция доступа к параметра диапазона */
static uint_fast32_t
get_band_init(vindex_t b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	ASSERT(b < ARRAY_SIZE(bandsmap));
	return PEEK_BMF(bandsmap [b].init);
}
/* интерфейсная функция доступа к параметра диапазона */
static uint_fast8_t

get_band_defsubmode(vindex_t b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	ASSERT(b < ARRAY_SIZE(bandsmap));
	return bandsmap [b].defsubmode_bandset & BANDSET_SUBMODE;
}

/* интерфейсная функция доступа к параметра диапазона */
static uint_fast8_t
get_band_bandset(vindex_t b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	ASSERT(b < ARRAY_SIZE(bandsmap));
	return bandsmap [b].defsubmode_bandset & BANDSET_MASK;
}

static const char * get_band_label(vindex_t b)	/* b: диапазон в таблице bandsmap */
{
	ASSERT(b != ((vindex_t) - 1));
	return bandsmap [b].label;
}

static uint16_t gzero;

static ptrdiff_t valueoffs0(unsigned sel)
{
	(void) sel;
	return 0;
}

static unsigned getselector0(unsigned * count, unsigned bi)
{
	(void) bi;
	ASSERT(bi < 2);
	* count = 1;
	return 0;
}

static nvramaddress_t nvramoffs0(nvramaddress_t base, unsigned sel, unsigned bi)
{
	ASSERT(bi < 2);
	(void) sel;
	(void) bi;
	return base;
}

static int_fast32_t getzerobase(void)
{
	return 0;
}

#if ! WITHISBOOTLOADER

/* "карта" режимов,
 * Переход по строкам идет по короткому нажатию кнопки "режим",
 * переход в пределах сроки идет по длинному нажатию кнопки "режим".
 */
#if WITHBBOX && defined (WITHBBOXSUBMODE)
	static const uint_fast8_t modes [] [2] =
	{
		{ 1, WITHBBOXSUBMODE, },
	};

#elif WITHMODESETSMART
	static const uint_fast8_t modes [] [2] =
	{
		{ 1, SUBMODE_SSBSMART, },
		{ 1, SUBMODE_CWSMART, },
		{ 1, SUBMODE_DIGISMART, },
	};

#elif WITHMODESETMIXONLY	// Use only product detector
	static const uint_fast8_t modes [] [3] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
	};

#elif WITHMODESETMIXONLY3
	static const uint_fast8_t modes [] [4] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
		{ 3, SUBMODE_DGU, SUBMODE_DGL, SUBMODE_CWZ, },
	};

#elif WITHMODESAMONLY
	static const uint_fast8_t modes [] [2] =
	{
		{ 1, SUBMODE_AM, },
	};

#elif WITHMODESETMIXONLY3AM
	static const uint_fast8_t modes [] [4] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
		{ 2, SUBMODE_AM, SUBMODE_CWZ, },
		{ 2, SUBMODE_DGU, SUBMODE_DGL, },
	};

#elif WITHMODESETMIXONLY3NFM // SW2014FM modes set
	static const uint_fast8_t modes [] [3] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
		{ 2, SUBMODE_NFM, SUBMODE_CWZ, },
		{ 2, SUBMODE_DGU, SUBMODE_DGL, },
	};

#elif WITHMODESETMIXONLY2
	static const uint_fast8_t modes [] [4] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 3, SUBMODE_CWR, SUBMODE_CW, SUBMODE_CWZ },
	};

#elif (WITHMODESETFULLNFM && WITHWFM)
	static const uint_fast8_t modes [] [5] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
		{ 3, SUBMODE_AM, SUBMODE_CWZ, SUBMODE_DRM, },
		{ 4, SUBMODE_NFM, SUBMODE_WFM, SUBMODE_DGU, SUBMODE_DGL, },
	};

#elif WITHMODESETFULLNFM
	#if WITHMODEM
		static const uint_fast8_t modes [] [6] =
		{
			{ 1, SUBMODE_BPSK, },
		};

	#elif WITHSAM
	static const uint_fast8_t modes [] [6] =
		{
			{ 2, SUBMODE_LSB, SUBMODE_USB, },
			{ 2, SUBMODE_CWR, SUBMODE_CW, },
			{ 5, SUBMODE_AM, SUBMODE_SAM, SUBMODE_CWZ, SUBMODE_DRM, SUBMODE_ISB, },
		#if WITHRTTY
			{ 5, SUBMODE_NFM, SUBMODE_DGU, SUBMODE_DGL, SUBMODE_RTTY, SUBMODE_JTTY, },
		#else /* WITHRTTY */
			{ 3, SUBMODE_NFM, SUBMODE_DGU, SUBMODE_DGL, },
		#endif /* WITHRTTY */
		};

	#else /* WITHMODEM */
	static const uint_fast8_t modes [] [6] =
		{
			{ 2, SUBMODE_LSB, SUBMODE_USB, },
			{ 2, SUBMODE_CWR, SUBMODE_CW, },
			{ 3, SUBMODE_AM, SUBMODE_CWZ, SUBMODE_DRM, },
			{ 3, SUBMODE_NFM, SUBMODE_DGU, SUBMODE_DGL, },
		};

	#endif /* WITHMODEM */

#elif WITHMODESETFULLNFMWFM
	static const uint_fast8_t modes [] [6] =
		{
			{ 2, SUBMODE_LSB, SUBMODE_USB, },
			{ 2, SUBMODE_CWR, SUBMODE_CW, },
			{ 4, SUBMODE_AM, SUBMODE_SAM, SUBMODE_CWZ, SUBMODE_DRM, },
			{ 4, SUBMODE_NFM, SUBMODE_WFM, SUBMODE_DGU, SUBMODE_DGL, },
		};

#elif WITHMODESETFULL
	static const uint_fast8_t modes [] [6] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
		{ 3, SUBMODE_AM, SUBMODE_CWZ, SUBMODE_DRM, },
		{ 2, SUBMODE_DGU, SUBMODE_DGL, },
	};

#else
	#warning WITHMODESETxxx not defined
	static const uint_fast8_t modes [] [6] =
	{
		{ 2, SUBMODE_LSB, SUBMODE_USB, },
		{ 2, SUBMODE_CWR, SUBMODE_CW, },
		{ 3, SUBMODE_AM, SUBMODE_CWZ, SUBMODE_DRM, },
		{ 2, SUBMODE_DGU, SUBMODE_DGL, },
	};

#endif /*  */

enum { MODEROW_COUNT = (sizeof modes / sizeof modes [0]) };


static uint_fast8_t
getdefaultbandsubmode(
	uint_fast32_t freq	/* частота (изображение на дисплее) */
	);

/* поиск координаты режима в карте режимов.
   код возврвта функции - колонка
   Если не найден - возврат 0 и строки 0.
   TODO: при попытке поиска режима FM, если его нет в списке, ставится LSB (0-й режим в 0-й строке. Не очень красиво.
*/
static uint_fast8_t
locatesubmode(
	const uint_fast8_t submode,		/* код режима */
	uint_fast8_t * const xrow		/* найденные координаты */
	)
{
	uint_fast8_t row;

	for (row = 0; row < MODEROW_COUNT; ++ row)
	{
		const uint_fast8_t n = modes [row] [0];
		uint_fast8_t col;

		for (col = 0; col < n && col < (sizeof modes [row] / sizeof modes [row] [0] - 1); ++ col)
		{
			if (modes [row] [col + 1] == submode)
			{
				* xrow = row;
				return col;
			}
		}
	}
	* xrow = 0;
	return 0;
}

static uint_fast32_t gdialfreqs [BANKINDEX_COUNT] = { DEFAULTDIALFREQ, DEFAULTDIALFREQ };		/* отображаемая на дисплее частота работы */
static uint_fast8_t glocks [BANKINDEX_COUNT];

static uint_fast8_t gmoderows [BANKINDEX_COUNT];		/* индексом используется результат функции getbankindex_xxx(tx) */
										/* номер режима работы в маске (номер тройки бит) */
static uint_fast8_t gmodecolmaps [BANKINDEX_COUNT] [MODEROW_COUNT];	/* индексом 1-й размерности используется результат функции getbankindex_xxx(tx) */



/** \brief Calculate log2 rounded up
*  - log(0)  => 0
*  - log(1)  => 0
*  - log(2)  => 1
*  - log(3)  => 2
*  - log(4)  => 2
*  - log(5)  => 3
*        :      :
*  - log(16) => 4
*  - log(32) => 5
*        :      :
* \param [in] n input value parameter
* \return log2(n)
*/
static uint8_t bitops__log2_up(uint32_t n)
{
  if (n < 2U) {
    return 0U;
  }
  uint8_t log = 0U;
  uint32_t t = n;
  while(t > 1U)
  {
    log++;
    t >>= 1U;
  }
  if (n & 1U) { log++; }
  return log;
}
static unsigned needbits(unsigned maxvalue)
{
	const unsigned bits = bitops__log2_up(maxvalue + 1);
	if (maxvalue == (1U << bits) - 1)
		return bits + 1;	// максимальное значение занимает все биты - с запасом - для обработки начальной установки
	return bits;	// Не надо расширять поле
}

#if 0
/* структура - расположение байтов в конфигурационном ОЗУ.
   bitfields нельзя использовать, так как всё это - только обозначения смещений
	 переменных в конфигурационном ОЗУ.
	Информация, сохраняемая для каждого диапазона */

typedef struct modeinfo_tag
{
	uint32_t freq;		/* рабочая частота */
	uint8_t moderow;					/* номер режима работы в маске (номер тройки бит) */
	uint8_t modecols [MODEROW_COUNT];	/* массив режимов работы - каждый байт указывают номер позиции в каждой строке) */
	uint8_t lock;						/* блокировка валкодера */
} __PACKED modeinfo_t;// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

// Save lock, morerow, modecol
static void savemodeinfo(nvramaddress_t place, uint_fast8_t bi)
{
	save_i8(place + OFFSETOF(modeinfo_t, lock), glocks [bi]);

	save_i8(place + OFFSETOF(modeinfo_t, moderow), gmoderows [bi]);
	uint_fast8_t i;
	for (i = 0; i < MODEROW_COUNT; ++ i)
		save_i8(place + OFFSETOF(modeinfo_t, modecols [i]), gmodecolmaps [bi] [i]);
}

// Load lock, morerow, modecol
// загрузить конфигурацию одной строки, на которую переходим
static void loadmodeinfo0(nvramaddress_t place, uint_fast8_t bi, uint_fast8_t defrow, uint_fast8_t defcol)
{
	// прописываем режим работы по умолчанию для данного диапазона
	gmoderows [bi] = loadvfy8up(place +  OFFSETOF(modeinfo_t, moderow), 0, MODEROW_COUNT - 1, defrow);
	const uint_fast8_t row = gmoderows [bi];
	const uint_fast8_t maxvalue = modes [row] [0] - 1;

	gmodecolmaps [bi] [row] = loadvfy8up(
			place + OFFSETOF(modeinfo_t, modecols [row]),
			0, maxvalue,
			defcol);

	glocks [bi] = loadvfy8up(place + OFFSETOF(modeinfo_t, lock), 0, 1, 0);	/* вытаскиваем признак блокировки валкодера */
}

// загрузить остальные строки
static void loadmodeinfo2(nvramaddress_t place, uint_fast8_t bi)
{
	// прописываем режим работы по умолчанию для данного диапазона
	uint_fast8_t row;
	for (row = 0; row < MODEROW_COUNT; ++ row)
	{
		const uint_fast8_t maxvalue = modes [row] [0] - 1;
		const uint_fast8_t defvalue = gmodecolmaps [bi] [row];

		gmodecolmaps [bi] [row] = loadvfy8up(
				place + OFFSETOF(modeinfo_t, modecols [row]),
				0, maxvalue,
				defvalue);	// 0 по умолчанию для всех не предустановленных
	}
}


#else

/* структура - расположение байтов в конфигурационном ОЗУ.
   bitfields нельзя использовать, так как всё это - только обозначения смещений
	 переменных в конфигурационном ОЗУ.
	Информация, сохраняемая для каждого диапазона */
enum { MODEINFO_BUNDLESIZE = 2 };
typedef struct modeinfo_tag
{
	uint32_t freq;		/* рабочая частота */
	uint8_t bundle [MODEINFO_BUNDLESIZE];	/* массив режимов работы - каждый байт указывают номер позиции в каждой строке) */
} __PACKED modeinfo_t;// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM


static unsigned getbit(const uint8_t * b, unsigned pos)
{
	const unsigned mask = 1U << pos % 8;
	const unsigned offset = pos / 8;
	return !! (b [offset] & mask);
}

static void putbit(uint8_t * b, unsigned pos, unsigned value)
{
	const unsigned mask = 1U << pos % 8;
	const unsigned offset = pos / 8;
	b [offset] = (b [offset] & ~ mask) | mask * !! value;
}

static void putbits(uint8_t * b, unsigned offset, unsigned width, unsigned value)
{
	while (width --)
	{
		putbit(b, offset ++, (value >> width) & 0x01);
	}
}

static unsigned getbits(const uint8_t * b, unsigned offset, unsigned width, unsigned minv, unsigned maxv, unsigned defv)
{
	unsigned v = 0;
	while (width --)
	{
		v = v * 2 + getbit(b, offset ++);
	}
	if (v < minv || v > maxv)
		v = defv;
	return v;
}

// Load lock, morerow, modecol
// загрузить конфигурацию одной строки, на которую переходим
static void loadmodeinfo0(nvramaddress_t place, uint_fast8_t bi, uint_fast8_t defrow, uint_fast8_t defcol)
{
	uint8_t b [MODEINFO_BUNDLESIZE];
	unsigned offset = 0;
	nvram_read(place + OFFSETOF(modeinfo_t, bundle), b, ARRAY_SIZE(b));

	{
		// lock
		const unsigned width = needbits(1);
		glocks [bi] = getbits(b, offset, width, 0, 1, 0);
		offset += width;
	}
	{
		// moderow
		const unsigned width = needbits(MODEROW_COUNT - 1);
		gmoderows [bi] = getbits(b, offset, width, 0, MODEROW_COUNT - 1, defrow);
		offset += width;
	}
	{
		// modecols
		const unsigned dim1 = ARRAY_SIZE(modes);
		//const unsigned dim2 = ARRAY_SIZE(modes [0]);
		unsigned row;
		for (row = 0; row < dim1; ++ row)
		{
			const uint_fast8_t maxvalue = modes [row] [0] - 1;
			const unsigned width = needbits(maxvalue);

			if (defrow == row)
			{
				gmodecolmaps [bi] [row] = getbits(b, offset, width,
						0, maxvalue,
						defcol);	// 0 по умолчанию для всех не предустановленных
			}
			offset += width;
		}
	}
	ASSERT(ARRAY_SIZE(b) >= ((offset + 7) / 8));
}

// загрузить остальные строки
static void loadmodeinfo2(nvramaddress_t place, uint_fast8_t bi)
{

	uint8_t b [MODEINFO_BUNDLESIZE];
	unsigned offset = 0;
	nvram_read(place + OFFSETOF(modeinfo_t, bundle), b, ARRAY_SIZE(b));

	{
		// lock
		const unsigned width = needbits(1);
		glocks [bi] = getbits(b, offset, width, 0, 1, 0);
		offset += width;
	}
	{
		// moderow
		const unsigned width = needbits(MODEROW_COUNT - 1);
		gmoderows [bi] = getbits(b, offset, width, 0, MODEROW_COUNT - 1, gmoderows [bi]);
		offset += width;
	}
	{
		// modecols
		const unsigned dim1 = ARRAY_SIZE(modes);
		//const unsigned dim2 = ARRAY_SIZE(modes [0]);
		unsigned row;
		for (row = 0; row < dim1; ++ row)
		{
			const uint_fast8_t maxvalue = modes [row] [0] - 1;
			const uint_fast8_t defvalue = gmodecolmaps [bi] [row];
			const unsigned width = needbits(maxvalue);

			gmodecolmaps [bi] [row] = getbits(b, offset, width,
					0, maxvalue,
					defvalue);	// 0 по умолчанию для всех не предустановленных
			offset += width;
		}
	}
	ASSERT(ARRAY_SIZE(b) >= ((offset + 7) / 8));
}

static void savemodeinfo(nvramaddress_t place, uint_fast8_t bi)
{
	uint8_t b [MODEINFO_BUNDLESIZE] = { 0 };
	unsigned offset = 0;
	{
		// lock
		const unsigned width = needbits(1);
		putbits(b, offset, width, glocks [bi]);
		offset += width;
	}
	{
		// moderow
		const unsigned width = needbits(MODEROW_COUNT - 1);
		putbits(b, offset, width, gmoderows [bi]);
		offset += width;
	}
	{
		// modecols
		const unsigned dim1 = ARRAY_SIZE(modes);
		//const unsigned dim2 = ARRAY_SIZE(modes [0]);
		unsigned row;
		for (row = 0; row < dim1; ++ row)
		{
			const uint_fast8_t maxvalue = modes [row] [0] - 1;
			const unsigned width = needbits(maxvalue);

			putbits(b, offset, width, gmodecolmaps [bi] [row]);
			offset += width;
		}
	}
	ASSERT(ARRAY_SIZE(b) >= ((offset + 7) / 8));
	nvram_write(place + OFFSETOF(modeinfo_t, bundle), b, ARRAY_SIZE(b));
}

#endif
#if 0
static void moderowinfo(void)
{
	const unsigned dim1 = ARRAY_SIZE(modes);
	//const unsigned dim2 = ARRAY_SIZE(modes [0]);
	unsigned bits0 = needbits(dim1 - 1);
	const unsigned upvalrow = dim1 - 1;
	unsigned upvalcols [dim1];
	PRINTF("modes: %u rows (bits0=%u, upvalidate=%u):\n", dim1, bits0, upvalrow);
	ASSERT(bits0 != 0);
	unsigned totalbits = 0;
	totalbits += needbits(1);	// lock
	totalbits += bits0;
	unsigned row;
	for (row = 0; row < dim1; ++ row)
	{
		unsigned countvalaues = modes [row] [0];
		unsigned bits = needbits(countvalaues - 1);
		upvalcols [row] = countvalaues;
		PRINTF("row [%u]: up to: %u, bits=%u\n", row, countvalaues, bits);
		totalbits += bits;
		ASSERT(bits != 0);
	}
	const unsigned totalbytes = (totalbits + 7) / 8;
	PRINTF("totalbits=%u, totalbytes=%u\n", totalbits, totalbytes);
	(void) upvalcols;
}
#endif

static uint_fast8_t
getmodecol(uint_fast8_t row, uint_fast8_t bi)		/* bank index */
{
	return gmodecolmaps [bi] [row];
}


// Обеспечение перехода с LSB в CWR и с USB в CW
// Передварительное заполнение gmodecolmaps по текущему режиму
static void layoutmodemap(uint_fast8_t forcelsb, uint_fast8_t bi)
{
	const uint_fast8_t submode = getsubmode(bi);		// текущий режим
	const uint_fast8_t row = calc_next(gmoderows [bi], 0, MODEROW_COUNT - 1);		/* идём на следующую строку таблицы запомненых режимов */

	uint_fast8_t defrow;
	uint_fast8_t defcol;

#if WITHMODESETSMART
	defcol = locatesubmode(SUBMODE_SSBSMART, & defrow);
#else /* WITHMODESETSMART */
	switch (submode)
	{
	case SUBMODE_USB:	// если текущий режим USB - ищемм CW
		defcol = locatesubmode(SUBMODE_CW, & defrow);
		break;
	case SUBMODE_LSB:	// если текущий режим LSB - ищемм CWR
		defcol = locatesubmode(SUBMODE_CWR, & defrow);
		break;
	case SUBMODE_DGU:	// если текущий режим DGU - ищемм USB
		defcol = locatesubmode(SUBMODE_USB, & defrow);
		break;
	case SUBMODE_DGL:
		defcol = locatesubmode(SUBMODE_LSB, & defrow);
		break;
	case SUBMODE_AM:
		defcol = locatesubmode(SUBMODE_NFM, & defrow);
		break;
	default:	// в остальных случаях ищем режим по умолчанию для данного диапазона частот
		defcol = locatesubmode(forcelsb ? SUBMODE_LSB : SUBMODE_USB, & defrow);
		break;
	}
#endif
	/* если переходим не на строку с найденными режимаим */
	if (defrow != row)
		defcol = 0;	/* default value (other cases, then switch from usb to cw, from lsb to cwr) */
	gmodecolmaps [bi] [defrow] = defcol;
}


static uint_fast8_t getforcelsb(uint_fast32_t freq)
{
	return freq < BANDFUSBFREQ;
}

static void loadmodeinfo(nvramaddress_t place, uint_fast8_t bi, uint_fast32_t freq)
{
	const uint_fast8_t defsubmode = getdefaultbandsubmode(freq);		/* режим по-умолчанию для частоты - USB или LSB */
	uint_fast8_t defrow;
	const uint_fast8_t  defcol = locatesubmode(defsubmode, & defrow);	/* строка/колонка для SSB . А что делать если не найдено? */
	loadmodeinfo0(place, bi, defrow, defcol);	// загрузить конфигурацию одной строки, на которую переходим
	const uint_fast8_t forcelsb = getforcelsb(freq);
	layoutmodemap(forcelsb, bi);
	loadmodeinfo2(place, bi);					// загрузить остальные строки
}

#if 0
/* проверка наличия режима в карте режимов.
   Если не найден - возврат 0
*/
static uint_fast8_t
validatesubmode(
	const uint_fast8_t submode		/* код режима */
	)
{
	uint_fast8_t row;

	for (row = 0; row < MODEROW_COUNT; ++ row)
	{
		const uint_fast8_t n = modes [row] [0];
		uint_fast8_t col;

		for (col = 0; col < n && col < (sizeof modes [row] / sizeof modes [row] [0] - 1); ++ col)
		{
			if (modes [row] [col + 1] == submode)
			{
				return 1;
			}
		}
	}
	return 0;
}
#endif

#endif /* ! WITHISBOOTLOADER */

#if ! WITHISBOOTLOADER

/* текст (любой), используемый как сигнатура содержимого NVRAM */
/* последний байт этого массива в NVRAM не запоминается и не сравнивается. */
static const char nvramsign [] =
#if WITHKEEPNVRAM
		/* ослабить проверку совпадения версий прошивок для стирания NVRAM */
		{ 0, 0, 0, 0, 1, 1, 1, 1, };
#else /* WITHKEEPNVRAM */

#if NVRAM_END > 511
	__DATE__
#endif
__TIME__;
#endif /* WITHKEEPNVRAM */

/* Шаблон данных для тестирования доступа к NVRAM */
static const char nvrampattern [sizeof nvramsign / sizeof nvramsign [0]] =
{
	'D', 'E', 'A', 'D', 'B', 'E', 'E', 'F',
};

/* структура - расположение байтов в конфигурационной памяти.
   bitfields нельзя использовать, так как всё это - только обозначения смещений
	 переменных в конфигурационной памяти.
 	параметры "семейства" режимов - CW&CWR, LSB&USB.
	*/
typedef struct modeprops_tag
{
#if ! WITHAGCMODENONE
	uint8_t agc;	/* режим АРУ для данного семейства режимов */
#endif /* ! WITHAGCMODENONE */

	uint8_t noisereduct;	/* включение NR для данного режима */
	uint8_t txaudioindex;	/* источник звука для передачи (индекс) */
	uint8_t	midmenupos;	/* активный пункт в middlemenu */
	uint8_t	bwadjpos;	/* активный пункт в middlemenu */

} __PACKED modeprops_t;// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

/* структура - расположение байтов в конфигурационном ОЗУ.
   bitfields нельзя использовать, так как всё это - только обозначения смещений
	 переменных в конфигурационном ОЗУ.
 	 Информация, сохраняемая для каждой антенны */

struct onerxant_tag {
	uint8_t pamp;		/* режим УВЧ */
	uint8_t att;		/* режим аттенюатора */
} __PACKED;	// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

#define MLAPARAMC_MAX 65530
struct onetxant_tag {
#if WITHAUTOTUNER
	uint8_t tunercap;
	uint8_t tunerind;
	uint8_t tunertype;
	uint8_t tunerwork;
	uint16_t mlaparamc;
#else /* WITHAUTOTUNER */
	uint8_t dummy_paramm;
#endif /* WITHAUTOTUNER */
} __PACKED;	// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

/* структура - расположение байтов в конфигурационном ОЗУ.
   bitfields нельзя использовать, так как всё это - только обозначения смещений
	 переменных в конфигурационном ОЗУ.
 	 Информация, сохраняемая для группы диапазонов */

typedef struct bandprops_tag {
	modeinfo_t mibands [MICLASS_count];	// частота, lock, mode
#if WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 || WITHANTSELECT
	uint8_t rxant;		/* признак включения приемной антенны */
	uint8_t ant;		/* код выбора антенны (0/1) */
#endif /* WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 || WITHANTSELECT */
#if WITHSPECTRUMWF
	uint8_t gzoomxpow2;	/* уменьшение отображаемого участка спектра */
	uint8_t gtopdb;		/* нижний предел FFT */
	uint8_t gbottomdb;	/* верхний предел FFT */
#endif /* WITHSPECTRUMWF */
#if WITHANTSELECTRX || WITHANTSELECT1RX
	struct onerxant_tag orxants [ANTMODE_COUNT + 1];	// Параметры, связанные с антенами, которые могут использоваться на приём (TODO: добавить для приёмной антенны)
#else
	struct onerxant_tag orxants [ANTMODE_COUNT];	// Параметры, связанные с антенами, которые могут использоваться на приём (TODO: добавить для приёмной антенны)
#endif
	struct onetxant_tag otxants [ANTMODE_COUNT];	// Параметры, связанные с антенами, которые могут использоваться на передачу (параметры тюнера)
} __PACKED bandprops_t;	// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

#if WITHIF4DSP
typedef struct bwsetprop_tag
{
	uint8_t bwleft10_width10;			/* значения границ полосы пропускания */
	uint8_t bwright100;			/* значения границ полосы пропускания */
	uint8_t squareness10;	/* Код управления сглаживанием скатов фильтра основной селекции на приёме */
	uint8_t afresponce;		/* Наклон АЧХ */
} __PACKED bwsetprop_t;
#endif /* WITHIF4DSP */

#if WITHIF4DSP
typedef struct mikeprop_tag
{
	uint8_t mikeagc;	/* Включение программной АРУ перед модулятором */
	uint8_t mikehcompressor;
	uint8_t mikeagcgain;	/* Максимальное усидение АРУ микрофона */
	uint8_t mikehclip;		/* Ограничитель */
#if WITHREVERB
	uint8_t reverb;		/* ревербератор */
	uint8_t reverbdelay;		/* ревербератор - задержка */
	uint8_t reverbloss;		/* ревербератор - ослабление на возврате */
#endif /* WITHREVERB */
	uint8_t equalizer;	// включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)
	uint8_t equalizerparams [BOARD_AFPROC_BANDS];	// Эквалайзер 80Hz 230Hz 650Hz 	1.8kHz 5.3kHz
} __PACKED mikeprop_t;
#endif /* WITHIF4DSP */

enum { BANDS_COUNT = HBANDS_COUNT + XBANDS_COUNT + VFOS_COUNT + MBANDS_COUNT };
enum { BANDPROPS_COUNT = HBANDS_COUNT + XBANDS_COUNT };

/* структура - расположение байтов в конфигурационном ОЗУ.
   bitfields нельзя использовать, так как всё это - только обозначения смещений
	 переменных в конфигурационном ОЗУ.
*/
struct nvmap {
#if WITHENCODER2
	uint8_t enc2state;
	uint8_t enc2pos;			// выбраный пунки меню (второй валкодер)
#endif /* WITHENCODER2 */
	uint8_t gusefast;			/* переключение в режим крупного шага */
	uint8_t gmenuset;		/* набор функций кнопок и режим отображения на дисплее */

	/* группы */
	uint16_t ggroup0;			/* последняя группа в менюю, с которой работали */
	uint16_t	ggrpdisplay;	// последний выбраный пункт группы
	uint16_t	ggrptxparam;	// последний выбраный пункт группы
	uint16_t	ggrptxadj;		// последний выбраный пункт группы
	uint16_t	ggrpsecial;		// последний выбраный пункт группы
	uint16_t	grpknobs;		// последний выбраный пункт группы
	uint16_t	ggrpaudio;		// последний выбраный пункт группы
	uint16_t	ggrpmike;		// последний выбраный пункт группы
	uint16_t 	ggrpmikeeq;		// последний выбраный пункт группы
	uint16_t 	ggrpcalibration;		// последний выбраный пункт группы
#if WITHSUBTONES
	uint16_t ggrpctcss;		// последний выбраный пункт группы
#endif /* WITHSUBTONES */
#if defined (RTC1_TYPE)
	uint16_t	ggrpclock; // последний выбраный пункт группы
#endif /* defined (RTC1_TYPE) */
#if WITHRTTY
	uint16_t ggrprtty;		// последний выбраный пункт группы

	uint16_t 	grttybaudrate10;
	uint16_t 	grttyshift;
	uint8_t 	grttyinverted;
#endif /* WITHRTTY */
	uint16_t	ggrpabout;		// последний выбраный пункт группы

#if LO1MODE_HYBRID
	uint8_t galignmode;			/* режимы для настройки аппаратной части (0-нормальная работа) */
#endif /* LO1MODE_HYBRID */
#if WITHUSEDUALWATCH
	uint8_t	dwatchenable;
	uint8_t dwatchmode;		// Левый/правый, A - main RX, B - sub RX
#endif /* WITHUSEDUALWATCH */
#if WITHENCODER
	uint8_t genc1pulses;		/* индекс в таблице разрешений валкодера */
	uint8_t genc1dynamic;	/* включение динамического енкодера */

	uint8_t gencsubpulses;		/* индекс в таблице разрешений валкодера */
	uint8_t gencsubdynamic;
#endif /* WITHENCODER */

#if WITHLCDBACKLIGHT
	uint8_t gbglight;
#endif /* WITHLCDBACKLIGHT */
#if WITHDCDCFREQCTL
	//uint16_t dcdcrefdiv;
#endif /* WITHDCDCFREQCTL */
#if WITHKBDBACKLIGHT
	uint8_t gkblight;
#endif /* WITHKBDBACKLIGHT */
#if WITHLCDBACKLIGHT || WITHKBDBACKLIGHT
	uint16_t gdimmtime;
#endif /* WITHLCDBACKLIGHT || WITHKBDBACKLIGHT */
#if WITHFANTIMER
	uint8_t gfanpatime;
#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
	uint8_t gfanpatempflag;
	uint8_t gfanpaofftemp;
	uint8_t gfanpaontemp;
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */
	#if WITHFANPWM
		uint16_t gfanpapwm;
	#endif /* WITHFANPWM */
#endif /* WITHFANTIMER */
#if WITHSLEEPTIMER
	uint8_t gsleeptime;
#endif /* WITHSLEEPTIMER */

#if defined(CODEC1_TYPE)
	uint16_t 	ggrpcodecparams;		// последний выбраный пункт группы
	#if defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_NAU8822L)
		uint8_t ALCNEN;// = 0;	// ALC noise gate function control bit
		uint8_t ALCNTH;// = 0;	// ALC noise gate threshold level
		uint8_t ALCEN;// = 1;	// only left channel ALC enabled
		uint8_t ALCMXGAIN;// = 7;	// Set maximum gain limit for PGA volume setting changes under ALC control
		uint8_t ALCMNGAIN;// = 0;	// Set minimum gain value limit for PGA volume setting changes under ALC control
	#endif /* defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_NAU8822L) */
#endif /* defined(CODEC1_TYPE)  */
	uint16_t gmik1level;
#if WITHTX
	uint16_t	ggrptxparams; // последний выбраный пункт группы
	uint8_t gbandf2adj_a [NUMLPFADJ];	/* коррекция мощности по ФНЧ передачика */
	uint8_t gbandf2adj_b [NUMLPFADJ];	/* коррекция мощности по ФНЧ передачика */
#if WITHPACLASSA
	uint8_t gbandf2adj_classa [NUMLPFADJ];	/* коррекция мощности по ФНЧ передачика в режиме CLASSA*/
#endif /* WITHPACLASSA */
	#if WITHPOWERLPHP
		uint8_t gpwri;		// индекс в pwrmodes - мощность при обычной работе
		uint8_t gpwratunei;	// индекс в pwrmodes - моность при работе автотюнера или по внешнему запросу
	#elif WITHPOWERTRIM
		uint8_t gnormalpower;/* мощность WITHPOWERTRIMMIN..WITHPOWERTRIMMAX */
		uint8_t gclassamode;	/* использование режима клвсс А при передаче */
		uint8_t gtunepower;/* мощность при работе автоматического согласующего устройства WITHPOWERTRIMMIN..WITHPOWERTRIMMAX */
	#endif /* WITHPOWERLPHP, WITHPOWERTRIM */
#endif /* WITHTX */

#if WITHNOTCHONOFF
	uint16_t	ggrpnotch; // последний выбраный пункт группы
	uint8_t gnotch;
#elif WITHNOTCHFREQ
	uint16_t	ggrpnotch; // последний выбраный пункт группы
	uint8_t gnotch;		// on/off - кнопкой, не через меню
	uint8_t gnotchtype;
	uint16_t gnotchfreq;
	uint16_t gnotchwidth;
#endif /* WITHNOTCHONOFF, WITHNOTCHFREQ */

#if WITHRFSG
	uint8_t userfsg;
#endif /* WITHRFSG */

	uint8_t gdisplayfreqsfps;		/* скорость обновления индикатора частоты */
	uint8_t glatchfps;	/* скорость обновления S-метра */
#if WITHSPECTRUMWF
	uint8_t gviewstyle;		/* стиль отображения спектра и панорамы */
	uint8_t gview3dss_mark;	/* Для VIEW_3DSS - индикация полосы пропускания на спектре */
	uint8_t gtxloopback;		 /* включение спектроанализатора сигнала передачи */
	uint8_t gspecbeta100;	/* beta - парамеры видеофильтра спектра */
	uint8_t gwflbeta100;	/* beta - парамеры видеофильтра водопада */
	uint8_t glvlgridstep;	/* Шаг сетки уровней в децибелах */
	uint8_t grxbwindicator;		/* 0..100 - насыщнность цвета заполнения "шторки" - индикатор полосы пропускания примника на спкктре. */
	uint8_t gspectrumpart;	/* Часть отведенной под спектр высоты экрана 0..100 */
#endif /* WITHSPECTRUMWF */
	uint8_t gspecpeakhold01rx;
	uint8_t gspecpeakhold01tx;
#if WITHHDMITVHW
	uint8_t ghdmiformat;	/* Видеорежим внешнего HDMI монитора */
#endif /* WITHHDMITVHW */

	uint8_t gshowdbm;	/* Отображение уровня сигнала в dBm или S-memter */
#if WITHBCBANDS
	uint8_t gbandsetbcast;	/* Broadcasting radio bands */
#endif /* WITHBCBANDS */
	uint8_t bandset11m;	/* CB radio band */
#if TUNE_6MBAND
	uint8_t bandset6m;	/* используется ли диапазон 6 метров */
#endif /* TUNE_6MBAND */
#if TUNE_4MBAND
	uint8_t bandset4m;	/* используется ли диапазон 6 метров */
#endif /* TUNE_4MBAND */
#if TUNE_2MBAND
	uint8_t bandset2m;	/* используется ли диапазон 2 метра */
#endif /* TUNE_2MBAND */

#if WITHANTSELECT2
	uint8_t gantmanual;		/* 0 - выбор антенны автоматический */
#endif /* WITHANTSELECT2 */
	uint8_t gsplitmode;		/* не-0, если работа с фиксированными ячейками (vfo/vfoa/vfob/mem) */
	uint16_t gritxitoffset;
	uint8_t gvfoab;		/* 1, если работа с VFO B, 0 - с VFO A */
	uint16_t gmemch;
#if WITHRPTOFFSET
	uint8_t rptrhfenable;		/* Repeater offset HF */
	uint16_t rptroffshf1k;		/* Repeater offset HF */
	uint8_t rptrvhfenable;		/* Repeater offset VHF */
	uint16_t rptroffsvhf1k;		/* Repeater offset VHF */
#endif /* WITHRPTOFFSET */
	uint8_t gcwpitch10;	/* тон в CW/CWR режиме */
	uint8_t gkeybeep10;	/* тон озвучки нажатий клавиш */
	uint8_t stayfreq;	/* при изменении режимов кнопками - не меняем частоту */

#if  WITHUSBHW && (WITHUSBUACOUT || WITHUSBUACIN || WITHUSEUSBBT)
	uint16_t	ggrpusb; // последний выбраный пункт группы
#endif

#if WITHLWIP
	uint16_t ggrpeth;	// последний выбраный пункт группы

	uint8_t gethdhcpon;	// DHCP On/Off
	uint8_t gethaddr;
	uint8_t gethmask;
	uint8_t gethgateway;
#endif /* WITHLWIP */

#if WITHIF4DSP
	uint16_t	ggrpagc; // последний выбраный пункт группы
	uint16_t	ggrpagcssb; // последний выбраный пункт группы
	uint16_t	ggrpagccw; // последний выбраный пункт группы
	uint16_t	ggrpagcdigi; // последний выбраный пункт группы

	uint8_t gnoisereductvl;	// noise reduction level

	uint8_t bwsetpos [BWSETI_count];	/* выбор одной из полос пропускания */
	bwsetprop_t bwprops [BWPROPI_count];	// частоты среза полосы пропускания и доугие параметры фильтров
	agcseti_t afsets [AGCSETI_COUNT];	/* режимы приема */

	uint8_t gsquareness10;	// Коэффициент прямоугольности фильтра в десятых долях

	uint8_t gagcoff;
	uint8_t gamdepth;		/* Глубина модуляции в АМ - 0..100% */
	uint16_t gnfmdeviation;
	uint16_t gtxtot;			/* разрешённое время передачи */
	uint8_t ggainnfmrx10;		/* дополнительное усиление по НЧ в режиме приёма NFM 100..1000% */
	//uint8_t gdacscale;		/* Использование амплитуды сигнала с ЦАП передатчика - 0..100% */
	uint16_t ggaindigitx;		/* Увеличение усиления при передаче в цифровых режимах */
	uint16_t ggaincwtx;		/* Увеличение усиления при передаче в CW, AM. NFM режимах 30..150% */
	uint16_t ggainssbtx;		/* Увеличение усиления при передаче в SSB 30..150% */
	uint16_t gdesignDUCscale;	/* используется при калибровке параметров интерполятора */
	uint8_t	gcwedgetime;			/* Время нарастания/спада огибающей телеграфа при передаче - в 1 мс */
	uint8_t gcwssbtx;		/* разрешение самопрослушивания */
	uint8_t	gsidetonelevel;	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
	uint8_t gmoniflag;		/* разрешение самопрослушивания */
	uint8_t	gsubtonelevel;	/* Уровень сигнала CTCSS в процентах - 0%..100% */
#if WITHWAVPLAYER || WITHSENDWAV
	uint8_t gloopmsg, gloopsec;
#endif /* WITHWAVPLAYER || WITHSENDWAV */
	uint8_t gdigigainmax;	/* диапазон ручной регулировки цифрового усиления - максимальное значение */
	uint16_t gsquelch;		/* уровень открытия шумоподавителя */
	uint16_t gsquelchNFM;	/* sуровень открытия шумоподавителя для NFM */
	uint16_t gfsadcpower10 [2];	/*	Мощность, соответствующая full scale от IF ADC (с тояностью 0.1 дБмВт */
	uint16_t afgain1;	// Параметр для регулировки уровня на выходе аудио-ЦАП
	uint16_t afgain2;	// Параметр для регулировки уровня на выходе аудио-ЦАП
	uint16_t rfgain1;	// Параметр для регулировки усиления по ПЧ
	uint8_t afbalance1;	// "баданс" аудио
	uint8_t agcfence1;	// Параметр для регулировки точки перегиба АРУ
	uint8_t agcfenceenable;	// Параметр для регулировки точки перегиба АРУ

	uint16_t grxbwadj;

	uint16_t glineamp;	// усиление с LINE IN
	uint8_t gmikeboost20db;	// предусилитель микрофона
	uint8_t gmikeprofile;	// выбраный профиль микрофона (пока не зависитт от режима работы)
	mikeprop_t mkps [NMICPROFILES];	// группа парметров обработки сигнала микрофона - по профилям

	#if WITHCOMPRESSOR
		uint8_t	gcompressor_attack;		/* Компрессор - время атаки */
		uint8_t gcompressor_release;	/* Компрессор - время освобождения */
		uint8_t gcompressor_hold;		/* Компрессор - время удержания */
		uint8_t gcompressor_gain;		/* Компрессор - отношение компрессии */
		uint8_t gcompressor_threshold;	/* Компрессор - порог срабатывания */
	#endif /* WITHCOMPRESSOR */

	uint8_t gdatamode;	/* передача звука с USB вместо обычного источника */
	#if WITHUSBHW && WITHUSBUAC
		uint8_t gdatatx;	/* автоматическое изменение источника при появлении звука со стороны компьютера */
		uint8_t guacplayer;	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
		uint8_t gusb_hs;	/* Использование USB HS dvtcn USB FS */
		uint8_t gbtaudioplayer;	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
		#if WITHRTS96 || WITHRTS192
			uint8_t gswapiq;		/* Поменять местами I и Q сэмплы в потоке RTS96 */
		#endif /* WITHRTS96 || WITHRTS192 */
		uint8_t	gusb_ft8cn;	/* совместимость VID/PID для работы с программой FT8CN */
	#endif /* WITHUSBHW && WITHUSBUAC */


//	struct micproc gmicprocs [NMICPROFILES];
//	uint8_t txaprofile [TXAPROFIG_count];	/* параметры обработки звука перед модулятором */

	uint8_t enc1f_sel;
	uint8_t enc2f_sel;
	uint8_t enc3f_sel;
	uint8_t enc4f_sel;
#endif /* WITHIF4DSP */

#if WITHDSPEXTDDC	/* "Воронёнок" с DSP и FPGA */
	uint16_t	ggrprfadc; // последний выбраный пункт группы
	uint8_t gdither;	/* управление зашумлением в LTC2208 */
	uint8_t gadcrand;	/* управление интерфейсом в LTC2208 */
	uint8_t gdactest;	/* вместо выхода интерполятора к ЦАП передатчика подключается выход NCO */
	uint8_t gshowovf;				/* Показ индикатора переполнения АЦП */
#endif /* WITHDSPEXTDDC */

#if WITHMODEM
	uint16_t	ggrpmodem; // последний выбраный пункт группы
	uint8_t gmodemspeed;	// индекс в таблице скоростей передачи
	uint8_t gmodemmode;		// применяемая модуляция
#endif /* WITHMODEM */

#if WITHLO1LEVELADJ
	uint8_t lo1level;	/* уровень (амплитуда) LO1 в процентах */
#endif /* WITHLO1LEVELADJ */

	uint16_t	ggrpfilterscw; // последний выбраный пункт группы
	uint16_t	ggrpfilters; // последний выбраный пункт группы

#if defined(REFERENCE_FREQ)
#if defined (DAC1_TYPE)
	uint8_t dac1level;	/* напряжение на управлении опорным генератором */
#endif /* defined (DAC1_TYPE) */
	uint16_t greffrquency;	/* подстройка опорника */

#endif /* defined(REFERENCE_FREQ) */
#if defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI570)
	uint16_t si570_xtall_offset;
#endif

#if WITHCAT
	uint16_t	ggrpcat; // последний выбраный пункт группы
	uint8_t gcattype;	/* удаленное управление разрешено */
	uint8_t gcatbaudrate;	/* номер скорости работы по CAT */
	uint8_t gcataddress;	/* адрес устройства в протоколе YAESU */
	#if WITHTX
		uint8_t catsigptt;	/* Выбраный сигнал для перехода на передачу по CAT */
	#endif /* WITHTX */
	uint8_t catsigkey;	/* Выбраный сигнал для манипуляции по CAT */
#if WITHCAT_MUX
	uint8_t gcatmux;	/* удаленное управление разрешено */
#endif /* WITHCAT_MUX */
#endif /* WITHCAT */

#if WITHAUTOTUNER
	uint16_t 	ggrptuner; // последний выбраный пункт группы

	uint8_t gtunerdelay;
#if WITHAUTOTUNER_N7DDCALGO
	uint8_t gn7ddclinearC;
	uint8_t gn7ddclinearL;
#endif /* WITHAUTOTUNER_N7DDCALGO */
#endif /* WITHAUTOTUNER */

#if WITHTX
	#if WITHVOX
		uint16_t	ggrpvox; // последний выбраный пункт группы
		uint8_t gvoxenable;	/* автоматическое управление передатчиком (от голоса) */
		uint8_t gvoxlevel;	/* уровень срабатывания VOX */
		uint8_t gavoxlevel;	/* уровень anti-VOX */
		uint8_t voxdelay;	/* задержка отпускания VOX */
	#endif /* WITHVOX */

	uint8_t gbkinenable;	/* автоматическое управление передатчиком (от телеграфного манипулятора) */
	uint16_t gbkindelay;	/* задержка отпускания BREAK-IN */

	uint8_t gtxgate;	/* разрешение предусилителя */
	uint8_t grgbeep;	/* разрешение (не-0) или запрещение (0) формирования roger beep */
	uint8_t gfadertime;
	uint8_t grxtxdelay;	/* приём-передача */
	uint8_t gtxrxdelay;	/* передача-приём */


	uint8_t swrcalibr;	/* калибровочный параметр SWR-метра */
	uint8_t maxpwrcali;	/* калибровочный параметр PWR-метра */
	uint16_t minforward; // = 10;
	#if WITHSWRMTR && ! WITHSHOWSWRPWR
		uint8_t swrmode;	/* 1 - показ SWR шкалы, 0 - мощность */
	#endif
	uint8_t swrmode;
#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
	uint8_t gtempvmax;
	uint8_t gheatprot;	/* защита от перегрева */
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */
#if (WITHSWRMTR || WITHSHOWSWRPWR)
	uint8_t gswrprot;	/* защита от превышения КСВ */
	uint8_t gswrlim;	/* защита от превышения КСВ */
#endif /* (WITHSWRMTR || WITHSHOWSWRPWR) */
	uint8_t gdownatcwtune;	/* снижаем мощность до "тюнерной" при нажатии TUNE */
#endif /* WITHTX */
#if WITHSUBTONES
	uint8_t gsubtoneitx;	// номер subtone
	uint8_t gsubtoneirx;	// номер subtone
#endif /* WITHSUBTONES */

#if WITHVOLTLEVEL && ! WITHREFSENSOR
	uint8_t voltcalibr100mV;	/* калибровочный параметр измерителя напряжения АКБ - Напряжение fullscale = VREF * 5.3 = 3.3 * 5.3 = 17.5 вольта */
#endif /* WITHVOLTLEVEL && ! WITHREFSENSOR */
	uint16_t gipacali;
#if WITHELKEY
	uint16_t	ggrpelkey; // последний выбраный пункт группы
	uint8_t elkeywpm;	/* скорость электронного ключа */
	uint8_t elkeymode;	/* режим электронного ключа - 0 - asf, 1 - paddle, 2 - keyer */
	uint8_t dashratio;	/* отношение длителности тире к точке в десятках процентов */
	uint8_t spaceratio;	/* отношение длителности паузы к точке в десятках процентов */
	uint8_t elkeyreverse;
#if WITHVIBROPLEX
	uint8_t elkeyslope;	/* скорость уменьшения длительности точки и паузы - имитация виброплекса */
#endif /* WITHVIBROPLEX */
#endif /* WITHELKEY */

	uint8_t gbigstep;		/* больщой шаг валкодера */
	uint8_t genc2div;		/* во сколько раз уменьшаем разрешение валкодера. */
	uint8_t gmutespkr;		/* выключение динамика */
	uint16_t gdialspeedmain100;	// Main tuning knob Dial speed
	uint16_t gdialspeedsub100;		// Sub tuning knob Dial speed

#if LO1FDIV_ADJ
	uint8_t lo1powrx;		/* на сколько раз по 2 делим выходную частоту синтезатора первого гетеродина */
	uint8_t lo1powtx;		/* на сколько раз по 2 делим выходную частоту синтезатора первого гетеродина */
#endif /* LO1FDIV_ADJ */
#if LO4FDIV_ADJ
	uint8_t lo4powrx;		/* на сколько раз по 2 делим выходную частоту синтезатора четивертого гетеродина */
	uint8_t lo4powtx;		/* на сколько раз по 2 делим выходную частоту синтезатора четивертого гетеродина */
#endif /* LO1FDIV_ADJ */

	uint8_t gattpresh;	/* корректировка показаний с-метра по включенному аттенюатору и предусилителю */

#if (WITHSWRMTR || WITHSHOWSWRPWR)
	uint8_t gsmetertype;		/* выбор внешнего вида прибора - стрелочный или градусник */
#endif /* (WITHSWRMTR || WITHSHOWSWRPWR) */

#if LO1PHASES
	uint16_t phaserx, phasetx;
#endif /* LO1PHASES */

#if WITHLFM
	uint16_t	ggrplfm; // последний выбраный пункт группы
	uint16_t lfmtoffset;
	uint16_t lfmtinterval;
	uint8_t lfmmode;
	uint16_t lfmstart100k;
	uint16_t lfmstop100k;
	uint16_t lfmspeed1k;
	uint16_t lfmfreqbias;
#endif /* WITHLFM */

#if WITHUSEAUDIOREC
	uint8_t grecmode;	/* автоматически начинаем запись на SD CARD при включении */
#endif /* WITHUSEAUDIOREC */

#if (LO3_SIDE != LOCODE_INVALID) && LO3_FREQADJ	/* подстройка частоты гетеродина через меню. */
	uint16_t lo3offset;
#endif	/* (LO3_SIDE != LOCODE_INVALID) && LO3_FREQADJ */

	modeprops_t modes [MODE_COUNT];
	modeinfo_t bands [BANDS_COUNT];		// частота, lock, mode
	bandprops_t bandprops [BANDPROPS_COUNT];	/* доп параметры по диапазонам */

#if WITHANTSELECT2
	uint8_t hffreqswitch; /* выше этой частоты (МГц) выбирается вторая (ВЧ) антенна */
#endif /* WITHANTSELECT2 */

#if WITHTOUCHGUI
	struct gui_nvram_t gui_nvram;
	struct micprof_cell micprof_cells [NMICPROFCELLS];	/* ячейки памяти профилей микрофона */
#endif /*  WITHTOUCHGUI */

#if 1//WITHDEBUG
	uint8_t gforcexvrtr;	/* принудительно включить коммутацию трансвертора */
#endif /* WITHDEBUG */

#if WITHUSEUSBBT
	uint8_t btkeys [HFTRX_BT_NVM_STORAGE_SIZE];
#endif /* WITHUSEUSBBT */

	uint8_t signature [sizeof nvramsign - 1];	/* сигнатура соответствия версии программы и содержимого NVRAM */
} __PACKED;	// аттрибут GCC, исключает "дыры" в структуре. Так как в ОЗУ нет копии этой структуры, see also NVRAM_TYPE_BKPSRAM

/* константы, определяющие расположение параметров в FRAM */

#define RMT_MENUSET_BASE OFFSETOF(struct nvmap, gmenuset)		/* набор функций кнопок и режим отображения на дисплее */
#define RMT_SIGNATURE_BASE(i) OFFSETOF(struct nvmap, signature [(i)])			/* расположение сигнатуры */

#define RMT_VFOAB_BASE OFFSETOF(struct nvmap, gvfoab)		/* (vfoa/vfob) */
#define RMT_ANTMANUAL_BASE OFFSETOF(struct nvmap, gantmanual)		/* 0 - выбор антенны автоматический */

#define RMT_MAINSUBRXMODE_BASE	OFFSETOF(struct nvmap, dwatchmode)
#define RMT_NR_BASE(i)	OFFSETOF(struct nvmap, modes [(i)].noisereduct)
#define RMT_AGC_BASE(i)	OFFSETOF(struct nvmap, modes [(i)].agc)
#define RMT_TXAUDIO_BASE(i)	OFFSETOF(struct nvmap, modes [(i)].txaudioindex)

#define RMT_TXAUDIOINDEX_BASE(i) OFFSETOF(struct nvmap, modes [(i)].txaudioindex)
#define RMT_MIDDLEMENUPOS_BASE(i) OFFSETOF(struct nvmap, modes [(i)].midmenupos)
#define RMT_BWADJPOS_BASE(i) OFFSETOF(struct nvmap, modes [(i)].bwadjpos)
#define RMT_TXAPROFIGLE_BASE(i) OFFSETOF(struct nvmap, txaprofile[(i)])

#define RMT_BAND(b) 			(OFFSETOF(struct nvmap, bands [(b)]))		// хранимые диапазоны
#define RMT_MIBAND(bp, miclass) 	(OFFSETOF(struct nvmap, bandprops [(bp)].mibands [(miclass)]))

#define RMT_BFREQ_BASE(b) 				(RMT_BAND((b)) + OFFSETOF(struct modeinfo_tag, freq))				/* последняя частота, на которую настроились (4 байта) */

#define RMT_MIBFREQ_BASE(bp, miclass) 		(RMT_MIBAND((bp), (miclass)) + OFFSETOF(struct modeinfo_tag, freq))		/* последняя частота, на которую настроились (4 байта) */

#define RMT_PAMPBG3_BASE(bp, ant, rxant) (OFFSETOF(struct nvmap, bandprops [(bp)].orxants [(rxant) ? ANTMODE_COUNT : (ant)].pamp))	/* признак включения аттенюатора (1 байт) */
#define RMT_ATTBG3_BASE(bp, ant, rxant) (OFFSETOF(struct nvmap, bandprops [(bp)].orxants [(rxant) ? ANTMODE_COUNT : (ant)].att))		/* признак включения аттенюатора (1 байт) */
#define RMT_RXANTENNABG_BASE(bp) (OFFSETOF(struct nvmap, bandprops [(bp)].rxant))			/* код включённой антенны (1 байт) */
#define RMT_ANTENNABG_BASE(bp) (OFFSETOF(struct nvmap, bandprops [(bp)].ant))			/* код включённой антенны (1 байт) */

#define RMT_PWR_BASE OFFSETOF(struct nvmap, gpwri)								/* большая мощность sw2012sf */
#define RMT_NOTCH_BASE OFFSETOF(struct nvmap, gnotch)							/* NOTCH on/off */

#define RMT_BWSETPOS_BASE(bwseti) OFFSETOF(struct nvmap, bwsetpos [(bwseti)])

#define RMT_BWPROPSLEFT_BASE(i) OFFSETOF(struct nvmap, bwprops [(i)].bwleft10_width10)
#define RMT_BWPROPSRIGHT_BASE(i) OFFSETOF(struct nvmap, bwprops [(i)].bwright100)
#define RMT_BWPROPSTRANSITION10_BASE(i) OFFSETOF(struct nvmap, bwprops [(i)].squareness10)
#define RMT_BWPROPSAFRESPONCE_BASE(i) OFFSETOF(struct nvmap, bwprops [(i)].afresponce)

#define RMT_MICLEVEL_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].level)
#define RMT_MICCLIP_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].clip)
#define RMT_MICAGC_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].agc)
#define RMT_MICAGCGAIN_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].agcgain)
#define RMT_MICBOOST_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].mikeboost20db)
#define RMT_MICEQ_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].eq_enable)
#define RMT_MICEQPARAMS_BASE(c, j) OFFSETOF(struct nvmap, micprof_cells [(c)].eq_params[(j)])
#define RMT_MICPSAVE_BASE(c) OFFSETOF(struct nvmap, micprof_cells [(c)].cell_saved)

#if WITHUSEUSBBT

/**
 * @brief Weak hook called by the BTstack Link Key DB adapter to read the persisted
 *        link key table from non-volatile memory (NVRAM/FRAM/Flash) at startup.
 * @param dst      Destination buffer of `max_len` bytes.
 * @param max_len  Exact size in bytes of the serialized link key table.
 * @return Number of bytes read (must equal `max_len` to validate stored table), or 0 if empty.
 */
uint32_t hftrx_bt_nvm_read(void *dst, uint32_t max_len)
{
	ASSERT(max_len <= HFTRX_BT_NVM_STORAGE_SIZE);
	nvram_read(OFFSETOF(struct nvmap, btkeys), (uint8_t *) dst, max_len);
	return max_len;
}

/**
 * @brief Weak hook called by the BTstack Link Key DB adapter whenever a link key is
 *        added, updated, or deleted so it can be persisted to NVRAM/FRAM/Flash.
 * @param src  Source buffer containing the serialized link key table.
 * @param len  Exact size in bytes of the serialized link key table.
 * @return 0 on success, non-zero on write error.
 */
int hftrx_bt_nvm_write(const void *src, uint32_t len)
{
	ASSERT(len <= HFTRX_BT_NVM_STORAGE_SIZE);
	nvram_write(OFFSETOF(struct nvmap, btkeys), (const uint8_t *) src, len);
	return 0;
}
#endif /* WITHUSEUSBBT */


static int_fast32_t getagcfencebase(void)
{
	return DBVALOFFSET_BASE;
}

#endif /* ! WITHISBOOTLOADER */


#if WITHENCODER
	// Main encoder Tuning Rate (Dial Speed)
	static uint16_t gdialspeedmain100 = 50;	// 5 kHz/rev
	static const struct paramdefdef xgdialspeedmain100 =
	{
		QLABEL3("MAIN DS", "Dial Speed A", "MAIN D S"),  1, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		20, 500, 	/* 2 kHz..50 khz */
		OFFSETOF(struct nvmap, gdialspeedmain100),
		getselector0, nvramoffs0, valueoffs0,
		& gdialspeedmain100,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#if WITHENCODER_SUB
	// Sub encoder Tuning Rate (Dial Speed)
	static uint16_t gdialspeedsub100 = 50;	// 5 kHz/rev
	static const struct paramdefdef xgdialspeedsub100 =
	{
		QLABEL3("SUB DS", "Dial Speed B", "SUB D S"),  1, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		20, 500, 	/* 2 kHz..50 khz */
		OFFSETOF(struct nvmap, gdialspeedsub100),
		getselector0, nvramoffs0, valueoffs0,
		& gdialspeedsub100,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* WITHENCODER_SUB */

#if defined (ENCDYNAMIC_DEFAULT)
	static uint8_t genc1dynamic = ENCDYNAMIC_DEFAULT;
#else /* defined (ENCDYNAMIC_DEFAULT) */
	static uint8_t genc1dynamic = 1;
#endif /* defined (ENCDYNAMIC_DEFAULT) */

	static const struct paramdefdef xgenc1dynamic =
	{
		QLABEL3("ENC1 DYN", "Main DYN", "ENC1 DYN"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, genc1dynamic),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& genc1dynamic,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#if WITHENCODER_SUB

#if defined (ENCDIVSUB_DEFAULT)
	static uint8_t gencsubdiv = ENCDIVSUB_DEFAULT;	/* во сколько раз уменьшаем разрешение валкодера. */
#else /* defined (ENCDIVSUB_DEFAULT) */
	static uint8_t gencsubdiv = 1;	/* во сколько раз уменьшаем разрешение валкодера. */
#endif /* defined (ENCDIVSUB_DEFAULT) */

#if defined (ENCSUBDYNAMIC_DEFAULT)
	static uint8_t gencsubdynamic = ENCSUBDYNAMIC_DEFAULT;
#else /* defined (ENCSUBDYNAMIC_DEFAULT) */
	static uint8_t gencsubdynamic = 1;
#endif /* defined (ENCSUBDYNAMIC_DEFAULT) */

	static const struct paramdefdef xgencsubdynamic =
	{
		QLABEL3("ENCSUBDYN", "Sub DYN", "ENCSUB DYN"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gencsubdynamic),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gencsubdynamic,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif

#if WITHENCODER2

	#if defined (BOARD_ENCODER2_DIVIDE)
		static uint8_t genc2div = BOARD_ENCODER2_DIVIDE;
	#else /* defined (BOARD_ENCODER2_DIVIDE) */
		static uint8_t genc2div = 2;	/* значение для валкодера PEC16-4220F-n0024 (с трещёткой") */
	#endif /* defined (BOARD_ENCODER2_DIVIDE) */
		static const struct paramdefdef xgenc2div =
		{
			QLABEL3("ENC2 DIV", "Knob FN DIV", "ENC2 DIV"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE,
			1, 128, 	/* /1 ... /128 */
			OFFSETOF(struct nvmap, genc2div),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& genc2div,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
#endif /* WITHENCODER2 */

#endif /* WITHENCODER */

/* переменные, вынесенные из главной функции - определяют текущий тежим рботы
   и частоту настройки
   */

/* параметры диапазона, переключаемые при смене VFO */
#if ! WITHONEATTONEAMP
static uint8_t gpamp;
#endif /* ! WITHONEATTONEAMP */
static uint8_t gatt;
#if WITHANTSELECTRX || WITHANTSELECT1RX
static uint8_t grxantenna;
static uint8_t gantenna;
#elif WITHANTSELECT2
static uint8_t gantennabym;	/* manualy selected antenna */
static uint_fast8_t hffreqswitch = 14; /* выше этой частоты (МГц) выбирается вторая (ВЧ) антенна */
static uint8_t gantmanual;		/* 0 - выбор антенны автоматический */
static uint8_t grxantenna;
#elif WITHANTSELECT
static uint8_t gantenna;
static uint8_t grxantenna;

#else
enum { gantenna = 0 };
enum { grxantenna = 0 };
#endif /* WITHANTSELECT || WITHANTSELECTRX */

static uint_fast8_t gvfosplit [VFOS_COUNT];	// At index 0: RX VFO A or B, at index 1: TX VFO A or B

// Параметры, выставляемые в update board
// кэш установленных параметров.
// На эти параметры ориентируемся при работе кнопками управления, переклбчения фильтров и так далее.
static uint_fast8_t gsubmode;		/* код текущего режима */
static uint_fast8_t gmode;		/* текущий код группы режимов */
#if WITHMENU

static unsigned nvramoffsselector_mode(unsigned * count, unsigned bi)
{
	const uint_fast8_t mode = gmode;
	* count = MODE_COUNT;
	return mode;
}

static nvramaddress_t nvramoffs_mode(nvramaddress_t base, unsigned mode, unsigned bi)
{
	(void) bi;
	ASSERT(bi < 2);
	ASSERT(base != MENUNONVRAM);

	if (base == MENUNONVRAM)
		return MENUNONVRAM;

	//
	// для диапазонов - вычисляем шаг увеличения индекса по массиву хранения в диапазонах
	return base + RMT_TXAUDIO_BASE(mode) - RMT_TXAUDIO_BASE(mode);
}

static ptrdiff_t valueoffs_mode(unsigned mode)
{
	return mode;
}
#endif

#if ! WITHAGCMODENONE
static uint_fast8_t gagcmode;
#endif /* ! WITHAGCMODENONE */

#if WITHMENU


#if WITHIF4DSP
static uint8_t gnoisereducts [MODE_COUNT];	// noise reduction level
static uint8_t gnoisereductvl = 25;	// noise reduction
static const struct paramdefdef xgnoisereductvl =
{
	QLABEL("NR LEVEL"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, NRLEVELMAX,
	OFFSETOF(struct nvmap, gnoisereductvl),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gnoisereductvl,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static const struct paramdefdef xgnoisereduct =
{
	QLABEL3("NR", "NR", "NR"), 0, RJ_ON,	ISTEP1,		/* включение NR */
	ITEM_VALUE,
	0, 1,
	RMT_NR_BASE(0),							/* включение NR */
	nvramoffsselector_mode, nvramoffs_mode, valueoffs_mode,
	NULL,	// uint_fast16_t value pointer
	gnoisereducts,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHIF4DSP */

#if WITHIF4DSP

static dualctl16_t gsquelch = { 0, 0 };	/* squelch level */
static const struct paramdefdef xgsquelch =
{
	QLABEL3("SQUELCH", "Squelech", "SQUELCH"),  0, RJ_UNSIGNED, ISTEP1,		/* squelch level */
	ITEM_VALUE,
	0, SQUELCHMAX,
	OFFSETOF(struct nvmap, gsquelch),	/* уровень сигнала болше которого открывается шумодав */
	getselector0, nvramoffs0, valueoffs0,
	& gsquelch.value,	// uint_fast16_t value pointer
	NULL,	// uint_fast16_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint16_t gsquelchNFM;	/* squelch level for NFM */
static const struct paramdefdef xgsquelchNFM =
{
	QLABEL3("SQLC NFM", "Squelech NFM", "SQUELCHFM"), 0, RJ_UNSIGNED, ISTEP1,		/* squelch level for NFM */
	ITEM_VALUE,
	0, SQUELCHMAX,
	OFFSETOF(struct nvmap, gsquelchNFM),	/* уровень сигнала болше которого открывается шумодав */
	getselector0, nvramoffs0, valueoffs0,
	& gsquelchNFM,	// uint_fast16_t value pointer
	NULL,	// uint_fast_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint8_t ggainnfmrx10 = 30;	/* дополнительное усиление по НЧ в режиме приёма NFM 100..1000% */
static const struct paramdefdef xggainnfmrx10 =
{
	QLABEL3("NFM GAIN", "NFM Gain", "NFM GAIN"),  1, RJ_UNSIGNED, ISTEP1,		/* дополнительное усиление по НЧ в режиме приёма NFM 100..1000% */
	ITEM_VALUE,
	10, 100,
	OFFSETOF(struct nvmap, ggainnfmrx10),	/* дополнительное усиление по НЧ в режиме приёма NFM 100..1000% */
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& ggainnfmrx10,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHIF4DSP */

#if (LO3_SIDE != LOCODE_INVALID) && LO3_FREQADJ	/* подстройка частоты гетеродина через меню. */
	enum { LO2AMIN = 0, LO2AHALF = 15000, LO2AMAX = 2 * LO2AHALF };
	static uint_fast16_t lo3offset = LO2AHALF;
	static int_fast32_t lo3base = (int_fast32_t) ((int_fast64_t) REFERENCE_FREQ * LO3_PLL_N / LO3_PLL_R) - LO2AHALF;
	static int_fast32_t getlo3base(void)
	{
		return lo3base;
	}
#endif	/* (LO3_SIDE != LOCODE_INVALID) && LO3_FREQADJ */

static const struct paramdefdef xgcwpitch10 =
{
	QLABEL3("CW PITCH", "CW Pitch", "CW PITCH"),  2, RJ_UNSIGNED, 	ISTEP1,
	ITEM_VALUE,
	CWPITCHMIN10, CWPITCHMAX10,	// 40, 190,			/* 400 Hz..1900, Hz in 10 Hz steps */
	OFFSETOF(struct nvmap, gcwpitch10),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& gcwpitch10,	// uint_fast8_t value pointer
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if WITHENCODER
	static uint8_t gbigstep = (ENCRES_24 >= ENCRES_DEFAULT);    /* модифицируется через меню. */
	static const struct paramdefdef xgbigstep =
	{
		QLABEL3("BIG STEP", "Big Step", "BIG STEP"), 0, RJ_YES,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gbigstep),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gbigstep,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	static uint8_t genc1pulses = ENCRES_DEFAULT;		/* 5: 128 индекс в таблице разрешений валкодера */
	static const struct paramdefdef xgenc1pulses =
	{
		QLABEL3("ENC1 PPR", "Main PPR", "ENC1 PPR"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, ARRAY_SIZE(encresols) - 1,
		OFFSETOF(struct nvmap, genc1pulses),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& genc1pulses,
		getzerobase, /* складывается со смещением и отображается */
		getvaltextencres, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	static uint8_t gencsubpulses = ENCRES_DEFAULT;		/* 5: 128 индекс в таблице разрешений валкодера */
	static const struct paramdefdef xgencsubpulses =
	{
		QLABEL3("ENCSUB PPR", "Sub PPR", "ENCSUB PPR"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, ARRAY_SIZE(encresols) - 1,
		OFFSETOF(struct nvmap, gencsubpulses),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gencsubpulses,
		getzerobase, /* складывается со смещением и отображается */
		getvaltextencres, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#else

#endif

#if WITHDSPEXTDDC

#if WITHOVFHIDE
	static uint8_t gshowovf = 0;		/* Показ индикатора переполнения АЦП */
#else /* WITHOVFHIDE */
	static uint8_t gshowovf = 1;		/* Показ индикатора переполнения АЦП */
#endif /* WITHOVFHIDE */
	static const struct paramdefdef xgshowovf =
	{
		QLABEL2("SHOW OVF", "ADC OVF Show"), 0, RJ_YES,	ISTEP1,
		ITEM_VALUE,
		0, 1,							/* разрешение или запрет раскраски спектра */
		OFFSETOF(struct nvmap, gshowovf),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gshowovf,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHDSPEXTDDC */

#if WITHLCDBACKLIGHTOFF
	// Имеется управление включением/выключением подсветки дисплея
	static uint_fast8_t dimmmode;
#else /* WITHLCDBACKLIGHTOFF */
	enum { dimmmode = 0 };
#endif /* WITHLCDBACKLIGHTOFF */

static uint8_t gusefast;
static const struct paramdefdef xgusefast =
{
	QLABEL("FAST"), 0, RJ_YES,	ISTEP1,		/* управление режимом валкодера */
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gusefast),	/* управление режимом валкодера */
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gusefast,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if WITHIF4DSP

#if WITHNOTCHONOFF
	static uint8_t gnotchtype;
	static uint8_t gnotch;	// on/off
	static const struct paramdefdef xgnotchtype =
	{
		QLABEL("NOTCH"), 0, RJ_CB,	ISTEP1,		/* управление режимом NOTCH */
		ITEM_VALUE | ITEM_LISTSELECT,
		0, NOTCHMODE_COUNT - 1,
		OFFSETOF(struct nvmap, gnotchtype),							/* управление режимом NOTCH */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gnotchtype,
		getzerobase, /* складывается со смещением и отображается */
		getvaltextnotchmode, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#elif WITHNOTCHFREQ
	static uint8_t gnotchtype;
	static uint8_t gnotch;	// on/off
	static dualctl16_t gnotchfreq = { 1000, 1000 };
	static dualctl16_t gnotchwidth = { 500, 500 };

	static const struct paramdefdef xgnotchtype =
	{
		QLABEL("NOTCH"), 0, RJ_CB,	ISTEP1,		/* управление режимом NOTCH */
		ITEM_VALUE | ITEM_LISTSELECT,
		0, NOTCHMODE_COUNT - 1,
		OFFSETOF(struct nvmap, gnotchtype),							/* управление режимом NOTCH */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gnotchtype,
		getzerobase, /* складывается со смещением и отображается */
		getvaltextnotchmode, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgnotchfreq =
	{
		QLABEL3("NOTCH FRQ", "Notch FREQ", "NOTCH FRQ"),  0, RJ_UNSIGNED, ISTEP50,
		ITEM_VALUE,
		WITHNOTCHFREQMIN, WITHNOTCHFREQMAX,
		OFFSETOF(struct nvmap, gnotchfreq),	/* центральная частота NOTCH */
		getselector0, nvramoffs0, valueoffs0,
		& gnotchfreq.value,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
	};
	static const struct paramdefdef xgnotchwidth =
	{
		QLABEL3("NTCH WDT", "Notch WDT", "NOTCH WDT"),  3, RJ_UNSIGNED, ISTEP50,		/* полоса режекции NOTCH. */
		ITEM_VALUE,
		WITHNOTCHWIDTHMIN, WITHNOTCHWIDTHMAX,
		OFFSETOF(struct nvmap, gnotchwidth),	/* полоса режекции NOTCH */
		getselector0, nvramoffs0, valueoffs0,
		& gnotchwidth.value,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHNOTCHFREQ */

#if WITHNOTCHONOFF || WITHNOTCHFREQ
// включение
static const struct paramdefdef xgnotch =
{
	QLABEL3("NOTCH", "Notch", "NOTCH"), 0, RJ_ON,	ISTEP1,		/* управление режимом NOTCH */
	ITEM_VALUE,
	0, NOTCHMODE_COUNT - 1,
	RMT_NOTCH_BASE,							/* управление режимом NOTCH */
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& gnotch,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */

#endif /* WITHIF4DSP */

#if WITHWARCBANDS
	enum { bandsethamwarc = 1 };	/* WARC HAM radio bands */
#else /* WITHWARCBANDS */
	enum { bandsethamwarc = 0 };	/* WARC HAM radio bands */
#endif /* WITHWARCBANDS */


#if WITHBCBANDS
static uint8_t gbandsetbcast = 0;	/* Broadcast radio bands */
static const struct paramdefdef xgbandsetbcast =
{
	QLABEL3("BAND BC", "Bands BC", "BANDS BC"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gbandsetbcast),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& gbandsetbcast,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#else /* WITHBCBANDS */
enum { gbandsetbcast = 0 };
#endif /* WITHBCBANDS */

static uint8_t bandset11m;
static const struct paramdefdef xgbandset11m =
{
	QLABEL3("BAND 27", "Band 27", "BAND 27"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, bandset11m),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& bandset11m,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if TUNE_6MBAND
static uint8_t bandset6m = 1;	/* используется ли диапазон 6 метров */
static const struct paramdefdef xgbandset6m =
{
	QLABEL3("BAND 50", "Band 50", "BAND 50"), 0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, bandset6m),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& bandset6m,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* TUNE_6MBAND */
#if TUNE_4MBAND
static uint8_t bandset4m = 0;	/* используется ли диапазон 4 метров */
static const struct paramdefdef xgbandset4m =
{
	QLABEL3("BAND 70", "Band 70", "BAND 70"), 0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, bandset4m),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& bandset4m,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* TUNE_4MBAND */
#if TUNE_2MBAND
static uint8_t bandset2m = 1;	/* используется ли диапазон 2 метра */
static const struct paramdefdef xgbandset2m =
{
	QLABEL3("BAND 144", "Band 144", "BAND 144"), 0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, bandset2m),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& bandset2m,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* TUNE_2MBAND */

#if LO1MODE_HYBRID
static uint8_t galignmode;		/* режимы для настройки аппаратной части (0-нормальная работа) */
static const struct paramdefdef xgalignmode = {
	QLABEL("ALIGN MD"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, galignmode),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& galignmode,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* LO1MODE_HYBRID */

#if 1//WITHDEBUG
static uint8_t gforcexvrtr;	/* принудительно включить коммутацию трансвертора */
static const struct paramdefdef xgforcexvrtr = {
	QLABEL("FORCEXVR"), 0, RJ_YES,	ISTEP1,	/* принудительно включить коммутацию трансвертора */
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gforcexvrtr),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gforcexvrtr,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#else
	enum { gforcexvrtr = 0 };
#endif /* WITHDEBUG */

#if WITHUSEAUDIOREC
	#if defined (WITHBBOX) && defined (WITHBBOXREC)
		static uint8_t grecmode = WITHBBOXREC;	/* автоматически начинаем запись на SD CARD при включении */
	#else /* defined (WITHBBOX) && defined (WITHBBOXREC) */
		static uint8_t grecmode;	/* автоматически начинаем запись на SD CARD при включении */
	#endif /* defined (WITHBBOX) && defined (WITHBBOXREC) */
	static const struct paramdefdef xgrecmode =
	{
		QLABEL("SD RECRD"), 0, RJ_ON,	ISTEP1,		/* автоматически начинаем запись на SD CARD при включении */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, grecmode),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& grecmode,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHUSEAUDIOREC */

#if WITHHDMITVHW

static uint8_t ghdmiformat;
/* Видеорежим внешнего HDMI монитора */
static const struct paramdefdef xhdmiformat =
{
	QLABEL3("HDMI FMT", "HDMI Format", "HDMI FMT"), 0, RJ_CB, ISTEP1,
	ITEM_VALUE | ITEM_LISTSELECT,
	0, HDMIFORMATS_count - 1,
	OFFSETOF(struct nvmap, ghdmiformat),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& ghdmiformat,
	getzerobase, /* складывается со смещением и отображается */
	getvaltexthdmiformat, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHHDMITVHW */

#if WITHLWIP

static uint8_t gethdhcpon = 1;
/* Адрес сетевого интерфейса */
static const struct paramdefdef xgethdhcpon =
{
	QLABEL3("DHCP", "DHCP", "DHCP"), 0, RJ_ON, ISTEP1,
	ITEM_VALUE,
	0, HDMIFORMATS_count - 1,
	OFFSETOF(struct nvmap, gethdhcpon),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gethdhcpon,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextethaddr, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static uint8_t gethaddr;
/* Адрес сетевого интерфейса */
static const struct paramdefdef xgethaddr =
{
	QLABEL3("IPADDR", "IP Address", "IP ADDR"), 0, RJ_CB, ISTEP_RO,
	ITEM_VALUE,
	0, HDMIFORMATS_count - 1,
	OFFSETOF(struct nvmap, gethaddr),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gethaddr,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextethaddr, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint8_t gethmask;
/* Адрес сетевого интерфейса */
static const struct paramdefdef xgethmask =
{
	QLABEL3("IPMASK", "IP Mask", "IP MASK"), 0, RJ_CB, ISTEP_RO,
	ITEM_VALUE,
	0, HDMIFORMATS_count - 1,
	OFFSETOF(struct nvmap, gethmask),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gethmask,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextethmask, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint8_t gethgateway;
/* Адрес сетевого интерфейса */
static const struct paramdefdef xgethgateway =
{
	QLABEL3("IP GW", "IP Gateway", "IP GW"), 0, RJ_CB, ISTEP_RO,
	ITEM_VALUE,
	0, HDMIFORMATS_count - 1,
	OFFSETOF(struct nvmap, gethgateway),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gethgateway,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextethgateway, /* getvaltext получить текст значения параметра - see RJ_CB */
};
/* Адрес сетевого интерфейса */
static const struct paramdefdef xgethlinkstate =
{
	QLABEL3("LINK", "Link", "LINK"), 0, RJ_CB, ISTEP_RO,
	ITEM_VALUE | ITEM_NOINITNVRAM,
	0, HDMIFORMATS_count - 1,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextethlinkstate, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static uint8_t gethmacaddr;
/* Адрес сетевого интерфейса */
static const struct paramdefdef xgethmacaddr =
{
	QLABEL3("MACA", "MAC Address", "MACA"), 0, RJ_CB, ISTEP_RO,
	ITEM_VALUE | ITEM_NOINITNVRAM,
	0, HDMIFORMATS_count - 1,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextethmacaddr, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHLWIP */

static unsigned getselector_bandprops(unsigned * count, unsigned bi)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast32_t freq = gdialfreqs [bi];
	const uint_fast8_t b = getfreqband(freq, bandset_no_check);
	* count = HBANDS_COUNT + XBANDS_COUNT;
	return b;
}

static nvramaddress_t nvramoffs_bandprops(nvramaddress_t base, unsigned bp, unsigned bi)
{
	ASSERT(base != MENUNONVRAM);
	ASSERT(bi < 2);

	if (base == MENUNONVRAM)
		return MENUNONVRAM;
	ASSERT(bp < BANDPROPS_COUNT);
	//
	// для диапазонов - вычисляем шаг увеличения индекса по массиву хранения в диапазонах
	#define RMT_BANDPOS(bp) (OFFSETOF(struct nvmap, bandprops [(bp)].otxants))	/* последний диапазон в группе, куда был переход по кнопке диапазона (индекс в bands). */
	return base + RMT_BANDPOS(bp) - RMT_BANDPOS(0);
}

// зависит от выбранной антенны
static nvramaddress_t nvramoffs_bandprops_rxants(nvramaddress_t base, unsigned bp, unsigned bi)
{
	ASSERT(bi < 2);
	ASSERT(base != MENUNONVRAM);

	if (base == MENUNONVRAM)
		return MENUNONVRAM;
	ASSERT(bp < BANDPROPS_COUNT);
	const uint_fast32_t freq = gdialfreqs [bi];
	const uint_fast8_t ant = geteffantenna(freq);
	const uint_fast8_t rxant = geteffrxantenna(freq);
	//
	// для диапазонов - вычисляем шаг увеличения индекса по массиву хранения в диапазонах
	return base + RMT_PAMPBG3_BASE(bp, ant, rxant) - RMT_PAMPBG3_BASE(0, ant, rxant);
}

#if WITHLO1LEVELADJ
	static uint8_t lo1level = WITHLO1LEVELADJINITIAL; //100;	/* уровень (амплитуда) LO1 в процентах */
#endif /* WITHLO1LEVELADJ */

#if defined (WITHDISPLAY_FPS)
	static uint8_t gdisplayfreqsfps = WITHDISPLAY_FPS;
#else /* defined (WITHDISPLAY_FPS) */
	static uint8_t gdisplayfreqsfps = DISPLAY_FPS;
#endif /* defined (WITHDISPLAY_FPS) */
	static const struct paramdefdef xgdisplayfreqsfps =
	{
		QLABEL("FREQ FPS"),  0, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		4, 35,							/* частота обновления показаний частоты от 5 до 35 раз в секунду */
		OFFSETOF(struct nvmap, gdisplayfreqsfps),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gdisplayfreqsfps,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#if defined (WITHDISPLAYSWR_FPS)
	static uint8_t glatchfps = WITHDISPLAYSWR_FPS;	// частота latch
#else /* defined (WITHDISPLAYSWR_FPS) */
	static uint8_t glatchfps = DISPLAYSWR_FPS;	// частота latch
#endif /* defined (WITHDISPLAYSWR_FPS) */
	static const struct paramdefdef xglatchfps =
	{
		QLABEL("BARS FPS"),  0, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		4, 40,							/* частота обновления барграфов от 5 до 40 раз в секунду */
		OFFSETOF(struct nvmap, glatchfps),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& glatchfps,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#if WITHSPECTRUMWF
#if defined (WITHDEFAULTVIEW)		/* стиль отображения спектра и панорамы */
	static uint8_t gviewstyle = WITHDEFAULTVIEW;
#else /* defined (WITHDEFAULTVIEW) */
	static uint8_t gviewstyle = VIEW_COLOR;
#endif /* defined (WITHDEFAULTVIEW) */

#if defined (WITHVIEW_3DSS_MARK)	/* Для VIEW_3DSS - индикация полосы пропускания на спектре */
	static uint8_t gview3dss_mark = WITHVIEW_3DSS_MARK;
#else /* defined (WITHVIEW_3DSS_MARK) */
	static uint8_t gview3dss_mark = 0;
#endif /* defined (WITHVIEW_3DSS_MARK) */
	static const struct paramdefdef xgview3dss_mark =
	{
		QLABEL2("FREQ MRK", "Freq marker"), 0, RJ_YES, ISTEP1,
		ITEM_VALUE,
		0, 1,				/* Для VIEW_3DSS - индикация полосы пропускания на спектре */
		OFFSETOF(struct nvmap, gview3dss_mark),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gview3dss_mark,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	/* складывается со смещением и отображается */
	static int_fast32_t getrfdbbase(void)
	{
		return DBVALOFFSET_BASE;
	}

	static uint8_t gtopdbtx = WITHTOPDBDEFAULTTX;	/* верхний предел FFT для показа в режиме TX */
	static uint8_t gbottomdbtx = WITHBOTTOMDBDEFAULTTX;	/* нижний предел FFT для показа в режиме TX */
	static uint8_t gtopdb = WITHTOPDBDEFAULT;	/* верхний предел FFT */
	static uint8_t gbottomdb = WITHBOTTOMDBDEFAULT;	/* нижний предел FFT */
	static uint8_t gzoomxpow2;		/* степень двойки - состояние растягиваия спектра (уменьшение наблюдаемой полосы частот) */
	static uint8_t gtxloopback = 1;	/* включение спектроанализатора сигнала передачи */
	static uint8_t glvlgridstep = 12;	/* Шаг сетки уровней в децибелах */
	static uint8_t grxbwindicator = 50;	/* 0..100 - насыщнность цвета заполнения "шторки" - индикатор полосы пропускания примника на спкктре. */
	static int_fast16_t gafspeclow = 100;	// нижняя частота отображения спектроанализатора
	static int_fast16_t gafspechigh = 4000;	// верхняя частота отображения спектроанализатора

	static const struct paramdefdef xgtxloopback =
	{
		QLABEL2("SPEC TX", "TX Spectrum"), 0, RJ_YES,	ISTEP1,
		ITEM_VALUE,
		0, 1,							/* разрешение или запрет раскраски спектра */
		OFFSETOF(struct nvmap, gtxloopback),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtxloopback,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xglvlgridstep =
	{
		QLABEL("STEP DB"),  0, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		3, 40,							/* диапазон отображаемых значений (0-отключаем отображение сетки уровней) */
		OFFSETOF(struct nvmap, glvlgridstep),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& glvlgridstep,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgrxbwindicator =
	{
		QLABEL2("RXBW IND", "RX BW Indicator"),  0, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		0, 100,			/* 0..100 - насыщнность цвета заполнения "шторки" - индикатор полосы пропускания примника на спкктре. */
		OFFSETOF(struct nvmap, grxbwindicator),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& grxbwindicator,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#if defined (WITHSPECBETA_DEFAULT)
	static uint8_t gspecbeta100 = WITHSPECBETA_DEFAULT;
#else /* defined (WITHSPECBETA_DEFAULT) */
	static uint8_t gspecbeta100 = 50;	/* beta = 0.1 .. 1.0 */
#endif /* defined (WITHSPECBETA_DEFAULT) */
#if defined (WITHWFLBETA_DEFAULT)
	static uint8_t gwflbeta100 = WITHWFLBETA_DEFAULT;
#else /* defined (WITHWFLBETA_DEFAULT) */
	static uint8_t gwflbeta100 = 50;	/* beta = 0.1 .. 1.0 */
#endif /* defined (WITHWFLBETA_DEFAULT) */
	static const struct paramdefdef xgspecbeta100 =
	{
		QLABEL("BETA PAN"),  2, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		10, 100,							/* beta - парамеры видеофильтра спектра */
		OFFSETOF(struct nvmap, gspecbeta100),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gspecbeta100,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgwflbeta100 =
	{
		QLABEL("BETA WFL"),  2, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		10, 100,							/* beta - парамеры видеофильтра водопада */
		OFFSETOF(struct nvmap, gwflbeta100),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gwflbeta100,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

static const char * const view_types [VIEW_count] =
{
	"LINE",
	"FILL",
	"COLOR",
#if WITHVIEW_3DSS
	"3DSS",
#endif /* WITHVIEW_3DSS */
};

static size_t getvaltextviewstyle(char * buff, size_t count, int_fast32_t value)
{
	/* стиль отображения спектра и панорамы */
	return local_snprintf_P(buff, count, "%s", view_types [value]);
}
/* стиль отображения спектра и панорамы */
static const struct paramdefdef xgviewstyle =
{
	QLABEL3("VIEW STL", "View style", "VIEW STLE"), 0, RJ_CB, ISTEP1,
	ITEM_VALUE | ITEM_LISTSELECT,
	0, VIEW_count - 1,
	OFFSETOF(struct nvmap, gviewstyle),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gviewstyle,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextviewstyle, /* getvaltext получить текст значения параметра - see RJ_CB */
};

/* Часть отведенной под спектр высоты экрана 0..100 */
static uint8_t gspectrumpart = 75;	/* Часть отведенной под спектр высоты экрана 0..100 */
static const struct paramdefdef xgspectrumpart =
{
	QLABEL3("SPEC PRT", "Spectrum part", "SPEC PRT"),  0, RJ_PERCENTS, ISTEP1,
	ITEM_VALUE,
	WITHSPPARTMIN, WITHSPPARTMAX,			/* Часть отведенной под спектр высоты экрана 0..100 */
	OFFSETOF(struct nvmap, gspectrumpart),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gspectrumpart,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};



#if (WITHSWRMTR || WITHSHOWSWRPWR)
#if WITHAFSPECTRE
	static uint8_t gsmetertype = SMETER_TYPE_BARS;
#else
	static uint8_t gsmetertype = SMETER_TYPE_DIAL;	/* выбор внешнего вида прибора - стрелочный или градусник */
#endif /* WITHAFSPECTRE */

static size_t getvaltextsmetertype(char * buff, size_t count, int_fast32_t value)
{
	static const char msg_dial [] = "DIAL";
	static const char msg_bars [] = "BARS";
	return local_snprintf_P(buff, count, "%s", value ? msg_dial : msg_bars);
}

/* выбор внешнего вида прибора - стрелочный или градусник */
static const struct paramdefdef xgsmetertype =
{
	QLABEL3("SMETER", "S-meter Type", "SMETER"), 0, RJ_CB,	ISTEP1,
	ITEM_VALUE | ITEM_LISTSELECT,
	0, SMETER_TYPE_COUNT - 1,
	OFFSETOF(struct nvmap, gsmetertype),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gsmetertype,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextsmetertype, /* getvaltext получить текст значения параметра - see RJ_CB */
};

uint_fast8_t hamradio_get_gsmetertype(void)
{
	return param_val(& xgsmetertype);
}

#endif /* (WITHSWRMTR || WITHSHOWSWRPWR) */

#if WITHSPECTRUMWF && WITHMENU
const char * hamradio_change_view_style(uint_fast8_t v)
{
	if (v)
	{
		if (param_keyclick(& xgviewstyle))
			updateboard();
	}

	return view_types [param_val(& xgviewstyle)];
}

uint_fast8_t hamradio_get_viewstyle(void)
{
	return param_val(& xgviewstyle);
}

void hamradio_settemp_viewstyle(uint_fast8_t v)
{
	ASSERT(v < VIEW_count);
	if (param_setvalue(& xgviewstyle, v))
		updateboard();
}


#endif /* WITHSPECTRUMWF && WITHMENU */

#if WITHSPECTRUMWF

#if BOARD_FFTZOOM_POW2MAX > 0
/* уменьшение отображаемого участка спектра */
static size_t getvaltextspan(char * buff, size_t count, int_fast32_t value)
{
	const int_fast32_t bw = ((int_fast64_t) dsp_get_samplerateuacin_rts() * SPECTRUMWIDTH_MULT / SPECTRUMWIDTH_DENOM) >> value;
	return local_snprintf_P(buff, count, "%" PRIdFAST32 "k", (bw + 500) / 1000);
}
static const struct paramdefdef xgzoomxpow2 =
{
	QLABEL3("SPAN", "SPAN", "SPAN"), 0, RJ_CB,	ISTEP1,
	ITEM_VALUE,
	0, BOARD_FFTZOOM_POW2MAX,							/* уменьшение отображаемого участка спектра */
	OFFSETOF(struct nvmap, bandprops [0].gzoomxpow2),
	getselector_bandprops, nvramoffs_bandprops, valueoffs0,
	NULL,
	& gzoomxpow2,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextspan, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif

/* нижний предел FFT */
static const struct paramdefdef xgtopdb =
{
	QLABEL3("TOP DB", "Top dB", "TOP DB"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	WITHTOPDBMIN, WITHTOPDBMAX,							/* сколько не показывать сверху */
	OFFSETOF(struct nvmap, bandprops [0].gtopdb),
	getselector_bandprops, nvramoffs_bandprops, valueoffs0,
	NULL,
	& gtopdb,
	getrfdbbase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
/* верхний предел FFT */
static const struct paramdefdef xgbottomdb =
{
	QLABEL3("BOTTM DB", "Bottom dB", "BOTTM DB"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	WITHBOTTOMDBMIN, WITHBOTTOMDBMAX,							/* диапазон отображаемых значений */
	OFFSETOF(struct nvmap, bandprops [0].gbottomdb),
	getselector_bandprops, nvramoffs_bandprops, valueoffs0,
	NULL,
	& gbottomdb,
	getrfdbbase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
/* нижний предел FFT для показа в режиме TX */
static const struct paramdefdef xgtopdbtx =
{
	QLABEL3("TOP DB TX", "Top dB TX", "TOP DB TX"),  0, RJ_SIGNED,	ISTEP_RO,
	ITEM_VALUE,
	WITHTOPDBMIN, WITHTOPDBMAX,							/* сколько не показывать сверху */
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gtopdbtx,
	getrfdbbase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
/* верхний предел FFT для показа в режиме TX */
static const struct paramdefdef xgbottomdbtx =
{
	QLABEL3("BOTTM DB TX", "BOTTOM DBTX", "BOTTM DB TX"),  0, RJ_SIGNED,	ISTEP_RO,
	ITEM_VALUE,
	WITHBOTTOMDBMIN, WITHBOTTOMDBMAX,							/* диапазон отображаемых значений */
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gbottomdbtx,
	getrfdbbase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if BOARD_FFTZOOM_POW2MAX > 0
uint_fast8_t hamradio_get_gzoomxpow2(void)
{
	return param_val(& xgzoomxpow2);
}

void hamradio_set_gzoomxpow2(uint_fast8_t v)
{
	if (param_setvalue(& xgzoomxpow2, v))	// Установить значение параметра и сохранить в nvram
		updateboard();
}
#endif

/* значения со знаком */
void hamradio_set_bottomdb(int_fast16_t v)
{
	if (param_setvalue(& xgbottomdb, v))
		updateboard();
}

/* значения со знаком */
void hamradio_set_topdb(int_fast16_t v)
{
	if (param_setvalue(& xgtopdb, v))
		updateboard();
}

static int_fast16_t getadjdb(void)
{
	const int_fast32_t adjdbstep100 = 301;
	const int_fast32_t adjdbs = (param_val(& xgzoomxpow2) * - adjdbstep100) / 100;
	return adjdbs;
}
/* значения со знаком */
int_fast16_t hamradio_get_bottomdb(void)
{
	const int_fast32_t adjdbs = getadjdb();
	return param_val(& xgbottomdb) + adjdbs;
}

/* значения со знаком */
int_fast16_t hamradio_get_topdb(void)
{
	const int_fast32_t adjdbs = getadjdb();
	return param_val(& xgtopdb) + adjdbs;
}

uint8_t hamradio_get_spectrumpart(void)
{
	return param_val(& xgspectrumpart);
}

void hamradio_set_spectrumpart(uint8_t v)
{
	if (param_setvalue(& xgspectrumpart, v))
		updateboard();
}

#endif

#endif /* WITHSPECTRUMWF */
static uint8_t gspecpeakhold01rx = 20;
static const struct paramdefdef xgspecpeakhold01rx =
{
	QLABEL("PHOLD RX"),  1, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	5, 100,							/* beta - парамеры видеофильтра водопада */
	OFFSETOF(struct nvmap, gspecpeakhold01rx),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gspecpeakhold01rx,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static uint8_t gspecpeakhold01tx = 20;
static const struct paramdefdef xgspecpeakhold01tx =
{
	QLABEL("PHOLD TX"),  1, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	5, 100,							/* beta - парамеры видеофильтра водопада */
	OFFSETOF(struct nvmap, gspecpeakhold01tx),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gspecpeakhold01tx,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX

/* управление выбраной антенной (зависит от диапазона) */
static const struct paramdefdef xgantenna =
{
	QLABEL3("ANT", "ANTENNA", "ANTENNA"), 0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, ANTMODE_COUNT - 1,
	OFFSETOF(struct nvmap, bandprops [0].ant),
	getselector_bandprops, nvramoffs_bandprops, valueoffs0,
	NULL,
	& gantenna,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

/* управление приёмной антенной (зависит от диапазона) */
static const struct paramdefdef xgrxantenna =
{
	QLABEL3("RXANT", "RX ANT", "RX ANT"), 0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, RXANTMODE_COUNT - 1,
	OFFSETOF(struct nvmap, bandprops [0].rxant),
	getselector_bandprops, nvramoffs_bandprops, valueoffs0,
	NULL,
	& grxantenna,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /*  WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX */

/* управление аттенюатором (зависит от номера антенны) */
static const struct paramdefdef xgatt =
{
	QLABEL3("RXANT", "RX ANTENNA", "RX ANTENNA"), 0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, ATTMODE_COUNT - 1,
	OFFSETOF(struct nvmap, bandprops [0].orxants [0].att),
	getselector_bandprops, nvramoffs_bandprops_rxants, valueoffs0,
	NULL,
	& gatt,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

/* управление предусилителем (зависит от номера антенны) */
static const struct paramdefdef xgpamp =
{
	QLABEL3("PREAMP", "RX PREAMP", "RX PREAMP"), 0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, PREAMPMODE_COUNT - 1,
	OFFSETOF(struct nvmap, bandprops [0].orxants [0].pamp),
	getselector_bandprops, nvramoffs_bandprops_rxants, valueoffs0,
	NULL,
	& gpamp,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if WITHLCDBACKLIGHT
	#if WITHISBOOTLOADER
		static uint8_t gbglight = WITHLCDBACKLIGHTMIN;
	#elif defined (WITHLCDBACKLIGHTDEF)
		static uint8_t gbglight = WITHLCDBACKLIGHTDEF;
	#else /* WITHISBOOTLOADER */
		static uint8_t gbglight = WITHLCDBACKLIGHTMIN;
	#endif /* WITHISBOOTLOADER */

	static const struct paramdefdef xgbglight =
	{
		QLABEL3("LCD LIGH", "TFT Backlight", "LCD LIGHT"),  0, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		WITHLCDBACKLIGHTMIN, WITHLCDBACKLIGHTMAX,
		OFFSETOF(struct nvmap, gbglight),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gbglight,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* WITHLCDBACKLIGHT */

#if WITHKBDBACKLIGHT
	static uint8_t gkblight /* = 1 */;

	static const struct paramdefdef xgkblight =
	{
		QLABEL3("KBD LIGH", "KBD Backlight", "KBD LIGHT"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gkblight),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gkblight,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* WITHKBDBACKLIGHT */

static uint8_t gshowdbm = 1;	// Отображение уровня сигнала в dBm или S-memter
static const struct paramdefdef xgshowdbm =
{
	QLABEL3("SHOW dBm", "Show dBm", "SHOW DBM"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gshowdbm),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gshowdbm,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#endif /* WITHMENU */

#if WITHAUTOTUNER

enum
{
 KSCH_TOHIGH = 0,
 KSCH_TOLOW,
 //
 KSCH_COUNT
};


#if FULLSET_7L8C
	/* 7 indictors, 8 capacitors */
	#define CMAX	254    //максимальное значение емкости конденсатора контура
	#define CMIN  0      //минимальное значение емкости конденсатора контура
	#define LMAX	127    //максимальное значение индуктивности катушки контура
	#define LMIN  0      //минимальное значение индуктивности катушки контура
#elif FULLSET_8L7C
	/* 8 indictors, 7 capacitors */
	#define CMAX	127    //максимальное значение емкости конденсатора контура
	#define CMIN  0      //минимальное значение емкости конденсатора контура
	#define LMAX	254    //максимальное значение индуктивности катушки контура
	#define LMIN  0      //минимальное значение индуктивности катушки контура
#elif FULLSET7
	/* 7 indictors, 7 capacitors */
	#define CMAX	127    //максимальное значение емкости конденсатора контура
	#define CMIN  0      //минимальное значение емкости конденсатора контура
	#define LMAX	127    //максимальное значение индуктивности катушки контура
	#define LMIN  0      //минимальное значение индуктивности катушки контура
#elif FULLSET8
	/* 8 indictors, 8 capacitors */
	#define CMAX	254    //максимальное значение емкости конденсатора контура
	#define CMIN  0      //минимальное значение емкости конденсатора контура
	#define LMAX	254    //максимальное значение индуктивности катушки контура
	#define LMIN  0      //минимальное значение индуктивности катушки контура
#endif

#endif /* WITHAUTOTUNER */

#if WITHCAT

	static uint8_t gcatbaudrate = 3;	/* 3 is a 9600 */ /* модифицируется через меню. - номер скорости при работе по CAT */
	enum
	{
		BOARD_CATTYPE_KENWOOD,
		BOARD_CATTYPE_YAESU,
		BOARD_CATTYPE_ICOM,
		//
		BOARD_CATTYPE_OFF
	};
	static const struct cattypes_tag
	{
		uint8_t code;
		const char * label;
	} cattypes [] =
	{
#if WITHCAT_KENWOOD
		{	BOARD_CATTYPE_KENWOOD, "KENWOOD", },
#endif /* WITHCAT_KENWOOD */
#if WITHCAT_YAESU
		{	BOARD_CATTYPE_YAESU, "YAESU", },
#endif /* WITHCAT_YAESU */
#if WITHCAT_ICOM
		{	BOARD_CATTYPE_ICOM, "ICOM", },
#endif /* WITHCAT_ICOM */
		{	BOARD_CATTYPE_OFF, "OFF", },
	};
	static size_t getvaltextcattype(char * buff, size_t count, int_fast32_t value)
	{
		return local_snprintf_P(buff, count, "%s", cattypes [value].label);
	}
	static uint8_t gcattype = 0;	/* модифицируется через меню. */
	static const struct paramdefdef xgcattype =
	{
		QLABEL3("CAT TYP", "CAT Type", "CAT TYPE"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, ARRAY_SIZE(cattypes) - 1,
		OFFSETOF(struct nvmap, gcattype),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gcattype,
		getzerobase,
		getvaltextcattype, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#if WITHCAT_ICOM
	static uint8_t gcataddress = 0x78;
	static size_t getvaltexthex(char * buff, size_t count, int_fast32_t value)
	{
		return local_snprintf_P(buff, count, "0x%02X", (unsigned) value);
	}
	static const struct paramdefdef xgcataddress =
	{
		QLABEL3("CAT ADDR", "CAT Address", "CAT ADDR"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE,
		0, 254,
		OFFSETOF(struct nvmap, gcataddress),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gcataddress,
		getzerobase,
		getvaltexthex, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHCAT_ICOM */

	static size_t getvaltextcatspeed(char * buff, size_t count, int_fast32_t value)
	{
		return local_snprintf_P(buff, count, "%u", catbr2int [value] * BRSCALE);
	}
	static const struct paramdefdef xgcatbaudrate =
	{
		QLABEL3("CAT SPD", "CAT Speed", "CAT SPD"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, ARRAY_SIZE(catbr2int) - 1,
		OFFSETOF(struct nvmap, gcatbaudrate),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gcatbaudrate,
		getzerobase,
		getvaltextcatspeed, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	#if WITHCAT_MUX

		static const struct catmuxmode_tag
		{
			uint8_t code;
			const char * label;
		} catmuxmodes [] =
		{
			{	BOARD_CATMUX_USBCDC, "USB", },
		#if WITHUSEUSBBT
			{	BOARD_CATMUX_BTSPP, "BT", },
		#endif /* WITHUSEUSBBT */
			{	BOARD_CATMUX_DIN8, "DIN8", },
		};

		#if WITHCAT_MUX
		static size_t getvaltextcatmux(char * buff, size_t count, int_fast32_t value)
		{
			return local_snprintf_P(buff, count, "%s", catmuxmodes [value].label);
		}
		#endif /* WITHCAT_MUX */

		static uint8_t gcatmux;
		static const struct paramdefdef xgcatmux =
		{
			QLABEL3("CAT SEL", "CAT Port", "CAT SEL"), 0, RJ_CB,	ISTEP1,
			ITEM_VALUE | ITEM_LISTSELECT,
			0, ARRAY_SIZE(catmuxmodes) - 1,
			OFFSETOF(struct nvmap, gcatmux),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gcatmux,
			getzerobase,
			getvaltextcatmux, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		static uint_fast8_t findcatmux(uint_fast8_t old, uint_fast8_t code)
		{
			uint_fast8_t i;
			for (i = 0; i < ARRAY_SIZE(catmuxmodes); ++ i)
			{
				if (catmuxmodes [i].code == code)
					return i;
			}
			return old;
		}

		enum { nopttsig = BOARD_CATSIG_NONE };
		enum { nokeysig = BOARD_CATSIG_NONE };
	#elif WITHCAT_CDC
		#if LCDMODE_DUMMY || ! WITHKEYBOARD
			enum { nopttsig = BOARD_CATSIG_NONE /*BOARD_CATSIG_SER1_DTR */};		// устройство без органов управления и индикации
			enum { nokeysig = BOARD_CATSIG_NONE };		// устройство без органов управления и индикации
		#else /* LCDMODE_DUMMY || ! WITHKEYBOARD */
			enum { nopttsig = BOARD_CATSIG_NONE };
			enum { nokeysig = BOARD_CATSIG_NONE };
		#endif /* LCDMODE_DUMMY || ! WITHKEYBOARD */
	#else /* WITHCAT_CDC */
		enum { nopttsig = BOARD_CATSIG_NONE };
		enum { nokeysig = BOARD_CATSIG_NONE };
	#endif /* WITHCAT_CDC */

	static const char catsiglabels [BOARD_CATSIG_count] [9] =
	{
		"NONE",
		"SER1 DTR",
		"SER1 RTS",
	#if WITHUSBHW && WITHUSBCDCACM && WITHUSBCDCACM_N > 1
		"SER2 DTR",
		"SER2 RTS",
	#endif /* WITHUSBHW && WITHUSBCDCACM && WITHUSBCDCACM_N > 1 */
	};

	static size_t getvaltextcatsig(char * buff, size_t count, int_fast32_t value)
	{
		return local_snprintf_P(buff, count, "%s", catsiglabels [value]);
	}

#if WITHTX
	static uint8_t catsigptt = nopttsig;	/* Выбраный сигнал для перехода на передачу по CAT */
	static const struct paramdefdef xcatsigptt =
	{
		QLABEL("CAT PTT"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, BOARD_CATSIG_count - 1,
		OFFSETOF(struct nvmap, catsigptt),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& catsigptt,
		getzerobase,
		getvaltextcatsig, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHTX */
	static uint8_t catsigkey = nokeysig;	/* Выбраный сигнал для манипуляции по CAT */
	static const struct paramdefdef xcatsigkey =
	{
		QLABEL("CAT KEY"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, BOARD_CATSIG_count - 1,
		OFFSETOF(struct nvmap, catsigkey),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& catsigkey,
		getzerobase,
		getvaltextcatsig, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* WITHCAT */

#if WITHIF4DSP

#if defined WITHAFGAINDEFAULT
	static dualctl16_t afgain1 = { WITHAFGAINDEFAULT, WITHAFGAINDEFAULT };
	static dualctl16_t afgain2 = { WITHAFGAINDEFAULT, WITHAFGAINDEFAULT };
#elif defined WITHPOTAFGAIN
	static dualctl16_t afgain1 = { BOARD_AFGAIN_MIN, BOARD_AFGAIN_MIN };	// Усиление НЧ на максимуме
	static dualctl16_t afgain2 = { BOARD_AFGAIN_MIN, BOARD_AFGAIN_MIN };	// Усиление НЧ на максимуме
#else
	static dualctl16_t afgain1 = { BOARD_AFGAIN_MAX, BOARD_AFGAIN_MAX };	// Усиление НЧ на максимуме
	static dualctl16_t afgain2 = { BOARD_AFGAIN_MAX, BOARD_AFGAIN_MAX };	// Усиление НЧ на максимуме
#endif /* defined WITHAFGAINDEFAULT */
	// Громкость в процентах
	static const struct paramdefdef xafgain1 =
	{
		QLABEL4("VOL_A", "Volume A", "VOL_A", "AF_A:"), 0, RJ_PERCENTS, ISTEP1,
		ITEM_VALUE,
		BOARD_AFGAIN_MIN, BOARD_AFGAIN_MAX, 					// Громкость в процентах
#if WITHPOTAFGAIN
		MENUNONVRAM,
#else /* WITHPOTAFGAIN */
		OFFSETOF(struct nvmap, afgain1),
#endif /* WITHPOTAFGAIN */
		getselector0, nvramoffs0, valueoffs0,
		& afgain1.value,	/* переменная, которую подстраиваем  - если она 16 бит*/
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	// Громкость в процентах
	static const struct paramdefdef xafgain2 =
	{
		QLABEL4("VOL_B", "Volume B", "VOL_B", "AF_B:"), 0, RJ_PERCENTS, ISTEP1,
		ITEM_VALUE,
		BOARD_AFGAIN_MIN, BOARD_AFGAIN_MAX, 					// Громкость в процентах
#if WITHPOTAFGAIN
		MENUNONVRAM,
#else /* WITHPOTAFGAIN */
		OFFSETOF(struct nvmap, afgain2),
#endif /* WITHPOTAFGAIN */
		getselector0, nvramoffs0, valueoffs0,
		& afgain2.value,	/* переменная, которую подстраиваем  - если она 16 бит*/
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	// "баданс" аудио
	#define	BOARD_AFBALANCE_MIDDLE	12
	static dualctl8_t afbalance1 = { BOARD_AFBALANCE_MIDDLE, BOARD_AFBALANCE_MIDDLE };
	static int_fast32_t getafbalancebase(void)
	{
		return - BOARD_AFBALANCE_MIDDLE;
	}
	static const struct paramdefdef xafbalance1 =
	{
		QLABEL4("Balance", "Balance", "Balance", "BAL:"), 0, RJ_SIGNED, ISTEP1,
		ITEM_VALUE,
		0, 2 * BOARD_AFBALANCE_MIDDLE,
#if WITHPOTAFGAIN
		MENUNONVRAM,
#else /* WITHPOTAFGAIN */
		OFFSETOF(struct nvmap, afbalance1),
#endif /* WITHPOTAFGAIN */
		getselector0, nvramoffs0, valueoffs0,
		NULL,	/* переменная, которую подстраиваем  - если она 16 бит*/
		& afbalance1.value,
		getafbalancebase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};


	// код полосы пропускания
	static size_t getvaltextrxbw(char * buff, size_t count, int_fast32_t value)
	{
		return local_snprintf_P(buff, count, "%d", (int) value);
	}
	static uint16_t grxbwadj;
	static const struct paramdefdef xgrxbwadj =
	{
		QLABEL3("RX BW", "RX BW", "RX BW"), 0, RJ_CB, ISTEP1,
		ITEM_VALUE,
		0, 3, 					// Громкость в процентах
#if WITHPOTAFGAIN
		MENUNONVRAM,
#else /* WITHPOTAFGAIN */
		OFFSETOF(struct nvmap, grxbwadj),
#endif /* WITHPOTAFGAIN */
		getselector0, nvramoffs0, valueoffs0,
		& grxbwadj,	/* переменная, которую подстраиваем  - если она 16 бит*/
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		getvaltextrxbw, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	// при переборе полос пропускания через поворот валкодера
	static int switchbwdelta(const void * ctx, int delta)
	{
		const uint_fast8_t bwseti = mdt [gmode].bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме
		const struct paramdefdef xgbwi =
		{
			QLABEL(""), 0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE,
			0, bwsetsc [bwseti].last, 					// Громкость в процентах
			RMT_BWSETPOS_BASE(bwseti),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& bwsetpos [bwseti],	/* переменная, которую подстраиваем  - если она 16 бит*/
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		ASSERT(bwsetsc [bwseti].last < BWSET_WIDTHS);
		if (param_rotate(& xgbwi, delta))
		{
			updateboard();
			return 1;
		}
		return 0;
	}

	// при переборе полос пропускания через поворот валкодера
	static int getlabelswitchbw(const void * ctx, char * buff, size_t count)
	{
		const uint_fast8_t bwseti = mdt [gmode].bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме

		ASSERT(bwsetsc [bwseti].last < BWSET_WIDTHS);

		int n = 0;

		n += local_snprintf_P(buff + n, count - n, "BW:%s", bwsetsc [bwseti].labels [bwsetpos[bwseti]]);

		return n;
}

	static dualctl16_t rfgain1 = { BOARD_IFGAIN_MAX, BOARD_IFGAIN_MAX };	// Усиление ПЧ на максимуме
	// Усиление ПЧ/ВЧ в процентах
	static const struct paramdefdef xrfgain1 =
	{
		QLABEL4("RF GAIN", "RF Gain", "RF GAIN", "RF:"), 0, RJ_PERCENTS, ISTEP1,
		ITEM_VALUE,
		BOARD_IFGAIN_MIN, BOARD_IFGAIN_MAX, 					// Усиление ПЧ/ВЧ в процентах
#if WITHPOTIFGAIN
		MENUNONVRAM,
#else /* WITHPOTIFGAIN */
		OFFSETOF(struct nvmap, rfgain1),
#endif /* WITHPOTIFGAIN */
		getselector0, nvramoffs0, valueoffs0,
		& rfgain1.value,	/* переменная, которую подстраиваем  - если она 16 бит*/
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	static dualctl8_t agcfence1 = { BOARD_AGCFENCE_DEFAULT, BOARD_AGCFENCE_DEFAULT };	// Усиление ПЧ на максимуме
	// Точка перегиба характеристики АРУ
	static const struct paramdefdef xagcfence1 =
	{
		QLABEL3("AGC FENCE", "AGC Fence", "AGC FENCE"),  0, RJ_SIGNED, ISTEP3,
		ITEM_VALUE,
		BOARD_AGCFENCE_MIN, BOARD_AGCFENCE_MAX, 					// Усиление ПЧ/ВЧ в процентах
#if WITHPOTIFGAIN
		MENUNONVRAM,
#else /* WITHPOTIFGAIN */
		OFFSETOF(struct nvmap, agcfence1),
#endif /* WITHPOTIFGAIN */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& agcfence1.value,	/* переменная, которую подстраиваем  - если она 8 бит*/
		getagcfencebase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint8_t agcfenceenable;
	static const struct paramdefdef xagcfenceenable =
	{
		QLABEL3("AGC MARKER", "AGC marker", "AGC MARKER"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1, 					// отображение маркера уровня
		OFFSETOF(struct nvmap, agcfenceenable),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& agcfenceenable,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint16_t glineamp = WITHLINEINGAINMAX;	// усиление с LINE IN
	/* подстройка усиления с линейного входа через меню. */
	static const struct paramdefdef xglineamp =
	{
		QLABEL3("LINE LVL", "LINE Level", "LINE LVL"),  0, RJ_UNSIGNED, ISTEP1,		/* подстройка усиления с линейного входа через меню. */
		ITEM_VALUE,
		WITHLINEINGAINMIN, WITHLINEINGAINMAX,
		OFFSETOF(struct nvmap, glineamp),	/* усиление с линейного входа */
		getselector0, nvramoffs0, valueoffs0,
		& glineamp,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#ifdef WITHMIKEBOOSTDEF
	static uint8_t gmikeboost20db = WITHMIKEBOOSTDEF;	// предусилитель микрофона
#else /* WITHMIKEBOOSTDEF */
	static uint8_t gmikeboost20db;	// предусилитель микрофона
#endif /* WITHMIKEBOOSTDEF */
	static const struct paramdefdef xgmikeboost20db =
	{
		QLABEL2("MICBOOST", "Mike boost"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1, 					// предусилитель сигнала с микрофона
		OFFSETOF(struct nvmap, gmikeboost20db),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gmikeboost20db,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};


	static uint8_t gtxaudio [MODE_COUNT];
	static const struct paramdefdef xgmike_ssb =
	{
		QLABEL3("MIC SSB", "Mike SSB", "MIC SSB"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,	/* значение этого пункта не используется при начальной инициализации NVRAM */
		0, TXAUDIOSRC_COUNT - 1, 					// при SSB/AM/FM передача с тестовых источников
		RMT_TXAUDIOINDEX_BASE(MODE_SSB),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtxaudio [MODE_SSB],
		getzerobase, /* складывается со смещением и отображается */
		getvaltexttxaudio, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmike_dig =
	{
		QLABEL3("MIC DIG", "Mike DIG", "MIC DIG"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,	/* значение этого пункта не используется при начальной инициализации NVRAM */
		0, TXAUDIOSRC_COUNT - 1, 					// при SSB/AM/FM передача с тестовых источников
		RMT_TXAUDIOINDEX_BASE(MODE_DIGI),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtxaudio [MODE_DIGI],
		getzerobase, /* складывается со смещением и отображается */
		getvaltexttxaudio, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmike_am =
	{
		QLABEL3("MIC AM", "Mike AM", "MIC AM"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,	/* значение этого пункта не используется при начальной инициализации NVRAM */
		0, TXAUDIOSRC_COUNT - 1, 					// при SSB/AM/FM передача с тестовых источников
		RMT_TXAUDIOINDEX_BASE(MODE_AM),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtxaudio [MODE_AM],
		getzerobase, /* складывается со смещением и отображается */
		getvaltexttxaudio, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmike_fm =
	{
		QLABEL3("MIC FM", "Mike FM", "MIC FM"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,	/* значение этого пункта не используется при начальной инициализации NVRAM */
		0, TXAUDIOSRC_COUNT - 1, 					// при SSB/AM/FM передача с тестовых источников
		RMT_TXAUDIOINDEX_BASE(MODE_NFM),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtxaudio [MODE_NFM],
		getzerobase, /* складывается со смещением и отображается */
		getvaltexttxaudio, /* getvaltext получить текст значения параметра - see RJ_CB */
	};


	uint8_t gamikeagc [NMICPROFILES];	/* Включение программной АРУ перед модулятором */
	uint8_t gamikehcompressor [NMICPROFILES];	/* Включение компрессора */
	uint8_t gamikeagcgain [NMICPROFILES];	/* Максимальное усидение АРУ микрофона */
	uint8_t gamikehclip [NMICPROFILES];		/* Ограничитель */
#if WITHREVERB
	uint8_t gareverb [NMICPROFILES];		/* ревербератор */
	uint8_t gareverbdelay [NMICPROFILES];		/* ревербератор - задержка (ms) */
	uint8_t gareverbloss [NMICPROFILES];		/* ревербератор - ослабление на возврате */
#endif /* WITHREVERB */

	// заполнение параметров по умолчанию для профилей обработки микрофона
	static void mkpsvals_fill(void)
	{
		unsigned i;
		for (i = 0; i < NMICPROFILES; ++ i)
		{
			//
			gamikeagc [i] = 1;	/* Включение программной АРУ перед модулятором */
			gamikehcompressor [i] = 0;	/* Включение компрессора */
			gamikeagcgain [i] = 30;	/* Максимальное усидение АРУ микрофона */
		#if WITHNOAUDIPROC
			gamikehclip [i] = 0;		/* Ограничитель (0 - не действует, 90 – ограничение наступает на 10 процентах от полной амплитуды) */
		#else /* WITHNOAUDIPROC */
			gamikehclip [i] = 35;		/* Ограничитель */
		#endif /* WITHNOAUDIPROC */
		#if WITHREVERB
			gareverb [i] = 0;		/* ревербератор */
			gareverbdelay [i] = 5;		/* ревербератор - задержка (ms) */
			gareverbloss [i] = WITHREVERBLOSSDEF;		/* ревербератор - ослабление на возврате */
		#endif /* WITHREVERB */

		}
	}

	static size_t getvaltextmikeprofile(char * buff, size_t count, int_fast32_t value)
	{
		return local_snprintf_P(buff, count, "%s", mikprofiles [value]);
	}

	static uint8_t gmikeprofile;	// выбраный профиль микрофона

	// доступ к паарметрам микрофона по профилю
	static unsigned getselector_mkpi(unsigned * count, unsigned bi)
	{
		* count = NMICPROFILES;
		return gmikeprofile;
	}

	static nvramaddress_t nvramoffs_mkpi(nvramaddress_t base, unsigned mkpi, unsigned bi)
	{
		(void) bi;

		if (base == MENUNONVRAM)
			return MENUNONVRAM;

		//
		// для диапазонов - вычисляем шаг увеличения индекса по массиву хранения в диапазонах
		return base + OFFSETOF(struct nvmap, mkps [(mkpi)].mikeagc) - OFFSETOF(struct nvmap, mkps [(0)].mikeagc);
	}

	static ptrdiff_t valueoffs_mkpi(unsigned mkpi)
	{
		return mkpi;
	}

	static const struct paramdefdef xgmikeprofile =
	{
		QLABEL3("MICPROF", "Mike PROFILE", "MIC PROF"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_SELECTOR | ITEM_LISTSELECT,
		0, NMICPROFILES - 1, 					// выбраный профиль микрофона
		OFFSETOF(struct nvmap, gmikeprofile),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gmikeprofile,
		getzerobase, /* складывается со смещением и отображается */
		getvaltextmikeprofile, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmikeagc =
	{
		QLABEL3("MIC AGC", "Mike AGC", "MIC AGC"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE | ITEM_SUBGROUP,
		0, 1, 					/* Включение программной АРУ перед модулятором */
		OFFSETOF(struct nvmap, mkps [(0)].mikeagc),
		getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
		NULL,
		gamikeagc,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmikehcompressor =
	{
		QLABEL3("MIC COMP", "Mike Comp", "MIC COMP"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE | ITEM_SUBGROUP,
		0, 1, 					/* Включение программной АРУ перед модулятором */
		OFFSETOF(struct nvmap, mkps [(0)].mikehcompressor),
		getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
		NULL,
		gamikehcompressor,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	static const struct paramdefdef xgmikeagcgain =
	{
		QLABEL("MICAGCGN"),  0, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE | ITEM_SUBGROUP,
		WITHMIKEAGCMIN, WITHMIKEAGCMAX, 	/* максимальное усиление АРУ микрофона в дБ */
		OFFSETOF(struct nvmap, mkps [(0)].mikeagcgain),
		getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
		NULL,
		gamikeagcgain,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmikehclip =
	{
		QLABEL3("MIC CLIP", "Mike CLIP", "MIKE CLIP"),  0, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE | ITEM_SUBGROUP,
		0, 90, 					/* Ограничение */
		OFFSETOF(struct nvmap, mkps [(0)].mikehclip),
		getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
		NULL,
		gamikehclip,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	#if WITHCOMPRESSOR
		static uint_fast8_t gcompressor_attack = 30;
		static uint_fast8_t gcompressor_release = 20;
		static uint_fast8_t gcompressor_hold = 10;
		static uint_fast8_t gcompressor_gain = 6;
		static uint_fast8_t gcompressor_threshold = 20;

		static const struct paramdefdef xgcompressor_attack =
		{
			QLABEL("COMP ATK"),  0, RJ_UNSIGNED, ISTEP5,
			ITEM_VALUE,
			WITHCOMPATTACKMIN, WITHCOMPATTACKMAX,
			OFFSETOF(struct nvmap, gcompressor_attack),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gcompressor_attack,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgcompressor_release =
		{
			QLABEL("COMP RLS"),  0, RJ_UNSIGNED, ISTEP5,
			ITEM_VALUE,
			WITHCOMPRELEASEMIN, WITHCOMPRELEASEMAX,
			OFFSETOF(struct nvmap, gcompressor_release),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gcompressor_release,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgcompressor_hold =
		{
			QLABEL("COMP HLD"),  0, RJ_UNSIGNED, ISTEP5,
			ITEM_VALUE,
			WITHCOMPHOLDMIN, WITHCOMPHOLDMAX,
			OFFSETOF(struct nvmap, gcompressor_hold),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gcompressor_hold,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgcompressor_gain =
		{
			QLABEL("COMP GN"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE,
			WITHCOMPGAINMIN, WITHCOMPGAINMAX,
			OFFSETOF(struct nvmap, gcompressor_gain),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gcompressor_gain,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgcompressor_threshold =
		{
			QLABEL("COMP TH"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE,
			WITHCOMPTHRESHOLDMIN, WITHCOMPTHRESHOLDMAX,
			OFFSETOF(struct nvmap, gcompressor_threshold),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gcompressor_threshold,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#endif /* WITHCOMPRESSOR */

	#if WITHREVERB
		static const struct paramdefdef xgreverb =
		{
			QLABEL2("REVERB", "Reverberator"), 0, RJ_ON,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, 1, 					/* ревербератор */
			OFFSETOF(struct nvmap, mkps [(0)].reverb),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			gareverb,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgreverbdelay =
		{
			QLABEL2("RVB TIME", "Reverb Delay"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			WITHREVERBDELAYMIN, WITHREVERBDELAYMAX, 					/* ревербератор - задержка */
			OFFSETOF(struct nvmap, mkps [(0)].reverbdelay),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			gareverbdelay,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgreverbloss =
		{
			QLABEL2("RVB LOSS", "Reverb Loss"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			WITHREVERBLOSSMIN, WITHREVERBLOSSMAX, 					/* ревербератор - ослабление на возврате */
			OFFSETOF(struct nvmap, mkps [(0)].reverbloss),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			gareverbloss,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#endif /* WITHREVERB */

	/* передача звука с USB вместо обычного источника (и без обработки) */
	static uint8_t gdatamode;	/* передача звука с USB вместо обычного источника */
	static const struct paramdefdef xgdatamode =
	{
		QLABEL3("DATA MDE", "DATA MODE", "DATA MODE"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gdatamode),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gdatamode,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	uint_fast8_t hamradio_get_datamode(void) { return param_val(& xgdatamode); }

	#if WITHUSBHW && WITHUSBUAC
		/* совместимость VID/PID для работы с программой FT8CN */
		static uint8_t	gusb_ft8cn;	/* совместимость VID/PID для работы с программой FT8CN */
		static const struct paramdefdef xgusb_ft8cn =
		{
			QLABEL3("FT8CN", "FT8CN compat", "FT8CN"), 0, RJ_YES,	ISTEP1,
			ITEM_VALUE,
			0, 1, 					/* совместимость VID/PID для работы с программой FT8CN */
			OFFSETOF(struct nvmap, gusb_ft8cn),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gusb_ft8cn,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		uint_fast8_t hamradio_get_ft8cn(void) { return param_val(& xgusb_ft8cn); }
		/* автоматическое изменение источника при появлении звука со стороны компьютера */
		static uint8_t gdatatx;	/* автоматическое изменение источника при появлении звука со стороны компьютера */
		static const struct paramdefdef xgdatatx =
		{
			QLABEL3("USB DATA", "USB Data", "USB DATA"), 0, RJ_ON,	ISTEP1,		/* автоматическое изменение источника при появлении звука со стороны компьютера */
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, gdatatx),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gdatatx,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#if WITHUACPLAYER && WITHDEBUG
			static uint8_t guacplayer = 1;	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
	#else /* WITHUACPLAYER && WITHDEBUG */
			static uint8_t guacplayer = 0;	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
	#endif /* WITHUACPLAYER && WITHDEBUG */
		/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
		static const struct paramdefdef xguacplayer =
		{
			QLABEL3("PLAY USB", "Play USB", "PLAY USB"), 0, RJ_YES,	ISTEP1,
			ITEM_VALUE,
			0, 1, 					/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
			OFFSETOF(struct nvmap, guacplayer),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& guacplayer,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
		static uint8_t gbtaudioplayer = 0;
		static const struct paramdefdef xgbtaudioplayer =
		{
			QLABEL3("PLAY BT", "Play BT", "PLAY BT"), 0, RJ_YES,	ISTEP1,
			ITEM_VALUE,
			0, 1, 					/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
			OFFSETOF(struct nvmap, gbtaudioplayer),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gbtaudioplayer,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		/* USB в режиме HS (480 мегабит) */
#if WITHUSBDEV_HSDESC
		static uint8_t gusb_hs = 1;	/* Использование USB HS dvtcn USB FS */
#else /* WITHUSBDEV_HSDESC */
		static uint8_t gusb_hs = 0;	/* Использование USB HS dvtcn USB FS */
#endif /* WITHUSBDEV_HSDESC */
		static const struct paramdefdef xgusb_hs =
		{
			QLABEL("HS USB"), 0, RJ_YES,	ISTEP1,
			ITEM_VALUE,
			0, 1, 					/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
			OFFSETOF(struct nvmap, gusb_hs),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gusb_hs,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#if WITHRTS96 || WITHRTS192
		/* Поменять местами I и Q сэмплы в потоке RTS96 */
		static uint8_t gswapiq;	/* Поменять местами I и Q сэмплы в потоке RTS96 */
		static const struct paramdefdef xgswapiq =
		{
			QLABEL3("SWAP I/Q", "Swap I/Q", "SWAP I/Q"), 0, RJ_YES,	ISTEP1,
			ITEM_VALUE,
			0, 1, 					/* Поменять местами I и Q сэмплы в потоке RTS96 */
			OFFSETOF(struct nvmap, gswapiq),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gswapiq,
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#endif /* WITHRTS96 || WITHRTS192 */
	#else /* WITHUSBHW && WITHUSBUAC */
		enum { guacplayer = 0 };
		enum { gusb_hs = 0 };
		uint_fast8_t hamradio_get_ft8cn(void) { return 0; }
	#endif /* WITHUSBHW && WITHUSBUAC */
		static uint8_t gmikeequalizer [NMICPROFILES];	// включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)
		// включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)
		static const struct paramdefdef xgmikeequalizer =
		{
			QLABEL("MIC EQUA"), 0, RJ_ON,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, 1,
			OFFSETOF(struct nvmap, mkps [(0)].equalizer),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizer [0],	// 8-bit value
			getzerobase, /* складывается со смещением и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		//	• НЧ-блок: 100 Гц, 200 Гц, 300 Гц
		//	• СЧ-блок: 600 Гц, 1000 Гц (1 кГц), 1400 Гц
		//	• ВЧ-блок: 1900 Гц, 2400 Гц, 2900 Гц, 3400 Гц (последняя полоса работает, только если включена расширенная передача ESSB).
		static uint8_t gmikeequalizerparams [BOARD_AFPROC_BANDS] [NMICPROFILES];
		static void gmikeequalizerparams_fill(void)
		{
			static const uint8_t tparams [BOARD_AFPROC_BANDS] =
			{
				- 12 + EQUALIZERBASE, - 12 + EQUALIZERBASE, + 0 + EQUALIZERBASE, + 0 + EQUALIZERBASE, + 0 + EQUALIZERBASE,
				+ 0 + EQUALIZERBASE, + 0 + EQUALIZERBASE, + 0 + EQUALIZERBASE, + 0 + EQUALIZERBASE, + 0 + EQUALIZERBASE,
			};
			unsigned profile;
			for (profile = 0; profile < NMICPROFILES; ++ profile)
			{
				unsigned band;
				for (band = 0; band < BOARD_AFPROC_BANDS; ++ band)
				{
					gmikeequalizerparams [band] [profile] = tparams [band];
				}
			}
		}
		static int_fast32_t getequalizerbase(void)
		{
			return - EQUALIZERBASE;
		}
		//	• НЧ-блок: 100 Гц, 200 Гц, 300 Гц
		//	• СЧ-блок: 600 Гц, 1000 Гц (1 кГц), 1400 Гц
		//	• ВЧ-блок: 1900 Гц, 2400 Гц, 2900 Гц, 3400 Гц (последняя полоса работает, только если включена расширенная передача ESSB).
		static const struct paramdefdef xgmikeequalizer_param0 =
		{
			QLABEL3("BAND .10", "Band .10", "BAND .10"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [0]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [0] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param1 =
		{
			QLABEL3("BAND .20", "Band .20", "BAND .20"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [1]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [1] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param2 =
		{
			QLABEL3("BAND .30", "Band .30", "BAND .30"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [2]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [2] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param3 =
		{
			QLABEL3("BAND .60", "Band .60", "BAND .60"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [3]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [3] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param4 =
		{
			QLABEL3("BAND 1.0", "Band 1.0", "BAND 1.0"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [4]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [4] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param5 =
		{
			QLABEL3("BAND 1.4", "Band 1.4", "BAND 1.4"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [5]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [5] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param6 =
		{
			QLABEL3("BAND 1.9", "Band 1.9", "BAND 1.9"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [6]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [6] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param7 =
		{
			QLABEL3("BAND 2.4", "Band 2.4", "BAND 2.4"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [7]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [7] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param8 =
		{
			QLABEL3("BAND 2.9", "Band 2.9", "BAND 2.9"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [8]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [8] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xgmikeequalizer_param9 =
		{
			QLABEL3("BAND 3.4", "Band 3.4", "BAND 3.4"),  0, RJ_SIGNED,	ISTEP1,
			ITEM_VALUE | ITEM_SUBGROUP,
			0, EQUALIZERBASE * 2,	// -12..+12
			OFFSETOF(struct nvmap, mkps [(0)].equalizerparams [9]),
			getselector_mkpi, nvramoffs_mkpi, valueoffs_mkpi,
			NULL,
			& gmikeequalizerparams [9] [0],
			getequalizerbase, /* складывается с -12 и отображается */
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		static const struct paramdefdef * const xgtxeqs [BOARD_AFPROC_BANDS] =
		{
				& xgmikeequalizer_param0, & xgmikeequalizer_param1, & xgmikeequalizer_param2,
				& xgmikeequalizer_param3, & xgmikeequalizer_param4, & xgmikeequalizer_param5,
				& xgmikeequalizer_param6, & xgmikeequalizer_param7, & xgmikeequalizer_param8,
				& xgmikeequalizer_param9,
		};
		static void board_set_mikeequalparams(void)
		{
			const int_fast32_t profile = param_val(& xgmikeprofile);
			unsigned band;
			for (band = 0; band < BOARD_AFPROC_BANDS; ++ band)
			{
				board_set_mikeequalparam(band, param_val(xgtxeqs [band]));
			}
		}

		// поскольку в GUI используются "сырые" значения - смещение на EQUALIZERBASE
		int hamradio_get_af_equalizer_gain_tx(int band)
		{
			if (band < BOARD_AFPROC_BANDS)
				return param_val(xgtxeqs [band]) + EQUALIZERBASE;
			return 0;
		}
		// поскольку в GUI используются "сырые" значения - смещение на EQUALIZERBASE
		void hamradio_set_af_equalizer_gain_tx(int band, int v)
		{
			if (band < BOARD_AFPROC_BANDS)
			{
				if (param_setvalue(xgtxeqs [band], v - EQUALIZERBASE))
					updateboard();
			}
		}
		int hamradio_get_af_equalizer_base(void)
		{
			return EQUALIZERBASE;
		}
		int hamradio_get_eqalizer_tx(void)
		{
			return param_val(& xgmikeequalizer);
		}
		void hamradio_set_eqalizer_tx(int state)
		{
			if (param_setvalue(& xgmikeequalizer, state))
				updateboard();
		}
#else
		uint_fast8_t hamradio_get_ft8cn(void) { return 0; }

#endif /* WITHIF4DSP */



#if WITHAUTOTUNER
	static uint16_t tunercap;// = (CMAX - CMIN) / 2 + CMIN;
	static uint16_t tunerind;// = (LMAX - LMIN) / 2 + LMIN;
	static uint8_t tunertype;
	static uint8_t tunerwork;	/* начинаем работу с выключенным тюнером */
	static uint8_t gtunerdelay = 25;
	static uint16_t mlaparamc;
#if WITHAUTOTUNER_N7DDCALGO
	static uint8_t gn7ddclinearC = 1;
	static uint8_t gn7ddclinearL;
#endif /* WITHAUTOTUNER_N7DDCALGO */
#else /* WITHAUTOTUNER */
	enum { tunerwork = 0 };
#endif /* WITHAUTOTUNER */

#if WITHSUBTONES && WITHIF4DSP
	// частоты  Continuous Tone-Coded Squelch System or CTCSS с точностью 0.1 герца.
	// https://en.wikipedia.org/wiki/Continuous_Tone-Coded_Squelch_System#List_of_tones
	static const uint_least16_t gsubtones [] =
	{
		0,	/* Off */
		670,	/* 67.0 герц */
		693,	/* 69.3 герц */
		719,	/* 71.9 герц */
		744,	/* 74.4 герц */
		770,	/* 77.0 герц */
		797,	/* 79.7 герц */
		825,	/* 82.5 герц */
		854,	/* 85.4 герц */
		885,	/* 88.5 герц */
		915,	/* 91.5 герц */
		948,	/* 94.8 герц */
		974,	/* 97.4 герц */
		1000,	/* 100.0 герц */
		1035,	/* 103.5 герц */
		1072,	/* 107.2 герц */
		1109,	/* 110.9 герц */
		1148,	/* 114.8 герц */
		1188,	/* 118.8 герц */
		1230,	/* 123.0 герц */
		1273,	/* 127.3 герц */
		1318,	/* 131.8 герц - also used in Digital-Coded Squelch - DCS as the digital bit rate is 134.4 bits per second */
		1365,	/* 136.5 герц - also used in DCS */
		1413,	/* 141.3 герц */
		1462,	/* 146.2 герц */
		1514,	/* 151.4 герц */
		1567,	/* 156.7 герц */
		1598,	/* 159.8 герц */
		1622,	/* 162.2 герц */
		1655,	/* 165.5 герц */
		1679,	/* 167.9 герц */
		1713,	/* 171.3 герц */
		1738,	/* 173.8 герц */
		1773,	/* 177.3 герц */
		1799,	/* 179.9 герц */
		1835,	/* 183.5 герц */
		1862,	/* 186.2 герц */
		1899,	/* 189.9 герц */
		1928,	/* 192.8 герц */
		1966,	/* 196.6 герц */
		1995,	/* 199.5 герц */
		2035,	/* 203.5 герц */
		2065,	/* 206.5 герц */
		2107,	/* 210.7 герц */
		2181,	/* 218.1 герц */
		2257,	/* 225.7 герц */
		2291,	/* 229.1 герц */
		2336,	/* 233.6 герц */
		2418,	/* 241.8 герц */
		2503,	/* 250.3 герц */
		2541,	/* 254.1 герц */
	};
	#define CTCSS_NFREQUES ARRAY_SIZE(gsubtones)
	static size_t getvaltextsubtone(char * buff, size_t count, int_fast32_t value)
	{
		if (gsubtones [value] == 0)
			return local_snprintf_P(buff, count, "%s", "OFF");
		else
			return local_snprintf_P(buff, count, "%u.%1u", gsubtones [value] / 10, gsubtones [value] % 10);
	}
	static uint_fast8_t gsubtoneitx;	// частота subtone
	static uint_fast8_t gsubtoneirx;	// частота subtone
	//  Continuous Tone-Coded Squelch System or CTCSS settings group
	static const struct paramdefdef xgctssgroup =
	{
		QLABEL("CTCSS"), 0, 0, 0,
		ITEM_GROUP,
		0, 0,
		OFFSETOF(struct nvmap, ggrpctcss),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		NULL,
		NULL,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	//  Continuous Tone-Coded Squelch System or CTCSS freq
	static const struct paramdefdef xgsubtoneitx =
	{
		QLABEL3("TCTCSS FQ", "T-CTCSS FREQ", "TCTCSS FQ"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, CTCSS_NFREQUES - 1,
		OFFSETOF(struct nvmap, gsubtoneitx),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gsubtoneitx,
		getzerobase,
		getvaltextsubtone, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	//  Continuous Tone-Coded Squelch System or CTCSS freq
	static const struct paramdefdef xgsubtoneirx =
	{
		QLABEL3("RCTCSS FQ", "R-CTCSS FREQ", "RCTCSS FQ"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, CTCSS_NFREQUES - 1,
		OFFSETOF(struct nvmap, gsubtoneirx),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gsubtoneirx,
		getzerobase,
		getvaltextsubtone, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint_fast8_t gsubtonelevel = 10;	/* Уровень сигнала CTCSS в процентах - 0%..100% */
	//  Continuous Tone-Coded Squelch System or CTCSS control
	/* Select the CTCSS transmit level. */
	static const struct paramdefdef xgctsslevel =
	{
		QLABEL3("CTCSSLVL", "CTCSS LEVEL", "CTCSSLVL"),  0, RJ_UNSIGNED, ISTEP1,		/* Select the CTCSS transmit level. */
		ITEM_VALUE,
		0, 100,
		OFFSETOF(struct nvmap, gsubtonelevel),	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gsubtonelevel,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHTX && WITHSUBTONES && WITHIF4DSP */

#if WITHTX

#if WITHRPTOFFSET
		static const struct paramdefdef xrptroffshf1k =
		{
			QLABEL("OFFS HF"), 0, 0, RJ_SIGNED, ISTEP1,
			ITEM_VALUE,
			RPTOFFSMIN, RPTOFFSMAX,		/* repeater offset */
			OFFSETOF(struct nvmap, rptroffshf1k),
			getselector0, nvramoffs0, valueoffs0,
			& rptroffshf1k,
			NULL,
			getrptoffsbase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xrptroffsvhf1k =
		{
			QLABEL("OFFS VHF"), 0, 0, RJ_SIGNED, ISTEP1,
			ITEM_VALUE,
			RPTOFFSMIN, RPTOFFSMAX,		/* repeater offset */
			OFFSETOF(struct nvmap, rptroffsvhf1k),
			getselector0, nvramoffs0, valueoffs0,
			& rptroffsvhf1k,
			NULL,
			getrptoffsbase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xrptrhfenable =
		{
			QLABEL("REPT HF"), 0, 0, RJ_ON, ISTEP1,
			ITEM_VALUE,
			0, 1,		/* repeater offset */
			OFFSETOF(struct nvmap, rptrhfenable),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& rptrhfenable,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		static const struct paramdefdef xrptrvhfenable =
		{
			QLABEL("REPT VHF"), 0, 0, RJ_ON, ISTEP1,
			ITEM_VALUE,
			0, 1,		/* repeater offset */
			OFFSETOF(struct nvmap, rptrvhfenable),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& rptrvhfenable,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
#endif /* WITHRPTOFFSET */

		/* пара значений для 10% выходной мощности и 100% выходной мощности */
		struct pwradj
		{
			uint8_t adj_a;	/* 10%	*/
			uint8_t adj_b;	/* 100% */
#if WITHPACLASSA
			uint8_t adj_classa;	/* 100% */
#endif /* WITHPACLASSA */
		};
		static struct pwradj gbandf2adj [NUMLPFADJ]; /* коррекция мощности по ФНЧ передачика */

		/* запись значений по умолчанию для корректировок мощности в завивимости от диапазона ФНЧ УМ */
		static void
		bandf2adjust_initialize(void)
		{
			uint_fast8_t i;

			for (i = 0; i < ARRAY_SIZE(gbandf2adj); ++ i)
			{
				gbandf2adj [i].adj_a = 20;
				gbandf2adj [i].adj_b = 100;
#if WITHPACLASSA
				gbandf2adj [i].adj_classa = 100;
#endif /* WITHPACLASSA */
			}
		}

	#if WITHPACLASSA
		#if defined WITHPACLASSA_DEFAULT
			static uint8_t gclassamode = WITHPACLASSA_DEFAULT;	/* использование режима клвсс А при передаче */
		#else /* WITHPACLASSA_DEFAULT */
			static uint8_t gclassamode;	/* использование режима клвсс А при передаче */
		#endif /* WITHPACLASSA_DEFAULT */
		/* усилитель мощности поддерживает переключение в класс А */
		static const struct paramdefdef xgclassamode =
		{
			QLABEL3("CLASSA", "Class A", "CLASSA"), 0, RJ_ON,	ISTEP1,		/* использование режима клвсс А при передаче */
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, gclassamode),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gclassamode,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#endif /* WITHPACLASSA */

	#if WITHPOWERTRIM
			static dualctl8_t gnormalpower = { WITHPOWERTRIMMAX, WITHPOWERTRIMMAX };
		#if WITHLOWPOWEREXTTUNE
			static uint8_t gtunepower = WITHPOWERTRIMATU; /* мощность при работе автоматического согласующего устройства */
		#else /* WITHLOWPOWEREXTTUNE */
			static uint8_t gtunepower = WITHPOWERTRIMMAX; /* мощность при работе автоматического согласующего устройства */
		#endif /* WITHLOWPOWEREXTTUNE */
	#elif WITHPOWERLPHP

		static uint_fast8_t gpwri = 1;	// индекс нормальной мощности
		static const struct paramdefdef xgpwri =
		{
			QLABEL("TX POWER"), 0, RJ_CB,	ISTEP1,		/* мощность при обычной работе на передачу */
			ITEM_VALUE | ITEM_LISTSELECT,
			0, PWRMODE_COUNT - 1,
			OFFSETOF(struct nvmap, gpwri),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gpwri,
			getzerobase,
			getvaltextpwrmode, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		#if WITHLOWPOWEREXTTUNE
			static uint8_t gpwratunei = 0; // индекс мощность при работе автоматического согласующего устройства
		#else /* WITHLOWPOWEREXTTUNE */
			enum { gpwratunei = 1 }; // индекс нормальной мощности
		#endif /* WITHLOWPOWEREXTTUNE */
		#if WITHLOWPOWEREXTTUNE
			static uint8_t gtunepower = WITHPOWERTRIMATU; /* мощность при работе автоматического согласующего устройства */
		#else /* WITHLOWPOWEREXTTUNE */
			enum { gtunepower = WITHPOWERTRIMMAX }; /* мощность при работе автоматического согласующего устройства */
		#endif /* WITHLOWPOWEREXTTUNE */
		static dualctl8_t gnormalpower = { WITHPOWERTRIMMAX, WITHPOWERTRIMMAX };
	#else
		static dualctl8_t gnormalpower = { WITHPOWERTRIMMAX, WITHPOWERTRIMMAX };
		enum { gtunepower = WITHPOWERTRIMMAX }; /* мощность при работе автоматического согласующего устройства */
	#endif /* WITHPOWERTRIM, WITHPOWERLPHP */

	#if WITHVOX

		static uint8_t gvoxenable = 0;	/* модифицируется через меню - автоматическое управление передатчиком (от голоса) */
		static const struct paramdefdef xgvoxenable =
		{
			QLABEL3("VOX EN", "VOX Enable", "VOX Enable"), 0, RJ_ON,	ISTEP1,
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, gvoxenable),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gvoxenable,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		static uint8_t gvoxlevel = 5;	/* модифицируется через меню - усиление VOX */
		static const struct paramdefdef xgvoxlevel =
		{
			QLABEL3("VOX LEVL", "VOX Level", "VOX LEVEL"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE,
			WITHVOXLEVELMIN, WITHVOXLEVELMAX,
			OFFSETOF(struct nvmap, gvoxlevel),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gvoxlevel,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		static uint8_t gavoxlevel = 5;	/* модифицируется через меню - усиление anti-VOX */
		static const struct paramdefdef xgavoxlevel =
		{
			QLABEL3("AVOX LEV", "A-VOX Level", "AVOX LEVEL"),  0, RJ_UNSIGNED, ISTEP1,
			ITEM_VALUE,
			WITHAVOXLEVELMIN, WITHAVOXLEVELMAX,
			OFFSETOF(struct nvmap, gavoxlevel),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gavoxlevel,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

		static uint8_t voxdelay = 70;	/* модифицируется через меню - задержка отпускания VOX */
		static const struct paramdefdef xgvoxdelay =
		{
			QLABEL3("VOXDELAY", "VOX Delay", "VOXDELAY"),  2, RJ_UNSIGNED, ISTEP5,	/* 50 mS step of changing value */
			ITEM_VALUE,
			WITHVOXDELAYMIN, WITHVOXDELAYMAX,						/* 0.1..2.5 seconds delay */
			OFFSETOF(struct nvmap, voxdelay),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& voxdelay,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

	#endif /* WITHVOX */

#if TXPATH_BIT_GATE_RX && CTLSTYLE_SW2011ALL
	enum { pretxdelay = 1 };	/* признак того, что требуется снятие питания со второго смесителя */
#else
	enum { pretxdelay = 0 };
#endif

	static uint8_t grgbeep;	/* разрешение (не-0) или запрещение (0) формирования roger beep */
	static const struct paramdefdef xgrgbeep =
	{
		QLABEL2("RGR BERP", "Roger Beep"), 0, RJ_ON,	ISTEP5,	/* разрешение (не-0) или запрещение (0) формирования roger beep */
		ITEM_VALUE,
		0, 1,						/* разрешение (не-0) или запрещение (0) формирования roger beep */
		OFFSETOF(struct nvmap, grgbeep),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& grgbeep,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#if WITHIF4DSP
	static uint8_t gfadertime = 10;	/* в единицах mS. модифицируется через меню - задержка на проход сигнала через фильтры FPGA */
	unsigned hamradio_get_rxfadertime(void) { return NSAITICKS(gfadertime); }
	static const struct paramdefdef xgfadertime = {
		QLABEL3("FADE DLY", "FADE Delay", "FADE DELAY"),  0, RJ_UNSIGNED, ISTEP1,	/* 5 mS step of changing value */
		ITEM_VALUE,
		1, WITHMAXRXTXDELAY,						/* 5..100 ms delay */
		OFFSETOF(struct nvmap, gfadertime),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gfadertime,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	static uint8_t grxtxdelay = 25;	/* в единицах mS. модифицируется через меню - задержка перехода прём-передача */
	static const struct paramdefdef xgrxtxdelay = {
		QLABEL3("RXTX DLY", "RX-TX Delay", "RXTX DELAY"),  0, RJ_UNSIGNED, ISTEP1,	/* 5 mS step of changing value */
		ITEM_VALUE,
		5, WITHMAXRXTXDELAY,						/* 5..100 ms delay */
		OFFSETOF(struct nvmap, grxtxdelay),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& grxtxdelay,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint8_t gtxrxdelay = 25;	/* в единицах mS. модифицируется через меню - задержка перехода передача-прём */
	static const struct paramdefdef xgtxrxdelay = {
		QLABEL3("TXRX DLY", "TX-RX Delay", "TXRX DELAY"),  0, RJ_UNSIGNED, ISTEP1,	/* 5 mS step of changing value */
		ITEM_VALUE,
		5, WITHMAXTXRXDELAY,						/* 5..100 ms delay */
		OFFSETOF(struct nvmap, gtxrxdelay),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtxrxdelay,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* GATEs */

#else /* WITHTX */
	static const uint8_t gvoxenable = 0;	/* модифицируется через меню - автоматическое управление передатчиком (от голоса) */
#endif /* WITHTX */

#if WITHMENU
#if WITHTX
	static uint8_t gbkinenable = 1;	/* модифицируется через меню - автоматическое управление передатчиком (от телеграфного манипулятора) */
	static const struct paramdefdef xgbkinenable =
	{
		QLABEL("BREAK-IN"), 0, RJ_ON,	ISTEP1,	/* автоматическое управление передатчиком (от телеграфного манипулятора) */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gbkinenable),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gbkinenable,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint16_t gbkindelay = 200;	/* в единицах mS. модифицируется через меню - задержка отпускания BREAK-IN */
	static const struct paramdefdef xgbkindelay =
	{
		QLABEL("CW DELAY"),  3, RJ_UNSIGNED, ISTEP5,	/* задержка в единицах ms */
		ITEM_VALUE,
		5, 500,						/* 0.005..0.5 секунды */
		OFFSETOF(struct nvmap, gbkindelay),
		getselector0, nvramoffs0, valueoffs0,
		& gbkindelay,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHTX */

#if WITHELKEY

	/* режим электронного ключа - 0 - ACS, 1 - electronic key, 2 - straight key, 3 - BUG key */
	/* строки, выводимые на индикатор для обозначения режимов.
	 */
	static struct {
		uint8_t code;
		const char * label;
	}  const elkeymodes [] =
	{
		{ ELKEY_MODE_ACS, "ACS", },
		{ ELKEY_MODE_ELE, "ELE", },
		{ ELKEY_MODE_OFF, "OFF", },
		{ ELKEY_MODE_BUG, "BUG", },
	};

	static uint8_t dashratio = 30;	/* отношение тире к длительности точки - в десятках процентов */
	static uint8_t spaceratio = 10;	/* отношение паузы к длительности точки - в десятках процентов */
	static uint8_t elkeyreverse;
	static uint8_t elkeymode = 1;		/* режим электронного ключа - 0 - ACS, 1 - electronic key, 2 - straight key, 3 - BUG key */
	static uint8_t elkeyslope;		/* скорость уменьшения длительности точки и паузы - имитация виброплекса */

	static uint8_t elkeywpmv = 20;
	static const struct paramdefdef xgelkeywpm =
	{
		QLABEL4("CW SPEED", "CW Speed", "CW SPEED", "WPM:"),  0, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		CWWPMMIN, CWWPMMAX,		// minimal WPM = 10, maximal = 60 (also changed by command KS).
#if WITHPOTWPM
		MENUNONVRAM,
#else /* WITHPOTWPM */
		OFFSETOF(struct nvmap, elkeywpm),
#endif /* WITHPOTWPM */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& elkeywpmv,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgdashratio =
	{
		QLABEL("DASH LEN"),  1, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		23, 45,
		OFFSETOF(struct nvmap, dashratio),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& dashratio,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgspaceratio =
	{
		QLABEL("DOT LEN"),  1, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		7, 13,
		OFFSETOF(struct nvmap, spaceratio),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& spaceratio,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgelkeyreverse =
	{
		QLABEL("KEY REV"), 0, RJ_YES,	ISTEP1,
		ITEM_VALUE,
		0, 1,	/* режим электронного ключа - поменять местами точки с тире или нет. */
		OFFSETOF(struct nvmap, elkeyreverse),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& elkeyreverse,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	/* получить текст значения параметра */
	static size_t getelkeymodetext(char * buff, size_t count, int_fast32_t value)
	{
		/* режим электронного ключа - 0 - ACS, 1 - electronic key, 2 - straight key, 3 - BUG key */
		return local_snprintf_P(buff, count, "%s", elkeymodes [value].label);
	}
	static const struct paramdefdef xgelkeymode =
	{
		QLABEL("KEYER"), 0, RJ_CB,	ISTEP1,
		ITEM_VALUE | ITEM_LISTSELECT,
		0, ARRAY_SIZE(elkeymodes) - 1,	/* режим электронного ключа */
		OFFSETOF(struct nvmap, elkeymode),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& elkeymode,
		getzerobase,
		getelkeymodetext,
	};
#if WITHVIBROPLEX
	static const struct paramdefdef xgelkeyslope =
	{
		QLABEL("VIBROPLX"),  0, RJ_UNSIGNED, ISTEP1,		/* скорость уменьшения длительности точки и паузы - имитация виброплекса */
		ITEM_VALUE,
		0, 5,		// minimal 0 - без эффекта Виброплекса
		OFFSETOF(struct nvmap, elkeyslope),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& elkeyslope,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHVIBROPLEX */
#if WITHIF4DSP
	static uint8_t gcwedgetime = 5;	/* Время нарастания/спада огибающей телеграфа при передаче - в 1 мс */
	static const struct paramdefdef xgcwedgetime =
	{
		QLABEL3("EDGE TIM", "EDGE TIME", "EDGE TIM"),  3, RJ_UNSIGNED, ISTEP1,		/* Set the rise time of the transmitted CW envelope. */
		ITEM_VALUE,
		2, 16,
		OFFSETOF(struct nvmap, gcwedgetime),	/* Время нарастания/спада огибающей телеграфа при передаче - в 1 мс */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gcwedgetime,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHIF4DSP */
#if WITHTX && WITHIF4DSP
	static uint8_t gcwssbtx;			/* разрешение передачи телеграфа как тона в режиме SSB */
	static const struct paramdefdef xgcwssbtx =
	{
		QLABEL("SSB TXCW"), 0, RJ_ON, ISTEP1,		/*  */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gcwssbtx),	/* разрешение передачи телеграфа как тона в режиме SSB */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gcwssbtx,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#else /* WITHTX && WITHIF4DSP */
	enum { gcwssbtx = 0 };
#endif /* WITHTX && WITHIF4DSP */

#else /* WITHELKEY */
	enum { gcwssbtx = 0 };
	//static const uint_fast8_t elkeymode = 2;		/* режим электронного ключа - 0 - ACS, 1 - electronic key, 2 - straight key, 3 - BUG key */
	//static const uint_fast8_t elkeyslope = 0;		/* скорость уменьшения длительности точки и паузы - имитация виброплекса */
#endif /* WITHELKEY */

static uint8_t stayfreq;			/* при изменении режимов кнопками - не меняем частоту */
static const struct paramdefdef xstayfreq =
{
	QLABEL("STAYFREQ"), 0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, stayfreq),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& stayfreq,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#endif /* WITHMENU */

#if defined (DAC1_TYPE)
	#if defined (WITHDAC1VALDEF)
		static uint_fast8_t dac1level = WITHDAC1VALDEF;
	#else /* defined (WITHDAC1VALDEF) */
		static uint_fast8_t dac1level = (WITHDAC1VALMAX + 1 - WITHDAC1VALMIN) / 2 + WITHDAC1VALMIN;	/* модифицируется через меню. */
	#endif /* defined (WITHDAC1VALDEF) */
#endif /* defined (DAC1_TYPE) */

#if WITHTX

	uint8_t swrcalibr = 100;	/* калибровочный параметр SWR-метра 1.00 */

	#if WITHSWRMTR
		#if WITHMAXPWRCALI
			uint8_t maxpwrcali = WITHMAXPWRCALI;	/* калибровочный параметр PWR-метра */
		#else
			uint8_t maxpwrcali = 255;	/* калибровочный параметр PWR-метра */
		#endif
	#else
		uint_fast8_t maxpwrcali = 255;	/* калибровочный параметр PWR-метра */
	#endif /* WITHSWRMTR */
		static const struct paramdefdef xswrcalibr = {
			QLABEL("SWR CALI"),  2, RJ_UNSIGNED, ISTEP1,		/* калибровка SWR-метра */
			ITEM_VALUE,
			50, 200, //80, 120,
			OFFSETOF(struct nvmap, swrcalibr),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& swrcalibr,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};

	#if WITHSWRMTR && ! WITHSHOWSWRPWR
		uint8_t swrmode = 1;
		static const struct paramdefdef xgswrmode = {
			QLABEL("SWR SHOW"), 0, RJ_ON,	ISTEP1,
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, swrmode),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& swrmode,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#else
		//static const uint_fast8_t swrmode = 0;
	#endif
#else /* WITHTX */
	uint8_t swrmode = 0;
#endif /* WITHTX */

#if WITHMENU
#if WITHVOLTLEVEL && ! WITHREFSENSOR

	// Напряжение fullscale = VREF * 5.3 = 3.3 * 5.3 = 17.5 вольта: сверху 4.3 килоом, синзу 1.0 килоом
	// в схеме датчика делитель: сверху 4.3 килоома, снизу 1 килоом.
	// ADCVREF_CPU - в сотнях милливольт.

	uint8_t voltcalibr100mV = (ADCVREF_CPU * (VOLTLEVEL_UPPER + VOLTLEVEL_LOWER) + VOLTLEVEL_LOWER / 2) / VOLTLEVEL_LOWER;		// Напряжение fullscale - что показать при ADCVREF_CPU вольт на входе АЦП
	static const struct paramdefdef xvoltcalibr100mV =
	{
		QLABEL3("BAT CALI", "Volts Cali", "BAT CALI"),  1, RJ_UNSIGNED, ISTEP1,			/* калибровочный параметр делителя напряжения АКБ */
		ITEM_VALUE,
		ADCVREF_CPU, 254,	// 3.3/5.0 .. 25.4 вольта
		OFFSETOF(struct nvmap, voltcalibr100mV),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& voltcalibr100mV,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* WITHVOLTLEVEL && ! WITHREFSENSOR */
#if (WITHCURRLEVEL || WITHCURRLEVEL2)

// Корректировка показаний измерителя тока оконечного каскада
#define IPACALI_RANGE 500
#define IPACALI_BASE (IPACALI_RANGE / 2)
static int_fast32_t getipacalibase(void)
{
	return - IPACALI_BASE;
}
static uint16_t gipacali = IPACALI_BASE;
static const struct paramdefdef xgipacali =
{
		QLABEL3("IPA CALI", "Current Zero", "I PA CALI"), 2, RJ_SIGNED,	ISTEP1,
		ITEM_VALUE,
		0, IPACALI_RANGE,
		OFFSETOF(struct nvmap, gipacali),
		getselector0, nvramoffs0, valueoffs0,
		& gipacali,
		NULL,
		getipacalibase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#endif /* (WITHCURRLEVEL || WITHCURRLEVEL2) */
#if WITHDIRECTFREQENER
	static uint_fast8_t editfreqmode;		/* Режим прямого ввода частоты */
	static uint_fast32_t editfreq;		/* значение частоты, которое редактируем */
	static uint_fast8_t blinkpos;		/* позиция редактирования (степень 10) */
	static uint_fast8_t blinkstate = 1;		/* В позиции редактирования показ подчёркивания (0 - пробел) */
#endif /* WITHDIRECTFREQENER */

#if WITHRFSG
	static uint_fast8_t userfsg;		/* включено управление ВЧ сигнал-генератором */
#else /* WITHRFSG */
	enum { userfsg = 0 };
#endif /* WITHRFSG */

static uint8_t gmutespkr;		/*  выключение динамика */
static const struct paramdefdef xgmutespkr =
{
	QLABEL3("SPK MUTE", "SPK MUTE", "SPK MUTE"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gmutespkr),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gmutespkr,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
										/* маска режимов работы (тройки бит, указывают номер позиции в каждой строке) */
#if WITHTX
	#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
	static uint8_t gtempvmax = 55;		/* порог срабатывания защиты по температуре */
	static const struct paramdefdef xgtempvmax = {
		QLABEL2("HEAT LIM", "Heat Limit"),  0, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		20, 85,						/* порог срабатывания защиты по температуре */
		OFFSETOF(struct nvmap, gtempvmax),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gtempvmax,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#if defined (WITHHEATPROT)
	static uint8_t gheatprot = WITHHEATPROT;	/* защита от перегрева */
#else /* defined (WITHHEATPROT) */
	static uint8_t gheatprot = 1;	/* защита от перегрева */
#endif /* defined (WITHHEATPROT) */
	static const paramdefdef xgheatprot = {
		QLABEL3("HEATPROT", "Heat Protect", "HEAT PROT"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,						/* защита от перегрева */
		OFFSETOF(struct nvmap, gheatprot),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gheatprot,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */

	static uint8_t gdownatcwtune;	/* снижаем мощность до "тюнерной" при нажатии TUNE */
	static const struct paramdefdef xgdownatcwtune =
	{
		QLABEL("TUNE LP"), 0, RJ_ON,	ISTEP1,	/* снижаем мощность до "тюнерной" при нажатии TUNE */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gdownatcwtune),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gdownatcwtune,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#if (WITHSWRMTR || WITHSHOWSWRPWR)
#if defined (WITHSWRPROT)
	static uint8_t gswrprot = WITHSWRPROT;
#else /* defined (WITHSWRPROT) */
	static uint8_t gswrprot = 1;	/* защита от превышения КСВ */
#endif /* defined (WITHSWRPROT) */
	static const struct paramdefdef xgswrprot =
	{
		QLABEL3("SWR PROT", "SWR Protect", "SWR PROT"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,						/* защита от превышения КСВ */
		OFFSETOF(struct nvmap, gswrprot),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gswrprot,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint8_t gswrlim = 40;	/* Предельный КСВ 1:4 */
	static const struct paramdefdef xgswrlim =
	{
		QLABEL3("SWR LIM", "SWR Limit", "SWR LIM"), 1, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		20, 100,						/* Предельный КСВ 2:10..1:10 */
		OFFSETOF(struct nvmap, gswrlim),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gswrlim,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	uint16_t minforward = (1U << HARDWARE_ADCBITS) / 32;
	static const struct paramdefdef xminforward =
	{
		QLABEL3("FWD LOWR", "FWD Lower", "FWD LOWR"),  0, RJ_UNSIGNED, ISTEPLARGE_1,		/* нечувствительность SWR-метра */
		ITEM_VALUE,
		1, (1U << HARDWARE_ADCBITS) - 1,
		OFFSETOF(struct nvmap, minforward),
		getselector0, nvramoffs0, valueoffs0,
		& minforward,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xmaxpwrcali =
	{
		QLABEL3("PWR CALI", "PWR CALI", "PWR CALI"),  0, RJ_UNSIGNED, ISTEP1,		/* калибровка PWR-метра */
		ITEM_VALUE,
		1, 255,
		OFFSETOF(struct nvmap, maxpwrcali),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& maxpwrcali,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* (WITHSWRMTR || WITHSHOWSWRPWR) */
#endif /* WITHTX */

static uint_fast8_t gmenuset; 	/* номер комплекта функций на кнопках (переключается кнопкой MENU) */
static uint_fast8_t dimmstate;	/* не-0: притушить дисплей. */
static uint_fast8_t sleepstate;	/* не-0: выключить дисплей и звук. */
static uint_fast8_t gblinkphase;
enum { BLINKPERIOD = 20 };

uint_fast8_t actpageix(void)
{
	if ((dimmstate || sleepstate || dimmmode))
		return display_getpagesleep();
	return gmenuset;
}

/* состояние для мерцающих индикаторов на дисплее - 50% активен */
uint_fast8_t hamradio_get_blinkphase50(void)
{
	return gblinkphase < 50 * BLINKPERIOD / 100;
}
/* состояние для мерцающих индикаторов на дисплее - 75% активен */
uint_fast8_t hamradio_get_blinkphase75(void)
{
	return gblinkphase < 75 * BLINKPERIOD / 100;
}

uint_fast8_t hamradio_get_classa(void)
{
#if WITHPACLASSA && WITHTX
	return param_val(& xgclassamode);
#else /* WITHPACLASSA */
	return 0;
#endif /* WITHPACLASSA */
}

/* поддержка ABOUT: частота процессора */
static int_fast32_t getcpufreqbase(void)
{
	return CPU_FREQ / 1000000;
}

static const char months [13] [4] =
{
	"---",
	"JAN",
	"FEB",
	"MAR",
	"APR",
	"MAY",
	"JUN",
	"JUL",
	"AUG",
	"SEP",
	"OCT",
	"NOV",
	"DEC",
};

static size_t getvaltextmonth(char * buff, size_t count, int_fast32_t value)
{
	return local_snprintf_P(buff, count, "%s", months [value]);
}

static size_t getvaltextcompiled(char * buff, size_t count, int_fast32_t value)
{
	uint_fast16_t year;
	uint_fast8_t month, day;
	uint_fast8_t hour, minute, seconds;

	board_get_compile_datetime(& year, & month, & day, & hour, & minute, & seconds);
	return local_snprintf_P(buff, count, "%02d-%3.3s-%02d", day, months [month], year % 100);
}

static size_t getvaltextserialnum(char * buff, size_t count, int_fast32_t value)
{
	uint_fast32_t serialnr;

	board_get_serialnr(& serialnr);
	return local_snprintf_P(buff, count, "%04X:%04X", (serialnr >> 16) & 0xFFFF, (serialnr >> 0) & 0xFFFF);
}

static size_t getvaltextfreqmhz(char * buff, size_t count, int_fast32_t value)
{
	return local_snprintf_P(buff, count, "%" PRIiFAST32 " MHz", value);
}

static size_t getvaltextcputype(char * buff, size_t count, int_fast32_t value)
{
	const char * msg;
#if defined (WITHCPUNAME)
	msg = PSTR(WITHCPUNAME);
#elif CPUSTYLE_STM32MP1
	RCC->MP_APB5ENSETR = RCC_MP_APB5ENSETR_BSECEN;
	(void) RCC->MP_APB5ENSETR;
	RCC->MP_APB5LPENSETR = RCC_MP_APB5LPENSETR_BSECLPEN;
	(void) RCC->MP_APB5LPENSETR;

	const unsigned rpn = ((* (volatile uint32_t *) RPN_BASE) & RPN_ID_Msk) >> RPN_ID_Pos;
	switch (rpn)
	{
	case 0x24: 	msg = PSTR("STM32MP153Cx"); break;
	case 0x25: 	msg = PSTR("STM32MP153Ax"); break;
	case 0xA4: 	msg = PSTR("STM32MP153Fx"); break;
	case 0xA5: 	msg = PSTR("STM32MP153Dx"); break;
	case 0x00: 	msg = PSTR("STM32MP157Cx"); break;
	case 0x01: 	msg = PSTR("STM32MP157Ax"); break;
	case 0x80: 	msg = PSTR("STM32MP157Fx"); break;
	case 0x81:	msg = PSTR("STM32MP157Dx"); break;
	default: 	msg = PSTR("STM32MP15xxx"); break;
	}
#elif CPUSTYLE_XC7Z
	msg = PSTR("ZYNQ 7020");
#elif CPUSTYLE_R7S721
	msg = PSTR("RENESAS");
#else
	msg = PSTR("CPUxxx");
#endif
	return local_snprintf_P(buff, count, "%s", msg);
}

static const struct paramdefdef xgversion =
{
	QLABEL("VERSION"), 0, RJ_CB, 	ISTEP_RO,	// тип процессора
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getzerobase,
	getvaltextcompiled, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgserialnum =
{
	QLABEL("S/N"), 0, RJ_CB, 	ISTEP_RO,	// Индивидуальный номер изделия
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getzerobase,
	getvaltextserialnum, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static const struct paramdefdef xgcpufreq =
{
	QLABEL("CPU FREQ"), 0, RJ_CB, 	ISTEP_RO,	// частота процессора
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getcpufreqbase,
	getvaltextfreqmhz, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static const struct paramdefdef xgcputype =
{
	QLABEL("CPU TYPE"), 0, RJ_CB, 	ISTEP_RO,	// тип процессора
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getzerobase,
	getvaltextcputype, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if WITHRTOS

static uint8_t gwithrtos = 1;
static const struct paramdefdef xgwithrtos =
{
	QLABEL("RT OS"), 0, RJ_YES, 	ISTEP_RO,	// тип плаинровщика
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gwithrtos,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHRTOS */

#ifdef DDR_FREQ
/* поддержка ABOUT: частота памяти */
static int_fast32_t getddrfreqbase(void)
{
	return DDR_FREQ / 1000000;
}
#endif /* DDR_FREQ */

#ifdef AXISS_FREQ
/* поддержка ABOUT: частота шины */
static int_fast32_t getaxissfreqbase(void)
{
	return AXISS_FREQ / 1000000;
}
#endif /* AXISS_FREQ */
#if CPUSTYLE_STM32MP1
static const struct paramdefdef xgddrfreq =
{
	QLABEL("DDR FREQ"), 0, RJ_CB, 	ISTEP_RO,	// частота памяти
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getddrfreqbase,
	getvaltextfreqmhz, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgbusfreq =
{
	QLABEL("BUS FREQ"), 0, RJ_CB, 	ISTEP_RO,	// частота шины
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getaxissfreqbase,
	getvaltextfreqmhz, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif
//
//#define ADCOFFSETMID (512 / 2)
//static int_fast32_t getadcoffsbase(void)
//{
//	return - ADCOFFSETMID;
//}


#if defined (REFERENCE_FREQ)

	#if defined (REALREFERENCE_FREQ)
		static uint16_t greffrquency = OSCSHIFT - (REFERENCE_FREQ - REALREFERENCE_FREQ);
	#else /* defined (REALREFERENCE_FREQ) */
		static uint16_t greffrquency = OSCSHIFT;
	#endif /* defined (REALREFERENCE_FREQ) */

	int_fast32_t getrefbase(void)
	{
		return REFERENCE_FREQ - OSCSHIFT;
	}
	static const struct paramdefdef xgreffrquency =
	{
		QLABEL("REF FREQ"),  3, RJ_UNSIGNED, ISTEPLARGE_1,		/* ввод реальной частоты опорного генератора через меню. */
		ITEM_VALUE,
		0, OSCSHIFT * 2,
		OFFSETOF(struct nvmap, greffrquency),
		getselector0, nvramoffs0, valueoffs0,
		& greffrquency,	/* подстройка частоты опорника */
		NULL,
		getrefbase, 	/* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* defined (REFERENCE_FREQ) */
#if defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI570)
static int_fast32_t si570_xtall_base;
uint16_t si570_xtall_offset = OSCSHIFT;

int_fast32_t si570_get_xtall_base(void)
{
	return si570_xtall_base;
}

static const struct paramdefdef xsi570_xtall_offset =
{
	QLABEL("REFSI570"),  3, RJ_UNSIGNED, ISTEP1,
	ITEM_VALUE,
	0, OSCSHIFT * 2,
	OFFSETOF(struct nvmap, si570_xtall_offset),
	getselector0, nvramoffs0, valueoffs0,
	& si570_xtall_offset,	/* подстройка опорника */
	NULL,
	si570_get_xtall_base, 	/* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

void hamradio_set_si570reference(int_fast32_t f)
{
	if (param_setvalue(& xsi570_xtall_offset))
		updateboard();
}

#endif /* defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI570) */

#if WITHINTEGRATEDDSP

static uint8_t gkeybeep10 = 880 / 10;	/* озвучка нажатий клавиш - 880 Гц - нота ля второй октавы (A5) (аналогично FT1000) */

static const struct paramdefdef xgkeybeep10 =
{
	QLABEL2("KEY BEEP", "Keys Beep"), 2, RJ_UNSIGNED, 	ISTEP5,		/* регулировка тона озвучки клавиш */
	ITEM_VALUE,
	80, 250,			/* 800 Hz..2500, Hz in 50 Hz steps */
	OFFSETOF(struct nvmap, gkeybeep10),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gkeybeep10,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#endif /* WITHINTEGRATEDDSP */

#if WITHINTEGRATEDDSP || 1
/* параметр для отладки */
static uint8_t gskipfilteraf;
static const struct paramdefdef xgskipfilteraf =
{
	QLABEL("FLT BYPASS"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gskipfilteraf,	/* переменная, которую подстраиваем  - 8 бит*/
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#endif /* WITHINTEGRATEDDSP */

#if WITHMIC1LEVEL
	static uint16_t gmik1level = 55;//(WITHMIKEINGAINMAX - WITHMIKEINGAINMIN) / 4 + WITHMIKEINGAINMIN;
	/* подстройка усиления микрофонного усилителя через меню. */
	static const struct paramdefdef xgmik1level =
	{
		QLABEL3("MIC LEVL", "MIC Level", "MIKE LEVEL"),  0, RJ_UNSIGNED, ISTEP1,
		ITEM_VALUE,
		WITHMIKEINGAINMIN, WITHMIKEINGAINMAX,
		OFFSETOF(struct nvmap, gmik1level),	/* усиление микрофонного усилителя */
		getselector0, nvramoffs0, valueoffs0,
		& gmik1level,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* WITHMIC1LEVEL */
#if defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_NAU8822L)
	uint8_t ALCNEN = 0;	// ALC noise gate function control bit
	uint8_t ALCNTH = 0;	// ALC noise gate threshold level
	uint8_t ALCEN = 0;	// only left channel ALC enabled
	uint8_t ALCMXGAIN = 7;	// Set maximum gain limit for PGA volume setting changes under ALC control
	uint8_t ALCMNGAIN = 0;	// Set minimum gain value limit for PGA volume setting changes under ALC control

	static const struct paramdefdef xgALCNEN = {
		QLABEL("ALC NCEN"), 0, RJ_ON,	ISTEP1,		/* ALC noise gate function control bit. */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, ALCNEN),	/* ALC noise gate function control bit */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& ALCNEN,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgALCNTH = {
		QLABEL("ALCNTH"),  0, RJ_UNSIGNED, ISTEP1,		/* ALC noise gate threshold level. */
		ITEM_VALUE,
		0, 7,
		OFFSETOF(struct nvmap, ALCNTH),	/* ALC noise gate threshold level */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& ALCNTH,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgALCEN = {
		QLABEL("ALC EN"), 0, RJ_ON,	ISTEP1,		/* ALC enabled. */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, ALCEN),	/* ALC enabled */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& ALCEN,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgALCMXGAIN = {
		QLABEL("ALCMXGAN"),  0, RJ_UNSIGNED, ISTEP1,		/* Set maximum gain limit for PGA volume setting changes under ALC control. */
		ITEM_VALUE,
		0, 7,
		OFFSETOF(struct nvmap, ALCMXGAIN),	/* Set maximum gain limit for PGA volume setting changes under ALC control */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& ALCMXGAIN,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgALCMNGAIN = {
		QLABEL("ALCMNGAN"),  0, RJ_UNSIGNED, ISTEP1,		/* Set minimum gain value limit for PGA volume setting changes under ALC contro. */
		ITEM_VALUE,
		0, 7,
		OFFSETOF(struct nvmap, ALCMNGAIN),	/* Set minimum gain value limit for PGA volume setting changes under ALC contro */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& ALCMNGAIN,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_NAU8822L) */
#if WITHIF4DSP
#if WITHTX
	static uint8_t gamdepth = 30;		/* Глубина модуляции в АМ - 0..100% */
	static uint_fast16_t gtxtimer;
	static uint16_t gtxtot = 300;		/* разрешённое время передачи */
	/* разрешённое время передачи */
	static const struct paramdefdef xgtxtot =
	{
		QLABEL2("TX TOUT", "TX Timeout"),  0, RJ_UNSIGNED, ISTEP5,		/* разрешённое время передачи */
		ITEM_VALUE,
		0, 300,
		OFFSETOF(struct nvmap, gtxtot),	/* разрешённое время передачи */
		getselector0, nvramoffs0, valueoffs0,
		& gtxtot,	// uint_fast16_t value pointer
		NULL,	// uint_fast8_t value pointer
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	/* Глубина модуляции в АМ - 0..100% */
	static const struct paramdefdef xgamdepth =
	{
		QLABEL2("AM DEPTH", "AM Depth"),  0, RJ_UNSIGNED, ISTEP1,		/* Подстройка глубины модуляции в АМ */
		ITEM_VALUE,
		0, 100,
		OFFSETOF(struct nvmap, gamdepth),	/* Глубина модуляции в АМ - 0..100% */
		getselector0, nvramoffs0, valueoffs0,
		NULL,	// uint_fast16_t value pointer
		& gamdepth,	// uint_fast8_t value pointer
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	/*  */
	static uint16_t gnfmdeviation = 3500;
	static const struct paramdefdef xgnfmdeviation =
	{
		QLABEL2("NFM DEVI", "NFM Deviation"),  0, RJ_UNSIGNED, ISTEP100,		/* Подстройка глубины модуляции в АМ */
		ITEM_VALUE,
		1000, 23000,
		OFFSETOF(struct nvmap, gnfmdeviation),	/* Глубина модуляции в АМ - 0..100% */
		getselector0, nvramoffs0, valueoffs0,
		& gnfmdeviation,	// uint_fast16_t value pointer
		NULL,	// uint_fast8_t value pointer
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#if WITHTXCPATHCALIBRATE
	static uint16_t ggaincwtx = 100;		/* Увеличение усиления при передаче в CW режимах */
	static uint16_t ggaindigitx = 100;		/* Увеличение усиления при передаче в цифровых режимах */
	static uint16_t ggainssbtx = 100;		/* Увеличение усиления при передаче в SSB */
#elif 1
	static uint16_t ggaincwtx = 100;		/* Увеличение усиления при передаче в CW режимах */
	static uint16_t ggaindigitx = 160;		/* Увеличение усиления при передаче в цифровых режимах */
	static uint16_t ggainssbtx = 70;		/* Увеличение усиления при передаче в SSB */
#endif
	/* Увеличение усиления при передаче в цифровых режимах 90..300% */
	static const struct paramdefdef xggaindigitx =
	{
		QLABEL3("FT8BOOST", "FT8 Boost", "FT8BOOST"),	 2, RJ_UNSIGNED, ISTEP1,		/* Увеличение усиления при передаче в цифровых режимах 90..300% */
		ITEM_VALUE,
		0, 300,
		OFFSETOF(struct nvmap, ggaindigitx),
		getselector0, nvramoffs0, valueoffs0,
		& ggaindigitx,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	/* Увеличение усиления при передаче в цифровых режимах */
	static const struct paramdefdef xggaincwtx =
	{
		QLABEL3("CW BOOST", "CW Boost", "CW BOOST"),	 2, RJ_UNSIGNED, ISTEP1,		/* Увеличение усиления при передаче в CW режимах 30..150% */
		ITEM_VALUE,
		0, 300,
		OFFSETOF(struct nvmap, ggaincwtx),
		getselector0, nvramoffs0, valueoffs0,
		& ggaincwtx,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	/* Увеличение усиления при передаче в SSB 100..300% */
	static const struct paramdefdef xggainssbtx =
	{
		QLABEL3("SSB BOOST", "SSB Boost", "SSB BOOST"),	 2, RJ_UNSIGNED, ISTEP1,		/* Увеличение усиления при передаче в CW режимах 30..150% */
		ITEM_VALUE,
		0, 300,
		OFFSETOF(struct nvmap, ggainssbtx),
		getselector0, nvramoffs0, valueoffs0,
		& ggainssbtx,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	// See HARDWARE_DUCSCALE
	static uint16_t gdesignDUCscale = 1000 * HARDWARE_DUCSCALE;		/* используется при калибровке параметров интерполятора */
	static const struct paramdefdef xgdesignDUCscale =
	{
		QLABEL3("DUC SCALE", "DUC Scale", "DUC SCALE"),	 3, RJ_UNSIGNED, ISTEP1,		/* Увеличение усиления при передаче в CW режимах 30..150% */
		ITEM_VALUE,
		BOARDDUCSCALEMIN, BOARDDUCSCALEMAX,
		OFFSETOF(struct nvmap, gdesignDUCscale),
		getselector0, nvramoffs0, valueoffs0,
		& gdesignDUCscale,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	/*  Использование амплитуды сигнала с ЦАП передатчика - 0..100% */
//	static uint_fast8_t gdacscale = 100;	/* настраивается под прегруз драйвера. */
//	static const struct paramdefdef xgdacscale = {
//		QLABEL3("DAC SCALE", "DAC Scale", "DAC SCALE"),  0, RJ_UNSIGNED,	ISTEP1,		/* Подстройка амплитуды сигнала с ЦАП передатчика */
//		ITEM_VALUE,
//		BOARDDACSCALEMIN, 100,
//		OFFSETOF(struct nvmap, gdacscale),	/* Амплитуда сигнала с ЦАП передатчика - 0..100% */
//		getselector0, nvramoffs0, valueoffs0,
//		NULL,
//		& gdacscale,
//		getzerobase, /* складывается со смещением и отображается */
//		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
//	};

#endif /* WITHTX */

	#define FSADCPOWEROFFSET10 700
	static int_fast32_t getfsasdcbase10(void)
	{
		return - FSADCPOWEROFFSET10;
	}

#if WITHWAVPLAYER || WITHSENDWAV
	static uint_fast8_t loopticks;
	static const char * const loopnames [] =
	{
			FATFSAUDIORECDISK_NAME "none",
			FATFSAUDIORECDISK_NAME "1.wav",
			FATFSAUDIORECDISK_NAME "2.wav",
			FATFSAUDIORECDISK_NAME "3.wav",
			FATFSAUDIORECDISK_NAME "4.wav",
			FATFSAUDIORECDISK_NAME "5.wav",
	};

	static uint8_t gloopmsg;
	static const struct paramdefdef xgloopmsg =
	{
		QLABEL("LOOP MSG"),  0, RJ_UNSIGNED, ISTEP1,		/* Select the monitoring sound output level.. */
		ITEM_VALUE,
		0, ARRAY_SIZE(loopnames) - 1,
		OFFSETOF(struct nvmap, gloopmsg),	/* Уровень сигнала самопрослушивания в процентах - 0%..100% */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gloopmsg,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static uint8_t gloopsec = 15;
	static const struct paramdefdef xgloopsec =
	{
		QLABEL("LOOP SEC"),  0, RJ_UNSIGNED, ISTEP1,		/* Select the monitoring sound output level.. */
		ITEM_VALUE,
		15, 240,
		OFFSETOF(struct nvmap, gloopsec),	/* Уровень сигнала самопрослушивания в процентах - 0%..100% */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gloopsec,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	void playhandler(uint8_t code);
#endif /* WITHWAVPLAYER || WITHSENDWAV */

	static uint8_t gsidetonelevel = 15;	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
	static const struct paramdefdef xgsidetonelevel =
	{
		QLABEL2("SDTN LVL", "SDTN Level"),  0, RJ_UNSIGNED, ISTEP1,		/* Select the CW sidetone or keypad sound output level.. */
		ITEM_VALUE,
		0, 100,
		OFFSETOF(struct nvmap, gsidetonelevel),	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gsidetonelevel,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	static uint8_t gmoniflag;		/* разрешение самопрослушивания */
	static const struct paramdefdef xgmoniflag =
	{
		QLABEL("MONI EN"), 0, RJ_ON,	ISTEP1,		/* Select the monitoring sound output enable */
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gmoniflag),	/* разрешение самопрослушивания */
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gmoniflag,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#if  defined (ADC1_TYPE) && (ADC1_TYPE == ADC_TYPE_AD9246)
	// 14 bit AD9246 + LTC6401-20
	static uint8_t gdigigainmax = 86;	/* диапазон ручной регулировки цифрового усиления - максимальное значение */
	static uint16_t gfsadcpower10 [2] =
	{
		(-  30) + FSADCPOWEROFFSET10,	// для соответствия HDSDR мощность, соответствующая full scale от IF ADC
		(- 330) + FSADCPOWEROFFSET10,	// с конвертором
	};
#else /*  */
	// 16 bit LTC2208 + LTC6401-20
	static uint8_t gdigigainmax = 120;	/* диапазон ручной регулировки цифрового усиления - максимальное значение */
	static uint16_t gfsadcpower10 [2] =
	{
		(- 30) + FSADCPOWEROFFSET10,	// для соответствия HDSDR мощность, соответствующая full scale от IF ADC
		(- 230) + FSADCPOWEROFFSET10,	// с конвертором
	};

#endif /*  */
	static uint8_t gagcoff;
	static const struct paramdefdef xgagcoff =
	{
		QLABEL("AGC OFF"), 0, RJ_YES,	ISTEP1,
		ITEM_VALUE,
		0, 1, 					// предусилитель сигнала с микрофона
		OFFSETOF(struct nvmap, gagcoff),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gagcoff,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgdigigainmax =
	{
		QLABEL("IFGN MAX"),  0, RJ_SIGNED, ISTEP1,		/* диапазон ручной (или автоматической) регулировки цифрового усиления - максимальное значение */
		ITEM_VALUE,
		40, 120, 		// 40..120 dB
		OFFSETOF(struct nvmap, gdigigainmax),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gdigigainmax,	// 8 bit
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgfsadcpower10 =
	{
		QLABEL("ADC FS"),  1, RJ_SIGNED,	ISTEP1,		/* Калиьровка S-метра - момент перегрузки */
		ITEM_VALUE,
		0, FSADCPOWEROFFSET10 * 2, 		// -50..+50 dBm
		OFFSETOF(struct nvmap, gfsadcpower10 [0]),
		getselector0, nvramoffs0, valueoffs0,
		& gfsadcpower10 [0],	// 16 bit
		NULL,
		getfsasdcbase10, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgfsadcpower10xv =
	{
		QLABEL("ADC FSXV"),  1, RJ_SIGNED,	ISTEP1,		/* с колнвертором Калиьровка S-метра - момент перегрузки */
		ITEM_VALUE,
		0, FSADCPOWEROFFSET10 * 2, 		// -50..+50 dBm
		OFFSETOF(struct nvmap, gfsadcpower10 [1]),
		getselector0, nvramoffs0, valueoffs0,
		& gfsadcpower10 [1],	// 16 bit
		NULL,
		getfsasdcbase10, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	#if WITHDSPEXTDDC	/* "Воронёнок" с DSP и FPGA */
		static uint8_t gdither;		/* управление зашумлением в LTC2208 */
		#if (ADC1_TYPE == ADC_TYPE_AD9246)
			static uint8_t gadcrand = 0;		/* управление интерфейсом в LTC2208 */
		#else /* ADC1_TYPE == ADC_TYPE_AD9246 */
			static uint8_t gadcrand = 1;		/* управление интерфейсом в LTC2208 */
		#endif /* ADC1_TYPE == ADC_TYPE_AD9246 */
		static const struct paramdefdef xgadcrand =
		{
			QLABEL("ADC RAND"), 0, RJ_ON,	ISTEP1,	/* управление интерфейсом в LTC2208 */
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, gadcrand),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gadcrand,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		/* вместо выхода интерполятора к ЦАП передатчика подключается выход NCO */
		static uint8_t gdactest;
		static const struct paramdefdef xgdactest =
		{
			QLABEL2("DAC TEST", "DAC Test"), 0, RJ_ON,	ISTEP1,	/*  */
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, gdactest),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gdactest,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
		#if WITHDACSTRAIGHT
			static const uint8_t gdacstraight = 1;	/* Требуется формирование кода для ЦАП в режиме беззнакового кода */
		#else /* WITHDACSTRAIGHT */
			static const uint8_t gdacstraight = 0;	/* Требуется формирование кода для ЦАП в режиме знакового кода */
		#endif /* WITHDACSTRAIGHT */
		#if WITHTXINHDISABLE
			static const uint8_t gtxinhenable = 0;	/* запрещение реакции на вход tx_inh */
		#else /* WITHTXINHDISABLE */
			static const uint8_t gtxinhenable = 1;	/* разрешение реакции на вход tx_inh */
		#endif /* WITHTXINHDISABLE */
		static const struct paramdefdef xgdither =
		{
			QLABEL("ADC DITH"), 0, RJ_ON,	ISTEP1,	/* управление зашумлением в LTC2208 */
			ITEM_VALUE,
			0, 1,
			OFFSETOF(struct nvmap, gdither),
			getselector0, nvramoffs0, valueoffs0,
			NULL,
			& gdither,
			getzerobase,
			NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
		};
	#endif /* WITHDSPEXTDDC */

#endif /* WITHIF4DSP */

#if WITHMODEM
	static const uint_fast32_t modembr2int100 [] =	// Индекс в этой таблице хранится в gmodemspeed
	{
		3125,			// 31.25 baud		#0
		6250,			// 62.5 baud		#1
		125 * 100uL,	// 125 baud			#2
		150 * 100uL,	// 150 baud			#3
		250 * 100uL,	// 125 baud			#4
		300 * 100uL,	// 300 baud			#5
		500 * 100uL,	// 500 baud			#6
		600 * 100uL,	// 600 baud			#7
		750 * 100uL,	// 750 baud			$8
		1000 * 100uL,	// 1000 (1k) baud	#9
		1200 * 100uL,	// 1200 (1.2k) baud	#10
		2000 * 100uL,	// 2k baud			#11
		2400 * 100uL,	// 2,4k baud		#12
		3600 * 100uL,	// 3,6k baud		#13
		4000 * 100uL,	// 4,0k baud		#14
		4800 * 100uL,	// 4,8k baud		#15
		5000 * 100uL,	// 5,0k baud		#16
		5600 * 100uL,	// 5,6k baud		#17
		6000 * 100uL,	// 6,0k baud		#18
		6400 * 100uL,	// 6,4k baud		#19
		8000 * 100uL,	// 8,0k baud		#20
		9200 * 100uL,	// 9,2k baud		#21
		9600 * 100uL,	// 9,6k baud		#22
	};

	static uint_fast8_t gmodemspeed = 20;	// индекс в таблице скоростей передачи - #5: 300 baud, #7: 600 baud, #9: 1k baud
	static uint_fast8_t gmodemmode;		// применяемая модуляция

	uint_fast32_t hamradio_get_modem_baudrate100(void)
	{
		return modembr2int100 [gmodemspeed];
	}

	static const struct paramdefdef xgmodemmode =
	{
		QLABEL("DATA MOD"), 0, RJ_MDMMODE, 	ISTEP1,
		ITEM_VALUE,
		0, 1,			/* 0: BPSK, 1: QPSK */
		OFFSETOF(struct nvmap, gmodemmode),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gmodemmode,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgmodemspeed =
	{
		QLABEL("DATA SPD"), 2, RJ_MDMSPEED, 	ISTEP1,
		ITEM_VALUE,
		0, ARRAY_SIZE(modembr2int100) - 1,
		OFFSETOF(struct nvmap, gmodemspeed),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gmodemspeed,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

#endif /* WITHMODEM */

#endif /* WITHMENU */

static const uint_fast16_t actbring_time = 10;	// 1 second
static const uint_fast16_t swrbring_time = BOARD_ERRBEEP_LENGTH / 100;	// 0.6 second

//static uint_fast16_t actbring_afvolume;
//// Начать отображение текущего положения регулировки AF
//static void bring_afvolume(void)
//{
//	actbring_afvolume = actbring_time;
//}

//static uint_fast16_t actbring_rfvolume;
//// Начать отображение текущего положения регулировки RF
//static void bring_rfvolume(void)
//{
//	actbring_rfvolume = actbring_time;
//}

static const char * bring_swr_text = "---";
static uint_fast16_t actbring_swr;

static const char * bring_info_text = "---";
static uint_fast16_t actbring_info;

// Начать отображение перегруза по SWR
static void bring_swr(const char * label)
{
	PRINTF("bring_swr: %s\n", label);
	bring_swr_text = label;
	actbring_swr = swrbring_time;
	board_errbeep_enable(1);
}

// Начать отображение перегруза по SWR
static void bring_info(const char * label)
{
	PRINTF("bring_info: %s\n", label);
	bring_info_text = label;
	actbring_info = actbring_time;
}

///


static uint_fast16_t actbring_ENC1F;
static uint_fast16_t actbring_ENC2F;
static uint_fast16_t actbring_ENC3F;
static uint_fast16_t actbring_ENC4F;

static void bring_enc1f(void)
{
	actbring_ENC1F = actbring_time;
}

static void bring_enc2f(void)
{
	actbring_ENC2F = actbring_time;
}

static void bring_enc3f(void)
{
	actbring_ENC3F = actbring_time;
}

static void bring_enc4f(void)
{
	actbring_ENC4F = actbring_time;
}

// Вращали 3-й валкодер (ENC1F)
uint_fast8_t hamradio_get_bringENC1F(void)
{
	return actbring_ENC1F != 0;
}
// Вращали 3-й валкодер (ENC2F)
uint_fast8_t hamradio_get_bringENC2F(void)
{
	return actbring_ENC2F != 0;
}
// Вращали 3-й валкодер (ENC3F)
uint_fast8_t hamradio_get_bringENC3F(void)
{
	return actbring_ENC3F != 0;
}
// Вращали 3-й валкодер (ENC4F)
uint_fast8_t hamradio_get_bringENC4F(void)
{
	return actbring_ENC4F != 0;
}
// Была ошибка SWR ли что-то другое
uint_fast8_t hamradio_get_bringSWR(const char * * label)
{
	* label = bring_swr_text;
	return actbring_swr != 0;
}

uint_fast8_t hamradio_get_bringINFO(const char * * label)
{
	* label = bring_info_text;
	return actbring_info != 0;
}

///
static uint_fast8_t gmiddlepos [MODE_COUNT];

#if WITHIF4DSP

static uint_fast8_t gbwadjpos [MODE_COUNT];

typedef struct encfnitem_tag
{
	const void * ctx;
	int (* getlabel)(const void * ctx, char * buff, size_t count);
	int (* ondelta)(const void * ctx, int delta);
	int (* onholded)(const void * ctx, uint_fast8_t sel);
} encfnitem_t;


static int defholded(const void * ctx, uint_fast8_t sel)
{
	return 0;
}

static int defdelta(const void * ctx, int delta)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) ctx;
	if (pd == NULL)
		return 0;
	return param_rotate(pd, delta);
}

static int getlabelCWPITCH(const void * ctx, char * buff, size_t count)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) ctx;
	const int_fast32_t value = param_val(pd);
	int n = 0;
	n += local_snprintf_P(buff + n, count - n, "TONE:%d", (int) (value * 10));
	return n;
}

static int getlabeldefault(const void * ctx, char * buff, size_t count)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) ctx;
	ASSERT(pd);
	const int_fast32_t value = param_val(pd);
	int n = 0;

	n += param_formatabel(pd, buff + n, count - n, getlabelENCFN);
	n += param_format(pd, buff + n, count - n, value);
	return n;
}

static int getlabelRXBW(const void * ctx, char * buff, size_t count)
{
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	const uint_fast8_t submode = getsubmode(bi);
	const uint_fast8_t mode = submodes [submode].mode;
	unsigned nitems;
	const unsigned apos = gbwadjpos [mode];
	const struct paramdefdef * const pd = mdt [mode].bwmenu(& nitems) [gbwadjpos [mode]];
	if (nitems <= apos)
	{
		buff [0] = '\0';
		return 0;
	}
	const int_fast32_t value = param_val(pd);
	int n = 0;

	n += param_formatabel(pd, buff + n, count - n, getlabelENCFN);
	n += param_format(pd, buff + n, count - n, value);
	return n;
}

static int getlabelRFGAIN(const void * ctx, char * buff, size_t count)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) ctx;
	ASSERT(pd);
	const int_fast32_t value = param_val(pd);
	int n = 0;
	n += local_snprintf_P(buff + n, count - n, "RF:");
	n += param_formatpercents(pd, buff + n, count - n, value);
	return n;
}

static int getlabelAGCFENCE(const void * ctx, char * buff, size_t count)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) ctx;
	ASSERT(pd);
	const int_fast32_t value = param_val(pd);
	return local_snprintf_P(buff, count, "AGC:%+d", (int) value);
}

static int getlabelENC2F(const void * ctx, char * buff, size_t count)
{
	return local_snprintf_P(buff, count, "ENC2F");
}

static int getlabelENC3F(const void * ctx, char * buff, size_t count)
{
	return local_snprintf_P(buff, count, "ENC3F");
}

static int getlabelENC4F(const void * ctx, char * buff, size_t count)
{
	return local_snprintf_P(buff, count, "ENC4F");
}

static int bwadjdelta(const void * ctx, int delta)
{
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	const uint_fast8_t submode = getsubmode(bi);
	const uint_fast8_t mode = submodes [submode].mode;
	unsigned nitems;
	const unsigned apos = gbwadjpos [mode];
	const struct paramdefdef * const pd = mdt [mode].bwmenu(& nitems) [gbwadjpos [mode]];
	(void) ctx;
	if (nitems <= apos)
		return 0;
	return param_rotate(pd, delta);	// модификация и сохранение параметра
}

static int bwadjholded(const void * ctx, uint_fast8_t sel)
{
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	const uint_fast8_t submode = getsubmode(bi);
	const uint_fast8_t mode = submodes [submode].mode;
	unsigned nitems;
	const unsigned apos = gbwadjpos [mode];
	const struct paramdefdef * const pd = mdt [mode].bwmenu(& nitems) [gbwadjpos [mode]];
	(void) ctx;
	(void) sel;
	if (nitems <= apos)
		return 0;
	// modify gbwadjpos [mode]
	gbwadjpos [mode] = calc_next(gbwadjpos [mode], 0, nitems - 1);
	save_i8(RMT_BWADJPOS_BASE(mode), gbwadjpos [mode]);
	return 0;
}

static const encfnitem_t enclabelsENC1FN [] =
{
	{ & xafgain1, getlabeldefault, defdelta, defholded, },
	{ & xrfgain1, getlabeldefault, defdelta, defholded, },
	{ & xagcfence1, getlabelAGCFENCE, defdelta, defholded, },
#if KEYB_VELOCI24_V0_UA1ATD
	{ & xafbalance1, getlabeldefault, defdelta, defholded, },
#else
	{ & xafgain2, getlabeldefault, defdelta, defholded, },
#endif
};

static const encfnitem_t enclabelsENC2FN [] =
{
#if WITHELKEY
	{ & xgelkeywpm, getlabeldefault, defdelta, defholded, },
#endif /* WITHELKEY */
	{ & xgcwpitch10, getlabelCWPITCH, defdelta, defholded, },
#if KEYB_VELOCI24_V0_UA1ATD
	{ NULL, getlabelRXBW, bwadjdelta, bwadjholded, },
#else
	{ NULL, getlabelswitchbw, switchbwdelta, defholded, },
#endif
};

static const encfnitem_t enclabelsENC3FN [] =
{
	{ NULL, getlabelENC3F, defdelta, defholded, },
};

static const encfnitem_t enclabelsENC4FN [] =
{
	{ NULL, getlabelENC4F, defdelta, defholded, },
};

static uint8_t enc1f_sel;
static uint8_t enc2f_sel;
static uint8_t enc3f_sel;
static uint8_t enc4f_sel;

static const struct paramdefdef xenc1f_sel =
{
	QLABEL("enc1f_sel"), 0, RJ_UNSIGNED,	ISTEP1,		/* управление режимом NOTCH */
	ITEM_VALUE,
	0, ARRAY_SIZE(enclabelsENC1FN) - 1,
	OFFSETOF(struct nvmap, enc1f_sel),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& enc1f_sel,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xenc2f_sel =
{
	QLABEL("enc2f_sel"), 0, RJ_UNSIGNED,	ISTEP1,		/* управление режимом NOTCH */
	ITEM_VALUE,
	0, ARRAY_SIZE(enclabelsENC2FN) - 1,
	OFFSETOF(struct nvmap, enc2f_sel),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& enc2f_sel,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xenc3f_sel =
{
	QLABEL("enc3f_sel"), 0, RJ_UNSIGNED,	ISTEP1,		/* управление режимом NOTCH */
	ITEM_VALUE,
	0, ARRAY_SIZE(enclabelsENC3FN) - 1,
	OFFSETOF(struct nvmap, enc3f_sel),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& enc3f_sel,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xenc4f_sel =
{
	QLABEL("enc4f_sel"), 0, RJ_UNSIGNED,	ISTEP1,		/* управление режимом NOTCH */
	ITEM_VALUE,
	0, ARRAY_SIZE(enclabelsENC4FN) - 1,
	OFFSETOF(struct nvmap, enc4f_sel),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& enc4f_sel,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

/* получить надпись для отображения состояние ENC1F */
int hamradio_get_label_ENC1F(uint_fast8_t active, char * buff, size_t count)
{
	const encfnitem_t * const ei = & enclabelsENC1FN [param_val(& xenc1f_sel)];
	return ei->getlabel(ei->ctx, buff, count);
}

/* получить надпись для отображения состояние ENC2F */
int hamradio_get_label_ENC2F(uint_fast8_t active, char * buff, size_t count)
{
	const encfnitem_t * const ei = & enclabelsENC2FN [param_val(& xenc2f_sel)];
	return ei->getlabel(ei->ctx, buff, count);
}

/* получить надпись для отображения состояние ENC3F */
int hamradio_get_label_ENC3F(uint_fast8_t active, char * buff, size_t count)
{
	const encfnitem_t * const ei = & enclabelsENC3FN [param_val(& xenc3f_sel)];
	return ei->getlabel(ei->ctx, buff, count);
}

/* получить надпись для отображения состояние ENC4F */
int hamradio_get_label_ENC4F(uint_fast8_t active, char * buff, size_t count)
{
	const encfnitem_t * const ei = & enclabelsENC4FN [param_val(& xenc4f_sel)];
	return ei->getlabel(ei->ctx, buff, count);
}

#endif /* WITHIF4DSP */

///
static uint_fast16_t actbring_tuneA;

// Начать отображение текущей частоты на водопаде
static void bring_tuneA(void)
{
	actbring_tuneA = actbring_time;
}

// Разрешить отображение текущей частоты на водопаде
uint_fast8_t hamradio_get_bringtuneA(void)
{
	return actbring_tuneA != 0;
}

///
static uint_fast16_t actbring_tuneB;

// Начать отображение текущей частоты на водопаде
static void bring_tuneB(void)
{
	actbring_tuneB = actbring_time;
}

// Разрешить отображение текущей частоты на водопаде
uint_fast8_t hamradio_get_bringtuneB(void)
{
	return actbring_tuneB != 0;
}

static void bringtimers(void)
{
//	actbring_afvolume = actbring_afvolume ? (actbring_afvolume - 1) : 0;
//	actbring_rfvolume = actbring_rfvolume ? (actbring_rfvolume - 1) : 0;
	actbring_tuneA = actbring_tuneA ? (actbring_tuneA - 1) : 0;
	actbring_tuneB = actbring_tuneB ? (actbring_tuneB - 1) : 0;
	actbring_info = actbring_info ? (actbring_info - 1) : 0;	// информационные сообщения
	actbring_ENC1F = actbring_ENC1F ? (actbring_ENC1F - 1) : 0;	// енкодер ENC1F
	actbring_ENC2F = actbring_ENC2F ? (actbring_ENC2F - 1) : 0;	// енкодер ENC2F
	actbring_ENC3F = actbring_ENC3F ? (actbring_ENC3F - 1) : 0;	// енкодер ENC3F
	actbring_ENC4F = actbring_ENC4F ? (actbring_ENC4F - 1) : 0;	// енкодер ENC4F
	actbring_swr = actbring_swr ? (actbring_swr - 1) : 0;

	board_errbeep_enable(actbring_swr != 0);
}

#if WITHTX

// SWR=1 = озвращаем 0
uint_fast16_t tuner_get_swr0(uint_fast16_t fullscale, adcvalholder_t * pr, adcvalholder_t * pf)
{
	const uint_fast8_t fs = fullscale - TUS_SWRMIN;
	adcvalholder_t r;
	const adcvalholder_t f = board_getswrpair_filtered_tuner(& r, swrcalibr);

#if WITHSWRMTR
	// обновить кеш данных для дисплея
	board_adc_store_data(PWRMRRIX, f);
	board_adc_store_data(FWDMRRIX, f);
	board_adc_store_data(REFMRRIX, r);
#endif /* WITHSWRMTR */

	* pr = r;
	* pf = f;

	if (f < minforward)
		return 0;	// SWR=1
	else if (f <= r)
		return fs;		// SWR is infinite

	const uint_fast16_t swr10 = (uint_fast32_t) (f + r) * TUS_SWRMIN / (f - r) - TUS_SWRMIN;
	return swr10 > fs ? fs : swr10;
}

// Used with WITHMGLOOP
unsigned get_swr_cached(unsigned rangemax)
{
	uint_fast16_t swr10; 		// swr10 = 0..30 for swr 1..4
	adcvalholder_t forward, reflected;

	ASSERT(rangemax > SWRMIN);
	forward = board_getswrmeter_cached(& reflected, swrcalibr);

	// рассчитанное  значение
	if (forward < minforward)
		swr10 = SWRMIN;				// SWR=1
	else if (forward <= reflected)
		swr10 = rangemax;		// SWR is infinite
	else
		swr10 = (forward + reflected) * SWRMIN / (forward - reflected);
	return swr10;
}

// Used with WITHMGLOOP
unsigned hamradio_get_pwr(void)
{
	uint_fast8_t pwrtrace;
	uint_fast8_t pwr = board_getpwrmeter(& pwrtrace);

	if (pwrtrace > maxpwrcali)
		pwrtrace = maxpwrcali;

	return pwrtrace * 100 / maxpwrcali;
}
#endif /* WITHTX */

static LCLSPINLOCK_t boardupdatelock;

#if WITHAUTOTUNER

enum phases
{
	PHASE_ABORT,
	PHASE_DONE,
	PHASE_CONTINUE
};

static uint_fast8_t tuner_bp;
static uint_fast8_t tuner_ant;

static void board_set_tuner_group(void)
{
	//PRINTF(PSTR("tuner: CAP=%-3d, IND=%-3d, TYP=%d, bypass=%d\n"), tunercap, tunerind, tunertype, ! tunerwork);
	// todo: добавить учет включенной антенны
	board_set_tuner_C(tunercap);
	board_set_tuner_L(tunerind);
	board_set_tuner_type(tunertype);
	board_set_tuner_bypass(! tunerwork);
	board_set_mla_paramC(mlaparamc);
}

// выдача параметров на тюнер
static void updateboard_tuner(void)
{
#if WITHTOUCHGUI
	board_set_tuner_group();
#else
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
	board_set_tuner_group();
	IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
#endif /* WITHTOUCHGUI */
	board_update();		/* вывести забуферированные изменения в регистры */
}


// SWR=1: return 100
// no power: return 0
unsigned n7ddc_get_swr(void)
{
	const uint_fast8_t fs = 900;
	adcvalholder_t r;
	const adcvalholder_t f = board_getswrpair_filtered_tuner(& r, swrcalibr);

	// обновить кеш данных для дисплея
	{
		board_adc_store_data(PWRMRRIX, f);
		board_adc_store_data(FWDMRRIX, f);
		board_adc_store_data(REFMRRIX, r);
	}

	if (f < minforward)
	{
		PRINTF("n7ddc_get_swr: No forward power (f=%u,r=%u,mf=%d),L=%u,C=%u,T=%u,work=%u\n", f, r, minforward, tunerind, tunercap, tunertype, tunerwork);
		return 0;	// алгоритм тюнера рассматривает эту ситуацию как "нет сигнала"
	}
	else if (f <= r)
		return fs;		// SWR is infinite

	const uint_fast16_t swr10 = (uint_fast32_t) (f + r) * 100 / (f - r);
	unsigned result = swr10 > fs ? fs : swr10;
	PRINTF("n7ddc_get_swr: swr=%u (f=%u,r=%u),L=%u,C=%u,T=%u,work=%u\n", result, f, r, tunerind, tunercap, tunertype, tunerwork);
	return result;
}

static void printtunerstate(const char * title, uint_fast16_t swr, adcvalholder_t r, adcvalholder_t f)
{
	PRINTF("%s: L=%u,C=%u,ty=%u,fw=%u,ref=%u,swr=%u.%02u\n",
		title,
		(unsigned) tunerind, (unsigned) tunercap, (unsigned) tunertype,
		(unsigned) f,
		(unsigned) r,
		(unsigned) (swr + TUS_SWRMIN) / TUS_SWRMIN,
		(unsigned) (swr + TUS_SWRMIN) % TUS_SWRMIN);
}

uint_fast16_t tuner_get_swr(const char * title, uint_fast16_t fullscale, adcvalholder_t * pr, adcvalholder_t * pf)
{
	adcvalholder_t r;
	adcvalholder_t f;
	const uint_fast16_t swr = tuner_get_swr0(fullscale, & r, & f);

	* pr = r;
	* pf = f;
	printtunerstate(title, swr, r, f);
	return swr;
}

// Если прервана настройка - возврат не-0
static uint_fast8_t tuneabort(void)
{
	uint_fast16_t kbch;
	uint_fast8_t kbready;

	// todo: не работает на дисплеях с off screen composition.
	// счетчик перебора сбрасывается в 0 - и до обновления экрана дело не доходит.

	txreq_process();	/* обработка запросов */
	processmessages(& kbch, & kbready);	// CAT?
	if (! txreq_getreqautotune(& txreqst0))
		return 1;
	if (kbready != 0)
	{
		switch (kbch)
		{
		case KBD_CODE_ATUBYPASS:
		case KBD_CODE_ATUSTART:
			return 1;
		}
	}
	return 0;
}

static void storetuner(uint_fast8_t bp, uint_fast8_t ant)
{
	ASSERT(bp < BANDPROPS_COUNT);
	PRINTF("storetuner: L=%u,C=%u,T=%u\n", tunerind, tunercap, tunertype);
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunercap), tunercap);
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunerind), tunerind);
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunertype), tunertype);
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunerwork), tunerwork);
	save_i16(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].mlaparamc), mlaparamc);
}

static void loadtuner(uint_fast8_t bp, uint_fast8_t ant)
{
	ASSERT(bp < BANDPROPS_COUNT);
	tunercap = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunercap), CMIN, CMAX, tunercap);
	tunerind = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunerind), LMIN, LMAX, tunerind);
	tunertype = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunertype), 0, KSCH_COUNT - 1, tunertype);
	tunerwork = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].tunerwork), 0, 1, 0);	// в новых диапазонах - тоюнер не включаем по умолчанию
	mlaparamc = loadvfy16up(OFFSETOF(struct nvmap, bandprops [bp].otxants [ant].mlaparamc), 0, MLAPARAMC_MAX, 0);	// в новых диапазонах - тоюнер не включаем по умолчанию
}

// ожидание требуемого времени после выдачи параметров на тюнер.
static void tuner_waitadc(void)
{
	local_delay_ms(gtunerdelay);
}

#if WITHAUTOTUNER_N7DDCALGO

// Set tuner parameters, wait tuner ADC delay
void n7ddc_settuner(unsigned inductors, unsigned capcitors, unsigned type)
{
	tunerind = inductors;
	tunercap = capcitors;
	tunertype = type;

	updateboard_tuner();
	tuner_waitadc();
}


static void auto_tune0_init(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t tx = 1;
	const uint_fast8_t bi = getbankindex_tx(tx);
	const uint_fast32_t freq = gdialfreqs [bi];
	tuner_bp = getfreqband(freq, bandset_no_check);
	tuner_ant = geteffantenna(freq);
}

// Обновление изображения в процессе выполнения согласования
// non-zero for cancel tuning process
static int n7ddc_display(void * ctx)
{
	return tuneabort();
}

static enum phases auto_tune0(void)
{
#if WITHTX
	switch (n7ddc_tune(gn7ddclinearC, gn7ddclinearL, n7ddc_display, NULL))
	{
	default:
	case N7DDCTUNE_ABORT:
		txreq_rx(& txreqst0, "ABT");
		return PHASE_ABORT; // восстановление будет в auto_tune3
	case N7DDCTUNE_ERROR:
		txreq_rx(& txreqst0, "ERR");
		return PHASE_ABORT; // восстановление будет в auto_tune3
	case N7DDCTUNE_OK:
		return PHASE_DONE; // сохранение будет в auto_tune2
	}
#else /* WITHTX */
	txreq_rx(& txreqst0, "ABT");
	return PHASE_ABORT; // восстановление будет в auto_tune3
#endif /* WITHTX */
}

static void auto_tune1_init(void)
{
}

static enum phases auto_tune1(void)
{
	return PHASE_DONE;
}

static void auto_tune2_init(void)
{
}

// save to nvram
static void auto_tune2(void)
{
	storetuner(tuner_bp, tuner_ant);
}

#else /* WITHAUTOTUNER_N7DDCALGO */


// что удалось достичь в результате перебора
typedef struct tunerstate
{
	uint8_t tunercap, tunerind, tunertype;
	uint16_t swr;	// values 0..190: SWR = 1..20
	adcvalholder_t f, r;
} tus_t;

static tus_t tunerstatuses [KSCH_COUNT];

static void scanminLk_init(void)
{

}


// Перебор значений L в поиске минимума SWR
// Если прервана настройка - возврат не-0
static uint_fast8_t scanminLk(tus_t * tus)
{
	uint_fast8_t bestswrvalid = 0;

	PRINTF("scanminLk start ****************\n");
	for (tunerind = LMIN; tunerind <= LMAX; ++ tunerind)
	{
		if (tuneabort())
			return 1;
		updateboard_tuner();
		tuner_waitadc();
		adcvalholder_t r;
		adcvalholder_t f;
		const uint_fast16_t swr = tuner_get_swr("scanminLk", TUS_SWRMAX, & r, & f);

		if ((bestswrvalid == 0) || (tus->swr > swr))
		{
			// Измерений ещё небыло или это полоэение обеспечивает лучше КСВ
			tus->swr = swr;
			tus->tunerind = tunerind;
			tus->r = r;
			tus->f = f;
			bestswrvalid = 1;
			PRINTF("scanminLk: best ty=%u, L=%u, C=%u\n", tunertype, tunerind, tunercap);
		}
	}
	tunerind = tus->tunerind;	// лучшее запомненное
	PRINTF("scanminLk done ****************\n");
	return 0;
}

static void scanminCk_init(void)
{

}

// Перебор значений C в поиске минимума SWR
// Если прервана настройка - возврат не-0
static uint_fast8_t scanminCk(tus_t * tus)
{
	uint_fast8_t bestswrvalid = 0;

	PRINTF("scanminCk start ****************\n");
	for (tunercap = CMIN; tunercap <= CMAX; ++ tunercap)
	{
		if (tuneabort())
			return 1;
		updateboard_tuner();
		tuner_waitadc();
		adcvalholder_t r;
		adcvalholder_t f;
		const uint_fast16_t swr = tuner_get_swr("scanminCk", TUS_SWRMAX, & r, & f);

		if ((bestswrvalid == 0) || (tus->swr > swr))
		{
			// Измерений ещё небыло или это полоэение обеспечивает лучше КСВ
			tus->swr = swr;
			tus->tunercap = tunercap;
			tus->r = r;
			tus->f = f;
			bestswrvalid = 1;
			PRINTF("scanminCk: best ty=%u, L=%u, C=%u\n", tunertype, tunerind, tunercap);
		}
	}
	tunercap = tus->tunercap;	// лучшее запомненное
	PRINTF("scanminCk done ****************\n");
	return 0;
}

// Выбираем наилучший результат согласования
static uint_fast8_t findbestswr(const tus_t * v, uint_fast8_t n)
{
	uint_fast8_t i;
	uint_fast8_t best = 0;
	if (n < 2)
		return best;
	for (i = 1; i < n; ++ i)
	{
		if (v [i].swr < v [best].swr)
			best = i;
	}
	return best;
}

static void auto_tune0_init(void)
{
}
// 1 - aborted
static enum phases auto_tune0(void)
{
	const uint_fast8_t bandset_no_check = 0;
	unsigned ndummies;
	const uint_fast8_t tx = 1;
	const uint_fast8_t bi = getbankindex_tx(tx);
	const uint_fast32_t freq = gdialfreqs [bi];
	tuner_bp = getfreqband(freq, bandset_no_check);
	tuner_ant = geteffantenna(freq);

	PRINTF(PSTR("auto_tune start\n"));
	for (ndummies = 5; ndummies --; )
	{
		if (tuneabort())
			return PHASE_ABORT; //goto aborted;
		tuner_waitadc();
		adcvalholder_t r;
		adcvalholder_t f;
		const uint_fast16_t swr = tuner_get_swr("dummy", TUS_SWRMAX, & r, & f);
		tuner_waitadc();
	}
	return PHASE_DONE;
}


static void auto_tune1_init(void)
{
	tunertype = 0;
}

// 1 - aborted
static enum phases auto_tune1(void)
{

	// Попытка согласовать двумя схемами

	tunerstatuses [tunertype].tunertype = tunertype;
	tunerind = LMIN;
	if (tunertype == 0)
	{
		PRINTF("tuner: ty=%u, scan capacitors\n", (unsigned) tunertype);
		scanminCk_init();
		if (scanminCk(& tunerstatuses [tunertype]) != 0)
			return PHASE_ABORT; //goto aborted;
		PRINTF("scanminCk finish: C=%u\n", tunercap);
		updateboard_tuner();
	}
	else
	{
		tunerstatuses [1] = tunerstatuses [0];
		tunerstatuses [1].tunertype = tunertype;
	}

	// проверка - а может уже нашли подходяшее согласование?
	////if (tunerstatuses [tunertype].swr <= TUS_SWR1p1)
	////	goto NoMoreTune;

	PRINTF("tuner: ty=%u, scan inductors\n", (unsigned) tunertype);
	scanminLk_init();
	if (scanminLk(& tunerstatuses [tunertype]) != 0)
		return PHASE_ABORT; //goto aborted;
	PRINTF("scanminLk finish: L=%u\n", tunerind);
	updateboard_tuner();

	// проверка - а может уже нашли подходяшее согласование?
	////if (tunerstatuses [tunertype].swr <= TUS_SWR1p1)
	////	goto NoMoreTune;

	return (++ tunertype >= KSCH_COUNT) ? PHASE_DONE : PHASE_CONTINUE;
}

static unsigned tuner_cshindex;

static void auto_tune2_init(void)
{
	// Выбираем наилучший результат согласования
	tuner_cshindex = findbestswr(tunerstatuses, sizeof tunerstatuses / sizeof tunerstatuses [0]);
	PRINTF(PSTR("auto_tune loop done\n"));
	printtunerstate("Selected 1", tunerstatuses [tuner_cshindex].swr, tunerstatuses [tuner_cshindex].r, tunerstatuses [tuner_cshindex].f);
	tunertype = tunerstatuses [tuner_cshindex].tunertype;
	tunerind = tunerstatuses [tuner_cshindex].tunerind;
	tunercap = tunerstatuses [tuner_cshindex].tunercap;
	scanminCk_init();
}

// save to nvram
static void auto_tune2(void)
{
	if (scanminCk(& tunerstatuses [tuner_cshindex]) != 0)
		return;// PHASE_ABORT; //goto aborted;
	printtunerstate("Selected 2", tunerstatuses [tuner_cshindex].swr, tunerstatuses [tuner_cshindex].r, tunerstatuses [tuner_cshindex].f);
	// Устанавливаем аппаратуру в состояние при лучшем результате
	tunertype = tunerstatuses [tuner_cshindex].tunertype;
	tunerind = tunerstatuses [tuner_cshindex].tunerind;
	tunercap = tunerstatuses [tuner_cshindex].tunercap;
	updateboard_tuner();
	PRINTF(PSTR("auto_tune stop\n"));
////NoMoreTune:
	storetuner(tuner_bp, tuner_ant);
}

#endif /* WITHAUTOTUNER_N7DDCALGO */

// aborting - restore tuner state from saved
static void auto_tune3(void)
{
	tunerwork = 1;	// всегда единица (сохранилось в начале настройки)
	tunercap = loadvfy8up(OFFSETOF(struct nvmap, bandprops [tuner_bp].otxants [tuner_ant].tunercap), CMIN, CMAX, tunercap);
	tunerind = loadvfy8up(OFFSETOF(struct nvmap, bandprops [tuner_bp].otxants [tuner_ant].tunerind), LMIN, LMAX, tunerind);
	tunertype = loadvfy8up(OFFSETOF(struct nvmap, bandprops [tuner_bp].otxants [tuner_ant].tunertype), 0, KSCH_COUNT - 1, tunertype);
	updateboard_tuner();
}

#endif /* WITHAUTOTUNER */

#if defined(NVRAM_TYPE) && (NVRAM_TYPE != NVRAM_TYPE_NOTHING)

static void fillrelaxedsign(uint8_t * tsign)
{
	const uint_fast32_t key = sizeof (struct nvmap);
	ASSERT(sizeof nvramsign == 8);

	tsign [0] = (uint8_t) (key >> 24);
	tsign [1] = (uint8_t) (key >> 16);
	tsign [2] = (uint8_t) (key >> 8);
	tsign [3] = (uint8_t) (key >> 0);
	tsign [4] = (uint8_t) ~ (key >> 24);
	tsign [5] = (uint8_t) ~ (key >> 16);
	tsign [6] = (uint8_t) ~ (key >> 8);
	tsign [7] = (uint8_t) ~ (key >> 0);
}

/* проверка совпадения сигнатуры в энергонезависимой памяти.
   0 - совпадает,
	 не-0 - отличается
	 */
static uint_fast8_t
verifynvramsignature(void)
{
#if WITHKEEPNVRAM

	/* ослабить проверку совпадения версий прошивок для стирания NVRAM */
	uint8_t tsign [sizeof nvramsign];
	uint_fast8_t i;

	fillrelaxedsign(tsign);
	for (i = 0; i < (sizeof nvramsign - 1); ++ i)
	{
		const char c = restore_i8(RMT_SIGNATURE_BASE(i));
		if (c != tsign [i])
		{
			return 1;	/* есть отличие */
		}
	}
	return 0;	/* сигнатура совпадает */

#else /* WITHKEEPNVRAM */

	uint_fast8_t i;
	for (i = 0; i < (sizeof nvramsign - 1); ++ i)
	{
		const char c = restore_i8(RMT_SIGNATURE_BASE(i));
		if (c != nvramsign [i])
		{
			return 1;	/* есть отличие */
		}
	}
	return 0;	/* сигнатура совпадает */

#endif /* WITHKEEPNVRAM */
}

static void
initnvramsignature(void)
{
#if WITHKEEPNVRAM
	/* ослабить проверку совпадения версий прошивок для стирания NVRAM */
	uint8_t tsign [sizeof nvramsign];
	uint_fast8_t i;

	fillrelaxedsign(tsign);

	for (i = 0; i < sizeof nvramsign - 1; ++ i)
	{
		save_i8(RMT_SIGNATURE_BASE(i), tsign [i]);
	}
#else /* WITHKEEPNVRAM */
	uint_fast8_t i;

	for (i = 0; i < sizeof nvramsign - 1; ++ i)
	{
		save_i8(RMT_SIGNATURE_BASE(i), nvramsign [i]);
	}
#endif /* WITHKEEPNVRAM */
}

/* проверка совпадения тестовой сигнатуры в энергонезависимой памяти.
   0 - совпадает,
	 не-0 - отличается
	 */
static uint_fast8_t
verifynvrampattern(void)
{
	//const uint_fast32_t c32a = restore_i32(RMT_SIGNATURE_BASE(0));
	//const uint_fast32_t c32b = restore_i32(RMT_SIGNATURE_BASE(4));
	//PRINTF(PSTR("verifynvrampattern: c32a=%08lX c32b=%08lX\n"), c32a, c32b);
	uint_fast8_t i;
	for (i = 0; i < (sizeof nvramsign - 1); ++ i)
	{
		const char c = restore_i8(RMT_SIGNATURE_BASE(i));
		//PRINTF(PSTR("verifynvrampattern: pattern[%u]=%02X, mem=%02X\n"), i, (unsigned char) nvrampattern [i], (unsigned char) c);
		if (c != nvrampattern [i])
		{
			return 1;	/* есть отличие */
		}
	}
	return 0;	/* сигнатура совпадает */
}

static void
initnvrampattern(void)
{
	uint_fast8_t i;

	for (i = 0; i < sizeof nvramsign - 1; ++ i)
	{
		save_i8(RMT_SIGNATURE_BASE(i), nvrampattern [i]);
	}
}

#endif /* defined(NVRAM_TYPE) && (NVRAM_TYPE != NVRAM_TYPE_NOTHING) */

#if WITHRTTY

static uint16_t grttybaudrate10 = 500;	// rtty baudrate в десятых долях
static const struct paramdefdef xgrttybaudrate10 = {
	QLABEL("BAUD"),  1, RJ_UNSIGNED, ISTEP5,
	ITEM_VALUE,
	100, 24000,						/* 10..2400 baud */
	OFFSETOF(struct nvmap, grttybaudrate10),
	getselector0, nvramoffs0, valueoffs0,
	& grttybaudrate10,
	NULL,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};


static uint16_t grttyshift = 450;	// Default RTTY frequency shift

static const struct paramdefdef xgrttyshift = {
	QLABEL("SHIFT"),  0, RJ_UNSIGNED, ISTEP5,
	ITEM_VALUE,
	50, 1500,
	OFFSETOF(struct nvmap, grttyshift),
	getselector0, nvramoffs0, valueoffs0,
	& grttyshift,
	NULL,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static uint8_t grttyinverted = 1;	// Default RTTY frequency shift is negative

static const struct paramdefdef xgrttyinverted = {
	QLABEL("INVERTED"),  0, RJ_YES, ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, grttyinverted),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& grttyinverted,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHRTTY */

// Возвращает признак работы в LSB данного режима.
static uint_fast8_t
getsubmodelsb(
	uint_fast8_t submode,
	uint_fast8_t forcelsb
	)
{
	const uint_fast8_t flags = submodes [submode].qflags;
#if WITHMODESETSMART
	if ((flags & QMODEF_SMARTLSB) != 0)
		return forcelsb;
#endif /* WITHMODESETSMART */
	return (flags & QMODEF_HARDLSB) != 0;
}

#if WITHCAT

enum
{
	CATSTATEO_HALTED,
	CATSTATEO_SENDREADY,
	CATSTATEO_WAITSENDREPLAY	/* обработчик поставил ответ на передачу - пока не закончится */
};

#endif /* WITHCAT */

#if WITHCAT

/* поиск по кенвудовскому номеру */
static uint_fast8_t
findkenwoodsubmode(uint_fast8_t catmode, uint_fast8_t defsubmode)
{
	uint_fast8_t submode;

	for (submode = 0; submode < (sizeof submodes / sizeof submodes [0]); submode ++)
	{
		const uint_fast8_t v = submodes [submode].qcatmodecode;
		if (v == UINT8_MAX)
			continue;		/* на этот режим через CAT не переключиться */
		if (v == catmode)
			return submode;
	}
	return defsubmode;
}

/* поиск по коду Yaesu */
static uint_fast8_t
findyesusubmode(uint_fast8_t ycatmode, uint_fast8_t defsubmode)
{
	uint_fast8_t submode;

	for (submode = 0; submode < (sizeof submodes / sizeof submodes [0]); submode ++)
	{
		const uint_fast8_t v = submodes [submode].ycatmodecode;
		if (v == UINT8_MAX)
			continue;		/* на этот режим через CAT не переключиться */
		if (v == ycatmode)
			return submode;
	}
	return defsubmode;
}

// Эта команда протокола CAT не возвращает полосу пропускания для SSB режимов.
// TODO: доделать для реальной работы
static uint_fast16_t
getkenwoodfw(
	uint_fast8_t submode,	// current submode
	uint_fast8_t fi)	// filter index
{
	return submodes [submode].qcatwidth;
}

#endif /* WITHCAT */

#if WITHLCDBACKLIGHT || WITHKBDBACKLIGHT

#define WITHDIMMTIMEMAX 480

#ifdef WITHDIMMTIMEDEF
static uint16_t gdimmtime = WITHDIMMTIMEDEF;	/* количество секунд до гашения индикатора, 0 - не гасим. Регулируется из меню. */
#else /* WITHDIMMTIMEDEF */
static uint16_t gdimmtime = WITHDIMMTIMEMAX;	/* количество секунд до гашения индикатора, 0 - не гасим. Регулируется из меню. */
#endif /* WITHDIMMTIMEDEF */

static const struct paramdefdef xgdimmtime =
{
	QLABEL3("DIMM TIM", "Dimmer Time", "DIMM TIM"),  0, RJ_UNSIGNED, ISTEP5,
	ITEM_VALUE,
	0, WITHDIMMTIMEMAX,
	OFFSETOF(struct nvmap, gdimmtime),
	getselector0, nvramoffs0, valueoffs0,
	& gdimmtime,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#endif /* WITHLCDBACKLIGHT || WITHKBDBACKLIGHT */

#if WITHFANTIMER

#define FANPATIMEMAX	240
#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
static uint8_t gfanpatempflag = 1;	/* */
static uint8_t gfanpaontemp = 45;	/* температура включения вентилятора */
static uint8_t gfanpaofftemp = 35;	/* температура выключения вентилятора */
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */

static uint8_t gfanpatime = 25;	/* количество секунд до выключения вентилятора после передачи, 0 - не гасим. Регулируется из меню. */
static uint_fast8_t fanpacount = FANPATIMEMAX;
static uint_fast8_t fanpaflag = 1;	/* не-0: выключить вентилятор. */
static uint_fast8_t fanpaflagch;	/* не-0: изменилось состояние fanpaflag */
	#if WITHFANPWM
		static uint16_t gfanpapwm = WITHFANPWMMAX;
	#endif /* WITHFANPWM */

#endif /* WITHFANTIMER */
#if WITHFANTIMER
#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
		static const struct paramdefdef xgfanpatempflag = {
		QLABEL3("FAN TEMP", "FAN Temp", "FAN TEMP"), 0, RJ_ON,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, gfanpatempflag),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gfanpatempflag,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgfanpaofftemp = {
		QLABEL3("FAN TMIN", "FAN T Min", "FAN TMIN"),  0, RJ_SIGNED,	ISTEP1,
		ITEM_VALUE,
		10, 70,
		OFFSETOF(struct nvmap, gfanpaofftemp),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gfanpaofftemp,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xgfanpaontemp = {
		QLABEL3("FAN TMAX", "FAN T Max", "FAN TMAX"),  0, RJ_SIGNED,	ISTEP1,
		ITEM_VALUE,
		10, 70,
		OFFSETOF(struct nvmap, gfanpaontemp),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gfanpaontemp,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */
	static const struct paramdefdef xgfanpatime = {
		QLABEL3("FAN TIME", "FAN Time", "FAN TIME"),  0, RJ_UNSIGNED,	ISTEP5,
		ITEM_VALUE,
		0, FANPATIMEMAX,
		OFFSETOF(struct nvmap, gfanpatime),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& gfanpatime,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	#if WITHFANPWM
	static const struct paramdefdef xgfanpapwm = {
		QLABEL3("FAN FLOW", "FAN Flow", "FAN FLOW"),  0, RJ_UNSIGNED,	ISTEP1,
		ITEM_VALUE,
		WITHFANPWMMIN, WITHFANPWMMAX,
		OFFSETOF(struct nvmap, gfanpapwm),
		getselector0, nvramoffs0, valueoffs0,
		& gfanpapwm,
		NULL,
		getzerobase, /* складывается со смещением и отображается */
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	#endif /* WITHFANPWM */
#endif /* WITHFANTIMER */


#if WITHSLEEPTIMER

static uint8_t gsleeptime;	/* количество минут до выключения, 0 - не выключаем. Регулируется из меню. */
static const struct paramdefdef xgsleeptime =
{
	QLABEL3("SLEEPTIM", "Sleep Time", "SLEEPTIM"),  0, RJ_UNSIGNED, ISTEP5,
	ITEM_VALUE,
	0, 240,
	OFFSETOF(struct nvmap, gsleeptime),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gsleeptime,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#else
	//enum { sleepstate = 0 };

#endif /* WITHSLEEPTIMER */

#if WITHSLEEPTIMER
static int_fast32_t sleepcount;	/* счетчик в секундах */
static uint_fast8_t sleepstatechanged;	/* не-0: изменилось состояние sleepstate */
#endif /* WITHSLEEPTIMER */

#if WITHLCDBACKLIGHT || WITHKBDBACKLIGHT
static int_fast32_t dimmcount;
static uint_fast8_t dimmstatechanged;	/* не-0: изменилось состояние dimmstate */
#endif /* WITHLCDBACKLIGHT || WITHKBDBACKLIGHT */

/* Произошла какая-то активность со стороны пользователя, зажигаем подсветку.
	если было состояние "сна" - возвращаем 1 */
static uint_fast8_t
board_wakeup(void)
{
	uint_fast8_t r = 0;
#if WITHLCDBACKLIGHT || WITHKBDBACKLIGHT
	dimmcount = 0;		/* счётчик времени неактивности */
	if (dimmstate != 0)
	{
		dimmstate = 0;
		dimmstatechanged = 1;
		r = 1;
	}
#endif /* WITHLCDBACKLIGHT || WITHKBDBACKLIGHT */
#if WITHSLEEPTIMER
	sleepcount = 0;		/* счётчик времени неактивности */
	if (sleepstate != 0)
	{
		sleepstate = 0;
		sleepstatechanged = 1;
		r = 1;
	}
#endif /* WITHSLEEPTIMER */
	return r;
}

#if 0
static const uint_fast8_t ssb_steps10 [] =
{
	1,	/* 10 Hz */
	5,	/* 50 Hz */
	10,	/* 100 Hz */
};
static const uint_fast8_t am_steps10 [] =
{
	10,	/* 100 Hz */
	50,	/* 500 Hz */
	100,/* 1 kHz */
	125,/* 1.25 kHz */
	150,/* 1.5 kHz - for 9 kHz implementation */
	250,/* 2.5 kHz */
};
#endif


#if WITHAMHIGHKBDADJ


/* Изменение верхнего среза полосы пропускания в установленном режиме */
static void
uif_key_click_amfmbandpassup(void)
{
	const struct modetempl * const pmodet = getmodetempl(gsubmode);
	const uint_fast8_t bwseti = pmodet->bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме
	const uint_fast8_t pos = bwsetpos [bwseti];
	bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	//if (p->type != BWSET_PAIR)
	//	return;

	switch (p->type)
	{
	case BWSET_SINGLE:
		p->left10_width10 = nextfreq(p->left10_width10, p->left10_width10 + p->limits->granulationleft, p->limits->granulationleft, p->limits->left10_width10_high + 1);
		save_i8(RMT_BWPROPSLEFT_BASE(p->bwpropi), p->left10_width10);	// верхний срез фильтра НЧ в сотнях герц
		updateboard();
		break;

	default:
	case BWSET_PAIR:
		p->right100 = nextfreq(p->right100, p->right100 + p->limits->granulationright, p->limits->granulationright, p->limits->right100_high + 1);
		save_i8(RMT_BWPROPSRIGHT_BASE(p->bwpropi), p->right100);	// верхний срез фильтра НЧ в сотнях герц
		updateboard();
		break;
	}

}

/* Изменение верхнего среза полосы пропускания в установленном режиме */
static void
uif_key_click_amfmbandpassdown(void)
{
	const struct modetempl * const pmodet = getmodetempl(gsubmode);
	const uint_fast8_t bwseti = pmodet->bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме
	const uint_fast8_t pos = bwsetpos [bwseti];
	bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	//if (p->type != BWSET_PAIR)
	//	return;

	switch (p->type)
	{
	case BWSET_SINGLE:
		p->left10_width10 = prevfreq(p->left10_width10, p->left10_width10 - p->limits->granulationleft, p->limits->granulationleft, p->limits->left10_width10_low);
		save_i8(RMT_BWPROPSLEFT_BASE(p->bwpropi), p->left10_width10);	// верхний срез фильтра НЧ в сотнях герц
		updateboard();
		break;

	default:
	case BWSET_PAIR:
		p->right100 = prevfreq(p->right100, p->right100 - 1, p->limits->granulationright, p->limits->right100_low);
		save_i8(RMT_BWPROPSRIGHT_BASE(p->bwpropi), p->right100);	// верхний срез фильтра НЧ в сотнях герц
		updateboard();
		break;
	}

}

/* текущее значение верхнего среза полосы пропускания в установленном режиме (в десятках герц) */
uint_fast8_t hamradio_get_amfm_highcut10_value(uint_fast8_t * flag)
{
	const struct modetempl * const pmodet = getmodetempl(gsubmode);
	const uint_fast8_t bwseti = pmodet->bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме
	const uint_fast8_t pos = bwsetpos [bwseti];
	bwprop_t * const p = bwsetsc [bwseti].prop [pos];

	switch (p->type)
	{
	case BWSET_SINGLE:
		* flag = 1;//p->type == BWSET_PAIR;
		return p->left10_width10;
		break;
	default:
	case BWSET_PAIR:
		* flag = 1;//p->type == BWSET_PAIR;
		return p->right100 * 10;
		break;
	}
}
#endif /* WITHAMHIGHKBDADJ */


static uint_fast8_t gpoweronhold = 1;	/* выдать "1" на выход удержания питания включенным */

#if ! WITHISBOOTLOADER

static void
uif_pwbutton_press(void)
{
	txreq_rx(& txreqst0, NULL);	// переходим на приём
	gpoweronhold = 0;
	sleepstate = 1;
	updateboard();
}

// проверка, используется ли описатель диапазона с данным кодом в текущей конфигурации.
// Возврат 0 - не используется
static uint_fast8_t
existingband(
	uint_fast8_t b,	// код диапазона
	uint_fast8_t bandsetbcast,
	uint_fast8_t bandset_no_check
	)
{
	const uint_fast8_t bandset = get_band_bandset(b);

	if (get_band_bottom(b) >= TUNE_TOP || get_band_top(b) < TUNE_BOTTOM)
		return 0;

	if (bandset_no_check)
		return 1;

	switch (bandset)
	{
	default:
	case BANDSETF_ALL:
		return 1;		// используется всегда
	case BANDSETF_HAM:
		return ! bandsetbcast;
	case BANDSETF_HAMWARC:
		return bandsethamwarc && ! bandsetbcast;
	case BANDSETF_BCAST:
		return bandsetbcast;
	case BANDSETF_CB:
		return bandset11m;
#if TUNE_6MBAND
	case BANDSETF_6M:
		return bandset6m && ! bandsetbcast;		// используется или нет - определяется параметром
#endif /* TUNE_6MBAND */
#if TUNE_4MBAND
	case BANDSETF_4M:
		return bandset4m && ! bandsetbcast;		// используется или нет - определяется параметром
#endif /* TUNE_4MBAND */

	// 144 и 430 разрешаются одним пунктом в меню.
#if TUNE_2MBAND
	case BANDSETF_2M:
		return bandset2m && ! bandsetbcast;		// используется или нет - определяется параметром
#endif /* TUNE_2MBAND */
#if TUNE_07MBAND
	case BANDSETF_07M:
		return bandset2m && ! bandsetbcast;		// используется или нет - определяется параметром
#endif /* TUNE_2MBAND */
	}
}

static uint_fast8_t
existingbandsingle(
	uint_fast8_t b,	// код диапазона
	uint_fast8_t bandsetbcast
	)
{
	const uint_fast8_t bandset_no_check = 0;
	if (existingband(b, 0, bandset_no_check) && existingband(b, 1, bandset_no_check))
		return bandsetbcast;	// BANDSETF_ALL
	return existingband(b, bandsetbcast, bandset_no_check);
}

static void
verifyband(const vindex_t b)
{
	ASSERT(b != ((vindex_t) - 1));
}


#if XVTR_NYQ1
// Частота из лююой зоны найквиста преобразуется в первую
static uint_fast32_t FQMODEL_TUNING_TO_NYQ1(uint_fast32_t f)
{
	uint_fast32_t f1 = (f % DUCDDC_FREQ);
	return f1 >= (DUCDDC_FREQ / 2) ? (DUCDDC_FREQ - f1) : f1;
}
#endif /* XVTR_NYQ1 */

// tuning frequency to band pass frequency adjust
static uint_fast32_t
nyquistadj(uint_fast32_t f)
{
#if 0//XVTR_R820T2
	reuturn R820T_IFFREQ;
#elif 0//XVTR_NYQ1
	return FQMODEL_TUNING_TO_NYQ1(f);
#else /* XVTR_NYQ1 */
	return f;
#endif /* XVTR_NYQ1 */
}

// tuning frequency to PA low pass frequency adjust
static uint_fast32_t
nyquistadj2(uint_fast32_t f)
{
#if 0//XVTR_R820T2
	reuturn R820T_IFFREQ;
#elif XVTR_NYQ1
	return FQMODEL_TUNING_TO_NYQ1(f);
#else /* XVTR_NYQ1 */
	return f;
#endif /* XVTR_NYQ1 */
}

// tuning frequency to external PA (ACC socket) frequency adjust - no correction
static uint_fast32_t
nyquistadj3(uint_fast32_t f)
{
	return f;
}

/* получить номер диапазона, в который попадает отображающаяся частота
  Если не принадлежит ни одному диапазону, возврат ((uint8_t)-1) */
static vindex_t
getfreqband(const uint_fast32_t freq, uint_fast8_t bandset_no_check)
{
	vindex_t i;

	for (i = 0; i < (sizeof bandsmap / sizeof bandsmap [0]); ++ i)
	{
		if (! existingband(i, gbandsetbcast, bandset_no_check))	// диапазон в данной конфигурации не используется
			continue;
		if (get_band_bottom(i) <= freq && get_band_top(i) > freq)
			return i;
	}
	return ((vindex_t) - 1);
}

/* получить номер диапазона с большей частотой, на который переходить.
  Если нет подходящих, возврат low */
static vindex_t
getnexthband(const uint_fast32_t freq)
{
	enum { LOW = 0, HIGH = HBANDS_COUNT - 1 };
	const uint_fast8_t bandset_no_check = 0;
	vindex_t i;

	for (i = 0; i < HBANDS_COUNT; ++ i)
	{
		if (! existingband(i, gbandsetbcast, bandset_no_check))	// диапазон в данной конфигурации не используется
			continue;
		if (get_band_top(i) > freq)
			return i;
	}
	return LOW;
}

/* получить номер диапазона с меньшей частотой, на который переходить.
  Если нет подходящих, возврат high */
static vindex_t
getprevhband(const uint_fast32_t freq)
{
	const uint_fast8_t bandset_no_check = 0;
	vindex_t i;

	for (i = 0; i < HBANDS_COUNT; ++ i)
	{
		if (! existingband(i, gbandsetbcast, bandset_no_check))	// диапазон в данной конфигурации не используется
			continue;
		if (get_band_bottom(i) > freq)
		{
			i = (i == 0) ? HBANDS_COUNT : i;
			break;
		}
	}
	// возврат только допустимых диапазонов.
	do
		i = calc_prev(i, 0, HBANDS_COUNT - 1);
	while (! existingband(i, gbandsetbcast, bandset_no_check));
	return i;
}


static uint_fast32_t
loadvfy32freq(
	vindex_t b		// band
	)
{
	const vindex_t b0 = (b >= MBANDS_BASE) ? VFOS_BASE : b;
	return loadvfy32(RMT_BFREQ_BASE(b), get_band_bottom(b0), get_band_top(b0), get_band_init(b0));
}

static vindex_t
getnext_ham_band(
	vindex_t b,		// текущий диапазон
	const uint_fast32_t freq,
	uint_fast8_t bi
	)
{
	const uint_fast8_t bandset_no_check = 0;
	uint_fast8_t xi;
	vindex_t xsel [XBANDS_COUNT];
	vindex_t xnext [XBANDS_COUNT];
	vindex_t xprev [XBANDS_COUNT];

	for (xi = 0; xi < XBANDS_COUNT; ++ xi)
	{
		const uint_fast32_t f = loadvfy32freq(XBANDS_BASE0 + xi);	// частота в обзорном диапазоне
		xsel [xi] = getfreqband(f, bandset_no_check);			// не принадлежит ли частота какому-то диапазону
		xnext [xi] = getnexthband(f);		// получить номер диапазона с большей частотой
		xprev [xi] = getprevhband(f);		// получить номер диапазона с меньшей частотой
	}
//	PRINTF("getnext_ham_band: b=%d(%d), xsel[0]=%d, xsel[1]=%d, xnext[0]=%d, xnext[1]=%d, xprev[0]=%d, xprev[1]=%d\n",
//			b, XBANDS_BASE0, xsel[0], xsel[1], xnext[0], xnext[1], xprev[0], xprev[1]);

	do
	{
		// 147M - 120 kHz
		// getnext_ham_band: b=37(36), xsel[0]=36, xsel[1]=37, xnext[0]=0, xnext[1]=0, xprev[0]=35, xprev[1]=35
		// getnext_ham_band: b=35(36), xsel[0]=36, xsel[1]=37, xnext[0]=0, xnext[1]=0, xprev[0]=35, xprev[1]=35
		//
		if (
			b == XBANDS_BASE1 &&
			xsel [0] == XBANDS_BASE0 &&
			xsel [1] == XBANDS_BASE1 &&
			xnext [0] == 0 &&
			xnext [1] == 0 &&
			xprev [0] == (HBANDS_COUNT - 1) &&
			xprev [1] == (HBANDS_COUNT - 1) &&
			1)
		{
			/* обработка ситуацию "из обзорного - в обзорный диапазон",
			если запомненная частота нового обзорного диапазона не попадает на выделенный диапазон */
			b = XBANDS_BASE0;
			continue;
		}
		// 120 kHz -> 225 kHz
		// getnext_ham_band: b=36(36,36), xsel[0]=36, xsel[1]=37, xnext[0]=0, xnext[1]=0, xprev[0]=35, xprev[1]=35
		//
		if (
			b == XBANDS_BASE0 &&
			xsel [0] == XBANDS_BASE0 &&
			xsel [1] == XBANDS_BASE1 &&
			xnext [0] == 0 &&
			xnext [1] == 0 &&
			xprev [0] == (HBANDS_COUNT - 1) &&
			xprev [1] == (HBANDS_COUNT - 1) &&
			1)
		{
			/* обработка ситуацию "из обзорного - в обзорный диапазон",
			если запомненная частота нового обзорного диапазона не попадает на выделенный диапазон */
			b = HBANDS_COUNT - 1;
			do
				b = calc_next(b, 0, HBANDS_COUNT - 1);
			while (! existingband(b, gbandsetbcast, bandset_no_check));
			continue;
		}
		if (
			b == XBANDS_BASE0 &&
			xprev [0] == xprev [1] &&
			xnext [0] == xnext [1] &&
			xsel [1] >= HBANDS_COUNT)
		{
			/* обработка ситуацию "из обзорного - в выделенный диапазон",
			если запомненная частота нового обзорного диапазона не попадает на выделенный диапазон */
			b = XBANDS_BASE1;
			continue;
		}
		if (b == xprev [0] && xsel [0] >= HBANDS_COUNT)
		{
			// текущая является предшествующей для xfreq [0]
			/* переходим в обзорный диапазон 0 */
			b = XBANDS_BASE0;
			continue;
		}
		if (b == xprev [1] && xsel [1] >= HBANDS_COUNT)
		{
			// текущая является предшествующей для xfreq [1]
			/* переходим в обзорный диапазон 1 */
			b = XBANDS_BASE1;
			continue;
		}
		if (b < HBANDS_COUNT)
		{
			/* текущая частота относится к любительским диапазонам */
			do
				b = calc_next(b, 0, HBANDS_COUNT - 1);
			while (! existingband(b, gbandsetbcast, bandset_no_check));
			continue;
		}
		if (b == XBANDS_BASE0)
		{
			// текущая частота - обзорный 0
			b = xnext [0];
			continue;
		}
		if (b == XBANDS_BASE1)
		{
			// текущая частота - обзорный 1
			b = xnext [1];
			continue;
		}

		b = getnexthband(freq);
	} while (0);
	//PRINTF("exit b=%d\n", b);
	return b;
}


static vindex_t
getprev_ham_band(
	vindex_t b,		// текущий диапазон
	const uint_fast32_t freq,
	uint_fast8_t bi
	)
{
	const uint_fast8_t bandset_no_check = 0;
	uint_fast8_t xi;
	vindex_t xsel [XBANDS_COUNT];
	vindex_t xnext [XBANDS_COUNT];
	vindex_t xprev [XBANDS_COUNT];

	for (xi = 0; xi < XBANDS_COUNT; ++ xi)
	{
		const uint_fast32_t f = loadvfy32freq(XBANDS_BASE0 + xi);	// частота в обзорном диапазоне
		xsel [xi] = getfreqband(f, bandset_no_check);			// не принадлежит ли частота какому-то диапазону
		xnext [xi] = getnexthband(f);		// получить номер диапазона с большей частотой
		xprev [xi] = getprevhband(f);		// получить номер диапазона с меньшей частотой
	}
//	PRINTF("getprev_ham_band: b=%d(%d), xsel[0]=%d, xsel[1]=%d, xnext[0]=%d, xnext[1]=%d, xprev[0]=%d, xprev[1]=%d\n",
//			b, XBANDS_BASE0, xsel[0], xsel[1], xnext[0], xnext[1], xprev[0], xprev[1]);

	do
	{
		// 120 kHz -> 147 MHz
		// getprev_ham_band: b=36(36), xsel[0]=36, xsel[1]=37, xnext[0]=0, xnext[1]=0, xprev[0]=35, xprev[1]=35
		//
		if (
			b == XBANDS_BASE0 &&
			xsel [0] == XBANDS_BASE0 &&
			xsel [1] == XBANDS_BASE1 &&
			xnext [0] == 0 &&
			xnext [1] == 0 &&
			xprev [0] == (HBANDS_COUNT - 1) &&
			xprev [1] == (HBANDS_COUNT - 1) &&
			1)
		{
			/* обработка ситуацию "из обзорного - в обзорный диапазон",
			если запомненная частота нового обзорного диапазона не попадает на выделенный диапазон */
			b = XBANDS_BASE1;
			continue;
		}
		// 147 MHz -> 145 MHz
		// getnext_ham_band: b=36(36,36), xsel[0]=36, xsel[1]=37, xnext[0]=0, xnext[1]=0, xprev[0]=35, xprev[1]=35
		//
		if (
			b == XBANDS_BASE1 &&
			xsel [0] == XBANDS_BASE0 &&
			xsel [1] == XBANDS_BASE1 &&
			xnext [0] == 0 &&
			xnext [1] == 0 &&
			xprev [0] == (HBANDS_COUNT - 1) &&
			xprev [1] == (HBANDS_COUNT - 1) &&
			1)
		{
			/* обработка ситуацию "из обзорного - в выделенный диапазон",
			если запомненная частота нового обзорного диапазона не попадает на выделенный диапазон */
			b = 0;
			do
				b = calc_prev(b, 0, HBANDS_COUNT - 1);
			while (! existingband(b, gbandsetbcast, bandset_no_check));
			continue;
			continue;
		}
		if (
			b == XBANDS_BASE1 &&
			xprev [0] == xprev [1] &&
			xnext [0] == xnext [1] &&
			xsel [0] >= HBANDS_COUNT
			)
		{
			/* обработка ситуацию "из обзорного - в обзорный диапазон",
			если запомненная частота нового обзорного диапазона не попадает на выделенный диапазон */
			b = XBANDS_BASE0;
			continue;

		}
		if (b == xnext [0] && xsel [0] >= HBANDS_COUNT)
		{
			/* переходим в обзорный диапазон 0 */
			b = XBANDS_BASE0;
			continue;
		}
		if (b == xnext [1] && xsel [1] >= HBANDS_COUNT)
		{
			/* переходим в обзорный диапазон 1 */
			b = XBANDS_BASE1;
			continue;
		}
		if (b < HBANDS_COUNT)
		{
			/* текущая частота относится к любительским диапазонам */
			do
				b = calc_prev(b, 0, HBANDS_COUNT - 1);
			while (! existingband(b, gbandsetbcast, bandset_no_check));
			continue;
		}
		if (b == (XBANDS_BASE0))
		{
			// текущая частота - обзорный 0
			b = xprev [0];
			continue;
		}
		if (b == (XBANDS_BASE1))
		{
			// текущая частота - обзорный 1
			b = xprev [1];
			continue;
		}

		b = getprevhband(freq);
	} while (0);
	//PRINTF("exit b=%d\n", b);
	return b;
}

#if WITHONLYBANDS
	static int8_t withonlybands;
	static const struct paramdefdef xgwithonlybands = {
		QLABEL("BANDONLY"), 0, RJ_YES,	ISTEP1,
		ITEM_VALUE,
		0, 1,
		OFFSETOF(struct nvmap, withonlybands),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& withonlybands,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};

	#error Remove WITHONLYBANDS from configuration - not supported
#endif /* WITHONLYBANDS */

/* функция для выполнения условия перестройки только в любительских диапазонах */
static int_fast32_t
tune_top(const uint_fast8_t bi)
{
#if WITHONLYBANDS
	if (withonlybands != 0)
		return tune_top_active [bi];
#endif /* WITHONLYBANDS */
#if XVTR_R820T2
	return NOXVRTUNE_TOP;
#endif /* XVTR_R820T2 */
	return TUNE_TOP;
}

/* функция для выполнения условия перестройки только в любительских диапазонах */
static int_fast32_t
tune_bottom(const uint_fast8_t bi)
{
#if WITHONLYBANDS
	if (withonlybands != 0)
		return tune_bottom_active [bi];
#endif /* WITHONLYBANDS */
#if XVTR_R820T2
	return TUNE_BOTTOM;
#endif /* XVTR_R820T2 */
	return TUNE_BOTTOM;
}

/* скопировать теккущий банк в противоположный перед включением расстройки */
static void
copybankstate(
	const uint_fast8_t sbi,	// source bank index
	const uint_fast8_t tbi,	// target bank index
	const int_fast32_t deltaf	// рассторйка передатчика для включения способом "auto split"
	)
{
	ASSERT(tbi != sbi);
	gdialfreqs [tbi] = vfy32up(gdialfreqs [sbi] + deltaf, tune_bottom(sbi), tune_top(sbi) - 1, gdialfreqs [sbi]);
	gmoderows [tbi] = gmoderows [sbi];

	memcpy(gmodecolmaps [tbi], gmodecolmaps [sbi], sizeof gmodecolmaps [tbi]);
}

/* сохранить все частоту настройки в соответствующий диапазон, ячейку памяти или VFO. */
static void
storebandfreq(const vindex_t b, const uint_fast8_t bi)
{
	//PRINTF(PSTR("storebandfreq: b=%d, bi=%d, freq=%ld\n"), b, bi, (unsigned long) gdialfreqs [bi]);
	verifyband(b);

	save_i32(RMT_BFREQ_BASE(b), gdialfreqs [bi]);	/* сохранить в области диапазона частоту */
}


#if WITHSPECTRUMWF

/* сохранение параметров отображения спектра и водопада */
static void storezoom(uint_fast8_t bp)
{
	ASSERT(bp < BANDPROPS_COUNT);
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].gzoomxpow2), gzoomxpow2);	/* уменьшение отображаемого участка спектра */
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].gtopdb), gtopdb);	/* нижний предел FFT */
	save_i8(OFFSETOF(struct nvmap, bandprops [bp].gbottomdb), gbottomdb);	/* верхний предел FFT */
}

/* восстановление параметров отображения спектра и водопада */
static void loadzoom(uint_fast8_t bp)
{
	ASSERT(bp < BANDPROPS_COUNT);
	gzoomxpow2 = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].gzoomxpow2), 0, BOARD_FFTZOOM_POW2MAX, 0);	/* масштаб панорамы */
	gtopdb = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].gtopdb), WITHTOPDBMIN, WITHTOPDBMAX, WITHTOPDBDEFAULT);		/* нижний предел FFT */
	gbottomdb = loadvfy8up(OFFSETOF(struct nvmap, bandprops [bp].gbottomdb), WITHBOTTOMDBMIN, WITHBOTTOMDBMAX, WITHBOTTOMDBDEFAULT);	/* верхний предел FFT */
}

#endif /* WITHSPECTRUMWF */

static void storebandprops(uint_fast8_t bp, uint_fast8_t ant, uint_fast8_t rxant, uint_fast8_t bi)
{
	ASSERT(bp < BANDPROPS_COUNT);

#if WITHANTSELECTRX || WITHANTSELECT1RX

	#if ! WITHONEATTONEAMP
		savemenuvalue(& xgpamp, bi);
	#endif /* ! WITHONEATTONEAMP */
	savemenuvalue(& xgrxantenna, bi);
	savemenuvalue(& xgantenna, bi);
	savemenuvalue(& xgatt, bi);

#elif WITHANTSELECT

	#if ! WITHONEATTONEAMP
		savemenuvalue(& xgpamp, bi);
	#endif /* ! WITHONEATTONEAMP */
	savemenuvalue(& xgantenna, bi);
	savemenuvalue(& xgatt, bi);

#elif WITHANTSELECT2

	#if ! WITHONEATTONEAMP
		savemenuvalue(& xgpamp, bi);
	#endif /* ! WITHONEATTONEAMP */
	savemenuvalue(& xgatt, bi);
	savemenuvalue(& xgantennabym, bi);

#else

	#if ! WITHONEATTONEAMP
		savemenuvalue(& xgpamp, bi);
	#endif /* ! WITHONEATTONEAMP */
	savemenuvalue(& xgatt, bi);

#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX */


#if WITHAUTOTUNER
	storetuner(bp, ant);
#endif /* WITHAUTOTUNER */
#if WITHSPECTRUMWF
	storezoom(bp);
#endif /* WITHSPECTRUMWF */
}

static void loadantenna(uint_fast8_t bp)
{
	ASSERT(bp < BANDPROPS_COUNT);
#if WITHANTSELECTRX || WITHANTSELECT1RX
	grxantenna = loadvfy8up(RMT_RXANTENNABG_BASE(bp), 0, RXANTMODE_COUNT - 1, 0);	/* вытаскиваем номер включённой антенны */
	gantenna = loadvfy8up(RMT_ANTENNABG_BASE(bp), 0, ANTMODE_COUNT - 1, 0);	/* вытаскиваем номер включённой антенны */
#elif WITHANTSELECT2
	gantennabym = loadvfy8up(RMT_ANTENNABG_BASE(bp), 0, ANTMODE_COUNT - 1, getdefantenna(gdialfreqs [bi]));	/* вытаскиваем номер включённой антенны */
#elif WITHANTSELECT
	gantenna = loadvfy8up(RMT_ANTENNABG_BASE(bp), 0, ANTMODE_COUNT - 1, 0);	/* вытаскиваем номер включённой антенны */
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX */
}

/* получение режима работы "по умолчанию" для частоты. */
static uint_fast8_t
getdefaultsubmode(
	uint_fast32_t freq	/* частота (изображение на дисплее) */
	)
{
#if WITHMODESETSMART
	return SUBMODE_SSBSMART;
#else
	return freq < BANDFUSBFREQ ? SUBMODE_LSB : SUBMODE_USB;
#endif
}


/* получение режима работы "по умолчанию" для частоты. */
static uint_fast8_t
getdefaultbandsubmode(
	uint_fast32_t freq	/* частота (изображение на дисплее) */
	)
{
	const uint_fast8_t bandset_no_check = 0;
	const vindex_t b = getfreqband(freq, bandset_no_check);
	if (b != ((vindex_t) - 1) && b < HBANDS_COUNT)
		return get_band_defsubmode(b);
	return getdefaultsubmode(freq);
}

static void loadbandprops(uint_fast8_t bp, uint_fast8_t ant, uint_fast8_t rxant)
{
	ASSERT(bp < BANDPROPS_COUNT);

#if ! WITHONEATTONEAMP
	gpamp = loadvfy8up(RMT_PAMPBG3_BASE(bp, ant, rxant), 0, PREAMPMODE_COUNT - 1, DEFPREAMPSTATE);	/* вытаскиваем признак включения предусилителя */
#endif /* ! WITHONEATTONEAMP */
	gatt = loadvfy8up(RMT_ATTBG3_BASE(bp, ant, rxant), 0, ATTMODE_COUNT - 1, 0);	/* вытаскиваем признак включения аттенюатора */

#if WITHAUTOTUNER
	loadtuner(bp, ant);
#endif /* WITHAUTOTUNER */
#if WITHSPECTRUMWF
	loadzoom(bp);
#endif /* WITHSPECTRUMWF */
}

/* сохранить все параметры настройки (кроме частоты) в соответствующий диапазон, ячейку памяти или VFO. */
static void
storebandstate(const vindex_t vi, const uint_fast8_t bi)
{
	const uint_fast8_t bandset_no_check = 0;
	//PRINTF(PSTR("storebandstate: vi=%d, bi=%d, freq=%ld\n"), vi, bi, (unsigned long) gdialfreqs [bi]);
	verifyband(vi);
	const uint_fast32_t freq = gdialfreqs [bi];
	const uint_fast8_t bp = getfreqband(freq, bandset_no_check);
	const uint_fast8_t ant = geteffantenna(freq);
	const uint_fast8_t rxant = geteffrxantenna(freq);

	savemodeinfo(RMT_BAND(vi), bi);

	storebandprops(bp, ant, rxant, bi);
}
// возврат не-0 если частота не поменялась.
static int loadbandmemortstate(uint_fast8_t bp, uint_fast8_t bi, uint_fast8_t mi)
{
	const uint_fast32_t oldfreq = gdialfreqs [bi];
	ASSERT(bp < BANDPROPS_COUNT);
	gdialfreqs [bi] = loadvfy32(RMT_MIBFREQ_BASE(bp, mi), get_band_bottom(bp), get_band_top(bp), get_band_init(bp));
#if WITHONLYBANDS
	const vindex_t hb = getfreqband(gdialfreqs [bi], bandset_no_check);
	tune_bottom_active [bi] = get_band_bottom(hb);
	tune_top_active [bi] = get_band_top(hb);
#endif

	loadmodeinfo(RMT_MIBAND(bp, mi), bi, gdialfreqs [bi]);
	//
	return (oldfreq == gdialfreqs [bi]);
}

static void savebandmemortstate(uint_fast8_t bp, uint_fast8_t bi, uint_fast8_t miclass)
{
	save_i32(RMT_MIBFREQ_BASE(bp, miclass), gdialfreqs [bi]);
	savemodeinfo(RMT_MIBAND(bp, miclass), bi);
}

/* внести новое значение в битовую маску */
static void
putmodecol(
	const uint_fast8_t index, 	// moderow
	const uint_fast8_t col,
	const uint_fast8_t bi		/* bank index */
	)
{
	gmodecolmaps [bi] [index] = col;
}


#if WITHIF4DSP

// Начальная загрузка значений из NVRAM
// Загрузка позиции выбора полосы пропускания и значений границ для всех режимов работы
// Сохранение происходит при модификации в обработчика нажатия клавиши BW
static void
bwseti_load(void)
{
	uint_fast8_t bwprop;
	for (bwprop = 0; bwprop < BWPROPI_count; ++ bwprop)
	{
		// Значения границ полос пропускания
		bwprop_t * const p = bwprops [bwprop];

		p->afresponce = loadvfy8up(RMT_BWPROPSAFRESPONCE_BASE(bwprop), AFRESPONCEMIN, AFRESPONCEMAX, p->afresponce);
		p->squareness10 = loadvfy8up(RMT_BWPROPSTRANSITION10_BASE(bwprop), WITHSQUARENESSMIN, WITHSQUARENESSMAX, p->squareness10);
		switch (p->type)
		{
		case BWSET_SINGLE:
			p->left10_width10 = loadvfy8up(RMT_BWPROPSLEFT_BASE(bwprop), p->limits->left10_width10_low, p->limits->left10_width10_high, p->left10_width10);
			break;
		default:
		case BWSET_PAIR:
			p->left10_width10 = loadvfy8up(RMT_BWPROPSLEFT_BASE(bwprop), p->limits->left10_width10_low, p->limits->left10_width10_high, p->left10_width10);
			p->right100 = loadvfy8up(RMT_BWPROPSRIGHT_BASE(bwprop), p->limits->right100_low, p->limits->right100_high, p->right100);
			break;
		}
	}
	uint_fast8_t bwseti;
	for (bwseti = 0; bwseti < BWSETI_count; ++ bwseti)
	{
		// индекс выбранной полосы
		ASSERT(bwsetsc [bwseti].last < BWSET_WIDTHS);
		bwsetpos [bwseti] = loadvfy8up(RMT_BWSETPOS_BASE(bwseti), 0, bwsetsc [bwseti].last, bwsetpos [bwseti]);
	}
}


/* загрузка параметров слухового приема */
static void
agcseti_load(void)
{
	uint_fast8_t agcseti;
	for (agcseti = 0; agcseti < AGCSETI_COUNT; ++ agcseti)
	{
		agcp_t * const p = & gagc [agcseti];
		const struct afsetitempl * const t = & aft [agcseti];
		// параметры АРУ
		p->rate = loadvfy8up(OFFSETOF(struct nvmap, afsets [agcseti].rate), 1, AGC_RATE_FLAT, t->rate);
		p->t0 = loadvfy8up(OFFSETOF(struct nvmap, afsets [agcseti].t0), 0, 250, t->t0);
		p->t1 = loadvfy8up(OFFSETOF(struct nvmap, afsets [agcseti].t1), 10, 250, t->t1);
		p->release10 = loadvfy8up(OFFSETOF(struct nvmap, afsets [agcseti].release10), 1, 100, t->release10);
		p->t4 = loadvfy8up(OFFSETOF(struct nvmap, afsets [agcseti].t4), 10, 250, t->t4);
		p->thung10 = loadvfy8up(OFFSETOF(struct nvmap, afsets [agcseti].thung10), 0, 250, t->thung10);
		p->scale = t->scale;
	}
}

/* чтение из NVRAM параметров профилей обработки сигнала перед модулятором */
static void micproc_load(void)
{
	uint_fast8_t proci;
	uint_fast8_t i;

//	for (proci = 0; proci < NMICPROFILES; ++ proci)
//	{
//		mikproc_t * const p = & micprofiles [proci];
//
//		p->comp = loadvfy8up(OFFSETOF(struct nvmap, gmicprocs [proci].comp), 0, 1, p->comp);
//		p->complevel = loadvfy8up(OFFSETOF(struct nvmap, gmicprocs [proci].complevel), 0, 1, p->complevel);
//	}
//
//	/* загрузка настроек - профиль аудиообработки для групп режимов работы */
//	for (i = 0; i < TXAPROFIG_count; ++ i)
//	{
//		gtxaprofiles [i] = loadvfy8up(RMT_TXAPROFIGLE_BASE(i), 0, NMICPROFILES - 1, gtxaprofiles [i]);
//	}

#if WITHTOUCHGUI
	for (i = 0; i < NMICPROFCELLS; i++)
	{
		micprof_t * const mp = & micprof_cells[i];
		mp->cell_saved = loadvfy8up(RMT_MICPSAVE_BASE(i), 0, 1, 0);
		mp->agc = loadvfy8up(RMT_MICAGC_BASE(i), 0, 1, 1);
		mp->agcgain = loadvfy8up(RMT_MICAGCGAIN_BASE(i), WITHMIKEAGCMIN, WITHMIKEAGCMAX, 30);
		mp->clip = loadvfy8up(RMT_MICCLIP_BASE(i), WITHMIKECLIPMIN, WITHMIKECLIPMAX, 0);
		mp->level = loadvfy8up(RMT_MICLEVEL_BASE(i), WITHMIKEINGAINMIN, WITHMIKEINGAINMAX, WITHMIKEINGAINMAX);
		mp->mikeboost20db = loadvfy8up(RMT_MICBOOST_BASE(i), 0, 1, 0);
		mp->eq_enable = loadvfy8up(RMT_MICEQ_BASE(i), 0, 1, 0);
		for(uint_fast8_t j = 0; j < BOARD_AFPROC_BANDS; j ++)
			mp->eq_params[j] = loadvfy8up(RMT_MICEQPARAMS_BASE(i, j), 0, EQUALIZERBASE * 2, EQUALIZERBASE);
	}
#endif /* WITHTOUCHGUI */
}

#endif /* WITHIF4DSP */

///////////////////////////
//
// работа со вторым валкодером

static unsigned getselector_bandgroupant(unsigned * count, unsigned bi)
{
    * count = 1;

    return 0;
}

static nvramaddress_t nvramoffs_bandgroupant(nvramaddress_t base, unsigned sel, unsigned bi)
{
	const uint_fast8_t bandset_no_check = 0;
	ASSERT(bi < 2);
	ASSERT(base != MENUNONVRAM);

	if (base == MENUNONVRAM)
		return MENUNONVRAM;

	(void) sel;

	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
    const uint_fast8_t ant = geteffantenna(gdialfreqs [bi]);
    const uint_fast8_t rxant = geteffrxantenna(gdialfreqs [bi]);

	//
	// для диапазонов - вычисляем шаг увеличения индекса по массиву хранения в диапазонах
	return base + RMT_PAMPBG3_BASE(b, ant, rxant) - RMT_PAMPBG3_BASE(0, 0, 0);
}

#if WITHMGLOOP && WITHAUTOTUNER
static const struct paramdefdef xmlaparamc =
{
	QLABEL("MLA C"),  0, RJ_UNSIGNED,	ISTEPLARGE_1,
	ITEM_VALUE,
	0, MLAPARAMC_MAX,
	OFFSETOF(struct nvmap, bandprops [0].otxants [0].mlaparamc),
	getselector_bandgroupant, nvramoffs_bandgroupant, valueoffs0,
	& mlaparamc,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHMGLOOP && WITHAUTOTUNER */

#if WITHAUTOTUNER
static const struct paramdefdef xtunerind =
{
	QLABEL("TUNER L"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	LMIN, LMAX,
	OFFSETOF(struct nvmap, bandprops [0].otxants [0].tunerind),
	getselector_bandgroupant, nvramoffs_bandgroupant, valueoffs0,
	& tunerind,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xtunercap =
{
	QLABEL("TUNER C"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	CMIN, CMAX,
	OFFSETOF(struct nvmap, bandprops [0].otxants [0].tunercap),
	getselector_bandgroupant, nvramoffs_bandgroupant, valueoffs0,
	& tunercap,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xtunertype =
{
	QLABEL("TUNER TY"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, KSCH_COUNT - 1,
	OFFSETOF(struct nvmap, bandprops [0].otxants [0].tunertype),
	getselector_bandgroupant, nvramoffs_bandgroupant, valueoffs0,
	NULL,
	& tunertype,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgtunerdelay =
{
	QLABEL("TUNER WT"),  0, RJ_UNSIGNED,	ISTEP5,	// задержка перед измерением после переключения реле
	ITEM_VALUE,
	10, 250,
	OFFSETOF(struct nvmap, gtunerdelay),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gtunerdelay,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#if WITHAUTOTUNER_N7DDCALGO
static const struct paramdefdef xgn7ddclinearC =
{
	QLABEL("C LINEAR"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gn7ddclinearC),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gn7ddclinearC,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgn7ddclinearL =
{
	QLABEL("L LINEAR"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gn7ddclinearL),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gn7ddclinearL,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHAUTOTUNER_N7DDCALGO */
#endif /* WITHAUTOTUNER */

#if WITHTX

#if WITHPACLASSA
#endif

#if WITHPOWERTRIM && ! WITHPOTPOWER
static const struct paramdefdef xgnormalpower =
{
	QLABEL3("TX POWER", "TX Power", "TX POWER"),  0, RJ_UNSIGNED, ISTEP1,		/* мощность при обычной работе на передачу */
    ITEM_VALUE,
    WITHPOWERTRIMMIN, WITHPOWERTRIMMAX,
    OFFSETOF(struct nvmap, gnormalpower),
    getselector0, nvramoffs0, valueoffs0,
    NULL,
    & gnormalpower.value,
    getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif

static uint8_t gtxgate = 1;		/* разрешение драйвера и оконечного усилителя */
static const struct paramdefdef xgtxgate =
{
	QLABEL3("TX GATE", "TX Gate", "TX GATE"), 0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gtxgate),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gtxgate,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#else
enum { gtxgate = 0 };
#endif /* WITHTX */

#if WITHIF4DSP && WITHMENU

static uint8_t gsquareness10 = WITHSQUARENESSMIN;
// Коэффициент прямоугольности фильтра в десятых долях
static const struct paramdefdef xgsquareness10 =
{
	QLABEL3("SQRNR", "Squareness", "SQRNR"), 1, RJ_UNSIGNED, 	ISTEP1,	// squareness ratio
	ITEM_VALUE,
	WITHSQUARENESSMIN, WITHSQUARENESSMAX,			/* 10..40 */
	OFFSETOF(struct nvmap, gsquareness10),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gsquareness10,	// 8 bit variable
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

// squareness ratio to transition band
static int sq2transition(int_fast8_t sq10, int_fast16_t bw)
{
	const int_fast32_t downbw = (int_fast32_t) bw * (sq10 - WITHSQUARENESSMIN) / WITHSQUARENESSMIN;
	return downbw / 2;
}

// CW filter bandwidth for WIDE
static const struct paramdefdef xfltbw_cwwide =
{
	QLABEL4("CW W WDT", "CW W WIDTH", "CW W WIDTH", "BW:"), 2, RJ_UNSIGNED, ISTEP10,	// CW bandwidth for WIDE
	ITEM_VALUE,
	10, 180,			/* 100 Hz..1800, Hz in 100 Hz steps */
	RMT_BWPROPSLEFT_BASE(BWPROPI_CWWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_cwwide.left10_width10,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
// CW filter bandwidth for NARROW
static const struct paramdefdef xfltbw_cwnarrow =
{
	QLABEL4("CW N WDT", "CW N WIDTH", "CW N WIDTH", "BW:"), 2, RJ_UNSIGNED, ISTEP10,	// CW bandwidth for NARROW
	ITEM_VALUE,
	10, 180,			/* 100 Hz..1800, Hz in 100 Hz steps */
	RMT_BWPROPSLEFT_BASE(BWPROPI_CWNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_cwnarrow.left10_width10,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbwide_high = {
	QLABEL4("SSB W HI", "SSB W HI", "SSB W HI", "HI:"),  1, RJ_UNSIGNED, ISTEP1,		/* Подстройка полосы пропускания - SSB WIDE */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_SSBWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbwide.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbwide_low = {
	QLABEL4("SSB W LO", "SSB W LO", "SSB W LO", "LO:"), 2, RJ_UNSIGNED, ISTEP5,		/* Подстройка полосы пропускания - SSB WIDE */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX, 		// 50 Hz-700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_SSBWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbwide.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
};
static const struct paramdefdef xgssbwide_afr = {
	QLABEL3("SSBW SLOPE", "SSB W SLOPE", "SSBW SLOPE"), 0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_SSBWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbwide.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbmedium_high = {
	QLABEL("SSB M HI"), 1, RJ_UNSIGNED, ISTEP1,		/* Подстройка полосы пропускания - SSB MEDIUM */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_SSBMEDIUM),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbmedium.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbmedium_low = {
	QLABEL("SSB M LO"), 2, RJ_UNSIGNED, ISTEP5,		/* Подстройка полосы пропускания - SSB MEDIUM */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX, 		// 50 Hz-700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_SSBMEDIUM),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbmedium.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbmedium_afr = {
	QLABEL3("SSBM SLOPE", "SSB M SLOPE", "SSBM SLOPE"), 0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_SSBMEDIUM),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbmedium.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbnarrow_high = {
	QLABEL("SSB N HI"), 1, RJ_UNSIGNED, ISTEP1,		/* Подстройка полосы пропускания - SSB NARROW */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_SSBNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbnarrow.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbnarrow_low = {
	QLABEL("SSB N LO"), 2, RJ_UNSIGNED, ISTEP5,		/* Подстройка полосы пропускания - SSB NARROW */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX, 		// 50 Hz-700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_SSBNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbnarrow.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbnarrow_afr = {
	QLABEL3("SSBN SLOPE", "SSBN SLOPE", "SSBN SLOPE"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_SSBNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbnarrow.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgamwide_high = {
	QLABEL4("AM W HI", "AM W HI", "AM W HI", "HI:"), 1, RJ_UNSIGNED,	ISTEP2,		/* Подстройка полосы пропускания - AM WIDE */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_AMWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_amwide.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgamwide_low = {
	QLABEL4("AM W LO", "AM W LO", "AM W LO", "LO:"), 2, RJ_UNSIGNED, ISTEP5,		/* подстройка полосы пропускания - AM WIDE */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX,		// 50 Hz..700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_AMWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_amwide.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgamwide_afr = {
	QLABEL3("AM W SLOPE", "AM W SLOPE", "AM W SLOPE"), 0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_AMWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_amwide.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgamnarrow_high = {
	QLABEL("AM N HI"), 1, RJ_UNSIGNED,	ISTEP2,		/* Подстройка полосы пропускания - AM NARROW */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_AMNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_amnarrow.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgamnarrow_low = {
	QLABEL("AM N LO"),  2, RJ_UNSIGNED, ISTEP5,		/* подстройка полосы пропускания - AM NARROW */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX,		// 50 Hz..700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_AMNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_amnarrow.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgamnarrow_afr = {
	QLABEL3("AM N SLOPE", "AM N SLOPE", "AM N SLOPE"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_AMNARROW),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_amnarrow.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbtx_high = {
	QLABEL("SSBTX HI"),  1, RJ_UNSIGNED, ISTEP1,		/* Подстройка полосы пропускания - TX SSB */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_SSBTX),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbtx.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbtx_low = {
	QLABEL("SSBTX LO"),  2, RJ_UNSIGNED, ISTEP1,		/* подстройка полосы пропускания - TX SSB */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX,		// 50 Hz..700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_SSBTX),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbtx.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgssbtx_afr = {
	QLABEL("SSBTXAFR"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_SSBTX),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_ssbtx.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgnfmtx_high = {
	QLABEL("NFM TX HI"),  1, RJ_UNSIGNED, ISTEP1,		/* Подстройка полосы пропускания - TX SSB */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_NFMTX),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_nfmtx.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgnfmtx_low = {
	QLABEL("NFM TX LO"),  2, RJ_UNSIGNED, ISTEP1,		/* подстройка полосы пропускания - TX SSB */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX,		// 50 Hz..700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_NFMTX),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_nfmtx.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgnfmtx_afr = {
	QLABEL("NFM TXAFR"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	AFRESPONCEMIN, AFRESPONCEMAX,			/* изменение тембра звука - на Samplerate/2 АЧХ изменяется на столько децибел  */
	RMT_BWPROPSAFRESPONCE_BASE(BWPROPI_NFMTX),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_nfmtx.afresponce,
	getafresponcebase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgdigiwide_high = {
	QLABEL("DIGI HI"),  1, RJ_UNSIGNED, ISTEP1,		/* Подстройка полосы пропускания - TX SSB */
	ITEM_VALUE,
	BWRIGHTMIN, BWRIGHTMAX, 		// 0.8 kHz-18 kHz
	RMT_BWPROPSRIGHT_BASE(BWPROPI_DIGIWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_digiwide.right100,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgdigiwide_low = {
	QLABEL("DIGI LO"),  2, RJ_UNSIGNED, ISTEP1,		/* подстройка полосы пропускания - TX SSB */
	ITEM_VALUE,
	BWLEFTMIN, BWLEFTMAX,		// 50 Hz..700 Hz
	RMT_BWPROPSLEFT_BASE(BWPROPI_DIGIWIDE),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& bwprop_digiwide.left10_width10,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif /* WITHMENU && WITHIF4DSP */


#endif /*! WITHISBOOTLOADER */

#if WITHTOUCHGUI
static uint_fast8_t keyboard_redirect = 0;	// перенаправление кодов кнопок в менеджер gui
static enc2_menu_t enc2_menu;
static uint_fast8_t encoder2_redirect = 0;

#endif /* WITHTOUCHGUI */

#if WITHENCODER2

static const struct paramdefdef * enc2menus [] =
{
#if WITHIF4DSP
	& xgsquareness10,	/* Коэффициент прямоугольности фильтра в десятых долях */
#if ! WITHPOTAFGAIN
	& xafgain1,	// Громкость в процентах
#if WITHUSEDUALWATCH
	& xafgain2,	// Громкость в процентах
#endif /* WITHUSEDUALWATCH */
#endif /* ! WITHPOTAFGAIN */
#if ! WITHPOTIFGAIN
	& xrfgain1,	// Усиление ПЧ/ВЧ в процентах
#endif /* ! WITHPOTIFGAIN */
	& xagcfence1,	// Точка перегиба характеристики АРУ
#endif /* WITHIF4DSP */
#if WITHELKEY && ! WITHPOTWPM
	& xgelkeywpm,
#endif /* WITHELKEY && ! WITHPOTWPM */
#if WITHTX
#if WITHTXCPATHCALIBRATE
	& xgdesignDUCscale,
#endif /* WITHTXCPATHCALIBRATE */
#if WITHPOWERTRIM && ! WITHPOTPOWER
	& xgnormalpower,
#endif /* WITHPOWERTRIM && ! WITHPOTPOWER */
#if WITHSUBTONES
	& xgsubtoneitx,	//  Continuous Tone-Coded Squelch System or CTCSS freq
	& xgsubtoneirx,	//  Continuous Tone-Coded Squelch System or CTCSS freq
#endif /* WITHPOWERTRIM */
#if WITHMIC1LEVEL
	& xgmik1level,
#endif /* ITHMIC1LEVEL */
#if WITHIF4DSP
	& xgmikeprofile,	// выбраный профиль микрофона
#endif /* WITHIF4DSP */
#endif /* WITHTX */
#if WITHNOTCHFREQ && ! WITHPOTNOTCH
	& xgnotchfreq,
#endif /* WITHNOTCHFREQ && ! WITHPOTNOTCH */
#if WITHIF4DSP
	& xgnoisereductvl,
#if ! WITHPOTNFMSQL
	& xgsquelchNFM,
#endif /* ! WITHPOTNFMSQL */
#if WITHSPECTRUMWF
	& xgbottomdb,
#if BOARD_FFTZOOM_POW2MAX > 0
	& xgzoomxpow2,	/* уменьшение отображаемого участка спектра */
#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	& xgviewstyle,
#endif /* WITHSPECTRUMWF */
#endif /* WITHIF4DSP */
#if WITHMGLOOP && WITHAUTOTUNER
	& xmlaparamc,
#endif /* WITHMGLOOP && WITHAUTOTUNER */
};

#define ENC2POS_COUNT (sizeof enc2menus / sizeof enc2menus [0])

enum
{
	ENC2STATE_INITIALIZE,
	ENC2STATE_SELECTITEM,
	ENC2STATE_EDITITEM,
	//
	ENC2STATE_COUNT
};

static uint_fast8_t enc2state = ENC2STATE_INITIALIZE;
static uint_fast8_t enc2pos;	// выбраный пунки меню

#define RMT_ENC2STATE_BASE OFFSETOF(struct nvmap, enc2state)
#define RMT_ENC2POS_BASE OFFSETOF(struct nvmap, enc2pos)

/* нажатие на второй валкодер */
static void
uif_encoder2_press(void)
{
	switch (enc2state)
	{
	case ENC2STATE_INITIALIZE:
		enc2state = ENC2STATE_SELECTITEM;
		break;
	case ENC2STATE_SELECTITEM:
		enc2state = ENC2STATE_EDITITEM;
		break;
	case ENC2STATE_EDITITEM:
		enc2state = ENC2STATE_SELECTITEM;
		break;
	}
	save_i8(RMT_ENC2STATE_BASE, enc2state);
#if ! WITHTOUCHGUI
	//display2_mode_subset(actpageix());
	//display2_needupdate();
#else
	enc2_menu.state = enc2state;
	if (enc2state != ENC2STATE_INITIALIZE)
		hamradio_gui_enc2_update();
#endif /* ! WITHTOUCHGUI */
}

/* удержанное нажатие на второй валкодер - выход из режима редактирования */
static void
uif_encoder2_hold(void)
{
	switch (enc2state)
	{
	case ENC2STATE_INITIALIZE:
		enc2state = ENC2STATE_EDITITEM;
		break;
	case ENC2STATE_SELECTITEM:
		enc2state = ENC2STATE_INITIALIZE;
		break;
	case ENC2STATE_EDITITEM:
		enc2state = ENC2STATE_INITIALIZE;
		break;
	}
	save_i8(RMT_ENC2STATE_BASE, enc2state);
#if ! WITHTOUCHGUI
	//display2_mode_subset(actpageix());
	//display2_needupdate();
#else
	if (enc2state == ENC2STATE_INITIALIZE)
		hamradio_gui_enc2_update();
#endif /* ! WITHTOUCHGUI */
}

/* обработка вращения второго валкодера */
static uint_fast8_t
uif_encoder2_rotate(
	int_fast32_t nrotate	/* знаковое число - на сколько повернут валкодер */
	)
{
	if (nrotate == 0)
		return 0;

#if WITHTOUCHGUI
	if (encoder2_redirect)
		return 0;
#endif

	switch (enc2state)
	{
	case ENC2STATE_SELECTITEM:
		/* выбор параметра для редактирования */
		while (nrotate != 0)
		{
			if (nrotate > 0)
			{
				enc2pos = calc_next(enc2pos, 0, ENC2POS_COUNT - 1);
				-- nrotate;
			}
			else
			{
				enc2pos = calc_prev(enc2pos, 0, ENC2POS_COUNT - 1);
				++ nrotate;
			}
		}
		save_i8(RMT_ENC2POS_BASE, enc2pos);
		return 1;

	case ENC2STATE_EDITITEM:
		if (nrotate != 0)
		{
			param_rotate(enc2menus [enc2pos], nrotate);	// изменение и сохранение значения параметра
			updateboard();
			return 1;
		}

	default:
		break;
	}
	return 0;
}

#else /* WITHENCODER2 */

/* заглушка - возвращает 0, если не включена оьработка */
static uint_fast8_t
uif_encoder2_rotate(
	int_fast32_t nrotate	/* знаковое число - на сколько повернут валкодер */
	)
{
	return 0;
}

#endif /* WITHENCODER2 */

// FUNC menu item label & value
void display2_fnblock9(const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx, dcbg_t * pbg)
{
#if WITHENCODER2 && ! WITHTOUCHGUI
	const char * const label = pd_getenc2label(enc2menus [enc2pos]);
	char bval [32];	// тут формируется текст для отображения
	switch (enc2state)
	{
	case ENC2STATE_INITIALIZE:
		display_2fmenuslines_pix(db, x0pix, y0pix, xspanpix, yspanpix, 0, "", "");
		break;
	case ENC2STATE_SELECTITEM:
		param_format(enc2menus [enc2pos], bval, ARRAY_SIZE(bval), param_val(enc2menus [enc2pos]));
		display_2fmenuslines_pix(db, x0pix, y0pix, xspanpix, yspanpix, 0, label, bval);
		break;
	case ENC2STATE_EDITITEM:
		param_format(enc2menus [enc2pos], bval, ARRAY_SIZE(bval), param_val(enc2menus [enc2pos]));
		display_2fmenuslines_pix(db, x0pix, y0pix, xspanpix, yspanpix, 1, label, bval);
		break;
	}
#else
	display_2fmenuslines_pix(db, x0pix, y0pix, xspanpix, yspanpix, 1, "FMENU9", "FVALUE9");

#endif /* WITHENCODER2 && ! WITHTOUCHGUI */
}


static size_t getvaltextdummy(char * buff, size_t count, int_fast32_t value)
{
	* buff = '\0';
	return 0;
}

static const struct paramdefdef xgdummy =
{
	QLABEL(""),  0, RJ_CB, 	ISTEP_RO,	// тип процессора
	ITEM_VALUE | ITEM_NOINITNVRAM,	/* значение этого пункта не используется при начальной инициализации NVRAM */
	0, 0,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& gzero,
	NULL,
	getzerobase,
	getvaltextdummy, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#if ! WITHISBOOTLOADER

enum {
	VFOMODES_OFF,
	VFOMODES_SPLIT,
	VFOMODES_RIT,
	VFOMODES_XIT,
	VFOMODES_MEM,
	//
	VFOMODES_count
};

static uint8_t gvfoab;	/* 0/1: какой bank index яаляется vfo a. Это не переключение между A и B */
static const struct paramdefdef xgvfoab =
{
	QLABEL3("VFOAB", "VFOAB", "VFOAB"), 0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, gvfoab),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gvfoab,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

#define RITXITDELTA (32000)	// need 99999

static int_fast32_t getrifxitbase(void)
{
	return - RITXITDELTA;
}

static uint16_t gritxitoffset;
static const struct paramdefdef xgritxitoffset =
{
	QLABEL3("RITXITOFFSET", "RITXITOFFSET", "RITXITOFFSET"),  0, RJ_SIGNED,	ISTEP1,
	ITEM_VALUE,
	0, 2 * RITXITDELTA,							/* сколько не показывать сверху */
	OFFSETOF(struct nvmap, gritxitoffset),
	getselector0, nvramoffs0, valueoffs0,
	& gritxitoffset,
	NULL,
	getrifxitbase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint8_t gsplitmode = VFOMODES_OFF;	/* normal/split/rit/xit/mem */
static const struct paramdefdef xgsplitmode =
{
	QLABEL3("SPLITMD", "SPLITMD", "SPLITMD"),  0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, VFOMODES_count - 1,							/* сколько не показывать сверху */
	OFFSETOF(struct nvmap, gsplitmode),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gsplitmode,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint16_t gmemch;
static const struct paramdefdef xgmemch =
{
	QLABEL3("MEMCH", "MEMCH", "MEMCH"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, MBANDS_COUNT - 1,							/* ячейка памяти */
	OFFSETOF(struct nvmap, gmemch),
	getselector0, nvramoffs0, valueoffs0,
	& gmemch,
	NULL,
	getrifxitbase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint_fast8_t
getbankindex_raw(const uint_fast8_t ab)
{
	ASSERT(ab < VFOS_COUNT);
	return (gvfoab + ab) % VFOS_COUNT;
}

// программирование трактов для двойного приема
static uint_fast8_t
getbankindex_pathi(const uint_fast8_t pathi)
{
	ASSERT(pathi < 2);
	switch (param_val(& xgsplitmode))	/* (vfo/vfoa/vfob/mem) */
	{
	case VFOMODES_OFF:
	case VFOMODES_RIT:
	case VFOMODES_XIT:
		return getbankindex_raw(0);	// без split - передаем на VFO A
	}
	if (gtx == 0)
		return getbankindex_raw(pathi);
	else
		return getbankindex_tx(1);
}

static uint_fast8_t
getbankindex_ab(
	const uint_fast8_t ab	// 0: A, 1: B
	)
{
	return getbankindex_raw(ab);
}

static uint_fast8_t
getbankindex_tx(const uint_fast8_t tx)
{
	switch (param_val(& xgsplitmode))	/* (vfo/vfoa/vfob/mem) */
	{
	case VFOMODES_OFF:
	case VFOMODES_RIT:
	case VFOMODES_XIT:
		return getbankindex_raw(0);	// без split - передаем на VFO A

	case VFOMODES_SPLIT:
		return getbankindex_raw(tx);	// передача на vfo B

	default:
		ASSERT(0);
		return 0;
	}
}

// получить bankindex для показа частоты или режима
// работы тракта на дисплее в полях A (0) и B (1)
static uint_fast8_t
getbankindex_ab_fordisplay(const uint_fast8_t ab)
{
	switch (param_val(& xgsplitmode))	/* (vfo/vfoa/vfob/mem) */
	{
	case VFOMODES_OFF:
	case VFOMODES_RIT:
	case VFOMODES_XIT:
		return getbankindex_raw(ab);

	case VFOMODES_SPLIT:
		return getbankindex_raw(gtx ? ! ab : ab);

	default:
		ASSERT(0);
		return 0;
	}
}

static uint_fast8_t
getbankindex_ab_forcontrols(const uint_fast8_t ab)
{
	//return getbankindex_ab_fordisplay(ab);
	return getbankindex_raw(ab);
}

// VFO mode
// Через flag возвращается признак активного SPLIT (0/1)
const char * hamradio_get_vfomode3_value(uint_fast8_t * flag)
{
	switch (param_val(& xgsplitmode))	/* (vfo/vfoa/vfob/mem) */
	{
	default:
	case VFOMODES_OFF:	/* no SPLIT -  Обычная перестройка */
		* flag = 0;
		return "";
	case VFOMODES_SPLIT:
		* flag = 1;
		return "SPL";
	case VFOMODES_XIT:
		* flag = 1;
		return "XIT";
	case VFOMODES_RIT:
		* flag = 1;
		return "RIT";
	case VFOMODES_MEM:
		* flag = 1;
		return "MEM";
	}
}

// VFO mode
const char * hamradio_get_vfomode5_value(uint_fast8_t * flag)
{
	switch (param_val(& xgsplitmode))	/* (vfo/vfoa/vfob/mem) */
	{
	default:
	case VFOMODES_OFF:	/* no SPLIT -  Обычная перестройка */
		* flag = 0;
		return "";
	case VFOMODES_SPLIT:
		* flag = 1;
		return "SPLIT";
	case VFOMODES_XIT:
		* flag = 1;
		return "XIT";
	case VFOMODES_RIT:
		* flag = 1;
		return "RIT";
	case VFOMODES_MEM:
		* flag = 1;
		return "MEM";
	}
}

// Частота VFO A для маркировки файлов
uint_fast32_t hamradio_get_freq_rx(void)
{
#if WITHLFM
	if (iflfmactive())
		return getlfmfreq();
#endif /* WITHLFM */
	return gdialfreqs [getbankindex_tx(0)];
}

// Частота VFO A для отображения на дисплее
uint_fast32_t hamradio_get_freq_a(void)
{
#if WITHLFM
	if (iflfmactive())
		return getlfmfreq();
#endif /* WITHLFM */
	return gdialfreqs [getbankindex_ab_fordisplay(0)];		/* VFO A modifications */
}
// Частота VFO A для отображения на дисплее
uint_fast32_t hamradio_get_dialfreq_pathi(uint_fast8_t pathi)
{
#if WITHLFM
	if (iflfmactive())
		return getlfmfreq();
#endif /* WITHLFM */
	return gdialfreqs [getbankindex_pathi(pathi)];
}

// SSB/CW/AM/FM/..
const char * hamradio_get_mode_a_value_P(void)
{
	return submodes [getsubmode(getbankindex_ab_fordisplay(0))].qlabel;	/* VFO A modifications */
}

// SSB/CW/AM/FM/..
// * flag: split active
const char * hamradio_get_mode_b_value_P(void)
{
	return submodes [getsubmode(getbankindex_ab_fordisplay(1))].qlabel;	/* VFO B modifications */
}

// Частота VFO B для отображения на дисплее
uint_fast32_t hamradio_get_freq_b(void)
{
#if WITHLFM
	if (iflfmactive())
		return getlfmfreq();
#endif /* WITHLFM */
	return gdialfreqs [getbankindex_ab_fordisplay(1)];	/* VFO B modifications */
}

#if WITHIF4DSP

#if WITHUSEDUALWATCH

static const struct {
	uint8_t code;
	const char * label;
}  mainsubrxmodes [] =
{
	{ BOARD_RXMAINSUB_A_A, "A/A", },
	{ BOARD_RXMAINSUB_A_B, "A/B", },	// Левый/правый, A - main RX, B - sub RX
	{ BOARD_RXMAINSUB_B_A, "B/A", },
	{ BOARD_RXMAINSUB_B_B, "B/B", },
	{ BOARD_RXMAINSUB_TWO, "A&B", },	// в оба аудиоканала поступает сумма выходов приемников.
};

static uint8_t dwatchmode;		// Левый/правый, A - main RX, B - sub RX

static size_t getvaltextmaisubrxmode(char * buff, size_t count, int_fast32_t value)
{
	ASSERT(value >= 0 && value < (int) MAINSUBRXMODE_COUNT);
	return local_snprintf_P(buff, count, "%s", mainsubrxmodes [value].label);
}

// Левый/правый, A - main RX, B - sub RX
static const struct paramdefdef xdwatchmode =
{
	QLABEL3("DUAL", "Dual RX", "DUAL"), 0, RJ_CB,	ISTEP1,
	ITEM_VALUE | ITEM_LISTSELECT,
	0, MAINSUBRXMODE_COUNT - 1,
	OFFSETOF(struct nvmap, dwatchmode),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& dwatchmode,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	getvaltextmaisubrxmode, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint8_t dwatchenable;

// включить
static const struct paramdefdef xdwatchenable =
{
	QLABEL3("DUALEN", "Dual RX", "DUALEN"), 0, RJ_ON,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	OFFSETOF(struct nvmap, dwatchenable),
	getselector0, nvramoffs0, valueoffs0,
	NULL,	// uint_fast16_t value pointer
	& dwatchenable,	// uint_fast8_t value pointer
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

// Показ маркера полосы пропускания второго VFO
uint_fast8_t hamradio_get_shofvfobmarker(void)
{
	switch (param_val(& xgsplitmode))
	{
	case VFOMODES_RIT:
	case VFOMODES_XIT:
		return 1;
	default:
		break;
	}
	if (param_val(& xdwatchenable))
		return gsubmode != SUBMODE_ISB;

	return 0;
}

#else /* WITHUSEDUALWATCH */

// Показ маркера полосы пропускания второго VFO
uint_fast8_t hamradio_get_shofvfobmarker(void)
{
	return 0;
}
#endif /* WITHUSEDUALWATCH */
#endif /* WITHIF4DSP */

/* по диапазону вытащить все параметры (и частоту) нового диапазона */
static void
loadnewband(
	vindex_t bn,
	uint_fast8_t bi
	)
{
	const uint_fast8_t bandset_no_check = 0;
	ASSERT(bi < 2);
	gdialfreqs [bi] = loadvfy32freq(bn);		/* восстанавливаем частоту */
	//PRINTF(PSTR("loadnewband: bn=%d, bi=%d, freq=%ld\n"), bn, bi, (unsigned long) gdialfreqs [bi]);
	const uint_fast32_t freq = gdialfreqs [bi];
	const uint_fast8_t ba = getfreqband(freq, bandset_no_check);
	const uint_fast8_t ant = geteffantenna(freq);
	const uint_fast8_t rxant = geteffrxantenna(freq);

#if WITHONLYBANDS
	const vindex_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
	tune_bottom_active [bi] = get_band_bottom(b);
	tune_top_active [bi] = get_band_top(b);
#endif

	loadmodeinfo(RMT_BAND(bn), bi, gdialfreqs [bi]);
	loadantenna(ba);
	loadbandprops(ba, ant, rxant);
}

/* Получить текущий submode для указанного банка
*/
static uint_fast8_t
getsubmode(
	uint_fast8_t bi		/* vfo bank index */
   )
{
	ASSERT(bi < 2);
	const uint_fast8_t moderow = gmoderows [bi];
	const uint_fast8_t modecol = getmodecol(moderow, bi);	/* выборка из битовой маски, Возможно, значение modecolmap бует откорректировано. */
	return modes [moderow] [modecol + 1];	/* выборка из битовой маски */
}

/* функция вызывается из updateboard при измененияя параметров приёма
 * Устанавливает "кэшированные" состояния режима работы -
   gsubmode, gagcmode, gfi, gmode.
*/

static void
setgsubmode(
	uint_fast8_t submode
   )
{
	/* подправить фильтр, АРУ и шаг перестройки в соответствии с новым режимим работы */
	/* выбор фильтра */
	//const struct modetempl * const pmodet = getmodetempl(submode);
	const uint_fast8_t mode = submodes [submode].mode;

	gsubmode = submode;
	gmode = mode;
}

#if ! WITHAGCMODENONE
#endif /* ! WITHAGCMODENONE */

#if WITHMODEM

void
modemchangefreq(
	uint_fast32_t f		// частота, которую устанавливаем по команде от CAT
	)
{
	const uint_fast8_t bi = getbankindex_tx(gtx);
	gdialfreqs [bi] = vfy32up(f, TUNE_BOTTOM, TUNE_TOP - 1, gdialfreqs [bi]);

#if WITHONLYBANDS
	const vindex_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
	tune_bottom_active [bi] = get_band_bottom(b);
	tune_top_active [bi] = get_band_top(b);
#endif
	//gpamps [bi] = loadvfy8up(RMT_PAMP_BASE(b), 0, PREAMPMODE_COUNT - 1, DEFPREAMPSTATE);	/* вытаскиваем признак включения предусилителя */
	//gatts [bi] = loadvfy8up(RMT_ATT_BASE(b), 0, ATTMODE_COUNT - 1, 0);	/* вытаскиваем признак включения аттенюатора */
	//gantennas [bi] = loadvfy8up(RMT_ANTENNA_BASE(b), 0, ANTMODE_COUNT - 1, 0);	/* вытаскиваем код включённой антенны */
	updateboard();	/* полная перенастройка (как после смены режима) */
}

void
modemchangespeed(
	uint_fast32_t speed100		// частота, которую устанавливаем по команде от CAT
	)
{
	uint_fast8_t i;

	for (i = 0; i < sizeof modembr2int100 / sizeof sizeof modembr2int100 [0]; ++ i)
	{
		if (speed100 == modembr2int100 [i])
		{
			gmodemspeed = i;
			updateboard();	/* полная перенастройка (как после смены режима) */
			return;
		}
	}
}


void
modemchangemode(
	uint_fast32_t modemmode		// частота, которую устанавливаем по команде от CAT
	)
{
	if (modemmode < 2)	/* 0: BPSK, 1: QPSK */
	{
		gmodemmode = modemmode;
		updateboard();	/* полная перенастройка (как после смены режима) */
	}
}


#endif /* WITHMODEM */

#if WITHCAT


static std::atomic<uint_fast8_t> catstateout(CATSTATEO_HALTED);

static uint_fast8_t catproccode = UINT8_MAX;
static void catkenwood_reset(void);

static void catmux_enable(uint_fast8_t code)
{
	const uint_fast8_t enable = code != BOARD_CATTYPE_OFF;
	if (catproccode == code)
		return;
	catproccode = code;

#if WITHCAT_KENWOOD
	catkenwood_reset();
#endif

	if (! enable)
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
		HARDWARE_CAT_ENABLERX(0);
		HARDWARE_CAT_ENABLETX(0);
		catstatein = CATSTATE_HALTED;
		catstateout = CATSTATEO_HALTED;
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
	}
	else
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
		HARDWARE_CAT_ENABLERX(1);
		catstatein = CATSTATE_WAITCOMMAND1;
		catstateout = CATSTATEO_SENDREADY;
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
	}
}

static void catmux_answer_request(uint_fast8_t i)	// call from user-mode
{
	if (i == UINT8_MAX)
		return;
	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		break;
	case BOARD_CATTYPE_OFF:
		break;
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		catyaesu_answer_request(i);
		break;
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		caticom_answer_request(i);
		break;
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		catkenwood_answer_request(i);
		break;
#endif
	}
}

static void catmux_cattimeout_cb(void * ctx)
{
	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		break;
	case BOARD_CATTYPE_OFF:
		break;
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		catyaesu_cattimeout_cb(ctx);
		break;
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		caticom_cattimeout_cb(ctx);
		break;
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		catkenwood_cattimeout_cb(ctx);
		break;
#endif
	}

}

static void catmux_answer_forming(void)
{
	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		break;
	case BOARD_CATTYPE_OFF:
		break;
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		catyaesu_answer_forming();
		break;
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		caticom_answer_forming();
		break;
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		catkenwood_answer_forming();
		break;
#endif
	}

}

static uint_fast8_t
catmux_processcatmsg(
	char c1,
	char c2,
	uint_fast8_t hasparam,
	uint_fast8_t pcount,	// количество символов за кодом команды
	const uint8_t * catp	// массив символов
	)
{

	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		return 0;
	case BOARD_CATTYPE_OFF:
		return 0;
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		return catyaesu_processcatmsg(c1, c2, hasparam, pcount, catp);
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		return caticom_processcatmsg(c1, c2, hasparam, pcount, catp);
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		return catkenwood_processcatmsg(c1, c2, hasparam, pcount, catp);
#endif
	}
	return 0;
}

/* вызывается из обработчика прерываний */
void cat2_parsechar(uint_fast8_t c)
{
	//PRINTF("0x%02X ", c);
	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		break;
	case BOARD_CATTYPE_OFF:
		break;
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		catyaesu_parsechar(c);
		break;
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		caticom_parsechar(c);
		break;
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		catkenwood_parsechar(c);
		break;
#endif
	}
}

/* вызывается из обработчика прерываний */
void cat2_disconnect(void)
{
	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		break;
	case BOARD_CATTYPE_OFF:
		break;
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		catyaesu_disconnect();
		break;
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		caticom_disconnect();
		break;
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		catkenwood_disconnect();
		break;
#endif
	}
}

void hftrx_bt_cat_rx_buffer(const uint8_t *data, uint16_t len) {
	IRQL_t oldIrql;
	if (board_get_catmux() != BOARD_CATMUX_BTSPP)
		return;
	IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
    for (uint16_t i = 0; i < len; ++i) {
    	cat2_parsechar(data[i]);
    }
    IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
}

/* вызывается из обработчика прерываний */
/* Получить следующий символ для передачи (только верхний регистр) */
static char catmux_getnextcw(void)
{
	switch (cattypes [gcattype].code)
	{
	default:
		ASSERT(0);
		return '\0';
	case BOARD_CATTYPE_OFF:
		return '\0';
#if WITHCAT_YAESU
	case BOARD_CATTYPE_YAESU:
		return catyaesu_getnextcw();
#endif
#if WITHCAT_ICOM
	case BOARD_CATTYPE_ICOM:
		return caticom_getnextcw();
#endif
#if WITHCAT_KENWOOD
	case BOARD_CATTYPE_KENWOOD:
		return catkenwood_getnextcw();
#endif
	}
}


/* функция для cat */
/* по диапазону вытащить все параметры (частота из f) нового диапазона. Старый НЕ записывать - идея в том, что записываются только по ручным операциям. */
static void
catchangefreq(
	uint_fast32_t f,		// частота, которую устанавливаем по команде от CAT
	uint_fast8_t bi
	)
{
	const uint_fast8_t bandset_no_check = 0;
	const vindex_t b = getfreqband(f, bandset_no_check);	/* определяем по частоте, в какоq диапазон переходим */

	if (gdialfreqs [bi] != f)
	{
		gdialfreqs [bi] = f;
		const vindex_t vi = getvfoindex(bi);
		storebandstate(vi, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
		storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
	}

#if WITHONLYBANDS
	tune_bottom_active [bi] = get_band_bottom(b);
	tune_top_active [bi] = get_band_top(b);
#endif
	if (aistate != 0)
	{
#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2
		catmux_answer_request(CAT_AN_INDEX);
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */
		catmux_answer_request(CAT_RA_INDEX);
		catmux_answer_request(CAT_PA_INDEX);
	}
#if WITHKEYBOARD || WITHTOUCHGUI
	// не должно быть при удаленном управлении
	loadantenna(b);
	const uint_fast8_t effantenna = geteffantenna(gdialfreqs [bi]);
	const uint_fast8_t effrxantenna = geteffrxantenna(gdialfreqs [bi]);
	loadbandprops(b, effantenna, effrxantenna);
#else
	//#warning No automatic antenna select - manual only
#endif /* WITHKEYBOARD || WITHTOUCHGUI */
//	const uint_fast8_t effantenna = geteffantenna(gdialfreqs [bi]);
//	const uint_fast8_t effrxantenna = geteffrxantenna(gdialfreqs [bi]);
//	loadbandprops(bg, effantenna, effrxantenna);
}

static void catchangesplit(
	uint_fast8_t enable,
	int_fast16_t delta
	)
{
	cat_param_setvalue(& xgsplitmode, enable ? VFOMODES_SPLIT : VFOMODES_OFF);
}

#endif /* WITHCAT */

/* расчёты частот ПЧ */

#if 1
/* Смена знака параметра в зависимости от lsbflag */
#define UPPERTOSIGN(lsbflag, value) (((lsbflag) == 0) ? (value) : - (value))
#define UPPERTOSIGN16(lsbflag, value) (((lsbflag) == 0) ? (value) : - (value))
#else
static int_fast32_t UPPERTOSIGN(
	uint_fast8_t lsbflag,
	int_fast32_t v
	)
{
	return lsbflag ? - v : v;
}
static int_fast16_t UPPERTOSIGN16(
	uint_fast8_t lsbflag,
	int_fast16_t v
	)
{
	return lsbflag ? - v : v;
}
#endif
/*
 * получить число герц - тон CW сигнала (в десятках герц).
 * Для телеграфа отображается частота сигнала при частоте cwpitch, при SSB - при нулевых биениях
 */
static int_least16_t
gettone_bymode(
	uint_fast8_t mode		/* код режима работы */
	)
{
	if (mode != MODE_CW)
		return 0;
	return gcwpitch10 * CWPITCHSCALE;
}


/*
 * получить число герц - тон CW сигнала (в десятках герц).
 * Для телеграфа отображается частота сигнала при частоте cwpitch, при SSB - при нулевых биениях
 */
static int_least16_t
gettone_bysubmode(
	uint_fast8_t submode,		/* код режима работы */
	uint_fast8_t forcelsb		/* когда режим работы smart, требуется этот параметр */
	)
{
	const int_least16_t t = gettone_bymode(submodes [submode].mode);
	return UPPERTOSIGN16(getsubmodelsb(submode, forcelsb), t);
}

/* После установки нового режима работы кнопками попадаем сюда.
 * В случае необходимости корректируется
 * частота приема (gfreq) для сохранения прежнего тона биений.
 */
static void
gsubmodechange(
	uint_fast8_t newsubmode,
	uint_fast8_t bi				/* bank index */
	)
{
	uint_fast32_t freq = gdialfreqs [bi];
	const uint_fast8_t forcelsb = getforcelsb(freq);

	/* коррекция частоты настройки для сохранения постоянного тона при переходе на узкую плолсу */
	const int_fast16_t delta = stayfreq ? 0 : (gettone_bysubmode(newsubmode, forcelsb) - gettone_bysubmode(gsubmode, forcelsb));

	/* Обработка изменения частоты из-за изменения режима.
		контроль изменения частоты убран, так если происходит попытка "выпрыгнуть" из
		любительского диапазона - это имеет смысл, при входе из обзорного в любительский
		ограничение по диапазону (который шире) смысла не имеет.
		*/

	if (delta < 0)
	{
		/* автоматическое изменение "вниз" */
		//const uint_fast32_t lowfreq = bandsmap [b].bottom;
		freq = prevfreq(freq, freq - (- delta), 10UL, TUNE_BOTTOM);
		gdialfreqs [bi] = freq;

		{
			const vindex_t vi = getvfoindex(bi);
			storebandstate(vi, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
			storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
		}
	}
	else if (delta > 0)
	{
		/* автоматическое изменение "вверх" */
		//const uint_fast32_t topfreq =  bandsmap [b].top;
		//freq = nextfreq(freq, freq + delta10 * 10UL, 10UL, topfreq);
		freq = nextfreq(freq, freq + delta, 10UL, TUNE_TOP);
		gdialfreqs [bi] = freq;

		{
			const vindex_t vi = getvfoindex(bi);
			storebandstate(vi, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
			storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
		}
	}
	else
	{
		{
			const vindex_t vi = getvfoindex(bi);
			storebandstate(vi, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
		}
	}
}

#if defined (RTC1_TYPE)

static uint16_t grtcyear;
static uint8_t grtcmonth, grtcday;
static uint8_t grtchour, grtcminute, grtcseconds;

static const struct paramdefdef xgrtcyear = {
	QLABEL2("TM YEAR", "Year"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	2015, 2099,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	& grtcyear,
	NULL,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgrtcmonth = {
	QLABEL2("TM MONTH", "Month"), 0, RJ_CB,	ISTEP1,
	ITEM_VALUE | ITEM_LISTSELECT,
	1, 12,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& grtcmonth,
	getzerobase, /* складывается со смещением и отображается */
	getvaltextmonth, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgrtcday = {
	QLABEL2("TM DAY", "Day"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	1, 31,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& grtcday,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgrtchour = {
	QLABEL2("TM HOUR", "Hour"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, 23,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& grtchour,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
static const struct paramdefdef xgrtcminute = {
	QLABEL2("TM MIN", "Minute"),  0, RJ_UNSIGNED,	ISTEP1,
	ITEM_VALUE,
	0, 59,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& grtcminute,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static uint8_t grtcstrobe;
static uint8_t grtcstrobe_shadow;
static const struct paramdefdef xgrtcstrobe = {
	QLABEL2("TM SET", "Set"), 0, RJ_YES,	ISTEP1,
	ITEM_VALUE,
	0, 1,
	MENUNONVRAM,
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& grtcstrobe,
	getzerobase, /* складывается со смещением и отображается */
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};

static void getstamprtc(void)
{
	uint_fast16_t vyear;
	uint_fast8_t vmonth, vday;
	uint_fast8_t vhour, vminute, vseconds;

	param_setvalue(& xgrtcstrobe, 0);
	grtcstrobe_shadow = 0;
	board_rtc_getdatetime(& vyear, & vmonth, & vday, & vhour, & vminute, & vseconds);
	param_setvalue(& xgrtcyear, vyear);
	param_setvalue(& xgrtcmonth, vmonth);
	param_setvalue(& xgrtcday, vday);
	param_setvalue(& xgrtchour, vhour);
	param_setvalue(& xgrtcminute, vminute);
}

static void board_setrtcstrobe(uint_fast8_t val)
{
	if (val != grtcstrobe_shadow && val != 0)
	{
		board_rtc_setdatetime(
				param_val(& xgrtcyear),
				param_val(& xgrtcmonth),
				param_val(& xgrtcday),
				param_val(& xgrtchour),
				param_val(& xgrtcminute),
				0);
	}
	grtcstrobe_shadow = val;
}

#endif /* defined (RTC1_TYPE) */

#if WITHCAT
static uint_fast8_t findcatbaudrate(uint_fast8_t old, uint_fast32_t baudrate)
{
	const uint_fast8_t v = baudrate / BRSCALE;
	uint_fast8_t i;
	for (i = 0; i < ARRAY_SIZE(catbr2int); ++ i)
	{
		if (catbr2int [i] == v)
			return i;
	}
	return old;
}

static uint_fast8_t findcattype(uint_fast8_t old, uint_fast8_t code)
{
	uint_fast8_t i;
	for (i = 0; i < ARRAY_SIZE(cattypes); ++ i)
	{
		if (cattypes [i].code == code)
			return i;
	}
	return old;
}
#endif /* WITHCAT */

static int_fast32_t

getsynthref(
	uint_fast8_t mode		/* код семейства режимов работы */
	)
{
#if defined(REFERENCE_FREQ)
	(void) mode;
	return param_val(& xgreffrquency);
#else
	(void) mode;
	return 0;
#endif
}
// Возврат кода варианта управления гетеродином конвертора
// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
static uint_fast8_t
getsidelo0(
	uint_fast32_t freq
	)
{
#if defined (LO0_SIDE_F)
	/* Управление гетеродином конвертора предопределено в конфигурационном файле */
	/* Возвращаемый код зависит от частоты */
	return LO0_SIDE_F(freq);	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED

#elif defined (LO0_SIDE)
	/* Управление гетеродином конвертора предопределено в конфигурационном файле */
	return LO0_SIDE;	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED

#else

	#error Undefined LO0_SIDE value LOCODE_XXX

#endif
}

// Возврат кода варианта управления первым гетеродином
// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
static uint_fast8_t
getsidelo1(
	uint_fast32_t freq
	)
{
#if defined (LO1_SIDE_F)
	/* Управление первым гетеродином предопределено в конфигурационном файле */
	/* Возвращаемый код зависит от частоты */
	return LO1_SIDE_F(freq);	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED

#elif defined (LO1_SIDE)
	/* Управление первым гетеродином предопределено в конфигурационном файле */
	return LO1_SIDE;	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED

#else

	#error Undefined LO1_SIDE value LOCODE_XXX

#endif
}

// Возврат кода варианта управления последнм гетеродином
// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
static uint_fast8_t
getsidelo4(void)
{
#if defined (LO4_SIDE)
	/* Управление последгтм гетеродином предопределено в конфигурационном файле */
	return LO4_SIDE;	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED

#else

	#error Undefined LO4_SIDE value

#endif
}

/* получение частоты опорника конвертора */
static int_fast32_t
getlo0(
	   uint_fast32_t lo0hint
	   )
{
	return (int_fast32_t) lo0hint;
}

/* возврат желаемой частоты гетеродина конвертора */
static uint_fast32_t
gethintlo0(
	uint_fast32_t freq,
	uint_fast8_t lo0side	/* формируем гетеродин для указанной боковой полосы */
	)
{
#if XVTR_R820T2
//	const uint_fast32_t lo0step = R820T_LOSTEP;
//	// дискретность перестройки гетеродина конвертора
//	if (lo0side == LOCODE_UPPER)		/* При преобразовании на этом гетеродине происходит инверсия спектра */
//		return ((freq + R820T_IFFREQ) + lo0step / 2) / lo0step * lo0step;
//	else if (lo0side == LOCODE_LOWER)	/* При преобразовании на этом гетеродине нет инверсии спектра */
//		return ((freq - R820T_IFFREQ) + lo0step / 2) / lo0step * lo0step;
	if (lo0side == LOCODE_UPPER || lo0side ==  LOCODE_LOWER)
		return freq;
	else
		return 0;
//	return freq;
#elif 0
	// используется конвертор с фиксировнным гетеродином
	return 116000000uL;
#else
	return 0;
#endif
}



/* Возврат номера кварца для второго гетеродина */
static uint_fast8_t
gethintlo2(
	uint_fast32_t freq
	)
{
	return 0;
}

/* перенастройка формирования гетеродина для указанного режима. */
static void

update_lo0(
	uint_fast32_t lo0hint,		/* код частоты ковертора (не всегда совпадает с частотой) */
	uint_fast8_t lo0side
	)
{
	const uint_fast8_t enable = lo0side != LOCODE_INVALID;
	board_set_xvrtr(enable);
	synth_lo0_setfreq(getlo0(lo0hint), enable);
#if WITHIF4DSP
#if XVTR_R820T2
	board_set_swaprts(enable);	/* При преобразовании на этом гетеродине происходит инверсия спектра */
#else /* XVTR_R820T2 */
	board_set_swaprts(lo0side == LOCODE_LOWER);	/* При преобразовании на этом гетеродине происходит инверсия спектра */
#endif /* XVTR_R820T2 */
#endif /* WITHIF4DSP */
}


// return value: LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
static uint_fast8_t
getsidelo6(
	uint_fast8_t mode,		/* код семейства режимов работы */
	uint_fast8_t tx
	)
{
#if defined (LO6_SIDE)
	/* Управление этим гетеродином предопределено в конфигурационном файле */
	return LO6_SIDE;	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
#elif WITHIF4DSP
	return LOCODE_TARGETED;	/* Этот гетеродин управляется для получения требуемой боковой */
#else /* WITHIF4DSP */
	return LOCODE_LOWER;	/* При преобразовании на этом гетеродине нет инверсии спектра */
#endif /* WITHIF4DSP */
}

int_fast16_t hamradio_getritxitoffset2(uint_fast8_t pathi, uint_fast8_t * active)
{
	switch (param_val(& xgsplitmode))
	{
	default:
	case VFOMODES_OFF:
		* active = 0;
		return 0;
	case VFOMODES_SPLIT:
		* active = 0;
		return 0;
	case VFOMODES_RIT:
		* active = 1;
		return pathi == 0 ? param_val(& xgritxitoffset) : 0;
	case VFOMODES_XIT:
		* active = 1;
		return pathi != 0 ? param_val(& xgritxitoffset) : 0;

	}
}

int_fast16_t hamradio_getritxitoffset(uint_fast8_t pathi)
{
	uint_fast8_t active;
	return hamradio_getritxitoffset2(pathi, & active);
}

#if WITHIF4DSP

// Значение частоты среза для фильтра ПЧ
// при применении алгоритма Уивера.
// Возвращаем полную полосу пропускания тракта.
// INT16_MAX - для обхода фильтра
static  int_fast16_t
getif6bw(
	uint_fast8_t mode,		/* код семейства режимов работы */
	uint_fast8_t tx,
	uint_fast8_t wide		/* способ расчета полосы пропускания */
	)
{
	const uint_fast8_t bwseti = mdt [mode].bwsetis [tx];	// индекс банка полос пропускания для данного режима
	const int_fast16_t bw6 = mdt [mode].bw6s [tx];
	if (bw6 != 0)
		return bw6;

	switch (mode)
	{
#if WITHMODEM
	case MODE_MODEM:
		// для передачи берется из таблицы
		return (uint_fast64_t) modembr2int100 [gmodemspeed] * 28 / 100 / 10;	// bw=symbol rate * 1.4

#endif /* WITHMODEM */

	case MODE_NFM:
		return bwseti_getnfmbw(bwseti, tx);

#if WITHFREEDV
	case MODE_FREEDV:
#endif /* WITHFREEDV */
	case MODE_CW:
	case MODE_SSB:
	case MODE_DIGI:
		if (! wide)
		{
			return bwseti_getwidth(bwseti);
		}
		else
		{
			const int_fast16_t lowcut = bwseti_getlow(bwseti);
			const int_fast16_t highcut = bwseti_gethigh(bwseti);
			return (highcut - lowcut);
		}

	case MODE_ISB:
		{
			const int_fast16_t highcut = bwseti_gethigh(bwseti);
			return 2 * highcut;
		}

#if WITHRTTY
	case MODE_RTTY:
		{
			return param_val(& xgrttyshift) + 4 * param_val(& xgrttybaudrate10) / 10;
		}
	case MODE_JTTY:
		{
			return 600;
		}
#endif /* WITHRTTY */

	// большинство режимов по констатне из тассива mdt [mode].
	default:
		if (tx)
			return INT16_MAX;	/* PASSTROUGH */
		return bwseti_gethigh(bwseti) * 2;
	}
	return 0;
}


/* получить левый (низкочастотный) скат полосы пропускания для отображения "шторки" на спектранализаторе */
int_fast16_t
hamradio_getleft_bp(uint_fast8_t pathi)
{
	const uint_fast8_t bi = getbankindex_pathi(pathi);
	const uint_fast32_t freq = hamradio_get_dialfreq_pathi(pathi);
	const uint_fast8_t forcelsb = getforcelsb(freq);
	const uint_fast8_t submode = getsubmode(bi);	// брать модуляцию нужного приемника
	const uint_fast8_t alsbmode = getsubmodelsb(submode, forcelsb);	// Принимаемая модуляция на нижней боковой
	const struct modetempl * const pmodet = getmodetempl(submode);
	const uint_fast8_t bwseti = pmodet->bwsetis [gtx];
	const uint_fast8_t mode = submodes [submode].mode;
	const int_fast16_t cwpitch = gcwpitch10 * CWPITCHSCALE;

	switch (mode)
	{
	case MODE_SSB:
	case MODE_DIGI:
		return alsbmode ? - bwseti_gethigh(bwseti) : bwseti_getlow(bwseti);

	case MODE_CW:
		return alsbmode ? - bwseti_gethigh(bwseti) + cwpitch: bwseti_getlow(bwseti) - cwpitch;

	default:
		return - getif6bw(mode, gtx, bwseti_getwide(bwseti)) / 2;	// TODO: учесть возврат INT16_MAX
	}
}

/* получить правый (высокочастотный) скат полосы пропускания для отображения "шторки" на спектранализаторе */
int_fast16_t
hamradio_getright_bp(uint_fast8_t pathi)
{
	const uint_fast8_t bi = getbankindex_pathi(pathi);
	const uint_fast32_t freq = hamradio_get_dialfreq_pathi(pathi);
	const uint_fast8_t forcelsb = getforcelsb(freq);
	const uint_fast8_t submode = getsubmode(bi);	// брать модуляцию нужного приемника
	const uint_fast8_t alsbmode = getsubmodelsb(submode, forcelsb);	// Принимаемая модуляция на нижней боковой
	const struct modetempl * const pmodet = getmodetempl(submode);
	const uint_fast8_t bwseti = pmodet->bwsetis [gtx];
	const uint_fast8_t mode = submodes [submode].mode;
	const int_fast16_t cwpitch = gcwpitch10 * CWPITCHSCALE;

	switch (mode)
	{
	case MODE_SSB:
	case MODE_DIGI:
		return alsbmode ? - bwseti_getlow(bwseti) : bwseti_gethigh(bwseti);

	case MODE_CW:
		return alsbmode ? - bwseti_getlow(bwseti) + cwpitch : bwseti_gethigh(bwseti) - cwpitch;

	default:
		return getif6bw(mode, gtx, bwseti_getwide(bwseti)) / 2;	// TODO: учесть возврат INT16_MAX
	}
}

#endif /* WITHIF4DSP */

// Значение частоты для восстановления сигнала
static  int_fast32_t
getlo6(
	uint_fast8_t mode,		/* код семейства режимов работы */
	uint_fast8_t tx,
	uint_fast8_t wide,		/* способ осчёта полосы пропускания */
	int_fast16_t ifshift
	)
{
#if WITHIF4DSP
	const uint_fast8_t bwseti = mdt [mode].bwsetis [tx];	// индекс банка полос пропускания для данного режима
	switch (mode)
	{
	case MODE_ISB:
		return 0;

	case MODE_SSB:
	case MODE_DIGI:
	case MODE_CW:
		if (wide)
		{
			const int_fast16_t lowcut = bwseti_getlow(bwseti);
			const int_fast16_t highcut = bwseti_gethigh(bwseti);
			return (highcut - lowcut) / 2 + lowcut + ifshift; 	// частота центра полосы пропускания
		}
		else
		{
			return tx != 0 ? 0 : gcwpitch10 * CWPITCHSCALE;
		}

	case MODE_DRM:
		return DEFAULT_DRM_PITCH;	/* тон DRM - 12 кГц*/

	case MODE_RTTY:
		return DEFAULT_RTTY_PITCH;	/* тон DIGI modes - 2.125 кГц */
	case MODE_JTTY:
		return DEFAULT_JTTY_PITCH;	/* тон DIGI modes - 2.125 кГц */

#if WITHMODEM
	case MODE_MODEM:
		return tx ? 0 : 0;		// модем принимает квадратуры
#endif /* WITHMODEM */

#if WITHFREEDV
	case MODE_FREEDV:
		return tx ? 0 : 0;		// модем принимает квадратуры
#endif /* WITHFREEDV */

	default:
		// AM. NFM и остальные - принимаются на baseband
		return 0;
	}
#else /* WITHIF4DSP */
	return 0; //- ifshift;	// В недопустимых режимах значение 0 уже обеспечено.
#endif /* WITHIF4DSP */
}

// Выходные частоты устройства (для SSB - частота подавленной несущей).
// Для классических структутр приёмо-передатчиков передача телеграфа делается разбалансом
// формирователя SSB или иным способом из сигнала гетеродина - это указывается
// возвратом "0" в режиме CW на передаче.
// Для IF DSP и DDC/DUC структур нулевая частота при передаче означает подачу на DUC постоянной составляющей в baseband.

static  int_fast32_t
getif6(
	uint_fast8_t mode,		/* код семейства режимов работы */
	uint_fast8_t tx,
	uint_fast8_t wide		/* способ осчёта полосы пропускания */
	)
{
	switch (mode)
	{
	case MODE_CW:
		return tx != 0 ? 0 : gcwpitch10 * CWPITCHSCALE;

	case MODE_DRM:
		return DEFAULT_DRM_PITCH;	/* тон DRM - 12 кГц*/

	case MODE_RTTY:
		return DEFAULT_RTTY_PITCH;	/* тон RTTY modes - 2.125 кГц */

	case MODE_JTTY:
		return DEFAULT_JTTY_PITCH;	/* тон RTTY modes - 2.125 кГц */

	default:
		return 0;
	}
}

/*
 * Возврат значения ПЧ для цифровой обработки
 * 1/4 FS (12 kHz) или 0
*/
static  int_fast32_t
getlo5(
	uint_fast8_t mode,		/* код семейства режимов работы */
	uint_fast8_t tx
	)
{
#if WITHIF4DSP
	return dsp_get_ifreq();	/* 1/4 FS (12 kHz) или 0 для DSP */
#else /* WITHIF4DSP */
	return 0;
#endif /* WITHIF4DSP */
}

// Сторона гетеродина, переносящего сигнал ПЧ с 12 кГц на baseband для цифровой обработки
// Или, в классических структурах, перенос с последней ПЧ на звук.
// return value: LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED

static uint_fast8_t
getsidelo5(
	uint_fast8_t mode,		/* код семейства режимов работы */
	uint_fast8_t tx
	)
{
#if defined (LO5_SIDE)
	/* Управление этим гетеродином предопределено в конфигурационном файле */
	return LO5_SIDE;	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
#else
	return mdt [mode].lo5side [tx];
#endif /* */
}

static uint_fast8_t
getlo4enable(
	uint_fast8_t mode,
	uint_fast8_t tx
	)
{
#if defined (LO5_SIDE)
	return 1;
#else
	return mdt [mode].lo5side [tx] != LOCODE_INVALID;
#endif
}

// вызывается из user mode
static uint_fast8_t
getactualtune(void)
{
	txreq_t * const txreqp = & txreqst0;

	return txreq_gettxtone(txreqp) || txreq_getreqautotune(txreqp);
}

// текущее состояние TUNE
uint_fast8_t hamradio_get_tunemodevalue(void)
{
	return getactualtune();
}

// вызывается из user mode
// Возвращает поизнак необходимости сбросить мощность сейчас (например, запрос от автотюнера)
uint_fast8_t
getactualdownpower(txreq_t * txreqp)
{
	return
	#if WITHTX
		(param_val(& xgdownatcwtune) && txreq_gettxtone(txreqp)) ||	/* снижаем мощность до "тюнерной" при нажатии TUNE */
		txreq_getreqautotune(txreqp) || hardware_get_tune() ||
	#endif /* WITHTX */
		0;
}

#if WITHTX

/* возвращаем 0..100 для кода на разъеме ACC (bandf3hint) */
static int_fast32_t
makebandf2adjust(
	uint_fast8_t lpfno, 	// 0..15 - код диапазона bandf3hint
	int_fast32_t amplitude	// 0..WITHPOWERTRIMMAX 0..100 - относительная мощность
	)
{
	if (lpfno >= ARRAY_SIZE(gbandf2adj))
		return amplitude;

#if WITHPACLASSA
	if (param_val(& xgclassamode))
		return gbandf2adj [lpfno].adj_classa * amplitude / WITHPOWERTRIMMAX;
#endif /* WITHPACLASSA */

	// расчет наклона графика
	const int a_ref = 31;	// значение множителя для точки а - sqrt(10000)
	const int b_ref = 100;	// значение множителя для точки b

	const int a = ulmin(gbandf2adj [lpfno].adj_a, gbandf2adj [lpfno].adj_b);	/* 10%	*/
	const int b = ulmax(gbandf2adj [lpfno].adj_a, gbandf2adj [lpfno].adj_b);	/* 100%	*/

	/* наклон графика */
	const int multiplier = b - a;
	const int divider = b_ref - a_ref;	/* входная разница 100 - 10 процентов от амплитуды */

	const int distance_a = amplitude - a_ref;
	const int outv = (int) ((long) distance_a * multiplier / divider) + a;

	//PRINTF("makebandf2adjust: ampl=%u, a=%u, b=%u\n", amplitude, a, b);
	return slmin(b, slmax(outv, 0));
}

#if WITHTX
#if WITHPOWERTRIM
static const struct paramdefdef xgtunepower =
{
	QLABEL("ATU PWR"),  0, RJ_UNSIGNED, ISTEP5,		/* мощность при работе автоматического согласующего устройства */
	ITEM_VALUE,
	WITHPOWERTRIMMIN, WITHPOWERTRIMMAX,
	OFFSETOF(struct nvmap, gtunepower),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gtunepower,
	getzerobase,
	NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#elif WITHPOWERLPHP
static const struct paramdefdef xgtunepowerlphp =
{
	QLABEL("ATU PWR"), 0, RJ_CB,	ISTEP1,		/* мощность при работе автоматического согласующего устройства */
	ITEM_VALUE | ITEM_LISTSELECT,
	0, PWRMODE_COUNT - 1,
	OFFSETOF(struct nvmap, gtunepower),
	getselector0, nvramoffs0, valueoffs0,
	NULL,
	& gtunepower,
	getzerobase,
	getvaltextpwrmode, /* getvaltext получить текст значения параметра - see RJ_CB */
};
#endif
#endif /* WITHTX */

/* возвращает 0..WITHPOWERTRIMMAX */
static int_fast32_t
getactualtxpwr(void)
{
	return getactualdownpower(& txreqst0) ?
			param_val(& xgtunepower) :
			param_val(& xgnormalpower);
}

/* Возвращает 0..WITHPOWERTRIMMAX */
static int_fast32_t
getactualtxampl(void)
{
#if WITHPOWERTRIM
	int_fast32_t v = getactualtxpwr();
	return SQRTF((FLOAT_t) v / WITHPOWERTRIMMAX) * WITHPOWERTRIMMAX;

#elif WITHPOWERLPHP
	return WITHPOWERTRIMMAX;

#else
	return WITHPOWERTRIMMAX;

#endif /* WITHPOWERLPHP */
}

/* Возвращает  BOARDPOWERMIN..BOARDPOWERMAX */
static uint_fast8_t
getactualtxboard(void)
{
#if WITHPOWERTRIM
	return BOARDPOWERMAX;

#elif WITHPOWERLPHP
	/* установить выходную мощность передатчика BOARDPOWERMIN..BOARDPOWERMAX */
	return getactualdownpower(& txreqst0) ? pwrmodes [gpwratunei].code : pwrmodes [param_val(& xgpwri)].code;

#else
	return BOARDPOWERMAX;

#endif /* WITHPOWERLPHP */
}

#endif /* WITHTX */

// получить submode для тракта, возможно замененный на CWZ в случае формирования сигнала настройки.
static uint_fast8_t
getasubmode(uint_fast8_t pathi)
{
	const uint_fast8_t bi = getbankindex_pathi(pathi);	/* vfo bank index */
	/* преустановка всех параметров приемника или передатчика под новый режим */
	const uint_fast8_t pathsubmode = getsubmode(bi);

#if WITHMODESETSMART
	const uint_fast8_t submode = (getactualtune() == 0) ? pathsubmode : SUBMODE_CWZSMART;	// mode_cwz обеспечивает формирование сигнала самоконтроля при передаче.
#else /* WITHMODESETSMART */
	const uint_fast8_t submode = (getactualtune() == 0) ? pathsubmode : SUBMODE_CWZ;	// mode_cwz обеспечивает формирование сигнала самоконтроля при передаче.
#endif /* WITHMODESETSMART */
	return submode;
}

// get actual mode
// Только показ названия режима (и CAT) используют getsubmode(bi);
// Для установки режимов надо использовать данную функцию.
static uint_fast8_t
getamode(uint_fast8_t pathi)
{
	const uint_fast8_t asubmode = getasubmode(pathi);
	return gdatamode && getactualtune() == 0 ? MODE_DIGI :  submodes [asubmode].mode;
}

#endif /* ! WITHISBOOTLOADER */

/*
 * Установка параметров, влияющих на работу валкодера, цветовой схемой дисплея.
 */
static void
updateboard2(void)
{
#if WITHENCODER
	encoder_set_resolution4(& encoder1, encresols [param_val(& xgenc1pulses)] * ENCRESSCALE, param_val(& xgenc1dynamic));
#if WITHENCODER_SUB
	encoder_set_resolution4(& encoder_sub, encresols [param_val(& xgencsubpulses)] * ENCRESSCALE, param_val(& xgencsubdynamic));
#endif /* WITHENCODER_SUB */
#if WITHENCODER_1F
	encoder_set_resolution1(& encoder_ENC1F, 24);
#endif /* WITHENCODER_1F */
#if WITHENCODER_2F
	encoder_set_resolution1(& encoder_ENC2F, 24);
#endif /* WITHENCODER_2F */
#if WITHENCODER_3F
	encoder_set_resolution1(& encoder_ENC3F, 24);
#endif /* WITHENCODER_3F */
#if WITHENCODER_4F
	encoder_set_resolution1(& encoder_ENC4F, 24);
#endif /* WITHENCODER_4F */

#endif /* WITHENCODER */
	display2_setbgcolor(COLORPIP_BLACK);
}

static uint_fast8_t
getlsbfull(
	uint_fast8_t lsb,
	const uint_fast8_t * sides,
	uint_fast8_t size
	)
{
	while (size --)
		lsb ^= * sides ++ == LOCODE_UPPER;
	return lsb;
}

/* Получение признака LSB для LO0..LO6 */
static uint_fast8_t
getlsbloX(
	uint_fast8_t lsb,
	uint_fast8_t keyindex,	// 0..6 - номер LOx
	const uint_fast8_t * sides,
	uint_fast8_t size
	)
{
	const uint_fast8_t keyside = sides [keyindex];
	if (keyside == LOCODE_TARGETED)
		return getlsbfull(lsb, sides, size);
	return keyside == LOCODE_UPPER;
}

/* получение значение делителя в тракте lo1 перед подачей на смеситель */
static uint_fast8_t getlo1div(
	uint_fast8_t tx
	)
{
#if LO1FDIV_ADJ
	return UINT8_C(1) << lo1powmap [tx];
#elif defined (LO1_POWER2)
	return UINT8_C(1) << LO1_POWER2;
#else
	return UINT8_C(1);
#endif
}


// speex

#if WITHINTEGRATEDDSP

#ifdef WITHLEAKYLMSANR

#define LEAKYLMSDLINE_SIZE 256 //512 // was 256 //2048   // dline_size
// 1024 funktioniert nicht
typedef struct
{// Automatic noise reduction
	// Variable-leak LMS algorithm
	// taken from (c) Warren Pratts wdsp library 2016
	// GPLv3 licensed
//	#define DLINE_SIZE 256 //512 //2048  // dline_size
	int16_t n_taps; // =     64; //64;                       // taps
	int16_t delay; // =    16; //16;                       // delay
	int dline_size; // = LEAKYLMSDLINE_SIZE;
	//int ANR_buff_size = FFT_length / 2.0;
	int position;// = 0;
	float32_t two_mu;// =   0.0001;   typical: 0.001 to 0.000001  = 1000 to 1 -> div by 1000000     // two_mu --> "gain"
	uint32_t two_mu_int;
	float32_t gamma;// =    0.1;      typical: 1.000 to 0.001  = 1000 to 1 -> div by 1000           // gamma --> "leakage"
	uint32_t gamma_int;
	float32_t lidx;// =     120.0;                      // lidx
	float32_t lidx_min;// = 0.0;                      // lidx_min
	float32_t lidx_max;// = 200.0;                      // lidx_max
	float32_t ngamma;// =   0.001;                      // ngamma
	float32_t den_mult;// = 6.25e-10;                   // den_mult
	float32_t lincr;// =    1.0;                      // lincr
	float32_t ldecr;// =    3.0;                     // ldecr
	//int ANR_mask = ANR_dline_size - 1;
	//int mask;// = DLINE_SIZE - 1;
	int in_idx;// = 0;
	float32_t d [LEAKYLMSDLINE_SIZE];
	float32_t w [LEAKYLMSDLINE_SIZE];
	uint8_t on;// = 0;
	uint8_t notch;// = 0;
} lLMS;

static lLMS leakyLMS;

static void AudioDriver_LeakyLmsNr_Init(void)
{
    /////////////////////// LEAKY LMS noise reduction
    leakyLMS.n_taps =     64; //64;                       // taps
    leakyLMS.delay =    16; //16;                       // delay
    leakyLMS.dline_size = LEAKYLMSDLINE_SIZE;
    //int ANR_buff_size = FFT_length / 2.0;
    leakyLMS.position = 0;
    leakyLMS.two_mu =   0.0001;                     // two_mu --> "gain"
    leakyLMS.two_mu_int = 100;
    leakyLMS.gamma =    0.1;                      // gamma --> "leakage"
    leakyLMS.gamma_int = 100;
    leakyLMS.lidx =     120.0;                      // lidx
    leakyLMS.lidx_min = 0.0;                      // lidx_min
    leakyLMS.lidx_max = 200.0;                      // lidx_max
    leakyLMS.ngamma =   0.001;                      // ngamma
    leakyLMS.den_mult = 6.25e-10;                   // den_mult
    leakyLMS.lincr =    1.0;                      // lincr
    leakyLMS.ldecr =    3.0;                     // ldecr
    //int leakyLMS.mask = leakyLMS.dline_size - 1;
    //leakyLMS.mask = LEAKYLMSDLINE_SIZE - 1;
    leakyLMS.in_idx = 0;
    leakyLMS.on = 0;
    leakyLMS.notch = 0;
    /////////////////////// LEAKY LMS END

}

// Automatic noise reduction
// Variable-leak LMS algorithm
// taken from (c) Warren Pratts wdsp library 2016
// GPLv3 licensed
void AudioDriver_LeakyLmsNr(float32_t * in_buff, float32_t * out_buff, int buff_size, int notch)
{
    int i, j, idx;
    float32_t c0, c1;
    float32_t y, error, sigma, inv_sigp;
    float32_t nel, nev;
	for (i = 0; i < buff_size; i++)
	{
		leakyLMS.d [leakyLMS.in_idx] = in_buff[i];

		y = 0;
		sigma = 0;

		for (j = 0; j < leakyLMS.n_taps; j ++)
		{
			idx = (leakyLMS.in_idx + j + leakyLMS.delay) % leakyLMS.dline_size;
			y += leakyLMS.w [j] * leakyLMS.d [idx];
			sigma += leakyLMS.d [idx] * leakyLMS.d [idx];
		}
		inv_sigp = 1 / (sigma + (float32_t) 1e-10);
		error = leakyLMS.d [leakyLMS.in_idx] - y;

		if (notch)
		{ // automatic notch filter
			out_buff[i] = error;
		}
		else
		{ // noise reduction
			out_buff[i] = y;
		}
//          leakyLMS.out_buff[2 * i + 1] = 0.0;

		if ((nel = error * (1 - leakyLMS.two_mu * sigma * inv_sigp)) < 0)
			nel = - nel;
		if ((nev = leakyLMS.d [leakyLMS.in_idx] - (1 - leakyLMS.two_mu * leakyLMS.ngamma) * y - leakyLMS.two_mu * error * sigma * inv_sigp) < 0)
			nev = - nev;
		if (nev < nel)
		{
			if ((leakyLMS.lidx += leakyLMS.lincr) > leakyLMS.lidx_max)
				leakyLMS.lidx = leakyLMS.lidx_max;
		}
		else
		{
			if ((leakyLMS.lidx -= leakyLMS.ldecr) < leakyLMS.lidx_min)
				leakyLMS.lidx = leakyLMS.lidx_min;
		}
		leakyLMS.ngamma = leakyLMS.gamma * (leakyLMS.lidx * leakyLMS.lidx) * (leakyLMS.lidx * leakyLMS.lidx) * leakyLMS.den_mult;

		c0 = 1 - leakyLMS.two_mu * leakyLMS.ngamma;
		c1 = leakyLMS.two_mu * error * inv_sigp;

		for (j = 0; j < leakyLMS.n_taps; j++)
		{
			idx = (leakyLMS.in_idx + j + leakyLMS.delay) % leakyLMS.dline_size;
			leakyLMS.w [j] = c0 * leakyLMS.w [j] + c1 * leakyLMS.d [idx];
		}
		leakyLMS.in_idx = (leakyLMS.in_idx + leakyLMS.dline_size - 1) % leakyLMS.dline_size;
	}
}

#endif /* WITHLEAKYLMSANR */

#if WITHLMSAUTONOTCH

enum {
	AUTONOTCH_NUMTAPS = 64,
	AUTONOTCH_BUFFER_SIZE = FIRBUFSIZE * 4,
	AUTONOTCH_STATE_ARRAY_SIZE = AUTONOTCH_NUMTAPS + FIRBUFSIZE - 1,
};


#if (__ARM_FP & 0x08) || __riscv_d

/* заглушки для проверки компиляции в режиме обработки float_64 по умолчанию.
 *
 */

/**
 * @brief Instance structure for the floating-point normalized LMS filter.
 */
typedef struct
{
        uint16_t numTaps;     /**< number of coefficients in the filter. */
        float64_t *pState;    /**< points to the state variable array. The array is of length numTaps+blockSize-1. */
        float64_t *pCoeffs;   /**< points to the coefficient array. The array is of length numTaps. */
        float64_t mu;         /**< step size that control filter coefficient updates. */
        float64_t energy;     /**< saves previous frame energy. */
        float64_t x0;         /**< saves previous input sample. */
} arm_lms_norm_instance_f64;


/**
 * @brief Instance structure for the floating-point LMS filter.
 */
typedef struct
{
        uint16_t numTaps;    /**< number of coefficients in the filter. */
        float64_t *pState;   /**< points to the state variable array. The array is of length numTaps+blockSize-1. */
        float64_t *pCoeffs;  /**< points to the coefficient array. The array is of length numTaps. */
        float64_t mu;        /**< step size that controls filter coefficient updates. */
} arm_lms_instance_f64;

void arm_lms_norm_init_f64(
        arm_lms_norm_instance_f64 * S,
        uint16_t numTaps,
		float64_t * pCoeffs,
		float64_t * pState,
		float64_t mu,
        uint32_t blockSize)
{
	  /* Assign filter taps */
	  S->numTaps = numTaps;

	  /* Assign coefficient pointer */
	  S->pCoeffs = pCoeffs;

	  /* Clear state buffer and size is always blockSize + numTaps - 1 */
	  memset(pState, 0, (numTaps + (blockSize - 1U)) * sizeof(float64_t));

	  /* Assign state pointer */
	  S->pState = pState;

	  /* Assign Step size value */
	  S->mu = mu;

	  /* Initialise Energy to zero */
	  S->energy = 0;

	  /* Initialise x0 to zero */
	  S->x0 = 0;

}

void arm_lms_norm_f64(
	arm_lms_norm_instance_f64 * S,
	const float64_t * pSrc,
	float64_t * pRef,
	float64_t * pOut,
	float64_t * pErr,
	uint32_t blockSize)
 {
	float64_t *pState = S->pState; /* State pointer */
	float64_t *pCoeffs = S->pCoeffs; /* Coefficient pointer */
	float64_t *pStateCurnt; /* Points to the current sample of the state */
	float64_t *px, *pb; /* Temporary pointers for state and coefficient buffers */
	float64_t mu = S->mu; /* Adaptive factor */
	float64_t acc, e; /* Accumulator, error */
	float64_t w; /* Weight factor */
	uint32_t numTaps = S->numTaps; /* Number of filter coefficients in the filter */
	uint32_t tapCnt, blkCnt; /* Loop counters */
	float64_t energy; /* Energy of the input */
	float64_t x0, in; /* Temporary variable to hold input sample and state */

	/* Initializations of error,  difference, Coefficient update */
	e = 0.0f;
	w = 0.0f;

	energy = S->energy;
	x0 = S->x0;

	/* S->pState points to buffer which contains previous frame (numTaps - 1) samples */
	/* pStateCurnt points to the location where the new input data should be written */
	pStateCurnt = &(S->pState[(numTaps - 1U)]);

	/* initialise loop count */
	blkCnt = blockSize;

	while (blkCnt > 0U) {
		/* Copy the new input sample into the state buffer */
		*pStateCurnt++ = *pSrc;

		/* Initialize pState pointer */
		px = pState;

		/* Initialize coefficient pointer */
		pb = pCoeffs;

		/* Read the sample from input buffer */
		in = *pSrc++;

		/* Update the energy calculation */
		energy -= x0 * x0;
		energy += in * in;

		/* Set the accumulator to zero */
		acc = 0.0f;

#if defined (ARM_MATH_LOOPUNROLL)

		/* Loop unrolling: Compute 4 taps at a time. */
		tapCnt = numTaps >> 2U;

		while (tapCnt > 0U) {
			/* Perform the multiply-accumulate */
			acc += (*px++) * (*pb++);

			acc += (*px++) * (*pb++);

			acc += (*px++) * (*pb++);

			acc += (*px++) * (*pb++);

			/* Decrement loop counter */
			tapCnt--;
		}

		/* Loop unrolling: Compute remaining taps */
		tapCnt = numTaps % 0x4U;

#else

/* Initialize tapCnt with number of samples */
tapCnt = numTaps;

#endif /* #if defined (ARM_MATH_LOOPUNROLL) */

		while (tapCnt > 0U) {
			/* Perform the multiply-accumulate */
			acc += (*px++) * (*pb++);

			/* Decrement the loop counter */
			tapCnt--;
		}

		/* Store the result from accumulator into the destination buffer. */
		*pOut++ = acc;

		/* Compute and store error */
		e = (float64_t) *pRef++ - acc;
		*pErr++ = e;

		/* Calculation of Weighting factor for updating filter coefficients */
		/* epsilon value 0.000000119209289f */
		w = (e * mu) / (energy + 0.000000119209289);

		/* Initialize pState pointer */
		px = pState;

		/* Initialize coefficient pointer */
		pb = pCoeffs;

#if defined (ARM_MATH_LOOPUNROLL)

		/* Loop unrolling: Compute 4 taps at a time. */
		tapCnt = numTaps >> 2U;

		/* Update filter coefficients */
		while (tapCnt > 0U) {
			/* Perform the multiply-accumulate */
			*pb += w * (*px++);
			pb++;

			*pb += w * (*px++);
			pb++;

			*pb += w * (*px++);
			pb++;

			*pb += w * (*px++);
			pb++;

			/* Decrement loop counter */
			tapCnt--;
		}

		/* Loop unrolling: Compute remaining taps */
		tapCnt = numTaps % 0x4U;

#else

/* Initialize tapCnt with number of samples */
tapCnt = numTaps;

#endif /* #if defined (ARM_MATH_LOOPUNROLL) */

		while (tapCnt > 0U) {
			/* Perform the multiply-accumulate */
			*pb += w * (*px++);
			pb++;

			/* Decrement loop counter */
			tapCnt--;
		}

		x0 = *pState;

		/* Advance state pointer by 1 for the next sample */
		pState = pState + 1;

		/* Decrement loop counter */
		blkCnt--;
	}

	/* Save energy and x0 values for the next frame */
	S->energy = energy;
	S->x0 = x0;

	/* Processing is complete.
	 Now copy the last numTaps - 1 samples to the start of the state buffer.
	 This prepares the state buffer for the next function call. */

	/* Points to the start of the pState buffer */
	pStateCurnt = S->pState;

	/* copy data */
#if defined (ARM_MATH_LOOPUNROLL)

	/* Loop unrolling: Compute 4 taps at a time. */
	tapCnt = (numTaps - 1U) >> 2U;

	while (tapCnt > 0U) {
		*pStateCurnt++ = *pState++;
		*pStateCurnt++ = *pState++;
		*pStateCurnt++ = *pState++;
		*pStateCurnt++ = *pState++;

		/* Decrement loop counter */
		tapCnt--;
	}

	/* Loop unrolling: Compute remaining taps */
	tapCnt = (numTaps - 1U) % 0x4U;

#else

/* Initialize tapCnt with number of samples */
tapCnt = (numTaps - 1U);

#endif /* #if defined (ARM_MATH_LOOPUNROLL) */

	while (tapCnt > 0U) {
		*pStateCurnt++ = *pState++;

		/* Decrement loop counter */
		tapCnt--;
	}

}

#endif

typedef struct
{
	ARM_MORPH(arm_lms_norm_instance)	lms2Norm_instance;
	ARM_MORPH(arm_lms_instance)	    lms2_instance;
    FLOAT_t	                lms2StateF32 [AUTONOTCH_STATE_ARRAY_SIZE];
    FLOAT_t	                norm [AUTONOTCH_NUMTAPS];
    FLOAT_t	                ref [AUTONOTCH_BUFFER_SIZE];
    unsigned 					refold;
    unsigned 					refnew;
    FLOAT_t phonefence;
} LMSData_t;

static void hamradio_autonotch_init(LMSData_t * const lmsd)
{
	lmsd->phonefence = 1;
	const FLOAT_t mu = LOG10F(((5 + 1.0f) / 1500.0f) + 1.0f);
	//const float32_t mu = 0.0001f;		// UA3REO value
	ARM_MORPH(arm_lms_norm_init)(& lmsd->lms2Norm_instance, AUTONOTCH_NUMTAPS, lmsd->norm, lmsd->lms2StateF32, mu, FIRBUFSIZE);
	ARM_MORPH(arm_fill)(0, lmsd->ref, AUTONOTCH_BUFFER_SIZE);
	ARM_MORPH(arm_fill)(0, lmsd->norm, AUTONOTCH_NUMTAPS);
	lmsd->refold = 0;
	lmsd->refnew = FIRBUFSIZE;
}

//static volatile int nrestarts;

// pInput - входной буфер FIRBUFSIZE сэмплов
// pOutput - обработаный буфер FIRBUFSIZE сэмплов
static void hamradio_autonotch_process(LMSData_t * const lmsd, FLOAT_t * pInput, FLOAT_t * pOutput)
{
    static FLOAT_t errsig2 [FIRBUFSIZE];	/* unused output */
//	float32_t diag;
//	float32_t diag2;
//
//	arm_mean_f32(lmsd->ref, AUTONOTCH_BUFFER_SIZE, & diag);
//	arm_mean_f32(lmsd->norm, AUTONOTCH_NUMTAPS, & diag2);
//	if (__isnanf(diag) || __isinff(diag) || __isnanf(diag2) || __isinff(diag2))
//	{
//		ARM_MORPH(arm_fill)(0, lmsd->ref, AUTONOTCH_BUFFER_SIZE);
//		ARM_MORPH(arm_fill)(0, lmsd->norm, AUTONOTCH_NUMTAPS);
//		lmsd->refold = 0;
//		lmsd->refnew = FIRBUFSIZE;
//		++ nrestarts;
//	}
    ARM_MORPH(arm_copy)(pInput, & lmsd->ref [lmsd->refnew], FIRBUFSIZE);
    ARM_MORPH(arm_lms_norm)(& lmsd->lms2Norm_instance, pInput, & lmsd->ref [lmsd->refold], errsig2, pOutput, FIRBUFSIZE);
	lmsd->refold += FIRBUFSIZE;
	lmsd->refnew = lmsd->refold + FIRBUFSIZE;
	lmsd->refold %= AUTONOTCH_BUFFER_SIZE;
	lmsd->refnew %= AUTONOTCH_BUFFER_SIZE;

	FLOAT_t diagmin;
	FLOAT_t diagmax;
	uint32_t index;
	ARM_MORPH(arm_min)(pOutput, FIRBUFSIZE, & diagmin, & index);
	ARM_MORPH(arm_max_no_idx)(pOutput, FIRBUFSIZE, & diagmax);
	if (diagmin < - lmsd->phonefence || diagmax > lmsd->phonefence)
	{
		ARM_MORPH(arm_fill)(0, lmsd->ref, AUTONOTCH_BUFFER_SIZE);
		ARM_MORPH(arm_fill)(0, lmsd->norm, AUTONOTCH_NUMTAPS);
		ARM_MORPH(arm_fill)(0, pOutput, FIRBUFSIZE);
		lmsd->refold = 0;
		lmsd->refnew = FIRBUFSIZE;
		//++ nrestarts;
	}
}

#endif /* WITHLMSAUTONOTCH */

#if 1//! WITHSKIPUSERMODE

#if WITHNOSPEEX

	#define NOISE_REDUCTION_BLOCK_SIZE FIRBUFSIZE
	#define NOISE_REDUCTION_TAPS 64
	#define NOISE_REDUCTION_REFERENCE_SIZE (NOISE_REDUCTION_BLOCK_SIZE * 2)
	#define NOISE_REDUCTION_STEP 0.01f

#endif /* WITHNOSPEEX */

typedef struct rxaproc_tag
{
	// FIR audio filter
	FLOAT_t firEQcoeff [Ntap_rx_AUDIO];
	ARM_MORPH(arm_fir_instance) fir_instance;
	FLOAT_t fir_state [FIRBUFSIZE + Ntap_rx_AUDIO - 1];
	FLOAT_t wire1 [FIRBUFSIZE];

#if WITHNOSPEEX
	// NLMS NR
	ARM_MORPH(arm_lms_norm_instance) lms2_Norm_instance;
	FLOAT_t lms2_stateF32 [NOISE_REDUCTION_TAPS + NOISE_REDUCTION_BLOCK_SIZE - 1];
	FLOAT_t lms2_normCoeff_f32 [NOISE_REDUCTION_TAPS];
	FLOAT_t ref [NOISE_REDUCTION_REFERENCE_SIZE];
	FLOAT_t lms2_errsig2 [NOISE_REDUCTION_BLOCK_SIZE];
	uint_fast16_t refold;
	uint_fast16_t refnew;

#else /* WITHNOSPEEX */

//	#include "src/speex/arch.h"
//	#include "src/speex/speex_preprocess.h"

	SpeexPreprocessState * st_handle;

#endif /* WITHNOSPEEX */

#if WITHLMSAUTONOTCH
	// LMS auto notch
	LMSData_t lmsanotch;
#endif /* WITHLMSAUTONOTCH */
} rxaproc_t;

/* Не требует работы с DMA, но размер приличный... */
static rxaproc_t rxaprocs [NTRX];

#endif /* ! WITHSKIPUSERMODE */

static void speex_update_rx(void)
{
	uint_fast8_t pathi;

	for (pathi = 0; pathi < NTRX; ++ pathi)
	{
		const uint_fast8_t amode = getamode(pathi);
#if ! WITHNOSPEEX
		spx_int32_t denoise = gnoisereducts [amode];
		spx_int32_t supress = - (int) gnoisereductvl;
#endif /* ! WITHNOSPEEX */
		rxaproc_t * const nrp = & rxaprocs [pathi];

#if WITHNOSPEEX
#else /* WITHNOSPEEX */
		SpeexPreprocessState * const st = nrp->st_handle;
		ASSERT(st != NULL);

		//PRINTF("speex_update_rx: amode=%d, pathi=%d, denoise=%d, supress=%d\n", (int) amode, (int) pathi, (int) denoise, (int) supress);
		speex_preprocess_ctl(st, SPEEX_PREPROCESS_SET_DENOISE, & denoise);
		speex_preprocess_ctl(st, SPEEX_PREPROCESS_SET_NOISE_SUPPRESS, & supress);

#endif /* WITHNOSPEEX */
	}
}

void filters_update_rx(uint_fast8_t pathi)
{
	//const uint_fast8_t amode = getamode(pathi);
	rxaproc_t * const nrp = & rxaprocs [pathi];

	// Получение параметров эквалайзера
	FLOAT_t * const dCoefs = nrp->firEQcoeff;
	dsp_recalceq_coeffs_rx_AUDIO(pathi, dCoefs, Ntap_rx_AUDIO);	// calculate full array of coefficients
}

static void InitNoiseReduction(void)
{
	uint_fast8_t pathi;
	for (pathi = 0; pathi < NTRX; ++ pathi)
	{
		rxaproc_t * const nrp = & rxaprocs [pathi];

		ARM_MORPH(arm_fir_init)(& nrp->fir_instance, Ntap_rx_AUDIO, nrp->firEQcoeff, nrp->fir_state, FIRBUFSIZE);

#if WITHNOSPEEX

		ARM_MORPH(arm_lms_norm_init)(& nrp->lms2_Norm_instance, NOISE_REDUCTION_TAPS, nrp->lms2_normCoeff_f32, nrp->lms2_stateF32, NOISE_REDUCTION_STEP, NOISE_REDUCTION_BLOCK_SIZE);
		ARM_MORPH(arm_fill)(0, nrp->ref, NOISE_REDUCTION_REFERENCE_SIZE);
		ARM_MORPH(arm_fill)(0, nrp->lms2_normCoeff_f32, NOISE_REDUCTION_TAPS);

		nrp->refold = 0;
		nrp->refnew = 0;
#else /* WITHNOSPEEX */

		nrp->st_handle = speex_preprocess_state_init(FIRBUFSIZE, ARMI2SRATE);
		//PRINTF("InitNoiseReduction: pathi=%d\n", (int) pathi);

#endif /* WITHNOSPEEX */

#if WITHLMSAUTONOTCH
		hamradio_autonotch_init(& nrp->lmsanotch);
#endif /* WITHLMSAUTONOTCH */
	}

#ifdef WITHLEAKYLMSANR
    AudioDriver_LeakyLmsNr_Init(); // RX
#endif /* WITHLEAKYLMSANR */

}

#if WITHNOSPEEX

static void processNoiseReduction(rxaproc_t * nrp, const FLOAT_t * bufferIn, FLOAT_t* bufferOut)
{
	ARM_MORPH(arm_copy)(bufferIn, & nrp->ref [nrp->refnew], NOISE_REDUCTION_BLOCK_SIZE);
	ARM_MORPH(arm_lms_norm)(& nrp->lms2_Norm_instance, bufferIn, & nrp->ref [nrp->refold], bufferOut, nrp->lms2_errsig2, NOISE_REDUCTION_BLOCK_SIZE);

	nrp->refold += NOISE_REDUCTION_BLOCK_SIZE;
	if (nrp->refold >= NOISE_REDUCTION_REFERENCE_SIZE)
		nrp->refold = 0;
	nrp->refnew = nrp->refold + NOISE_REDUCTION_BLOCK_SIZE;
	if (nrp->refnew >= NOISE_REDUCTION_REFERENCE_SIZE)
		nrp->refnew = 0;
}

#endif /* WITHNOSPEEX */

// Обработки звука в приёмном тракте
static FLOAT_t * afpcw(uint_fast8_t pathi, rxaproc_t * const nrp, FLOAT_t * p)
{
	const uint_fast8_t amode = getamode(pathi);
	const uint_fast8_t denoise = gnoisereducts [amode];
	const uint_fast8_t anotch = gnotch && notchmodes [param_val(& xgnotchtype)].code == BOARD_NOTCH_AUTO;
	//////////////////////////////////////////////
	// Filtering
	// Use CMSIS DSP interface
#if WITHUSBHEADSET
	return p;

#elif WITHNOSPEEX
	if (denoise)
	{
		// Filtering and denoise.
		ARM_MORPH(arm_fir)(& nrp->fir_instance, p, nrp->wire1, FIRBUFSIZE);		/* фильтр выхода детектора */
		processNoiseReduction(nrp, nrp->wire1, p);	// result copy back
		return p;
	}
	else
	{
		// Filtering only.
		ARM_MORPH(arm_fir)(& nrp->fir_instance, p, nrp->wire1, FIRBUFSIZE);		/* фильтр выхода детектора */
		return nrp->wire1;
	}
#else /* WITHNOSPEEX */

	// Filtering and denoise.
	BEGIN_STAMP();
	ARM_MORPH(arm_fir)(& nrp->fir_instance, p, nrp->wire1, FIRBUFSIZE);		/* фильтр выхода детектора */
	//ARM_MORPH(arm_copy)(p, nrp->wire1, FIRBUFSIZE);
	END_STAMP();
	if (anotch)
	{
		hamradio_autonotch_process(& nrp->lmsanotch, nrp->wire1, nrp->wire1);
	}
	else
	{
		hamradio_autonotch_process(& nrp->lmsanotch, nrp->wire1, p);	// результат не используем
	}

	if (denoise)
	{
#if WITHLEAKYLMSANR
		AudioDriver_LeakyLmsNr(nrp->wire1, nrp->wire1, FIRBUFSIZE, 0);
#else /* WITHLEAKYLMSANR */
		//ARM_MORPH(arm_fill)(0, nrp->wire1, FIRBUFSIZE);
		// FIXME: speex внутри использует целочисленные вычисления
		static const FLOAT_t ki = 32768;
		static const FLOAT_t ko = 1. / 32768;
		ARM_MORPH(arm_scale)(nrp->wire1, ki, nrp->wire1, FIRBUFSIZE);
		speex_preprocess_run(nrp->st_handle, nrp->wire1);
		ARM_MORPH(arm_scale)(nrp->wire1, ko, nrp->wire1, FIRBUFSIZE);
		//ARM_MORPH(arm_fill)(0, nrp->wire1, FIRBUFSIZE);
#endif /* WITHLEAKYLMSANR */
	}

	return nrp->wire1;

#endif /* WITHNOSPEEX */

}

// обработка и сохранение в savesampleout16stereo_user()
static void speexel_processing(speexel_t * p)
{
	unsigned score;
	// Сохранить поток ДО обработки
	for (score = 0; score < FIRBUFSIZE; )
	{
		const unsigned len = 256;
		const unsigned rest = (FIRBUFSIZE - score);
		const unsigned chunk = rest >= len ? len : rest;
#if WITHUSEDUALWATCH
		deliveryfloat_buffer(& speexinfloat, p + FIRBUFSIZE + score, p + score, chunk);	// to AUDIO codec
#else /* WITHUSEDUALWATCH */
		deliveryfloat_buffer(& speexinfloat, p + score, p + score, chunk);	// to AUDIO codec
#endif /* WITHUSEDUALWATCH */
		score += chunk;
	}
	uint_fast8_t pathi;
	FLOAT_t * outsp [NTRX];
	for (pathi = 0; pathi < NTRX; ++ pathi)
	{
		rxaproc_t * const nrp = & rxaprocs [pathi];
		//const uint_fast8_t amode = getamode(pathi);
		// nrp->outsp указывает на результат обработки
		//outsp [pathi] = mdt [amode].afproc(pathi, nrp, p + pathi * FIRBUFSIZE);
		outsp [pathi] = afpcw(pathi, nrp, p + pathi * FIRBUFSIZE);
	}
	//////////////////////////////////////////////
	// Сохранить поток ПОСЛЕ обработки
	// Save results
	for (score = 0; score < FIRBUFSIZE; )
	{
		const unsigned len = 256;
		const unsigned rest = (FIRBUFSIZE - score);
		const unsigned chunk = rest >= len ? len : rest;
#if WITHUSEDUALWATCH
		deliveryfloat_buffer(& speexoutfloat, outsp [0] + score, outsp [1] + score, chunk);	// to AUDIO codec
#else /* WITHUSEDUALWATCH */
		deliveryfloat_buffer(& speexoutfloat, outsp [0] + score, outsp [0] + score, chunk);	// to AUDIO codec
#endif /* WITHUSEDUALWATCH */
		score += chunk;
	}
}

// user-mode processing - NR, эквалайзер приёмника
static void user_audioproc(void * ctx)
{
	(void) ctx;
#if ! WITHSKIPUSERMODE
	speexel_t * p;
	while (takespeexready(& p, 0))
	{
		speexel_processing(p);	// обработка и сохранение в savesampleout16stereo_user()
		// Освобождаем буфер
		releasespeexbuffer(p);
	}
#endif /* ! WITHSKIPUSERMODE */
}

// thread: user-mode processing - NR, эквалайзер приёмника
static int audioproc_thread(void * ctx)
{
	(void) ctx;
	for (;;)
	{
	#if ! WITHSKIPUSERMODE
		speexel_t * p;
		if (takespeexready(& p, LOCAL_WAITINFINITY))
		{
			speexel_processing(p);	// обработка и сохранение в savesampleout16stereo_user()
			// Освобождаем буфер
			releasespeexbuffer(p);
		}
	#else
		local_delay_ms(LOCAL_WAITINFINITY);
	#endif /* ! WITHSKIPUSERMODE */
	}
	return 0;
}

#else /* WITHINTEGRATEDDSP */
//
//FLOAT_t local_pow(FLOAT_t x, FLOAT_t y)
//{
//	return 0;
//}
//
//
//FLOAT_t local_exp(FLOAT_t x)
//{
//	return 0;
//}
//
//FLOAT_t local_log(FLOAT_t x)
//{
//	return 0;
//}

#endif /* WITHINTEGRATEDDSP */

static ticker_t displatchticker;

static void codec1_directupdate(void)
{
//	{
//		static int pass;
//		if (pass)
//			return;
//		pass = 1;
//	}
#if defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_NAU8822L)
// nau8822 experements

	// ALC
//			unsigned ALCEN = 0;	// only left channel ALC enabled
//			unsigned ALCMXGAIN = 7;	// Set maximum gain limit for PGA volume setting changes under ALC control
//			unsigned ALCMNGAIN = 0;	// Set minimum gain value limit for PGA volume setting changes under ALC control
	const unsigned alcctl1 =
			((param_val(& xgALCEN) ? 0x02 : 0x00) << 7) |	// only left channel ALC enabled
			(param_val(& xgALCMXGAIN) << 3) |
			(param_val(& xgALCMNGAIN) << 0) |
			0;
	nau8822_setreg(NAU8822_ALC_CONTROL_1, alcctl1);

	// Noise gate
//			unsigned ALCNEN = 0;	// ALC noise gate function control bit
//			unsigned ALCNTH = 0;	// ALC noise gate threshold level
	const unsigned ngctl1 =
			(1 << 4) |	// reserved
			(param_val(& xgALCNEN) << 3) |
			(param_val(& xgALCNTH) << 0) |
			0;
	nau8822_setreg(NAU8822_NOISE_GATE, ngctl1);
#endif /* defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_NAU8822L) */
}

#if WITHDEBUG
// Печать частоты в формате dddddd.ddd
static void printfreq(int_fast32_t freq)
{
	ldiv_t v = ldiv(freq, 1000);
	PRINTF("%s%ld.%03ld", (v.quot >= 0 && freq < 0) ? "-" : "", v.quot, freq < 0 ? - v.rem : v.rem);
}
#endif /* WITHDEBUG */

/* Получить частоту lo1 из частоты настройки */
static int_fast32_t synth_if1 [2];

uint_fast32_t synth_freq2lo1(
	uint_fast32_t freq,	/* частота на индикаторе устройства */
	uint_fast8_t pathi		/* номер тракта (main/sub) */
	)
{
	return (int_fast32_t) freq - synth_if1 [pathi];
}

/* Если изменяемый параметр отличается от старого значения - возврат 1 */
static uint_fast8_t
flagne_u8(uint8_t * oldval, uint_fast8_t v)
{
	if (* oldval != v)
	{
		* oldval = v;
		return 1;
	}
	return 0;
}

/* Если изменяемый параметр отличается от старого значения - возврат 1 */
static uint_fast8_t
flagne_u16(uint16_t * oldval, uint_fast16_t v)
{
	if (* oldval != v)
	{
		* oldval = v;
		return 1;
	}
	return 0;
}

/* Если изменяемый параметр отличается от старого значения - возврат 1 */
static uint_fast8_t
flagne_u32(uint32_t * oldval, uint_fast32_t v)
{
	if (* oldval != v)
	{
		* oldval = v;
		return 1;
	}
	return 0;
}


#if WITHCAT

/* формирование запроса на информирование управляющего компьютера при изменении параметра. */
static uint_fast8_t
flagne_u8_cat(dualctl8_t * oldval, uint_fast8_t v, uint_fast8_t catindex)
{
	if (flagne_u8(& oldval->potvalue, v) != 0)
	{
		oldval->value = v;
		if (aistate != 0)
		{
			catmux_answer_request(catindex);
		}
		return 1;
	}
	return 0;
}

/* формирование запроса на информирование управляющего компьютера при изменении параметра. */
static uint_fast8_t
flagne_u16_cat(dualctl16_t * oldval, uint_fast16_t v, uint_fast8_t catindex)
{
	if (flagne_u16(& oldval->potvalue, v) != 0)
	{
		oldval->value = v;
		if (aistate != 0)
		{
			catmux_answer_request(catindex);
		}
		return 1;
	}
	return 0;
}

/* формирование запроса на информирование управляющего компьютера при изменении параметра. */
static uint_fast8_t
flagne_u32_cat(dualctl32_t * oldval, uint_fast32_t v, uint_fast8_t catindex)
{
	if (flagne_u32(& oldval->potvalue, v) != 0)
	{
		oldval->value = v;
		if (aistate != 0)
		{
			catmux_answer_request(catindex);
		}
		return 1;
	}
	return 0;
}

#define FLAGNE_U8_CAT(a,b,c) flagne_u8_cat((a), (b), (c))
#define FLAGNE_U16_CAT(a,b,c) flagne_u16_cat((a), (b), (c))
#define FLAGNE_U32_CAT(a,b,c) flagne_u32_cat((a), (b), (c))

#define CATINDEX(v)	(v)

#else /* WITHCAT */

#define FLAGNE_U8_CAT(a,b,c) flagne_u8(& (a)->value, (b))
#define FLAGNE_U16_CAT(a,b,c) flagne_u16(& (a)->value, (b))
#define FLAGNE_U32_CAT(a,b,c) flagne_u32(& (a)->value, (b))

#define CATINDEX(v)	(0)

#endif /* WITHCAT */

#if WITHLFM

	#define LFMFREQBIAS 20000

#if defined WITHLFMTOFFSET
	static uint_fast16_t lfmtoffset = WITHLFMTOFFSET;
#else
	static uint_fast16_t lfmtoffset = 0;
#endif /* WITHLFMTOFFSET */
	static uint_fast16_t lfmtinterval = 5 * 60;
	static uint_fast8_t lfmmode = 1;
	static uint_fast16_t lfmstart100k = 80;
	static uint_fast16_t lfmstop100k = 350;
	static uint_fast16_t lfmspeed1k = 100;
	static uint_fast16_t lfmfreqbias = LFMFREQBIAS;

	static int_fast32_t getlfmbias(void)
	{
		return - LFMFREQBIAS;
	}

	static const struct paramdefdef xlfmmode =
	{
		QLABEL("LFM MODE"), 0, RJ_ON, 	ISTEP1,
		ITEM_VALUE,
		0, 1,			/* LFM mode enable */
		OFFSETOF(struct nvmap, lfmmode),
		getselector0, nvramoffs0, valueoffs0,
		NULL,
		& lfmmode,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	};
	static const struct paramdefdef xlfmstart100k =
	{
		QLABEL("LFM STRT"), 5, 1, 0, 	ISTEP1,
		ITEM_VALUE,
		(TUNE_BOTTOM / 100000) + 1, (TUNE_TOP / 100000) - 1,			/* 1.0 MHz.. 55.0 MHz in 100 kHz steps */
		OFFSETOF(struct nvmap, lfmstart100k),
		getselector0, nvramoffs0, valueoffs0,
		& lfmstart100k,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	   };
	static const struct paramdefdef xlfmstop100k =
	{
		QLABEL("LFM STOP"), 5, 1, 0, 	ISTEP1,
		ITEM_VALUE,
		(TUNE_BOTTOM / 100000) + 1, (TUNE_TOP / 100000) - 1,			/* 1.0 MHz.. 55.0 MHz in 100 kHz steps */
		OFFSETOF(struct nvmap, lfmstop100k),
		getselector0, nvramoffs0, valueoffs0,
		& lfmstop100k,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	   };
	static const struct paramdefdef xlfmspeed1k =
	{
		QLABEL("LFM SPD"), 5, 0, 0, 	ISTEP1,
		ITEM_VALUE,
		50, 550,			/* 50 kHz/sec..550 kHz/sec, 1 kHz/sec steps */
		OFFSETOF(struct nvmap, lfmspeed1k),
		getselector0, nvramoffs0, valueoffs0,
		& lfmspeed1k,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	   };
	// Секунды от начала часа до запуска
	static const struct paramdefdef xlfmtoffset =
	{
		QLABEL("LFM OFST"), 5, 0, 0, 	ISTEP1,
		ITEM_VALUE,
		0, 60 * 60 - 1,			/* 0..59:59 */
		OFFSETOF(struct nvmap, lfmtoffset),
		getselector0, nvramoffs0, valueoffs0,
		& lfmtoffset,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	   };
	// Интервал в секундах между запусками в пределах часа
	static const struct paramdefdef xlfmtinterval =
	{
		QLABEL("LFM PERI"), 5, 0, 0, 	ISTEP1,
		ITEM_VALUE,
		1, 60 * 60 - 1,			/* 00:01..59:59 */
		OFFSETOF(struct nvmap, lfmtinterval),
		getselector0, nvramoffs0, valueoffs0,
		& lfmtinterval,
		NULL,
		getzerobase,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
	   };
	static const struct paramdefdef xlfmfreqbias =
	{
        QLABEL("LFM SHFT"),  0, RJ_SIGNED,     ISTEP1,
        ITEM_VALUE,
        0, 2 * LFMFREQBIAS,            /*  */
        OFFSETOF(struct nvmap, lfmfreqbias),
        getselector0, nvramoffs0, valueoffs0,
        & lfmfreqbias,
        NULL,
        getlfmbias,
		NULL, /* getvaltext получить текст значения параметра - see RJ_CB */
   };

// Используются параметры
// lfmtoffset - Секунды от начала часа до запуска
// lfmtinterval - Интервал в секундах между запусками в пределах часа
// возврат не-0 в случае подходящего времени для запуска.
uint_fast8_t
islfmstart(unsigned now)
{
	unsigned s;
	for (s = lfmtoffset; s < 60 * 60; s += lfmtinterval)
	{
		if (s == now)
			return 1;
	}
	return 0;
}

uint_fast16_t hamradio_get_lfmtinterval(void)
{
	return lfmtinterval;
}

void hamradio_set_lfmtinterval(uint_fast16_t v)
{
	if (param_setvalue(& xlfmtinterval, v))
		updateboard();
}

uint_fast8_t hamradio_get_lfmmode(void)
{
	return param_val(& xlfmmode);
}

void hamradio_set_lfmmode(uint_fast8_t v)
{
	if (param_setvalue(& xlfmmode, !! v))
		updateboard();
}

uint_fast16_t hamradio_get_lfmstop100k(void)
{
	return param_val(& xlfmstop100k);
}

void hamradio_set_lfmstop100k(uint_fast16_t v)
{
	if (param_setvalue(& xlfmstop100k, v))
		updateboard();
}

uint_fast16_t hamradio_get_lfmtoffset(void)
{
	return param_val(& xlfmtoffset);
}

void hamradio_set_lfmtoffset(uint_fast16_t v)
{
	if (param_setvalue(& xlfmtoffset, v))
		updateboard();
}

void hamradio_lfm_disable(void)
{
	lfm_disable();
	updateboard();
}

int board_islfmmode(void)
{
	return lfmmode;
}

#else /* WITHLFM */

int board_islfmmode(void)
{
	return 0;
}

#endif /* WITHLFM */

/* Если изменяемый параметр отличается от старого значения - возврат 1 */
/* модификация параметра с учетом границ изменения значения */
static uint_fast8_t
encoder_flagne(const struct paramdefdef * pd, int_least16_t delta, uint_fast8_t catindex, void (* updcb)(void))
{
	if (delta != 0 && updcb != NULL)
		(* updcb)();

	if (param_rotate(pd, delta))
	{
#if WITHCAT
		if (aistate != 0)
		{
			catmux_answer_request(catindex);
		}
#endif /* WITHCAT */
		return 1;
	}
	return 0;
}

#if ! WITHISBOOTLOADER


#if WITHIF4DSP

// установить громкость в левом и правом каналах в зависимости от регуляторов
static void setafgains(void)
{
	int_fast32_t bmin, bmax;
	param_getminmax(& xafbalance1, & bmin, & bmax);
	const int_fast16_t balance = param_val(& xafbalance1);	// максимально отрицательное число - выключен правый
	const int_fast16_t gain = param_val(& xafgain1);

#if KEYB_VELOCI24_V0_UA1ATD
	int_fast32_t gainL = gain * (bmax - slmax16(0, balance)) / bmax;
	int_fast32_t gainR = gain * (bmax + slmin16(0, balance)) / bmax;

#else
	int_fast32_t gainL = param_val(& xafgain1);
#if WITHENCODER_2F
	int_fast32_t gainR = param_val(& xafgain2);
#else /* WITHENCODER_2F */
	int_fast32_t gainR = gainL;
#endif /* WITHENCODER_2F */
#endif
	//PRINTF("setafgains: gain=%d, bal=%+d, gainL=%d, gainR=%d\n", (int) gain, (int) balance, (int) gainL, (int) gainR);

#if WITHUSEDUALWATCH
	switch (mainsubrxmodes [param_val(& xdwatchmode)].code)
	{
	default:
	case BOARD_RXMAINSUB_TWO:
	case BOARD_RXMAINSUB_A_A:
	case BOARD_RXMAINSUB_B_B:
		gainR = gainL;
		break;
	case BOARD_RXMAINSUB_A_B:
	case BOARD_RXMAINSUB_B_A:
		break;
	}
#endif
	board_set_afgain(
			sleepstate == 0 ? gainL : BOARD_AFGAIN_MIN,	// Параметр для регулировки уровня на выходе аудио-ЦАП
			sleepstate == 0 ? gainR : BOARD_AFGAIN_MIN
					);
}
#endif
/*
 параметры:
 tx - не-0: переключение аппаратуры в режим передачи
 Возвращает не-0, если выяснилось, что требуется "полное" обновления
 */
static uint_fast8_t
updateboard_noui(
	uint_fast8_t full
	)
{
	/* параметры, вычисляемые по updateboard(full=1) */
	static const struct modetempl * Xpamodetempl;	/* Режим, ранее установленный */

	/* Параметры, которые могут измениться при перестройке частоты и вызвать необходимость full=1 */
	static uint8_t lo0side = LOCODE_INVALID;
	static uint32_t lo0hint = UINT32_MAX;
	static uint8_t lo1side [2] = { LOCODE_INVALID, LOCODE_INVALID };
	const uint8_t lo2side = LO2_SIDE;
	static uint8_t lo2hint [2] = { UINT8_MAX, UINT8_MAX };
	const uint8_t lo3side = LO3_SIDE;
	static uint8_t forcelsb [2];
#if WITHDCDCFREQCTL
	static uint32_t bldividerout = UINT32_MAX;
#endif /* WITHDCDCFREQCTL */
#if WITHMGLOOP
	static uint16_t bandf1khint = UINT16_MAX;
#endif /* WITHMGLOOP */
#if CTLSTYLE_IGOR
	static uint16_t bandf100khint = UINT16_MAX;
#else /* CTLSTYLE_IGOR */
	static uint8_t bandfhint = UINT8_MAX;
	static uint8_t bandf2hint = UINT8_MAX;
	static uint8_t bandf3hint = UINT8_MAX;	// управление через разъем ACC
#endif /* CTLSTYLE_IGOR */
	static uint8_t ant2hint = UINT8_MAX;
	static uint8_t txreqhint = UINT8_MAX;
	uint_fast8_t full2 = full;

	//PRINTF("gtx=%u,txreqhint=%u,txreq_gethint=%u\n", gtx, txreqhint, txreq_gethint(& txreqst0));
	full2 |= flagne_u8(& txreqhint, txreq_gethint(& txreqst0));
	full2 |= flagne_u8(& gtx, seq_get_txstate());

	uint_fast8_t pathi;
	ASSERT(gtx < 2);
	const uint_fast8_t pathn = gtx ? 1 : NTRX;
	/* +++ проверка необходимости полной перенастройки из-за сменившихся условий выбора частот. */
	for (pathi = 0; pathi < pathn; ++ pathi)
	{
		const uint_fast8_t bi = getbankindex_pathi(pathi);
		const int_fast32_t freq = gdialfreqs [bi] + hamradio_getritxitoffset(pathi);
		/* "Эти параметры для расчёта частот выясняем здесь, так как они (могут) зависить от частоты */
		full2 |= flagne_u8(& lo1side [pathi], getsidelo1(freq));	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
		full2 |= flagne_u8(& lo2hint [pathi], gethintlo2(freq));
		full2 |= flagne_u8(& forcelsb [pathi], getforcelsb(freq));
#if WITHDCDCFREQCTL
		full2 |= flagne_u32(& bldividerout, hardware_dcdc_calcdivider(freq));	// управление частотой dc-dc преобразователя
#endif /* WITHDCDCFREQCTL */
	}
	// параметры, не имеющие специфики для разных приемников
	{
		const uint_fast8_t bi = getbankindex_pathi(0); //getbankindex_tx(gtx);
#if WITHLFM
		const int_fast32_t freq = iflfmactive() ? getlfmfreq() : gdialfreqs [bi] + hamradio_getritxitoffset(pathi);
#else /* WITHLFM */
		const int_fast32_t freq = gdialfreqs [bi] + hamradio_getritxitoffset(pathi);
#endif /*  WITHLFM */

	#if WITHMGLOOP
		full2 |= flagne_u16(& bandf1khint, freq / 1000);
	#endif /* WITHMGLOOP */
	#if CTLSTYLE_IGOR
		full2 |= flagne_u16(& bandf100khint, freq / 100000);
	#else /* CTLSTYLE_IGOR */
		full2 |= flagne_u8(& bandfhint, bandf_calc(nyquistadj(freq)));
		full2 |= flagne_u8(& bandf2hint, bandf2_calc(nyquistadj2(freq)));
		full2 |= flagne_u8(& bandf3hint, bandf3_calc(nyquistadj3(freq)));
	#endif /* CTLSTYLE_IGOR */
		full2 |= flagne_u8(& lo0side, getsidelo0(freq));	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
		full2 |= flagne_u32(& lo0hint, gethintlo0(freq, lo0side));
		full2 |= flagne_u8(& ant2hint, geteffantenna(freq));
//		PRINTF("lo0hint %d lo0side %d\n", lo0hint, lo0side);
	}
	/* --- проверка необходимости полной перенастройки из-за сменившихся условий выбора частот. */

//	if (full2 != 0 && full == 0)
//	{
//		PRINTF("full2 added from %s/%d\n", file, line);
//	}
//	if (full != 0)
//	{
//		PRINTF("full passed from %s/%d\n", file, line);
//	}
#if WITHCAT
	if (aistate != 0)
	{
		if (full)
		{
			catmux_answer_request(CAT_IF_INDEX);
			catmux_answer_request(CAT_MD_INDEX);
			catmux_answer_request(CAT_FA_INDEX);	// добавлено для обновления индикатора частоты в ACRP-590 при переходе по диапазонам клавишами на устройстве. И помогло при нажатиях на цифры дисплея.
			catmux_answer_request(gtx ? CAT_TX_INDEX : CAT_RX_INDEX);	// ignore main/sub rx selection (0 - main. 1 - sub);
#if WITHIF4DSP
			catmux_answer_request(CAT_NR_INDEX);
#endif /* WITHIF4DSP */
#if WITHTX && WITHAUTOTUNER
			catmux_answer_request(CAT_AC_INDEX);
#endif /* WITHTX && WITHAUTOTUNER */
		}
		else
		{
			catmux_answer_request(CAT_FA_INDEX);
		}
	}
#endif /* WITHCAT */

	if (full)
	{
		const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
		/* преустановка всех параметров приемника или передатчика под новый режим */
		setgsubmode(getsubmode(bi));		/* установка gsubmode, gagc, gfi и так далее */
	}

	if (full2)
	{
		/* Полная перенастройка. Изменился режим (или одно из значений hint). */
		if (gtx == 0)
		{
			board_set_tx(0);	/* перед всеми перенастройками выключаем передатчик */
			board_update();		/* вывести забуферированные изменения в регистры */
			// todo: убрать после решения проблем с переходом между приёмом и передачей в FPGA
		}

		const uint_fast8_t rxbi = getbankindex_tx(0);
		const uint_fast8_t txbi = getbankindex_tx(1);
		const uint_fast8_t txsubmode = getsubmode(txbi);		/* код режима, который будет при передаче */
		const uint_fast8_t txmode = submodes [txsubmode].mode;

		for (pathi = 0; pathi < pathn; ++ pathi)
		{
			const uint_fast8_t asubmode = getasubmode(pathi);	// SUBMODE_CWZ/SUBMODE_CWZSMART for tune
			Xpamodetempl = getmodetempl(asubmode);
			const uint_fast8_t amode = submodes [asubmode].mode;
			const uint_fast8_t alsbmode = getsubmodelsb(asubmode, forcelsb [pathi]);	// Принимаемая модуляция на нижней боковой
			//
			// lo2side - определяется конфигурацией
			// lo3side - определяется конфигурацией
			//const static uint_fast8_t lo2side = LO2_SIDE;
			//const static uint_fast8_t lo3side = LO3_SIDE;
			//const uint_fast8_t lo4side = getsidelo4();	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
			//const uint_fast8_t lo5side = getsidelo5(amode, gtx);	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
			//const uint_fast8_t lo6side = getsidelo6(amode, gtx);	// LOCODE_UPPER, LOCODE_LOWER or LOCODE_TARGETED
			//
			const uint_fast8_t sides [7] = { lo0side, lo1side [pathi], lo2side, lo3side, getsidelo4(), getsidelo5(amode, gtx), getsidelo6(amode, gtx) };
			uint_fast8_t mixXlsbs [sizeof sides / sizeof sides [0]];
			uint_fast8_t i;
			for (i = 0; i < sizeof sides / sizeof sides [0]; ++ i)
			{
				mixXlsbs [i] = getlsbloX(alsbmode, i, sides, sizeof sides / sizeof sides [0]);
			}
			// расчёт частот в тракте
			//
			enum { dc = 0 };

	#if WITHIF4DSP
			// Так же, здесь можно решать, какой фильтр ПЧ требуется для данного фильтра dsp.
			// В случае DUC/DDC, используется "заглушка" - IF3_TYPE_BYPASS.
			const uint_fast8_t bwseti = mdt [amode].bwsetis [gtx];
			const uint_fast8_t wide = bwseti_getwide(bwseti);
	#else /* WITHIF4DSP */
			const uint_fast8_t wide = workfilter->widefilter;
	#endif /* WITHIF4DSP */
			//
			const int_fast16_t pbt = 0;
			const int_fast16_t ifshift = 0;	/* положительные значения - повышение тембра (фильтр сдвигается "выше"). */

			const int_fast32_t freqif6 = getif6(amode, gtx, wide); // Positive number: ssb:0, cw=700, drm=12k
			const int_fast32_t freqlo6 = UPPERTOSIGN(! mixXlsbs [6], getlo6(amode, gtx, wide, ifshift));
			const int_fast32_t freqif5 = freqlo6 + UPPERTOSIGN(mixXlsbs [6], freqif6); 	// в режиме CW должно быть 0 для DDC/DUC
			const int_fast32_t freqlo5 = UPPERTOSIGN(mixXlsbs [5], getlo5(amode, gtx));	// 0 or DSP IF freq (12 kHz)
			const int_fast32_t freqif4 = freqlo5 + UPPERTOSIGN(mixXlsbs [5], freqif5);
			const int_fast32_t freqlo4ref = 0;

			// Возможно две стратегии переноса частоты - с согласованием частот среза
			// и с согласованием центральных частот полос пропускания.
			// Вариант с согласованием центральных частот - это случай включённого узкого фильтра ПЧ и телеграфного режима.
			// Или, случай WITHIF4DSP.
	#if WITHIF4DSP
			// Выравнивание IF с привязкой к центру фильтра основной селекции
			// расчёт использует freqif4, freqlo5
			const int_fast32_t freqlo4 = freqlo4ref - freqlo5;	// Надо согласовать центр фильтра с частотой переноса на baseband
			const int_fast32_t freqif3 = dc ? freqif4 : (freqlo4 + UPPERTOSIGN(mixXlsbs [4], freqif4));
	#else
			// Убран возврат ifshif в getlo6
			const int_fast32_t freqif3 = dc ? freqif4 : (freqlo4ref - UPPERTOSIGN(mixXlsbs [4], ifshift));
			const int_fast32_t freqlo4 = dc ? 0 : (freqif3 - UPPERTOSIGN(mixXlsbs [4], freqif4));	// used for programming BFO
	#endif

			// Взаимным смещением LO1 и LO2 производится "подрезание" полосы пропускания - PBTs
			const int_fast32_t freqlo3 = 0;	/* частота для гетеродина, осуществляющего passband tuning = PBT */
			const int_fast32_t freqif2 = freqlo3 + UPPERTOSIGN(mixXlsbs [3], freqif3);
			const int_fast32_t freqlo2 = 0;
			const int_fast32_t freqif1 = freqlo2 + UPPERTOSIGN(mixXlsbs [2], freqif2);
			const int_fast32_t freqlo0 = getlo0(lo0hint);
			synth_if1 [pathi] = UPPERTOSIGN(mixXlsbs [1], freqif1) - UPPERTOSIGN(mixXlsbs [0], freqlo0);	// Запоминается для последующего преобразования рабочей частоты к частоте гетеродина.


	#if 0 && WITHDEBUG
			{
				const uint_fast8_t bi = getbankindex_pathi(pathi);
				const int_fast32_t freq = gdialfreqs [bi] + hamradio_getritxitoffset(pathi);
				PRINTF(submodes [asubmode].qlabel);
				PRINTF(PSTR(" pathi=%d"), pathi);
				PRINTF(PSTR(" f="));	printfreq(freq);
				PRINTF(PSTR(" lo0="));	printfreq(freqlo0);
				PRINTF(PSTR(" lo1="));	printfreq(synth_freq2lo1(freq, pathi));
				PRINTF(PSTR(" pbt="));	printfreq(pbt);
				PRINTF(PSTR(" ifshift="));	printfreq(ifshift);
				PRINTF(" bw=%s", workfilter->labelf3);
				PRINTF(" dbw=%s", hamradio_get_rxbw_label3());
				PRINTF(PSTR("\n"));
				PRINTF(
					PSTR("mixXlsbs[0]=%d, [1]=%d, [2]=%d, [3]=%d, [4]=%d, [5]=%d, [6]=%d dc=%d tx=%d\n"),
						mixXlsbs [0], mixXlsbs [1], mixXlsbs [2], mixXlsbs [3], mixXlsbs [4], mixXlsbs [5], mixXlsbs [6], dc, gtx
					);
				PRINTF(PSTR(" [lo1="));	printfreq(synth_freq2lo1(freq, pathi));
				PRINTF(PSTR("]if1="));	printfreq(freqif1);
				PRINTF(PSTR(" [lo2="));	printfreq(freqlo2);
				PRINTF(PSTR("]if2="));	printfreq(freqif2);
				PRINTF(PSTR(" [lo3="));	printfreq(freqlo3);
				PRINTF(PSTR("]if3="));	printfreq(freqif3);

				//PRINTF(PSTR("\n"));

				PRINTF(PSTR(" [lo4=%d*"), getlo4enable(amode, gtx));	printfreq(freqlo4);
				PRINTF(PSTR("]if4="));	printfreq(freqif4);
				PRINTF(PSTR(" ["));	printfreq(freqlo5);
				PRINTF(PSTR("]if5="));	printfreq(freqif5);
				PRINTF(PSTR(" ["));	printfreq(freqlo6);
				PRINTF(PSTR("]if6="));	printfreq(freqif6);

				PRINTF(PSTR("\n"));
			}

	#endif /* WITHDEBUG */

			board_set_trxpath(pathi);	/* Тракт, к которому относятся все последующие вызовы. При перередаяе используется индекс 0 */
			if (gtx == 0)
			{
				const int_fast32_t notchtype = param_val(& xgnotchtype);
			#if WITHNOTCHONOFF
				board_set_notch(param_val(& xgnotch) && notchmodes [notchtype].code != BOARD_NOTCH_OFF);
				board_set_notchnarrow(gnotch && notchmodes [notchtype].code != BOARD_NOTCH_OFF && pamodetempl->nar);
			#elif WITHNOTCHFREQ
				board_set_notch_mode(param_val(& xgnotch) == 0 ? BOARD_NOTCH_OFF : notchmodes [notchtype].code);
				board_set_notch_width(param_val(& xgnotchwidth));
				board_set_notch_freq(param_val(& xgnotchfreq));	// TODO: при AUTONOTCH ставить INT16_MAX ?
			#endif /* WITHNOTCHFREQ */
			#if WITHIF4DSP
				const uint_fast8_t agcseti = Xpamodetempl->agcseti;
				board_set_agcrate(gagc [agcseti].rate);			/* на n децибел изменения входного сигнала 1 дБ выходного. UINT8_MAX - "плоская" АРУ */
				board_set_agc_scale(gagc [agcseti].scale);		/* Для эксперементов по улучшению приема АМ */
				board_set_agc_t0(gagc [agcseti].t0);
				board_set_agc_t1(gagc [agcseti].t1);
				board_set_agc_t2(gagc [agcseti].release10);		// время разряда медленной цепи АРУ
				board_set_agc_t4(gagc [agcseti].t4);			// время разряда быстрой цепи АРУ
				board_set_agc_thung(gagc [agcseti].thung10);	// hold time (hung time) in 0.1 sec
				board_set_squelch_level(Xpamodetempl->dspmode [gtx] == DSPCTL_MODE_RX_NFM ? ulmax(param_val(& xgsquelch), param_val(& xgsquelchNFM)) : gsquelch.value);
				board_set_gainnfmrx(param_val(& xggainnfmrx10) * 10);	/* дополнительное усиление по НЧ в режиме приёма NFM 100..1000% */
				#if WITHSUBTONES
					board_set_ctcssrx(Xpamodetempl->subtone && param_val(& xgsubtoneirx) ? gsubtones [param_val(& xgsubtoneirx)] : 0);	// частота subtone (до десятых долей герца).
				#endif /* WITHSUBTONES */
			#else /* WITHIF4DSP */
					(void) Xpamodetempl;
			#endif /* WITHIF4DSP */
				board_set_nb_enable(pathi, 0);	/* Управлением включением RX Noise Blanker */
			} /* tx == 0 */

		#if WITHIF4DSP
			#if WITHSUBTONES
				// Установка параметров  Continuous Tone-Coded Squelch System or CTCSS
				board_set_ctcsstx(gsubtones [param_val(& xgsubtoneitx)]);	// частота subtone (до десятых долей герца).
			#endif /* WITHSUBTONES */
			#if WITHTX && WITHSUBTONES
				// Установка параметров  Continuous Tone-Coded Squelch System or CTCSS
			#endif /* WITHTX && WITHSUBTONES */
			board_set_afwide(bwseti_getwide(bwseti));		/* Обработка использует фильтр с центральной частотой и полосой (0) или пвры частот */
			board_set_aflowcutrx(bwseti_getlow(bwseti));	/* Нижняя частота среза фильтра НЧ по приему */
			board_set_afhighcutrx(bwseti_gethigh(bwseti));	/* Верхняя частота среза фильтра НЧ по приему */
			board_set_afresponcerx(bwseti_getafresponce(bwseti));	/* изменение тембра звука в приемнике - на Samplerate/2 АЧХ становится на столько децибел  */
			//board_set_flttransition((bwseti_getwide(bwseti) ? 0 : sq2transition(bwseti_getsquareness10(bwseti, bwseti_getwidth(bwseti)));
			board_set_flttransition(bwseti_getwide(bwseti) ? 0 : sq2transition(param_val(& xgsquareness10), bwseti_getwidth(bwseti)));

			board_set_lo6(freqlo6);	/* иначе, в случае WITHIF4DSP - управление знаком частоты */
			board_set_fullbw6(getif6bw(amode, gtx, wide));	/* Установка частоты среза фильтров ПЧ в алгоритме Уивера - параметр полная полоса пропускания */
			if (getactualtune())
				board_set_dspmode(DSPCTL_MODE_TX_CW, DSPCTL_MODE_TX_CW);
			else
				board_set_dspmode(Xpamodetempl->dspmode [gtx], mdt [txmode].dspmode [1]);
			#if WITHDSPEXTDDC	/* "Воронёнок" с DSP и FPGA */
				board_set_dactest(param_val(& xgdactest));		/* вместо выхода интерполятора к ЦАП передатчика подключается выход NCO */
				board_set_dacstraight(gdacstraight);	/* Требуется формирование кода для ЦАП в режиме беззнакового кода */
				board_set_tx_inh_enable(gtxinhenable);				/* разрешение реакции на вход tx_inh */
				//board_set_tx_bpsk_enable(Xpamodetempl->dspmode [gtx] == DSPCTL_MODE_TX_BPSK);	/* разрешение прямого формирования модуляции в FPGA */				/* разрешение прямого формирования модуляции в FPGA  */
				//board_set_mode_wfm(Xpamodetempl->dspmode [gtx] == DSPCTL_MODE_RX_WFM);	/* разрешение прямого формирования модуляции в FPGA */				/* разрешение прямого формирования модуляции в FPGA  */
			#endif /* WITHDSPEXTDDC */
		#endif /* WITHIF4DSP */

		#if WITHTX
			/* переносить эти параметры под условие перенастройки в режиме приёма не стал, так как меню может быть вызвано и при передаче */
			board_set_txcw(Xpamodetempl->txcw);	// при передаче будет режим без SSB модулятора
			#if WITHSUBTONES
				// Установка параметров  Continuous Tone-Coded Squelch System or CTCSS
				board_set_ctcsstx(getmodetempl(txsubmode)->subtone && param_val(& xgsubtoneitx) && gtx ?
						gsubtones [param_val(& xgsubtoneitx)] : 0);	// частота subtone (до десятых долей герца).
				board_set_subtonelevel(getmodetempl(txsubmode)->subtone && param_val(& xgsubtoneitx) && gtx ?
						param_val(& xgctsslevel) : 0);	/* Уровень сигнала CTCSS в процентах - 0%..100% */
			#endif /* WITHSUBTONES */
			#if WITHVOX
				seq_set_vox_time(param_val(& xgvoxdelay));		/* разрешение голосового управления переходом на передачу */
				vox_set_levels(param_val(& xgvoxlevel), param_val(& xgavoxlevel));		/* установка параметров vox */
			#endif /* WITHVOX */
			board_set_mikemute(getactualtune() || getmodetempl(txsubmode)->mute);	/* отключить микрофонный усилитель */
			seq_set_txgate(Xpamodetempl->txgfva, Xpamodetempl->sdtnva);		/* как должен переключаться тракт на передачу */
			board_set_txlevel(getactualtxboard());	/* BOARDPOWERMIN..BOARDPOWERMAX */

		#endif /* WITHTX */

		/* Этот блок (установка опорной частоты DDS) вызывать до настроек частот */
		#if defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI570)
			synth_lo1_setreference(si570_get_xtall_base() + si570_xtall_offset);
		#else
			synth_lo1_setreference(getsynthref(amode));	// расчет коэфф. для работы синтезаторв
		#endif
			synth_setreference(getsynthref(amode));	// расчет коэфф. для работы синтезаторв

		} // pathi

		// параметры, не имеющие специфики для разных приемников
		update_lo0(lo0hint, lo0side);
		board_set_sleep(sleepstate);

		if (gtx == 0)
		{
			/* при переходе в режим передачи эти параметры не трогаем -
			- возможно, передача будет идти cross-band, но нам не нужно,
			чтобы хлопали реле аттенюатора.
			*/
			/* при переходе в режим передачи эти параметры не трогаем -
			- возможно, передача будет идти cross-band, но нам не нужно,
			чтобы хлопали реле аттенюатора.
			*/
		#if WITHNOATTNOPREAMP
			// без управления аттенюатором и УВЧ
		#elif WITHONEATTONEAMP
			board_set_att(attmodes [param_val(& xgatt)].codeatt);
			board_set_preamp(attmodes [param_val(& xgatt)].codepre);
			board_set_attvalue(attmodes [param_val(& xgatt)].atten10 / 10);
		#else /* WITHONEATTONEAMP */
			board_set_att(attmodes [param_val(& xgatt)].code);
			board_set_preamp(pampmodes [param_val(& xgpamp)].code);
			board_set_attvalue(attmodes [param_val(& xgatt)].atten10 / 10);
		#endif /* WITHONEATTONEAMP */
		#if ! WITHAGCMODENONE
			board_set_dspagc(gagcoff ? BOARD_AGCCODE_OFF : agcmodes [gagcmode].code);
		#else /* ! WITHAGCMODENONE */
			board_set_dspagc(gagcoff ? BOARD_AGCCODE_OFF : BOARD_AGCCODE_ON);
			board_set_skipfilteraf(param_val(& xgskipfilteraf));
		#endif /* ! WITHAGCMODENONE */
		#if WITHDSPEXTDDC	/* "Воронёнок" с DSP и FPGA */
			board_set_dither(param_val(& xgdither));	/* управление зашумлением в LTC2208 */
			board_set_adcrand(param_val(& xgadcrand));	/* управление интерфейсом в LTC2208 */
			board_set_showovf(param_val(& xgshowovf));	/* Показ индикатора переполнения АЦП */
		#endif /* WITHDSPEXTDDC */
		} /* (gtx == 0) */
	#if WITHIF4DSP
		speex_update_rx();
	#endif /* WITHIF4DSP */
	#if WITHRTTY && WITHIF4DSP
		board_set_rtty_parametrs(param_val(& xgrttybaudrate10), param_val(& xgrttyshift), param_val(& xgrttyinverted));
	#endif /* WITHRTTY && WITHIF4DSP */

	#if defined (RTC1_TYPE)
		board_setrtcstrobe(param_val(& xgrtcstrobe));
	#endif /* defined (RTC1_TYPE) */
	#if WITHANTSELECTRX || WITHANTSELECT1RX
		board_set_rxantenna(rxantmodes [param_val(& xgrxantenna)].code);
		board_set_antenna(antmodes [ant2hint].code);
	#elif WITHANTSELECT2
		board_set_antenna(antmodes [ant2hint].code);
	#elif WITHANTSELECT
		board_set_antenna(antmodes [ant2hint].code [gtx]);
	#endif /* WITHANTSELECT || WITHANTSELECTRX */
	#if WITHELKEY
		board_set_wpm(param_val(& xgelkeywpm));	/* скорость электронного ключа */
		elkey_set_format(param_val(& xgdashratio), param_val(& xgspaceratio));	/* соотношение тире к точке (в десятках процентов) */
		elkey_set_mode(elkeymodes [param_val(& xgelkeymode)].code, param_val(& xgelkeyreverse));	/* режим электронного ключа - 0 - ACS, 1 - electronic key, 2 - straight key, 3 - BUG key */
		#if WITHVIBROPLEX
			elkey_set_slope(param_val(& xgelkeyslope));	/* скорость уменьшения длительности точки и паузы - имитация виброплекса */
		#endif /* WITHVIBROPLEX */
		#if WITHTX
			seq_set_bkin_time(param_val(& xgbkindelay));			/* параметры BREAK-IN */
			/*seq_rgbeep(0); */								/* формирование roger beep */
		#endif /* WITHTX */
	#endif /* WITHELKEY */

	#if WITHIF4DSP
		setafgains();	// установить громкость в левом и правом каналах в зависимости от регуляторов
		board_set_ifgain(sleepstate == 0  ? param_val(& xrfgain1) : BOARD_IFGAIN_MIN);	// Параметр для регулировки усиления ПЧ
		board_set_agcfence10(param_val(& xagcfenceenable) ? param_val(& xagcfence1) * 10 : INT16_MAX);

		//const uint_fast8_t txaprofile = gtxaprofiles [getmodetempl(txsubmode)->txaprofgp];	// значения 0..NMICPROFILES-1

		#if ! defined (CODEC1_TYPE) && WITHUSBHW && WITHUSBUACOUT
			/* если конфигурация без автнонмного аудиокодека - все входы модулятора получают звук с USB AUDIO */
			const uint_fast8_t txaudiocodenormal = BOARD_TXAUDIO_USB;
		#elif WITHBBOX && defined (WITHBBOXMIKESRC)
			const uint_fast8_t txaudiocodenormal = WITHBBOXMIKESRC;
		#else /* defined (WITHBBOXMIKESRC) */
			const uint_fast8_t txaudiocodenormal = txaudiosrcs [gtxaudio [txmode]].code;	// Код источника
		#endif /* defined (WITHBBOXMIKESRC) */

		// Источник для передачи в цифровом режиме.
		// Если обычный источник BT или USB - не меняем.
		const uint_fast8_t txaudiocodedigi =
				(txaudiocodenormal == BOARD_TXAUDIO_USB || txaudiocodenormal == BOARD_TXAUDIO_BT) ?
						txaudiocodenormal : BOARD_TXAUDIO_USB;
		const uint_fast8_t txaudiocode = (param_val(& xgdatamode) || txreq_gettxdata(& txreqst0)) ? txaudiocodedigi : txaudiocodenormal;

		board_set_lineinput(txaudiocode == BOARD_TXAUDIO_LINE);

		board_set_digigainmax(gdigigainmax);
		board_set_fsadcpower10(	/*	Мощность, соответствующая full scale от IF ADC */
				param_val(lo0side != LOCODE_INVALID ? & xgfsadcpower10xv : & xgfsadcpower10) +
				gerflossdb10(lo0side != LOCODE_INVALID, param_val(& xgatt), param_val(& xgpamp)));
		display2_set_showdbm(param_val(& xgshowdbm));		// Отображение уровня сигнала в dBm или S-memter (в зависимости от настроек)
		board_set_specpeakhold01rx(param_val(& xgspecpeakhold01rx));
		board_set_specpeakhold01tx(param_val(& xgspecpeakhold01tx));
		#if WITHUSEDUALWATCH
			board_set_mainsubrxmode(param_val(& xdwatchenable) ? mainsubrxmodes [param_val(& xdwatchmode)].code : BOARD_RXMAINSUB_A_A);		// Левый/правый, A - main RX, B - sub RX
		#endif /* WITHUSEDUALWATCH */
		#if WITHUSBHW && WITHUSBUAC
			board_set_btaudioplayer(param_val(& xgbtaudioplayer));
			board_set_uacplayer((gtx && param_val(& xgdatamode)) || param_val(& xguacplayer));	/* режим прослушивания выхода компьютера в наушниках трансивера - отладочный режим */
			#if WITHRTS96 || WITHRTS192
				board_set_swaprts(param_val(& xgswapiq));	/* Поменять местами I и Q сэмплы в потоке RTS96 */
			#endif /* WITHRTS96 || WITHRTS192 */
			#if WITHTX
				board_set_datatx(param_val(& xgdatatx));	/* автоматическое изменение источника при появлении звука со стороны компьютера */
			#endif /* WITHTX */
				board_set_usb_ft8cn(param_val(& xgusb_ft8cn));	/* совместимость VID/PID для работы с программой FT8CN */
				board_set_usb_hs(param_val(& xgusb_hs));	/* Использование USB HS dvtcn USB FS */
		#endif /* WITHUSBHW && WITHUSBUAC */
		#if WITHTX
			board_set_mikeboost20db(param_val(& xgmikeboost20db));	// Включение предусилителя за микрофоном
			board_set_lineamp(param_val(& xglineamp));	/* усиление с линейного входа */
			board_set_txaudio(txaudiocode);	// Альтернативные источники сигнала при передаче
			board_set_mikeagc(param_val(& xgmikeagc), param_val(& xgmikeagcgain));	/* Включение программной АРУ перед модулятором */
			board_set_mikeacomp(param_val(& xgmikehcompressor));
			board_set_mikehclip(! txreq_gettxdata(& txreqst0) && param_val(& xgmikehclip));	/* Ограничитель */
			#if WITHCOMPRESSOR
				board_set_compressor(gcompressor_attack, gcompressor_release, gcompressor_hold, gcompressor_gain, gcompressor_threshold);
			#endif /* WITHCOMPRESSOR */
			#if WITHREVERB
				board_set_reverb(! txreq_gettxdata(& txreqst0) && param_val(& xgreverb), param_val(& xgreverbdelay), param_val(& xgreverbloss));	/* ревербератор */
			#endif /* WITHREVERB */
				board_set_mikeequal(! txreq_gettxdata(& txreqst0) && param_val(& xgmikeequalizer));	// включение обработки сигнала с микрофона (эффекты, эквалайзер, ...)
				board_set_mikeequalparams();	// Эквалайзер 80Hz 230Hz 650Hz 	1.8kHz 5.3kHz
			#if WITHELKEY
				board_set_cwedgetime(param_val(& xgcwedgetime));	/* Время нарастания/спада огибающей телеграфа при передаче - в 1 мс */
				board_set_cwssbtx(param_val(& xgcwssbtx));	/* разрешение передачи телеграфа как тона в режиме SSB */
			#endif /* WITHELKEY */
		#endif /* WITHTX */
		board_set_moniflag(param_val(& xgmoniflag));	/* разрешение самопрослушивания */
		board_set_sidetonelevel(param_val(& xgsidetonelevel));	/* Уровень сигнала самоконтроля в процентах - 0%..100% */
		#if (WITHSPECTRUMWF && ! LCDMODE_DUMMY) || WITHAFSPECTRE
			const uint8_t bi_main = getbankindex_ab_fordisplay(0);	/* Большие цифры */
			if (param_val(& xgtxloopback) && gtx)
			{
				const int_fast32_t adjdbs = getadjdb();
				board_set_topdb(param_val(& xgtopdbtx) + adjdbs);		/* верхний предел FFT */
				board_set_bottomdb(param_val(& xgbottomdbtx) + adjdbs);		/* нижний предел FFT */
				board_set_tx_loopback(1);	/* включение спектроанализатора сигнала передачи */
			}
			else
			{
				const int_fast32_t adjdbs = getadjdb();
				board_set_topdb(param_val(& xgtopdb) + adjdbs);		/* верхний предел FFT */
				board_set_bottomdb(param_val(& xgbottomdb) + adjdbs);		/* нижний предел FFT */
				board_set_tx_loopback(0);	/* включение спектроанализатора сигнала передачи */
			}
			board_set_zoomxpow2(param_val(& xgzoomxpow2));	/* уменьшение отображаемого участка спектра */
			display2_set_lvlgridstep(param_val(& xglvlgridstep));	/* Шаг сетки уровней в децибелах */
			board_set_view_style(param_val(& xgviewstyle));			/* стиль отображения спектра и панорамы */
			board_set_view3dss_mark(param_val(& xgview3dss_mark));	/* Для VIEW_3DSS - индикация полосы пропускания на спектре */
			board_set_afspeclow(gafspeclow);	// нижняя частота отображения спектроанализатора
			board_set_afspechigh(gafspechigh);	// верхняя частота отображения спектроанализатора
			display2_set_rxbwsatu(param_val(& xgrxbwindicator));	/* 0..100 - насыщнность цвета заполнения "шторки" - индикатор полосы пропускания примника на спкктре. */
			display2_set_filter_spe(param_val(& xgspecbeta100));	/* beta - парамеры видеофильтра спектра */
			display2_set_filter_wfl(param_val(& xgwflbeta100));	/* beta - парамеры видеофильтра водопада */
			display2_set_spectrumpart(param_val(& xgspectrumpart));	/* Часть отведенной под спектр высоты экрана 0..100 */


		#endif /* (WITHSPECTRUMWF && ! LCDMODE_DUMMY) || WITHAFSPECTRE */
	#endif /* WITHIF4DSP */

	#if WITHHDMITVHW
		board_set_tvoutformat(param_val(& xhdmiformat));	// Установить режим отображения на выдеовыходе
	#endif /* WITHHDMITVHW */

	#if WITHTX
		#if WITHIF4DSP
		{
			const uint_fast8_t asubmode = getasubmode(0);	// SUBMODE_CWZ/SUBMODE_CWZSMART for tune
			const uint_fast8_t amode = submodes [asubmode].mode;
			const uint_fast8_t bwseti = mdt [amode].bwsetis [1];	// индекс банка полос пропускания для данного режима на передаче
			board_set_aflowcuttx(bwseti_getlow(bwseti));	/* Нижняя частота среза фильтра НЧ по передаче */
			board_set_afhighcuttx(bwseti_gethigh(bwseti));	/* Верхняя частота среза фильтра НЧ по передаче */
			board_set_afresponcetx(bwseti_getafresponce(bwseti));	/* коррекция АЧХ НЧ тракта передатчика */
			/* мощность регулируется умножнением выходных значений в потоке к FPGA / IF CODEC */
			// 0..10000
			board_set_digiscale(param_val(& xggaindigitx));	/* Увеличение усиления при передаче в цифровых режимах */
			board_set_cwscale(param_val(& xggaincwtx));	/* Увеличение усиления при передаче в CW, AM, NFM режимах 50..100% */
			board_set_ssbscale(param_val(& xggainssbtx));	/* Увеличение усиления при передаче в CW, AM, NFM режимах 50..100% */
			board_set_DUCscale(makebandf2adjust(bandf3hint, getactualtxampl()) * param_val(& xgdesignDUCscale));	/* используется при калибровке параметров интерполятора */
			board_set_amdepth(param_val(& xgamdepth));	/* Глубина модуляции в АМ - 0..100% */
			board_set_nfmdeviation(param_val(& xgnfmdeviation));
			board_rgrbeep_setfreq(1000);	/* roger beep - установка тона */
		}
		#endif /* WITHIF4DSP */
		seq_set_rgbeep(param_val(& xgrgbeep));	/* разрешение (не-0) или запрещение (0) формирования roger beep */
		seq_set_rxtxdelay(param_val(& xgrxtxdelay), param_val(& xgtxrxdelay), pretxdelay ? param_val(& xgtxrxdelay) : 0, param_val(& xgfadertime));	/* установить задержку пре переходе на передачу и обратно. */
		board_sidetone_setfreq(param_val(& xgcwpitch10) * CWPITCHSCALE);	// Минимум - 400 герц (определено набором команд CAT Kenwood).
	#if WITHPACLASSA
		board_set_classamode(param_val(& xgclassamode));	/* использование режима клвсс А при передаче */
	#endif /* WITHPACLASSA */
		board_set_txgate(param_val(& xgtxgate));		/* разрешение драйвера и оконечного усилителя */
		board_set_forcexvrtr(param_val(& xgforcexvrtr));
		#if WITHMIC1LEVEL
			board_set_mik1level(param_val(& xgmik1level));
		#endif /* WITHMIC1LEVEL */
		board_set_autotune(txreq_getreqautotune(& txreqst0));
	#endif /* WITHTX */
	#if WITHMGLOOP
		board_set_bcdfreq1k(bandf1khint);
	#endif /* WITHMGLOOP */
	#if CTLSTYLE_IGOR
		board_set_bcdfreq100k(bandf100khint);
	#else /* CTLSTYLE_IGOR */
		board_set_bandf(bandfhint);		/* включение нужного полосового фильтра - возможно переключение УВЧ */
		board_set_bandf2(bandf2hint);	/* включение нужного полосового фильтра (ФНЧ) передатчика */
		board_set_bandf3(bandf3hint);	/* управление через разъем ACC */
	#endif /* CTLSTYLE_IGOR */
	#if WITHINTEGRATEDDSP
		board_keybeep_setfreq(gkeybeep10 * 10);	// Частота озвучивания нажатий клавиш (герц)
	#endif /* WITHINTEGRATEDDSP */

	#if WITHFANTIMER
		board_setfanflag(! fanpaflag);	// fanpaflag - сигнал выключения вентилятора
		#if WITHFANPWM
				board_setfanpwm(gfanpapwm);
		#endif /* WITHFANPWM */
	#endif /* WITHFANTIMER */
	#if WITHDCDCFREQCTL
		board_set_bldivider(bldividerout);
	#endif /* WITHDCDCFREQCTL */
	#if WITHLCDBACKLIGHT
		board_set_bglight(dimmstate || sleepstate || dimmmode, param_val(& xgbglight));		/* подсветка дисплея  */
	#endif /* WITHLCDBACKLIGHT */
	#if WITHKBDBACKLIGHT
		board_set_kblight((dimmstate || sleepstate || dimmmode) ? 0 : param_val(& xgkblight));			/* подсвтка клавиатуры */
	#endif /* WITHKBDBACKLIGHT */
		board_set_poweron(gpoweronhold);

		board_set_dsploudspeaker(param_val(& xgmutespkr)); /*  выключение динамика (управление кодеком) */

	#if WITHAUTOTUNER
		board_set_tuner_group();
	#else /* WITHAUTOTUNER */
		board_set_tuner_bypass(1);
	#endif /* WITHAUTOTUNER */

	ticker_setperiod(& displatchticker, calcdivround2(1000, glatchfps));	// частота обновления изображения на экране
	board_set_displayfps(glatchfps);
		/* просто настройки тракта и не относящиеся к приёму-пеердаче. */
	#if WITHCAT
		catmux_enable(cattypes[param_val(& xgcattype)].code != BOARD_CATTYPE_OFF);
		cat_set_speed(catbr2int [param_val(& xgcatbaudrate)] * BRSCALE);
		#if WITHCAT_MUX
			board_set_catmux(catmuxmodes [param_val(& xgcatmux)].code);	// BOARD_CATMUX_USBCDC or BOARD_CATMUX_DIN8
		#endif /* WITHCAT_MUX */
	#endif	/* WITHCAT */

	#if WITHMODEM
		board_set_modem_speed100(modembr2int100 [param_val(& xgmodemspeed)]);	// скорость передачи (модуляция, не последовательный порт) с точностью 1/100 бод
		board_set_modem_mode(param_val(& xgmodemmode));	// применяемая модуляция
	#endif /* WITHMODEM */

	#if WITHLFM
		synth_lfm_setparams(
				param_val(& xlfmstart100k) * 100000ul +
				(int32_t) param_val(& xlfmfreqbias) - LFMFREQBIAS,
				param_val(& xlfmstop100k) * 100000ul +
				(int32_t) param_val(& xlfmfreqbias) - LFMFREQBIAS, param_val(& xlfmspeed1k * 1000ul), getlo1div(gtx));
	#endif /* WITHLFM */

	#if WITHLO1LEVELADJ
		prog_dds1_setlevel(param_val(& xlo1level));
	#endif /* WITHLO1LEVELADJ */
	#if defined (DAC1_TYPE)
		board_set_dac1(dac1level);	/* подстройка частоты опорного генератора */
	#endif /* defined (DAC1_TYPE) */

	#if (WITHSWRMTR || WITHSHOWSWRPWR) && ! LCDMODE_DUMMY
		display2_set_smetertype(param_val(& xgsmetertype));
	#endif /* (WITHSWRMTR || WITHSHOWSWRPWR) && ! LCDMODE_DUMMY */

		codec1_directupdate();
		board_update();		/* вывести забуферированные изменения в регистры */
	} // full2 != 0

	if (userfsg)
	{
		const uint_fast8_t bi = getbankindex_tx(gtx);
		const int_fast32_t freq = gdialfreqs [bi];
		synth_lo1_setfrequ(0, freq, getlo1div(gtx));
		//synth_bfo_setfreq(0);
		//synth_lopbt_setfreq(0);
	}
	else
	{
		const int_fast32_t dialfreq = hamradio_get_dialfreq_pathi(0);	// центр панорамы
		synth_rts1_setfreq(0, getlo0(lo0hint) - dialfreq);	// Установка центральной частоты тракта панорамного индикатора
		for (pathi = 0; pathi < pathn; ++ pathi)
		{
			const int_fast32_t freq =  hamradio_get_dialfreq_pathi(pathi) + hamradio_getritxitoffset(pathi);	// частота тракта

			/* частота первого гетеродина может оказаться отрицательной */
			const uint_fast32_t lo1 = synth_freq2lo1(freq, pathi);
			synth_lo1_setfreq(pathi, lo1, getlo1div(gtx)); /* установка частоты первого гетеродина */
		}
	}

#if WITHLWIP
	board_set_eth_dhcp(param_val(& xgethdhcpon));
#endif /* WITHLWIP */

/* после всех перенастроек включаем передатчик */
	board_set_tx(gtx);		/* в конце выдаём сигнал разрешения передачи */
	board_update();		/* вывести забуферированные изменения в регистры */
	seq_ask_txstate(gtx);

	return full2;
}
/* полная перенастройка */
void updateboard(void)
{
#if WITHTOUCHGUI
	if (updateboard_noui(1))
		gui_update();
#else
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
	updateboard_noui(1);
	IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
#endif /* WITHTOUCHGUI */
}

/* частичная перенастройка - без смены режима работы. может вызвать полную перенастройку */
static void updateboard_freq(void)
{
#if WITHTOUCHGUI
	if (updateboard_noui(0))
		gui_update();
#else
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
	updateboard_noui(0);
	IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
#endif /* WITHTOUCHGUI */
}

#endif /* ! WITHISBOOTLOADER */

///////////////////////////
// обработчики кнопок клавиатуры

//////////////////////////
#if WITHELKEY && WITHTX

void uif_key_bkintoggle(void)
{
	if (param_keyclick(& xgbkinenable))
		updateboard();
}

uint_fast8_t hamradio_get_bkin_value(void)
{
	return param_val(& xgbkinenable);
}

static LCLSPINLOCK_t lockcwmsg = IRQLSPINLOCK_INIT;
static const char * usersend;

static void uif_key_sendcw(const char * msg)
{
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& lockcwmsg, & oldIrql, ELKEY_IRQL);
	if (usersend != 0 && * usersend != '\0')
		usersend = NULL;
	else
		usersend = msg;
	IRQLSPIN_UNLOCK(& lockcwmsg, oldIrql);
}

#else

uint_fast8_t hamradio_get_bkin_value(void)
{
	return 0;
}

#endif /* WITHELKEY */

#if ! WITHISBOOTLOADER

#if WITHVOX && WITHTX

static void
uif_key_voxtoggle(void)
{
	if (param_keyclick(& xgvoxenable))
		updateboard();
}

// текущее состояние VOX
uint_fast8_t hamradio_get_voxvalue(void)
{
	return param_val(& xgvoxenable);
}

#else /* WITHVOX && WITHTX */
// текущее состояние VOX
uint_fast8_t hamradio_get_voxvalue(void)
{
	return 0;
}

#endif /* WITHVOX && WITHTX */

#if WITHKEYBOARD
#endif /* WITHKEYBOARD */

#if WITHANTSELECT1RX

// antenna
const char * hamradio_get_ant5_value(void)
{
	static char b [6];
	local_snprintf_P(b, ARRAY_SIZE(b),
			PSTR("   %s"),
			rxantmodes[grxantenna].label
	);
	return b;
}

#elif WITHANTSELECTRX

// antenna
const char * hamradio_get_ant5_value(void)
{
	static char b [6];
	if (strlen(rxantmodes[grxantenna].label))
		local_snprintf_P(b, ARRAY_SIZE(b), PSTR("%s %s"), antmodes [gantenna].label, rxantmodes[grxantenna].label);
	else
		local_snprintf_P(b, ARRAY_SIZE(b), PSTR("%s"), antmodes [gantenna].label);

	return b;
}


#elif WITHANTSELECT

// antenna
const char * hamradio_get_ant5_value(void)
{
	return antmodes [gantenna].label5;
}

#elif WITHANTSELECT2
// antenna
const char * hamradio_get_ant5_value(void)
{
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	static char b [6];
	local_snprintf_P(b, ARRAY_SIZE(b),
			PSTR("%s %s"),
			antmodes [geteffantenna(gdialfreqs [bi])].label,
			gantmanual ? "MN" : "AU"
	);
	return b;
}
#endif /* WITHANTSELECT || WITHANTSELECTRX */

// включение режима split (возможо, с расстройко от текущей частоты)
static void
uif_key_spliton(uint_fast8_t holded)
{
	//param_setvalue(& xgritxitoffset, 0);
	if (holded)
	{
		// Тогда копируем VFO A в VFO B со смещением частоты
		const uint_fast8_t srbi = getbankindex_raw(0);
		const uint_fast8_t tgbi = getbankindex_raw(1);
		const vindex_t tgvi = getvfoindex(tgbi);
		copybankstate(srbi, tgbi, holded == 0 ? 0 : getmodetempl(getsubmode(srbi))->autosplitK * 1000L);	/* копируем состояние текущего банка в противоположный */
		storebandstate(tgvi, tgbi); // записать все параметры настройки (кроме частоты) в область данных VFO */
		storebandfreq(tgvi, tgbi);
	}
	if (param_setvalue(& xgsplitmode, VFOMODES_SPLIT))
		updateboard();
}

// выключение режима split
static void
uif_key_splitoff(void)
{
	//param_setvalue(& xgritxitoffset, 0);
	if (param_setvalue(& xgsplitmode, VFOMODES_OFF))
		updateboard();
}

static void uif_key_rit_on(void)
{
	if (param_setvalue(& xgritxitoffset, 0) | param_setvalue(& xgsplitmode, VFOMODES_RIT))
		updateboard();
}

static void uif_key_xit_on(void)
{
	if (param_setvalue(& xgritxitoffset, 0) | param_setvalue(& xgsplitmode, VFOMODES_XIT))
		updateboard();
}

/* копирование в VFO B состояния VFO A */
// Performs the VFO copy (A=B) function.
static void
uif_key_click_b_from_a(void)
{
	const uint_fast8_t sbi = getbankindex_ab(0);	// bank index A - исходных данных
	const uint_fast8_t tbi = getbankindex_ab(1);	// bank index B - куда копируются данные
	const vindex_t tgvi = getvfoindex(tbi);		// vfo index куда копируются данные

	copybankstate(sbi, tbi, 0);
	storebandstate(tgvi, tbi); // записать все параметры настройки (кроме частоты) в область данных VFO */
	storebandfreq(tgvi, tbi); // записать частоту в область данных VFO */
	updateboard();
	bring_tuneB();
}

static void
cat_click_b_from_a(void)
{
	const uint_fast8_t sbi = getbankindex_ab(0);	// bank index A - исходных данных
	const uint_fast8_t tbi = getbankindex_ab(1);	// bank index B - куда копируются данные
	const vindex_t tgvi = getvfoindex(tbi);		// vfo index куда копируются данные

	copybankstate(sbi, tbi, 0);
	updateboard();
}

/* обмен частотой между VFO */
static void
uif_key_click_a_ex_b(void)
{
	if (param_keyclick(& xgvfoab))
		updateboard();
	bring_tuneB();
	bring_tuneA();
}

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
/* Переход между режимами фиксированных частот
   или плавной настройки.
  */
//static void
//uif_key_memmode(uint_fast8_t tx)
//{
//while (repeat --)
//	gsplitmode = calc_next(gsplitmode, 0, VFOMODES_count - 1); /* (vfo/vfoa/vfob/mem) */
//save_i8(RMT_SPLITMODE_BASE, gsplitmode);
//updateboard();
//}

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
/* переход по "строке" режимов - удержанное нажатие */
// step to next modecol
static void
uif_key_hold_modecol(void)
{
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const uint_fast8_t moderow = gmoderows [bi];	/* строка таблицы запомненных режимов */

	uint_fast8_t modecol = getmodecol(moderow, bi);
	modecol = calc_next(modecol, 0, modes [moderow] [0] - 1);
	putmodecol(moderow, modecol, bi);	/* внести новое значение в битовую маску */
	/* переустановка частот всех гетеродинов после смены режимов */
	/* gband должен быть уже известен */
	gsubmodechange(getsubmode(bi), bi); /* если надо - сохранение частоты в текущем VFO */
	updateboard();
}


///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
/* переход по "столбцу" режимов - быстрое нажатие */
/* switch to next moderow */
static void
uif_key_click_moderow(void)
{
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */

	uint_fast8_t defrow = gmoderows [bi];		/* строка таблицы режимов, которую покидаем */
	uint_fast8_t defcol = getmodecol(defrow, bi);
	const uint_fast8_t forcelsb = getforcelsb(gdialfreqs [bi]);

	gmoderows [bi] = calc_next(gmoderows [bi], 0, MODEROW_COUNT - 1);		/* идём на следующую строку таблицы запомненых режимов */
	/* переустановка частот всех гетеродинов после смены режимов */
	/* gband должен быть уже известен */
	gsubmodechange(getsubmode(bi), bi); /* если надо - сохранение частоты в текущем VFO */
	updateboard();
}

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////

// короткое нажатие кнопки BAND UP
/* переход на следующий (с большей частотой) диапазон */
static void
uif_key_click_bandup(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const vindex_t b = getfreqband(gdialfreqs [bi], bandset_no_check);	/* определяем по частоте, в каком диапазоне находимся */
	////const uint_fast8_t bg = getbandgroup(b);
	verifyband(b);
	storebandstate(b, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
	storebandfreq(b, bi);
	const vindex_t bn = getnext_ham_band(b, gdialfreqs [bi], bi);
	loadnewband(bn, bi);	/* загрузка всех параметров (и частоты) нового режима */
	storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
	storebandstate(vi, bi); // записать все параметры настройки (кроме частоты)  в текущем VFO */
	updateboard();
	bring_tuneA();
}
///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
// короткое нажатие кнопки BAND DOWN
/* переход на предыдущий (с меньшей частотой) диапазон */
static void
uif_key_click_banddown(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const vindex_t b = getfreqband(gdialfreqs [bi], bandset_no_check);	/* определяем по частоте, в каком диапазоне находимся */
	////const uint_fast8_t bg = getbandgroup(b);
	verifyband(b);
	storebandstate(b, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
	storebandfreq(b, bi);
	const uint_fast8_t bn = getprev_ham_band(b, gdialfreqs [bi], bi);

	loadnewband(bn, bi);	/* загрузка всех параметров (и частоты) нового режима */
	storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
	storebandstate(vi, bi); // записать все параметры настройки (кроме частоты)  в текущем VFO */
	updateboard();
	bring_tuneA();
}


/* переход на диапазон, содержащий указанную частоту */
static void
uif_key_click_bandjump(uint_fast32_t f)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const vindex_t bo = getfreqband(gdialfreqs [bi], bandset_no_check);	/* определяем по частоте, в каком диапазоне находимся */
	vindex_t bn = getfreqband(f, bandset_no_check);

	verifyband(bo);
	verifyband(bn);
	storebandstate(bo, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
	storebandfreq(bo, bi);
	//
	//

	loadnewband(bn, bi);	/* загрузка всех параметров (и частоты) нового режима */
	storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
	storebandstate(vi, bi); // записать все параметры настройки (кроме частоты)  в текущем VFO */
	updateboard();
	bring_tuneA();
}

/* переход на указанную частоту без задействования механизма bandgroup */
static void
uif_key_click_bandjump2(uint_fast32_t f, uint_fast8_t bandset_no_check)
{
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const vindex_t bo = getfreqband(gdialfreqs [bi], bandset_no_check);	/* определяем по частоте, в каком диапазоне находимся */
	const vindex_t bn = getfreqband(f, bandset_no_check);

	verifyband(bo);
	verifyband(bn);

	storebandstate(bo, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
	storebandfreq(bo, bi);

	loadnewband(bn, bi);	/* загрузка всех параметров (и частоты) нового режима */
	storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
	storebandstate(vi, bi); // записать все параметры настройки (кроме частоты)  в текущем VFO */
	updateboard();
	bring_tuneA();
}

/* переход на следующую частоту, запомненную в диапазоне */
static void uif_key_click_memo(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);

	const vindex_t b = getfreqband(gdialfreqs [bi], bandset_no_check);	/* определяем по частоте, в каком диапазоне находимся */

	const uint_fast8_t miclass = getmodetempl(gsubmode)->miclass;
	if (miclass < MICLASS_count)
	{
		if (loadbandmemortstate(b, bi, miclass))
		{
			// Выбрать следующий класс
			const uint_fast8_t miclassnext = calc_next(getmodetempl(gsubmode)->miclass, 0, MICLASS_count - 1);
			loadbandmemortstate(b, bi, miclassnext);
			PRINTF("%s: b=%u, bi=%u, miclassnext=%u, freq=%u\n", __func__, (unsigned) b, (unsigned) bi, (unsigned) miclassnext, (unsigned) gdialfreqs [bi]);
		}
	}

	// сохранить текушее состояние
	verifyband(b);
	storebandstate(b, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
	storebandfreq(b, bi);


	storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
	storebandstate(vi, bi); // записать все параметры настройки (кроме частоты)  в текущем VFO */
	updateboard();
	bring_tuneA();
}

/* запомнить частоту в диапазоне */
static void uif_key_hold_memo(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);

	const vindex_t b = getfreqband(gdialfreqs [bi], bandset_no_check);	/* определяем по частоте, в каком диапазоне находимся */

	// сохранить текушее состояние
	verifyband(b);
	storebandstate(b, bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
	storebandfreq(b, bi);

	const uint_fast8_t miclass = getmodetempl(gsubmode)->miclass;
	if (miclass < MICLASS_count)
	{
		savebandmemortstate(b, bi, miclass);
		PRINTF("%s: b=%u, bi=%u, miclass=%u, freq=%u\n", __func__, (unsigned) b, (unsigned) bi, (unsigned) miclass, (unsigned) gdialfreqs [bi]);
	}
	bring_info("MEM");
}

#if ! WITHAGCMODENONE
/* AGC mode switch
	 - вызывает сохранение состояния режима */
static void
uif_key_click_agcmode(void)
{
	gagcmode = calc_next(gagcmode, 0, AGCMODE_COUNT - 1);
	save_i8(RMT_AGC_BASE(submodes [gsubmode].mode), gagcmode);
	updateboard();
}
#endif /* ! WITHAGCMODENONE */

#if WITHANTSELECTRX || WITHANTSELECT1RX

/* действительно выбранная антенна с учетом ручного или автоматического переключения */
static uint_fast8_t geteffantenna(uint_fast32_t f)
{
	return param_val(& xgantenna);
}

static uint_fast8_t geteffrxantenna(uint_fast32_t f)
{
	return param_val(& xgrxantenna);
}

/* Antenna switch
	  */
static void
uif_key_next_antenna(void)
{

	param_keyclick(& xgantenna);

	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);

	loadbandprops(b, param_val(& xgantenna), param_val(& xgrxantenna));
	storebandstate(vi, bi);	// запись всех режимов в область памяти диапазона
	updateboard();
}

/* Antenna switch
	  */
static void
uif_key_next_rxantenna(void)
{

	param_keyclick(& xgrxantenna);

	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
	loadbandprops(b, param_val(& xgantenna), param_val(& xgrxantenna));
	storebandstate(vi, bi);	// запись всех режимов в область памяти диапазона
	updateboard();
}

#elif WITHANTSELECT2

/* получить номер антенны в зависимости от частоты */
static uint_fast8_t getdefantenna(uint_fast32_t f)
{
	const uint_fast32_t fsw = hffreqswitch * 1000000uL;
	ASSERT((fsw > TUNE_BOTTOM) && (fsw < TUNE_TOP));
	return f > fsw;
}

/* действительно выбранная антенна с учетом ручного или автоматического переключения */
static uint_fast8_t geteffantenna(uint_fast32_t f)
{
	return param_val(& xgantmanual) ? param_val(& xgantennabym) : getdefantenna(f);
}

static uint_fast8_t geteffrxantenna(uint_fast32_t f)
{
	return param_val(& xgrxantenna);
}

/* Antenna switch
	  */
static void
uif_key_next_antenna(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);

	gantennabym = calc_next(gantennabym, 0, ANTMODE_COUNT - 1);
	const uint_fast8_t effantenna = geteffantenna(gdialfreqs [bi]);
	const uint_fast8_t effrxantenna = geteffrxantenna(gdialfreqs [bi]);
	loadbandprops(bg, effantenna, effrxantenna);
	storebandstate(vi, bi);	// запись всех режимов в область памяти диапазона
	updateboard();
}

/* ручной/автоматический выбор антенны */
static void
uif_key_next_autoantmode(void)
{
	param_keyclick(& xgantmanual);

	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
	const uint_fast8_t effantenna = geteffantenna(gdialfreqs [bi]);
	const uint_fast8_t effrxantenna = geteffrxantenna(gdialfreqs [bi]);
	loadbandprops(b, effantenna, effrxantenna);
	updateboard();
}

#elif WITHANTSELECT

/* действительно выбранная антенна с учетом ручного или автоматического переключения */
static uint_fast8_t geteffantenna(uint_fast32_t f)
{
	return param_val(& xgantenna);
}

static uint_fast8_t geteffrxantenna(uint_fast32_t f)
{
	return param_val(& xgrxantenna);
}

/* Antenna switch
	  */
static void
uif_key_next_antenna(void)
{
	param_keyclick(& xgantenna);
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
	const vindex_t vi = getvfoindex(bi);
	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);

	loadbandprops(b, param_val(& xgantenna), param_val(& xgrxantenna));

	storebandstate(vi, bi);	// запись всех режимов в область памяти диапазона
	updateboard();
}

#else
#warning No ANT select options
/* действительно выбранная антенна с учетом ручного или автоматического переключения */
static uint_fast8_t geteffantenna(uint_fast32_t f)
{
	return 0;//param_val(& xgantenna);
}

static uint_fast8_t geteffrxantenna(uint_fast32_t f)
{
	return 0;//param_val(& xgrxantenna);
}

#endif /* WITHANTSELECT || WITHANTSELECTRX */

#if ! WITHONEATTONEAMP
/* переключение режима предусилителя  */
static void
uif_key_click_pamp(void)
{
	if (param_keyclick(& xgpamp))
		updateboard();
}
#endif /* ! WITHONEATTONEAMP */


/* переключение режима аттенюатора  */
static void
uif_key_click_attenuator(void)
{
	if (param_keyclick(& xgatt))
		updateboard();
}

#if WITHPOWERLPHP
/* переключение режима мощности  */
static void
uif_key_click_pwr(void)
{
	if (param_keyclick(& xgpwri))
		updateboard();
}
#endif /* WITHPOWERLPHP */

#if WITHNOTCHONOFF || WITHNOTCHFREQ
/* включение/выключение NOTCH  */
static void
uif_key_click_notch(void)
{
	if (param_keyclick(& xgnotch))
		updateboard();
}

#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */

/* блокировка енкодера */
static void
uif_key_lockencoder(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);
	const vindex_t vi = getvfoindex(bi);

	glocks [bi] = calc_next(glocks [bi], 0, 1);
	savemodeinfo(RMT_BAND(vi), bi);
	updateboard();
}

#if WITHBCBANDS
/* переход в режим переключения по вещательным диапазонам */
static void
uif_key_genham(void)
{
	gbandsetbcast = calc_next(gbandsetbcast, 0, 1);
	save_i8(OFFSETOF(struct nvmap, gbandsetbcast), gbandsetbcast);
	updateboard();
}

uint_fast8_t hamradio_get_genham_value(void)
{
	return gbandsetbcast;
}

#endif /* WITHBCBANDS */

/* переключение в режим крупного шага */
static void
uif_key_usefast(void)
{
	if (param_keyclick(& xgusefast))
	{
		updateboard();
	}
}

/* Включение-выключение динамика */
static void
uif_key_loudsp(void)
{
	if (param_keyclick(& xgmutespkr))
		updateboard();
}

uint_fast8_t hamradio_get_spkon_value(void)
{
	return ! param_val(& xgmutespkr);
}


///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
#if WITHIF4DSP
/* Переключение полос пропускания в CW приёмника
	 - не вызывает сохранение состояния диапазона */

static void
uif_key_changebw(void)
{
	const uint_fast8_t bwseti = mdt [gmode].bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме

	ASSERT(bwsetsc [bwseti].last < BWSET_WIDTHS);
	bwsetpos [bwseti] = calc_next(bwsetpos [bwseti], 0, bwsetsc [bwseti].last);
	save_i8(RMT_BWSETPOS_BASE(bwseti), bwsetpos [bwseti]);	/* только здесь сохраняем новый фильтр для режима */
	updateboard();
}

void hamradio_set_bw(uint_fast8_t v)
{
	const uint_fast8_t bwseti = mdt [gmode].bwsetis [gtx];	// индекс банка полос пропускания для данного режима
	ASSERT(bwsetsc [bwseti].last < BWSET_WIDTHS);
	ASSERT(v <= bwsetsc [bwseti].last);
	bwsetpos [bwseti] = v;
	save_i8(RMT_BWSETPOS_BASE(bwseti), bwsetpos [bwseti]);	/* только здесь сохраняем новый фильтр для режима */
	updateboard();
}

/* Переключение шумоподавления
	 - не вызывает сохранение состояния диапазона */

static void
uif_key_changenr(void)
{
	if (param_keyclick(& xgnoisereduct))
		updateboard();
}

#if WITHUSBHW && WITHUSBUAC

/* переключение источника звука с USB или обычного для данного режима */
static void
uif_key_click_datamode(void)
{
	if (param_keyclick(& xgdatamode))
		updateboard();
}

#endif /* WITHUSBHW && WITHUSBUAC */

#endif /* WITHIF4DSP */

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
#if WITHTX

/* включение режима настройки */
static void
uif_key_moxclick(void)
{
	if (txreq_get_tx(& txreqst0))
		txreq_rx(& txreqst0, NULL);
	else
		txreq_mox(& txreqst0);
}

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
/* включение режима настройки */

static void
uif_key_tune(void)
{
	txreq_txtone(& txreqst0);
}

#endif /* WITHTX */


#if WITHAUTOTUNER

static void
uif_key_bypasstoggle(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t tx = 1;
	const uint_fast8_t bi = getbankindex_tx(tx);
	const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
    const uint_fast8_t ant = geteffantenna(gdialfreqs [bi]);

	tunerwork = calc_next(tunerwork, 0, 1);	// переключаем в противоположное состояние

	storetuner(b, ant);
	updateboard_tuner();

	if (tunerwork == 0)
	{
		txreq_rx(& txreqst0, NULL);	// сброс идущей настройки
	}
}

static void
uif_key_atunerstart(void)
{
	const uint_fast8_t bandset_no_check = 0;
	const uint_fast8_t tx = 1;
	const uint_fast8_t bi = getbankindex_tx(tx);
	//const vindex_t vi = getvfoindex(bi);
	const uint_fast32_t freq = gdialfreqs [bi];
	const uint_fast8_t b = getfreqband(freq, bandset_no_check);
	const uint_fast8_t ant = geteffantenna(freq);

	const uint_fast8_t oldtunerwork = tunerwork;
	tunerwork = 1;
	txreq_reqautotune(& txreqst0, 1);
	if (txreq_getreqautotune(& txreqst0))
	{
		tunerwork = 1;
		save_i8(OFFSETOF(struct nvmap, bandprops [b].otxants [ant].tunerwork), tunerwork);
	}
	else
	{
		tunerwork = oldtunerwork;
	}
	updateboard_tuner();
	updateboard();
}

#if WITHKEYBOARD

#endif /* WITHKEYBOARD */

uint_fast8_t
hamradio_get_bypvalue(void)
{
	return ! tunerwork;
}

uint_fast8_t
hamradio_get_atuvalue(void)
{
	return txreq_getreqautotune(& txreqst0);
}
#endif /* WITHAUTOTUNER */
#endif /* ! WITHISBOOTLOADER */


#if WITHNOTCHONOFF || WITHNOTCHFREQ

uint_fast8_t hamradio_get_notchvalue(int_fast32_t * p)
{
#if WITHNOTCHFREQ
	* p = gnotchfreq.value;
#else /* WITHNOTCHFREQ */
	* p = 0;
#endif /* WITHNOTCHFREQ */
	return gnotch && notchmodes [param_val(& xgnotchtype)].code != BOARD_NOTCH_OFF;
}

const char * hamradio_get_notchtype5_P(void)
{
	return notchmodes [param_val(& xgnotchtype)].label;
}


#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ  */

#if WITHINTEGRATEDDSP
// NR ON/OFF
uint_fast8_t hamradio_get_nrvalue(int_fast32_t * p)
{
	* p = param_val(& xgnoisereductvl);
	return param_val(& xgnoisereduct) != 0;
}
#endif /* WITHINTEGRATEDDSP */

#if WITHVOLTLEVEL

// Вольты в десятых долях
uint_fast8_t hamradio_get_volt_value(void)
{
#if WITHTDIRECTDATA

	return (sadcvalholder_t) board_getadc_filtered_truevalue(VOLTMRRIX) / 100;	// миливольты в 0.1 вольта

#elif WITHTARGETVREF

	unsigned Vref_mV = board_getadc_unfiltered_truevalue(VREFMVMRRIX); //WITHTARGETVREF;//ADCVREF_CPU * 100;
	if (Vref_mV == 0)
		Vref_mV = WITHTARGETVREF;
	const unsigned voltcalibr_mV = (Vref_mV * (VOLTLEVEL_UPPER + VOLTLEVEL_LOWER) + VOLTLEVEL_LOWER / 2) / VOLTLEVEL_LOWER;		// Напряжение fullscale - что показать при ADCVREF_CPU вольт на входе АЦП
	const uint_fast16_t mv = board_getadc_filtered_u16(VOLTMRRIX, 0, voltcalibr_mV);
	//PRINTF(PSTR("hamradio_get_volt_value: ref=%u, VrefmV=%u, v=%u, out=%u\n"), ref, Vref_mV, mv, (mv + 50) / 100);
	return (mv + 50) / 100;	// Приводим к десятым долям вольта

#elif WITHREFSENSOR
	// Измерение опрного напряжения
	const uint_fast8_t vrefi = VREFIX;
	const adcvalholder_t ref = board_getadc_unfiltered_truevalue(vrefi);	// текущее значение данного АЦП
	if (ref != 0)
	{
		//const unsigned Vref_mV = ADCVREF_CPU * 100;
		const unsigned Vref_mV = (uint_fast32_t) board_getadc_fsval(vrefi) * WITHREFSENSORVAL / ref;
		const unsigned voltcalibr_mV = (Vref_mV * (VOLTLEVEL_UPPER + VOLTLEVEL_LOWER) + VOLTLEVEL_LOWER / 2) / VOLTLEVEL_LOWER;		// Напряжение fullscale - что показать при ADCVREF_CPU вольт на входе АЦП
		const uint_fast16_t mv = board_getadc_filtered_u16(VOLTMRRIX, 0, voltcalibr_mV);
		//PRINTF(PSTR("hamradio_get_volt_value: ref=%u, VrefmV=%u, v=%u, out=%u\n"), ref, Vref_mV, mv, (mv + 50) / 100);
		return (mv + 50) / 100;	// Приводим к десятым долям вольта
	}
	else
	{
		//PRINTF(PSTR("hamradio_get_volt_value: ref=%u\n"), ref);
		return UINT8_MAX;
	}

#else /* WITHREFSENSOR */

	//PRINTF("hamradio_get_volt_value: VOLTMRRIX=%u, voltcalibr100mV=%u\n", board_getadc_unfiltered_truevalue(VOLTMRRIX), voltcalibr100mV);
	return board_getadc_filtered_u8(VOLTMRRIX, 0, voltcalibr100mV);

#endif /* WITHREFSENSOR */
}

#elif WITHVOLTLEVEL_1117

uint_fast8_t hamradio_get_volt_value(void)
{
	return get_voltage_1117();
}

#endif /* WITHVOLTLEVEL */

// Градусы в десятых долях (может быть отрицательным)
// INT16_MAX - термодатчик не подключен
int_fast16_t hamradio_get_PAtemp_value(void)
{
	// XTHERMOIX - данные с АЦП напрямую
#if WITHTDIRECTDATA

	return (sadcvalholder_t) board_getadc_filtered_truevalue(XTHERMOMRRIX);	// 0.1 градуса

#elif WITHTARGETVREF
	// Implict WITHTHERMOLEVEL
	const int_fast16_t thermo_offset = THERMOSENSOR_OFFSET;
	unsigned Vref_mV = board_getadc_unfiltered_truevalue(VREFMVMRRIX); //WITHTARGETVREF;//ADCVREF_CPU * 100;
	if (Vref_mV == 0)
		Vref_mV = WITHTARGETVREF;
	const int_fast32_t mv = (int32_t) board_getadc_filtered_u32(XTHERMOMRRIX, 0, (uint_fast64_t) Vref_mV * (THERMOSENSOR_UPPER + THERMOSENSOR_LOWER) / THERMOSENSOR_LOWER);
	return (mv + thermo_offset) / THERMOSENSOR_DENOM;	// Приводим к десятым долям градуса

#elif WITHREFSENSOR
	// Измерение опрного напряжения
	const int_fast16_t thermo_offset = THERMOSENSOR_OFFSET;
	const uint_fast8_t vrefi = VREFIX;
	const adcvalholder_t ref = board_getadc_unfiltered_truevalue(vrefi);	// текущее значение данного АЦП
	if (ref != 0)
	{
		const unsigned Vref_mV = (uint_fast32_t) board_getadc_fsval(vrefi) * WITHREFSENSORVAL / ref;
		const unsigned vrefff = (uint_fast64_t) Vref_mV * (THERMOSENSOR_UPPER + THERMOSENSOR_LOWER) / THERMOSENSOR_LOWER;
		const int_fast32_t mv = (int32_t) board_getadc_filtered_u32(XTHERMOMRRIX, 0, vrefff);
		return (mv + thermo_offset) / THERMOSENSOR_DENOM;	// Приводим к десятым долям градуса
	}
	else
	{
		// термодатчик не подключен
		PRINTF(PSTR("hamradio_get_PAtemp_value: ref=%u\n"), ref);
		return INT16_MAX;
	}

#elif WITHTHERMOLEVEL2

	const int_fast16_t thermo_offset = THERMOSENSOR_OFFSET;
	const unsigned Vref_mV = ADCVREF_CPU * 100;
	const unsigned vrefff = (uint_fast64_t) Vref_mV * (THERMOSENSOR_UPPER + THERMOSENSOR_LOWER) / THERMOSENSOR_LOWER;
	const uint_fast32_t tvreff = board_getadc_filtered_u32(XTHERMOREFMRRIX, 0, vrefff);
	const int_fast32_t mv = (int32_t) board_getadc_filtered_u32(XTHERMOMRRIX, 0, vrefff) - (int32_t) tvreff;
	if (tvreff == 0)
		return INT16_MAX;
	return (mv + thermo_offset) / THERMOSENSOR_DENOM;	// Приводим к десятым долям градуса

#elif WITHTHERMOLEVEL

	// Read from thermo sensor ST LM235Z (2 kOhm to +12)
	const int_fast16_t thermo_offset = THERMOSENSOR_OFFSET;
	const unsigned Vref_mV = ADCVREF_CPU * 100;
	const unsigned vrefff = (uint_fast64_t) Vref_mV * (THERMOSENSOR_UPPER + THERMOSENSOR_LOWER) / THERMOSENSOR_LOWER;
	const int_fast32_t mv = (int32_t) board_getadc_filtered_u32(XTHERMOMRRIX, 0, vrefff);
	return (mv + thermo_offset) / THERMOSENSOR_DENOM;	// Приводим к десятым долям градуса
#else
	return UINT16_MAX;

#endif
}

#if (WITHCURRLEVEL || WITHCURRLEVEL2)

// Ток в десятках милиампер (может быть отрицательным)
// PA current sense - ACS712ELCTR-05B-T chip
// PA current sense - ACS712ELCTR-30B-T chip
int_fast16_t hamradio_get_pacurrent_value(void)
{
	// Чувствительность датчиков:
	// x05B - 0.185 V/A
	// x20A - 0.100 V/A
	// x30A - 0.066 V/A

#if WITHCURRLEVEL_ACS712_30A
	// x30A - 0.066 V/A
	enum {
		sens = 66,			// millivolts / ampher
		scale = 100			// результат - в сотых долях ампера
	};
#elif WITHCURRLEVEL_ACS712_20A
	//  x20A - 0.100 V/A
	enum {
		sens = 100,			// millivolts / ampher
		scale = 100			// результат - в сотых долях ампера
	};
#else /* WITHCURRLEVEL_ACS712_30A */
	// x05B - 0.185 V/A
	enum {
		sens = 185,			// millivolts / ampher
		scale = 100			// результат - в сотых долях ампера
	};
#endif /*  */

#if WITHCURRLEVEL

	const uint_fast8_t adci = PASENSEMRRIX;

#elif WITHCURRLEVEL2

#endif

#if WITHTDIRECTDATA

#elif WITHTARGETVREF

	unsigned Vref_mV = board_getadc_unfiltered_truevalue(VREFMVMRRIX); //WITHTARGETVREF;//ADCVREF_CPU * 100;
	if (Vref_mV == 0)
		Vref_mV = WITHTARGETVREF;

#elif WITHREFSENSOR
	// Измерение опрного напряжения
	const uint_fast8_t vrefi = VREFIX;
	const adcvalholder_t ref = board_getadc_unfiltered_truevalue(vrefi);	// текущее значение данного АЦП
	if (ref == 0)
		return 0;
	//const unsigned Vref_mV = ADCVREF_CPU * 100;
	const unsigned Vref_mV = (uint_fast32_t) board_getadc_fsval(vrefi) * WITHREFSENSORVAL / ref;
#else /* WITHREFSENSOR */
	// опорное напряжение известно из конфигурации процессора.
	const unsigned Vref_mV = ADCVREF_CPU * 100;
#endif /* WITHREFSENSOR */


#if WITHTDIRECTDATA

	int curr10 = (sadcvalholder_t) board_getadc_filtered_truevalue(PASENSEMRRIX) / 10;	// милиамперы в десятки милиампер

#elif WITHCURRLEVEL2

	const adcvalholder_t FSval = board_getadc_fsval(PASENSEIX2);
	const adcvalholder_t midp = board_getadc_unfiltered_truevalue(PAREFERIX2);	// 2.5 voltage reference code
	const adcvalholder_t sense = board_getadc_unfiltered_truevalue(PASENSEIX2);

	const long curr10 = ((long) midp - (long) sense) * (int_fast64_t) Vref_mV * scale / ((long) sens * FSval);

#else /* WITHCURRLEVEL2 */

	const long vsense = board_getadc_filtered_u32(adci, 0, (uint_fast32_t) Vref_mV);

	static const long midpoint = 2500L;

	const adcvalholder_t FSval = board_getadc_fsval(adci);
	const adcvalholder_t midp = midpoint * FSval / Vref_mV;	// 2.5 voltage reference code
	const adcvalholder_t sense = board_getadc_filtered_truevalue(adci);

	const long curr10 = ((long) midp - (long) sense) * (int_fast64_t) Vref_mV * scale / ((long) sens * FSval);

#endif /* WITHCURRLEVEL2 */

	return curr10 + param_val(& xgipacali);
}

#elif WITHCURRLEVEL_1117

int_fast16_t hamradio_get_pacurrent_value(void)
{
	return get_current_1117();
}

#endif /* (WITHCURRLEVEL || WITHCURRLEVEL2) */

#if ! WITHISBOOTLOADER

uint_fast8_t hamradio_get_tx(void)
{
	return gtx;
}

// RX bandwidth
#if WITHIF4DSP

// Three-character wide printed current RX/TX bandwidth namw
const char * hamradio_get_rxbw_label3(void)
{
	const uint_fast8_t bwseti = mdt [gmode].bwsetis [gtx];	// индекс банка полос пропускания для данного режима
	return bwsetsc [bwseti].labels [bwsetpos[bwseti]];
}

// Four-character wide printed current RX/TX bandwidth value
const char * hamradio_get_rxbw_value4(void)
{
	static char s [5];
	const uint_fast8_t bwseti = mdt [gmode].bwsetis [gtx];	// индекс банка полос пропускания для данного режима
	int_fast32_t width = getif6bw(gmode, gtx, bwseti_getwide(bwseti));
	if (width >= 1000000)
		width = (1000000 - 1);
	int_fast16_t w100 = (width + 50) / 100;
	if (w100 < 10)	// до 1 кГц
		local_snprintf_P(s, ARRAY_SIZE(s), ".%02d", w100 * 10);
	else if (w100 < 100)	// 1 кГц..9 кГц
		local_snprintf_P(s, ARRAY_SIZE(s), "%1d.%1dk", w100 / 10, w100 % 10);
	else	// 10 и более кГц
		local_snprintf_P(s, ARRAY_SIZE(s), "%3dk", w100 / 10);

	return s;
}

#else /* WITHIF4DSP */

const char * hamradio_get_rxbw_label3(void)
{
	return getrxfilter(gsubmode, gfi)->labelf3;
}


// Four-character wide printed current RX/TX bandwidth value
// FIXME: stub implementation
const char * hamradio_get_rxbw_value4(void)
{
	static char s [5];
//	const uint_fast8_t bwseti = mdt [gmode].bwsetis [gtx];	// индекс банка полос пропускания для данного режима
//	int_fast32_t width = getif6bw(gmode, gtx, bwseti_getwide(bwseti));
	int_fast32_t width = 10;
	if (width >= 1000000)
		width = (1000000 - 1);
	int_fast16_t w100 = (width + 50) / 100;
	if (w100 < 10)	// до 1 кГц
		local_snprintf_P(s, ARRAY_SIZE(s), ".%02d", w100 * 10);
	else if (w100 < 100)	// 1 кГц..9 кГц
		local_snprintf_P(s, ARRAY_SIZE(s), "%1d.%1dk", w100 / 10, w100 % 10);
	else	// 10 и более кГц
		local_snprintf_P(s, ARRAY_SIZE(s), "%3dk", w100 / 10);

	return s;
}

#endif /* WITHIF4DSP */

// RX preamplifier
const char * hamradio_get_pre_value(void)
{
#if ! WITHONEATTONEAMP
	return pampmodes [param_val(& xgpamp)].label;
#else /* ! WITHONEATTONEAMP */
	return PSTR("");
#endif /* ! WITHONEATTONEAMP */
}

// RX attenuator (or att/pre).
const char * hamradio_get_att_value_P(void)
{
	return attmodes [gatt].label;
}

// RX agc time - 3 символа
const char * hamradio_get_agc3_value(void)
{
#if ! WITHAGCMODENONE
	return agcmodes [gagcmode].label3;
#else /* ! WITHAGCMODENONE */
	return PSTR("");
#endif /* ! WITHAGCMODENONE */
}

// RX agc time - 4 символа
const char * hamradio_get_agc4_value(void)
{
#if ! WITHAGCMODENONE
	return agcmodes [gagcmode].label4;
#else /* ! WITHAGCMODENONE */
	return "";
#endif /* ! WITHAGCMODENONE */
}

#if WITHPOWERLPHP
// HP/LP
const char * hamradio_get_hplp_value_P(void)
{
	return pwrmodes [gpwri].label;
}
#endif /* WITHPOWERLPHP */

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
#if WITHUSEDUALWATCH

/* переключение основного/дополнительного приёмника */
static void
uif_key_dwatchtoggle(void)
{
	if (param_keyclick(& xdwatchenable))
		updateboard();
}

// текущее состояние каналов DUAL WATCH
const char * hamradio_get_mainsubrxmode3_value_P(void)
{
	return mainsubrxmodes [param_val(& xdwatchmode)].label;
}

// текущее состояние DUAL WATCH
uint_fast8_t hamradio_get_dwatchenenable(void)
{
	return param_val(& xdwatchenable);
}


void hamradio_dwatch_toggle(void)
{
	uif_key_dwatchtoggle();
}

#endif /* WITHUSEDUALWATCH */

#endif /* ! WITHISBOOTLOADER */

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////

///////////////////////////
// обработчики кнопок клавиатуры
//////////////////////////
/* заглушка для клавиш, которые ничего не делают.
*/
//static void
//uif_key_dummy(void)
//{
//}

/* Template - Xxxx */

/*
static void
uif_key_click_xxxx(void)
{

}
*/
///////////////////////////
// были обработчики кнопок клавиатуры
///////////////////////////

// S-METER, SWR-METER, POWER-METER
/* отображение S-метра или SWR-метра на приёме или передаче */
// Функция вызывается из display2.c
void
display2_bars(const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx, dcbg_t * pbg)
{
#if WITHBARS
	if (userfsg)
	{
	}
	else if (gtx)
	{
		display2_bars_tx(db, x0pix, y0pix, xspanpix, yspanpix, pctx, pbg);
	}
	else
	{
		display2_bars_rx(db, x0pix, y0pix, xspanpix, yspanpix, pctx, pbg);
	}
#endif /* WITHBARS */
}

#if ! WITHISBOOTLOADER
static std::atomic<uint32_t> counterupdatedfreqs;
//static std::atomic<uint32_t> counterupdatedvolume;

/*
	отсчёт времени по запрещению обновления дисплея при вращении валкодера.
	обновлению s-метра
	обновлению вольтметра
	обновлению режимов работы
	Вызывается из обработчика таймерного прерывания
*/
static void
refreshticker_cb(void * ctx)
{
	// таймер обновления частоты
	{
		const uint_fast32_t t = counterupdatedfreqs;
		if (t != 0)
			counterupdatedfreqs = t - 1;
	}
	// таймер обновления громкости
//	{
//		const uint_fast32_t t = counterupdatedvolume;
//		if (t != 0)
//			counterupdatedvolume = t - 1;
//	}
}

// Проверка разрешения обновления дисплея (индикация частоты).
static uint_fast8_t
refreshenabled_freqs(void)
{
	return counterupdatedfreqs == 0;		/* таймер дошёл до нуля - можно обновлять. */
}

// подтверждение выполненного обновления дисплея (индикация частоты).
static void
refreshperformed_freqs(void)
{
	const uint_fast32_t n = UINTICKS(calcdivround2(1000, param_val(& xgdisplayfreqsfps)));	// 50 ms - обновление с частотой 20 герц

	counterupdatedfreqs = n;
}

// обновимть изображение частоты на дисплее
static void
display_redrawfreqstimed(
	uint_fast8_t immed	// Безусловная перерисовка изображения
	)
{
	if (immed || refreshenabled_freqs())
	{
		//display2_needupdate();	/* обновление показания частоты */
		refreshperformed_freqs();
	}
}
#endif /* ! WITHISBOOTLOADER */

static uint_fast8_t processpots(void)
{
	uint_fast8_t changed = 0;
	// +++ получение состояния органов управления */
#if WITHPOTPOWER
	{
		static adcvalholder_t powerstate;
		changed |= FLAGNE_U8_CAT(& gnormalpower, board_getpot_filtered_u8(POTPOWER, WITHPOWERTRIMMIN, WITHPOWERTRIMMAX, & powerstate), CAT_PC_INDEX);	// регулировка мощности
	}
#endif /* WITHPOTPOWER */
#if WITHPOTWPM
	{
		static adcvalholder_t wpmstate;
		changed |= FLAGNE_U8_CAT(& elkeywpm, board_getpot_filtered_u8(POTWPM, CWWPMMIN, CWWPMMAX, & wpmstate), CAT_KS_INDEX);
	}
#endif /* WITHPOTWPM */
#if WITHPOTNFMSQL
	{
		static adcvalholder_t sqlstate;
		changed |= flagne_u8(& gsquelchNFM, board_getpot_filtered_u8(POTNFMSQL, 0, SQUELCHMAX, & sqlstate));
	}
#endif /* WITHPOTNFMSQL */
#if WITHPOTIFGAIN
	{
		static adcvalholder_t ifgainstate;
		changed |= FLAGNE_U16_CAT(& rfgain1, board_getpot_filtered_u16(POTIFGAIN, BOARD_IFGAIN_MIN, BOARD_IFGAIN_MAX, & ifgainstate), CAT_RG_INDEX);	// Параметр для регулировки усиления ПЧ
	}
#endif /* WITHPOTIFGAIN */
#if WITHPOTAFGAIN
	{
		static adcvalholder_t afgainstate;
		changed |= FLAGNE_U16_CAT(& afgain1, board_getpot_filtered_u16(POTAFGAIN, BOARD_AFGAIN_MIN, BOARD_AFGAIN_MAX, & afgainstate), CAT_AG_INDEX);	// Параметр для регулировки уровня на выходе аудио-ЦАП
	}
#endif /* WITHPOTAFGAIN */
#if WITHPOTNOTCH && WITHNOTCHFREQ
	{
		static adcvalholder_t notchstate;
		changed |= flagne_u16(& gnotchfreq.value, board_getpot_filtered_u16(POTNOTCH, WITHNOTCHFREQMIN, WITHNOTCHFREQMAX, & notchstate) / 50 * 50);	// регулировка частоты NOTCH фильтра
	}
#endif /* WITHPOTNOTCH && WITHNOTCHFREQ */
	// --- конец получения состояния органов управления */
	return changed;
}

static uint_fast8_t processanyF1_F2_knobs_buttons(inputevent_t * ev)
{
	uint_fast8_t changed = 0;
#if WITHENCODER_1F
	{
		const int_least32_t delta = event_getRotate(& ev->encF1);
		if (delta)
		{
			const encfnitem_t * const ei = & enclabelsENC1FN [param_val(& xenc1f_sel)];
			bring_enc1f();
			ASSERT(ei->ondelta);
			changed |= ei->ondelta(ei->ctx, delta);
		}
	}
#endif /* WITHENCODER_1F */
#if WITHENCODER_2F
	{
		const int_least32_t delta = event_getRotate(& ev->encF2);
		if (delta)
		{
			const encfnitem_t * const ei = & enclabelsENC2FN [param_val(& xenc2f_sel)];
			bring_enc2f();
			ASSERT(ei->ondelta);
			changed |= ei->ondelta(ei->ctx, delta);
		}
	}
#endif /* WITHENCODER_2F */
	if (ev->frontkeyevent.kbready)
	{
		switch (ev->frontkeyevent.kbch)
		{
		default:
			return changed;
	#if WITHENCODER_1F
		case KBD_ENC1F_PRESS:
			bring_enc1f();
			param_keyclick(& xenc1f_sel);
			break;

		case KBD_ENC1F_HOLD:
			bring_enc1f();
			{
				const encfnitem_t * const ei = & enclabelsENC1FN [param_val(& xenc1f_sel)];
				ASSERT(ei->onholded);
				ei->onholded(ei->ctx, param_val(& xenc1f_sel));
			}
			break;
	#endif /* WITHENCODER_1F */

	#if WITHENCODER_2F
		case KBD_ENC2F_PRESS:
			bring_enc2f();
			param_keyclick(& xenc2f_sel);
			break;

		case KBD_ENC2F_HOLD:
			bring_enc2f();
			{
				const encfnitem_t * const ei = & enclabelsENC2FN [param_val(& xenc2f_sel)];
				ASSERT(ei->onholded);
				ei->onholded(ei->ctx, param_val(& xenc2f_sel));
			}
			break;
	#endif /* WITHENCODER_2F */

		}
		ev->frontkeyevent.kbready = 0;
	}
	return changed;
}
static uint_fast8_t processmainFNknobs(inputevent_t * ev)
{
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	const uint_fast8_t submode = getsubmode(bi);
	const uint_fast8_t mode = submodes [submode].mode;
	uint_fast8_t changed = 0;

#if WITHENCODER_3F
	{
		/* перемещение по middle bar */
		const int_least32_t delta = event_getRotate(& ev->encF3);
		if (delta)
		{
			bring_enc3f();
			unsigned middlerowsize;
			mdt [mode].middlemenu(& middlerowsize);
			gmiddlepos [mode] = calc_delta(gmiddlepos [mode], 0, middlerowsize - 1, delta);
			save_i8(RMT_MIDDLEMENUPOS_BASE(mode), gmiddlepos [mode]);
			changed = 1;
		}
	}
#endif /* WITHENCODER_3F */
#if WITHENCODER_4F
	{
		/* редактирование параметра в middle bar */

		const int_least32_t delta = event_getRotate(& ev->encF4);
		if (delta)
		{
			bring_enc4f();
			unsigned nitems;
			const unsigned apos = gmiddlepos [mode];
			const struct paramdefdef * const pd = mdt [mode].middlemenu(& nitems) [gmiddlepos [mode]];

			changed |= param_rotate(pd, delta);	// модификация и сохранение параметра
		}
	}
#endif /* WITHENCODER_4F */

	if (changed != 0)
		updateboard();	/* полная перенастройка (как после смены режима) */
	return changed;
}


dctx_t * display2_getcontext(void)
{
#if WITHDIRECTFREQENER
	static editfreq2_t ef;
	static dctx_t ctx;

	ef.freq = editfreq;
	ef.blinkpos = blinkpos;
	ef.blinkstate = blinkstate;

	ctx.type = DCTX_FREQ;
	ctx.pv = & ef;
	return editfreqmode ? & ctx : NULL;
#else /*  WITHDIRECTFREQENER */
	return NULL;
#endif /* WITHDIRECTFREQENER */
}

static void doadcmirror(void)
{
	/* быстро меняющиеся значения с частым опорсом */
	/* +++ переписываем значения из возможно внешних АЦП в кеш значений */
#if WITHSWRMTR && WITHTX
	if (1)
	{
		// Версия из тюнера
		adcvalholder_t r;
		const adcvalholder_t f = board_getswrpair_filtered_tuner(& r, swrcalibr);

		// обновить кеш данных для дисплея
		board_adc_store_data(PWRMRRIX, f);
		board_adc_store_data(FWDMRRIX, f);
		board_adc_store_data(REFMRRIX, r);
	}
	else
	{
		const adcvalholder_t f = board_getadc_unfiltered_truevalue(FWD);
		const adcvalholder_t r = board_getadc_unfiltered_truevalue(REF);
		board_adc_store_data(PWRMRRIX, f);
		board_adc_store_data(FWDMRRIX, f);
		board_adc_store_data(REFMRRIX, r);
	}
#endif /* WITHSWRMTR */
#if WITHCURRLEVEL2
	board_adc_store_data(PASENSEMRRIX2, board_getadc_unfiltered_truevalue(PASENSEIX2));
	board_adc_store_data(PAREFERMRRIX2, board_getadc_unfiltered_truevalue(PAREFERIX2));
#elif WITHCURRLEVEL
	board_adc_store_data(PASENSEMRRIX, board_getadc_unfiltered_truevalue(PASENSEIX));
#endif /* WITHCURRLEVEL */
	/* --- переписываем значения из возможно внешних АЦП в кеш значений */

#if WITHAUTOTUNER && 0
		//if (gtx && ! txreq_getreqautotune(& txreqst0))
		{
			adcvalholder_t r;
			adcvalholder_t f;
			const uint_fast16_t swr = tuner_get_swr("main_loop", TUS_SWRMAX, & r, & f);

		}
#endif /* WITHAUTOTUNER */
		/* медленно меняющиеся значения с редким опорсом */
		/* +++ переписываем значения из возможно внешних АЦП в кеш значений */
	#if WITHTHERMOLEVEL2
		board_adc_store_data(XTHERMOREFMRRIX, board_getadc_unfiltered_truevalue(XTHERMOREFIX));
		board_adc_store_data(XTHERMOMRRIX, board_getadc_unfiltered_truevalue(XTHERMOIX));
	#elif WITHTHERMOLEVEL
		// ST LM235Z test values:
		// 2.98 V @ 25C
		// 2.98 / 5.7 = 0.5223V at ADC input
		// 0.5223V * 4095 / 3.3 = 648.75
		// test value = 649, expected temperature approx 25C

		board_adc_store_data(XTHERMOMRRIX, board_getadc_unfiltered_truevalue(XTHERMOIX));
	#endif /* WITHTHERMOLEVEL */
	#if WITHVOLTLEVEL
		board_adc_store_data(VOLTMRRIX, board_getadc_unfiltered_truevalue(VOLTSOURCE));
	#endif /* WITHVOLTLEVEL */
	/* --- переписываем значения из возможно внешних АЦП в кеш значений */
}


static uint_fast8_t
ascii_toupper(uint_fast8_t c)
{
	return toupper((unsigned char) c);
}

// *************************
// CAT sequence parser

// omnirig default settings: PTT control: RTS, CW control: DTR
// HXCat use same default settings



#if WITHUSBHW && WITHUSBCDCACM
static uint_fast8_t cat_answer_ready_cdcacm(void)
{
	uint_fast8_t f;
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& usbsyslock, & oldIrql, USBSYS_IRQL);
	f = usbd_cdc_ready();
	IRQLSPIN_UNLOCK(& usbsyslock, oldIrql);
	return f;
}
#endif /* WITHUSBHW && WITHUSBCDCACM */

#if WITHCAT
static volatile const char * catsendptr;
static volatile uint_fast8_t catsendcount;

static ticker_t cat_ticker;
#define CATYAESU_TIMEOUT 200 // 200 mS

//A communication error occurred, such as an overrun or framing error during a serial data transmission.
//static const char processingcmd [2] = "E;";	// ответ на команду которая ещё выполняется

static uint_fast8_t
cat_getstateout(void)
{
	return catstateout;
}

/* вызывается из обработчика прерываний */
void cat2_sendchar(void * ctx)
{
	switch (catstateout)
	{
	case CATSTATEO_HALTED:
		//HARDWARE_CAT_ENABLETX(0);
		break;

	case CATSTATEO_WAITSENDREPLAY:
		if (catsendcount --)
			HARDWARE_CAT_TX(ctx, * catsendptr ++);
		else
		{
			HARDWARE_CAT_ENABLETX(0);
			catstateout = CATSTATEO_SENDREADY;
		}
		break;

	case CATSTATEO_SENDREADY:
		// обработка ситуации после USB DISCONNECT
		HARDWARE_CAT_ENABLETX(0);
		break;

	default:
		TP();
		// not need, but for safety.
		//HARDWARE_CAT_ENABLETX(0);
		break;
	}
}

static uint_fast8_t cat_answer_ready_uart(void)
{
	return 1;
}

#if WITHUSBHW && WITHUSBCDCACM
static void
cat_answervariable_cdcacm(const char * p, uint_fast8_t len)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
	if (catstateout != CATSTATEO_SENDREADY)
	{
		// Сейчас ещё передается сообщение - новое игнорируем.
		// Добавлено для поддержки отладки при работающем CAT
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
		return;
	}
	usbd_cdc_send(p, len);
	catstateout = CATSTATEO_SENDREADY;
	IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
}
#endif /* WITHUSBHW && WITHUSBCDCACM */

static void
cat_answervariable_uart(const char * p, uint_fast8_t len)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
	if (catstateout != CATSTATEO_SENDREADY)
	{
		// Сейчас ещё передается сообщение - новое игнорируем.
		// Добавлено для поддержки отладки при работающем CAT
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
		return;
	}
	if ((catsendcount = len) != 0)
	{
		catsendptr = p;
		catstateout = CATSTATEO_WAITSENDREPLAY;
		HARDWARE_CAT_ENABLETX(1);
	}
	else
	{
		//catstateout = CATSTATEO_SENDREADY;
		HARDWARE_CAT_ENABLETX(0);
	}
	IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
}


// user-mode function
static uint_fast8_t
cat_answer_ready(void)
{
#if WITHUSBHW && WITHUSBCDCACM && WITHCAT_MUX
	switch (board_get_catmux())
	{
	case BOARD_CATMUX_USBCDC:
		return cat_answer_ready_cdcacm();
	case BOARD_CATMUX_BTSPP:
		return 1;//cat_answer_ready_btspp();
	case BOARD_CATMUX_DIN8:
		return cat_answer_ready_uart();
	default:
		return 1;
	}
#elif WITHUSBHW && WITHUSBCDCACM && WITHCAT_CDC
	return cat_answer_ready_cdcacm();
#else /* WITHUSBHW && WITHUSBCDCACM && WITHCAT_CDC */
	return cat_answer_ready_uart();
#endif /* WITHUSBHW && WITHUSBCDCACM && WITHCAT_CDC */
}

// Вызов из user-mode программы
static void
cat_answervariable(const char * p, uint_fast8_t len)
{
	//PRINTF(PSTR("cat_answervariable: '%*.*s'\n"), len, len, p);
	//printhex_titled(0, p, len, "cat_answervariable");

#if WITHUSBHW && WITHUSBCDCACM && WITHCAT_MUX
	switch (board_get_catmux())
	{
	case BOARD_CATMUX_USBCDC:
		cat_answervariable_cdcacm(p, len);
		break;
#if WITHUSEUSBBT
	case BOARD_CATMUX_BTSPP:
		hftrx_bt_cat_tx_buffer((const uint8_t *) p, len);
		break;
#endif /* WITHUSEUSBBT */
	case BOARD_CATMUX_DIN8:
		cat_answervariable_uart(p, len);
		break;
	default:
		break;
	}
#elif WITHUSBHW && WITHUSBCDCACM && WITHCAT_CDC
	cat_answervariable_cdcacm(p, len);
#else
	cat_answervariable_uart(p, len);
#endif /* WITHUSBHW && WITHUSBCDCACM && WITHCAT_CDC */
}
#endif /* WITHCAT */

#if WITHTX && WITHCAT

static uint_fast8_t
cat_get_signal(uint_fast8_t selector)
{
	switch (selector)
	{
	case BOARD_CATSIG_SER1_RTS: return HARDWARE_CAT_GET_RTS();
	case BOARD_CATSIG_SER1_DTR: return HARDWARE_CAT_GET_DTR();
#if WITHUSBHW && WITHUSBCDCACM && WITHUSBCDCACM_N > 1
	case BOARD_CATSIG_SER2_RTS: return HARDWARE_CAT2_GET_RTS();
	case BOARD_CATSIG_SER2_DTR: return HARDWARE_CAT2_GET_DTR();
#endif /* WITHUSBHW && WITHUSBCDCACM && WITHUSBCDCACM_N > 1 */
	default: return 0;
	}
}

// Вызывается из пользовательской программы
// Получить запрос перехода на передачу от порта управления CAT.
static uint_fast8_t
cat_get_hwptt(void)
{
	if (catproccode != BOARD_CATTYPE_OFF)
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
		const uint_fast8_t r = cat_get_signal(catsigptt);
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);

		return r;
	}
	return 0;
}

#else
static uint_fast8_t
cat_get_hwptt(void)
{
	return 0;
}
#endif /* WITHTX && WITHCAT */

// Вызывается из обработчика перерываний
// Получить нажате ключа от порта управления, вызывается из обработчика перерываний
uint_fast8_t cat_get_keydown(void)
{
#if WITHELKEY && WITHTX && WITHCAT
	if (catproccode != BOARD_CATTYPE_OFF)
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
		const uint_fast8_t r = cat_get_signal(catsigkey);
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);

		return r;
	}
#endif /*  WITHELKEY && WITHTX && WITHCAT */
	return 0;

}

#if WITHCAT && WITHCAT_YAESU
#include <stdarg.h>
static void	cat_printf(const char *__restrict format, ...)
{
	va_list va;
	va_start(va, format);
	//vprintf(format, va);
	va_end(va);
}

/* возврат ненуля - была какая-либо команда
	требуется обновление дисплея */
static uint_fast8_t
catyaesu_processcatmsg(
	char catcommand1,
	char catcommand2,
	uint_fast8_t cathasparam,
	uint_fast8_t catpcount,	// количество символов за кодом команды
	const uint8_t * catp	// массив символов
	)
{
	static char cat_ask_buffer [5];
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	const unsigned powerv = 0;//2;	// мощность в ответе
	//printhex_titled(0, catp, 5, "catyaesu_processcatmsg");
	switch (catp [4])
	{
	case 0xF9:
		if (cat_answer_ready())
		{
			// repeater offset
			cat_printf("CAT Repeater Offset VFO A/B\n");
		}
		else
		{
			TP();
		}
		break;
	case 0x80:
		if (cat_answer_ready())
		{
		// lock off
			cat_printf("CAT LOCK Off\n");
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0x00:
		if (cat_answer_ready())
		{
			// lock ON
			cat_printf("CAT LOCK ON\n");
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;

	case 0x08:
		// PTT On
		if (cat_answer_ready())
		{
			cat_printf("CAT PTT ON\n");
			txreq_mox(& txreqst0);
			cat_ask_buffer [0] = 0x00;
			//cat_ask_buffer [0] = ! gtx * 0x80 | 0x20| powerv;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0x88:
		if (cat_answer_ready())
		{
			// PTT OFF
			cat_printf("CAT PTT OFF\n");
			txreq_rx(& txreqst0, NULL);
			cat_ask_buffer [0] = 0x00;
			//cat_ask_buffer [0] = ! gtx * 0x80 | 0x20 | powerv;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;

	case 0x85:
		if (cat_answer_ready())
		{
			// RIT OFF
			cat_printf("CAT RIT OFF\n");
			if (cat_param_setvalue(& xgsplitmode, VFOMODES_OFF))
				updateboard();
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0x02:
		if (cat_answer_ready())
		{
			// SPLIT On
			cat_printf("CAT SPLIT ON\n");
			if (cat_param_setvalue(& xgsplitmode, VFOMODES_SPLIT))
				updateboard();
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0x82:
		// SPLIT OFF
		if (cat_answer_ready())
		{
			cat_printf("CAT SPLIT OFF\n");
			if (cat_param_setvalue(& xgsplitmode, VFOMODES_OFF))
				updateboard();
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0x81:
		// Toggle VFO A/B
		if (cat_answer_ready())
		{
			cat_printf("CAT Toggle VFO A/B\n");
			if (cat_param_keyclick(& xgvfoab, bi))
				updateboard();
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0xBB:
		// READ EEPROM
		if (cat_answer_ready())
		{
			// [Адрес MSB] [Адрес LSB] [0x00] [0x00] [0x00] [0xBB]
			//	0x0055	Выбор VFO (FT-817)	Бит 0 (0x01): 0 = VFO A, 1 = VFO B
			//		Ответ по умолчанию: 00 00	Используется в старых профилях или при автоопределении
			//	0x0064	Системные флаги и шаг	Служебные настройки диапазонов, шага и памяти
			//		Ответ по умолчанию: 00 00	Стандартные настройки без сдвигов
			//	0x0068	Выбор антенны (ANT A/B)	Младшие биты задают активный антенный порт
			//		Ответ по умолчанию: 00 00	Выбран основной антенный разъём
			//	0x0078	Активный VFO (FT-857/897)	Бит 0 (0x01): 0 = VFO A, 1 = VFO B
			//		Ответ по умолчанию: 00 00	Меняется при команде Toggle VFO A/B (0x81)
			//	0x008C	Статус Split (FT-857/897)	Бит 7 (0x80): 0 = Split OFF, 1 = Split ON
			//		Ответ по умолчанию: 00 00	Меняется при командах Split ON/OFF (0x02 / 0x82)
			const unsigned addr = catp [0] * 256 + catp [1];
			cat_printf("CAT READ EEPROM, addr=0x%04X\n", addr);
			switch (addr)
			{
			case 0x0055:	// ft-817: bit 0=Active VFO B
			case 0x0078:	// bit 0=Active VFO B
				cat_ask_buffer [0] = 0x00;//0x01 * (param_val(& xgsplitmode) == VFOMODES_SPLIT);
				cat_ask_buffer [1] = 0x00;
				break;
			case 0x008C:	// bit 7=split on
				cat_ask_buffer [0] = 0x80 * (param_val(& xgsplitmode) == VFOMODES_SPLIT);
				cat_ask_buffer [1] = 0x00;
				break;
			default:
				cat_ask_buffer [0] = 0x00;
				cat_ask_buffer [1] = 0x00;
				break;
			}
			cat_answervariable(cat_ask_buffer, 2);
		}
		else
		{
			TP();
		}
		break;
	case 0xBC:
		// Write EEPROM
		// [Addr_Hi, Addr_Lo, Data1, Data2, 0xBC]
		if (cat_answer_ready())
		{
			const unsigned addr = catp [0] * 256 + catp [1];
			const unsigned data = catp [2] * 256 + catp [3];
			cat_printf("CAT WRITE EEPROM, addr=0x%04X, data=0x%04X\n", addr, data);
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0x01:
		if (cat_answer_ready())
		{
			// Set Frequency

			const uint_fast32_t f =
					(catp [0] / 16) * 100000000 +
					(catp [0] % 16) * 10000000 +
					(catp [1] / 16) * 1000000 +
					(catp [1] % 16) * 100000 +
					(catp [2] / 16) * 10000 +
					(catp [2] % 16) * 1000 +
					(catp [3] / 16) * 100 +
					(catp [3] % 16) * 10 +
					0;

			cat_printf("CAT Set freq=%u, bi=%u\n", (unsigned) f, bi);
			catchangefreq(vfy32up(f, TUNE_BOTTOM, TUNE_TOP - 1, gdialfreqs [bi]), bi);
			updateboard();	/* полная перенастройка (как после смены режима) */
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);

		}
		else
		{
			TP();
		}
		break;

	case 0x03:
		// 0x00 0x00 0x00 0x00 0x03
		if (cat_answer_ready())
		{
			// запрос режима работы и частоты
			const uint_fast8_t bi = getbankindex_ab(0);	/* vfo A bank index */
			const uint_fast8_t ymode = submodes [getsubmode(bi)].ycatmodecode;
			const uint_fast32_t f = gdialfreqs [bi];
			cat_printf("CAT GetState freq=%u, mode=%s (0x%02X)\n", (unsigned) f, submodes [getsubmode(bi)].qlabel, ymode);

			cat_ask_buffer [0] = ((f % 1000000000) / 100000000) * 16 + (f % 100000000) / 10000000;
			cat_ask_buffer [1] = ((f % 10000000) / 1000000) * 16 + (f % 1000000) / 100000;
			cat_ask_buffer [2] = ((f % 100000) / 10000) * 16 + (f % 10000) / 1000;
			cat_ask_buffer [3] = ((f % 1000) / 100) * 16 + (f % 100) / 10;
			cat_ask_buffer [4] = ymode == UINT8_MAX ? 0x00 : ymode;
			cat_answervariable(cat_ask_buffer, 5);
		}
		else
		{
			TP();
		}
		break;

	case 0xE7:
		if (cat_answer_ready())
		{
			// Read RX status
			cat_printf("CAT ReadRxStatus\n");
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;

	case 0xF7:
		if (cat_answer_ready())
		{
			// Read TX status
			cat_printf("CAT ReadTxStatus\n");
			cat_ask_buffer [0] = ! gtx * 0x80 | 0x20| powerv;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;

	case 0xBD:	// FT8CN, FT-817
		if (cat_answer_ready())
		{
			// Read TX status
			cat_printf("CAT ReadTxStatus\n");
			cat_ask_buffer [0] = ! gtx * 0x80 | 0x20| powerv;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;

	case 0x07:
		if (cat_answer_ready())
		{
			// В качестве первого байта передается ID модуляции.
			// FT-857D_OM_ENG_EH007M108.pdf
			// 0x00 - LSB, 0x01 - USB, 0x02 - CW, 0x03 - CWR
			// 0x04 - AM
			// 0x08 - FM, 0x88 - FM-N
			// 0x0A - DIG, 0x0C - PKT
			cat_printf("CAT Set (yaesu=0x%02X)\n", catp [0]);
			const uint_fast8_t defsubmode = findyesusubmode(catp [0], gsubmode);	/* поиск по кенвудовскому номеру */
			const vindex_t vi = getvfoindex(bi);
			//defsubmode = getdefaultbandsubmode(gdialfreqs [bi]);		/* режим по-умолчанию для частоты - USB или LSB */
			// todo: не очень хорошо, если locatesubmode не находит режима, она обнуляет row.
			const uint_fast8_t defcol = locatesubmode(defsubmode, & gmoderows [bi]);	/* строка/колонка для SSB. Что делать, если не нашли? */
			putmodecol(gmoderows [bi], defcol, bi);	/* внести новое значение в битовую маску */
			storebandstate(getvfoindex(bi), bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
			updateboard();	/* полная перенастройка (как после смены режима) */
			cat_printf("CAT Set result: mode=%s (yaesu=0x%02X)\n", submodes [defsubmode].qlabel, catp [0]);
			//printhex_titled(0, catp, 5, "CAT Set mode");
			cat_ask_buffer [0] = 0x00;		// hamlib + jtdx - ожидают этот байт. При 0x00 qso-log после смены диапазона ошибочно считывает частоту
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	case 0xF5:
		if (cat_answer_ready())
		{
			cat_printf("CAT code = 0xF5\n");
			// [pmRit0]
			cat_ask_buffer [0] = 0x00;
			cat_answervariable(cat_ask_buffer, 1);
		}
		else
		{
			TP();
		}
		break;
	default:
		{
			printhex_titled(0, catp, 5, "undefined cat command");
		}
		break;
	}
	return 1;
}

/* вызывается из обработчика прерываний */
/* Получить следующий символ для передачи (только верхний регистр) */
static char catyaesu_getnextcw(void)
{
	return '\0';
}

static void catyaesu_answer_forming(void)
{

}

static void catyaesu_answer_request(uint_fast8_t code)
{

}

//static int isyaesucmd(uint_fast8_t c)
//{
//	const unsigned hi = c / 16;
//	const unsigned lo = c % 16;
//	return (hi > 11) || (lo > 11);
//}

// Конец тайм-аута
static void catyaesu_cattimeout_cb(void * ctx)
{
	(void) ctx;
	catstatein = CATSTATE_WAITCOMMAND1;
	//TP();
}

/* вызывается из обработчика прерываний */
static void catyaesu_parsechar(uint_fast8_t c)
{
	static uint8_t yaesubuf [5];
	//PRINTF("Y0x%02X ", c);
	ticker_timeout_restart(& cat_ticker, CATYAESU_TIMEOUT);	// Перезапуск тайм-аута

	switch (catstatein)
	{
	case CATSTATE_WAITCOMMAND1 + 0:
	case CATSTATE_WAITCOMMAND1 + 1:
	case CATSTATE_WAITCOMMAND1 + 2:
	case CATSTATE_WAITCOMMAND1 + 3:
//		if (isyaesucmd(c))
//		{
//			catstatein = CATSTATE_WAITCOMMAND1;
//			break;
//		}
	case CATSTATE_WAITCOMMAND1 + 4:
		yaesubuf [catstatein - CATSTATE_WAITCOMMAND1] = c;
		catstatein += 1;
		break;
	}
	if (catstatein == (CATSTATE_WAITCOMMAND1 + 5))
	{
		uint8_t * buff;
		if (takemsgbufferfree(& buff) != 0)
		{
			// check MSGBUFFERSIZE8 value
			memcpy(buff + 9, yaesubuf, 5);

			placesemsgbuffer(MSGT_CAT, buff);
		}
		catstatein = CATSTATE_WAITCOMMAND1;	/* в user-mode нечего делать - ответ не формируем  */
	}
}

/* вызывается из обработчика прерываний */
// произошла потеря символа (символов) при получении данных с CAT компорта
static void catyaesu_rxoverflow(void)
{

}

/* вызывается из обработчика прерываний */
// произошёл разрыв связи при работе по USB CDC
static void catyaesu_disconnect(void)
{
	catstatein = CATSTATE_WAITCOMMAND1;
	catstateout = CATSTATEO_SENDREADY;
}


#endif /* WITHCAT && WITHCAT_YAESU */

#if WITHCAT && WITHCAT_ICOM

/* вызывается из обработчика прерываний */
/* Получить следующий символ для передачи (только верхний регистр) */
static char caticom_getnextcw(void)
{
	return '\0';
}

static void caticom_answer_forming(void)
{

}

static void caticom_answer_request(uint_fast8_t code)
{

}
static uint_fast8_t caticom_processcatmsg(
		char c1, char c2, uint_fast8_t hasparam,
		uint_fast8_t pcount, const uint8_t * catp)
{
	static char cat_ask_buffer [5];
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	printhex_titled(0, catp, 5, "caticom_processcatmsg");
	return 1;
}

static void caticom_parsechar(uint_fast8_t)
{

}

void caticom_cattimeout_cb(void * ctx)
{

}

/* вызывается из обработчика прерываний */
// произошёл разрыв связи при работе по USB CDC
static void caticom_disconnect(void)
{
	catstatein = CATSTATE_WAITCOMMAND1;
	catstateout = CATSTATEO_SENDREADY;
}
#endif /* WITHCAT && WITHCAT_ICOM */

#if WITHCAT && WITHCAT_KENWOOD

static uint_fast8_t morsefill;	/* индекс буфера, заполняемого в данный момент. Противоположгый передаётся. */

static uint_fast8_t inpmorselength [2];
static uint_fast8_t sendmorsepos [2];

#if WITHELKEY
	static void cat_set_kyanswer(uint_fast8_t force);
	static uint_fast8_t cathasparamerror;
	static unsigned char morsestring [2] [25];
#endif /* WITHELKEY */

// *************************

//#define CAT_ASKBUFF_SIZE (43 + 28)
#define CAT_ASKBUFF_SIZE (43)

static char cat_ask_buffer [CAT_ASKBUFF_SIZE];

static void

catkenwood_answer(uint_fast8_t len)
{
	cat_answervariable(cat_ask_buffer, len);
}

#if WITHELKEY

/* переключение на следующий буфер, если можно */
static void
morseswitchnext(void)
{
	const uint_fast8_t ms = ! morsefill;	// ms: morse sent
	if (sendmorsepos [ms] == inpmorselength [ms])
	{
		// закончили передавать
		if (sendmorsepos [morsefill] < inpmorselength [morsefill])
		{
			// заполнен приёмный буфер
			sendmorsepos [ms] = inpmorselength [ms] = 0;
			morsefill = ! morsefill;
		}
	}

}

#endif /* WITHELKEY */

#if WITHELKEY

/* todo: переделать на обновление параметра KY в ответе, если KY запрошен. */
static void
cat_set_kyanswer(uint_fast8_t force)
{
	// проверка что все буферы заполнены
	//const uint_fast8_t f = (sendmorsepos [morsefill] != inpmorselength [morsefill]);
	const uint_fast8_t f = sendmorsepos [morsefill] < inpmorselength [morsefill];
	// Это была команда KY; (без параметров) - запрос состояния
	// KEYER BUFFER STATUS: 0 - BUFFER SPACE AVALIABLE, 1 - BUFFER FULL
	if (force)
		cat_answer_map [f ? CAT_KY1_INDEX : CAT_KY0_INDEX] = 1;
}

/* вызывается из обработчика прерываний */
/* Получить следующий символ для передачи (только верхний регистр) */
static char catkenwood_getnextcw(void)
{
	morseswitchnext();	/* переключение на следующий буфер, если можно */
	cat_set_kyanswer(0);	// KEYER BUFFER STATUS: 0 - BUFFER SPACE AVALIABLE, 1 - BUFFER FULL
	const uint_fast8_t ms = ! morsefill;	// ms: morse sent
	while (sendmorsepos [ms] < inpmorselength [ms])
	{
		const char c = morsestring [ms] [sendmorsepos [ms] ++];
		if (c == ' ' && (sendmorsepos [ms] < inpmorselength [ms]) && morsestring [ms] [sendmorsepos [ms]] == ' ')
			continue;
		return c;
	}
	return '\0';
}

#endif /* WITHELKEY */

/* вызывается из обработчика прерываний */
// произошёл разрыв связи при работе по USB CDC
void catkenwood_disconnect(void)
{
	uint_fast8_t i;
	for (i = 0; i < (sizeof cat_answer_map / sizeof cat_answer_map [0]); ++ i)
		cat_answer_map [i] = 0;

#if WITHTX
	sendmorsepos  [0] =
	inpmorselength [0]=
	sendmorsepos  [1] =
	inpmorselength [1] = 0;
#endif /* WITHTX */

	aistate = 0; /* Power-up state of AI mode = 0 (TS-590). */
	catstatein = CATSTATE_WAITCOMMAND1;
	catstateout = CATSTATEO_SENDREADY;
}

// Конец тайм-аута
static void catkenwood_cattimeout_cb(void * ctx)
{
	(void) ctx;
}


static uint_fast8_t local_isdigit(char c)
{
	//return isdigit((unsigned char) c) != 0;
	return c >= '0' && c <= '9';
}

/* вызывается из обработчика прерываний */
static void catkenwood_parsechar(uint_fast8_t c)
{
	static uint_fast8_t catcommand1;
	static uint_fast8_t catcommand2;
	static uint_fast8_t cathasparam;
	static uint_fast8_t catp [CATPCOUNTSIZE];
	static uint_fast8_t catpcount;
	PRINTF("%c", (char) c);
	//PRINTF("K0x%02X ", c);
	//PRINTF(PSTR("c=%02x, catstatein=%d, c1=%02X, c2=%02X\n"), c, catstatein, catcommand1, catcommand2);
	ticker_timeout_restart(& cat_ticker, CATYAESU_TIMEOUT);	// Перезапуск тайм-аута
	switch (catstatein)
	{
	case CATSTATE_HALTED:
		break;

	case CATSTATE_WAITCOMMAND1:
		if ((catcommand1 = ascii_toupper(c)) != ';')
			catstatein = CATSTATE_WAITCOMMAND2;
		break;

	case CATSTATE_WAITCOMMAND2:
		if ((catcommand2 = ascii_toupper(c)) == ';')
		{
			cat_answer_map [CAT_BADCOMMAND_INDEX] = 1;	// второй символ не буква, а ';' - преждевременный конец команды
			catstatein = CATSTATE_WAITCOMMAND1;
		}
#if WITHELKEY
		else if (catcommand1 == 'K' && catcommand2 == 'Y')
		{
			catstatein = CATSTATE_WAITMORSE;
			cathasparam = 0;	// строка была - 1, иначе - 0
			catpcount = 0;
			cathasparamerror = 0;
		}
#endif	/* WITHELKEY */
		else
		{
			catstatein = CATSTATE_WAITPARAM;
			cathasparam = 0;
			//cathasparamerror = 0;
			catpcount = 0;
		}
		break;

	case CATSTATE_WAITPARAM:
		//if (c >= '0' && c <= '9')
		if (local_isdigit((unsigned char) c))
		{
			cathasparam = 1;
			if (catpcount < (sizeof catp / sizeof catp [0]))
				catp [catpcount ++] = c;
		}
		else if (c == ';')
		{
			//catstatein = CATSTATE_READYCOMMAND;		// команда готова для интерпретации параметров

			uint8_t * buff;
			if (takemsgbufferfree(& buff) != 0)
			{
				uint_fast8_t i;
				// check MSGBUFFERSIZE8 value
				buff [0] = catcommand1;
				buff [1] = catcommand2;
				buff [2] = cathasparam;

				buff [8] = catpcount;
				for (i = 0; i < catpcount; ++ i)
					buff [9 + i] = catp [i];

				placesemsgbuffer(MSGT_CAT, buff);
			}
			catstatein = CATSTATE_WAITCOMMAND1;	/* в user-mode нечего делать - ответ не формируем  */
		}
		else
		{
			;// остальные символы игнорируются //
		}
		break;

#if WITHELKEY
	case CATSTATE_WAITMORSE:
		if (c == '\0')	// такой символ недопустим
		{
			cathasparamerror = 1;
		}
		else if (c != ';')
		{
			cathasparam = 1;	// признак наличия символов для передачи
			if (catpcount == 0 && c == '0')
			{
				sendmorsepos [0] = inpmorselength [0] = 0;	// очистить буфер передачи морзе.
				sendmorsepos [1] = inpmorselength [1] = 0;	// очистить буфер передачи морзе.
				cat_set_kyanswer(0);
			}

			if (sendmorsepos [morsefill] < inpmorselength [morsefill])
			{
				// Данные ещё не переданы - не портим буфер. Будет передана ошибка.
				cathasparamerror = 1;
			}
			else if (catpcount < (sizeof morsestring [morsefill] / sizeof morsestring [morsefill] [0]))
			{
				/* запоминаем очередной символ для передачи */
				morsestring [morsefill] [catpcount ++] = ascii_toupper(c);
			}
			else
			{
				// слишком длинная строка для передачи
				cathasparamerror = 1;
			}
		}
		else
		{
			// Пришёл символ завершения команды.
			// Были ли ошибки?
			if (cathasparamerror != 0)
			{
				// были символы за кодом команды KY, но они небыли приняты из-за ошибок.
				// ошибка - это незакончившаяся ранее передача буфера.
				// Ещё не обработали старые данные для передачи
				cat_answer_map [CAT_BADCOMMAND_INDEX] = 1;
			}
			else if (cathasparam != 0)
			{
				/* более одного символа (включая пробелы в конце) - первый игнорируется */
				if (catpcount > 1)
				{
					/* устанавливаем индексы для передачи */
					inpmorselength  [morsefill] = catpcount;
					sendmorsepos  [morsefill] = 1;	/* Первый символ в буфере - пробел */

					morseswitchnext();	/* переключение на следующий буфер, если можно */
					cat_set_kyanswer(0);	// KEYER BUFFER STATUS: 0 - BUFFER SPACE AVALIABLE, 1 - BUFFER FULL
				}
			}
			else
			{
				cat_set_kyanswer(1);	// KEYER BUFFER STATUS: 0 - BUFFER SPACE AVALIABLE, 1 - BUFFER FULL
			}
			catstatein = CATSTATE_WAITCOMMAND1;	/* в user-mode нечего делать - ответ не формируем  */
		}
		break;
#endif /* WITHELKEY */
	}
}

#if WITHTX && WITHAUTOTUNER
static void acanswer(uint_fast8_t arg)
{
	static const char fmt_3 [] =
		"AC"			// 2 characters - status information code
		"%d"		// P1 1 characters - 0: RX-AT THRU 1: RX-AT IN
		"%d"		// P2 1 characters - 0: TX-AT THRU 1: TX-AT IN
		"%d"		// P3 1 characters - 0: Stop Tuning (Set)/ Tuning is stopped (Answer) 1: Start Tuning (Set)/ Tuning is active (Answer)
		";";				// 1 char - line terminator
	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_3,
		(int) tunerwork != 0,
		(int) tunerwork != 0,
		(int) txreq_getreqautotune(& txreqst0) != 0
		);
	catkenwood_answer(len);
}

#endif /* WITHTX && WITHAUTOTUNER */
static void idanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"ID"			// 2 characters - status information code
		"%03d"		// P1 3 characters - model
		";";				// 1 char - line terminator
	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) 21	// 021 - code of TS-590S model
		);
	catkenwood_answer(len);
}

static void fvanswer(uint_fast8_t arg)
{
	static const char fmt_0 [] =
		"FV"			// 2 characters - status information code
		"1.00"			// P1 4 characters - For example, for firmware version ..00, it reads “FV..00;.
		";";			// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_0
		);
	catkenwood_answer(len);
}

static void daanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"DA"			// 2 characters - status information code
		"%1d"			// P1 1 characters -  0: DATA mode OFF, 1: DATA mode ON,
		";";			// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) param_val(& xgdatamode)	// 0/1: data mode on/off
		);
	catkenwood_answer(len);
}

static void faanswer(uint_fast8_t arg)
{
	const uint_fast8_t bi = getbankindex_ab(0);	/* vfo A bank index */
	static const char fmt_1 [] =
		"FA"				// 2 characters - status information code
		"%011ld"			// P1 11 characters - freq
		";";				// 1 char - line terminator
	// answer VFO A frequency
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(signed long) gdialfreqs [bi]
		);
	catkenwood_answer(len);
}

static void fbanswer(uint_fast8_t arg)
{
	const uint_fast8_t bi = getbankindex_ab(1);	/* vfo B bank index */
	static const char fmt_1 [] =
		"FB"				// 2 characters - status information code
		"%011ld"			// P1 11 characters - freq
		";";				// 1 char - line terminator

	// answer VFO B frequency
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(signed long) gdialfreqs [bi]
		);
	catkenwood_answer(len);
}

static void spanswer(uint_fast8_t arg)
{
	//const uint_fast8_t bi = getbankindex_ab(1);	/* vfo B bank index */
	static const char fmt_1 [] =
		"SP"				// 2 characters - status information code
		"%01d"			// P1 1 characters - 0: VFO A, 1: VFO B, 2: Memory Channel
		";";				// 1 char - line terminator

	// answer VFO B frequency
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) (param_val(& xgsplitmode) != VFOMODES_OFF)
		);
	catkenwood_answer(len);
}



static void franswer(uint_fast8_t arg)
{
	//const uint_fast8_t bi = getbankindex_ab(1);	/* vfo B bank index */
	static const char fmt_1 [] =
		"FR"				// 2 characters - status information code
		"%01d"			// P1 1 characters - 0: VFO A, 1: VFO B, 2: Memory Channel
		";";				// 1 char - line terminator

	// answer VFO B frequency
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) gvfosplit [0]	// At index 0: RX VFO A or B, at index 1: TX VFO A or B
		);
	catkenwood_answer(len);
}

static void ftanswer(uint_fast8_t arg)
{
	//const uint_fast8_t bi = getbankindex_ab(1);	/* vfo B bank index */
	static const char fmt_1 [] =
		"FT"				// 2 characters - status information code
		"%01d"			// P1 1 characters - 0: VFO A, 1: VFO B, 2: Memory Channel
		";";				// 1 char - line terminator

	// answer VFO B frequency
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) gvfosplit [1]	// At index 0: RX VFO A or B, at index 1: TX VFO A or B
		);
	catkenwood_answer(len);
}

static void mdanswer(uint_fast8_t arg)
{
	const uint_fast8_t bi = getbankindex_ab(0);	/* vfo B bank index */
	static const char fmt_1 [] =
		"MD"				// 2 characters - status information code
		"%1d"				// 1 char - mode
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) submodes [getsubmode(bi)].qcatmodecode
		);
	catkenwood_answer(len);
}

static void fwanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"FW"			// 2 characters - status information code
		"%04d"			// P42 4 characters - DSP filtering bandwidth.
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) getkenwoodfw(gsubmode, 0) // полоса пропускания в герцах или код полосы пропускания
		);
	catkenwood_answer(len);
}

static void rdanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"RD"			// 2 characters - status information code
		"%01d"			// P1 1 characters - 1 ~ 9: Scan speed
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) 1
		);
	catkenwood_answer(len);
}

static void ruanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"RU"			// 2 characters - status information code
		"%01d"			// P1 1 characters - 1 ~ 9: Scan speed
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) 1
		);
	catkenwood_answer(len);
}

static void rtanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"RT"			// 2 characters - status information code
		"%01d"			// P1 1 characters - 1: RIT ON, o: XIT RIT
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
			(int) param_val(& xgsplitmode) == VFOMODES_RIT
		);
	catkenwood_answer(len);
}

static void xtanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"XT"			// 2 characters - status information code
		"%01d"			// P1 1 characters - 1: XIT ON, o: XIT OFF
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
			(int) param_val(& xgsplitmode) == VFOMODES_XIT
		);
	catkenwood_answer(len);
}

#if WITHIF4DSP
static void zyanswer(uint_fast8_t arg)
{
	//ZYmSLL
	static const char fmt_3 [] =
		"ZY"			// 2 characters - status information code
		"%1d"			// 1 char - mode
		"%1d"			// state
		"%02d"			// level
		";";			// 1 char - line terminator

	const uint_fast8_t submode = findkenwoodsubmode(arg, SUBMODE_USB);	/* поиск по кенвудовскому номеру */
	const uint_fast8_t mode = submodes [submode].mode;

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_3,
		(int) arg,
		(int) gnoisereducts [mode],
		(int) gnoisereductvl
		);
	catkenwood_answer(len);
}

static void zzanswer(uint_fast8_t arg)
{
	//ZZmLLLLUUUUSSSS
	static const char fmt_4 [] =
		"ZZ"			// 2 characters - status information code
		"%1d"			// 1 char - mode
		"%04d"			// right
		"%04d"			// left
		"%03d"			// slope
		";";			// 1 char - line terminator

	const uint_fast8_t submode = findkenwoodsubmode(arg, SUBMODE_USB);	/* поиск по кенвудовскому номеру */
	const struct modetempl * const pmodet = getmodetempl(submode);
	const uint_fast8_t bwseti = pmodet->bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме
	const uint_fast8_t pos = bwsetpos [bwseti];
	const bwprop_t * const p = bwsetsc [bwseti].prop [pos];

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_4,
		(int) arg,
		(int) p->left10_width10,
		(int) p->right100,
		(int) p->afresponce
		);
	catkenwood_answer(len);
}
#endif

#if WITHIF4DSP

static void aganswer(uint_fast8_t arg)
{
	// AF gain
	static const char fmt_2 [] =
		"AG"			// 2 characters - status information code
		"%1d"			// P1 always 0
		"%03d"			// P2 0..255 Squelch level
		";";				// 1 char - line terminator
	const int p2 = (param_val(& xafgain1) - BOARD_AFGAIN_MIN) * 255 / (BOARD_AFGAIN_MAX - BOARD_AFGAIN_MIN);

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_2,
		(int) arg,
		(int) p2
		);
	catkenwood_answer(len);
}

static void rganswer(uint_fast8_t arg)
{
	// RF (IF) gain
	static const char fmt_1 [] =
		"RG"			// 2 characters - status information code
		"%03d"			// P1 0..255 RF Gain status
		";";				// 1 char - line terminator
	const int p1 = ((param_val(& xrfgain1) - BOARD_IFGAIN_MIN) * 255 / (BOARD_IFGAIN_MAX - BOARD_IFGAIN_MIN));

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) p1
		);
	catkenwood_answer(len);
}

static void sqanswer(uint_fast8_t arg)
{
	static const char fmt_2 [] =
		"SQ"			// 2 characters - status information code
		"%1d"			// P1 always 0
		"%03d"			// P2 0..255 Squelch level
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_2,
		(int) arg,
		(int) gsquelch.value
		);
	catkenwood_answer(len);
}

static void nranswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"NR"			// 2 characters - status information code
		"%1d"			// P1 NR0: nr off, NR1: nr1 on NR2: nr2 on
		";";			// 1 char - line terminator
	const int p1 = param_val(& xgnoisereduct) ? 2 : 0;
	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) p1
		);
	catkenwood_answer(len);
}
#endif /* WITHIF4DSP */

#if WITHPOWERTRIM && WITHTX
static void pcanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"PC"			// 2 characters - status information code
		"%03d"			// P1 005..100: SSB/CW/FM/FSK, 25: AM
		";";				// 1 char - line terminator

	// answer mode
	// Нормирование значений WITHPOWERTRIMMIN..WITHPOWERTRIMMAX к диапазону Kenwood CAT
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) ((param_val(& xgnormalpower) - WITHPOWERTRIMMIN) * 95 / (WITHPOWERTRIMMAX - WITHPOWERTRIMMIN) + 5)
		);
	catkenwood_answer(len);
}

#endif /* WITHPOWERTRIM && WITHTX */

#if WITHELKEY

static void ky0answer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"KY"			// 2 characters - status information code
		"%c"			// P44 1 character - KEYER BUFFER STATUS: 0 - BUFFER SPACE AVALIABLE, 1 - BUFFER FULL
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(char) '0'
		);
	catkenwood_answer(len);
}

static void ky1answer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"KY"			// 2 characters - status information code
		"%c"			// P44 1 character - KEYER BUFFER STATUS: 0 - BUFFER SPACE AVALIABLE, 1 - BUFFER FULL
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(char) '1'
		);
	catkenwood_answer(len);
}

static void ksanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"KS"			// 2 characters - status information code
		"%03d"			// P42 3 characters - keyer speed in WPM
		";";				// 1 char - line terminator

	// keyer speed information
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) param_val(& xgelkeywpm)
		);
	catkenwood_answer(len);
}
#endif /* WITHELKEY */

static void txanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"TX"			// 2 characters - status information code
		"%01d"			// P1 1 character - TX reason
		";";			// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) (getactualtune() ? 2 : 0)
		);
	catkenwood_answer(len);
}

static void rxanswer(uint_fast8_t arg)
{
	static const char fmt_0 [] =
		"RX"			// 2 characters - status information code
		";";			// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_0
		);
	catkenwood_answer(len);
}

static void aianswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"AI"			// 2 characters - status information code
		"%1d"			// 1 char - mode
		";";			// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) (aistate ? 2 : 0)
		);
	catkenwood_answer(len);
}

static void psanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"PS"			// 2 characters - status information code
		"%01d"			// P1 1 characters - POWER ON/OFF
		";";			// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) 1
		);
	catkenwood_answer(len);
}

static uint_fast8_t
scaletopointssmeter(void)
{
#if WITHBARS
	int_fast16_t tracemaxi10;
	const int_fast16_t rssi10 = dsp_rssi10(& tracemaxi10, 0);	/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */
	/* точки на шкале s-метра, к которым надо привязать измеренное значение */
	static const int32_t smetervalues [] =
	{
		- 1090,	// S3 level -109.0 dBm
		- 730,	// S9 level -73.0 dBm
		- 130,	// S9+60 level -13.0 dBm
	};

	/* Значения углов на индикаторе */
	const int32_t smeterpoints [ARRAY_SIZE(smetervalues)] =
	{
		0,	// S3 level -109.0 dBm
		15,	// S9 level -73.0 dBm
		30,	// S9+60 level -13.0 dBm
	};
	return approximate(smetervalues, smeterpoints, ARRAY_SIZE(smetervalues), tracemaxi10);
#else
	return 0;
#endif
}

#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)

//static int swrsim;
// SWR report
// 0000 ~ 0030: Meter value in dots
static uint_fast8_t kenwoodswrmeter(void)
{
	//return swrsim;
	// tested with ARCP950.
	// 0: SWR=1.0, 5: SWR=1.3,  7: SWR=1.5, 10: SWR=1.8, 12: SWR=2, 15: SWR=3.0, 22: SWR=4.0
	static const uint8_t swrmap [] =
	{
			0, 1, 2, 5, 6, 7, 8, 9, 10, 11,				// measured SWR >= 1.0
			12, 12, 12, 13, 13, 13, 14, 14, 14, 14,		// measured SWR >= 2.0
			15, 15, 16, 15, 17, 15, 18, 18, 19, 19,		// measured swr >= 3.0
			20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 	// measured swr >= 4.0
			30											// measured swr >= 5.0
	};
	enum { N = ARRAY_SIZE(swrmap) - 1 };	// максимальный индекс для получения данных из таблицы
	//const uint_fast8_t pathi = 0;	// A or B path
	//enum { FS = SWRMIN * 15 / 10 };	// swr=1.0..4.0
	adcvalholder_t r;
	const adcvalholder_t f = board_getswrmeter_cached(& r, swrcalibr);
	//const uint_fast16_t fullscale = FS - SWRMIN;
	uint_fast16_t swr10;		// рассчитанное  значение
	if (f < minforward)
		swr10 = 0;	// SWR=1
	else if (f <= r)
		swr10 = N;		// SWR is infinite
	else
		swr10 = (f + r) * 10 / (f - r) - 10;	// точность 0.1
	// v = 10..40 for swr 1..4
	// swr10 = 0..30 for swr 1..4
	if (swr10 > N)
		swr10 = N;
	return swrmap [swr10];
}

// COMP report
// 0000 ~ 0030: Meter value in dots
static uint_fast8_t kenwoodcompmeter(void)
{
	return 0;
}

// ALC report
// 0000 ~ 0030: Meter value in dots
static uint_fast8_t kenwoodalcmeter(void)
{
	return 0;
}

// RF (power)
// 0000 ~ 0030: Meter value in dots
static uint_fast8_t kenwoodpowermeter(void)
{
	uint_fast8_t pwrtrace;
	uint_fast8_t pwr = board_getpwrmeter(& pwrtrace);

	if (pwrtrace > maxpwrcali)
		pwrtrace = maxpwrcali;

	return pwrtrace * 30 / maxpwrcali;
}

#else /* WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR) */

// RF (power)
// 0000 ~ 0030: Meter value in dots
static uint_fast8_t kenwoodpowermeter(void)
{
	return 0;
}

#endif /* WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR) */

// The SM command reads the S-meter during reception and the RF (power) meter during transmission.
static void sm0answer(uint_fast8_t arg)
{
	// s-meter state answer
	static const char fmt0_2 [] =
		"SM"			// 2 characters - status information code
		"%1d"				// 1 char - Always 0
		"%04d"				// 4 chars - s-meter points (0000..0030)
		";";				// 1 char - line terminator

	const int p1 = 0;

	const int p2 = gtx ? kenwoodpowermeter() : scaletopointssmeter();

	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt0_2,
		p1,
		p2
		);
	catkenwood_answer(len);

}

static void sm9answer(uint_fast8_t arg)
{
	// s-meter state answer
	// код SM9 введен для получения "сырого" уровня.
	static const char fmt9_1 [] =
		"SM"			// 2 characters - status information code
		"9"				// 1 char - Always 9
		"%+d"				// level in dBm
		";";				// 1 char - line terminator

	int_fast16_t tracemaxi10;
	const int_fast16_t rssi10 = dsp_rssi10(& tracemaxi10, 0);	/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt9_1,
		(int) (tracemaxi10 / 10)
		);
	catkenwood_answer(len);

}

static void raanswer(uint_fast8_t arg)
{
	// RX attenuator
	static const char fmt_1 [] =
		"RA"				// 2 characters - status information code
		"%02d"				// 2 chars - 00: ATT OFF 01: ATT ON
		"00"				// 2 chars - 00: Always 00
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) gatt

		);
	catkenwood_answer(len);
}

static void paanswer(uint_fast8_t arg)
{
#if ! WITHONEATTONEAMP
	uint_fast8_t v = (param_val(& xgpamp) != 0);
#else /* ! WITHONEATTONEAMP */
	enum { v = 0 };
#endif /* ! WITHONEATTONEAMP */

	// RX preamplifier
	static const char fmt_1 [] =
		"PA"				// 2 characters - status information code
		"%01d"				// 1 chars - 0: Pre-amp OFF, 1: : Pre-amp ON
		"0"					// 1 chars - Always 0
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) v

		);
	catkenwood_answer(len);
}

#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2

static void ananswer(uint_fast8_t arg)
{
	const uint_fast32_t f = gdialfreqs [getbankindex_tx(gtx)];
	const int p1 = (geteffantenna(f) != 0) ? 2 : 1;
	const int p2 = (geteffrxantenna(f) != 0) ? 1 : 0;
	const int p3 = gtxgate ? 1 : 0;
	//const uint_fast8_t pathi = 0;	// A or B path
	// Antenna information answer
	static const char fmt_1 [] =
		"AN"				// 2 characters - status information code
		"%01d"				// 1 chars - 0: ant 1, 1: : ant 2
		"%01d"					// 1 chars - 0: RX ANT is not used
		"%01d"					// 1 chars - 1: : Drive Out ON
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		p1, p2, p3
		);
	catkenwood_answer(len);
}

#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX */

#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)

// SWR
static void rm1answer(uint_fast8_t arg)
{
	//const uint_fast8_t pathi = 0;	// A or B path
	// SWR-meter report
	static const char fmt_1 [] =
		"RM"			// 2 characters - status information code
		"1"				// 1 char - 1 - SWR
		"%04d"				// 4 chars - 0000 ~ 0030: Meter value in dots
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) kenwoodswrmeter()
		);
	catkenwood_answer(len);
}

// COMP
static void rm2answer(uint_fast8_t arg)
{
	//const uint_fast8_t pathi = 0;	// A or B path
	// COMP report
	static const char fmt_1 [] =
		"RM"			// 2 characters - status information code
		"2"				// 1 char - 2 - COMP
		"%04d"				// 4 chars - 0000 ~ 0030: Meter value in dots
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) kenwoodcompmeter()
		);
	catkenwood_answer(len);
}

// ALC
static void rm3answer(uint_fast8_t arg)
{
	//const uint_fast8_t pathi = 0;	// A or B path
	// ALC report
	static const char fmt_1 [] =
		"RM"			// 2 characters - status information code
		"3"				// 1 char - 3 - ALC
		"%04d"				// 4 chars - 0000 ~ 0030: Meter value in dots
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) kenwoodalcmeter()
		);
	catkenwood_answer(len);
}

#endif /* WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR) */

static uint_fast8_t
adjust8(uint_fast8_t v, uint_fast8_t minimal, uint_fast8_t maximal)
{
	if (v > maximal)
		return maximal;
	if (v < minimal)
		return minimal;
	return v;
}

// в трансивере допустимый диапазон изменения значений CW PITCH больше чем поддерживается протоколом CAT KENWOOD
// поэтому перед отдачей приводится к допустимому.
static void ptanswer(uint_fast8_t arg)
{
	static const char fmt_1 [] =
		"PT"			// 2 characters - status information code
		"%02d"			// P1 2 characters - pitch code
		";";				// 1 char - line terminator

	// answer mode
	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_1,
		(int) ((adjust8(gcwpitch10, 40, 190) - 40) / 5)
		);

	catkenwood_answer(len);
}

// information request
// Reads status of the transceiver.
static void ifanswer(uint_fast8_t arg)
{
	static const char fmt_5 [] =
		"IF"			// 2 characters - status information code
		"%011ld"		// P1 11 characters - freq
		"     "			// P2 5 chars - unused
		"%+04d"			// P3 5 chars - rit/xit freq
		"%d"				// P4 1 char - rit off/on
		"%d"				// P5 1 char - xit off/on
		" "				// P6 1 char - not used (hundreds of channel number)
		"00"			// P7 2 char - memory/channel
		"%1d"			// P8 1 char - tx/rx
		"%1d"			// P9 1 char - mode
		"%1d"			// P10 1 char - FR/FT function
		"0"				// P11 1 char - scan off/on
		"%1d"			// P12 1 char - split off/on
		"0"				// P13 1 char - tone off/on
		"00"			// P14 2 char - tone number
		"0"				// 1 char - unused
		";";				// 1 char - line terminator

	const uint_fast8_t len = local_snprintf_P(cat_ask_buffer, CAT_ASKBUFF_SIZE, fmt_5,
		(signed long) gdialfreqs [getbankindex_tx(gtx)],
		(int) slmin32(slmax32(param_val(& xgritxitoffset), - 9999), 9999),
		(int) param_val(& xgsplitmode) == VFOMODES_RIT,
		(int) param_val(& xgsplitmode) == VFOMODES_XIT,
		(int) gtx,
		(int) submodes [gsubmode].qcatmodecode,	// P9
		(int) 0,	// P10: FR/FT state
		(int) (param_val(& xgsplitmode) == VFOMODES_SPLIT) // P12
		);
	catkenwood_answer(len);
}

static void badcommandanswer(uint_fast8_t arg)
{
	static const char badcommand [] = "?;";	// ответ на команду с неправильным синтаксисом

	cat_answervariable(badcommand, 2);	// после ответа - ждём новую.
}

static void
catkenwood_answer_request(uint_fast8_t catindex)
{
	if (CAT_MAX_INDEX <= catindex)
		return;
	if (CAT_BADCOMMAND_INDEX == catindex)
	{
		uint_fast8_t i;
		for (i = 0; i < (sizeof cat_answer_map / sizeof cat_answer_map [0]); ++ i)
			cat_answer_map [i] = 0;

	}
	//PRINTF(PSTR("catmux_answer_request: catindex=%u\n"), catindex);
	cat_answer_map [catindex] = 1;
}

static void catkenwood_reset(void)
{
	uint_fast8_t i;
	for (i = 0; i < (sizeof cat_answer_map / sizeof cat_answer_map [0]); ++ i)
		cat_answer_map [i] = 0;

#if WITHTX
	sendmorsepos  [0] =
	inpmorselength [0]=
	sendmorsepos  [1] =
	inpmorselength [1] = 0;
#endif /* WITHTX */

	aistate = 0; /* Power-up state of AI mode = 0 (TS-590). */

}

/* вызывается из USER-MODE программы для отправки ответов на CAT-запросы */

typedef void (* canapfn)(uint_fast8_t arg);

static const canapfn catanswers [CAT_MAX_INDEX] =
{
#if 1
#if WITHELKEY
	ky0answer,	// обрабатыаем первой для ускорения реакции,
	ky1answer,	// обрабатыаем первой для ускорения реакции,
	ksanswer,
#endif /* WITHELKEY */
	psanswer,
	sm0answer,
	sm9answer,
	raanswer,
	paanswer,
#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2
	ananswer,
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 */
#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)
	rm1answer,
	rm2answer,
	rm3answer,
#endif /* WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR) */
#if WITHTX && WITHAUTOTUNER
	acanswer,
#endif /* WITHTX && WITHAUTOTUNER */
#endif /* 1 */
	idanswer,
	fvanswer,
	daanswer,
	faanswer,
	fbanswer,
	spanswer,
	franswer,
	ftanswer,
	mdanswer,
	txanswer,
	rxanswer,
	aianswer,
	ptanswer,
	ifanswer,
	fwanswer,
	rdanswer,
	ruanswer,
	rtanswer,
	xtanswer,
#if WITHIF4DSP
	zyanswer,
	zzanswer,
#endif /* WITHIF4DSP */
#if WITHIF4DSP
	rganswer,
	aganswer,
	sqanswer,
#endif /* WITHIF4DSP */
#if WITHPOWERTRIM && WITHTX
	pcanswer,
#endif /* WITHPOWERTRIM && WITHTX */
#if WITHIF4DSP
	nranswer,
#endif /* WITHIF4DSP */
	badcommandanswer,
};

// user-mode function
static void
catkenwood_answer_forming(void)
{
	static uint_fast8_t ilast;
	uint_fast8_t original;
	original = ilast;
	while (cat_answer_ready())
	{
		const uint_fast8_t i = ilast;
		ilast = calc_next(i, 0, (sizeof cat_answer_map / sizeof cat_answer_map [0]) - 1);
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& catsyslock, & oldIrql, CATSYS_IRQL);
		if (cat_answer_map [i] != 0)
		{
			const uint_fast8_t answerparam = cat_answerparam_map [i];
			cat_answer_map [i] = 0;
			IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
			(* catanswers [i])(answerparam);
			return;
		}
		IRQLSPIN_UNLOCK(& catsyslock, oldIrql);
		if (ilast == original)
			break;
	}
}

static uint_fast32_t
catscanint(
	const uint8_t * p,	// массив символов
	uint_fast8_t width	// количество символов
	)
{
	uint_fast32_t v = 0;
	while (width -- && local_isdigit((unsigned char) * p))
	{
		v = v * 10 + * p ++ - '0';
	}
	return v;
}

static unsigned packcmd2(char c1, char c2)
{
	return 256 * (uint8_t) c1 + (uint8_t) c2;
}

/* возврат ненуля - была какая-либо команда
	требуется обновление дисплея */
static uint_fast8_t
catkenwood_processcatmsg(
	char catcommand1,
	char catcommand2,
	uint_fast8_t cathasparam,
	uint_fast8_t catpcount,	// количество символов за кодом команды
	const uint8_t * catp	// массив символов
	)
{
	//PRINTF(PSTR("catkenwood_processcatmsg: c1=%02X, c2=%02X, chp=%d, cp=%lu\n"), catcommand1, catcommand2, cathasparam, catparam);
	uint_fast8_t rc = 0;
	const uint_fast32_t catparam = catscanint(catp, catpcount);
	const uint_fast16_t pcmd = packcmd2(catcommand1, catcommand2);
#if WITHCAT
	if (pcmd == packcmd2('I', 'D'))
	{
		if (cathasparam != 0)
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);	// сброс всех ранее запрошенных запросов на ответ
		}
		else
		{
			catmux_answer_request(CAT_ID_INDEX);
		}
	}
	else if (pcmd == packcmd2('F', 'V'))
	{
		if (cathasparam != 0)
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);	// сброс всех ранее запрошенных запросов на ответ
		}
		else
		{
			catmux_answer_request(CAT_FV_INDEX);
		}
	}
	else if (pcmd == packcmd2('D', 'A'))
	{
		if (cathasparam != 0)
		{
			switch (catparam)
			{
			case 0:
				// DATA mode OFF
				if (cat_param_setvalue(& xgdatamode, 0))
					updateboard();
				rc = 1;
				break;
			case 1:
				// DATA mode ON
				if (cat_param_setvalue(& xgdatamode, 1))
					updateboard();
				rc = 1;
				break;
			default:
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
				break;
			};
		}
		else
		{
			catmux_answer_request(CAT_DA_INDEX);
		}
	}
	// parse receieved command
	//
	else if (pcmd == packcmd2('A', 'I'))
	{
		if (cathasparam != 0)
		{
			switch (catparam)
			{
			case 0:
				aistate = 0;
				break;
			case 2:
				aistate = 1;
				catmux_answer_request(CAT_IF_INDEX);	/* следующим ответом пойдёт состоние */
				catmux_answer_request(CAT_MD_INDEX);	/* следующим ответом пойдёт состоние */
				break;
			default:
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
				break;
			}
		}
		else
		{
			catmux_answer_request(CAT_AI_INDEX);
		}
	}
	else if (pcmd == packcmd2('F', 'A'))
	{
		if (cathasparam != 0)
		{
			const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
			//const vindex_t vi = getvfoindex(bi);
			const uint_fast32_t v = catparam;
			catchangefreq(vfy32up(v, TUNE_BOTTOM, TUNE_TOP - 1, gdialfreqs [bi]), bi);
			updateboard();	/* полная перенастройка (как после смены режима) */
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_FA_INDEX);
		}
	}
	else if (pcmd == packcmd2('F', 'B'))
	{
		if (cathasparam != 0)
		{
			const uint_fast8_t bi = getbankindex_ab(1);	/* VFO B bank index */
			//const vindex_t vi = getvfoindex(bi);
			const uint_fast32_t v = catparam;
			catchangefreq(vfy32up(v, TUNE_BOTTOM, TUNE_TOP - 1, gdialfreqs [bi]), bi);
			updateboard();	/* полная перенастройка (как после смены режима) */
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_FB_INDEX);
		}
	}
	else if (pcmd == packcmd2('P', 'T'))
	{
		if (cathasparam != 0)
		{
			const uint_fast32_t v = catparam;
			// Минимальный тон телеграфа - 400 герц.
			const int_fast32_t vq = vfy32up(v, 0, 14, 6) * 5 + 40;
			if (cat_param_setvalue(& xgcwpitch10, vq))
				updateboard();
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_PT_INDEX);
		}
	}
	else if (pcmd == packcmd2('M', 'D'))
	{
		if (cathasparam != 0)
		{
			const uint_fast32_t v = catparam;

			const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
			//const vindex_t vi = getvfoindex(bi);
			const uint_fast8_t defsubmode = findkenwoodsubmode(v, gsubmode);	/* поиск по кенвудовскому номеру */
			//defsubmode = getdefaultbandsubmode(gdialfreqs [bi]);		/* режим по-умолчанию для частоты - USB или LSB */
			// todo: не очень хорошо, если locatesubmode не находит режима, она обнуляет row.
			const uint_fast8_t defcol = locatesubmode(defsubmode, & gmoderows [bi]);	/* строка/колонка для SSB. Что делать, если не нашли? */
			putmodecol(gmoderows [bi], defcol, bi);	/* внести новое значение в битовую маску */
			storebandstate(getvfoindex(bi), bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */
			updateboard();	/* полная перенастройка (как после смены режима) */

			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_MD_INDEX);
		}
	}
	else if (pcmd == packcmd2('I', 'F'))
	{
		if (cathasparam)
		{
		}
		else
		{
			catmux_answer_request(CAT_IF_INDEX);
		}
	}
#if WITHIF4DSP
	else if (pcmd == packcmd2('B', 'C'))
	{
		// Sets and reads the Beat Cancel function status.
		// Auto Notch
		catmux_answer_request(CAT_BADCOMMAND_INDEX);
	}
	else if (pcmd == packcmd2('R', 'L'))
	{
		// откуда взялось?
		catmux_answer_request(CAT_BADCOMMAND_INDEX);
	}
	else if (pcmd == packcmd2('N', 'R'))
	{
		// откуда взялось?
		if (cathasparam != 0)
		{
			const uint_fast32_t p1 = vfy32up(catparam, 0, 2, 0) != 0;	// RN0; NR1; NR2;
			if (gnoisereducts [gmode] != p1)
			{
				gnoisereducts [gmode] = p1;
				updateboard();	/* полная перенастройка (как после смены режима) */
				rc = 1;
			}
			rc = 1;
		}
		else
		{
			// NR;
			catmux_answer_request(CAT_NR_INDEX);	// nranswer()
		}
	}
	else if (pcmd == packcmd2('N', 'T'))
	{
		// Sets and reads the Notch Filter status.
		catmux_answer_request(CAT_BADCOMMAND_INDEX);
	}
	else if (pcmd == packcmd2('B', 'P'))
	{
		// Adjusts the Notch Frequency of the Manual Notch Filter.
		catmux_answer_request(CAT_BADCOMMAND_INDEX);
	}
	else if (pcmd == packcmd2('S', 'Q'))
	{
		// Squelch level set/report
		if (cathasparam != 0)
		{
			if (catpcount == 4)
			{
				//const uint_fast32_t p1 = vfy32up(catscanint(catp + 0, 1), 0, 0, 0);
				const uint_fast32_t p2 = vfy32up(catscanint(catp + 1, 3), 0, SQUELCHMAX, 0);
				if (cat_param_setvalue(& xgsquelch, p2))
				{
					updateboard();	/* полная перенастройка (как после смены режима) */
					rc = 1;
				}
			}
			else if (catpcount == 1)
			{
				const uint_fast32_t p1 = vfy32up(catscanint(catp + 0, 1), 0, 0, 0);
				cat_answerparam_map [CAT_SQ_INDEX] = p1;
				catmux_answer_request(CAT_SQ_INDEX);	// sqanswer
				rc = 1;
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
	}
	else if (pcmd == packcmd2('A', 'G'))
	{
		// AF gain level set/report
		if (cathasparam != 0)
		{
			if (catpcount == 4)
			{
				//const uint_fast32_t p1 = vfy32up(catscanint(catp + 0, 1), 0, 0, 0);
				const uint_fast32_t p2 = vfy32up(catscanint(catp + 1, 3), 0, 255, 255);
				const unsigned p2board = p2 * (BOARD_AFGAIN_MAX - BOARD_AFGAIN_MIN) / 255 + BOARD_AFGAIN_MIN;	// масштабирование кода от CAT (0..255) во внутренний диапазоны
				if (cat_param_setvalue(& xafgain1, p2board) || cat_param_setvalue(& xafgain2, p2board))
				{
					updateboard();	/* полная перенастройка (как после смены режима) */
					rc = 1;
				}
			}
			else if (catpcount == 1)
			{
				const uint_fast32_t p1 = vfy32up(catscanint(catp + 0, 1), 0, 0, 0);
				cat_answerparam_map [CAT_AG_INDEX] = p1;
				catmux_answer_request(CAT_AG_INDEX);	// aganswer
				//rc = 1;
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
	}
	else if (pcmd == packcmd2('R', 'G'))
	{
		// RF gain level set/report
		if (cathasparam != 0)
		{
			const uint_fast32_t p2 = vfy32up(catparam, 0, 255, 255);
			const unsigned p2board = p2 * (BOARD_IFGAIN_MAX - BOARD_IFGAIN_MIN) / 255 + BOARD_IFGAIN_MIN;	// масштабирование кода от CAT (0..255) во внутренний диапазон
			if (cat_param_setvalue(& xrfgain1, p2board))
			{
				updateboard();	/* полная перенастройка (как после смены режима) */
				rc = 1;
			}
		}
		else
		{
			catmux_answer_request(CAT_RG_INDEX);	// rganswer
		}
	}
#if WITHPOWERTRIM && WITHTX
	else if (pcmd == packcmd2('P', 'C'))
	{
		// May be: CG Sets and reads the Carrier Level.
		// Sets and reads the output power
		if (cathasparam != 0)
		{
			const uint_fast32_t p2 = vfy32up(catparam, 5, 100, 100);
			// Нормирование Значений Kenwook CAT к диапазону WITHPOWERTRIMMIN..WITHPOWERTRIMMAX
			const int_fast32_t v = (p2 - 5) * (WITHPOWERTRIMMAX - WITHPOWERTRIMMIN) / 95 + WITHPOWERTRIMMIN;
			if (cat_param_setvalue(& xgnormalpower, v))
			{
				updateboard();	/* полная перенастройка (как после смены режима) */
				rc = 1;
			}
		}
		else
		{
			catmux_answer_request(CAT_PC_INDEX);	// pcanswer
		}
	}
#endif /* WITHPOWERTRIM && WITHTX */
#endif /* WITHIF4DSP */
	else if (pcmd == packcmd2('V', 'V'))
	{
		if (cathasparam == 0)
		{
			// Performs the VFO copy (A=B) function.
			cat_click_b_from_a();
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}

	}
	else if (pcmd == packcmd2('S', 'P'))
	{
		if (cathasparam != 0)
		{
			if (catpcount == 1)
			{
				catchangesplit(catp [0] == '1', 0);
			}
			else if (catpcount == 3)
			{
				const int_fast8_t sign = 0 - (catp [1] == '1');	// P2: 0: plus direction
				catchangesplit(catp [0] == '1', sign * (catp [2] - '0'));
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_SP_INDEX);	// spanswer()
		}
	}
	else if (pcmd == packcmd2('F', 'R'))
	{
		if (cathasparam != 0)
		{
			// gvfosplit: At index 0: RX VFO A or B, at index 1: TX VFO A or B
			switch (catparam)
			{
			case 0:
				// Set VFO A to simplex state
				gvfosplit [0] = 0;
				break;
			case 1:
				// Set VFO B to simplex state
				gvfosplit [0] = 1;
				break;
			case 2:
				// Set VFO B to Memory Channel
				break;
			default:
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
				break;
			}
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_FR_INDEX);
		}
	}
	else if (pcmd == packcmd2('F', 'T'))
	{
		if (cathasparam != 0)
		{
			// gvfosplit: At index 0: RX VFO A or B, at index 1: TX VFO A or B
			switch (catparam)
			{
			case 0:
				// Set VFO A to split state
				gvfosplit [1] = 0;
				break;
			case 1:
				// Set VFO B to split state
				gvfosplit [1] = 1;
				break;
			default:
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
				break;
			}
			rc = 1;
		}
		else
		{
			catmux_answer_request(CAT_FT_INDEX);
		}
	}
	else if (pcmd == packcmd2('R', 'A'))
	{
		// Attenuator status set/query
		if (cathasparam /* && (catparam == 0 || catparam == 1) */)
		{
			const uint_fast32_t vgatt = vfy32up(catparam, 0, ATTMODE_COUNT - 1, 0);	/* 0..1 */;	// one step or fully attenuated
			if (cat_param_setvalue(& xgatt, vgatt))
				updateboard();	/* полная перенастройка (как после смены режима) */
			catmux_answer_request(CAT_RA_INDEX);
			rc = 1;
		}
		else
		{
			// read attenuator state
			catmux_answer_request(CAT_RA_INDEX);
		}
	}
	else if (pcmd == packcmd2('P', 'A'))
	{
		// Preamplifier status set/query
		if (cathasparam /* && (catparam == 0 || catparam == 1) */)
		{
#if ! WITHONEATTONEAMP
			const uint_fast32_t paval = vfy32up(catparam, 0, PREAMPMODE_COUNT - 1, 0);	/* 0..1 */;	// one step or fully attenuated
			if (cat_param_setvalue(& xgpamp, paval))
				updateboard();	/* полная перенастройка (как после смены режима) */
#endif /* ! WITHONEATTONEAMP */
			catmux_answer_request(CAT_PA_INDEX);
			rc = 1;
		}
		else
		{
			// read preamplifier state
			catmux_answer_request(CAT_PA_INDEX);
		}
	}
	else if (pcmd == packcmd2('R', 'C'))
	{
		// Clears the RIT/XIT frequency.
		switch (param_val(& xgsplitmode))
		{
		case VFOMODES_RIT:
		case VFOMODES_XIT:
			if (cat_param_setvalue(& xgsplitmode, VFOMODES_OFF))
			{
				rc = 1;
				updateboard();	/* полная перенастройка (как после смены режима) */
			}
			break;
		default:
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
			break;
		}
	}
	else if (pcmd == packcmd2('R', 'D'))
	{
		// Sets and reads the RIT/XIT frequency Up/ Down. Also sets and reads the scan speed in Scan mode.
		if (catpcount == 5)
		{
			const int_fast32_t p1 = catscanint(catp + 0, 4);	// P1: 0000 ~ 9999: Frequency (in Hz) - опечатка 9999
			const int_fast32_t p2 = catscanint(catp + 4, 1);	// P2: 1 ~ 9: Scan speed
			const int_fast32_t delta = - vfy32up(p1, 0, RITXITDELTA, 0);
			if (param_setvalue(& xgritxitoffset, delta))
				updateboard();	/* полная перенастройка (как после смены режима) */
		}
		else if (catpcount == 0)
		{
			catmux_answer_request(CAT_RD_INDEX);
		}
		rc = 1;
	}
	else if (pcmd == packcmd2('R', 'U'))
	{
		// Sets and reads the RIT/XIT frequency Up/ Down. Also sets and reads the scan speed in Scan mode.
		if (catpcount == 5)
		{
			const int_fast32_t p1 = catscanint(catp + 0, 4);	// P1: 0000 ~ 9999: Frequency (in Hz) - опечатка 9999
			const int_fast32_t p2 = catscanint(catp + 4, 1);	// P2: 1 ~ 9: Scan speed
			const int_fast32_t delta = + vfy32up(p1, 0, RITXITDELTA, 0);
			if (param_setvalue(& xgritxitoffset, delta))
				updateboard();	/* полная перенастройка (как после смены режима) */
		}
		else if (catpcount == 0)
		{
			catmux_answer_request(CAT_RU_INDEX);
		}
		rc = 1;
	}
	else if (pcmd == packcmd2('R', 'T'))
	{
		// Sets and reads the RIT function status.
		if (catpcount == 1)
		{
			const int_fast32_t p1 = catscanint(catp + 0, 1);	// P1: 0: RIT OFF, 1: RIT ON
			if (cat_param_setvalue(& xgsplitmode, p1 ? VFOMODES_RIT : VFOMODES_OFF))
			{
				rc = 1;
				updateboard();	/* полная перенастройка (как после смены режима) */
			}
		}
		else if (catpcount == 0)
		{
			catmux_answer_request(CAT_RT_INDEX);
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
		rc = 1;
	}
	else if (pcmd == packcmd2('X', 'T'))
	{
		// Sets and reads the XIT function status.
		if (catpcount == 1)
		{
			const int_fast32_t p1 = catscanint(catp + 0, 1);	// P1: 0: RIT OFF, 1: RIT ON
			if (cat_param_setvalue(& xgsplitmode, p1 ? VFOMODES_XIT : VFOMODES_OFF))
			{
				rc = 1;
				updateboard();	/* полная перенастройка (как после смены режима) */
			}
		}
		else if (catpcount == 0)
		{
			catmux_answer_request(CAT_XT_INDEX);
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
		rc = 1;
	}
#if WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX
	else if (pcmd == packcmd2('A', 'N'))
	{
		// ant1=1, ant2=2
		// antenna selection set/query
		if (cathasparam)
		{
			if (catpcount == 3)
			{
				int changed = 0;
				const uint_fast8_t p1 = catscanint(catp + 0, 1);	// 1 - ANT1, 2 - ANT2, 9 - NO CHANGE
				const uint_fast8_t p2 = catscanint(catp + 1, 1);	// 0: RX ANT is not used, 1: RX ANT is used, 9 - NO CHANGE
				const uint_fast8_t p3 = catscanint(catp + 2, 1);	// 0: Drive Out OFF, 1: Drive Out ON, 9: No change
				if (p1 != 9)
				{
	#if WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT
					const int_fast32_t ant = vfy32up(p1, 1, ANTMODE_COUNT, 1) - 1;	/* 0..1 */;	// one step or fully attenuated
					changed |= cat_param_setvalue(& xgantenna, ant);
	#endif /* WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT */
				}
				if (p2 != 9)
				{
	#if WITHANTSELECTRX || WITHANTSELECT1RX
					changed |= cat_param_setvalue(& xgrxantenna, p2 == 1);
	#endif /* WITHANTSELECTRX || WITHANTSELECT1RX */
				}
				if (p3 != 9)
				{
	#if WITHTX
					gtxgate = p3 == 1;
					changed = 1;
	#endif /* WITHTX */

				}
				// изменение частоты вызывает обязательное чтение новых настроек тюнера
				// и выбраных антенн
				if (changed)
				{
					const uint_fast8_t bandset_no_check = 0;
					const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
					const uint_fast32_t freq = gdialfreqs [bi];
					const uint_fast8_t b = getfreqband(freq, bandset_no_check);
					const uint_fast8_t ant = geteffantenna(freq);
				#if WITHAUTOTUNER
					loadtuner(b, ant);
				#endif /* WITHAUTOTUNER */
					updateboard();	/* полная перенастройка (как после смены режима) */

				}
				catmux_answer_request(CAT_AN_INDEX);
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
			rc = 1;
		}
		else
		{
			// read antenna selection
			catmux_answer_request(CAT_AN_INDEX);
		}
	}
#endif /* WITHANTSELECT || WITHANTSELECTRX || WITHANTSELECT1RX */
	else if (pcmd == packcmd2('P', 'S'))
	{
		if (cathasparam)
		{
			// set param
			//catmux_answer_request(CAT_PS_INDEX);
		}
		else
		{
			// read state
			catmux_answer_request(CAT_PS_INDEX);
		}
	}
	else if (pcmd == packcmd2('S', 'M'))
	{
		// The SM command reads the S-meter during reception and the RF (power) meter during transmission.
		if (cathasparam && catparam == 0)
		{
			catmux_answer_request(CAT_SM0_INDEX);
		}
		else if (cathasparam && catparam == 9)
		{
			catmux_answer_request(CAT_SM9_INDEX);
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
	}
//	else if (pcmd == packcmd2('U', 'P'))
//	{
//		if (cathasparam)
//		{
//#if WITHENCODER
//			const int steps = vfy32up(catparam, 0, 99, 1);	/* 00 .. 99 */
//			encoder_pushback(& encoder1, steps * param_val(& xgenc1div));
//#endif /* WITHENCODER */
//		}
//	}
//	else if (pcmd == packcmd2('D', 'N'))
//	{
//		if (cathasparam)
//		{
//#if WITHENCODER
//			const int steps = vfy32up(catparam, 0, 99, 1);	/* 00 .. 99 */
//			encoder_pushback(& encoder1, 0 - steps * param_val(& xgenc1div));
//#endif /* WITHENCODER */
//		}
//	}
#if 0
	else if (pcmd == packcmd2('E', 'X'))
	{
		if (cathasparam)
		{
			switch (cathasparam)
			{
			case 58:
				// EX0058xxx; управление SPLIT
				break;
			}
		}
	}
#endif
#if WITHTX
	else if (pcmd == packcmd2('T', 'X'))
	{
		if (cathasparam != 0)
		{
			const uint_fast32_t v = catparam;	/* 0 - send, 1 - data send, 2 - TX TUNE */
			switch (v)
			{
			case 0:
				txreq_mox(& txreqst0);
				break;
			case 1:
				txreq_txdata(& txreqst0);
				break;
			case 2:
				txreq_txtone(& txreqst0);
				break;
			}
			// В переходе на передачу может быть отказано - ответ идёт в updateboard
//			if (aistate != 0)
//				catmux_answer_request(CAT_TX_INDEX);	// ignore main/sub rx selection (0 - main. 1 - sub);
		}
		else
		{
			// В переходе на передачу может быть отказано - ответ идёт в updateboard
			txreq_mox(& txreqst0);
//			if (aistate != 0)
//				catmux_answer_request(CAT_TX_INDEX);
		}
	}
	else if (pcmd == packcmd2('R', 'X'))
	{
		//	P1
		//		 0:  RX-AT THRU
		//		 1:  RX-AT IN
		//	P2
		//		 0:  TX-AT THRU
		//		 1:  TX-AT IN
		//	P3
		//		 0:  Stop Tuning (Set)/ Tuning is stopped (Answer)

		if (cathasparam != 0)
		{
			txreq_rx(& txreqst0, NULL);
			// ответ идёт в updateboard
//			if (aistate != 0)
//				catmux_answer_request(CAT_RX_INDEX);	// POSSIBLE: ignore main/sub rx selection (0 - main. 1 - sub);
		}
		else
		{
			// ответ идёт в updateboard
			txreq_rx(& txreqst0, NULL);
//			if (aistate != 0)
//				catmux_answer_request(CAT_RX_INDEX);
		}
	}
#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)
	else if (pcmd == packcmd2('R', 'M'))
	{
		// Get SWR, COMP or ALC- meter information
		if (cathasparam != 0)
		{
			switch (catparam)
			{
			case 1:	// SWR
			case 2: // COMP
			case 3: // ALC
				rmstate = catparam;
				break;
			default:
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
				break;
			}
		}
		else
		{
			switch (rmstate)
			{
			default:
			case 1:
				catmux_answer_request(CAT_RM1_INDEX);	// SWR
				break;
			case 2:
				catmux_answer_request(CAT_RM2_INDEX);	// COMP
				break;
			case 3:
				catmux_answer_request(CAT_RM3_INDEX);	// ALC
				break;
			}
		}
	}
#endif /*  WITHTX && WITHSWRMTR */
#if WITHTX && WITHAUTOTUNER
	else if (pcmd == packcmd2('A', 'C'))
	{
		if (cathasparam != 0)
		{
			if (catpcount == 3)
			{
				const uint_fast32_t p1 = !! catscanint(catp + 0, 1);
				const uint_fast32_t p2 = !! catscanint(catp + 1, 1);
				const uint_fast32_t p3 = !! catscanint(catp + 2, 1);
//				catautotuner_p1 = p1;
//				catautotuner_p2 = p2;
//				catautotuner_p3 = p3;

				const uint_fast8_t bandset_no_check = 0;
				const uint_fast8_t bi = getbankindex_tx(1);
				const uint_fast8_t b = getfreqband(gdialfreqs [bi], bandset_no_check);
			    const uint_fast8_t ant = geteffantenna(gdialfreqs [bi]);

				tunerwork = p1 || p2;

				txreq_reqautotune(& txreqst0, !! p3);

				storetuner(b, ant);	// умышленно оставлено тут - остальные CAT-команды не модифицируют запомненную конфигурацию
				updateboard();	/* полная перенастройка (как после смены режима) */
				rc = 1;
				catmux_answer_request(CAT_AC_INDEX);
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
		}
		else
		{
			catmux_answer_request(CAT_AC_INDEX);
		}
	}
#endif /* WITHTX && WITHAUTOTUNER */
#endif /*  WITHTX */
	else if (pcmd == packcmd2('F', 'W'))
	{
		// filter width
		if (cathasparam != 0)
		{
			// Ширина полосы пропускания фильтра на приёме в герцах
			const uint_fast32_t width = vfy32up(catparam, 0, 9999, 3100);
//			const uint_fast8_t i = findfilter(gmode, gfi, width);	/* поиск фильтра, допустимого для данного режима */
//			gfi = getsuitablerx(gmode, i); /* при переключении через CAT сохранения в NVRAM не производится */
			updateboard();	/* полная перенастройка (как после смены режима) */
		}
		else
		{
			catmux_answer_request(CAT_FW_INDEX);
		}
	}
#if WITHELKEY
	else if (pcmd == packcmd2('K', 'S'))
	{
		// keyer speed
		if (cathasparam != 0)
		{
			// Скорость передачи от 10 до 60 WPM (в TS-590 от 4 до 60).
			const uint_fast32_t p1 = vfy32up(catparam, CWWPMMIN, CWWPMMAX, 20);
			if (cat_param_setvalue(& xgelkeywpm, p1))
			{
				updateboard();	/* полная перенастройка (как после смены режима) */
			}
		}
		else
		{
			catmux_answer_request(CAT_KS_INDEX);
		}
	}
#endif	/* WITHELKEY */
#if WITHIF4DSP
	else if (pcmd == packcmd2('Z', 'Y'))
	{
		if (cathasparam != 0)
		{
			if (catpcount == 4)
			{
				// Format: ZYmSLL
				const uint_fast32_t v = catp [0] - '0';
				const uint_fast8_t submode = findkenwoodsubmode(v, UINT8_MAX);	/* поиск по кенвудовскому номеру */
				if (submode == UINT8_MAX)
				{
					catmux_answer_request(CAT_BADCOMMAND_INDEX);
				}
				else
				{
					const uint_fast8_t mode = submodes [submode].mode;
					gnoisereducts [mode] = vfy32up(catscanint(catp + 1, 1), 0, 1, 0);
					if (cat_param_setvalue(& xgnoisereductvl, vfy32up(catscanint(catp + 2, 2), 0, NRLEVELMAX, gnoisereductvl)))
					{
						updateboard();	/* полная перенастройка (как после смены режима) */
						rc = 1;
					}
				}
			}
			else if (catpcount == 1)
			{
				/* report about NR state for specified submode and global level */
				const uint_fast32_t v = catp [0] - '0';
				cat_answerparam_map [CAT_ZY_INDEX] = v;
				catmux_answer_request(CAT_ZY_INDEX);	// zyanswer
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
	}
	else if (pcmd == packcmd2('Z', 'Z'))
	{
		if (cathasparam != 0)
		{
			if (catpcount == 12)
			{
				// Format: ZZmLLLLUUUUSSS
				const uint_fast32_t v = catp [0] - '0';
				const uint_fast8_t submode = findkenwoodsubmode(v, UINT8_MAX);	/* поиск по кенвудовскому номеру */
				if (submode == UINT8_MAX)
				{
					catmux_answer_request(CAT_BADCOMMAND_INDEX);
				}
				else
				{
					const struct modetempl * const pmodet = getmodetempl(submode);
					//ZZmLLLLUUUUSSSS
					const uint_fast8_t bwseti = pmodet->bwsetis [0];	// индекс банка полос пропускания для данного режима на приеме
					const uint_fast8_t pos = bwsetpos [bwseti];
					bwprop_t * const p = bwsetsc [bwseti].prop [pos];
					p->left10_width10 = vfy32up(catscanint(catp + 1, 4), p->limits->left10_width10_low,p->limits->left10_width10_high, p->left10_width10);
					p->right100 = vfy32up(catscanint(catp + 5, 4), p->limits->right100_low, p->limits->right100_high, p->right100);
					if (p->type == BWSET_PAIR)
						p->afresponce = vfy32up(catscanint(catp + 9, 3), AFRESPONCEMIN, AFRESPONCEMAX, p->afresponce);
					updateboard();	/* полная перенастройка (как после смены режима) */
					rc = 1;
				}
			}
			else if (catpcount == 1)
			{
				const uint_fast32_t v = catp [0] - '0';
				cat_answerparam_map [CAT_ZZ_INDEX] = v;
				catmux_answer_request(CAT_ZZ_INDEX);	// zzanswer
			}
			else
			{
				catmux_answer_request(CAT_BADCOMMAND_INDEX);
			}
		}
		else
		{
			catmux_answer_request(CAT_BADCOMMAND_INDEX);
		}
	}
#endif
	else
	{
		// нераспознанная команда - ожидание следующей.
		catmux_answer_request(CAT_BADCOMMAND_INDEX);
	}

#endif // WITHCAT
	return rc;
}

#endif	/* WITHCAT */


#if WITHCAT

// user-mode function
static void cat_dpc_func(void * ctx)
{
	if (cat_getstateout() == CATSTATEO_SENDREADY)
	{
		catmux_answer_forming();
	}
}


// High level cat initialize
static void cat_initialize(void)
{
	static dpcobj_t cat_dpc;

	dpcobj_initialize(& cat_dpc, cat_dpc_func, NULL, "cat_dpc");
	board_dpc_addentry(& cat_dpc, board_dpc_coreid());

	ticker_timeout_init(& cat_ticker, CATYAESU_TIMEOUT, catmux_cattimeout_cb, NULL, "cat_timeout");	// Конец тайм-аута
	ticker_add(& cat_ticker);
}
#endif /* WITHCAT */

#if WITHELKEY


#if WITHBEACON

static uint_fast8_t beacon_state;
static uint_fast8_t beacon_pause;
static uint_fast8_t beacon_index;
static char beacon_text [] = "V";

enum
{
	BEACONST_INITIALIZE,
	BEACON_PAUSE,
	BEACON_TEXT,
	//
	BEACON_COUNT
};

static void beacon_initialize(void)
{
	beacon_state = BEACONST_INITIALIZE;
}

static void beacon_states(void)
{
	switch (beacon_state)
	{
	case BEACONST_INITIALIZE:
		break;
	case BEACON_PAUSE:
		break;
	case BEACON_TEXT:
		break;
	}
}

// вызывается из user mode
uint_fast8_t beacon_get_ptt(void)
{
	return beacon_text [beacon_index] != '\0';
}


#endif /* WITHBEACON */

/* вызывается из обработчика прерываний */
/* Получить следующий символ для передачи (только верхний регистр) */
static char beacon_getnextcw(void)
{
#if WITHBEACON
	char c = beacon_text [beacon_index];

	if (c == '\0')
		beacon_index = 0;
	else
		++ beacon_index;

	return c;
#elif WITHELKEY && WITHTX
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& lockcwmsg, & oldIrql, ELKEY_IRQL);
	if (usersend != NULL && * usersend != '\0')
	{
		const char c = * usersend ++;
		IRQLSPIN_UNLOCK(& lockcwmsg, oldIrql);
		return (unsigned char) c;
	}
	IRQLSPIN_UNLOCK(& lockcwmsg, oldIrql);
	return '\0';
#else /* WITHBEACON */
	return '\0';
#endif /* WITHBEACON */
}

// Получение символа для передачи (только верхний регистр)
uint_fast8_t elkey_getnextcw(void)
{
#if WITHCAT
	const uint_fast8_t chcat = catmux_getnextcw();
	const uint_fast8_t ch = (chcat != '\0') ? chcat : beacon_getnextcw();
	return ch;
#else
	return beacon_getnextcw();
#endif /* WITHCAT*/
}

#endif /* WITHELKEY */

#if ! WITHISBOOTLOADER
// User-mode function.
// Called once per second
static void dpc_1s_timer_fn(void * arg)
{
#if WITHWAVPLAYER || WITHSENDWAV
		if (gloopmsg > 0)
		{
			if (++ loopticks >= gloopsec)
			{
				loopticks = 0;
				playhandler(gloopmsg);
			}
		}
#endif /* WITHWAVPLAYER || WITHSENDWAV */
#if WITHLCDBACKLIGHT || WITHKBDBACKLIGHT
		{
			const int_fast32_t dimmtime = param_val(& xgdimmtime);
			if (dimmtime == 0)
			{
				// Функция выключена
				if (dimmstate != 0)
				{
					dimmstate = 0;
					dimmstatechanged = 1;		// запрос на обновление состояния аппаратуры из user mode программы
				}
				dimmcount = 0;
			}
			else if (dimmstate == 0)		// ещё не выключили
			{
				if (++ dimmcount >= dimmtime)
				{
					dimmstate = 1;
					dimmstatechanged = 1;		// запрос на обновление состояния аппаратуры из user mode программы
				}
			}
		}
#endif /* WITHLCDBACKLIGHT || WITHKBDBACKLIGHT */
#if WITHFANTIMER
		if (0)
		{

		}
	#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
		else if (gfanpatempflag)
		{
			// Вентилятор включается только по датчику температуры
			const int_fast16_t tempv = hamradio_get_PAtemp_value();	// Градусы в десятых долях
			const int_fast16_t tempon = ulmax16(gfanpaontemp, gfanpaofftemp) * 10;
			const int_fast16_t tempoff = ulmin16(gfanpaontemp, gfanpaofftemp) * 10;
			if (tempv == INT16_MAX)
			{
				// термодатчик не подключен
				fanpaflag = 0;	// включаем
				fanpaflagch = 1;
			}
			else if (fanpaflag)
			{
				// выключено
				if (tempv >= tempon)
				{
					fanpaflag = 0;	// включаем
					fanpaflagch = 1;
				}
			}
			else
			{
				// включено
				if (tempv <= tempoff)
				{
					fanpaflag = 1;	// выключаем
					fanpaflagch = 1;
				}
			}
			fanpacount = gfanpatime;		/* счётчик времени неактивности - не требуется включаться */
		}
	#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */
		else
		{
			// Вентилятор включаерся по таймеру
			if (gtx != 0 || gfanpatime == 0)
			{
				if (fanpaflag != 0)
				{
					fanpaflag = 0;
					fanpaflagch = 1;
				}
				fanpacount = 0;		/* счётчик времени неактивности  - еще надо будет работать */
			}
			else if (fanpaflag == 0)		// ещё не выключили
			{
				if (++ fanpacount >= gfanpatime)
				{
					fanpaflag = 1;
					fanpaflagch = 1;		// запрос на обновление состояния аппаратуры из user mode программы
				}
			}
		}
#endif /* WITHFANTIMER */
#if WITHTX
	/* обработка таймера ограничения времени передачи */
	if (gtx)
	{
		const uint_fast16_t txtot = param_val(& xgtxtot);
		gtxtimer = (txtot && gtxtimer < txtot) ? (gtxtimer + 1) : gtxtimer;
	}
	else
	{
		gtxtimer = 0;
	}
#endif /* WITHTX */
#if WITHSLEEPTIMER
		if (gpoweronhold)
		{
			if (param_val(& xgsleeptime) == 0)
			{
				// Функция выключена
				if (sleepstate != 0)
				{
					sleepstate = 0;
					sleepstatechanged = 1;		// запрос на обновление состояния аппаратуры из user mode программы
				}
				sleepcount = 0;
			}
			else if (sleepstate == 0)		// ещё не выключили
			{
				if (++ sleepcount >= param_val(& xgsleeptime) * 60)
				{
					sleepstate = 1;
					sleepstatechanged = 1;		// запрос на обновление состояния аппаратуры из user mode программы
				}
			}
		}
#endif /* WITHSLEEPTIMER */

#if 0 && CPUSTYLE_XC7Z
	hamradio_set_freq(hamradio_get_freq_rx() + 1);
#endif /* CPUSTYLE_XC7Z */

	gui_update();
#if WITHTOUCHGUI || WITHLVGL
	//gui_gnssupdate();
#endif /*WITHTOUCHGUI || WITHLVGL*/

#if defined (GET_CPU_TEMPERATURE) && ! WITHTOUCHGUI && 0
	uint8_t c = GET_CPU_TEMPERATURE();
	PRINTF(PSTR("CPU temp: %dC\n"), c);
#endif

	nvram_sync();

#if WITHCAT
	if (aistate != 0)
	{
		catmux_answer_request(CAT_SM0_INDEX);
#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)
		catmux_answer_request(CAT_RM1_INDEX);
		catmux_answer_request(CAT_RM2_INDEX);
		catmux_answer_request(CAT_RM3_INDEX);
#endif
	}
#endif /* WITHCAT */
}


#if WITHTX && (WITHSWRMTR || WITHSHOWSWRPWR)
// swr10 = 0..30 for swr 1..4
uint_fast16_t get_swr(uint_fast16_t swr_fullscale)
{
	uint_fast16_t swr10; 		// swr10 = 0..30 for swr 1..4
	adcvalholder_t forward, reflected;

	forward = board_getswrpair_filtered(& reflected, swrcalibr);

								// рассчитанное  значение
	if (forward < minforward)
		swr10 = 0;				// SWR=1
	else if (forward <= reflected)
		swr10 = swr_fullscale;		// SWR is infinite
	else
		swr10 = (forward + reflected) * SWRMIN / (forward - reflected) - SWRMIN;
	return swr10;
}

#else

uint_fast16_t get_swr(uint_fast16_t swr_fullscale)
{
	return 0;
}
#endif /* WITHTX */

#endif /* ! WITHISBOOTLOADER */

static uint_fast32_t ipow10(uint_fast8_t v)
{
	uint_fast32_t r = 1;
	while (v --)
		r *= 10;
	return r;
}

#if WITHMENU

const struct paramdefdef * const * getbwmenu_cw(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xfltbw_cwwide,
		//& xfltbw_cwnarrow,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getbwmenu_ssb(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xgssbwide_high,
		& xgssbwide_low,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getbwmenu_am(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xgamwide_high,
		& xgamwide_low,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getbwmenu_digi(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xgdigiwide_high,
		& xgdigiwide_low,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getbwmenu_nfm(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getbwmenu_wfm(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

////////////


const struct paramdefdef * const * getmiddlemenu_cw(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
	#if WITHELKEY
		//& xgelkeywpm,
	#endif /* WITHELKEY */
	#if WITHIF4DSP
		//& xfltbw_cwnarrow,
		& xgsquareness10,
		//& xfltsofter_cwnarrow,
	#endif /* WITHIF4DSP */
		//& xgcwpitch10,
	#if WITHTX && WITHELKEY
		& xgbkinenable,
	#endif /* WITHTX && WITHELKEY */
	#if WITHUSEDUALWATCH
		& xdwatchmode,
	#endif /* WITHUSEDUALWATCH */
	#if WITHSPECTRUMWF
		& xgbottomdb,
		#if BOARD_FFTZOOM_POW2MAX > 0
			& xgzoomxpow2,
		#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	#endif /* WITHSPECTRUMWF */
	#if WITHTX && WITHPOWERTRIM
		& xgnormalpower,
	#endif /* WITHTX && WITHPOWERTRIM */
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getmiddlemenu_ssb(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
	#if WITHTX && WITHAFCODEC1HAVEPROC
		& xgmikeequalizer,
		& xgmikehcompressor,
	#endif /* WITHTX && WITHAFCODEC1HAVEPROC */
	#if WITHUSEDUALWATCH
		& xdwatchmode,
	#endif /* WITHUSEDUALWATCH */
	#if WITHIF4DSP
		& xgnoisereduct,
	#endif /* WITHIF4DSP */
	#if WITHNOTCHONOFF || WITHNOTCHFREQ
		& xgnotch,
	#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */
	#if WITHSPECTRUMWF
		& xgbottomdb,
		#if BOARD_FFTZOOM_POW2MAX > 0
			& xgzoomxpow2,
		#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	#endif /* WITHSPECTRUMWF */
	#if WITHTX && WITHPOWERTRIM
		& xgnormalpower,
	#endif /* WITHTX && WITHPOWERTRIM */
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getmiddlemenu_am(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
	#if WITHTX && WITHAFCODEC1HAVEPROC
		& xgmikeequalizer,
	#endif /* WITHTX && WITHAFCODEC1HAVEPROC */
	#if WITHSPECTRUMWF && BOARD_FFTZOOM_POW2MAX > 0
		& xgzoomxpow2,
	#endif /* WITHSPECTRUMWF && BOARD_FFTZOOM_POW2MAX > 0 */
	#if WITHIF4DSP
		& xgnoisereduct,
	#endif /* WITHIF4DSP */
	#if WITHSPECTRUMWF
		& xgbottomdb,
		#if BOARD_FFTZOOM_POW2MAX > 0
			& xgzoomxpow2,
		#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	#endif /* WITHSPECTRUMWF */
	#if WITHTX && WITHPOWERTRIM
		& xgnormalpower,
	#endif /* WITHTX && WITHPOWERTRIM */
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getmiddlemenu_digi(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
	#if WITHSPECTRUMWF
		& xgbottomdb,
		#if BOARD_FFTZOOM_POW2MAX > 0
			& xgzoomxpow2,
		#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	#endif /* WITHSPECTRUMWF */
	#if WITHTX && WITHPOWERTRIM
		& xgnormalpower,
	#endif /* WITHTX && WITHPOWERTRIM */
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getmiddlemenu_nfm(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
	#if WITHSUBTONES && WITHIF4DSP
		& xgsubtoneirx,
		& xgsubtoneitx,
	#endif /* WITHSUBTONES && WITHIF4DSP */
	#if WITHTX && WITHAFCODEC1HAVEPROC
		& xgmikeequalizer,
	#endif /* WITHTX && WITHAFCODEC1HAVEPROC */
	#if WITHIF4DSP
		& xgnoisereduct,
		& xgsquelchNFM,
	#endif /* WITHIF4DSP */
	#if WITHTX
		& xgnfmdeviation,
	#endif /* WITHTX */
	#if WITHSPECTRUMWF
		& xgbottomdb,
		#if BOARD_FFTZOOM_POW2MAX > 0
			& xgzoomxpow2,
		#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	#endif /* WITHSPECTRUMWF */
	#if WITHTX && WITHPOWERTRIM
		//& xgnormalpower,
	#endif /* WITHTX && WITHPOWERTRIM */
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

const struct paramdefdef * const * getmiddlemenu_wfm(unsigned * nitems)
{
	static const struct paramdefdef * const middlemenu [] =
	{
		& xgcwpitch10,
	#if WITHIF4DSP
		& xgnoisereduct,
	#endif /* WITHIF4DSP */
	#if WITHSPECTRUMWF
		& xgbottomdb,
		#if BOARD_FFTZOOM_POW2MAX > 0
			& xgzoomxpow2,
		#endif /* BOARD_FFTZOOM_POW2MAX > 0 */
	#endif /* WITHSPECTRUMWF */
	#if WITHTX && WITHPOWERTRIM
		& xgnormalpower,
	#endif /* WITHTX && WITHPOWERTRIM */
	};

	* nitems = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

static const struct paramdefdef * getmiddlemenu(uint_fast8_t section, uint_fast8_t * active)
{
	unsigned nitems;
	const uint_fast8_t bi = getbankindex_ab(0);	/* VFO A bank index */
	const uint_fast8_t submode = getsubmode(bi);
	const uint_fast8_t mode = submodes [submode].mode;
	const struct paramdefdef * const * mpd = mdt [mode].middlemenu(& nitems);
	const unsigned apos = gmiddlepos [mode];
	if (section >= nitems)
	{
		* active = 0;
		return & xgdummy;
	}
	* active = (section == apos);
	return mpd [section];
}

const char * hamradio_midlabel5(uint_fast8_t section, uint_fast8_t * active)
{
	const struct paramdefdef * pd = getmiddlemenu(section, active);
	static char buff [32];
	local_snprintf_P(buff, ARRAY_SIZE(buff), "%s", pd->qlabel);
	return buff;
}

const char * hamradio_midvalue5(uint_fast8_t section, uint_fast8_t * active)
{
	const struct paramdefdef * pd = getmiddlemenu(section, active);
	static char buff [32];
	ASSERT(pd);
	int n = param_format(pd, buff, ARRAY_SIZE(buff), param_val(pd));
	return buff;
}


///

static const struct menudef menutable0 [] =
{
#include "menu.h"
};

struct menudesc
{
	const struct menudef * menutable;
	uint16_t menusize;
	nvramaddress_t groupbase;
};

static const struct menudesc mdsc0 =
{
	menutable0,
	ARRAY_SIZE(menutable0),
	OFFSETOF(struct nvmap, ggroup0),		/* последняя группа меню, с которой работали */
};

static uint_fast8_t ginmenu0;
static const struct menudef * gmp0 = menutable0;

static nvramaddress_t gposnvram = MENUNONVRAM;	// место в мамяти с позицией в текущей группе
static const struct menudef * gmpgroup = menutable0;
static uint_fast8_t gmenulevel;	// 0 - groups, 1 - inside group
static uint_fast16_t gmenufirstitem [2] = { 0, 1 };
static uint_fast16_t gmenulastitem [2] = { ARRAY_SIZE(menutable0) - 1, ARRAY_SIZE(menutable0) - 1 };

static void setinmenu(uint_fast8_t inmenu, const struct menudef * mp)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);

	ginmenu0 = inmenu;
	gmp0 = mp;

	IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
}

static uint_fast8_t getinmenu(const struct menudef * * mp)
{
	uint_fast8_t f;
	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);

	f = ginmenu0;
	* mp = gmp0;

	IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);

	return f;
}

/* Загрузка значений из NVRAM в переменные программы.
   Значением по умолчанию является то, на которое
   переменная инициализированна при запуске программы.
   Не восстанавливаем "массивы"
   see also loadsavedstate().
   */
static void
param_loadarrays(unsigned bi)
{
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t i;

	for (i = 0; i < pmd->menusize; ++ i)
	{
		const struct menudef * const mp = & pmd->menutable [i];
		const struct paramdefdef * const pd = mp->pd;
		if (ismenukinddp(pd, ITEM_VALUE) && ! ismenukinddp(pd, ITEM_NOINITNVRAM))
		{
			unsigned sel;
			unsigned nvalues;
			pd->qselector(& nvalues, bi);	// смещение к адресу в NVRAM и их количество
			if (pd->qnvram == MENUNONVRAM)
				continue;
			for (sel = 0; sel < nvalues; ++ sel)
			{
				const uint_fast16_t bottom = pd->qbottom;
				const uint_fast16_t upper = pd->qupper;
				const nvramaddress_t nvram = pd->qnvramoffs(pd->qnvram, sel, bi);
				const ptrdiff_t offs = pd->valoffs(sel);
				uint16_t * const pv16 = pd->apval16 ? pd->apval16 + offs : NULL;
				uint8_t * const pv8 = pd->apval8 ? pd->apval8 + offs : NULL;
				if (pv16 != NULL)
				{
					* pv16 = loadvfy16up(nvram, bottom, upper, * pv16);
					//PRINTF("param_loadarrays: %s: * pv16=%u\n", pd->qlabel, (unsigned) * pv16);
				}
				else if (pv8 != NULL)
				{
					* pv8 = loadvfy8up(nvram, bottom, upper, * pv8);
					//PRINTF("param_loadarrays: %s: * pv8=%u\n", pd->qlabel, (unsigned) * pv8);
				}
			}
		}
	}
}



#if WITHMENU
//+++ menu support

// название редактируемого параметра
// если группа - ничего не отображаем
static void display2_menu_lblng_pix(const gxdrawb_t * db, uint_fast16_t x0pix, uint_fast16_t y0pix, const struct menudef * mp, uint_fast16_t xspanpix, uint_fast16_t yspanpix, const char * (* getlabel)(const struct paramdefdef * pd), const gxstyle_t * dbstyle)
{
	multimenuwnd_t window;

	display2_getmultimenu(& window);
	if (ismenukinddp(mp->pd, ITEM_VALUE) == 0)
		return;
	display_text_pix(db, x0pix, y0pix, getlabel(mp->pd), xspanpix, yspanpix, dbstyle);
}

// группа, в которой находится редактируемый параметр
static void display2_menu_group_pix(const gxdrawb_t * db, uint_fast16_t x0pix, uint_fast16_t y0pix, const struct menudef * mp, uint_fast16_t xspanpix, uint_fast16_t yspanpix, const char * (* getlabel)(const struct paramdefdef * pd), const gxstyle_t * dbstyle)
{
	multimenuwnd_t window;

	display2_getmultimenu(& window);
	while (ismenukinddp(mp->pd, ITEM_GROUP) == 0)
		-- mp;
	display_text_pix(db, x0pix, y0pix, getlabel(mp->pd), xspanpix, yspanpix, dbstyle);
}

// Отображение многострочного меню для больших экранов (группы)
static void display2_multilinemenu_block_groups(const struct menudesc * pmd, const gxdrawb_t * db, uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix, dctx_t * pctx, const char * (* getlabel)(const struct paramdefdef * pd))
{
	const struct menudef * const mp = (const struct menudef *) pctx->pv;
	const uint_fast16_t index = (int) (mp - pmd->menutable);
	int_fast32_t y_position_groups_pix = y0pix;
	int_fast32_t index_groups = 0;
	int_fast32_t selected_group_left_margin; // первый элемент группы
	int_fast32_t el;
	multimenuwnd_t window;
	gxstyle_t dbstylev;
	gxstyle_initialize(& dbstylev);

	display2_getmultimenu(& window);
	const int_fast32_t rowspanpix = GRID2Y(window.ystep);

	//ищем границы текущей группы параметров
	int_fast32_t selected_group_finder = index;
	while (selected_group_finder > 0 && ! ismenukinddp(pmd->menutable [selected_group_finder].pd, ITEM_GROUP))
		selected_group_finder --;
	selected_group_left_margin = selected_group_finder;

	// предварительно расчитываем скролл
	uint_fast16_t selected_group_index = 0;
	uint_fast16_t selected_params_index = 0;
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_GROUP))
		{
			index_groups ++;
			if (el == selected_group_left_margin)
				selected_group_index = index_groups - 1;
		}
	}
	index_groups = 0;
	const int_fast32_t menu_block_scroll_offset_groups = window.multilinemenu_max_rows * (selected_group_index / window.multilinemenu_max_rows);

	// выводим на экран блок с параметрами
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_GROUP))
		{
			index_groups ++;
			if (index_groups <= menu_block_scroll_offset_groups)
				continue; //пропускаем пункты для скролла
			if ((index_groups - menu_block_scroll_offset_groups) > window.multilinemenu_max_rows)
				continue;

			if (el == selected_group_left_margin)
			{
				//подсвечиваем выбранный элемент
				gxstyle_textcolor(& dbstylev, DSGN_MENUSELCOLOR, DSGN_MENUSELBGCOLOR);
			}
			else
			{
				//снять отметку
				gxstyle_textcolor(& dbstylev, DSGN_MENUCOLOR, DSGN_MENUBGCOLOR);
			}
			display2_menu_group_pix(db, x0pix, y_position_groups_pix, mv, xspanpix, rowspanpix, getlabel, & dbstylev); // название группы

			y_position_groups_pix += GRID2Y(window.ystep);
		}
	}

	//стираем ненужные имена групп, оставшиеся от предыдущей страницы
	gxstyle_textcolor(& dbstylev, DSGN_MENUCOLOR, DSGN_MENUBGCOLOR);
	for (;
			(index_groups - menu_block_scroll_offset_groups) < window.multilinemenu_max_rows;
			++ index_groups, y_position_groups_pix += GRID2Y(window.ystep)
					)
	{
		display_text_pix(db, x0pix, y_position_groups_pix, "", xspanpix, GRID2Y(window.ystep), & dbstylev);
	}
}

// Отображение многострочного меню для больших экранов (параметры)
static void display2_multilinemenu_block_params(const struct menudesc * pmd,
		const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx, const char * (* getlabel)(const struct paramdefdef * pd))
{
	const struct menudef * const mp = (const struct menudef *) pctx->pv;
	const int_fast32_t index = (int) (mp - pmd->menutable);
	int_fast32_t y_position_params_pix = y0pix;
	int_fast32_t index_params = 0;
	int_fast32_t selected_group_left_margin; // первый элемент группы
	int_fast32_t selected_group_right_margin; // последний элемент группы
	int_fast32_t el;
	multimenuwnd_t window;
	gxstyle_t dbstylev;
	gxstyle_initialize(& dbstylev);

	display2_getmultimenu(& window);
	const int_fast32_t rowspanpix = GRID2Y(window.ystep);

	// ищем границы текущей группы параметров
	uint_fast16_t selected_group_finder = index;
	while (selected_group_finder > 0 && ! ismenukinddp(pmd->menutable [selected_group_finder].pd, ITEM_GROUP))
		selected_group_finder --;
	selected_group_left_margin = selected_group_finder;
	selected_group_finder ++;
	while (selected_group_finder < pmd->menusize && ! ismenukinddp(pmd->menutable [selected_group_finder].pd, ITEM_GROUP))
		selected_group_finder ++;
	selected_group_right_margin = selected_group_finder - 1;	// последний элмент в списке параметров данной группы

	// предварительно расчитываем скролл
	uint_fast16_t selected_params_index = 0;
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_VALUE))
		{
			if (el < selected_group_left_margin || el > selected_group_right_margin)
				continue;
			index_params ++;
			if (el == index)
				selected_params_index = index_params - 1;
		}
	}
	index_params = 0;
	const int_fast32_t menu_block_scroll_offset_params = window.multilinemenu_max_rows * (selected_params_index / window.multilinemenu_max_rows);

	// выводим на экран блок с параметрами
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_VALUE))
		{
			if (el < selected_group_left_margin)
				continue;
			if (el > selected_group_right_margin)
				continue;
			index_params ++;
			if (index_params <= menu_block_scroll_offset_params)
				continue; //пропускаем пункты для скролла
			if ((index_params - menu_block_scroll_offset_params) > window.multilinemenu_max_rows)
				continue;

			if (0)
				;
			else if (ismenukinddp(mv->pd, ITEM_SELECTOR))
			{
				// от этого параметра зависят другие
				gxstyle_textcolor(& dbstylev, COLOR_BLACK, COLOR_VIOLET);
			}
			else if (ismenukinddp(mv->pd, ITEM_SUBGROUP))
			{
				/* подсветить в меню - групповй параметр */
				gxstyle_textcolor(& dbstylev, COLOR_BLACK, COLOR_DARKVIOLET);
			}
			else if (el == index)
			{
				//подсвечиваем выбранный элемент
				gxstyle_textcolor(& dbstylev, DSGN_MENUVALSELCOLOR, DSGN_MENUVALSELBGCOLOR);
			}
			else
			{
				//снять подсветку
				gxstyle_textcolor(& dbstylev, DSGN_MENUCOLOR, DSGN_MENUBGCOLOR);
			}
			display2_menu_lblng_pix(db, x0pix, y_position_params_pix, mv, xspanpix, rowspanpix, getlabel, & dbstylev); // название редактируемого параметра

            y_position_params_pix += GRID2Y(window.ystep);
		}
	}

	//стираем ненужные имена параметров, оставшиеся от предыдущей страницы

	gxstyle_textcolor(& dbstylev, DSGN_MENUCOLOR, DSGN_MENUBGCOLOR);
	for (;
			index_params - menu_block_scroll_offset_params < window.multilinemenu_max_rows;
			++ index_params, y_position_params_pix += GRID2Y(window.ystep))
	{
		display_text_pix(db, x0pix, y_position_params_pix, "", xspanpix, rowspanpix, & dbstylev);
	}
}

// Отображение многострочного меню для больших экранов (значения)
static void display2_multilinemenu_block_vals(const struct menudesc * pmd, const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx)
{
	const struct menudef * const mp = (const struct menudef *) pctx->pv;
	const int_fast32_t index = (int) (mp - pmd->menutable);
	uint_fast16_t y_position_params_pix = y0pix;
	int_fast32_t index_params = 0;
	int_fast32_t selected_group_left_margin; // первый элемент группы
	int_fast32_t selected_group_right_margin; // последний элемент группы
	int_fast32_t el;
	multimenuwnd_t window;
	gxstyle_t dbstylev;
	gxstyle_initialize(& dbstylev);

	display2_getmultimenu(& window);
	const uint_fast16_t rowspanpix = GRID2Y(window.ystep);

	//ищем границы текущей группы параметров
	uint_fast16_t selected_group_finder = index;
	while (selected_group_finder > 0 && ! ismenukinddp(pmd->menutable [selected_group_finder].pd, ITEM_GROUP))
		selected_group_finder --;
	selected_group_left_margin = selected_group_finder;
	selected_group_finder ++;
	while (selected_group_finder < pmd->menusize && ! ismenukinddp(pmd->menutable [selected_group_finder].pd, ITEM_GROUP))
		selected_group_finder ++;
	selected_group_right_margin = selected_group_finder - 1;	// последний элмент в списке параметров данной группы

	// предварительно расчитываем скролл
	uint_fast16_t selected_params_index = 0;
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_VALUE))
		{
			if (el < selected_group_left_margin || el > selected_group_right_margin)
				continue;
			index_params ++;
			if (el == index)
				selected_params_index = index_params - 1;
		}
	}
	index_params = 0;
	const int_fast32_t menu_block_scroll_offset_params = window.multilinemenu_max_rows * (selected_params_index / window.multilinemenu_max_rows);

	// выводим на экран блок с параметрами
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct paramdefdef * const pd = pmd->menutable [el].pd;
		if (ismenukinddp(pd, ITEM_VALUE))
		{
			if (el < selected_group_left_margin)
				continue;
			if (el > selected_group_right_margin)
				continue;
			index_params ++;
			if (index_params <= menu_block_scroll_offset_params)
				continue; //пропускаем пункты для скролла
			if ((index_params - menu_block_scroll_offset_params) > window.multilinemenu_max_rows)
				continue;

            if (el == index)
            {
                gxstyle_textcolor(& dbstylev, DSGN_MENUVALSELCOLOR, DSGN_MENUVALSELBGCOLOR);
            }
            else
            {
                gxstyle_textcolor(& dbstylev, DSGN_MENUCOLOR, DSGN_MENUBGCOLOR);
            }
        	char buff [32];

        	param_format(pd, buff, ARRAY_SIZE(buff), param_val(pd));
        	display_text_pix(db, x0pix, y_position_params_pix, buff, xspanpix, rowspanpix, & dbstylev);

			y_position_params_pix += GRID2Y(window.ystep);
		}
	}

	/* параметры полей вывода значений в меню */
	//стираем ненужные значения параметров, оставшиеся от предыдущей страницы
	gxstyle_textcolor(& dbstylev, DSGN_MENUCOLOR, DSGN_MENUBGCOLOR);
	for (;
			index_params - menu_block_scroll_offset_params < window.multilinemenu_max_rows;
			++ index_params, y_position_params_pix += GRID2Y(window.ystep))
	{
		display_text_pix(db, x0pix, y_position_params_pix, "", xspanpix, rowspanpix, & dbstylev);
	}
}

// вызывается по dzones
void display2_multilinemenu_block(const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx, dcbg_t * pbg)
{
	const struct menudesc * const pmd = & mdsc0;
	if (pctx == NULL || pctx->type != DCTX_MENU)
		return;
	multimenuwnd_t w;

	if (xspanpix == 0)
		return;
	display2_getmultimenu(& w);
	/* параметры полей вывода значений в меню */
	const int_fast32_t VALUEW = w.valuew;

	if (w.xspan < 50)
	{
		// compact view
		const int_fast32_t groupxpix = x0pix;
		const int_fast32_t namesxpix = groupxpix + GRID2X(VALUEW + 1);
		const int_fast32_t valuesxpix = namesxpix + GRID2X(VALUEW + 1);
		const int_fast32_t groupspan = namesxpix - groupxpix;
		const int_fast32_t namesspan = valuesxpix - namesxpix;
		const int_fast32_t valuesspan = xspanpix - valuesxpix;

		display2_multilinemenu_block_groups(pmd, db, groupxpix, y0pix, groupspan, yspanpix, pctx, pd_getshortlabel);
		display2_multilinemenu_block_params(pmd, db, namesxpix, y0pix, namesspan, yspanpix, pctx, pd_getshortlabel);
		display2_multilinemenu_block_vals(pmd, db, valuesxpix, y0pix, valuesspan, yspanpix, pctx);
	}
	else
	{
		const int_fast32_t groupxpix = x0pix + GRID2X(1);//xcell + 1;
		const int_fast32_t namesxpix = groupxpix + GRID2X(VALUEW + 5);
		const int_fast32_t valuesxpix = namesxpix + GRID2X(VALUEW + 5);
		const int_fast32_t groupspan = namesxpix - groupxpix;
		const int_fast32_t namesspan = valuesxpix - namesxpix;
		const int_fast32_t valuesspan = xspanpix - GRID2X(1) - valuesxpix;

		display2_multilinemenu_block_groups(pmd, db, groupxpix, y0pix, groupspan, yspanpix, pctx, pd_getlonglabel);
		display2_multilinemenu_block_params(pmd, db, namesxpix, y0pix, namesspan, yspanpix, pctx, pd_getlonglabel);
		display2_multilinemenu_block_vals(pmd, db, valuesxpix, y0pix, valuesspan, yspanpix, pctx);
	}
}
#endif /* WITHMENU */

size_t
param_formatabel(
	const struct paramdefdef * pd,
	char * buff,
	size_t count,	// размер буфера
	const char * (* getlabel)(const struct paramdefdef * pd)
	)
{
	return local_snprintf_P(buff, count, "%s", getlabel(pd));
}

size_t
param_formatpercents(
	const struct paramdefdef * pd,
	char * buff,
	size_t count,	// размер буфера
	int_fast32_t value
	)
{
	buff [0] = '\0';
	if (! ismenukinddp(pd, ITEM_VALUE))
	{
		return 0;
	}
	return local_snprintf_P(buff, count, "%-3d", (int) ((value - pd->qbottom - pd->funcoffs()) * 100 / (pd->qupper - pd->qbottom)));
}

size_t
param_format(
	const struct paramdefdef * pd,
	char * buff,
	size_t count,	// размер буфера
	int_fast32_t value
	)
{
	buff [0] = '\0';
	if (! ismenukinddp(pd, ITEM_VALUE))
	{
		return 0;
	}
	static const char months [13] [4] =
	{
		"---",
		"JAN",
		"FEB",
		"MAR",
		"APR",
		"MAY",
		"JUN",
		"JUL",
		"AUG",
		"SEP",
		"OCT",
		"NOV",
		"DEC",
	};
	if (ismenukinddp(pd, ITEM_VALUE) == 0)
		return 0;

	if (pd->qrj == RJ_CB && pd->getvaltext != NULL)
	{
		return pd->getvaltext(buff, count, value);
	}
	// отображение параметра, отличающиеся от цифрового
	switch (pd->qrj)
	{
	case RJ_POW2:
		return local_snprintf_P(buff, count, "%" PRIu32, UINT32_C(1) << value);
	case RJ_YES:
		return local_snprintf_P(buff, count, "%s", value ? "YES" : "NO");
	case RJ_ON:
		return local_snprintf_P(buff, count, "%s", value ? "ON" : "OFF");

	case RJ_SIGNED:
		switch (pd->qcomma)
		{
		default:
		case 0:
			return local_snprintf_P(buff, count, "%+" PRIdFAST32, value);
		case 1:
			return local_snprintf_P(buff, count, "%+" PRIdFAST32 ".%01" PRIdFAST32, value / 10, iabs32(value % 10));
		case 2:
			return local_snprintf_P(buff, count, "%+" PRIdFAST32 ".%02" PRIdFAST32, value / 100, iabs32(value % 100));
		case 3:
			return local_snprintf_P(buff, count, "%+" PRIdFAST32 ".%03" PRIdFAST32, value / 1000, iabs32(value % 1000));
		}

	case RJ_PERCENTS:
		return local_snprintf_P(buff, count, "%d%%", (int) ((value - pd->qbottom) * 100 / (pd->qupper - pd->qbottom)));

	default:
	case RJ_UNSIGNED:
		switch (pd->qcomma)
		{
		default:
		case 0:
			return local_snprintf_P(buff, count, "%" PRIdFAST32, value);
		case 1:
			return local_snprintf_P(buff, count, "%" PRIdFAST32 ".%01" PRIdFAST32, value / 10, value % 10);
		case 2:
			return local_snprintf_P(buff, count, "%" PRIdFAST32 ".%02" PRIdFAST32, value / 100, value % 100);
		case 3:
			return local_snprintf_P(buff, count, "%" PRIdFAST32 ".%03" PRIdFAST32, value / 1000, value % 1000);
		}

#if WITHMODEM

	case RJ_MDMSPEED:
		return local_snprintf_P(buff, count, "%u.%02u", (unsigned) modembr2int100 [value] / 100, (unsigned) modembr2int100 [value] % 100);

	case RJ_MDMMODE:
		{
			static const char * msg [] =
			{
 				"BPSK",
				"QPSK",
			};
			return local_snprintf_P(buff, count, "%s", msg [value]);
		}
		break;

#endif /* WITHMODEM */

	}
}

// --- menu support

static uint_fast16_t menulooklast(const struct menudesc * const pmd, uint_fast16_t menupos)
{
	const struct menudef * mp;
	do
	{
		mp = & pmd->menutable [++ menupos];
	} while (menupos < pmd->menusize && ismenukinddp(mp->pd, ITEM_VALUE) != 0);
	return menupos - 1;
}


#if WITHENCODER

// перемещение по меню с помощью энкодера
static uint_fast8_t processknobmenunavigation(inputevent_t * ev, knobevent_t * knob, void (* bring)(void))
{
	const int_least32_t delta = event_getRotate(knob);

	if (delta > 0)
	{
		if (bring)
			bring();
		ev->frontkeyevent.kbch = KBD_CODE_MENU_DOWN;
		ev->frontkeyevent.kbready = 1;
		return 1;
	}
	else if (delta < 0)
	{
		if (bring)
			bring();
		ev->frontkeyevent.kbch = KBD_CODE_MENU_UP;
		ev->frontkeyevent.kbready = 1;
		return 1;
	}
	return 0;
}

#endif /* WITHENCODER */

// Вызов конкретного пункта меню на редактирование
static void
uif_key_click_menubyname(const char * name, uint_fast8_t exitkey)
{
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t menupos;
#if WITHAUTOTUNER
	if (txreq_getreqautotune(& txreqst0) != 0)
		return;
#endif /* WITHAUTOTUNER */

	for (menupos = 0; menupos < pmd->menusize; ++ menupos)
	{
		const struct menudef * const mp = & pmd->menutable [menupos];
		if (ismenukinddp(mp->pd, ITEM_VALUE) == 0)
			continue;
		const int r = strcmp(name, mp->pd->qlabel);
		if (r == 0)
			break;
	}
	if (menupos >= pmd->menusize)
	{
		// Не нашли такой пункт
		return;
	}
#if WITHTOUCHGUI
	gui_uif_editmenu(name, menupos, exitkey);
#else

	//modifysettings(menupos, menupos, ITEM_VALUE, MENUNONVRAM, exitkey, 1);

	updateboard();
	updateboard2();			/* настройки валкодера и цветовой схемы дисплея. */
	//display2_needupdate();		/* возможно уже с новой цветовой схемой */
#endif /* WITHTOUCHGUI */
}

int hamradio_walkmenu_getgroupanme(const void * groupitem, char * buff, size_t count)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) groupitem;
	return local_snprintf_P(buff, count, "%s", pd->qlabel);
}

int hamradio_walkmenu_getparamanme(const void * paramitem, char * buff, size_t count)
{
	const struct paramdefdef * const pd = (const struct paramdefdef *) paramitem;
	return local_snprintf_P(buff, count, "%s", pd->qlabel);
}

int hamradio_walkmenu_getparamvalue(const void * paramitem, char * buff, size_t count)
{
	const struct paramdefdef * pd = (const struct paramdefdef *) paramitem;
	return param_format(pd, buff, count, param_val(pd));
}

void hamradio_walkmenu(void * walkctx, void * (* groupcb)(void * walkctx, const void * groupitem), void (* itemcb)(void * walkctx, void * groupctx, const void * paramitem))
{
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t menupos;
	for (menupos = 0; menupos < pmd->menusize; ++ menupos)
	{
        const struct menudef * mp = & pmd->menutable [menupos];
        if (ismenukinddp(mp->pd, ITEM_GROUP) == 0)
        	continue;
        const struct menudef * const mpgroup = mp ++;	/* группа */
        void * const groupctx = groupcb ? (* groupcb)(walkctx, mpgroup->pd) : NULL;
        //PRINTF("group: %s\n", mpgroup->pd->qlabel);
        for (; mp < (pmd->menutable + pmd->menusize) && ismenukinddp(mp->pd, ITEM_VALUE); ++ mp)
        {
            //PRINTF(" item: %s\n", mp->pd->qlabel);
        	if (itemcb)
        		(* itemcb)(walkctx, groupctx, mp->pd);
		}
        /* not an ITEM_VALUE */
        menupos = mp - pmd->menutable - 1;
	}

}

static void * print_menu_group(void * walkctx, const void * groupitem)
{
	char b [32];
	hamradio_walkmenu_getgroupanme(groupitem, b, ARRAY_SIZE(b));

	PRINTF("%s,,\n", b);
	return NULL;
}

static void print_menu_item(void * walkctx, void * groupctx, const void * paramitem)
{
	char b [32];
	hamradio_walkmenu_getparamanme(paramitem, b, ARRAY_SIZE(b));
	char v [32];
	hamradio_walkmenu_getparamvalue(paramitem, v, ARRAY_SIZE(v));

 	PRINTF(",,%s,=\"%s\n", b, v);
}

/* создание списка пунктов мею для получения шаблона документа */
static void menu_print(void)
{
	hamradio_walkmenu(NULL, print_menu_group, print_menu_item);
}

#else // WITHMENU

static const uint_fast8_t ginmenu0 = 0;

void hamradio_walkmenu(void * walkctx, void * (* groupcb)(void * walkctx), void * (* itemcb)(void * walkctx, void * groupctx))
{

}

const struct paramdefdef * const * getmiddlemenu_cw(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
			& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}
const struct paramdefdef * const * getmiddlemenu_ssb(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
			& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}
const struct paramdefdef * const * getmiddlemenu_am(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
			& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}
const struct paramdefdef * const * getmiddlemenu_nfm(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
			& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}
const struct paramdefdef * const * getmiddlemenu_digi(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
			& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}
const struct paramdefdef * const * getmiddlemenu_wfm(unsigned * size)
{
	static const struct paramdefdef * const middlemenu [] =
	{
			& xgdummy,
	};

	* size = ARRAY_SIZE(middlemenu);
	return middlemenu;
}

static void
uif_key_click_menubyname(const char * name, uint_fast8_t exitkey)
{
}

#endif // WITHMENU

#if MULTIVFO

static void dispvfocode(
	uint_fast8_t vco,
	uint_fast8_t top
	)
{
	char label [16];

	local_snprintf_P(label, sizeof label / sizeof label [0],
		top ?
			PSTR("VFO #%d HIGH") :
			PSTR("VFO #%d LOW"),
		vco
		);


	uint_fast32_t freq = getvcoranges(vco, top);
	synth_lo1_setfreq(0, freq, getlo1div(gtx));

	display_text(db, 0, 1, label, MSGYCELLSPIX, & dbstylev);
	display_menu_digit(db, 0, 0, freq, 9, 3, 0);

}

/* Работа в режиме настройки VCO */
static void vfoallignment(void)
{
	uint_fast8_t vfo = 0;
	uint_fast8_t top = 0;
	dispvfocode(vfo, top);
	for (;;)
	{
		uint_fast16_t kbch;
		uint_fast8_t kbready;

		processmessages(& kbch, & kbready);

		if (kbready != 0)
		{
			switch (kbch)
			{
			case KBD_CODE_MENU:
			case KBD_CODE_DISPMODE:
				/* выход из режима настройки */
				return;
			case KBD_CODE_MODE:	/* та же клавиша, что и переключение режимов */
				top = ! top;	// переключение верхний или нижний край диапазона
				goto menuswitch;


			case KBD_CODE_BAND_DOWN:
			case KBD_CODE_MENU_DOWN:
				/* переход на предыдущий пункт меню */
				vfo = calc_prev(vfo, 0, HYBRID_NVFOS - 1);
				goto menuswitch;

			case KBD_CODE_BAND_UP:
			case KBD_CODE_MENU_UP:
				/* переход на следующий пункт меню */
				vfo = calc_next(vfo, 0, HYBRID_NVFOS - 1);

			menuswitch:
				dispvfocode(vfo, top);
				break;
			}
		}
	}
	return;
}
#endif // MULTIVFO

#if WITHKEYBOARD
/* возврат ненуля - было какое-либо нажатие,
	требуется обновление дисплея */
static uint_fast8_t
process_key_menuset0(uint_fast8_t kbch)
{
	switch (kbch)
	{
	case KBD_CODE_RIT:
		switch (param_val(& xgsplitmode))
		{
		case VFOMODES_OFF:
			uif_key_rit_on();
			break;
		case VFOMODES_RIT:
			uif_key_splitoff();
			break;
		case VFOMODES_XIT:
			uif_key_splitoff();
			break;
		}
		return 1;	// требуется обновление индикатора

	case KBD_CODE_RIT_HOLDED:
		switch (param_val(& xgsplitmode))
		{
		case VFOMODES_OFF:
			uif_key_xit_on();
			break;
		case VFOMODES_RIT:
			uif_key_xit_on();
			break;
		case VFOMODES_XIT:
			uif_key_xit_on();
			break;
		}
		return 1;	// требуется обновление индикатора

	case KBD_CODE_SPLIT:
		/* Переключение VFO
			 - не вызывает сохранение состояния диапазона */
		switch (param_val(& xgsplitmode))
		{
		case VFOMODES_OFF:
			uif_key_spliton(0);
			break;
		case VFOMODES_SPLIT:
			uif_key_splitoff();
			break;
		default:	// RIT/XIT
			uif_key_spliton(0);
			break;
		}
		return 1;	// требуется обновление индикатора

	case KBD_CODE_SPLIT_HOLDED:
		switch (param_val(& xgsplitmode))
		{
		case VFOMODES_OFF:
			uif_key_spliton(1);
			break;
		case VFOMODES_SPLIT:
			uif_key_splitoff();
			break;
		}
		return 1;	// требуется обновление индикатора

	case KBD_CODE_A_EX_B:
		uif_key_click_a_ex_b();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_A_EQ_B:
		uif_key_click_b_from_a();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_BAND_UP:
		/* переход на следующий (с большей частотой) диапазон или на шаг general coverage */
		uif_key_click_bandup();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_BAND_DOWN:
		/* переход на предыдущий (с меньшей частотой) диапазон или на шаг general coverage */
		uif_key_click_banddown();
		return 1;	// требуется обновление индикатора


#if WITHENCODER_3F
	case KBD_ENC3F_PRESS:
		bring_enc3f();
		//param_keyclick(& xenc3f_sel);
		return 1;	// требуется обновление индикатора

	case KBD_ENC3F_HOLD:
		bring_enc3f();
		//
		//param_keyclick(& xenc3f_sel);
		return 1;	// требуется обновление индикатора
#endif /* WITHENCODER_3F */

#if WITHENCODER_4F
	case KBD_ENC4F_PRESS:
		bring_enc4f();
		param_keyclick(& xenc4f_sel);
		return 1;	// требуется обновление индикатора

	case KBD_ENC4F_HOLD:
		bring_enc4f();
		//param_keyclick(& xenc4f_sel);
		return 1;	// требуется обновление индикатора
#endif /* WITHENCODER_4F */

	case KBD_CODE_MEMO:
		uif_key_click_memo();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_MEMO_HOLDED:
		uif_key_hold_memo();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_BAND_1M8:
		uif_key_click_bandjump(1800000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_3M5:
		uif_key_click_bandjump(3500000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_5M3:
		uif_key_click_bandjump(5351500L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_7M0:
		uif_key_click_bandjump(7000000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_10M1:
		uif_key_click_bandjump(10100000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_14M0:
		uif_key_click_bandjump(14000000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_18M0:
		uif_key_click_bandjump(18068000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_21M0:
		uif_key_click_bandjump(21000000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_24M9:
		uif_key_click_bandjump(24890000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_28M0:
		uif_key_click_bandjump(28000000L);
		return 1;	// требуется обновление индикатора
	case KBD_CODE_BAND_50M0:
		uif_key_click_bandjump(50100000L);
		return 1;	// требуется обновление индикатора

	default:
		return 0;	// не требуется обновления индикатора
	}
}
#endif /* WITHKEYBOARD */

static int_fast32_t
getpower10(uint_fast8_t pos)
{
	int_fast32_t v = 1;
	while (pos --)
		v *= 10;

	return v;
}

/* проверка введённой вручную частоты на допустимость. */
static uint_fast8_t
freqvalid(
	int_fast32_t freq,
	uint_fast8_t tx			// могут накладываться дополнительные ограничения
	)
{
	return (freq >= TUNE_BOTTOM && freq < TUNE_TOP);	/* частота внутри допустимого диапазона */
}

#if WITHKEYBOARD

/* возврат ненуля - было какое-либо нажатие, клавиша уже обработана
	требуется обновление дисплея */
static uint_fast8_t
process_key_menuset_common(uint_fast8_t kbch, inputevent_t * ev)
{
#if WITHAUTOTUNER
	//const vindex_t v = getvfoindex(bi);
#endif /* WITHAUTOTUNER */
	switch (kbch)
	{
	case KBD_CODE_BW:
#if WITHIF4DSP
		/* Переключение фильтров
			 - не вызывает сохранение состояния диапазона */
		uif_key_changebw();
#endif /* WITHIF4DSP */
		return 1;	/* клавиша уже обработана */

#if WITHIF4DSP
	case KBD_CODE_NR:
		/* Переключение режтима шумоподавления
			 - не вызывает сохранение состояния диапазона */
		uif_key_changenr();
		return 1;	/* клавиша уже обработана */
#endif /* WITHIF4DSP */

#if ! WITHAGCMODENONE
	case KBD_CODE_AGC:
		/* AGC mode switch
			 - не вызывает сохранение состояния диапазона */
		uif_key_click_agcmode();
		return 1;	/* клавиша уже обработана */
#endif /* ! WITHAGCMODENONE */

#if WITHANTSELECT1RX
	/* только приемная антенна может подключаться */
	case KBD_CODE_ANTENNA:
		/* RX Antenna switch */
		uif_key_next_rxantenna();
		return 1;	/* клавиша уже обработана */

#elif WITHANTSELECTRX
		/* одна из двух антенн и приемная */
	case KBD_CODE_ANTNN_HOLDED:
		/* Antenna switch */
		uif_key_next_antenna();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_ANTENNA:
		/* RX Antenna switch */
		uif_key_next_rxantenna();
		return 1;	/* клавиша уже обработана */

#elif WITHANTSELECT2
	case KBD_CODE_ANTNN_HOLDED:
		/* ручной/автоматический выбор антенны */
		uif_key_next_autoantmode();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_ANTENNA:
		/* Antenna switch */
		uif_key_next_antenna();
		return 1;	/* клавиша уже обработана */

#elif WITHANTSELECT
		/* одна из двух антенн */
	case KBD_CODE_ANTENNA:
		/* Antenna switch
			 - не вызывает сохранение состояния диапазона */
		uif_key_next_antenna();
		return 1;	/* клавиша уже обработана */
#endif /* WITHANTSELECT || WITHANTSELECTRX */

#if WITHUSEAUDIOREC
	case KBD_CODE_RECORDTOGGLE:	// SD CARD audio recording
		sdcardtoggle();
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_RECORD_HOLDED:
		sdcardformat();
		return 1;	/* клавиша уже обработана */
#endif /* WITHUSEAUDIOREC */

#if WITHENCODER2
	#if WITHTOUCHGUI
		case KBD_ENC2_PRESS:
			gui_put_keyb_code(KBD_ENC2_PRESS);
			if (! encoder2_redirect)
				uif_encoder2_press();
			return 0;
		case KBD_ENC2_HOLD:
			gui_put_keyb_code(KBD_ENC2_HOLD);
			if (! encoder2_redirect)
				uif_encoder2_hold();
			return 0;
	#else
		case KBD_ENC2_PRESS:
			uif_encoder2_press();
			return 1;
		case KBD_ENC2_HOLD:
			uif_encoder2_hold();
			return 1;
	#endif /* WITHTOUCHGUI */
#endif /* WITHENCODER2 */

#if WITHTX

	case KBD_CODE_MOX:
		/* выключить режим настройки или приём/передача */
		uif_key_moxclick();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_TXTUNE:
		/* включить режим настройки */
		uif_key_tune();
		return 1;	/* клавиша уже обработана */

#if WITHAUTOTUNER
	case KBD_CODE_ATUSTART:
		uif_key_atunerstart();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_ATUBYPASS:
		uif_key_bypasstoggle();
		return 1;	/* клавиша уже обработана */
#endif /* WITHAUTOTUNER */

#if WITHVOX
	case KBD_CODE_VOXTOGGLE:
		uif_key_voxtoggle();
		return 1;	/* клавиша уже обработана */
#endif /* WITHVOX */
#if WITHELKEY
	case KBD_CODE_BKIN:
		uif_key_bkintoggle();
		return 1;
#endif /* WITHELKEY */

#if WITHELKEY && 1

	case KBD_CODE_CWMSG1:
		uif_key_sendcw("CQ UA1ATD/P");	// was rr...
		return 1;
	case KBD_CODE_CWMSG2:
		uif_key_sendcw("UA1ATD/P");
		return 1;
	case KBD_CODE_CWMSG3:
		uif_key_sendcw("CQ DE UA1ATD/P UA1ATD/P RR0106");
		return 1;
	case KBD_CODE_CWMSG4:
		uif_key_sendcw("UA1ATD/P UA1ATD/P");
		return 1;
#endif /* WITHELKEY */

//	case KBD_CODE_MAX:
//		bring_swr();
//		return 1;

#if WITHIF4DSP && WITHUSBHW && WITHUSBUAC && WITHDATAMODE
	case KBD_CODE_DATATOGGLE:
		uif_key_click_datamode();
		return 1;	/* клавиша уже обработана */
#endif /* WITHIF4DSP && WITHUSBHW && WITHUSBUAC && WITHDATAMODE */

#endif /* WITHTX */

#if WITHLFM
	case KBD_CODE_DWATCHTOGGLE:
		lfm_run();
		return 1;	/* клавиша уже обработана */
#elif WITHUSEDUALWATCH
	case KBD_CODE_DWATCHHOLD:
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_DWATCHTOGGLE:
		uif_key_dwatchtoggle();
		return 1;	/* клавиша уже обработана */

#endif /* WITHUSEDUALWATCH */

#if WITHAMHIGHKBDADJ
	case KBD_CODE_AMBANDPASSUP:
		uif_key_click_amfmbandpassup();
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_AMBANDPASSDOWN:
		uif_key_click_amfmbandpassdown();
		return 1;	/* клавиша уже обработана */
#endif /* WITHAMHIGHKBDADJ */

	case KBD_CODE_LDSPTGL:
		uif_key_loudsp();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_ATT:
		/* переключение режима аттенюатора  */
		uif_key_click_attenuator();
		return 1;	/* клавиша уже обработана */

#if ! WITHONEATTONEAMP
	case KBD_CODE_PAMP:
		/* переключение режима предусилителя  */
		uif_key_click_pamp();
		return 1;	/* клавиша уже обработана */
#endif /* ! WITHONEATTONEAMP */

	case KBD_CODE_MODE:
		/* переход по "столбцу" режимов - быстрое нажатие */
		/* switch to next moderow */
		uif_key_click_moderow();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_MODEMOD:
		/* переход по "строке" режимов - удержанное нажатие */
		// step to next modecol
		uif_key_hold_modecol();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_LOCK:
		/* блокировка валкодера
			 - не вызывает сохранение состояния диапазона */
		uif_key_lockencoder();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_POWEROFF:
		uif_pwbutton_press();
		return 1;

	case KBD_CODE_LOCK_HOLDED:
#if WITHDISPLAYSNAPSHOT && WITHUSEAUDIOREC
		/* запись видимого изображения */
		display_snapshot_req();
		return 1;
#endif /* WITHDISPLAYSNAPSHOT && WITHUSEAUDIOREC */
#if WITHLCDBACKLIGHTOFF
		{
			dimmmode = calc_next(dimmmode, 0, 1);
			//display2_needupdate();
			updateboard();
		}
#endif /* WITHLCDBACKLIGHTOFF */
		return 1;	/* клавиша уже обработана */

#if WITHBCBANDS
	case KBD_CODE_GEN_HAM:
		uif_key_genham();
		return 1;	/* клавиша уже обработана */
#endif /* WITHBCBANDS */

	case KBD_CODE_USEFAST:
#if WITHENCODER
		// поглотить шаги, которые могут возникнуть при уменьшении derate
		ev->encMAIN.delta = 0;
		encoder_clear(& encoder1);
		encoder_clear(& encoder_kbd);
	#if WITHENCODER_SUB
		ev->encSUB.delta = 0;
		encoder_clear(& encoder_sub);
	#endif /* WITHENCODER_SUB */
#endif /* WITHENCODER */
		uif_key_usefast();
		return 1;	/* клавиша уже обработана */

#if WITHPOWERLPHP
	case KBD_CODE_PWRTOGGLE:
		/* переключение режима мощности (для sw2012sf) */
		uif_key_click_pwr();
		return 1;	/* клавиша уже обработана */
#endif /* WITHPOWERLPHP */

#if WITHNOTCHONOFF
	case KBD_CODE_NOTCHTOGGLE:
		/* переключение NOTCH фильтра */
		uif_key_click_notch();
		return 1;	/* клавиша уже обработана */
#endif /* WITHNOTCHONOFF */

#if WITHNOTCHFREQ
	case KBD_CODE_NOTCHTOGGLE:
		/* переключение NOTCH фильтра */
		uif_key_click_notch();
		return 1;	/* клавиша уже обработана */

	case KBD_CODE_NOTCHFREQ:
		uif_key_click_menubyname("NTCH FRQ", KBD_CODE_NOTCHTOGGLE);
		return 1;
#endif /* WITHNOTCHFREQ */


#if WITHAUTOTUNER && KEYB_UA3DKC
	case KBD_CODE_TUNERTYPE:	// переключение типа согласующего устройства
		tunertype = calc_next(tunertype, 0, KSCH_COUNT - 1);
		save_i8(OFFSETOF(struct nvmap, bandprops [bg].tunertype), tunertype);
		updateboard_tuner();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_CAP_UP:	// увеличение емкости
		// todo: добавить учет включенной антенны
		tunercap = calc_next(tunercap, CMIN, CMAX);
		save_i8(OFFSETOF(struct nvmap, bandprops [bg].tunercap), tunercap);
		updateboard_tuner();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_CAP_DOWN:	// уменьшение емкости
		// todo: добавить учет включенной антенны
		tunercap = calc_prev(tunercap, CMIN, CMAX);
		save_i8(OFFSETOF(struct nvmap, bandprops [bg].tunercap), tunercap);
		updateboard_tuner();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_IND_UP:	// увеличение индуктивности
		// todo: добавить учет включенной антенны
		tunerind = calc_next(tunerind, LMIN, LMAX);
		save_i8(OFFSETOF(struct nvmap, bandprops [bg].tunerind), tunerind);
		updateboard_tuner();
		return 1;	// требуется обновление индикатора

	case KBD_CODE_IND_DOWN:	// уменьшение индуктивности
		// todo: добавить учет включенной антенны
		tunerind = calc_prev(tunerind, LMIN, LMAX);
		save_i8(OFFSETOF(struct nvmap, bandprops [bg].tunerind), tunerind);
		updateboard_tuner();
		return 1;	// требуется обновление индикатора
#endif /* WITHAUTOTUNER && KEYB_UA3DKC */

	default:
		return 0;	/* клавиша не обработана */
	}
}

#if WITHWAVPLAYER || WITHSENDWAV
void playhandler(uint8_t code)
{
	if (code >= 1 && code < (sizeof loopnames / sizeof loopnames [0]))
		playwavfile(loopnames [code]);
	else
		playwavstop();

}
#endif /* WITHWAVPLAYER || WITHSENDWAV */

/* возврат ненуля - было какое-либо нажатие,
	требуется обновление дисплея и состояния аппаратуры */
static uint_fast8_t
processmainloopkeyboard(inputevent_t * ev)
{
#if WITHTOUCHGUI
	if (keyboard_redirect)
	{
		if (ev->frontkeyevent.kbready == 0)
			return 0;
		ev->frontkeyevent.kbready = 0;
		gui_put_keyb_code(ev->frontkeyevent.kbch);
		return 0;
	}
#endif

#if WITHDIRECTFREQENER
	uint_fast8_t rj;
	uint_fast8_t fullwidth = display_getfreqformat(& rj);
	const int DISPLAY_LEFTBLINKPOS = fullwidth - 1;

	if (editfreqmode != 0)
	{
		if (ev->frontkeyevent.kbready == 0)
			return 0;
		ev->frontkeyevent.kbready = 0;
		const char c = front_getnumpad(ev->frontkeyevent.kbch);
		if (ev->frontkeyevent.kbch == KBD_CODE_ENTERFREQDONE)
		{
			editfreqmode = 0;
			return 1;
		}
		if (c == '#' && (int) blinkpos < DISPLAY_LEFTBLINKPOS)
		{
			blinkpos += 1;	/* перемещаемся на одну позицию левее */
			updateboard();
			return 1;
		}
		if (c >= '0' && c <= '9')
		{
			const int_fast32_t m = getpower10(blinkpos + rj);
			const int_fast32_t m10 = m * 10;
			editfreq = editfreq / m10 * m10 + (c - '0') * m;
			if (blinkpos != 0)
				-- blinkpos;	/* перемещаемся на одну позицию правее */
			else if (freqvalid(editfreq, gtx))
			{
				const uint_fast8_t bi = getbankindex_tx(gtx);
				vindex_t vi = getvfoindex(bi);
				gdialfreqs [bi] = editfreq;
				editfreqmode = 0;
				storebandfreq(vi, bi);		/* сохранение частоты в текущем VFO */
				updateboard();
			}
			else
			{
				/* опять к начальному состоянию */
				blinkpos = DISPLAY_LEFTBLINKPOS;		/* позиция курсора */
				editfreqmode = 1;
				editfreq = gdialfreqs [getbankindex_tx(gtx)];
			}
			return 1;
		}
	}
	else if (ev->frontkeyevent.kbready && ev->frontkeyevent.kbch == KBD_CODE_ENTERFREQ)
	{
		ev->frontkeyevent.kbready = 0;
		blinkpos = DISPLAY_LEFTBLINKPOS;		/* позиция курсора */
		editfreqmode = 1;
		editfreq = gdialfreqs [getbankindex_tx(gtx)];
		return 1;
	}
#endif /* WITHDIRECTFREQENER */

	if (! ev->frontkeyevent.kbready)
		return 0;
	ev->frontkeyevent.kbready = 0;

	switch (ev->frontkeyevent.kbch)
	{
	default:
		break;

	case KBD_CODE_MENU:
		/* Вход в меню
			 - не вызывает сохранение состояния диапазона */

#if WITHMENU && ! WITHTOUCHGUI
		ASSERT(ginmenu0 == 0);
		{
			const struct menudesc * const pmd = & mdsc0;
			uint_fast16_t menupos = loadvfy16up(pmd->groupbase, 0, pmd->menusize - 1, 0);
			const struct menudef * mpgroup = pmd->menutable + menupos;
			gmenulevel = 0;
			setinmenu(1, mpgroup);
		}

	#if WITHAUTOTUNER
		if (txreq_getreqautotune(& txreqst0) != 0)
			return 1;
	#endif /* WITHAUTOTUNER */
	#if defined (RTC1_TYPE)
		getstamprtc();
	#endif /* defined (RTC1_TYPE) */
		return 1;	// требуется обновление индикатора
#elif WITHTOUCHGUI
		gui_open_sys_menu();
		return 0;
#else
		return 0;
#endif //WITHMENU && ! WITHTOUCHGUI

	case KBD_CODE_BKIN_HOLDED:
#if WITHTOUCHGUI && WITHGUIDEBUG
		gui_open_debug_window();
#endif /* WITHTOUCHGUI && WITHGUIDEBUG*/
		break;

	case KBD_CODE_DISPMODE:
//		if (param_keyclick(& xgskipfilteraf))
//			updateboard();
//		PRINTF("xgskipfilteraf=%d\n", (int) param_val(& xgskipfilteraf));
//		return 0;	// не требуется обновление индикатора

#if ! WITHTOUCHGUI
		if (display_getpagesmax() != 0)
		{
			/* Альтернативные функции кнопок - "Fn"
				 - не вызывает сохранение состояния диапазона */
			gmenuset = calc_next(gmenuset, 0, display_getpagesmax());
			save_i8(RMT_MENUSET_BASE, gmenuset);
			//display2_needupdate();
			ev->frontkeyevent.kbready = 0;
			return 1;	// требуется обновление индикатора
		}
#endif /* ! WITHTOUCHGUI */
		return 0;	// не требуется обновление индикатора

#if WITHMENU
	case KBD_CODE_MENU_CWSPEED:
		uif_key_click_menubyname("CW SPEED", KBD_CODE_MENU_CWSPEED);
		return 1;	/* клавиша уже обработана */

#if WITHIF4DSP

#endif /* WITHIF4DSP */
#endif /* WITHMENU */
	}

#if WITHWAVPLAYER || WITHSENDWAV
	switch (ev->frontkeyevent.kbch)
	{
	case KBD_CODE_PLAYFILE1:
		playhandler(1);
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_PLAYFILE2:
		playhandler(2);
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_PLAYFILE3:
		playhandler(3);
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_PLAYFILE4:
		playhandler(4);
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_PLAYFILE5:
		playhandler(5);
		return 1;	/* клавиша уже обработана */
	case KBD_CODE_PLAYSTOP:
		playwavstop();
		return 1;	/* клавиша уже обработана */
#if ! WITHPOTAFGAIN
	case KBD_CODE_PLAYLOUD:	// громче
		if (param_rotate(& xafgain1, + 1) | param_rotate(& xafgain2, + 1))
		{
			updateboard();
		}
		return 1;
	case KBD_CODE_PLAYQUITE:	// тише
		if (param_rotate(& xafgain1, - 1) | param_rotate(& xafgain2, - 1))
		{
			updateboard();
		}
		return 1;
#endif /* ! WITHPOTAFGAIN */
	}
#endif /* WITHWAVPLAYER */

	if (process_key_menuset0(ev->frontkeyevent.kbch))
		return 1;
	if (process_key_menuset_common(ev->frontkeyevent.kbch, ev))
		return 1;	/* клавиша уже обработана */
	return 0;	// не требуется обновления индикатора
}

#else /* WITHKEYBOARD */

static uint_fast8_t
processmainloopkeyboard(inputevent_t * ev)
{
	return 0;
}

#endif /* WITHKEYBOARD */

#if WITHISBOOTLOADER

void txreq_initialize(txreq_t * txreqp)
{
}

void
txreq_process(void)
{
}

#else /* WITHISBOOTLOADER */

// Зависящий от режима запрос на передачу
// break-in, vox
static uint_fast8_t modetxrequest(void)
{
	const uint_fast8_t bi = getbankindex_tx(1);		// TX bankindex
	const uint_fast8_t submode = getsubmode(bi);	// какая модуляция в режиме передачи
	const struct modetempl * const pmodet = getmodetempl(submode);
#if WITHTX
	if (param_val(& xgbkinenable) && pmodet->txcw && (pmodet->wbkin || (pmodet->abkin && gcwssbtx)) && vox_getbkin())
		return 1;
#if WITHVOX
	if (param_val(& xgvoxenable) && pmodet->vox && vox_getptt())
		return 1;
#endif /* WITHVOX */
#endif /* WITHTX */

#if WITHSENDWAV
	if (isplayfile())
	{
		return 1;
	}
#endif /* WITHSENDWAV */
#if WITHBEACON
	if (beacon_get_ptt())
	{
		return 1;
	}
#endif	/* WITHCAT */
//	if (getactualtune())
//	{
//		return 1;
//	}
	if (modems_get_ptt())
	{
		return 1;
	}

	return 0;
}

/* проверка, есть ли хоть на одном из входов продетектированный запрос перехода на пережачу */
void txreq_scaninputs(txreq_t * txreqp)
{
	PLIST_ENTRY t;
	for (t = txreqp->edgepins.Blink; t != & txreqp->edgepins; t = t->Blink)
	{
		edgepin_t * const p = CONTAINING_RECORD(t, edgepin_t, item);
		const uint_fast8_t f = p->getpin();
		if (f)
		{
			if (p->prevstate == 0)
			{
				p->req = 1;
				p->posedge = 1;
				p->negedge = 0;
			}
		}
		else
		{
			if (p->prevstate != 0)
			{
				p->req = 0;
				p->posedge = 0;
				p->negedge = 1;
			}
		}
		p->prevstate = f;
	}
}

void edgepin_initialize(LIST_ENTRY * list, edgepin_t * egp, uint_fast8_t (* fn)(void))
{
	egp->getpin = fn;
	egp->prevstate = fn();
	egp->posedge = 0;
	egp->negedge = 0;
	egp->req = 0;

	InsertTailList(list, & egp->item);
}

void txreq_initialize(txreq_t * txreqp)
{
	InitializeListHead(& txreqp->edgepins);

	edgepin_initialize(& txreqp->edgepins, & txreqp->edgphandptt, hardware_get_ptt);// тангента, педаль;
	edgepin_initialize(& txreqp->edgepins, & txreqp->edgpcathwptt, cat_get_hwptt);	// CAT hw signals rts/dtr
	edgepin_initialize(& txreqp->edgepins, & txreqp->edgpelkeyptt, modetxrequest);	// break-in signals
	edgepin_initialize(& txreqp->edgepins, & txreqp->edgpexttune, hardware_get_tune);	// внешний запрос на выдачу несущей

	txreqp->state = TXREQST_RX;
}

/* переход на приём, сброс всех запросов */
static void
txreq_rx0(txreq_t * txreqp, const char * label)
{
	//dbg_putchar('-');
	if (label)
		bring_swr(label);
	txreqp->state = TXREQST_RX;
	// сбросить edge detectors
	PLIST_ENTRY t;
	for (t = txreqp->edgepins.Blink; t != & txreqp->edgepins; t = t->Blink)
	{
		edgepin_t * const p = CONTAINING_RECORD(t, edgepin_t, item);
		p->posedge = 0;
		p->negedge = 0;
		p->req = 0;
	}
}

/* Установка сиквенсору запроса на передачу.	*/
// проверка защит и запросов
static void
txreq_process0(txreq_t * txreqp)
{
#if WITHTX
	// todo: установка запроса на пердачу может быть вызвана ранее
	txreq_scaninputs(txreqp);
#if WITHBBOX && defined (WITHBBOXTX)
	const uint_fast8_t txreq = WITHBBOXTX;	// автоматический переход на передачу
	const uint_fast8_t tunereq = 0;
#else
	const uint_fast8_t txreq =
			txreqp->edgphandptt.req ||
			txreqp->edgpcathwptt.req ||
			txreqp->edgpelkeyptt.req ||
			0;
	const uint_fast8_t tunereq =
			txreqp->edgpexttune.req ||
			0;
#endif
	const uint_fast8_t rxreq =
			txreqp->edgphandptt.negedge ||
			txreqp->edgpcathwptt.negedge ||
			txreqp->edgpelkeyptt.negedge ||
			txreqp->edgpexttune.negedge ||
			0;

	if (0)
		;
	else if (rxreq)
		txreq_rx0(txreqp, NULL);	// просто переход на приём
	else if (tunereq)
	{
		//dbg_putchar('+');
		txreqp->state = TXREQST_TXTONE;
	}
	else if (txreq)
	{
		//dbg_putchar('+');
		txreqp->state = TXREQST_TX;
	}


	const uint_fast8_t txreqa = txreq_get_tx(txreqp);
	const uint_fast16_t txtot = param_val(& xgtxtot);	// ограгичение времени передачи
	if (0)
	{

	}
#if 1
	// Обработка защит передатчика
	else if (txreqa && txtot != 0 && gtxtimer >= txtot)
	{
		// ограничение времени передачи
		txreq_rx0(txreqp, "TOT");
	}
	else if (txreqa && hardware_get_txdisable())
	{
		// обработка аппаратного запрета передачи
		txreq_rx0(txreqp, "DIS");
	}
#endif
#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
	//PRINTF("gheatprot=%d,t=%d,max=%d\n", gheatprot, hamradio_get_PAtemp_value(), param_val(& xgtempvmax) * 10);
	else if (hamradio_get_PAtemp_value() == INT16_MAX)
	{
		// термодатчик не подключен
	}
	else if (txreqa && param_val(& xgheatprot) && hamradio_get_PAtemp_value() >= param_val(& xgtempvmax) * 10) // Градусы в десятых долях
	{
		// перегрев
		txreq_rx0(txreqp, "OVH");
	}
#endif /* (WITHTHERMOLEVEL || WITHTHERMOLEVEL2) */
#if (WITHSWRMTR || WITHSHOWSWRPWR) && WITHTX
	else if (txreqa && getactualdownpower(& txreqst0) == 0 && param_val(& xgswrprot))
	{
		const unsigned range = param_val(& xgswrlim) * SWRMIN / 10;
		//PRINTF("1 gswrprot=%d,t=%d,swr=%d\n", gswrprot, getactualdownpower(& txreqst0) == 0, get_swr_cached(4 * SWRMIN));
		if (get_swr_cached(range) >= (range))	// SWR >= 4.0
		{
			// защита по КСВ
			txreq_rx0(txreqp, "SWR");
		}
	}
#endif /* (WITHSWRMTR || WITHSHOWSWRPWR) */

#endif /* WITHTX */
}

void
txreq_process(void)
{
	txreq_t * const txreqp = & txreqst0;

	const uint_fast8_t oldhint = txreq_gethint(txreqp);
	txreq_process0(txreqp);	// проверка защит и запросов
	seq_txrequest(txreq_get_tx(txreqp));
	if (oldhint != txreq_gethint(txreqp) || gtx != seq_get_txstate())
		updateboard();	/* полная перенастройка (как после смены режима) */
}

uint_fast8_t txreq_gethint(const txreq_t * txreqp)
{
	return (uint_fast8_t) txreqp->state;
}
// Выход из режима - txreq_rx
void txreq_reqautotune(txreq_t * txreqp, uint_fast8_t v)
{
	const uint_fast8_t oldhint = txreq_gethint(txreqp);
	txreqp->state = v ? TXREQST_TXAUTOTUNE : txreqp->state;
	txreq_process0(txreqp);	// проверка защит и запросов
	if (oldhint != txreq_gethint(txreqp))
		updateboard();	/* полная перенастройка (как после смены режима) */
}

uint_fast8_t txreq_getreqautotune(const txreq_t * txreqp)
{
	return txreqp->state == TXREQST_TXAUTOTUNE;
}

void txreq_txtone(txreq_t * txreqp)
{
	const uint_fast8_t oldhint = txreq_gethint(txreqp);
	txreqp->state = TXREQST_TXTONE;
	txreq_process0(txreqp);	// проверка защит и запросов
	if (oldhint != txreq_gethint(txreqp))
		updateboard();	/* полная перенастройка (как после смены режима) */
}
/* возвращаем не-0, если есть запрос на tune от пользователя или CAT */
uint_fast8_t txreq_gettxtone(const txreq_t * txreqp)
{
	return txreqp->state == TXREQST_TXTONE;
}

void txreq_mox(txreq_t * txreqp)
{
	const uint_fast8_t oldhint = txreq_gethint(txreqp);
	txreqp->state = TXREQST_TX;
	txreq_process0(txreqp);	// проверка защит и запросов
	if (oldhint != txreq_gethint(txreqp))
		updateboard();	/* полная перенастройка (как после смены режима) */
}

uint_fast8_t txreq_get_tx(const txreq_t * txreqp)
{
	return txreqp->state != TXREQST_RX;
}

void txreq_rx(txreq_t * txreqp, const char * label)
{
	const uint_fast8_t oldhint = txreq_gethint(txreqp);
	txreq_rx0(txreqp, label);
	txreq_process0(txreqp);	// проверка защит и запросов
	if (oldhint != txreq_gethint(txreqp))
		updateboard();	/* полная перенастройка (как после смены режима) */
}

// передача с USB
void txreq_txdata(txreq_t * txreqp)
{
	const uint_fast8_t oldhint = txreq_gethint(txreqp);
	txreqp->state = TXREQST_TXDATA;
	txreq_process0(txreqp);	// проверка защит и запросов
	if (oldhint != txreq_gethint(txreqp))
		updateboard();	/* полная перенастройка (как после смены режима) */
}

uint_fast8_t txreq_gettxdata(const txreq_t * txreqp)
{
	return txreqp->state == TXREQST_TXDATA;
}

static void dpc_0p1_s_timer_fn(void * ctx)
{
	bringtimers();
	/* быстро меняющиеся значения с частым опорсом */
	doadcmirror();
	main_speed_diagnostics();
	looptests();		// Периодически вызывается в главном цикле - тесты
	gblinkphase = (gblinkphase + 1) % BLINKPERIOD;
}

#endif /* ! WITHISBOOTLOADER */

/* вызывается при запрещённых прерываниях. */
void
applowinitialize(void)
{
#if WITHCAT

	HARDWARE_CAT_INITIALIZE();

#endif /* WITHCAT */

#if WITHGNSS
	gnss_initialize();
#endif /* WITHGNSS */

#if WITHNMEA && WITHAUTOTUNER_UA1CEI

	nmeatuner_initialize();

#elif WITHNMEA

	nmeagnss_initialize();

#endif /* WITHNMEA */

#if WITHMODEM

	nmeamodem_initialize();

#endif /* WITHMODEM */

#if WITHMGLOOP
	ua1cei_magloop_initialize();
#endif /* WITHMGLOOP */


	buffers_initialize();

	txreq_initialize(& txreqst0);

#if WITHUSBHW
	if (bootloader_withusb())
		board_usb_initialize();		// USB device and host support
#endif /* WITHUSBHW */
	hardware_encoders_initialize();	//  todo: разобраться - вызов перенесен сюда из board_initialize - иначе не собирается под Cortex-A9.
	encoders_initialize();
#if WITHELKEY
	elkey_initialize();
#endif /* WITHELKEY */
	seq_initialize();
	vox_initialize();		/* подготовка работы задержек переключения приём-передача */
#if WITHSDHCHW
	//hardware_sdhost_initialize();	/* если есть аппаратный контрлллер SD CARD */
#endif /* WITHSDHCHW */

#if WITHDEBUG
	PRINTF("Most of hardware initialized.\n");
#endif
	//for (;;);
	//hardware_cw_diagnostics_noirq(1, 1, 0);	// 'S'
	//board_testsound_enable(0);	// Выключить 1 кГц на самоконтроле
}

#if defined (BOARD_BLINK_SETSTATE)
// Non-RTOS function
static void blinktest(void * ctx)
{
	static uint_fast8_t state;
	state = ! state;
	BOARD_BLINK_SETSTATE(state);
}

// RTOS thread
static int blinktest2(void * ctx)
{
#if WITHISBOOTLOADER
	const unsigned thalf = 100;	// Toggle every 100 ms
#else /* WITHISBOOTLOADER */
	const unsigned thalf = 500;	// Toggle every 500 ms
#endif /* WITHISBOOTLOADER */
	for (;;)
	{
		BOARD_BLINK_SETSTATE(1);
		local_delay_ms(thalf);
		BOARD_BLINK_SETSTATE(0);
		local_delay_ms(thalf);
	}
	return 0;
}

#endif /* defined (BOARD_BLINK_SETSTATE) */

static uint_fast8_t
keyboard_test(void)
{
	const hwtimcountfast_t t0 = timestamp_get_delta(0);
	const hwtimcountfast_t dt = timestamp_get_ms(1000);	// 1 second total
	do {
		if (kbd_is_tready() != 0)
			return 1;

	} while (timestamp_get_delta(t0) < dt);


	return 0;
}

#define MSGYCELLSPIX 128
/* вызывается при разрешённых прерываниях. */
// не-0: требуется сбросить NVRAM
static uint_fast8_t nvramdiags(void)
{
	uint_fast8_t resetconfig = 0;
#if ! LCDMODE_DUMMY
	gxdrawb_t dbv;	// framebuffer для выдачи диагностических сообщений
	gxdrawb_initialize(& dbv, colmain_fb_draw(), DIM_X, DIM_Y);
	gxstyle_t dbstylev;
	gxstyle_initialize(& dbstylev);
	gxstyle_setbgradius(& dbstylev, 0);	// без закруглений
	gxstyle_setbgbackoff(& dbstylev, 0, 0); // уменьшение размера плашки
#endif /* ! LCDMODE_DUMMY */
	uint_fast8_t mclearnvram;

	//hardware_cw_diagnostics(0, 1, 0);	// 'D'

	PRINTF(PSTR("nvramdiags() started.\n"));

	display_gpu_initialize();	// mdma/g2d/dma2d/gpu init

	display_hardware_initialize();
	display_reset();
	display_initialize();


	display2_initialize();	// проход по элементам с необходимостью инициализации
	//display2_needupdate();

	if (keyboard_test() == 0)
	{
		static const char msg  [] = "KBD fault";
#if WITHLCDBACKLIGHT
		board_set_bglight(0, WITHLCDBACKLIGHTMAX);	// включить подсветку
		board_update();		/* вывести забуферированные изменения в регистры */
#endif /* WITHLCDBACKLIGHT */
#if ! LCDMODE_DUMMY
		display2_fillbg(& dbv);
		display_text_pix(& dbv, 0, 0, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
		colmain_nextfb();
#endif /*  ! LCDMODE_DUMMY */
		PRINTF(PSTR("%s\n"), msg);
		for (;;)
		{
			watchdog_ping();
		}
	}
	PRINTF(PSTR("KBD ok\n"));

#if defined(NVRAM_TYPE) && (NVRAM_TYPE != NVRAM_TYPE_NOTHING)

	//PRINTF(PSTR("nvramdiags: NVRAM initialization started.\n"));

	mclearnvram = kbd_get_ishold(KIF_ERASE) != 0;
	//extmenu = kbd_get_ishold(KIF_EXTMENU);

	// проверить работу - потом закомментарит.
	if (sizeof (struct nvmap) > (NVRAM_END + 1))
	{
		// в случае отсутствия превышения размера этот кусок и переменная не комптилируются
		void wrong_NVRAM_END(void);

#if WITHLCDBACKLIGHT
		board_set_bglight(0, WITHLCDBACKLIGHTMAX);	// включить подсветку
		board_update();		/* вывести забуферированные изменения в регистры */
#endif /* WITHLCDBACKLIGHT */

#if ! LCDMODE_DUMMY
		char msg [32];
		local_snprintf_P(msg, ARRAY_SIZE(msg), "TOO LARGE nvmap %d", (int) sizeof (struct nvmap));

		display2_fillbg(& dbv);
		display_text_pix(& dbv, 0, 1, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
		colmain_nextfb();
#endif /* ! LCDMODE_DUMMY */

		wrong_NVRAM_END();
		//hardware_cw_diagnostics(0, 0, 0);	// 'S'
		for (;;)
		{
			watchdog_ping();
		}
	}
	else
	{
		// отладочная печать размера памяти, требуемого для хранения конфигурации
		/*
		static const char msg  [] = "nvmap size";

		display_menu_digit(sizeof (struct nvmap), 9, 0, 0);
		display_text(& dbv, 0, 0, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
		colmain_nextfb();
		local_delay_ms(2000);
		*/
	}

	nvram_initialize();	// write enable all nvram memory regions

#endif /* defined(NVRAM_TYPE) && (NVRAM_TYPE != NVRAM_TYPE_NOTHING) */

	//PRINTF(PSTR("nvramdiags: NVRAM initialization passed.\n"));

#if HARDWARE_IGNORENONVRAM

#elif NVRAM_TYPE == NVRAM_TYPE_FM25XXXX

	//PRINTF(PSTR("nvramdiags: NVRAM autodetection start.\n"));

	const uint_fast16_t erasekey = geterasekey();
	uint_fast8_t ab = 0;
	const uint_fast8_t ABMAX = 2;
	// проверка сигнатуры привсех возможных ab
	for (ab = 0; ab < ABMAX; ++ ab)
	{
		nvram_set_abytes(ab);
		if (verifynvramsignature() == 0)
			break;
	}
	if (ab >= ABMAX)
	{
		mclearnvram = 2;	/* ни при одном ab сигнатура не совпала */
	}

	if (mclearnvram)
	{
		/* есть запрос на стирание памяти - получаем подтверждение от оператора. */
		if (mclearnvram == 1)
		{
			uint_fast8_t kbch;

#if WITHLCDBACKLIGHT
			board_set_bglight(0, WITHLCDBACKLIGHTMAX);	// включить подсветку
			board_update();		/* вывести забуферированные изменения в регистры */
#endif /* WITHLCDBACKLIGHT */

#if ! LCDMODE_DUMMY
			static const char msg [] = "ERASE: Press SPL";
			display2_fillbg(& dbv);
			display_text(& dbv, 0, 0, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
			colmain_nextfb();
#endif /* ! LCDMODE_DUMMY */

			for (;;)
			{
				while (kbd_scan(& kbch) == 0)
				{
					watchdog_ping();
				}
				PRINTF("wkbch=0x%02X (%u)\n", (unsigned) kbch, (unsigned) kbch);
				if (kbch == erasekey)
					break;
				if (kbch == KBD_CODE_SPLIT_HOLDED)
					continue;
				return 0;
			}
			//display2_needupdate();
		}
		/* есть запрос на стирание памяти - опять перебираем все ab */
		for (ab = 0; ab < ABMAX; ++ ab)
		{
			nvram_set_abytes(ab);
			/* стирание всей памяти */
			PRINTF("nvramdiags: NVRAM initialization: erase NVRAM - %u bytes.\n", (unsigned) sizeof (struct nvmap));
			uint_least16_t i;
			for (i = 0; i < sizeof (struct nvmap); ++ i)
				save_i8(i, 0xFF);

			initnvrampattern();

			if (verifynvrampattern() == 0)
				break;						// прочиталось!
		}
		if (ab >= ABMAX)
		{
			// в случае неправильно работающего NVRAM зависаем
			PRINTF(PSTR("nvramdiags: NVRAM initialization: wrong NVRAM pattern in any address sizes.\n"));

#if WITHLCDBACKLIGHT
			board_set_bglight(0, WITHLCDBACKLIGHTMAX);	// включить подсветку
			board_update();		/* вывести забуферированные изменения в регистры */
#endif /* WITHLCDBACKLIGHT */

#if ! LCDMODE_DUMMY
			char msg [32];
			local_snprintf_P(msg, ARRAY_SIZE(msg), "NVRAM fault1 %d", (int) (NVRAM_END + 1));
			display2_fillbg(& dbv);
			display_text(& dbv, 0, 0, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
			display_text(& dbv, 10, 20, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
			colmain_nextfb();
#endif /* ! LCDMODE_DUMMY */

			PRINTF(PSTR("NVRAM fault1\n"));
			for (;;)
			{
				watchdog_ping();
			}
		}
		resetconfig = 1;
		initnvramsignature();
		//extmenu = 1;	/* сразу включаем инженерный режим - без перезагрузки доступны все пункты */
	}

#else /* NVRAM_TYPE == NVRAM_TYPE_FM25XXXX */

	//PRINTF(PSTR("nvramdiags: NVRAM(BKPSRAM/CPU EEPROM/SPI MEMORY) initialization: verify NVRAM signature.\n"));

	const uint_fast16_t erasekey = geterasekey();
	if (verifynvramsignature())
		mclearnvram = 2;

	//PRINTF(PSTR("nvramdiags: NVRAM initialization: work on NVRAM signature, mclearnvram=%d\n"), mclearnvram);

	if (mclearnvram != 0)
	{
		if (mclearnvram == 1)
		{
			uint_fast16_t kbch;

#if WITHLCDBACKLIGHT
			board_set_bglight(0, WITHLCDBACKLIGHTMAX);	// включить подсветку
			board_update();		/* вывести забуферированные изменения в регистры */
#endif /* WITHLCDBACKLIGHT */

#if ! LCDMODE_DUMMY
			static const char msg [] = "ERASE: Press SPL";
			display2_fillbg(& dbv);
			display_text_pix(& dbv, 0, 0, msg, strlen(msg) * 16, MSGYCELLSPIX, & dbstylev);
			colmain_nextfb();
#endif /* ! LCDMODE_DUMMY */

			for (;;)
			{
				while (kbd_scan(& kbch) == 0)
				{
					watchdog_ping();
				}
				PRINTF("kbch=0x%02X (%u)\n", (unsigned) kbch, (unsigned) kbch);
				if (kbch == erasekey)
					break;
				if (kbch == KBD_CODE_SPLIT_HOLDED)
					continue;
				return 0;
			}
			//display2_needupdate();
		}

		PRINTF("nvramdiags: NVRAM initialization: erase NVRAM - %u bytes.\n", (unsigned) sizeof (struct nvmap));
		/* стирание всей памяти */
		uint_least16_t i;
		for (i = 0; i < sizeof (struct nvmap); ++ i)
			save_i8(i, 0xFF);

		//PRINTF(PSTR("nvramdiags: NVRAM initialization: write NVRAM pattern.\n"));
		initnvrampattern();
		//PRINTF(PSTR("nvramdiags: NVRAM initialization: verify NVRAM pattern.\n"));

		if (verifynvrampattern())
		{
			PRINTF(PSTR("nvramdiags: NVRAM initialization: wrong NVRAM pattern.\n"));
			// проверяем только что записанную сигнатуру
			// в случае неправильно работающего NVRAM зависаем

#if WITHLCDBACKLIGHT
			board_set_bglight(0, WITHLCDBACKLIGHTMAX);	// включить подсветку
			board_update();		/* вывести забуферированные изменения в регистры */
#endif /* WITHLCDBACKLIGHT */

#if ! LCDMODE_DUMMY
			char msg [32];
			const int n = local_snprintf_P(msg, ARRAY_SIZE(msg), "NVRAM fault %d", (int) (NVRAM_END + 1));
			display2_fillbg(& dbv);
			PRINTF("Error: '%s'\n", msg);
			display_text_pix(& dbv, 0, 0, msg, n * 16, MSGYCELLSPIX, & dbstylev);
			display_text_pix(& dbv, 32, 32, msg, n * 16, MSGYCELLSPIX, & dbstylev);
			colmain_nextfb();
#endif /* ! LCDMODE_DUMMY */

			for (;;)
				;
		}

		resetconfig = 1;
		//PRINTF(PSTR("nvramdiags: NVRAM initialization: write NVRAM signature.\n"));
		initnvramsignature();
		//extmenu = 1;	/* сразу включаем инженерный режим - без перезагрузки доступны все пункты */
	}
	//blinkmain();
#endif /* NVRAM_TYPE == NVRAM_TYPE_FM25XXXX */

	(void) mclearnvram;

#if WITHDEBUG
	PRINTF("nvramdiags: finished.\n");
#endif
	return resetconfig;
}


enum tnrstate
{
	TUNERSTATE_0,
	TUNERSTATE_01,
	TUNERSTATE_1,
	TUNERSTATE_2,
	TUNERSTATE_DONE,
	TUNERSTATE_ABORTING,
};

static enum tnrstate tunerstate = TUNERSTATE_0;


// работа в машине состояний тюнера
// возврат STTE_OK для перехода на следующее состояние
// возврат STTE_BUSY - продолжаем тут
static STTE_t hamradio_tune_step(void)
{
#if WITHAUTOTUNER
	switch (tunerstate)
	{
	case TUNERSTATE_0:
		updateboard();
		auto_tune0_init();
		tunerstate = TUNERSTATE_01;
		break;

	case TUNERSTATE_01:
		switch (auto_tune0())
		{
		case PHASE_ABORT:
			tunerstate = TUNERSTATE_ABORTING;
			break;
		case PHASE_DONE:
			auto_tune1_init();
			tunerstate = TUNERSTATE_1;
			break;
		default:
			// keep state
			break;
		}
		break;

	case TUNERSTATE_1:
		switch (auto_tune1())
		{
		case PHASE_ABORT:
			tunerstate = TUNERSTATE_ABORTING;
			break;
		case PHASE_DONE:
			auto_tune2_init();
			tunerstate = TUNERSTATE_2;
			break;
		default:
			// keep state
			break;
		}
		break;

	case TUNERSTATE_2:
		auto_tune2();	// save to nvram
		tunerstate = TUNERSTATE_DONE;
		break;

	case TUNERSTATE_ABORTING:
		auto_tune3();	// restore tuner state from saved
		txreq_rx(& txreqst0, NULL);
		updateboard();
		tunerstate = TUNERSTATE_0;
//		{
//			// прочистить очередь сообщений
//			for (;;)
//			{
//				uint_fast16_t kbch;
//				uint_fast8_t kbready;
//				processmessages(& kbch, & kbready);
//				if (kbready == 0)
//					break;
//			}
//		}
		break;

	case TUNERSTATE_DONE:
		txreq_rx(& txreqst0, NULL);
		updateboard();
		tunerstate = TUNERSTATE_0;
		break;

	default:
		break;
	}

	return tunerstate == TUNERSTATE_0 ? STTE_OK : STTE_BUSY;

#else /* WITHAUTOTUNER */
	return STTE_OK;
#endif /* WITHAUTOTUNER */
}

#if WITHRTOS

static volatile uint32_t tuner_control;

static int tuner_thread(void * ctx)
{
	(void) ctx;	// unused parameter
	for (;;)
	{
		if (local_wait32mask(& tuner_control, 0x01, 0x01, LOCAL_WAITINFINITY))
			continue;
		while (hamradio_tune_step() == STTE_BUSY)
			;
		tuner_control = 0;
	}
}
#endif /* WITHRTOS */

#if WITHDEBUG


__WEAK void modem_spool(void * ctx) {
	(void) ctx;	// unused parameter

}
__WEAK void modem_send(uint_fast8_t c) {}

#if defined DE_TOP && 0
static void testadd(int d)
{
	DE_TOP->DE2TCON_MUX += d;
	PRINTF("DE_TOP->DE2TCON_MUX=0x%08X\n", (unsigned) DE_TOP->DE2TCON_MUX);
//
//	unsigned i;
//	for (i = 0; i < 0x10000; ++ i)
//	{
//		DE_TOP->DE2TCON_MUX = i;
//		PRINTF("DE_TOP->DE2TCON_MUX=0x%08X\n", (unsigned) DE_TOP->DE2TCON_MUX);
//
//	}
}
#endif
static void keyspoolprocess(void * ctx)
{
	(void) ctx;	// unused parameter
#if ! defined (HAVE_BTSTACK_STDIN)

	modem_spool(NULL);

#if 0
	uint_fast16_t dtmfch;
	if (dtmf_scan((& dtmfch)))
	{
		PRINTF("dtmfkey=%02X\n", (unsigned char) dtmfch);
	}
#endif
	/* здесь можно добавить обработку каких-либо команд с debug порта */
	char c;
	if (dbg_getchar(& c))
	{
		modem_send(c);
		switch (c)
		{
		case 0x00:
			break;
		default:
			PRINTF("key=%02X\n", (unsigned char) c);
			break;
		case 'v':
#if defined TCONLCD_PTR && 0
	    	PRINTF("LCD_DEBUG_REG=%08X ", (unsigned) TCONLCD_PTR->LCD_DEBUG_REG);
#endif /* TCONLCD_PTR */
#if defined TCONTV_PTR && 0
	    	PRINTF("TV_DEBUG_REG=%08X ", (unsigned) TCONTV_PTR->TV_DEBUG_REG);
#endif /* TCONTV_PTR */
	    	PRINTF("\n");
			break;
		case 'x':
			//modemsendchar('#');
			modemsendchar('1');
			modemsendchar(' ');
			modemsendchar('U');
			modemsendchar('A');
			modemsendchar('1');
			modemsendchar('A');
			modemsendchar('R');
			modemsendchar('N');
			modemsendchar(' ');
			break;
#if defined DE_TOP && 0
		case '+':
			testadd(+ 1);
			break;
		case '-':
			testadd(- 1);
			break;
		case '*':
			testadd(+ 16);
			break;
		case '/':
			testadd(- 16);
			break;
#endif
#if 1//WITHRTOS
		case 't':
			tasks_print();
			break;
#endif /* WITHRTOS */
#if 0
		case 'd':
			if (swrsim < 30)
				++ swrsim;
			PRINTF("swrsim=%d\n", swrsim);
			break;
		case 's':
			if (swrsim > 0)
				-- swrsim;
			PRINTF("swrsim=%d\n", swrsim);
			break;
#endif
#if WITHMENU
		case 'm':
			PRINTF("menu items:\n");
			menu_print();
			PRINTF("menu items end\n");
			break;
#endif /* WITHMENU */
#if __riscv
		case ' ':
			{
				uint64_t v = csr_read_mcycle();
				static uint64_t v0;
				PRINTF("%lu\n", (long) (v - v0) / 1000000);
				v0 = v;
			}
			break;
#endif /* __riscv */
#if WITHUSBHOST_HIGHSPEEDULPI && 0
		case 'u':
			PRINTF("hkey:\n");
			ulpi_chip_debug();
			break;
#endif /* WITHUSBHOST_HIGHSPEEDULPI */
#if WITHWAVPLAYER || WITHSENDWAV
		case 'p':
			PRINTF(PSTR("Play test file\n"));
			playwavfile(FATFSAUDIORECDISK_NAME "1.wav");
			break;
#endif /* WITHWAVPLAYER */
		}
	}

#endif /* ! defined (HAVE_BTSTACK_STDIN) */
}
#endif /* WITHDEBUG */

#if ! WITHISBOOTLOADER

/* вызов обработчиков, зависящих от режима отображения */
static void processallevents(inputevent_t * ev)
{
	const struct menudef * mp;
	dctx_t dctx;
	dctx.type = DCTX_EVENT;
	dctx.pv = ev;
	if (0)
		;
#if WITHMENU
	else if (getinmenu(& mp))
	{
		display2_event(1, actpageix(), & dctx);			/* вызов обработчиков, зависящих от режима отображения */
	}
#endif /* WITHMENU */
	else
	{
		display2_event(0, actpageix(), & dctx);			/* вызов обработчиков, зависящих от режима отображения */
	}
}
// User-mode function. Вызывается для выполнения latch спектра и панорамы
static void
dpc_displatch_timer_fn(void * ctx)
{
	(void) ctx;
	IRQL_t oldIrql;
	//IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
	display2_latch();
	//IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
}

// User-mode function. Вызывается для выполнения latch спектра и панорамы
static void
dpc_displatch_refresh_fn(void * ctx)
{
	(void) ctx;

	const struct menudef * mp;
	if (0)
	{

	}
#if WITHDIRECTFREQENER
	else if (editfreqmode)
	{
		const uint_fast8_t bi = getbankindex_tx(gtx);
		vindex_t vi = getvfoindex(bi);

		editfreq2_t ef;

		ef.freq = gdialfreqs [bi];
		ef.blinkpos = blinkpos;
		ef.blinkstate = blinkstate;

		dctx_t dctx;
		dctx.type = DCTX_FREQ;
		dctx.pv = & ef;

		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
		display2_bgprocess(0, actpageix(), & dctx);			/* выполнение шагов state machine отображения дисплея */
		IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
	}
#endif
#if WITHMENU
	else if (getinmenu(& mp))
	{
		dctx_t dctx;
		dctx.type = DCTX_MENU;
		dctx.pv = mp;

		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
		display2_bgprocess(1, actpageix(), & dctx);			/* выполнение шагов state machine отображения дисплея */
		IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
	}
#endif /* WITHMENU */
	else
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& boardupdatelock, & oldIrql, BRDSYS_IRQL);
		display2_bgprocess(0, actpageix(), NULL);			/* выполнение шагов state machine отображения дисплея */
		IRQLSPIN_UNLOCK(& boardupdatelock, oldIrql);
	}
}

// user-mode processing
// вызывается по DPC в главном цикле core 0
static void
appspoolprocess(void * ctx)
{
	(void) ctx;
#if WITHLCDBACKLIGHT || WITHKBDBACKLIGHT
	// обработать запрос на обновление состояния аппаратуры из user mode программы
	if (dimmstatechanged != 0)
	{
		dimmstatechanged = 0;
		updateboard();
	}
#endif /* WITHLCDBACKLIGHT || WITHKBDBACKLIGHT */
#if WITHFANTIMER
	// обработать запрос на обновление состояния аппаратуры из user mode программы
	if (fanpaflagch != 0)
	{
		fanpaflagch = 0;
		updateboard();
	}
#endif /* WITHFANTIMER */
#if WITHSLEEPTIMER
	// обработать запрос на обновление состояния аппаратуры из user mode программы
	if (sleepstatechanged != 0)
	{
		sleepstatechanged = 0;
		updateboard();
	}
#endif /* WITHSLEEPTIMER */
}

//
//// работа в машине состояний меню
//// STTE_OK - вышли из меню.
//// STTE_BUSY - продолжаем работу с мену
//static STTE_t hamradio_menu_step(void)
//{
//	ginmenu = 0;
//	return STTE_OK;
//}

static uint_fast8_t knobsmodfreq(
	int_fast32_t nrotate,	// сколько шагов
	int_fast32_t step, int_fast32_t jumpsize,	// параметры ускорения
	uint_fast8_t bi	// vfo bank index
	)
{
	uint_fast32_t * const piknob = & gdialfreqs [bi];
	/* Обработка накопленного количества импульсов от валкодера */
	if (nrotate != 0)
	{
		* piknob = modifyfreq(* piknob, nrotate, step, jumpsize, tune_bottom(bi), tune_top(bi));
		return 1;
	}
	else
	{
		return 0;
	}
}

static uint_fast8_t performtune(
	int_fast32_t nrotate_main, int_fast32_t step_main, uint_fast8_t jumpsize_main,
	int_fast32_t nrotate_sub, int_fast32_t step_sub, uint_fast8_t jumpsize_sub,
	uint_fast8_t splitmode
	)
{
	uint_fast8_t freqchanged = 0;
	const uint_fast8_t bi_main = getbankindex_ab_fordisplay(0);		/* состояние выбора банков может измениться */
	const uint_fast8_t bi_sub = getbankindex_ab_fordisplay(1);		/* состояние выбора банков может измениться */
	const uint_fast8_t unlocked = glocks [bi_main] == 0;
	switch (param_val(& xgsplitmode))
	{
	case VFOMODES_OFF:
	case VFOMODES_SPLIT:
		if (unlocked)
		{
			freqchanged |= knobsmodfreq(nrotate_main, step_main, jumpsize_main, bi_main);
	#if ! WITHTOUCHGUI
			freqchanged |= knobsmodfreq(nrotate_sub, step_sub, jumpsize_sub, bi_sub);
	#endif /* ! WITHTOUCHGUI */
		}
		break;
	case VFOMODES_RIT:
	case VFOMODES_XIT:
		if (unlocked)
		{
			freqchanged |= knobsmodfreq(nrotate_main, step_main, jumpsize_main, bi_main);
		}
		param_rotate(& xgritxitoffset, nrotate_sub * step_sub * jumpsize_sub);
		//gritoffset = modifyfreq(gritoffset, nrotate_sub, step_sub, jumpsize_sub, - RITXITDELTA, + RITXITDELTA + step_sub);
		freqchanged = freqchanged || (nrotate_sub != 0);
		break;
	}
	if (freqchanged)
	{
		//PRINTF("gritoffset=%d, gxitoffset=%d\n", (int) gritoffset, (int) gxitoffset);
	}
	return freqchanged;
}

enum
{
	//STHTL_IDLE,
	STHRL_RXTX,
	STHRL_RXTX_FQCHANGED,
	STHRL_TUNE,
	STHRL_MENU,
	//
	STHRL_count
};

static uint_fast8_t sthrl = STHRL_RXTX;

/* Возвращаем не-0, если было изменение частоты настройки */
static uint_fast8_t
processmainloopTuneKnobs(inputevent_t * ev)
{
	uint_fast8_t freqchanged = 0;
	//const uint_fast8_t locked = glocks [getbankindex_ab_forcontrols(0)];
	uint_fast8_t jumpsize_main;
	uint_fast8_t jumpsize_sub;

#if WITHENCODER

	/* переход по частоте - шаг берётся из gstep_ENC_MAIN */
#if WITHBBOX && defined (WITHBBOXFREQ)
	int_fast32_t nrotate_main = 0;	// ignore encoder
	int_fast32_t nrotate_sub = 0;	// ignore encoder
	uint_fast16_t step_main = 10;
	uint_fast16_t step_sub = 10;
#elif WITHENCODER_SUB
	int_fast32_t nrotate_main = event_getRotateAccelerated(& ev->encMAIN, & jumpsize_main);
	int_fast32_t nrotate_sub = event_getRotateAccelerated(& ev->encSUB, & jumpsize_sub);
	uint_fast16_t step_main = ev->encMAIN.step;
	uint_fast16_t step_sub = ev->encSUB.step;
#elif WITHENCODER2
	int_fast32_t nrotate_main = event_getRotateAccelerated(& ev->encMAIN, & jumpsize_main);
	int_fast32_t nrotate_sub = event_getRotateAccelerated(& ev->encFN, & jumpsize_sub);
	uint_fast16_t step_main = ev->encMAIN.step;
	uint_fast16_t step_sub = ev->encFN.step;
#else
	int_fast32_t nrotate_main = event_getRotateAccelerated(& ev->encMAIN, & jumpsize_main);
	int_fast32_t nrotate_sub = 0;
	uint_fast16_t step_main = ev->encMAIN.step;
	uint_fast16_t step_sub = 0;
#endif
	(void) step_sub;

	// обработка меню FN, если выключено - работает как перестройка частоты с крупным шагом
	if (uif_encoder2_rotate(nrotate_sub))
	{
		freqchanged = 1;
		nrotate_sub = 0;
#if WITHTOUCHGUI
		hamradio_gui_enc2_update();
		//display2_needupdate();
#else /* WITHTOUCHGUI */
		//display2_needupdate();			/* Обновление дисплея - всё, включая частоту */
#endif /* WITHTOUCHGUI */
	}
	const int_fast32_t splitmode = param_val(& xgsplitmode);
#if WITHTOUCHGUI && WITHENCODER2
	freqchanged |= performtune(nrotate_main, step_main, jumpsize_main, 0, step_sub, jumpsize_sub, splitmode);
	gui_set_encoder2_rotate(nrotate_sub);
	freqchanged = freqchanged || !! nrotate_sub;
#else
	freqchanged = performtune(nrotate_main, step_main, jumpsize_main, nrotate_sub, step_sub, jumpsize_sub, splitmode);
#endif /* WITHTOUCHGUI && WITHENCODER2 */


#else /* WITHENCODER */

#endif /* WITHENCODER */

#if 0 && CPUSTYLE_XC7Z		// тестовая прокрутка частоты
	hamradio_set_freq(hamradio_get_freq_rx() + 1);
	freqchanged = 1;
#endif

	if (freqchanged)
	{
		bring_tuneA();	// Начать отображение текущей частоты на водопаде
		bring_tuneB();	// Начать отображение текущей частоты на водопаде
	}
	return freqchanged;
}

// получить шаг перестройки в герцах для режима, действующего для bi
static int_fast32_t
getmodestep(uint_fast8_t bi)
{
	if (param_val(& xgusefast))
		return 500;
	const struct modetempl * const pmodet = getmodetempl(getsubmode(bi));
#if WITHENCODER
	return pmodet->step10 [!! param_val(& xgbigstep)] * 10;
#else
	return pmodet->step10 [0] * 10;
#endif
}

static int_fast32_t
scaledialres(int_fast32_t res)
{
	return param_val(& xgusefast) ? res * 10 : res;
}

// производится на каждом цикле получения состояния органов управления
static void inputevent_init(inputevent_t * e)
{
	keyevent_initialize(& e->frontkeyevent);
	keyevent_initialize(& e->dtmfkeyevent);
	mouseevent_initialize(& e->mouse);

#if WITHENCODER
	knobevent_initialize(& e->encMAIN, & encoder1, getmodestep(getbankindex_ab_forcontrols(0)), scaledialres(param_val(& xgdialspeedmain100) * 100));
#if WITHENCODER_SUB
	knobevent_initialize(& e->encSUB, & encoder_sub, getmodestep(getbankindex_ab_forcontrols(1)), scaledialres(param_val(& xgdialspeedsub100) * 100));
#endif /* WITHENCODER_SUB */
#if WITHENCODER2
	knobevent_initialize2(& e->encFN, & encoder2, param_val(& xgenc2div));
#endif /* WITHENCODER2 */
#if WITHENCODER_1F
	knobevent_initialize2(& e->encF1, & encoder_ENC1F, BOARD_ENC1F_DIVIDE);
#endif /* WITHENCODER_1F */
#if WITHENCODER_2F
	knobevent_initialize2(& e->encF2, & encoder_ENC2F, BOARD_ENC2F_DIVIDE);
#endif /* WITHENCODER_2F */
#if WITHENCODER_3F
	knobevent_initialize2(& e->encF3, & encoder_ENC3F, BOARD_ENC3F_DIVIDE);
#endif /* WITHENCODER_3F */
#if WITHENCODER_4F
	knobevent_initialize2(& e->encF4, & encoder_ENC4F, BOARD_ENC4F_DIVIDE);
#endif /* WITHENCODER_4F */
#endif /* WITHENCODER */
}

static void inputevent_fill(inputevent_t * e, uint_fast8_t locked)
{
	processmessages(& e->frontkeyevent.kbch, & e->frontkeyevent.kbready);
	wakeup_on_keyevent(& e->frontkeyevent);

	e->dtmfkeyevent.kbready = dtmf_scan(& e->dtmfkeyevent.kbch);
	wakeup_on_keyevent(& e->dtmfkeyevent);

	if (e->dtmfkeyevent.kbready)
	{
		PRINTF("dtmfkey=%02X\n", (unsigned char) e->dtmfkeyevent.kbch);
	}

#if WITHENCODER
	// main encoder

	e->encMAIN.delta = encoder_getrotatehires(e->encMAIN.enc, & e->encMAIN.jumpsize);
	wakeup_on_knobevent(& e->encMAIN);
#if WITHENCODER_SUB
	e->encSUB.delta = encoder_getrotatehires(e->encSUB.enc, & e->encSUB.jumpsize);
	wakeup_on_knobevent(& e->encSUB);
#endif /* WITHENCODER_SUB */
#if WITHENCODER2
	e->encFN.delta = encoder_get_delta(e->encFN.enc);
	e->encFN.jumpsize = 1;
	wakeup_on_knobevent(& e->encFN);
#endif /* WITHENCODER2 */
#if WITHENCODER_1F
	e->encF1.delta = encoder_get_delta(e->encF1.enc);
	e->encF1.jumpsize = 0;
	wakeup_on_knobevent(& e->encF1);
#endif /* WITHENCODER_1F */
#if WITHENCODER_2F
	e->encF2.delta = encoder_get_delta(e->encF2.enc);
	e->encF2.jumpsize = 0;
	wakeup_on_knobevent(& e->encF2);
#endif /* WITHENCODER_2F */
#if WITHENCODER_3F
	e->encF3.delta = encoder_get_delta(e->encF3.enc);
	e->encF3.jumpsize = 0;
	wakeup_on_knobevent(& e->encF3);
#endif /* WITHENCODER_3F */
#if WITHENCODER_4F
	e->encF4.delta = encoder_get_delta(e->encF4.enc);
	e->encF4.jumpsize = 0;
	wakeup_on_knobevent(& e->encF4);
#endif /* WITHENCODER_4F */
#endif /* WITHENCODER */

	/* блокировка всего управления, а не только перестройки */
#if WITHLOCKFULL
	if (locked && e->frontkeyevent.kbready && e->frontkeyevent.kbch != KBD_CODE_LOCK)
	{
		e->frontkeyevent.kbready = 0;
	}
	if (locked)
	{
		e->encMAIN.delta = 0;
		e->encSUB.delta = 0;
		e->encF1.delta = 0;
		e->encF2.delta = 0;
		e->encF3.delta = 0;
		e->encF4.delta = 0;
	}
#endif
}

// обработка органов управления когда находимся в основном экране
// вызывается из processallevents()
void display2_eventmain(const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx, dcbg_t * pbg)
{
	inputevent_t * const ev = (inputevent_t *) pctx->pv;
	ASSERT(pctx->type == DCTX_EVENT);
	uint_fast8_t changedhw = 0;
	uint_fast8_t changedfq = 0;
	//
	changedhw |= processanyF1_F2_knobs_buttons(ev);
	changedhw |= processmainFNknobs(ev);
	changedhw |= processmainloopkeyboard(ev);
	changedfq |= processmainloopTuneKnobs(ev);

	if (changedfq || changedhw)
	{
		updateboard();
	}
	else if (changedfq)
	{

		updateboard_freq();	/* частичная перенастройка - без смены режима работы. может вызвать полную перенастройку */
	}
	if (changedfq)
	{
		// Ограничение по скорости обновления дисплея уже заложено в него
		sthrl = STHRL_RXTX_FQCHANGED;
	}
}

// обработка органов управления когда находимся в основном экране
// вызывается из processallevents()
void display2_eventmenu(const gxdrawb_t * db,
		uint_fast16_t x0pix, uint_fast16_t y0pix, uint_fast16_t xspanpix, uint_fast16_t yspanpix,
		dctx_t * pctx, dcbg_t * pbg)
{
	inputevent_t * const ev = (inputevent_t *) pctx->pv;
	ASSERT(pctx->type == DCTX_EVENT);
	//
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t firstitem = gmenufirstitem [gmenulevel];
	uint_fast16_t lastitem = gmenulastitem [gmenulevel];
	const struct menudef * mp = gmp0;
	uint_fast16_t menupos = mp - pmd->menutable;
	multimenuwnd_t window;
	const uint_fast8_t itemmask = gmenulevel ? ITEM_VALUE : ITEM_GROUP;
	const uint_fast8_t submode = getsubmode(bi);
	const uint_fast8_t mode = submodes [submode].mode;
	uint_fast8_t changed = 0;

	display2_getmultimenu(& window);
	changed |= processanyF1_F2_knobs_buttons(ev);

#if WITHENCODER
	/* редактирование значения с помощью поворота валкодера. */
	if (param_rotate_knob(mp->pd, & ev->encMAIN, NULL))	// модификация и сохранение параметра
		changed = 1;

#if WITHENCODER_1F
	{
		const int_least32_t delta = event_getRotate(& ev->encF1);
		if (delta)
		{
			const encfnitem_t * const ei = & enclabelsENC1FN [param_val(& xenc1f_sel)];
			bring_enc1f();
			ASSERT(ei->ondelta);
			changed |= ei->ondelta(ei->ctx, delta);
		}
	}
#endif /* WITHENCODER_1F */
#if WITHENCODER_2F
	{
		const int_least32_t delta = event_getRotate(& ev->encF2);
		if (delta)
		{
			const encfnitem_t * const ei = & enclabelsENC2FN [param_val(& xenc2f_sel)];
			bring_enc2f();
			ASSERT(ei->ondelta);
			changed |= ei->ondelta(ei->ctx, delta);
		}
	}
#endif /* WITHENCODER_2F */

#if WITHENCODER_3F
	if (! ev->frontkeyevent.kbready)
	{
		processknobmenunavigation(ev, & ev->encF3, bring_enc3f);	// перемещение по меню с помощью энкодера - формирует клавишные события
	}
#elif WITHENCODER2
	if (! ev->frontkeyevent.kbready)
	{
		processknobmenunavigation(ev, & ev->encFN, NULL); // перемещение по меню также с помощью 2го энкодера
	}
#endif /* WITHENCODER2 */

#if WITHENCODER_4F
	/* редактирование параметра в пункте меню */
	/* редактирование значения с помощью поворота валкодера. */
	if (param_rotate_knob(mp->pd, & ev->encF4, bring_enc4f))	// модификация и сохранение параметра
		changed = 1;
#endif /* WITHENCODER_4F */

#endif /* WITHENCODER */

	if (ev->frontkeyevent.kbready)
	{
		switch (ev->frontkeyevent.kbch)
		{
		default:
			break;

		case KBD_CODE_DISPMODE:
		case KBD_ENC2_PRESS:
			if (gmenulevel == 0)
			{
				/* выход из меню */
				setinmenu(0, NULL);
				updateboard2();			/* настройки валкодера и цветовой схемы дисплея. */
				encoders_clear();		// предотвратить переход по частоте после изменения паарметров (накопленные delta)
			}
			else if (gmenulevel != 0)
			{
				gmenulevel = 0;
				do
				{
					/* найти группу в которой находимся */
					menupos = calc_prev(menupos, 0, pmd->menusize - 1);
					mp = & pmd->menutable [menupos];
				}
				while (ismenukinddp(mp->pd, ITEM_VALUE));
				setinmenu(1, mp);
			}
			ev->frontkeyevent.kbready = 0;
			break;

		case KBD_CODE_MENU:
		case KBD_ENC2_HOLD:
			if (gmenulevel == 0 && ismenukinddp(mp->pd, ITEM_GROUP))
			{
				/* вход в подменю */
				const uint_fast16_t first = menupos + 1;	/* следующий за текущим пунктом */
				const uint_fast16_t last = menulooklast(pmd, first);

				if (ismenukinddp(pmd->menutable [first].pd, ITEM_VALUE))
				{
				#if defined (RTC1_TYPE)
					getstamprtc();
				#endif /* defined (RTC1_TYPE) */
					// войти в подменю
					gmenulevel = 1;
					gmpgroup = mp;
					gposnvram = mp->pd->qnvram;	// место в памяти с позицией в текущей группе
					menupos = loadvfy16up(gposnvram, first, last, first);
					setinmenu(1, & pmd->menutable [menupos]);
					gmenufirstitem [1] = first;
					gmenulastitem [1] = last;
				}
				else
				{
					// группа без пунктов?
				}
			}
			ev->frontkeyevent.kbready = 0;
			break;

	//	case KBD_CODE_LOCK:
	//		savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
	//		uif_key_lockencoder();
	//		return 1;	// требуется обновление индикатора
	#if WITHDISPLAYSNAPSHOT && WITHUSEAUDIOREC
		case KBD_CODE_LOCK_HOLDED:
			/* запись видимого изображения */
			display_snapshot_req();
			break;
	#endif /* WITHDISPLAYSNAPSHOT && WITHUSEAUDIOREC */

		case KBD_CODE_POWEROFF:
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			uif_pwbutton_press();
			ev->frontkeyevent.kbready = 0;
			changed = 1;
			break;

		case KBD_CODE_LDSPTGL:
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			uif_key_loudsp();
			ev->frontkeyevent.kbready = 0;
			break;

	#if WITHTX
		case KBD_CODE_MOX:
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			/* выключить режим настройки или приём/передача */
			uif_key_moxclick();
			ev->frontkeyevent.kbready = 0;
			changed = 1;
			break;

		case KBD_CODE_TXTUNE:
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			/* выключить режим настройки или приём/передача */
			uif_key_tune();
			changed = 1;
			break;

	#if WITHAUTOTUNER
		case KBD_CODE_ATUSTART:
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			uif_key_atunerstart();
			ev->frontkeyevent.kbready = 0;
			changed = 1;
			break;

		case KBD_CODE_ATUBYPASS:
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			uif_key_bypasstoggle();
			ev->frontkeyevent.kbready = 0;
			changed = 1;
			break;
	#endif /* WITHAUTOTUNER */

	#endif /* WITHTX */

		case KBD_CODE_BAND_DOWN:
	#if WITHENCODER2 || WITHENCODER_4F
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			/* переход на следующий (с большей частотой) диапазон или на шаг general coverage */
			uif_key_click_banddown();
			ev->frontkeyevent.kbready = 0;
	#endif /* WITHENCODER2 || WITHENCODER_4F */
			break;

		case KBD_CODE_MENU_DOWN:
			/* переход на предыдущий пункт/группу меню */
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			do
			{
				/* проход по определённому типу элементов (itemmask) */
				menupos = calc_dir(! window.reverse, menupos, firstitem, lastitem);
				mp = & pmd->menutable [menupos];
			}
			while (! ismenukinddp(mp->pd, itemmask));
			goto menuswitch;

		case KBD_CODE_BAND_UP:
	#if WITHENCODER2 || WITHENCODER_4F
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			/* переход на следующий (с большей частотой) диапазон или на шаг general coverage */
			uif_key_click_bandup();
			ev->frontkeyevent.kbready = 0;
	#endif /* WITHENCODER2 || WITHENCODER_4F */
			break;
		case KBD_CODE_MENU_UP:
			/* переход на следующий пункт/группу меню */
			savemenuvalue(mp->pd, bi);		/* сохраняем отредактированное значение */
			do
			{
				/* если спецпункты запрещены - ищем обычный */
				menupos = calc_dir(window.reverse, menupos, firstitem, lastitem);
				mp = & pmd->menutable [menupos];
			}
			while (! ismenukinddp(mp->pd, itemmask));

		menuswitch:
			if (gmenulevel == 0)
			{
				// проход по группам
				ASSERT(ITEM_GROUP == itemmask);
				save_i16(pmd->groupbase, menupos);
			}
			else
			{
				// проход по пунктам
				ASSERT(ITEM_VALUE == itemmask);
				save_i16(gposnvram, menupos);	/* сохраняем номер пункта меню, с которым работаем */
			}
			setinmenu(1, mp);
	#if WITHDEBUG
			PRINTF(PSTR("menu: ")); PRINTF(mp->pd->qlabel); PRINTF(PSTR("\n"));
	#endif /* WITHDEBUG */

			ev->frontkeyevent.kbready = 0;
			break;

		}
	}

	if (changed != 0)
		updateboard();	/* полная перенастройка (как после смены режима) */

}

// работа в главной машине состояний
static STTE_t
hamradio_main_step(void)
{
	const uint_fast8_t bi_main = getbankindex_ab_fordisplay(0);		/* состояние выбора банков может измениться */
	const uint_fast8_t bi_sub = getbankindex_ab_fordisplay(1);		/* состояние выбора банков может измениться */

	txreq_process();	/* обработка запросов */
	switch (sthrl)
	{
//	case STHRL_MENU:
//		if (hamradio_menu_step() == STTE_OK)
//			sthrl = STHRL_RXTX;
//		break;

#if ! WITHRTOS
	case STHRL_TUNE:
		if (hamradio_tune_step() == STTE_OK)
			sthrl = STHRL_RXTX;
		break;
#endif /* ! WITHRTOS */

	case STHRL_RXTX_FQCHANGED:
		/* валкодер перестал вращаться - если было изменение частоты - сохраняем конфигурацию */
		if (refreshenabled_freqs())
		{
			/* в случае внутренней памяти микроконтроллера - частоту не запоминать (очень мал ресурс). */

			storebandfreq(getvfoindex(bi_main), bi_main);		/* сохранение частоты в текущем VFO */
			storebandfreq(getvfoindex(bi_sub), bi_sub);		/* сохранение частоты в текущем VFO */
			sthrl = STHRL_RXTX;
		}
		else
		{
			// проваливаемся дальше, когда наступит время - refreshenabled_freqs -
			// сохраним частоту и пеерйдём к состоянию STHRL_RXTX

		}
		// @suppress("No break at end of case")

	case STHRL_RXTX:
		// работа с пользователем
		if (processpots())	// переписываем из потенциометров
		{
			updateboard();	/* полная перенастройка (как после смены режима) */
		}
	#if WITHAUTOTUNER
		if (txreq_getreqautotune(& txreqst0) != 0 && gtx != 0)
		{
	#if WITHRTOS
			tuner_control = 1;
	#else /* WITHRTOS */
			sthrl = STHRL_TUNE;
			break;
	#endif /* WITHRTOS */
		}
	#endif /* WITHAUTOTUNER */

	#if WITHLFM && ! BOARD_PPSIN_BIT
		if (lfmmode)
		{
			/*  проверяем секунды начала */
				uint_fast8_t hour, minute, seconds;

				board_rtc_cached_gettime(& hour, & minute, & seconds);
				if (islfmstart(minute * 60 + seconds))
				{
					IRQL_t oldIrql;
					RiseIrql(TICKER_IRQL, & oldIrql);
					lfm_run();
					LowerIrql(oldIrql);
				}

			/* обновить настройку полосовых фильтров */
			updateboard_freq();	/* частичная перенастройка - без смены режима работы. может вызвать полную перенастройку */
		}
	#endif /* WITHLFM */
	#if MULTIVFO
		if (param_val(& xgalignmode))
		{
			// вход в режим настройки ГУНов первого гетеродина
			//display2_needupdate();
			vfoallignment();
			//display2_needupdate();
			updateboard();	/* полная перенастройка (как после смены режима) */
			galignmode = 0;	// в nvram осталась не-0
		}
	#endif // MULTIVFO
	#if WITHUSEAUDIOREC
		if (grecmode)
		{
			grecmode = 0;
			sdcardrecord();
		}
	#endif /* WITHUSEAUDIOREC */
		{
			const uint_fast8_t locked = glocks [getbankindex_ab_forcontrols(0)];
			inputevent_t event;
			inputevent_init(& event);
			inputevent_fill(& event, locked);

			processallevents(& event);
		}
		break;

	default:
		break;
	}
	return STTE_OK;
}

uint_fast8_t hamradio_get_gmutespkr(void)
{
	return param_val(& xgmutespkr);
}

void hamradio_set_gmutespkr(uint_fast8_t v)
{
	if (param_setvalue(& xgmutespkr, v))
		updateboard();
}

#if WITHIF4DSP

uint_fast16_t hamradio_get_afgain(void)
{
	return param_val(& xafgain1);
}

#if ! WITHPOTAFGAIN
void hamradio_set_afgain(uint_fast16_t v)
{
	if (param_setvalue(& xafgain1, v))
		updateboard();
}

#endif /* ! WITHPOTAFGAIN */

#endif /* WITHIF4DSP */

#if WITHTX

void hamradio_set_tune(uint_fast8_t v)
{
	if (v)
		txreq_txtone(& txreqst0);
	else
		txreq_rx(& txreqst0, NULL);
}

#if WITHPOWERTRIM

#if WITHLOWPOWEREXTTUNE

void hamradio_set_tx_tune_power(uint_fast8_t v)
{
	ASSERT(v >= WITHPOWERTRIMMIN);
	ASSERT(v <= WITHPOWERTRIMMAX);
	if (param_setvalue(& xgtunepower, v))
		updateboard();
}

uint_fast8_t hamradio_get_tx_tune_power(void)
{
	return param_val(& xgtunepower);
}

#endif /* WITHLOWPOWEREXTTUNE */

void hamradio_set_tx_power(uint_fast8_t v)
{
	ASSERT(v >= WITHPOWERTRIMMIN);
	ASSERT(v <= WITHPOWERTRIMMAX);
	if (param_setvalue(& xgnormalpower, v))
		updateboard();
}

uint_fast8_t hamradio_get_tx_power(void)
{
	return param_val(& xgnormalpower);
}

void hamradio_get_tx_power_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	* min = WITHPOWERTRIMMIN;
	* max = WITHPOWERTRIMMAX;
}

#else /* WITHPOWERTRIM */

void hamradio_set_tx_power(uint_fast8_t v)
{
}

uint_fast8_t hamradio_get_tx_power(void)
{
	return 0;
}

#endif /* WITHPOWERTRIM */

#endif /* WITHTX */

uint_fast8_t hamradio_verify_freq_bands(uint_fast32_t freq, uint_fast32_t * bottom, uint_fast32_t * top)
{
	for (uint_fast8_t i = 0; i < HBANDS_COUNT; i++)
	{
		if (freq >= get_band_bottom(i) && freq <= get_band_top(i) && get_band_bandset(i) == BANDSETF_HAM)
		{
			* bottom = get_band_bottom(i);
			* top = get_band_top(i);
			return 1;					// частота внутри любительского диапазона
		}
	}
	* bottom = 0;
	* top = 0;
	return 0; 							// частота вне любительских диапазонов
}

#if WITHVOX && WITHTX

void hamradio_set_gvoxenable(uint_fast8_t v)
{
	if (param_setvalue(& xgvoxenable, !! v))
		updateboard();
}

uint_fast8_t hamradio_get_gvoxenable(void)
{
	return param_val(& xgvoxenable);
}

void hamradio_get_vox_delay_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgvoxdelay, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_vox_delay(void)
{
	return param_val(& xgvoxdelay);
}

void hamradio_set_vox_delay(uint_fast8_t v)
{
	if (param_setvalue(& xgvoxdelay, v))
		updateboard();
}

void hamradio_get_vox_level_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgvoxlevel, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_vox_level(void)
{
	return param_val(& xgvoxlevel);
}

void hamradio_set_vox_level(uint_fast8_t v)
{
	if (param_setvalue(& xgvoxlevel, v))
		updateboard();
}

void hamradio_get_antivox_level_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgavoxlevel, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_antivox_level(void)
{
	return param_val(& xgavoxlevel);
}

void hamradio_set_antivox_level(uint_fast8_t v)
{
	if (param_setvalue(& xgavoxlevel, v))
		updateboard();
}

#endif /* WITHVOX && WITHTX */

#if WITHIF4DSP

#if WITHREVERB

void hamradio_get_reverb_delay_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgreverbdelay, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

void hamradio_get_reverb_loss_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgreverbloss, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_reverb_delay(void)
{
	return param_val(& xgreverbdelay);
}

uint_fast8_t hamradio_get_reverb_loss(void)
{
	return param_val(& xgreverbloss);
}

void hamradio_set_reverb_delay(uint_fast8_t v)
{
	if (param_setvalue(& xgreverbdelay, v))
		updateboard();
}

void hamradio_set_reverb_loss(uint_fast8_t v)
{
	if (param_setvalue(& xgreverbloss, v))
		updateboard();
}

void hamradio_set_greverb(uint_fast8_t v)
{
	if (param_setvalue(& xgreverb, !! v))
		updateboard();
}

uint_fast8_t hamradio_get_greverb(void)
{
	return param_val(& xgreverb);
}

#endif /* WITHREVERB */

void hamradio_set_gmoniflag(uint_fast8_t v)
{
	if (param_setvalue(& xgmoniflag, !! v))
		updateboard();
}

uint_fast8_t hamradio_get_gmoniflag(void)
{
	return param_val(& xgmoniflag);
}


void hamradio_get_mic_clip_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgmikehclip, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_gmikehclip(void)
{
	return param_val(& xgmikehclip);
}

void hamradio_set_gmikehclip(uint_fast8_t v)
{
	if (param_setvalue(& xgmikehclip, v))
		updateboard();
}

void hamradio_get_mic_level_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgmik1level, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_mik1level(void)
{
	return param_val(& xgmik1level);
}

void hamradio_set_mik1level(uint_fast8_t v)
{
	ASSERT(v >= WITHMIKEINGAINMIN);
	ASSERT(v <= WITHMIKEINGAINMAX);
	if (param_setvalue(& xgmik1level, v))
		updateboard();
}

uint_fast8_t hamradio_get_gmikeagc(void)
{
	return param_val(& xgmikeagc);
}

void hamradio_set_gmikeagc(uint_fast8_t v)
{
	if (param_setvalue(& xgmikeagc, !!v))
		updateboard();
}

void hamradio_get_mic_agc_limits(uint_fast8_t * min, uint_fast8_t * max)
{
	int_fast32_t vmin, vmax;
	param_getminmax(& xgmikeagcgain, & vmin, & vmax);
	* min = vmin;
	* max = vmax;
}

uint_fast8_t hamradio_get_gmikeagcgain(void)
{
	return param_val(& xgmikeagcgain);
}

void hamradio_set_gmikeagcgain(uint_fast8_t v)
{
	ASSERT(v >= WITHMIKEINGAINMIN);
	ASSERT(v <= WITHMIKEINGAINMAX);
	if (param_setvalue(& xgmikeagcgain, v))
		updateboard();
}

#endif /* WITHIF4DSP */

uint_fast8_t hamradio_get_gmikeboost20db(void)
{
	return param_val(& xgmikeboost20db);
}

void hamradio_set_gmikeboost20db(uint_fast8_t v)
{
	if (param_setvalue(& xgmikeboost20db, !! v))
		updateboard();
}

uint_fast8_t hamradio_get_gmikeequalizer(void)
{
	return param_val(& xgmikeequalizer);
}

void hamradio_set_gmikeequalizer(uint_fast8_t v)
{
	if (param_setvalue(& xgmikeequalizer, v != 0))	// Установить значение параметра и сохранить в nvram
		updateboard();
}

uint_fast8_t hamradio_get_gmikeequalizerparams(uint_fast8_t i)
{
	ASSERT(i < BOARD_AFPROC_BANDS);
	return param_val(xgtxeqs [i]) + EQUALIZERBASE;
}

void hamradio_set_gmikeequalizerparams(uint_fast8_t i, uint_fast8_t v)
{
	ASSERT(i < BOARD_AFPROC_BANDS);
	ASSERT(v <= EQUALIZERBASE * 2);
	if (param_setvalue(xgtxeqs [i], (int) v - EQUALIZERBASE))
		updateboard();
}

int_fast32_t hamradio_getequalizerbase(void)
{
	return getequalizerbase();
}

int_fast16_t hamradio_if_shift(int_fast8_t step)
{
	return 0;
}

#if WITHELKEY

uint_fast8_t hamradio_get_cw_wpm(void)
{
	return param_val(& xgelkeywpm);
}
#endif /* WITHELKEY */

void hamradio_set_lock(uint_fast8_t lock)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);
	const vindex_t vi = getvfoindex(bi);

	glocks [bi] = lock != 0;
	savemodeinfo(RMT_BAND(vi), bi);
	updateboard();
}

uint_fast8_t hamradio_set_freq(uint_fast32_t freq)
{
	if (freqvalid(freq, 0))
	{
		const uint_fast8_t bi = getbankindex_tx(gtx);
		gdialfreqs [bi] = freq;
		sthrl = STHRL_RXTX_FQCHANGED;
		updateboard_freq();	/* частичная перенастройка - без смены режима работы. может вызвать полную перенастройку */
		bring_tuneA();	// Начать отображение текущей частоты на водопаде
		bring_tuneB();	// Начать отображение текущей частоты на водопаде
		return 1;
	}
	return 0;
}

#if WITHNOTCHFREQ

uint_fast8_t hamradio_get_gnotch(void)
{
	return gnotch;
}

void hamradio_set_gnotch(uint_fast8_t v)
{
	gnotch = v != 0;
	updateboard();
}

uint_fast8_t hamradio_get_gnotchtype(void)
{
	return notchmodes [param_val(& xgnotchtype)].code;
}

void hamradio_set_gnotchtype(uint_fast8_t v)
{
	if (param_setvalue(& xgnotchtype, v))
		updateboard();
}

uint_fast16_t hamradio_notch_freq(int_fast8_t step)
{
	if (step != 0)
	{
		uint_fast16_t val = param_val(& xgnotchfreq) + step * ISTEP50;
		if (param_setvalue(& xgnotchfreq, val))
			updateboard();
	}
	return param_val(& xgnotchfreq);
}

uint_fast16_t hamradio_notch_width(int_fast8_t step)
{

	if (step != 0)
	{
		uint_fast16_t val = param_val(& xgnotchwidth) + step * ISTEP50;
		if (param_setvalue(& xgnotchwidth, val))
			updateboard();
	}
	return param_val(& xgnotchwidth);
}

#endif /* WITHNOTCHFREQ */

#if WITHTOUCHGUI

void hamradio_disable_keyboard_redirect(void)
{
	keyboard_redirect = 0;
}

void hamradio_enable_keyboard_redirect(void)
{
	keyboard_redirect = 1;
}

void hamradio_disable_encoder2_redirect(void)
{
	encoder2_redirect = 0;
}

void hamradio_enable_encoder2_redirect(void)
{
	encoder2_redirect = 1;
}

#if WITHMENU
uint_fast16_t hamradio_get_multilinemenu_block_groups(menu_names_t * vals)
{
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t el;
	uint_fast16_t count = 0;

#if defined (RTC1_TYPE)
	getstamprtc();
#endif /* defined (RTC1_TYPE) */
	for (el = 0; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_GROUP))
		{
			menu_names_t * const v = & vals [count];
			param_formatabel(mv->pd, v->name, ARRAY_SIZE(v->name), pd_getlonglabel);
			v->index = el;
			count++;
		}
	}
	return count;
}

uint_fast16_t hamradio_get_multilinemenu_block_params(menu_names_t * vals, uint_fast8_t index, uint_fast8_t max_count)
{
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t el;
	uint_fast16_t count = 0;

	for (el = index + 1; el < pmd->menusize; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_GROUP))
			break;
		if (ismenukinddp(mv->pd, ITEM_VALUE))
		{
			menu_names_t * const v = & vals [count];
			param_formatabel(mv->pd, v->name, ARRAY_SIZE(v->name), pd_getlonglabel);
			v->index = el;
			count++;
		}
		if (count >= max_count)
		{
			PRINTF("Block count %d exceeding the array size %d\n", count, max_count);
			ASSERT(0);
		}
	}
	return count;
}

void hamradio_get_multilinemenu_block_vals(menu_names_t * vals, uint_fast8_t index, uint_fast8_t cnt)
{
	const struct menudesc * const pmd = & mdsc0;
	uint_fast16_t el;

	for (el = index; el <= index + cnt; el ++)
	{
		const struct menudef * const mv = & pmd->menutable [el];
		if (ismenukinddp(mv->pd, ITEM_VALUE))
		{
			param_format(mv->pd, vals->name, ARRAY_SIZE(vals->name), param_val(mv->pd));
			vals->index = el;
			return;
		}
	}
}

const char * hamradio_gui_edit_menu_item(uint_fast16_t index, int_least16_t rotate)
{
	const struct menudesc * const pmd = & mdsc0;
	const struct paramdefdef * const pd = pmd->menutable [index].pd;
	if (param_rotate(pd, rotate))	/* модификация и сохранение параметра по валкодеру - возврат не-0  в случае модификации */
	{
		updateboard();
		display_redrawfreqstimed(1);
		//display2_needupdate();
	}

	static char menuw [20];						// буфер для вывода значений системного меню

	param_format(pmd->menutable [index].pd, menuw, ARRAY_SIZE(menuw), param_val(pmd->menutable [index].pd));
	return menuw;
}
#endif /* WITHMENU */

const char * hamradio_get_submode_label(uint_fast8_t v)
{
	ASSERT(v < SUBMODE_COUNT);
	return submodes [v].qlabel;
}

uint_fast8_t hamradio_get_submode(void)
{
	return getsubmode(0);
}

void hamradio_clean_memory_cells(uint_fast8_t i)
{
	ASSERT(i < MBANDS_COUNT);
	save_i32(RMT_BFREQ_BASE(MBANDS_BASE + i), 0);
}

void hamradio_save_memory_cells(uint_fast8_t i)
{
	ASSERT(i < MBANDS_COUNT);
	storebandstate(MBANDS_BASE + i, getbankindex_tx(gtx));
	storebandfreq(MBANDS_BASE + i, getbankindex_tx(gtx));
}

uint_fast32_t hamradio_load_memory_cells(uint_fast8_t cell, uint_fast8_t set)
{
	ASSERT(cell < MBANDS_COUNT);

	int_fast32_t freq = restore_i32(RMT_BFREQ_BASE(MBANDS_BASE + cell));
	if (freqvalid(freq, 0))
	{
		if (set)
		{
			const uint_fast8_t bi = getbankindex_tx(gtx);	/* vfo bank index */
			const vindex_t vi = getvfoindex(bi);
			loadnewband(MBANDS_BASE + cell, bi);	/* загрузка всех параметров (и частоты) нового режима */
			storebandfreq(vi, bi);	/* сохранение частоты в текущем VFO */
			storebandstate(vi, bi); // записать все параметры настройки (кроме частоты)  в текущем VFO */
			updateboard();
		}
		return freq;
	}
	else
		return 0;
}



void hamradio_clean_mic_profile(uint_fast8_t cell)
{
	ASSERT(cell < NMICPROFCELLS);

	micprof_t * mp = & micprof_cells [cell];

	mp->mikeboost20db = 0;
	mp->eq_enable = 0;
	mp->level = 0;
	mp->agc = 0;
	mp->agcgain = 0;
	mp->clip = 0;
	mp->cell_saved = 0;

	save_i8(RMT_MICPSAVE_BASE(cell), mp->cell_saved);
}

void hamradio_save_mic_profile(uint_fast8_t cell)
{
	ASSERT(cell < NMICPROFCELLS);

	micprof_t * mp = & micprof_cells [cell];

	mp->cell_saved = 1;
	mp->level = param_val(& xgmik1level);
	mp->agc = param_val(& xgmikeagc);
	mp->agcgain = param_val(& xgmikeagcgain);
	mp->clip = param_val(& xgmikehclip);

	mp->mikeboost20db = param_val(& xgmikeboost20db);
	mp->eq_enable = param_val(& xgmikeequalizer);

	for(uint_fast8_t j = 0; j < BOARD_AFPROC_BANDS; j ++)
	{
		mp->eq_params [j] = param_val(xgtxeqs [j]) + EQUALIZERBASE;
		save_i8(RMT_MICEQPARAMS_BASE(cell, j), mp->eq_params [j]);
	}

	save_i8(RMT_MICEQ_BASE(cell), mp->eq_enable);
	save_i8(RMT_MICBOOST_BASE(cell), mp->mikeboost20db);

	save_i8(RMT_MICLEVEL_BASE(cell), mp->level);
	save_i8(RMT_MICAGC_BASE(cell), mp->agc);
	save_i8(RMT_MICAGCGAIN_BASE(cell), mp->agcgain);
	save_i8(RMT_MICCLIP_BASE(cell), mp->clip);
	save_i8(RMT_MICPSAVE_BASE(cell), mp->cell_saved);
}

uint_fast8_t hamradio_load_mic_profile(uint_fast8_t cell, uint_fast8_t set)
{
	ASSERT(cell < NMICPROFCELLS);

	micprof_t * mp = & micprof_cells [cell];

	if (mp->cell_saved && set)
	{
		param_setvalue(& xgmikeboost20db, mp->mikeboost20db);
		param_setvalue(& xgmikeequalizer, mp->eq_enable);

		for(uint_fast8_t j = 0; j < BOARD_AFPROC_BANDS; j ++)
			param_setvalue(xgtxeqs [j], mp->eq_params [j] - EQUALIZERBASE);
		param_setvalue(& xgmik1level,mp->level);
		param_setvalue(& xgmikeagc, mp->agc);
		param_setvalue(& xgmikeagcgain, mp->agcgain);
		param_setvalue(& xgmikehclip, mp->clip);

		updateboard();
	}
	return mp->cell_saved;
}

#endif /* WITHTOUCHGUI */

uint_fast8_t hamradio_get_bands(band_array_t * bands, uint_fast8_t count_only, uint_fast8_t is_bcast_need)
{
	uint_fast8_t count = 0;

	for (uint_fast8_t i = 0; i < HBANDS_COUNT; i++)
	{
		if (existingbandsingle(i, 0))		// check for HAM bands
		{
			if (! count_only)
			{
				band_array_t * const b = & bands [count];
				const char * l = get_band_label(i);

				b->index = i;
				b->init_freq = get_band_init(i);
				b->type = BAND_TYPE_HAM;
				if (strcmp(l, ""))
				{
					strcpy(b->name, l);
				}
				else
				{
					local_snprintf_P(b->name, ARRAY_SIZE(b->name), PSTR("%ldk"), (long) (b->init_freq / 1000));
				}
			}
			count ++;
		}
	}

	if (is_bcast_need)
	{
		for (uint_fast8_t i = 0; i < HBANDS_COUNT; i++)
		{
			if (existingbandsingle(i, 1))		// check for broadcast bands
			{
				if (! count_only)
				{
					band_array_t * const b = & bands [count];
					const char * l = get_band_label(i);

					b->index = i;
					b->init_freq = get_band_init(i);
					b->type = BAND_TYPE_BROADCAST;
					if (strcmp(l, ""))
					{
						strcpy(b->name, l);
					}
					else
					{
						local_snprintf_P(b->name, ARRAY_SIZE(b->name), PSTR("%ldk"), (long) (b->init_freq / 1000));
					}
				}
				count ++;
			}
		}
	}
	return count;
}

void hamradio_goto_band_by_freq(uint_fast32_t f)
{
	if (freqvalid(f, 0))
		uif_key_click_bandjump2(f, 1);	/* переход на указанную частоту без задействования механизма bandgroup */
}

uint_fast8_t hamradio_check_current_freq_by_band(uint_fast8_t band)
{
	vindex_t v = getfreqband(hamradio_get_freq_rx(), 1) == band;
	return v;
}

#if WITHIF4DSP

uint_fast8_t hamradio_get_bws(bws_t * bws, uint_fast8_t limit)
{
	const uint_fast8_t bwseti = mdt [gmode].bwsetis [gtx];	// индекс банка полос пропускания для данного режима
	ASSERT(bwsetsc [bwseti].last < BWSET_WIDTHS);
	const uint_fast8_t count = bwsetsc [bwseti].last + 1;

	for (uint_fast8_t i = 0; i < count; i ++)
	{
		if (i > limit)
			break;

		strncpy(bws->label[i], bwsetsc [bwseti].labels [i], ARRAY_SIZE(bws->label[i]));
	}

	return count;
}

void hamradio_change_submode(uint_fast8_t newsubmode, uint_fast8_t need_correct_freq)
{
	const uint_fast8_t bi = getbankindex_tx(gtx);	/* VFO bank index */
	const uint_fast8_t defcol = locatesubmode(newsubmode, & gmoderows [bi]);	/* строка/колонка для SSB. Что делать, если не нашли? */
	putmodecol(gmoderows [bi], defcol, bi);	/* внести новое значение в битовую маску */

	if (need_correct_freq)
		gsubmodechange(getsubmode(bi), bi);
	else
		storebandstate(getvfoindex(bi), bi); // записать все параметры настройки (кроме частоты) в область данных диапазона */

	updateboard();	/* полная перенастройка (как после смены режима) */
	//display_redrawfreqstimed(1);
	//display2_needupdate();
}

uint_fast8_t hamradio_change_nr(uint_fast8_t v)
{
	if(v) uif_key_changenr();
	return gnoisereducts [gmode];
}

void hamradio_set_agc_fast(void)
{
	const struct modetempl * pamodetempl;
	const uint_fast8_t asubmode = getasubmode(0);
	pamodetempl = getmodetempl(asubmode);
	const uint_fast8_t agcseti = pamodetempl->agcseti;

	gagc [agcseti].rate = AGC_RATE_SSB;
	gagc [agcseti].scale = 100;
	gagc [agcseti].t0 = 0;
	gagc [agcseti].t1 = 120;
	gagc [agcseti].release10 = 1;
	gagc [agcseti].t4 = 50;
	gagc [agcseti].thung10 = 1;

	updateboard();
}

void hamradio_set_agc_slow(void)
{
	const struct modetempl * pamodetempl;
	const uint_fast8_t asubmode = getasubmode(0);
	pamodetempl = getmodetempl(asubmode);
	const uint_fast8_t agcseti = pamodetempl->agcseti;

	gagc [agcseti].rate = AGC_RATE_SSB;
	gagc [agcseti].scale = 100;
	gagc [agcseti].t0 = 0;
	gagc [agcseti].t1 = 120;
	gagc [agcseti].release10 = 5;
	gagc [agcseti].t4 = 50;
	gagc [agcseti].thung10 = 3;

	updateboard();
}

uint_fast8_t hamradio_get_agc_type(void)	// 0 - slow, 1 - fast
{
	const uint_fast8_t pathi = 0;
	const struct modetempl * pamodetempl;
	const uint_fast8_t asubmode = getasubmode(pathi);
	pamodetempl = getmodetempl(asubmode);
	const uint_fast8_t agcseti = pamodetempl->agcseti;

	if (gagc [agcseti].release10 >= 5)		// 0.5 секунды и более - считаем медланная. Как иначе вытянуть признак, пока не придумал. Надо переделать
		return 0;
	else
		return 1;
}

// 1 - wide (SSB style), 0 - narow (CW style)
uint_fast8_t hamradio_get_bp_type_wide(void)
{
	const uint_fast8_t pathi = 0;
	const uint_fast8_t tx = hamradio_get_tx();
	const uint_fast8_t asubmode = getasubmode(pathi);
	const uint_fast8_t amode = submodes [asubmode].mode;
	const uint_fast8_t bwseti = mdt [amode].bwsetis [tx];
	const uint_fast8_t pos = bwsetpos [bwseti];
	return bwsetsc [bwseti].prop [pos]->type == BWSET_PAIR;
}

uint_fast8_t hamradio_get_low_bp(int_least16_t rotate)
{
	const uint_fast8_t pathi = 0;
	const uint_fast8_t tx = hamradio_get_tx();
	const uint_fast8_t asubmode = getasubmode(pathi);
	const uint_fast8_t amode = submodes [asubmode].mode;
	const uint_fast8_t bwseti = mdt [amode].bwsetis [tx];
	const uint_fast8_t pos = bwsetpos [bwseti];
	bwprop_t * const p = bwsetsc [bwseti].prop [pos];

	uint_fast16_t low;
	switch (p->type)
		{
		case BWSET_PAIR:
			if (rotate != 0 && (p->left10_width10 + rotate) > 0 && (p->left10_width10 + rotate) < p->right100 * 10)
			{
				p->left10_width10 += rotate;
				updateboard();
			}
			low =  p->left10_width10;
			break;

		default:
			ASSERT(0);	// @suppress("No break at end of case")
		case BWSET_SINGLE:
			if (rotate < 0)
			{
				p->left10_width10 = prevfreq(p->left10_width10, p->left10_width10 - p->limits->granulationleft, p->limits->granulationleft, p->limits->left10_width10_low);
				updateboard();
			}
			if (rotate > 0)
			{
				p->left10_width10 = nextfreq(p->left10_width10, p->left10_width10 + p->limits->granulationleft, p->limits->granulationleft, p->limits->left10_width10_high);
				updateboard();
			}

			low = p->left10_width10;
		}
	return low;
}

uint_fast8_t hamradio_get_high_bp(int_least16_t rotate)
{
	const uint_fast8_t pathi = 0;
	const uint_fast8_t tx = hamradio_get_tx();
	const uint_fast8_t asubmode = getasubmode(pathi);
	const uint_fast8_t amode = submodes [asubmode].mode;
	const uint_fast8_t bwseti = mdt [amode].bwsetis [tx];
	const uint_fast8_t pos = bwsetpos [bwseti];
	bwprop_t * const p = bwsetsc [bwseti].prop [pos];
	uint_fast16_t high;

	switch (p->type)
	{
	case BWSET_PAIR:
		if (rotate != 0 && (p->right100 + rotate) * 10 > p->left10_width10 && (p->right100 + rotate) < 50)
		{
			p->right100 += rotate;
			updateboard();
		}
		high =  p->right100;
		break;

	default:
		ASSERT(0); // @suppress("No break at end of case")
	case BWSET_SINGLE:
		if (rotate != 0 && gcwpitch10 + rotate <= CWPITCHMAX10 && gcwpitch10 + rotate >= CWPITCHMIN10)
		{
			gcwpitch10 += rotate;
			updateboard();
		}
		high = gcwpitch10;
	}
	return high;
}

int_fast8_t hamradio_afresponce(int_fast8_t v)
{
	const uint_fast8_t pathi = 0;
	const uint_fast8_t tx = hamradio_get_tx();
	const uint_fast8_t asubmode = getasubmode(pathi);
	const uint_fast8_t amode = submodes [asubmode].mode;
	const uint_fast8_t bwseti = mdt [amode].bwsetis [tx];
	const uint_fast8_t pos = bwsetpos [bwseti];
	bwprop_t * const p = bwsetsc [bwseti].prop [pos];

	if (v > 0)
		p->afresponce = calc_next(p->afresponce, AFRESPONCEMIN, AFRESPONCEMAX);
	else if (v < 0)
		p->afresponce = calc_prev(p->afresponce, AFRESPONCEMIN, AFRESPONCEMAX);

	if (v != 0)
	{
		save_i8(RMT_BWPROPSAFRESPONCE_BASE(bwseti), p->afresponce);
		updateboard();
	}

	return p->afresponce + getafresponcebase();
}

#endif /* WITHIF4DSP */


const char * hamradio_get_preamp_value(void)
{
#if ! WITHONEATTONEAMP
	return pampmodes [param_val(& xgpamp)].label;
#else
	return attmodes [param_val(& xgatt)].label;
#endif
}

uint_fast8_t hamradio_get_att_db(void)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	return attmodes [gatt].atten10 / 10;
}

uint_fast8_t hamradio_get_att_dbs(uint_fast8_t * values, uint_fast8_t limit)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* vfo A bank index */
	for (uint_fast8_t i = 0; i < ATTMODE_COUNT; i ++)
	{
		if ( i > limit)
			break;

		values [i] = attmodes [i].atten10;
	}

	return ATTMODE_COUNT;
}

void hamradio_set_att_db(uint_fast8_t db)
{
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);	/* VFO A modifications */
	const vindex_t vi = getvfoindex(bi);

	verifyband(vi);
	gatt = db;
	storebandstate(vi, bi);	// запись всех режимов в область памяти диапазона
	updateboard();
}

void hamradio_change_att(void)
{
	uif_key_click_attenuator();
}

#if ! WITHONEATTONEAMP
uint_fast8_t hamradio_change_preamp(uint_fast8_t v)
{
	if (v)
		uif_key_click_pamp();
	return pampmodes [param_val(& xgpamp)].code;
}
#endif /* ! WITHONEATTONEAMP */

#if WITHTX

void hamradio_set_moxmode(uint_fast8_t mode)
{
	if (mode)
		txreq_mox(& txreqst0);
	else
		txreq_rx(& txreqst0, NULL);

	updateboard();
}

uint_fast8_t hamradio_moxmode(uint_fast8_t v)
{
	if (v)
		uif_key_moxclick();
	return txreq_get_tx(& txreqst0);
}

void hamradio_setrx(void)
{
	txreq_rx(& txreqst0, NULL);
}

void hamradio_setautotune(void)
{
	txreq_reqautotune(& txreqst0, 1);
}

uint_fast8_t hamradio_tunemode(uint_fast8_t v)
{
	if (v)
		uif_key_tune();
	return txreq_gettxtone(& txreqst0);
}

#endif /* WITHTX */

#if WITHTOUCHGUI

void hamradio_load_gui_settings(void * ptrv)
{
	uint8_t * ptr = (uint8_t *) ptrv;
	nvramaddress_t offset = OFFSETOF(struct nvmap, gui_nvram);
	const size_t gui_nvram_size = sizeof (struct gui_nvram_t);
	size_t i;

	for (i = 0; i < gui_nvram_size; i ++)
	{
		* ptr ++ = restore_i8(offset ++);
	}
}

void hamradio_save_gui_settings(const void * ptrv)
{
	const uint8_t * ptr = (uint8_t *) ptrv;
	nvramaddress_t offset = OFFSETOF(struct nvmap, gui_nvram);
	const size_t gui_nvram_size = sizeof (struct gui_nvram_t);
	size_t i;

	for (i = 0; i < gui_nvram_size; i ++)
	{
		save_i8(offset ++, * ptr ++);
	}
}

#if WITHENCODER2
void hamradio_gui_enc2_update(void)
{
	param_formatabel(enc2menus [enc2pos], enc2_menu.param, ARRAY_SIZE(enc2_menu.param), pd_getenc2label);
	param_format(enc2menus [enc2pos], enc2_menu.val, ARRAY_SIZE(enc2_menu.val), param_val(enc2menus [enc2pos]));
	enc2_menu.updated = 1;
	enc2_menu.state = enc2state;
	gui_encoder2_menu(& enc2_menu);
}
#else /* WITHENCODER2 */
void hamradio_gui_enc2_update(void)
{
}
#endif /* WITHENCODER2 */

void display2_set_page_temp(uint_fast8_t page)
{
	gmenuset = page;
	//display2_needupdate();
}

#endif /* WITHTOUCHGUI */

#if WITHDSPEXTDDC

void hamradio_set_gdactest(uint8_t v)
{
	if (param_keyclick(& xgdactest))
		updateboard();
}

uint32_t hamradio_get_gadcrand(void)
{
	return gadcrand != 0;
}

#endif /* WITHDSPEXTDDC */

uint_fast8_t hamradio_split_toggle(void)
{
	if (param_val(& xgsplitmode) == VFOMODES_OFF)
		uif_key_spliton(0);
	else
		uif_key_splitoff();

	return param_val(& xgsplitmode) != VFOMODES_OFF;
}

void hamradio_split_vfo_swap(void)
{
	uif_key_click_a_ex_b();
}

// кандидат на удаление (VFO A всегда на большом индикаторе)
uint_fast8_t hamradio_get_gvfoab(void)
{
	return param_val(& xgvfoab);
}

// основной цикл программы при работе в режиме любительского премника
void
application_mainloop(void * ctx)
{
	(void) ctx;
	hamradio_main_step();
}

#endif /* ! WITHISBOOTLOADER */

#if 0

static volatile uint16_t f255, f255cnt, f255period;

void beacon_255(void)
{
	if (++ f255cnt == f255period)
	{
		f255cnt = 0;
		f255 = 1;
	}
}

static const char textbeacon [] =
	"00"
	"1011001101010100110010110100101011001010110101010011010011001100"
	"1010110011010101010101001101001011010010110101001011001011001100"
	"1010110011010011001011010010110100110100101100101100101101001101"
	"01010011001100101101001011001010101101010011010"
	"00"
	;

static unsigned textbeaconindex = 0;

static void ff256cycle(unsigned long f, unsigned period)
{
	f255period = period;
	f255cnt = 0;

	synth_lo1_setfreq(f, 1);
	for (;;)
	{
		while (f255 == 0)
			;
		f255 = 0;
		if (textbeacon [textbeaconindex] == '\0')
		{
			textbeaconindex = 0;
			return;
		}
		prog_dds1_setlevel(100 * (textbeacon [textbeaconindex ++] != '0'));
	}

}

struct band
{
	unsigned long freq;
	unsigned period;
};

static void
hamradio_mainloop_beacon(void * ctx)
{
	(void) ctx;	// unused parameter
	uint8_t ifreq;
	static const struct band ffs [] =
	{
		{ 3548500L + 50,	256, },
		{ 7039500L + 105, 	256, },	//14063710L,
		{ 10136500L + 140, 	256, },	//14063710L,
		{ 14063500L + 210, 	256, },	//14063710L,
		{ 18106500L + 270, 	256, },	//14063710L,
		{ 21075500L + 315, 	256, },	//14063710L,
		{ 24926500L + 390, 	256, },
		{ 28071500L + 420, 	256, },
	};

	hardware_timer_initialize(1000);
	updateboard();	/* полная перенастройка (как после смены режима) - режим приема */
	for (ifreq = 0; ; )
	{
		ff256cycle(ffs [ifreq].freq, ffs [ifreq].period);
		if (++ ifreq >= (sizeof ffs / sizeof ffs [0]))
			ifreq = 0;
	}
}

#endif

#if WITHSUBTONES


// Goertzel

void goertzel_win_initialize(FLOAT_t * w, int n)
{
	int i;
	for (i = 0; i < n; i++)
	{
		// init window (Hamming)
		w [i] = ((FLOAT_t) 0.54 - (FLOAT_t) 0.46 * COSF(M_TWOPI * (FLOAT_t) i / (FLOAT_t) (n - 1)));
	}
}

// Goertzel constants
typedef struct goeCOEF_tag
{
	FLOAT_t C, CW, SW;
} goeCOEF_t;

// Goertzel status registers
typedef struct goeSTATE_tag
{
	FLOAT_t Z1, Z2;
} goeSTATE_t;

static void goe_initialize(goeCOEF_t * goe, FLOAT_t freq, int_fast32_t Fs, int_fast32_t n)
{
	ASSERT(freq != 0);
	const FLOAT_t w = M_TWOPI * (FLOAT_t) n * freq /(FLOAT_t) Fs / (FLOAT_t) n;
	goe->CW = COSF(w);
	goe->C = goe->CW * 2;// 2 * cosf(w)
	goe->SW = SINF(w);
}

// Goertzel iteration
static void goe_process(const goeCOEF_t * goe, goeSTATE_t * const goes, FLOAT_t x)
{
	const FLOAT_t z0 = x + goe->C * goes->Z1 - goes->Z2;
	goes->Z2 = goes->Z1;
	goes->Z1 = z0;
}

// Goertzel reset
static void goe_reset(goeSTATE_t * const goes)
{
	goes->Z1 = 0;
	goes->Z2 = 0;
}

static FLOAT_t goe_result(const goeCOEF_t * goe, const goeSTATE_t * const goes)
{
	// CORDIC may be used here to compute atan2() and sqrt()
	const FLOAT_t I = goe->CW * goes->Z1 - goes->Z2;      // Goertzel final goeI
	const FLOAT_t Q = goe->SW * goes->Z1;              // Goertzel final goeQ
	return I * I + Q * Q;         // magnitude squared (power)
}

// CTCSS decoding
enum { CTCSS_DECIM = ARMI2SRATE / 800 };

// CTCSS при частоте дискретизации 48/16 = 3 кГц распознается при 2048 и при 1530 точках
// CTCSS при частоте дискретизации 48/32 = 1.5 кГц распознается при 1024 точках

#define goe_ctssLENGTH  	768 // points for Goertzel - зависит точность определения частоты

// IIR filter before decimation
#define CTCSS_LPF_STAGES_IIR 9

// Дециматор для Zoom FFT
#define CTCSS_DECIM_STAGES_FIR 6

static goeCOEF_t ctcssCOEFs [CTCSS_NFREQUES];
static goeSTATE_t ctcssSTATEs [CTCSS_NFREQUES];
static ARM_MORPH(arm_biquad_cascade_df2T_instance) ctcss_iir_config;
static ARM_MORPH(arm_fir_decimate_instance) ctcss_fir_config;
#if defined(ARM_MATH_NEON)
static FLOAT_t ctcss_iir_state [CTCSS_LPF_STAGES_IIR * 8];
#else /* defined(ARM_MATH_NEON) */
static FLOAT_t ctcss_iir_state [CTCSS_LPF_STAGES_IIR * 4];
#endif /* defined(ARM_MATH_NEON) */
static FLOAT_t ctcss_fir_state [CTCSS_DECIM_STAGES_FIR + goe_ctssLENGTH  * CTCSS_DECIM - 1];

static FLOAT_t goertz_ctss_win [goe_ctssLENGTH]; // Window

static std::atomic<int> searchix(-1);

uint_fast8_t hamradio_get_ctcss_active(uint_fast32_t * freq)
{
	int i = searchix;
	if (i > 0)
	{
		* freq = gsubtones [i];
		return 1;
	}
	else
	{
		return 0;
	}
}

static int_fast16_t glob_ctcssrx;

int ctcss_squelch(void)
{
	if (glob_ctcssrx == 0)
		return 1;
	return 1;
}

void
board_set_ctcssrx(
	uint_least16_t tonefreq01)	/* tonefreq - частота в десятых долях герца. частота не-0 - разрешить. */
{
	uint_least16_t v = tonefreq01 * 10;
	if (glob_ctcssrx != v)
	{
		glob_ctcssrx = v;
		//board_dsp1regchanged();
	}
}

void ctcss_processing(void * ctx, FLOAT_t ch0, FLOAT_t ch1)
{
	(void) ctx;	// unused parameter
	static FLOAT_t ctcss_buffer [goe_ctssLENGTH * CTCSS_DECIM];	// входные данные для обработки
	static unsigned incount;
	unsigned i;
	unsigned n;

	ctcss_buffer [incount] = ch0;
	if (++ incount < ARRAY_SIZE(ctcss_buffer))
		return;
	incount = 0; // finalize and decode

	// filter
	ARM_MORPH(arm_biquad_cascade_df2T)(& ctcss_iir_config, ctcss_buffer, ctcss_buffer, ARRAY_SIZE(ctcss_buffer));
	if (CTCSS_DECIM > 1)
	{
		// decimator
		ARM_MORPH(arm_fir_decimate)(& ctcss_fir_config, ctcss_buffer, ctcss_buffer, ARRAY_SIZE(ctcss_buffer));
	}
	// обработка буфера после децимации
	for (n = 0; n < goe_ctssLENGTH; ++ n)
	{
		const FLOAT_t x = ctcss_buffer [n] * goertz_ctss_win [n]; // windowing
		// **** GOERTZEL ITERATION ****
		for (i = 1; i < CTCSS_NFREQUES; ++ i)
		{
			const goeCOEF_t * const goe = & ctcssCOEFs [i];
			goeSTATE_t * const goes = & ctcssSTATEs [i];

			goe_process(goe, goes, x);
		} 	// Goertzel status update
	}
	// **** GOERTZEL ITERATION ****

	static FLOAT_t goeM2 [CTCSS_NFREQUES]; // Goertzel output: real, imag, squared magnitude

	for (i = 1; i < CTCSS_NFREQUES; ++ i)
	{
		const goeCOEF_t * const goe = & ctcssCOEFs [i];
		const goeSTATE_t * const goes = & ctcssSTATEs [i];
		goeM2 [i] = goe_result(goe, goes);
	}
	for (i = 1; i < CTCSS_NFREQUES; ++ i)
	{
		goeSTATE_t * const goes = & ctcssSTATEs [i];
		goe_reset(goes);
	} // Goertzel reset

	FLOAT_t noisemax1, max1;
	uint32_t index1;

	ARM_MORPH(arm_max)(goeM2, CTCSS_NFREQUES, & max1, & index1);
	goeM2 [index1] = - 1;
	ARM_MORPH(arm_max_no_idx)(goeM2, CTCSS_NFREQUES, & noisemax1);

	const FLOAT_t goeTH = noisemax1 * 100; // threshold = 10 dB

	if (max1 > goeTH)
	{
		searchix = index1;
		//PRINTF("z%i ", (int) index1);
	}
	else
	{
		searchix = - 1;
	}

}

static void ctcss_initialize(void)
{
	static FLOAT_t ctcss_IIRCoeffs [CTCSS_LPF_STAGES_IIR * 5];
	// IowaHills calculated coeffs:
	static const FLOAT_t ctcss_FIRCoeffs [CTCSS_DECIM_STAGES_FIR] =
	{
			 0.125304137688421385,
			 0.166819426964949558,
			 0.190300554610376316,
			 0.190300554610376316,
			 0.166819426964949558,
			 0.125304137688421385,
	};
	//PRINTF("ctcss_initialize start\n");
	const int_fast32_t samplerate = ARMI2SRATE;	// Hz sampling frequency

	goertzel_win_initialize(goertz_ctss_win, goe_ctssLENGTH);
	//if (1)
	{
		iir_filter_t f0;
		biquad_create(& f0, CTCSS_LPF_STAGES_IIR);
		biquad_init_lowpass(& f0, samplerate, 300);
		fill_biquad_coeffs(& f0, ctcss_IIRCoeffs);
	}
	// filter
	// Initialize floating-point Biquad cascade filter.
	ARM_MORPH(arm_biquad_cascade_df2T_init)(& ctcss_iir_config, CTCSS_LPF_STAGES_IIR, ctcss_IIRCoeffs, ctcss_iir_state);

	if (CTCSS_DECIM > 1)
	{
		// decimator
		VERIFY(ARM_MATH_SUCCESS == ARM_MORPH(arm_fir_decimate_init)(& ctcss_fir_config,
							CTCSS_DECIM_STAGES_FIR,
							CTCSS_DECIM,          // Decimation factor
							ctcss_FIRCoeffs,
							ctcss_fir_state,            // Filter state variables
							goe_ctssLENGTH * CTCSS_DECIM));
	}


	unsigned i;
	for (i = 1; i < CTCSS_NFREQUES; ++ i)
	{
		// init Goertzel constants
		goeCOEF_t * const goe = & ctcssCOEFs [i];
		goe_initialize(goe, (FLOAT_t) gsubtones [i] / 10, samplerate / CTCSS_DECIM, goe_ctssLENGTH);
	}

	for (i = 1; i < CTCSS_NFREQUES; ++ i)
	{
		goeSTATE_t * const goes = & ctcssSTATEs [i];
		goe_reset(goes);
	} // Goertzel reset

	static subscribefloat_t ctcss_register;
	subscribefloat(& speexinfloat, & ctcss_register, NULL, ctcss_processing);	// выход приёмника до фильтров
	//PRINTF("ctcss_initialize done\n");
}

// DTMF decoding

#define goe_dtmfLENGTH  	2048 // points for Goertzel - зависит точность определения частоты


// DTMF frequencies
static const int frow [4] = { 697, 770, 852, 941 }; // 1st tone
static const int fcol [4] = { 1209, 1336, 1477, 1633 }; // 2nd tone

// DTMF symbols
static const char sym [16] =
{
	'1', '4', '7', '*', '2', '5', '8', '0', '3', '6', '9', '#', 'A', 'B',
	'C', 'D'
};

// DTMF decoding matrix
static const int symmtx [4] [4] =
{
	{ 0, 4, 8, 12 },
	{ 1, 5, 9, 13 },
	{ 2, 6, 10, 14 },
	{ 3, 7, 11, 15 }
};

#define DTMF_NFREQUES 8
static goeCOEF_t goeCOEFs [DTMF_NFREQUES];
static goeSTATE_t goeSTATEs [DTMF_NFREQUES];

static void dtmf_out(void * ctx, char c)
{
	(void) ctx;	// unused parameter
	PRINTF("%c", c);
}

const struct qmkey * dtmf_get_pressed_pkey(void)
{
	return NULL;
}

static FLOAT_t goertz_dtmf_win [goe_dtmfLENGTH]; // Window

void dtmf_processing(void * ctx, FLOAT_t ch0, FLOAT_t ch1)
{
	(void) ctx;	// unused parameter
	static unsigned n;
	unsigned i;

	const FLOAT_t x = ch0 * goertz_dtmf_win [n]; // windowing
	// **** GOERTZEL ITERATION ****
	for (i = 0; i < DTMF_NFREQUES; ++ i)
	{
		const goeCOEF_t * const goe = & goeCOEFs [i];
		goeSTATE_t * const goes = & goeSTATEs [i];

		goe_process(goe, goes, x);
	} 	// Goertzel status update

	// **** GOERTZEL ITERATION ****
	if (++ n >= goe_dtmfLENGTH)
	{
		// finalize and decode
		n = 0;

		static FLOAT_t goeM2 [DTMF_NFREQUES]; // Goertzel output: real, imag, squared magnitude

		for (i = 0; i < DTMF_NFREQUES; ++ i)
		{
			const goeCOEF_t * const goe = & goeCOEFs [i];
			const goeSTATE_t * const goes = & goeSTATEs [i];
			goeM2 [i] = goe_result(goe, goes);

		}
		// Initial state
		for (i = 0; i < DTMF_NFREQUES; ++ i)
		{
			goeSTATE_t * const goes = & goeSTATEs [i];
			goe_reset(goes);
		} // Goertzel reset

		// Определение наличия двух тонов
		FLOAT_t noisemax1, max1, max2;
		uint32_t index1, index2;

		ARM_MORPH(arm_max)(goeM2 + 0, DTMF_NFREQUES / 2, & max1, & index1);
		goeM2 [index1] = - 1;
		ARM_MORPH(arm_max)(goeM2 + 4, DTMF_NFREQUES / 2, & max2, & index2);
		index2 += 4;
		goeM2 [index2] = - 1;
		ARM_MORPH(arm_max_no_idx)(goeM2, DTMF_NFREQUES, & noisemax1);

		const FLOAT_t goeTH = noisemax1 * 100; // threshold = 10 dB

		if (max1 > goeTH && max2 > goeTH)
		{
			//PRINTF("i1=%u i2=%u\n", index1, index2);
			if (index1 >= 4 && index2 < 4)
			{
				dtmf_out(ctx, sym [symmtx [index2] [index1 - 4]]);
				//PRINTF(" %u %u %u\n", (int) (100 * goeTH), (int) (100 * max1), (int) (100 * max2));
			}
			else if (index1 < 4 && index2 >= 4)
			{
				dtmf_out(ctx, sym [symmtx [index1] [index2 - 4]]);
				//PRINTF(" %u %u %u\n", (int) (100 * goeTH), (int) (100 * max1), (int) (100 * max2));
			}
			else
			{
				// Равны или в одной группе
			}
		}
	}

}

static void dtmf_initialize(void)
{
	//PRINTF("dtmf_initialize start\n");
	const int_fast32_t Fs = ARMI2SRATE;	// Hz sampling frequency
	unsigned i;
	goertzel_win_initialize(goertz_dtmf_win, goe_dtmfLENGTH);

	for (i = 0; i < 4; i++)
	{
		// init Goertzel constants
		// CORDIC may be used here to compute sin() and cos()
		goeCOEF_t * const goe = & goeCOEFs [i];
		goe_initialize(goe, frow [i], Fs, goe_dtmfLENGTH);
	}

	for (i = 0; i < 4; i++)
	{
		// init Goertzel constants

		goeCOEF_t * const goe = & goeCOEFs [i + 4];
		goe_initialize(goe, fcol [i], Fs, goe_dtmfLENGTH);
	}
	for (i = 0; i < DTMF_NFREQUES; ++ i)
	{
		goeSTATE_t * const goes = & goeSTATEs [i];
		goe_reset(goes);
	} // Goertzel reset

	static subscribefloat_t dtmf_register;
	subscribefloat(& speexoutfloat, & dtmf_register, NULL, dtmf_processing);	// выход speex и фильтра
	//PRINTF("dtmf_initialize done\n");
}

#else /* WITHSUBTONES */

int ctcss_squelch(void)
{
	return 1;
}

#endif /* WITHSUBTONES */

#if WITHISBOOTLOADER

void
application_initialize(void)
{
}

#else /* WITHISBOOTLOADER */

__WEAK void modem_init(void) { }


// загрузка параметров, не представленных в списке пунктов меню
static const struct paramdefdef * nomenulist [] =
{
	& xgmutespkr,	/*  выключение динамика */
	& xgsplitmode,	// normal/split/rit/xit/mem
	& xgritxitoffset,
#if WITHIF4DSP
#if WITHUSBHW && WITHUSBUAC
	& xgdatamode,
#endif /* WITHUSBHW && WITHUSBUAC */
	& xgsquareness10,	/* Коэффициент прямоугольности фильтра в десятых долях */
	& xagcfence1,
	& xafbalance1,
#if WITHNOTCHONOFF || WITHNOTCHFREQ
	& xgnotch,
#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */
	& xenc1f_sel,
	& xenc2f_sel,
	& xenc3f_sel,
	& xenc4f_sel,
#endif /* WITHIF4DSP */
#if WITHUSEDUALWATCH
	& xdwatchenable,
	& xdwatchmode,
#endif /* WITHUSEDUALWATCH */
#if WITHPOWERLPHP
	& xgpwri,
#endif /* WITHPOWERLPHP */
	& xgusefast,	/* управление режимом валкодера */
#if WITHDSPEXTDDC	/* "Воронёнок" с DSP и FPGA */
	& xgadcrand,
#endif /* WITHDSPEXTDDC */
	//& xgdummy,		/* чтобы небыло массива с нулевым размером */
};

// split, s-meter display
static void
loadsavedstate(uint_fast8_t bi)
{
#if WITHENCODER2
	enc2state = loadvfy8up(RMT_ENC2STATE_BASE, ENC2STATE_INITIALIZE, ENC2STATE_COUNT - 1, enc2state);	/* вытаскиваем режим режактирования паарметров вторым валкодером */
	enc2pos = loadvfy8up(RMT_ENC2POS_BASE, 0, ENC2POS_COUNT - 1, enc2pos);	/* вытаскиваем номер параметра для редактирования вторым валкодером */
#endif /* WITHENCODER2 */
	gmenuset = loadvfy8up(RMT_MENUSET_BASE, 0, display_getpagesmax(), gmenuset);		/* вытаскиваем номер субменю, с которым работаем сейчас */

	//gsplitmode = loadvfy8up(RMT_SPLITMODE_BASE, 0, VFOMODES_count - 1, gsplitmode); /* (vfo/vfoa/vfob/mem) */

	// тюнер запоминается подиапазонно
//#if WITHAUTOTUNER
//	tunerwork = loadvfy8up(OFFSETOF(struct nvmap, tunerwork), 0, 1, tunerwork);
//#endif /* WITHAUTOTUNER */
#if WITHANTSELECT2
	gantmanual = loadvfy8up(RMT_ANTMANUAL_BASE, 0, 1, gantmanual);
#endif /* WITHANTSELECT2 */

#if WITHIF4DSP
	// Загрузка позиции выбора полосы пропускания и значений границ для всех режимов работы
	// Сохранение происходит при модификации в обработчика нажатия клавиши BW
	bwseti_load();

	agcseti_load();	/* загрузка параметров слухового приема */
	micproc_load();	/* чтение из NVRAM параметров профилей обработки сигнала перед модулятором */

#endif /* WITHIF4DSP */

	/* загрузка параметров, зависящих от режима */
	uint_fast8_t mode;
	for (mode = 0; mode < MODE_COUNT; ++ mode)
	{
		unsigned middlerowsize;
		unsigned bwadjrowsize;
		mdt [mode].middlemenu(& middlerowsize);
		mdt [mode].bwmenu(& bwadjrowsize);
		gmiddlepos [mode] = loadvfy8up(RMT_MIDDLEMENUPOS_BASE(mode), 0, middlerowsize - 1, gmiddlepos [mode]);
		gbwadjpos [mode] = loadvfy8up(RMT_BWADJPOS_BASE(mode), 0, bwadjrowsize - 1, gbwadjpos [mode]);
	#if WITHIF4DSP && WITHTX
		// источник звука
		gtxaudio [mode] = loadvfy8up(RMT_TXAUDIOINDEX_BASE(mode), 0, TXAUDIOSRC_COUNT - 1, findtxaudioindex(mdt [mode].txaudiocode));
	#endif /* WITHIF4DSP && WITHTX */
		/* включение NR */
	#if WITHIF4DSP
		gnoisereducts [mode] = loadvfy8up(RMT_NR_BASE(mode), 0, 1, gnoisereducts [mode]);
	#endif /* WITHIF4DSP */
	}
	{
		// загрузка параметров, не представленных в списке пунктов меню
		unsigned i;
		for (i = 0; i < ARRAY_SIZE(nomenulist); ++ i)
		{
			param_load(nomenulist [i], bi);
		}
	}
	{
		const struct menudesc * const pmd = & mdsc0;
		uint_fast16_t i;
		PRINTF("Loading NVRAM default settings\n");

		for (i = 0; i < pmd->menusize; ++ i)
		{
			const struct menudef * const mp = & pmd->menutable [i];
			param_load(mp->pd, bi);
		}

	}
}

/* вызывается при разрешённых прерываниях. */
void
application_initialize(void)
{
	kbd_initialize();
	PRINTF("kbd_initialize\n");
	const uint_fast8_t resetconfig = nvramdiags();	/* вызывается при разрешённых прерываниях. */
#if WITHMENU
	if (resetconfig)
	{
		/* загрузка в nvram установок по умолчанию - FRAM очищениа 0xFF */
	}
	// Инициализируем то что не получается иниитить в описании перменных.
#if WITHCAT
#ifdef WITHCATSPEED
	gcatbaudrate = findcatbaudrate(gcatbaudrate, WITHCATSPEED);
#else
	gcatbaudrate = findcatbaudrate(gcatbaudrate, 9600);
#endif
#ifdef WITHCAT_DEFAULT
	gcattype = findcattype(gcattype, WITHCAT_DEFAULT);
#else
	gcattype = findcattype(gcattype, BOARD_CATTYPE_KENWOOD);
#endif

#if WITHCAT_MUX && defined WITHCAT_MUX_DEFAULT
	gcatmux = findcatmux(gcatmux, WITHCAT_MUX_DEFAULT);
#endif

#endif /* WITHCAT */
#if WITHIF4DSP
	mkpsvals_fill();	// заполнение параметров по умолчанию для профилей обработки микрофона
	gmikeequalizerparams_fill();
#endif /* WITHIF4DSP */
#if ! HARDWARE_IGNORENONVRAM
#if WITHTX
	/* запись значений по умолчанию для корректировок мощности в завивимости от диапазона ФНЧ УМ */
	bandf2adjust_initialize();
#endif /* WITHTX */
	param_load(& xgvfoab, 0);	// bi - dummy value
	const uint_fast8_t bi = getbankindex_ab_forcontrols(0);
	loadsavedstate(bi);	// split, s-meter display, see also param_loadarrays().
	param_loadarrays(bi);		/* arrays, загрузка всех установок из nvram. */
#endif /* ! HARDWARE_IGNORENONVRAM */
#endif /* WITHMENU */
	/* NVRAM уже можно пользоваться */

	loadnewband(getvfoindex(1), 1);	/* загрузка последнего сохраненного состояния - всегда VFO или MEMxx */
	loadnewband(getvfoindex(0), 0);	/* загрузка последнего сохраненного состояния - всегда VFO или MEMxx */

#if defined (BOARD_BLINK_SETSTATE)
#if WITHRTOS
	{
		static __NO_INIT __ALIGNED(DCACHEROWSIZE) uint8_t blinktaskram [8 * 1024];
		VERIFY(thread_create_user(blinktest2, NULL, blinktaskram, sizeof blinktaskram, TASK_AFFINITY_ALL, "blinktest2"));
	}
#else	/* WITHRTOS */
	if (0)
	{
	#if WITHISBOOTLOADER
		const unsigned thalf = 100;	// Toggle every 100 ms
	#else /* WITHISBOOTLOADER */
		const unsigned thalf = 500;	// Toggle every 500 ms
	#endif /* WITHISBOOTLOADER */
		static ticker_t ticker_blinks;
		static dpcobj_t dpcobj;	// 1s
		dpcobj_initialize(& dpcobj, blinktest, NULL, "blink");
		ticker_initialize_user(& ticker_blinks, thalf, & dpcobj, "blink");
		ticker_add(& ticker_blinks);
	}
	else
	{
	#if WITHISBOOTLOADER
		const unsigned thalf = 100;	// Toggle every 100 ms
	#else /* WITHISBOOTLOADER */
		const unsigned thalf = 500;	// Toggle every 500 ms
	#endif /* WITHISBOOTLOADER */
		static ticker_t ticker_blinks;
		ticker_initialize(& ticker_blinks, thalf, blinktest, NULL, "blink");
		ticker_add(& ticker_blinks);
	}
#endif /* WITHRTOS */
#endif /* defined (BOARD_BLINK_SETSTATE) */

#if WITHLWIP
	network_initialize();
#endif /* WITHLWIP */

	synthcalc_init();
	bandf_calc_initialize();
	bandf2_calc_initialize();
	bandf3_calc_initialize();
#if XVTR_R820T2
	//board_set_bandfxvrtr(bandf_calc(R820T_IFFREQ))	// Этот диапазон подставляется как ПЧ для трансвертора
#endif /* XVTR_R820T2 */

	board_init_chips();	// программирование всех микросхем на плате - синтезатора, кодеков

#if WITHUSESDCARD
	//sdcardhw_initialize();
#endif /* WITHUSESDCARD */
#if WITHCAT
	cat_initialize();
#endif /* WITHCAT */
#if WITHUSERAMDISK
	{
		static ALIGNX_BEGIN BYTE work [FF_MAX_SS] ALIGNX_END;
		FRESULT rc;
#if 0
		// Таблица размеров разделов (до 4 элементов для MBR).
		// Значения <= 100 задают размер в процентах от всего диска,
		// значения > 100 задают точный размер в секторах.
		// 0 означает конец списка разделов.
		LBA_t plist[] = { 100, 0, 0, 0 }; // Один раздел на 100% диска

		PRINTF(PSTR("ramdisk: start partitioning\n"));
		//BYTE work[FF_MAX_SS];   // Буфер размером не менее размера сектора
		// Первый аргумент (0) — номер ФИЗИЧЕСКОГО диска (pdrv), а не строка!
		rc = f_fdisk(0, plist, work);
		if (rc != FR_OK)
		{
			PRINTF(PSTR("ramdisk: f_fdisk failure, rc=%d\n"), (int) rc);
		}
		else
		{
			PRINTF(PSTR("ramdisk: f_fdisk okay\n"));
		}
#endif
		PRINTF("ramdisk: start formatting\n");
		const MKFS_PARM opt = {
			.fmt = FM_FAT32,      // Автовыбор FAT16/FAT32
			.n_fat = 1,         // Для RAM-диска достаточно 1 копии таблицы FAT
			.align = 0,         // Автовыравнивание (через GET_BLOCK_SIZE)
			.n_root = 0,        // По умолчанию (512 записей для FAT16)
			.au_size = 0        // Автовыбор размера кластера
		};
		// 0: это USB FLASH
		// 1: это RAM DISK
		rc = f_mkfs("1:", &opt, work, sizeof(work));
		if (rc != FR_OK)
		{
			PRINTF(PSTR("ramdisk: f_mkfs failure, rc=%d\n"), (int) rc);
		}
		else
		{
			static FATFS ramdisk_fs;
			PRINTF(PSTR("ramdisk: f_mkfs okay\n"));
			rc = f_mount(&ramdisk_fs, "1:", 1);
			if (rc != FR_OK)
			{
				PRINTF(PSTR("ramdisk: f_mount failure, rc=%d\n"), (int) rc);
			}
			else
			{
				rc = f_setlabel("1:STORCH");
				if (rc != FR_OK)
				{
					PRINTF(PSTR("ramdisk: f_setlabel failure, rc=%d\n"), (int) rc);
				}
				else
				{
					PRINTF(PSTR("ramdisk: f_setlabel okay\n"));
				}
			}
		}
	}
#endif /* WITHUSERAMDISK */
#if WITHUSEAUDIOREC
	sdcardinitialize();			// перевод state machine в начальное состояние
#endif /* WITHUSEAUDIOREC */

#if WITHMODEM
	modem_initialze();
#endif /* WITHMODEM */

#if WITHINTEGRATEDDSP	/* в программу включена инициализация и запуск DSP части. */
	buffers_start();	// DSP processing process
	hftrx_init();		// цифровая обработка подготавливается
	InitNoiseReduction();

#if WITHRTOS

	static __NO_INIT __ALIGNED(DCACHEROWSIZE) uint8_t procthread [16 * 1024 * 1024];
	VERIFY(thread_create_user(audioproc_thread, NULL, procthread, sizeof procthread, TTASK_AFFINITY_AUDIOPROC, "audioproc_thread"));
#else /* WITHRTOS */
	{
		static dpcobj_t user_audioproc_dpc;
		dpcobj_initialize(& user_audioproc_dpc, user_audioproc, NULL, "user_audioproc_dpc");

		// CPUSTYLE_STM32MP1: DSP обработка выполняется в обработчике REALTIME прерываний от DMA - CORE #1 - потому туда помещать ещё аудиообработку проблематично по произволдительности
	#if ! WITHINTEGRATEDDSP || ! WITHSMPSYSTEM || CPUSTYLE_XC7Z || CPUSTYLE_STM32MP1
		board_dpc_addentry(& user_audioproc_dpc, 0);
	#elif (HARDWARE_NCORES == 2)
		board_dpc_addentry(& user_audioproc_dpc, 1);
	#elif (HARDWARE_NCORES == 8)
		board_dpc_addentry(& user_audioproc_dpc, 6);
	#elif WITHINTEGRATEDDSP
		board_dpc_addentry(& user_audioproc_dpc, 2);
	#endif /* WITHINTEGRATEDDSP */
	}
#endif /* WITHRTOS */

#if WITHSUBTONES && 1
	dtmf_initialize();
	ctcss_initialize();
#endif /* WITHSUBTONES */
	modem_init();	// ofdm/qpsk/bpsk
#endif /* WITHINTEGRATEDDSP */

#if WITHUSBHW
	if (bootloader_withusb())
		board_usb_activate();		// USB device and host start
#endif /* WITHUSBHW */

	// TODO: у аудио кодека и IF кодека могут быть раные требования
#if defined(CODEC1_TYPE)
	/* требуется ли подача тактирования для инициализации кодека */
	const int reqclk = board_getaudiocodecif()->clocksneed();
#else /* defined(CODEC1_TYPE) */
	const int reqclk = 1;
#endif /* defined(CODEC1_TYPE) */

	if (reqclk != 0)
	{
		hardware_channels_enable();	// SAI, I2S и подключенная на них периферия
		board_set_i2s_enable(1);	// Разрешить FPGA формирование тактовой частоты для кодеков и тактирование I2S
		board_update();		/* вывести забуферированные изменения в регистры */
	}

	board_init_chips2();	// программирование кодеков при подающейся тактовой частоте

	if (reqclk == 0)
	{
		hardware_channels_enable();	// SAI, I2S и подключенная на них периферия
		board_set_i2s_enable(1);	// Разрешить FPGA формирование тактовой частоты для кодеков и тактирование I2S
		board_update();		/* вывести забуферированные изменения в регистры */
	}

#if WITHTOUCHGUI
	gui_initialize();

#if WITHENCODER2
	hamradio_gui_enc2_update();
#endif /* WITHENCODER2 */
#endif /* WITHTOUCHGUI */
#if WITHUSEUSBBT
	bt_initialize();
#endif /* WITHUSEUSBBT */

#if WITHRTOS
	{
		static __NO_INIT __ALIGNED(DCACHEROWSIZE) uint8_t procthread [16 * 1024 * 1024];
		VERIFY(thread_create_user(tuner_thread, NULL, procthread, sizeof procthread, TASK_AFFINITY_ALL, "tuner_thread"));

	}
#endif /* WITHRTOS */
}


// текущее состояние LOCK
uint_fast8_t
hamradio_get_lockvalue_a(void)
{
	const uint_fast8_t bi_main = getbankindex_ab_forcontrols(0);
	return glocks [bi_main];
}
// текущее состояние LOCK
uint_fast8_t
hamradio_get_lockvalue_b(void)
{
	const uint_fast8_t bi_sub = getbankindex_ab_forcontrols(1);
	return glocks [bi_sub];
}

// текущее состояние FAST
uint_fast8_t
hamradio_get_usefastvalue(void)
{
	return gusefast;
}

// LVGL interface functions
int infocb_modea(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%s", hamradio_get_mode_a_value_P());
}

int infocb_modeb(char * b, size_t len, int * pstate)
{
	const char * const name = hamradio_get_mode_b_value_P();
	return local_snprintf_P(b, len, "%s", name);
}

int infocb_ant5(char * b, size_t len, int * pstate)
{
#if WITHANTSELECTRX || WITHANTSELECT1RX || WITHANTSELECT2 || WITHANTSELECT
	return local_snprintf_P(b, len, "%s", hamradio_get_ant5_value());
#else
	return 0;
#endif /* xxx */
}

int infocb_preamp_ovf(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%s", hamradio_get_pre_value());
}

int infocb_tune(char * b, size_t len, int * pstate)
{
#if WITHTX && WITHAUTOTUNER
	const uint_fast8_t state = hamradio_get_tunemodevalue();
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "TUN" : "");
#else
	return 0;
#endif
}

int infocb_bypass(char * b, size_t len, int * pstate)
{
#if WITHAUTOTUNER
	const uint_fast8_t state = hamradio_get_bypvalue();
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "BYP" : "TNR");
#else
	return 0;
#endif
}

int infocb_rxbwval(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%s", hamradio_get_rxbw_value4());
}

#if WITHELKEY
int infocb_wpm(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%uwpm", (int) hamradio_get_cw_wpm());
}
#endif /* WITHELKEY */

#if WITHUSEAUDIOREC
int infocb_rec(char * b, size_t len, int * pstate)
{
	const uint_fast8_t state = hamradio_get_rec_value();	// не-0: запись включена
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "REC" : "PAU");
}
#endif /* WITHUSEAUDIOREC */

int infocb_spk(char * b, size_t len, int * pstate)
{
	const uint_fast8_t state = hamradio_get_spkon_value();	// не-0: динамик включен
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "SPK" : "");
}

int infocb_bkin(char * b, size_t len, int * pstate)
{
	const uint_fast8_t state = hamradio_get_bkin_value();	// не-0: break-in включен
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "BKIN" : "BKIN");
}

int infocb_usbact(char * b, size_t len, int * pstate)
{
#if defined (WITHUSBHW_HOST) || defined (WITHUSBHW_EHCI)
	const uint_fast8_t state = hamradio_get_usbmsc_active();	// не-0: USB active
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "USB" : "USB");
#else
	return 0;
#endif
}

int infocb_btact(char * b, size_t len, int * pstate)
{
#if WITHUSEUSBBT && (defined (WITHUSBHW_HOST) || defined (WITHUSBHW_EHCI))

	const uint_fast8_t state = hamradio_get_usbbth_active();	// не-0: USB active
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "BT" : "BT");
#else
	return 0;
#endif
}

int infocb_vfomode(char * b, size_t len, int * pstate)
{
	uint_fast8_t state;	// state - признак активного SPLIT (0/1)
	const char * const label = hamradio_get_vfomode3_value(& state);
	return local_snprintf_P(b, len, "%s", label);
}

int infocb_classa(char * b, size_t len, int * pstate)
{
	const uint_fast8_t state = hamradio_get_classa();	// не-0: Class-A active
	return local_snprintf_P(b, len, "%s", state ? "Class-A" : "");
}

int infocb_nr(char * b, size_t len, int * pstate)
{
	int_fast32_t grade;
	const uint_fast8_t state = hamradio_get_nrvalue(& grade);
	return local_snprintf_P(b, len, "%s", state ? "NR" : "");
}

int infocb_txrx(char * b, size_t len, int * pstate)
{
	const uint_fast8_t state = hamradio_get_tx();
	* pstate = state;
	return local_snprintf_P(b, len, "%s", state ? "TX" : "RX");
}

int infocb_notch(char * b, size_t len, int * pstate)
{
#if WITHNOTCHONOFF || WITHNOTCHFREQ
	int_fast32_t freq;
	const uint_fast8_t state = hamradio_get_notchvalue(& freq);
	const char * const label = hamradio_get_notchtype5_P();
	const char * const labels [2] = { label, label, };
	return local_snprintf_P(b, len, "%s", labels [state]);
#else
	return 0;
#endif /* WITHNOTCHONOFF || WITHNOTCHFREQ */
}

int infocb_agc(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%s", hamradio_get_agc3_value());
}

int infocb_lock(char * b, size_t len, int * pstate)
{
	const uint_fast8_t lockv = hamradio_get_lockvalue_a();
	const uint_fast8_t fastv = hamradio_get_usefastvalue();

	static const char text0 [] = "";
	static const char text1 [] = "LOCK";
	static const char text2 [] = "FAST";
	const char * const labels [4] = { text0, text2, text1, text1, };
	return local_snprintf_P(b, len, "%s", labels [lockv * 2 + fastv]);
}

int infocb_voxtune(char * b, size_t len, int * pstate)
{
	static const char text_vox [] = "VOX";
	static const char text_tun [] = "TUN";
	static const char text_nul [] = "";

	const uint_fast8_t tunev = hamradio_get_tunemodevalue();
	const uint_fast8_t voxv = hamradio_get_voxvalue();

	const char * const labels [4] = { text_nul, text_vox, text_tun, text_tun, };

	return local_snprintf_P(b, len, "%s", labels [tunev * 2 + voxv]);
}

int infocb_datamode(char * b, size_t len, int * pstate)
{
	const uint_fast8_t state = hamradio_get_datamode();	// не-0: USB active
	return local_snprintf_P(b, len, "%s", state ? "DAT" : "");
}

int infocb_voltlevel(char * b, size_t len, int * pstate)
{
#if WITHVOLTLEVEL
	const int voltx = hamradio_get_volt_value();	// Напряжение в сотнях милливольт т.е. 151 = 15.1 вольта
	const int volts = voltx / 10;
	const int volts01 = voltx > 0 ? (voltx % 10) : (- voltx % 10);
	return local_snprintf_P(b, len, "%d.%dV", volts, volts01);
#else
	return 0;
#endif
}

// Печать времени - только часы и минуты, без секунд
// Jan-01 13:40
int infocb_datetime12(char * b, size_t len, int * pstate)
{
#if defined (RTC1_TYPE)

	uint_fast16_t year;
	uint_fast8_t month, day;
	uint_fast8_t hour, minute, seconds;
	static const char months [12] [4] =
	{
		"JAN",
		"FEB",
		"MAR",
		"APR",
		"MAY",
		"JUN",
		"JUL",
		"AUG",
		"SEP",
		"OCT",
		"NOV",
		"DEC",
	};

	board_rtc_cached_getdatetime(& year, & month, & day, & hour, & minute, & seconds);

	return local_snprintf_P(b, len, "%s-%02d %02d%c%02d",
		months [month - 1],
		(int) day,
		(int) hour,
		((seconds & 1) ? ' ' : ':'),	// мигающее двоеточие с периодом две секунды
		(int) minute
		);
#else
	return 0;
#endif
}

int infocb_attenuator(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%s", hamradio_get_att_value_P());
}

static void xsplit_freq(uint64_t freq, unsigned * mhz, unsigned * khz, unsigned * hz)
{
    * mhz = freq / 1000000;
    * khz = (freq / 1000) % 1000;
    * hz = freq % 1000;
}

int infocb_freqa(char * b, size_t len, int * pstate)
{
	unsigned mhz, khz, hz;

	xsplit_freq(hamradio_get_freq_a(), & mhz, & khz, & hz);
	return local_snprintf_P(b, len, "%u.%03u.%03u", mhz, khz, hz);
}

int infocb_freqb(char * b, size_t len, int * pstate)
{
	unsigned mhz, khz, hz;
	uint_fast8_t state;
	hamradio_get_vfomode3_value(& state);
	* pstate = state;

	xsplit_freq(hamradio_get_freq_b(), & mhz, & khz, & hz);
	return local_snprintf_P(b, len, "%u.%03u.%03u", mhz, khz, hz);
}

int infocb_rxbw(char * b, size_t len, int * pstate)
{
	return local_snprintf_P(b, len, "%s", hamradio_get_rxbw_label3());
}

int infocb_siglevel(char * b, size_t len, int * pstate)
{
#if WITHIF4DSP
	int_fast16_t tracemaxi10;
	const int_fast16_t rssi10 = dsp_rssi10(& tracemaxi10, 0);	/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */

	// в формате при наличии знака числа ширина формата отностися ко всему полю вместе со знаком
	return local_snprintf_P(b, len, PSTR("%-+4d" "dBm"), (int) (tracemaxi10 / 10));
#else
	return 0;
#endif
}

int infocb_currlevel(char * b, size_t len, int * pstate)
{
#if WITHCURRLEVEL || WITHCURRLEVEL2
	int_fast16_t drainx = hamradio_get_pacurrent_value();	// Ток в десятках милиампер (до 2.55 ампера), может быть отрицательным

	const int draina = drainx / 100;
	const int drains01a = drainx > 0 ? (drainx % 100) : (- drainx % 100);
	return local_snprintf_P(b, len, "%d.%dA", draina, drains01a);
#else
	return 0;
#endif
}

int infocb_thermo(char * b, size_t len, int * pstate)
{
#if (WITHTHERMOLEVEL || WITHTHERMOLEVEL2)
	int_fast16_t tempv = hamradio_get_PAtemp_value();	// Градусы в десятых долях

	if (tempv != INT16_MAX)
	{
		// 50+ - красный
		// 30+ - желтый
		// ниже 30 зеленый
		if (tempv > 999)
			tempv = 999; //- tempv;

		if (tempv < 0)
		{
			tempv = 0; //- tempv;
		}
		else if (tempv >= 500)
		{
			;
		}
		else if (tempv >= 300)
		{
			;
		}
		else
		{
			;
		}
		const int thermoa = tempv / 10;
		const int thermos01a = tempv > 0 ? (tempv % 10) : (- tempv % 10);
		return local_snprintf_P(b, len, "%d.%d", thermoa, thermos01a);
	}
	else
	{
		// термодатчик не подключен
		return local_snprintf_P(b, len, "T--");
	}
#else
	return 0;
#endif
}

#endif /* ! WITHISBOOTLOADER */

// инициализация главной машины состояний и запуск опроса елавиатуры/валкодеров
void hamradio_main_start(void)
{
#if ! WITHISBOOTLOADER
	{
		static ticker_t ticker;

		ticker_initialize(& ticker, UI_TICKS_PERIOD, refreshticker_cb, NULL, "UI");	// вызывается с частотой 1/UI_TICKS_PERIOD (например, 20 Гц) с запрещенными прерываниями.
		ticker_add(& ticker);
	}
	{
		static ticker_t ticker;
		static dpcobj_t dpcobj;	// 1s

		dpcobj_initialize(& dpcobj, dpc_1s_timer_fn, NULL, "dpc_1s_timer_fn");
		ticker_initialize_user(& ticker, 1000, & dpcobj, "1s");
		ticker_add(& ticker);
	}

	{
		static dpcobj_t dpcobj;	// displatch

		IRQLSPINLOCK_INITIALIZE(& boardupdatelock);
		dpcobj_initialize(& dpcobj, dpc_displatch_timer_fn, NULL, "dpc_displatch_timer_fn");
		ticker_initialize_user_display(& displatchticker, calcdivround2(1000, glatchfps), & dpcobj, "latch");	// 50 ms - обновление с частотой 20 герц
		ticker_add(& displatchticker);
	}
	{
		static ticker_t refreshticker;
		static dpcobj_t dpcobj;	// display refresh

		dpcobj_initialize(& dpcobj, dpc_displatch_refresh_fn, NULL, "dpc_displatch_refresh_fn");
		board_dpc_addentry(& dpcobj, board_dpc_coreid());
		ticker_initialize_user_display(& refreshticker, calcdivround2(1000, param_val(& xgdisplayfreqsfps)), & dpcobj, "refreesh");	// 50 ms - обновление с частотой 20 герц
		ticker_add(& refreshticker);
	}

	{
		static ticker_t ticker;
		static dpcobj_t dpcobj;	// 0.1s

		dpcobj_initialize(& dpcobj, dpc_0p1_s_timer_fn, NULL, "0p1_s");
		ticker_initialize_user(& ticker, 100, & dpcobj, "0p1s");
		ticker_add(& ticker);
	}

#if WITHDEBUG
	{
		static dpcobj_t dpcobj;	// debug keyboard spool

		dpcobj_initialize(& dpcobj, keyspoolprocess, NULL, "keyspoolprocess");
		board_dpc_addentry(& dpcobj, board_dpc_coreid());
	}
#endif
	{
		static dpcobj_t dpcobj;	// app spool

		dpcobj_initialize(& dpcobj, appspoolprocess, NULL, "appspoolprocess");
		board_dpc_addentry(& dpcobj, board_dpc_coreid());
	}
	// начальная инициализация
//	bandsmap_verify();
//	moderowinfo();
	seq_purge();

#if FQMODEL_GEN500
	gdialfreqs [getbankindex_raw(0)] = 434085900UL;
	gdialfreqs [getbankindex_raw(1)] = 434085900UL;
#endif /* FQMODEL_GEN500 */

	updateboard();	/* полная перенастройка (как после смены режима) - режим приема */
	updateboard2();			/* настройки валкодера и цветовой схемы дисплея. */
	//display2_needupdate();

#if 0 && MODEL_MAXLAB
	// тестирование алгоритма для MAXLAB
	{
		unsigned n;
		uint_fast32_t f;

		f = 5500000;
		for (n = 0; n < 1000; n += 50)
			synth_lo1_setfreq(f + n. getlo1div(tx));
		f = 5999000;
		for (n = 0; n < 1000; n += 50)
			synth_lo1_setfreq(f + n, getlo1div(tx));
		//for (;;)
		//	;
	}
#endif

#if FQMODEL_GEN500
	{
		const spitarget_t target = targetpll2;		/* addressing to chip */

		void prog_cmx992_print(spitarget_t target), prog_cmx992_initialize(spitarget_t target);

		//prog_cmx992_initialize(target);
		for (;;)
			prog_cmx992_print(target);

		//display2_needupdate();	// Обновление дисплея - всё, включая частоту

		//prog_pll1_init();
		synth_lo1_setfreq((434085900UL - 10700000UL) / 3. getlo1div(gtx));
		for (;;)
			;
	}
#endif /* FQMODEL_GEN500 */
#endif /* ! WITHISBOOTLOADER */

	// выполнение основного цикла
#if WITHISBOOTLOADER && WITHISBOOTLOADERFATFS
	void (* const mainfn)(void * ctx) = bootloader_fatfs_mainloop;
#elif WITHISBOOTLOADER0
	void (* const mainfn)(void * ctx) = bootloader0_mainloop;
#elif WITHCTRLBOARDT507
	void (* const mainfn)(void * ctx) = ctlboardt507_mainloop;
#elif WITHISBOOTLOADER
	void (* const mainfn)(void * ctx) = bootloader_mainloop;
#elif 0
	void (* const mainfn)(void * ctx) = hamradio_mainloop_beacon;
#else
	void (* const mainfn)(void * ctx) = application_mainloop;
#endif

#if WITHRTOS
	{
		static dpcobj_t dpcobj;	// main loop

		dpcobj_initialize(& dpcobj, mainfn, NULL, "main_loop");
		board_dpc_addentry(& dpcobj, board_dpc_coreid());
	}
#else /* WITHRTOS */
	for (;;)
	{
		mainfn(NULL);
	}
#endif /* WITHRTOS */
}
#else
void applowinitialize(void)
{
	TP();
}
void application_initialize(void)
{
	TP();
}
void hamradio_main_start(void)
{
	TP();
}
#endif
