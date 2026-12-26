/* $Id$ */
//
// Сиквенсор переключения приём-передача и назад.
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//


#include "hardware.h"
#include "formats.h"	// for debug prints
#include "radio.h"
#include "board.h"
#include "clocks.h"
#include <atomic>

#define SEQNTICKS(v) (((v) + (SEQ_TICKS_PERIOD - 1)) / SEQ_TICKS_PERIOD)


// вызывается из SYSTEM обработчика прерываний
// keydown - ормирование незадержанного сигнвлв самоконтроля
static void
seq_txpath_set(portholder_t txpathstate, uint_fast8_t keydown)
{
#if WITHINTEGRATEDDSP
	dsp_txpath_set(txpathstate, keydown);
#endif
	hardware_txpath_set(txpathstate, keydown);
}

enum {
	SEQST_INITIALIZE,			// ничего не передается - начальное состояние сиквенсора
	SEQST_RXFADEOUT,			// Плавное выключение звука на приёме
	SEQST_PUSHED_WAIT_ACK_TX,	// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
	SEQST_WAIT_ACK_TX,			// ждем перехода на передачу от пользовательской программы
	SEQST_PUSHED_HOLDTX,		// ждём, когда переключится антенное реле на передачу
	SEQST_HOLDTX,				// ждём пока не исчезнет запрос на передачу
	SEQST_RGBEEP,				// перед переходом на приём, после отпускания тангенты - формирование звукового сигнала (roger beep)
	SEQST_PUSHED_SWITCHTORX,	// ждем перехода на на приём от пользовательской программы
	SEQST_SWITCHTORX,			// ожидание перепрограммирования переиферии на приём - пока переключаем SPI регистры
	SEQST_RXFADEIN,				// Плавное включение звука на приёме
	//
	SEQST_MAX		// не используется в сиквенсоре.- количество состояний
};

// Значения для выбора из таблицы управления трактом.
// Последняя размерность в данной таблице: 0: keyup, 1: keydown
static const uint_fast8_t seqtxgfi [SEQST_MAX] [2] =
{
	{ TXGFI_RX,			TXGFI_RX,		},	// SEQST_INITIALIZE,		// ничего не передается - начальное состояние сиквенсора
	{ TXGFI_RX,			TXGFI_RX, 		},	// SEQST_RXFADEOUT,			// Плавное выключение звука на приёме
	{ TXGFI_TRANSIENT,	TXGFI_TRANSIENT, }, // SEQST_PUSHED_WAIT_ACK_TX,// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
	{ TXGFI_TRANSIENT,	TXGFI_TRANSIENT, }, // SEQST_WAIT_ACK_TX,		// ждем перехода на передачу от пользовательской программы
	{ TXGFI_TRANSIENT,	TXGFI_TRANSIENT, }, // SEQST_PUSHED_HOLDTX,		// ждём, когда переключится антенное реле на передачу
	{ TXGFI_TX_KEYUP,	TXGFI_TX_KEYDOWN, }, // SEQST_HOLDTX,			// ждём пока не исчезнет запрос на передачу
	{ TXGFI_TX_KEYUP,	TXGFI_TX_KEYDOWN, }, // SEQST_RGBEEP,			// перед переходом на приём, после отпускания тангенты - формирование звукового сигнала (roger beep)
	{ TXGFI_TRANSIENT,	TXGFI_TRANSIENT, },	// SEQST_PUSHED_SWITCHTORX,	// ждем перехода на на приём от пользовательской программы
	{ TXGFI_TRANSIENT,	TXGFI_TRANSIENT, },	// SEQST_SWITCHTORX,		// ожидание перепрограммирования переиферии на приём - пока переключаем SPI регистры
	{ TXGFI_TRANSIENT,	TXGFI_TRANSIENT, },	// SEQST_RXFADEIN,			// Плавное включение звука на приёме
};

// Значения для выбора из таблицы управления трактом.
// Последняя размерность в данной таблице: 0: keyup, 1: keydown
static const uint_fast8_t seqtxstate [SEQST_MAX] =
{
	0,	// SEQST_INITIALIZE,			// ничего не передается - начальное состояние сиквенсора
	0,	// SEQST_RXFADEOUT,			// Плавное выключение звука на приёме
	0,	// SEQST_PUSHED_WAIT_ACK_TX,	// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
	1,	// SEQST_WAIT_ACK_TX,			// ждем перехода на передачу от пользовательской программы
	1,	// SEQST_PUSHED_HOLDTX,			// ждём, когда переключится антенное реле на передачу
	1,	// SEQST_HOLDTX,				// ждём пока не исчезнет запрос на передачу
	1,	// SEQST_RGBEEP,				// перед переходом на приём, после отпускания тангенты - формирование звукового сигнала (roger beep)
	1,	// SEQST_PUSHED_SWITCHTORX,		// ждем перехода на на приём от пользовательской программы
	0,	// SEQST_SWITCHTORX,			// ожидание перепрограммирования переиферии на приём - пока переключаем SPI регистры
	0,	// SEQST_RXFADEIN,			// Плавное включение звука на приёме
};

// состояния на вход rx fader
static const uint_fast8_t seqtfadertate [SEQST_MAX] =
{
	1,	// SEQST_INITIALIZE,			// ничего не передается - начальное состояние сиквенсора
	0,	// SEQST_RXFADEOUT,			// Плавное выключение звука на приёме
	0,	// SEQST_PUSHED_WAIT_ACK_TX,	// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
	0,	// SEQST_WAIT_ACK_TX,			// ждем перехода на передачу от пользовательской программы
	0,	// SEQST_PUSHED_HOLDTX,			// ждём, когда переключится антенное реле на передачу
	0,	// SEQST_HOLDTX,				// ждём пока не исчезнет запрос на передачу
	0,	// SEQST_RGBEEP,				// перед переходом на приём, после отпускания тангенты - формирование звукового сигнала (roger beep)
	0,	// SEQST_PUSHED_SWITCHTORX,		// ждем перехода на на приём от пользовательской программы
	0,	// SEQST_SWITCHTORX,			// ожидание перепрограммирования переиферии на приём - пока переключаем SPI регистры
	1,	// SEQST_RXFADEIN,			// Плавное включение звука на приёме
};

// Названия состояний сиквенсора - для отладочной печати
static const char * const seqnames [SEQST_MAX] =
{
	"SEQST_INITIALIZE",			// ничего не передается - начальное состояние сиквенсора
	"SEQST_RXFADEOUT",			// Плавное выключение звука на приёме
	"SEQST_PUSHED_WAIT_ACK_TX",	// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
	"SEQST_WAIT_ACK_TX",		// ждем перехода на передачу от пользовательской программы
	"SEQST_PUSHED_HOLDTX",		// ждём, когда переключится антенное реле на передачу
	"SEQST_HOLDTX[4]",			// ждём пока не исчезнет запрос на передачу
	"SEQST_RGBEEP",				// перед переходом на приём, после отпускания тангенты - формирование звукового сигнала (roger beep)
	"SEQST_PUSHED_SWITCHTORX",	// ждем перехода на на приём от пользовательской программы
	"SEQST_RXFADEIN",			// Плавное включение звука на приёме
	"SEQST_SWITCHTORX",			// ожидание перепрограммирования переиферии на приём - пока переключаем SPI регистры
};


// vox and mox parameters
// здесь используются 16-битные переменные
// так как максимальная задержка VOX - 2.5 секунды (500 тиков),
// и максимальная задержка QSK - 1.6 секунды (320 тиков).

static	uint_fast32_t bkin_ticks;	/* задержка отпускания qsk в тиках (смотри TICKS_FREQUENCY) */
static 	uint_fast32_t vox_ticks;	/* задержка отпускания vox в тиках (смотри TICKS_FREQUENCY) */

static std::atomic<uint_fast32_t> bkin_count;
static std::atomic<uint_fast32_t> vox_count;

#if WITHVOX
static int	vox_level;	/* уровень срабатывания VOX */
static int	avox_level;	/* уровень срабатывания anti-VOX */
#endif /* WITHVOX */

static std::atomic<uint_fast32_t>	seq_rgbeep;			/* разрешение формирование roger beep */
//static uint_fast8_t	seq_rgbeeptype;		/* вид roger beep */

// sequenser parameers
static int_fast32_t rxtxticks;
static int_fast32_t txrxticks;
static int_fast32_t pretxticks;	// время выключения тракта RX в слуаче совмещённого тракта перед коммутацией на передачу.
static int_fast32_t rgbeepticks;	// время формирование roger beep
static int_fast32_t faderticks;	/* задержка для включения/выключения тракта приёма */

static std::atomic<uint_fast32_t> ptt;	// запрос на передачу от пользовательской программы
static std::atomic<uint_fast32_t> usertxstate;	/* 0 - периферия находимся в состоянии приёма, иначе - в состоянии передачи */

static std::atomic<uint_fast32_t> seqstate;
static int_fast32_t seqpushtime;	// Возможные количства "тиков" на передачу и на приём
static LCLSPINLOCK_t seqlock = IRQLSPINLOCK_INIT;


/* процедура возвращает из сиквенсора запрос на переключение на передачу в основную программу */
uint_fast8_t seq_get_txstate(void)
{
	return seqtxstate [seqstate];
}

#if WITHVOX


/* установить уровень срабатывания vox и anti-vox */
/* TODO:	Скорее всего, увеличение чувствительности VOX должно снижать порог срабатывания, с которым сравнивает vox_probe().
*/
void vox_set_levels(uint_fast8_t vlevel, uint_fast8_t alevel)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);
	
	vox_level = vlevel;	// 0..100
	avox_level = alevel;	// 0..100

	IRQLSPIN_UNLOCK(& seqlock, oldIrql);

}

static int vscale(int v, int mag)
{
	return v * mag / 100;
}
 
/* предъявить для проверки детектированный уровень сигнала и anti-vox */
// Вызывается при запрещённых прерываниях.
static void vox_probe(uint_fast8_t vlevel, uint_fast8_t alevel)
{
	//PRINTF("vlevel=%u,vox_level=%u, %d\n", vlevel, vox_level, vscale(vlevel, vox_level));
	// vlevel, alevel - значение 0..UINT8_MAX
	if (vscale(vlevel, vox_level) > vscale(alevel, avox_level))
	{
		vox_count = vox_ticks;
	}
}

/* разрешение (не-0) или запрещение (0) работы vox. */
void 
seq_set_vox_time(
	int_fast32_t argvox_delay_tens	/* задержка отпускания vox в 1/100 секундных интервалах */
	)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);
	vox_ticks = SEQNTICKS(10 * argvox_delay_tens);
	IRQLSPIN_UNLOCK(& seqlock, oldIrql);
}

#endif

/* разрешение (не-0) или запрещение (0) работы BREAK-IN. */
void 
seq_set_bkin_time(
	int_fast32_t abkin_delay	/* задержка отпускания break-in в 1/100 секундных интервалах */
	)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);
	bkin_ticks = SEQNTICKS(abkin_delay);
	IRQLSPIN_UNLOCK(& seqlock, oldIrql);
}

/* разрешение формирования roger beep */
void 
seq_set_rgbeep(
	uint_fast8_t state		/* разрешение (не-0) или запрещение (0). */
	)	
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);
	seq_rgbeep = state;
	IRQLSPIN_UNLOCK(& seqlock, oldIrql);
}


/* подготовка работы задержек переключения приём-передача. Вызывается при запрещённых прерываниях. */
void 
vox_initialize(void)
{
	//bkin_count = vox_count = vox_count_stk = 0;
	bkin_ticks = SEQNTICKS(250);
	vox_ticks = SEQNTICKS(1000); /* Одна секунда */
	//vox_level = avox_level = 0;
	//seq_voxenable = 0;
	//seq_cwenable = 0;
}

uint_fast8_t vox_getptt(void)
{
	return vox_count != 0;
}

uint_fast8_t vox_getbkin(void)
{
	return bkin_count != 0;
}


////////////////////////////////

enum { QUEUEUESIZE = 5 * SEQNTICKS(WITHMAXRXTXDELAY) + SEQNTICKS(WITHMAXTXRXDELAY) * 2 + SEQNTICKS(WITHMAXFADERDELAY) };

// очередь организована как массив битов
static uint8_t keyqueuebuff [(QUEUEUESIZE + 7) / 8];
static unsigned keyqueueput;
static unsigned keyqueueget;
//static uint_fast8_t keyqueuecnt;

static void keyqueuein(uint_fast8_t v)
{
	const unsigned next = (keyqueueput + 1) % QUEUEUESIZE;
	if (next != keyqueueget)
	{
		// очередь организована как массив битов
		if (v != 0)
			keyqueuebuff [keyqueueput / 8] |= rbvalues [keyqueueput % 8];
		else
			keyqueuebuff [keyqueueput / 8] &= ~ rbvalues [keyqueueput % 8];
		keyqueueput = next;
		//keyqueuecnt += v;
	}	
	else
	{
#if WITHDEBUG
		PRINTF(PSTR("keyqueuein(%d) to full buffer, seqstate=%s\n"), v, seqnames [seqstate]);
#endif /* WITHDEBUG */
	}
}

// вывести бтт из очереди
// функция должна возвращать 0 или 1 и никак не другие значения
static uint_fast8_t keyqueueout(void)
{
	if (keyqueueget != keyqueueput)
	{
		// очередь организована как массив битов
		const uint_fast8_t v = (keyqueuebuff [keyqueueget / 8] & rbvalues [keyqueueget % 8]) != 0;
		keyqueueget = (keyqueueget + 1) % QUEUEUESIZE;
		//keyqueuecnt -= v;
		return v;
	}
	return 0;
}

#if 0
// количество ненулевых битов в очереди.
// функция должна возвращать 0 или н-ноль
static uint_fast8_t keyqueueact(void)
{
	return keyqueuecnt != 0;
}
#endif

// очистить очередь
static void keyqueueclear(void)
{
	//keyqueuecnt = 0;
	keyqueueget = keyqueueput = 0;
}

/* Начальное значение параметров управления трактом - для исключения использования неинициализированных значений. */
static const
	portholder_t txgfva0 [TXGFI_SIZE] =	// усостояния выходов для разных режимов
		{ TXGFV_RX, TXGFV_TRANS, TXGFV_TX_SSB, TXGFV_TX_SSB }; // для SSB
static const
	uint8_t sdtnva0 [TXGFI_SIZE] =	// признаки включения самоконтроля для разных режимов
		{ 0, 0, 0, 0 };	// для SSB

static const portholder_t * txgfp = txgfva0;	// параметры управления трактом
static const uint8_t * sdtnp = sdtnva0;	// параметры управления самоконтролем

/* как включать тракт в данном режиме работы из прерываний */
void seq_set_txgate(
	const portholder_t * atxgfp,
	const uint8_t * asdtnp
	)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);
	txgfp = atxgfp;	// параметры управления трактом
	sdtnp = asdtnp;	// параметры управления самоконтролем
	IRQLSPIN_UNLOCK(& seqlock, oldIrql);
}	

/* в зависимсти от текущего режима возвращает признак для перехода (или невыхода) из
   состояния передачи. Формирует сигналы управления трактом передачи и самоконтроля.

   Вызывается из seq_spool_ticks().
*/
static uint_fast8_t 
seqhastxrequest(void)
{
	return !! ptt;
}

// 
// сиквенсор переключения приём-передача и назад.
// переключение на передачу и приём осуществляется из user-mode программ
// (через spi-управляемые компоненты). после переключения на передачу
// отмеряется задержка до следующего тика (или больше) rxtxticks и выдаётся арраратный
// сигнал на разрешение формирование телеграфного или ssb сигнала.
// при переходе на приём сперва снимается аппаратный сигнал,
// затем после задержки rxtxticks выдаётся команда
// в программно управляемые компоненты приёмопередатчика.
//
// hardware_txsignal_enable(txgate) - аппаратное управление выдачей несущей
// board_sidetone_enable(tx) - выдача сигнала самоконтроля
//


// вызывается из SYSTEM обработчика прерываний. Желательно вызывать самым первым для уменьшения
// паразитного дрейфа по времени

static void 
seq_spool_ticks(void * ctc)
{
	ASSERT(0 <= rxtxticks);
	ASSERT(0 <= txrxticks);
	ASSERT(0 <= pretxticks);	// время выключения тракта RX в слуаче совмещённого тракта перед коммутацией на передачу.
	ASSERT(0 <= rgbeepticks);	// время формирование roger beep
	ASSERT(0 <= faderticks);	/* задержка для включения/выключения тракта приёма */
	// Поместить в линию задержки данные со стороны источника манипуляции
	//
	const uint_fast8_t keyptt = elkey_get_ptt();	// а так же состояния ручной манипуляции, манипуляции от CAT...
	const uint_fast8_t keydown = elkey_get_output();	// а так же состояния ручной манипуляции, манипуляции от CAT...
	if ((keydown || keyptt))
	{
		bkin_count = bkin_ticks;
	}

	// Выдача сигнала самоконтроля в зависимости от состояния сиквенсора.
	// самоконтроль от ключа передается всегда, может добавится тон от состояния TUNE.
	board_sidetone_enable(sdtnp [seqtxgfi [seqstate] [keydown]] || keydown); // - выдача сигнала самоконтроля
	// использование данных с выхода линии задержки
	/* часть сиквенсора */
	// обработка таймера mox
	if (bkin_count != 0)
		-- bkin_count;
	// обработка таймера vox
	if (vox_count != 0)
		-- vox_count;

	/* В очередь всегда должно помещаться что-либо */
	keyqueuein(keydown);	// В режиме break-in: поместить нажатие в очередь FIFO

	const uint_fast8_t keydowndly = keyqueueout();
	/* переходы по состояниям сиквенсора, в которых отсчитываются тики системного таймера */
	switch (seqstate)
	{
	case SEQST_INITIALIZE:
		// начальное состояние - проверяются источники запросов на переход в режим передачи
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		if (seqhastxrequest() != 0)
		{
			// Если запрос на передачу появился - выполняем всю последовательность действий до перехода на передачу.
			if ((seqpushtime = faderticks) != 0)
			{
				// Плавное выключение звука на приёме
				seqstate = SEQST_RXFADEOUT;
			}
			else if ((seqpushtime = pretxticks) == 0)
			{
				// обычная работа
				seqstate = SEQST_WAIT_ACK_TX;
			}
			else
			{
				// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
				seqstate = SEQST_PUSHED_WAIT_ACK_TX;
			}
		}
		break;

	case SEQST_RXFADEOUT:
		ASSERT(seqpushtime > 0);
		// Плавное выключение звука на приёме
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		if (seqhastxrequest() == 0)
		{
			seqpushtime = faderticks - (seqpushtime - 1);
			seqstate = SEQST_RXFADEIN;
		}
		else if (-- seqpushtime == 0)
		{
			// Начинаем переключаться на передачу
			if ((seqpushtime = pretxticks) == 0)
			{
				// обычная работа
				seqstate = SEQST_WAIT_ACK_TX;
			}
			else
			{
				// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
				seqstate = SEQST_PUSHED_WAIT_ACK_TX;	
			}
		}
		break;

	case SEQST_PUSHED_SWITCHTORX:	
		ASSERT(seqpushtime > 0);
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		// ждем перехода на на приём от пользовательской программы
		// обработка ожиданий времени при переходах между состояниями.
		if (-- seqpushtime == 0)
		{
			seqstate = SEQST_SWITCHTORX;	// на следующем такте будет выполняться запомненное состояние.
		}
		break;


	case SEQST_PUSHED_HOLDTX:
		ASSERT(seqpushtime > 0);
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		// обработка ожиданий времени при переходах между состояниями.
		// ждём, когда переключится антенное реле на передачу
		if (-- seqpushtime == 0)
		{
			seqstate = SEQST_HOLDTX;	// на следующем такте будет выполняться запомненное состояние.
		}
		break;

	// перед переходом на приём, после отпускания тангенты - формирование звукового сигнала (roger beep)
	case SEQST_RGBEEP:
		ASSERT(seqpushtime > 0);
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [keydowndly]], keydown);	// - аппаратное управление выдачей несущей
		if (-- seqpushtime != 0)
		{
		}
		else if ((seqpushtime = txrxticks) == 0)
		{
			board_rgrbeep_enable(0);
			seqstate = SEQST_SWITCHTORX;
		}
		else
		{
			board_rgrbeep_enable(0);
			/* ждём указанное время и перепрограммируем (через SPI) на приём */
			seqstate = SEQST_PUSHED_SWITCHTORX;	// ждем перехода на на приём от пользовательской программы
		}
		break;

	case SEQST_PUSHED_WAIT_ACK_TX:
		ASSERT(seqpushtime > 0);
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		// Ждём, пока в SW-2011-RDX выключится сигнал TX1 и будем переходить на передачу.
		if (-- seqpushtime == 0)
		{
			seqstate = SEQST_WAIT_ACK_TX;	// на следующем такте будет выполняться запомненное состояние.
		}
		break;

	// Режм передачи. Поскольку режим работы может поменяться
	// до перехода в режим приёма, комбинация условий режима работы проверяется
	// на каждом "тике" таймера.
	case SEQST_HOLDTX:
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [keydowndly]], keydown);	// - аппаратное управление выдачей несущей
		if (seqhastxrequest() == 0)
		{
			// Если запрос на передачу исчез - выполняем всю последовательность действий до перехода на приём.
			// Проверяем, не надо ли формировать roger beep
			if (seq_rgbeep != 0 && (seqpushtime == rgbeepticks) != 0)
			{
				board_rgrbeep_enable(1);
				seqstate = SEQST_RGBEEP;
			}
			else if ((seqpushtime = txrxticks) == 0)
			{
				seqstate = SEQST_SWITCHTORX;
			}
			else
			{
				/* ждём указанное время и перепрограммируем (через SPI) на приём */
				seqstate = SEQST_PUSHED_SWITCHTORX;	// ждем перехода на на приём от пользовательской программы
			}
		}
		break;

	// ожидание перепрограммирования переиферии на передачу - пока переключаем SPI регистры
	// ждём перехода user mode программы на передачу
	case SEQST_WAIT_ACK_TX:
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		if (usertxstate != 0)
		{
			// дождались ответа от user-mode программы - переключение на передачу произошло
			/* ждём и включаем несущую */
			if ((seqpushtime = rxtxticks) == 0)
			{
				seqstate = SEQST_HOLDTX;
			}
			else
			{
				seqstate = SEQST_PUSHED_HOLDTX;	// ждём, когда переключится антенное реле на передачу
			}
		}
		break;

	case SEQST_SWITCHTORX:
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		// ожидание перепрограммирования переиферии на приём - пока переключаем SPI регистры
		// ждём перехода user mode программы на приём
		if (usertxstate == 0)
		{
			// уже всё перепрограммировалось на приём
			// Плавное включение звука на приёме
			seqstate = SEQST_RXFADEIN;
			seqpushtime = faderticks;
		}
		break;

	case SEQST_RXFADEIN:
		ASSERT(seqpushtime > 0);
		// Плавное включение звука на приёме
		seq_txpath_set(txgfp [seqtxgfi [seqstate] [0]], keydown);	// - аппаратное управление выдачей несущей
		if (seqhastxrequest() != 0)
		{
			seqpushtime = faderticks - (seqpushtime - 1);
			seqstate = SEQST_RXFADEOUT;	// авключение звука
		}
		else if (-- seqpushtime == 0)
		{
			// звук восстановили
			// уже всё перепрограммировалось на приём
			// переход в состояние ожидания
			seqstate = SEQST_INITIALIZE;
		}
		break;
	}
}

// Разрешение звука на приёме
int seq_rxfaderopen(void)
{
	return seqtfadertate [seqstate];
}

// Разрешение звука самопрослушивания
int seq_monifaderopen(void)
{
	return ! seqtfadertate [seqstate];
}

/* обработка меню - установить задержку пре переходе на передачу и обратно. */
void seq_set_rxtxdelay(
	int_fast32_t rxtxdelay,
	int_fast32_t txrxdelay,
	int_fast32_t pretxdelay,
	int_fast32_t fadertime
	)
{
	const int_fast32_t afaderticks = SEQNTICKS(fadertime);
	const int_fast32_t arxtxticks = SEQNTICKS(rxtxdelay); // задержка пре переходе на передачу
	const int_fast32_t atxrxticks = SEQNTICKS(txrxdelay); // и обратно
	const int_fast32_t apretxticks = SEQNTICKS(pretxdelay); // задержка перед переходом на передачу
	if (arxtxticks != rxtxticks || atxrxticks != txrxticks || apretxticks != pretxticks || afaderticks != faderticks)
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);
		faderticks = afaderticks;
		rxtxticks = arxtxticks;
		txrxticks = atxrxticks;
		pretxticks = apretxticks;

		keyqueueclear();
		uint_fast32_t n = (apretxticks + arxtxticks + afaderticks) + SEQNTICKS(40);
		while (n --)
			keyqueuein(0);
		IRQLSPIN_UNLOCK(& seqlock, oldIrql);
	}
}

static void vox_spool(void * ctx)
{
	(void) ctx;
#if WITHTX && WITHVOX
	vox_probe(board_getvox(), board_getavox());
#endif /* WITHTX && WITHVOX */
}

static void diagprint(void * ctx)
{
	PRINTF(PSTR("t=%s\n"), seqnames [seqstate]);

}
/* инициализация сиквенсора и телеграфного ключа. Выполняется при запрещённых прерываниях. */
void seq_initialize(void)
{
#if WITHDEBUG
	if (0)
	{
		static ticker_t tkdebug;
		ticker_initialize(& tkdebug, 500, diagprint, NULL, "diagprint");
		ticker_add(& tkdebug);
	}
#endif
	{
		static ticker_t seqticker;
		ticker_initialize(& seqticker, SEQNTICKS(SEQ_TICKS_PERIOD), seq_spool_ticks, NULL, "sequencer");
		ticker_add(& seqticker);
	}
#if WITHTX && WITHVOX
	{
		static adcdone_t voxoribet;
		adcdone_initialize(& voxoribet, vox_spool, NULL);
		adcdone_add(& voxoribet);

	}
#endif /* WITHTX && WITHVOX */

	hardware_ptt_port_initialize();		// инициализация входов управления режимом передачи и запрета передачи

	hardware_txpath_initialize();
	//seq_set_txgate(txgfva0, sdtnva0);	// Сделано статической инициализацией
	seq_txpath_set(TXGFV_RX, 0);	// - аппаратное управление выдачей несущей - в состояние приём
	board_sidetone_enable(0); // - остановить выдачу сигнала самоконтроля

	faderticks = SEQNTICKS(WITHMAXFADERDELAY);
	rxtxticks = SEQNTICKS(WITHMAXRXTXDELAY);	// 15 ms задержка пре переходе на передачу
	txrxticks = SEQNTICKS(WITHMAXTXRXDELAY);	// 15 ms задержка пре переходе на приём
	pretxticks = SEQNTICKS(WITHMAXTXRXDELAY);

	keyqueueclear();
	uint_fast32_t n = (pretxticks + rxtxticks) * 2 + faderticks;	// Умножение на 2 просто "от балды", в некоторых состояниях основного цикла задержка больше той, что в скобках.
	while (n --)
		keyqueuein(0);
	
	rgbeepticks = SEQNTICKS(200);	// длительность roger beep
	////exttunereq =
	////usertxreq =
	////usertxstate = 0;

	seqstate = SEQST_INITIALIZE;
}

/* очистка запомненных нажатий до этого момента. Вызывается из user-mode программы */
void seq_purge(void)
{
	IRQL_t oldIrql;
	IRQLSPIN_LOCK(& seqlock, & oldIrql, IRQL_SYSTEM);

	IRQLSPIN_UNLOCK(& seqlock, oldIrql);
}

// запрос из user-mode части программы на переход на передачу для tune.
void seq_txrequest(uint_fast8_t aptt)
{
	//PRINTF("seq_txrequest: tune=%d, aptt=%d\n", (int) tune, (int) aptt);
	ptt = aptt;
}

/* подтверждение от user-mode программы о том, что смена режима приём-передача осуществлена */
void seq_ask_txstate(
	uint_fast8_t tx)	/* 0 - периферия находимся в состоянии приёма, иначе - в состоянии передачи */
{
	usertxstate = tx;
}

// состояние секвенсора (промежуточные состояния для подготовки передачи и переключения реле при передаче)
//uint_fast8_t seq_get_phase(void)
//{
//	return SEQPHASE_INIT;
//}

