/* $Id$ */
//
// Rotary encoders support
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "encoder.h"

#if WITHENCODER
#include "clocks.h"

#include "keyboard.h"	/* функция опроса электронного ключа */
//#include "display.h"	/* test */
#include "formats.h"	// for debug prints

#include <stdint.h>
#include <stdlib.h>
#include <limits.h>
#include <atomic>

#undef WITHKBDENCODER
/* обработчики прерывания от валкодера */

typedef std::atomic<int32_t> atomicpos_t;

#if WITHKBDENCODER
static atomicpos_t position_kbd;	/* накопитель от клавиатуры - знаковое число */
#endif /* WITHKBDENCODER */

#include "arm_math.h"

#define HISTLEN 4	// размер окна фильтра скорости

struct encoder_tag
{
	atomicpos_t position;	// обновляется по прерыванию
	atomicpos_t account;	// обновляется по прерыванию
	uint8_t old_val;
	uint_fast8_t (* getpins)(void);
	uint8_t active4;	// механический валкодер прошёл мёртвую зону (нестабильное положение)
	atomicpos_t outcount;	// обновляется по считыванию суммарного перемещения

	/* перенесено из глобальной области видимости */
	LCLSPINLOCK_t encspeedlock;
	q31_t enchist [HISTLEN];
	uint_fast8_t tichist;	// Должно поместиться число от 0 до TICKSMAX включительно
	uint_fast8_t enchistindex;

	unsigned actualresulution;
	int dynamic;
};

void encoder_initialize(encoder_t * e, uint_fast8_t (* agetpins)(void))
{
	e->old_val = agetpins();
	e->getpins = agetpins;
	e->position = 0;
	e->account = 0;
	e->outcount = 0;
	e->active4 = 0;

	e->tichist = 0;
	e->enchistindex = 0;
	arm_fill_q31(0, e->enchist, HISTLEN);
	IRQLSPINLOCK_INITIALIZE(& e->encspeedlock);
	e->actualresulution = 24;
	e->dynamic = 0;
}

void encoder_clear(encoder_t * e)
{
	IRQL_t oldIrql;

	e->position = 0;
	e->account = 0;
	e->outcount = 0;
	IRQLSPIN_LOCK_YIELD(& e->encspeedlock, & oldIrql, TICKER_IRQL);
	arm_fill_q31(0, e->enchist, HISTLEN);
	e->tichist = 0;
	IRQLSPIN_UNLOCK(& e->encspeedlock, oldIrql);
}

// оптика
// dimensions are:
// old_bits new_bits
// GETENCBIT_A, GETENCBIT_B
static const int8_t graydecoder [4][4] =
{
	{
		+0,		/* 00 -> 00 stopped				*/
		-1,		/* 00 -> 01 rotate left			*/
		+1,		/* 00 -> 10 rotate right		*/
		+0,		/* 00 -> 11 invalid combination */
	},
	{
		+1,		/* 01 -> 00 rotate right		*/
		+0,		/* 01 -> 01 stopped				*/
		+0,		/* 01 -> 10 invalid combination */
		-1,		/* 01 -> 11 rotate left			*/
	},
	{
		-1,		/* 10 -> 00 rotate left			*/
		+0,		/* 10 -> 01 invalid combination */
		+0,		/* 10 -> 10 stopped				*/
		+1,		/* 10 -> 11 rotate right		*/
	},
	{
		+0,		/* 11 -> 00 invalid combination */
		+1,		/* 11 -> 01 rotate right		*/
		-1,		/* 11 -> 10 rotate left			*/
		+0,		/* 11 -> 11 stopped				*/
	},
};

// механика (с "трещёткой" - Detent)
// Вращение влево: 3-2-0-1-3 (3 - стабильное состояние, 0 - dead position)
// Вращение вправо: 3-1-0-2-3 (3 - стабильное состояние, 0 - dead position)
// модификация позиции происходит на последней фазе - перехода к стабильному состоянию.
// dimensions are:
// old_bits new_bits
// GETENCBIT_A, GETENCBIT_B
static const int8_t graydecoder4 [4][4] =
{
	{
		+0,		/* 00 -> 00 stopped				*/
		+0,		/* 00 -> 01 rotate left			*/
		+0,		/* 00 -> 10 rotate right		*/
		+0,		/* 00 -> 11 invalid combination */
	},
	{
		+0,		/* 01 -> 00 rotate right		*/
		+0,		/* 01 -> 01 stopped				*/
		+0,		/* 01 -> 10 invalid combination */
		-1,		/* 01 -> 11 rotate left			*/
	},
	{
		+0,		/* 10 -> 00 rotate left			*/
		+0,		/* 10 -> 01 invalid combination */
		+0,		/* 10 -> 10 stopped				*/
		+1,		/* 10 -> 11 rotate right		*/
	},
	{
		+0,		/* 11 -> 00 invalid combination */
		+0,		/* 11 -> 01 rotate right		*/
		+0,		/* 11 -> 10 rotate left			*/
		+0,		/* 11 -> 11 stopped				*/
	},
};

static const int8_t deadstates4 [4] =
{
		1, 0, 0, 0
};

/* оптика - прерывание по любому перепаду сигнала на входах от валкодера */
void spool_encinterrupts(void * ctx)
{
	encoder_t * const e = (encoder_t *) ctx;
	const uint_fast8_t new_val = e->getpins();	/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */
	const int_fast8_t step = graydecoder [e->old_val] [new_val];
	e->position += step;
	e->old_val = new_val;
}

/* оптика - прерывание по изменению сигнала на входах от валкодера */
void spool_encinterrupts_ccw(void * ctx)
{
	encoder_t * const e = (encoder_t *) ctx;
	const uint_fast8_t new_val = e->getpins();	/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */
	const int_fast8_t step = graydecoder [e->old_val] [new_val];
	e->position -= step;
	e->old_val = new_val;
}

/* механика - прерывание по изменению сигнала на входах от валкодера */
void spool_encinterrupts4_cw(void * ctx)
{
//	const IRQL_t irql = IRQL_GET_RUNNING();
//	PRINTF("irql=0x%02X prio=%u\n", irql, GICI_DECODE_IRQL(irql));
	encoder_t * const e = (encoder_t *) ctx;
	const uint_fast8_t new_val = e->getpins();	/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */
	const int_fast8_t step = graydecoder4 [e->old_val] [new_val];
	const int active = e->active4 || deadstates4 [new_val];
	e->position += step * active;
	e->active4 = active && ! step;	// сброс после использования
	e->old_val = new_val;
}

/* механика - прерывание по изменению сигнала на входах от валкодера */
void spool_encinterrupts4_ccw(void * ctx)
{
//	const IRQL_t irql = IRQL_GET_RUNNING();
//	PRINTF("irql=0x%02X prio=%u\n", irql, GICI_DECODE_IRQL(irql));
	encoder_t * const e = (encoder_t *) ctx;
	const uint_fast8_t new_val = e->getpins();	/* Состояние фазы A - в бите с весом 2, фазы B - в бите с весом 1 */
	const int_fast8_t step = graydecoder4 [e->old_val] [new_val];
	const int active = e->active4 || deadstates4 [new_val];
	e->position -= step * active;
	e->active4 = active && ! step;	// сброс после использования
	e->old_val = new_val;
}

static int safegetposition_kbd(void)
{
#if WITHKBDENCODER
	return std::atomic_exchange(& position_kbd, 0);
#else
	return 0;
#endif
}

/* накопитель прерываний от валкодера - знаковое число */

/* значение используется вне прерываний - модификация без запрета прерываний */


void encoder_set_resolution4(encoder_t * e, unsigned v, uint_fast8_t encdynamic)
{
	e->actualresulution = v * 4 * ENCRESSCALE;	/* используется учетверение шагов */
	e->dynamic = encdynamic;
}

void encoder_set_resolution1(encoder_t * e, unsigned v)
{
	e->actualresulution = v * ENCRESSCALE;	/* используется учетверение шагов */
	e->dynamic = 0;
}

// возвращает количество инкрементов на оборот
unsigned encoder_get_actualresolution(const encoder_t * e)
{
	return e->actualresulution;
}

/* получение количества шагов, накопленного с момента предыдущего опроса */
int_fast32_t
encoder_get_delta(
	encoder_t * const e
	)
{
	const int_fast32_t delta =
		std::atomic_exchange(& e->position, 0) +
		std::atomic_exchange(& e->account, 0) +
		0;

	e->outcount += slabs32(delta);
	return delta;
}

// получить накопленные шаги и сбросить их
static int_fast32_t
encoder_get_outcount(
	encoder_t * const e
	)
{
	return std::atomic_exchange(& e->outcount, 0);
}

void encoder_pushback(encoder_t * const e, int_fast32_t outsteps)
{
	e->account += outsteps;
}

static int local_iabs(int v)
{
	return v < 0 ? - v : v;
}

#define ENCNTICKS(v) ((v + (ENC_TICKS_PERIOD - 1)) / ENC_TICKS_PERIOD)
#define ENCTICKSMAX ENCNTICKS(150)
#define ENCTICKS_FREQUENCY (1000 / ENC_TICKS_PERIOD)

// вызывается с ENC_TICKS_PERIOD с запрещенными прерываниями.
// Расчёт средней скорости вращения валкодера (подготовка данных для расчёта вне прерываний).
static void
encspeed_spool(void * ctx)
{
	encoder_t * const e = (encoder_t *) ctx;
	const int_fast32_t absdelta = encoder_get_outcount(e);	// получить накопленные шаги и сбросить их

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& e->encspeedlock, & oldIrql, TICKER_IRQL);

	/* запоминание данных для расчёта скорости вращения валкодера */
	/* при расчёте скорости игнорируется направление вращения - улучшается обработка синтуйии, когда при уже
	   включившемся ускорении пользователь меняет направление - движется назад к пропущенной частоте. при этом для
	   предсказуемости перестройки ускорение не должно изменяться.
	*/
	e->enchist [e->enchistindex] += absdelta;
	if (++ e->tichist >= ENCTICKSMAX)	// уменьшение предела - уменьшает "постояную времени" измерителя скорости валкодера
	{	
		e->tichist = 0;
		e->enchistindex = (e->enchistindex + 1) % HISTLEN;
		e->enchist [e->enchistindex] = 0;		// Очередная ячейка накопления шагов очищается перед использованием.
	}

	IRQLSPIN_UNLOCK(& e->encspeedlock, oldIrql);
}

/* Обработка данных от валколдера */

void encoders_clear(void)
{
	encoder_clear(& encoder1);
#if WITHENCODER_SUB
	encoder_clear(& encoder_sub);
#endif /* WITHENCODER_SUB */
#if WITHENCODER2
	encoder_clear(& encoder2);
#endif /* WITHENCODER2 */
	encoder_clear(& encoder_ENC1F);
	encoder_clear(& encoder_ENC2F);
	encoder_clear(& encoder_ENC3F);
	encoder_clear(& encoder_ENC4F);
}

// в cmsis dsp нет функции arm_accumulate_q31, пока делаем свою.
static void accumulate_q31(const q31_t * pSrc, uint32_t blockSize, q31_t * pResult)
{
	int32_t v = 0;
	while (blockSize --)
		v += * pSrc ++;
	* pResult = v;
}

/* получение количества шагов и скорости вращения. */
static int32_t
encoder_get_snapshotproportional(
	encoder_t * e,
	unsigned * speed
	)
{
	const int32_t hrotate = encoder_get_delta(e);
	
	q31_t s;				// количество шагов за время измерения
	unsigned tdelta;	// Время измерения

	IRQL_t oldIrql;
	IRQLSPIN_LOCK_YIELD(& e->encspeedlock, & oldIrql, TICKER_IRQL);

	// параметры изменерения скорости не модифицируем
	// 1. количество шагов за время измерения
	accumulate_q31(e->enchist, HISTLEN, & s);	// количество шагов валкодера за время наблюдений
	// 2. Время измерения
	tdelta = e->tichist + ENCTICKSMAX * HISTLEN; // во всех остальных слотах, кроме текущего, количество тиков максимальное.
	IRQLSPIN_UNLOCK(& e->encspeedlock, oldIrql);



	// Расчёт скорости. Результат - (1 / ENCODER_NORMALIZED_RESOLUTION) долей оборота за секунду
	// Если результат ENCODER_NORMALIZED_RESOLUTION это обозначает один оборот в секунду
	// ((s * ENCTICKS_FREQUENCY) / t) - результат в размерности "импульсов в секунду".
	* speed = (s * (uint_fast32_t) ENCTICKS_FREQUENCY * ENCODER_NORMALIZED_RESOLUTION) /
			(tdelta * (uint_fast32_t) encoder_get_actualresolution(e));

	return hrotate;
}


encoder_t encoder1;	// Main RX tuning knob
#if WITHENCODER2
encoder_t encoder2;	// FN knob or Sub RX tuning knob
#endif /* WITHENCODER2 */
#if WITHENCODER_SUB
encoder_t encoder_sub;	// Sub RX tuning knob
#endif /* WITHENCODER_SUB */
encoder_t encoder_ENC1F;
encoder_t encoder_ENC2F;
encoder_t encoder_ENC3F;
encoder_t encoder_ENC4F;
encoder_t encoder_kbd;

// вызывается из обработчика таймерного прерывания - клавиатура.
void encoder_kbdctl(
	uint_fast16_t code, 		// код клавиши
	uint_fast8_t accel		// 0 - одиночное нажатие на клавишу, иначе автоповтор
	)
{
#if WITHKBDENCODER
	int_fast8_t d = code == ENC_CODE_STEP_UP ? 1 : -1;
	int v = d * (accel ? 5 : 1);
	position_kbd += v;
	//encoder_pushback(& encoder_kbd, v);
#endif
}
/* получение накопленного значения прерываний от валкодера.
		накопитель сбрасывается */
int_fast32_t
encoder_getrotatehires(
	encoder_t * const e,
	unsigned * jumpsize	/* jumpsize - во сколько раз увеличивается скорость перестройки */
	)
{
	typedef struct accel_tag
	{
		unsigned speed;
		unsigned muliplier;
	} accel;

	static const accel velotable [] =
	{
		{	ENCODER_NORMALIZED_RESOLUTION * 45U / 10U,	200U },	// 4.5 оборота в секунду
		{	ENCODER_NORMALIZED_RESOLUTION * 30U / 10U,	100U },	// 3 оборота в секунду
		{	ENCODER_NORMALIZED_RESOLUTION * 20U / 10U,	20U },	// 2 оборота в секунду
		{	ENCODER_NORMALIZED_RESOLUTION * 10U / 10U,	10U },	// 1.6 оборота в секунду
		{	ENCODER_NORMALIZED_RESOLUTION * 8U / 10U, 5U },	// 0.8 оборота в секунду
		{	ENCODER_NORMALIZED_RESOLUTION * 5U / 10U, 2U },	// 0.5 оборота в секунду - удвоение шага
	};


	unsigned speed;
	const int32_t nrotate = encoder_get_snapshotproportional(e, & speed);

	if (e->dynamic != 0)
	{
		uint_fast8_t i;

		for (i = 0; i < (sizeof velotable / sizeof velotable [0]); ++ i)
		{
			const unsigned vtspeed = velotable [i].speed;
			//if (vtspeed == 0)
			//	break;			/* случай не до конца заполненной таблицы */
			if (speed >= vtspeed)
			{
				* jumpsize = velotable [i].muliplier;
				if (nrotate)
				{
					//PRINTF("[%d] n=%d s=%d\n", i, (int) nrotate, (int) speed);
				}
				return nrotate;
			}
		}
	}

	* jumpsize = 1;
	return nrotate;
}

#if WITHENCODER2
static void spool_encinterrupt2_local(void * ctx)
{
	spool_encinterrupts(& encoder2);
}
#endif /* WITHENCODER2 */

static uint_fast8_t hardware_get_encoderummy_bits(void)
{
	return 0;
}

/* вызывается при запрещённых прерываниях */
void encoders_initialize(void)
{
	static ticker_t encticker;
	static ticker_t encticker_sub;
	static ticker_t encticker2;

	//rotate = backup_rotate = 0;
	//enchistindex = 0;
	//tichist [enchistindex] = 0;
	//enchist [enchistindex] = 0;
	encoder_initialize(& encoder1, hardware_get_encoder_bits);
#if WITHENCODER_SUB
	encoder_initialize(& encoder_sub, hardware_get_encoder_sub_bits);
#endif /* WITHENCODER_SUB */
#if WITHENCODER2
	encoder_initialize(& encoder2, hardware_get_encoder2_bits);
#endif /* WITHENCODER2 */
	encoder_initialize(& encoder_ENC1F, hardware_get_encoder3_bits);
	encoder_initialize(& encoder_ENC2F, hardware_get_encoder4_bits);
	encoder_initialize(& encoder_ENC3F, hardware_get_encoder5_bits);
	encoder_initialize(& encoder_ENC4F, hardware_get_encoder6_bits);
	encoder_initialize(& encoder_kbd, hardware_get_encoderummy_bits);

#if WITHENCODER
	ticker_initialize(& encticker, ENC_TICKS_PERIOD, encspeed_spool, & encoder1, "encodermain");	// вызывается с частотой ENCTICKS_FREQUENCY (например, 200 Гц) с запрещенными прерываниями.
	ticker_add(& encticker);
#endif /* WITHENCODER */
#if WITHENCODER_SUB
	ticker_initialize(& encticker_sub, ENC_TICKS_PERIOD, encspeed_spool, & encoder_sub, "encodersub");	// вызывается с частотой ENCTICKS_FREQUENCY (например, 200 Гц) с запрещенными прерываниями.
	ticker_add(& encticker_sub);
#endif /* WITHENCODER */
#if WITHENCODER2 && ! ENCODER2_NOSPOOL
	// второй енкодер всегда по опросу (если это не назначено при инициализации)
	ticker_initialize(& encticker2, ENC_TICKS_PERIOD, spool_encinterrupt2_local, NULL, "enc2");	// вызывается с частотой ENCTICKS_FREQUENCY (например, 200 Гц) с запрещенными прерываниями.
	ticker_add(& encticker2);
#endif /* WITHENCODER2 && ! ENCODER2_NOSPOOL */
}

#if 0 //WITHLVGL && WITHLVGL

#include "lv_drivers/indev/evdev.h"

void indev_enc2_spool(void)
{
	encspeed_spool(& encoder2);
}


/* получение количества шагов и скорости вращения. */
static int_fast32_t
encoder_get_snapshot(
	encoder_t * const e,
	unsigned derate
	)
{
	int_fast32_t delta = encoder_get_delta(e);
	div_t d = div(delta, derate);
	encoder_pushback(e, d.rem);
	return d.quot;
}

void encoder_indev_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data)
{
	static uint32_t last_key = 0;
	static lv_indev_state_t encoder_state;
	static int32_t encoder_diff;

	int r2 = encoder_get_snapshot(& encoder2, BOARD_ENCODER2_DIVIDE);
	uint32_t act_key = r2 > 0 ? 3 : r2 < 0 ? 2 : TARGET_ENC2BTN_GET ? 1 : 0;

	if(act_key != 0) {
		switch(act_key) {
			case 1:
			act_key = LV_KEY_ENTER;
			encoder_state = LV_INDEV_STATE_PR;
			break;
		case 2:
			act_key = LV_KEY_LEFT;
			encoder_diff = -1;
			encoder_state = LV_INDEV_STATE_REL;
			break;
		case 3:
			act_key = LV_KEY_RIGHT;
			encoder_state = LV_INDEV_STATE_REL;
			encoder_diff = 1;
			break;
		}
		last_key = act_key;
	}
	else {
		encoder_diff = 0;
		encoder_state = LV_INDEV_STATE_REL;
	}
	data->key = last_key;
	data->enc_diff = encoder_diff;
	data->state = encoder_state;
}

#endif /* WITHLVGL */

#else /* WITHENCODER */
/* STUB */
/* вызывается при запрещённых прерываниях */
void encoders_initialize(void)
{

}
/* накопитель сбрасывается */
void encoders_clear(void)
{
}

void encoder_pushback(encoder_t * const e, int32_t outsteps)
{
}


// вызывается из обработчика таймерного прерывания - клавиатура.
void encoder_kbdctl(
	uint_fast16_t code, 		// код клавиши
	uint_fast8_t accel		// 0 - одиночное нажатие на клавишу, иначе автоповтор
	)
{
}

#endif /* WITHENCODER */
