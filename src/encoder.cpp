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
#include "clocks.h"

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

enum { HISTLEN = 5 };	// размер окна фильтра скорости
enum { ENCTICKSMAX = 100, FREQ = 1000 };
enum { NORMALIZED_RESOLUTION = 120 };

struct encoder_tag
{
	atomicpos_t position;	// обновляется по прерыванию
	atomicpos_t account;	// обновляется по прерыванию
	uint8_t old_val;
	uint_fast8_t (* getpins)(void);
	uint8_t active4;

	hwtimcount_t tslast;
	unsigned actualresulution;
	int dynamic;

	/* Параметры физической модели маховика */
	int32_t flywheel_vel;	// текущая угловая скорость маховика (со знаком, в усл. ед. * 256)
	int32_t coast_accum;	// дробный накопитель выбега маховика (в ед. * 256)
};

void encoder_initialize(encoder_t * e, uint_fast8_t (* agetpins)(void))
{
	e->old_val = agetpins();
	e->getpins = agetpins;
	e->position = 0;
	e->account = 0;
	e->active4 = 0;

	e->tslast = timestamp_getticks();
	e->actualresulution = 24;
	e->dynamic = 0;
	e->flywheel_vel = 0;
	e->coast_accum = 0;
}

void encoder_clear(encoder_t * e)
{
	e->position = 0;
	e->account = 0;
	e->tslast = timestamp_getticks();
	e->flywheel_vel = 0;
	e->coast_accum = 0;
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
	e->actualresulution = v * 4;	/* используется учетверение шагов */
	e->dynamic = encdynamic;
}

void encoder_set_resolution1(encoder_t * e, unsigned v)
{
	e->actualresulution = v;
	e->dynamic = 0;
}

// возвращает количество инкрементов на оборот
unsigned encoder_get_actualresolution(const encoder_t * e)
{
	return e->actualresulution;
}

static int_fast32_t
encoder_get_delta2(
	encoder_t * const e,
	uint_fast32_t * passed
	)
{
	const int_fast32_t delta0 = std::atomic_exchange(& e->position, 0);
	const int_fast32_t delta1 = std::atomic_exchange(& e->account, 0);

	* passed = slabs32(delta0);	// для расчета скорости
	return delta0 + delta1;
}

/* получение количества шагов, накопленного с момента предыдущего опроса */
int_fast32_t
encoder_get_delta(
	encoder_t * const e
	)
{
	uint_fast32_t passed;
	return encoder_get_delta2(e, & passed);
}

void encoder_pushback(encoder_t * const e, int_fast32_t outsteps)
{
	e->account += outsteps;
}

static int local_iabs(int v)
{
	return v < 0 ? - v : v;
}

// вызывается с ENC_TICKS_PERIOD с запрещенными прерываниями.
// Расчёт средней скорости вращения валкодера (подготовка данных для расчёта вне прерываний).
//static void
//encspeed_spool(void * ctx)
//{
//	encoder_t * const e = (encoder_t *) ctx;
//
//}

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
	q31_t v = 0;
	while (blockSize --)
		v += * pSrc ++;
	* pResult = v;
}

/* получение скорости вращения в оборотах * NORMALIZED_RESOLUTION в секунду */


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
	uint_fast32_t passed;
	int32_t nrotate = encoder_get_delta2(e, & passed);

	if (e->dynamic != 0)
	{
		const hwtimcount_t tnow = timestamp_getticks();
		const hwtimcount_t t0 = e->tslast;
		e->tslast = tnow;

		uint32_t tstep = (uint32_t)((tnow - t0) / (timestamp_getfreq() / FREQ)); // мс с прошлого опроса
		if (tstep == 0)
			tstep = 1;		// защита при очень частом вызове (> 1 кГц)
		else if (tstep > 250)
			tstep = 250;	// защита после паузы

		const int32_t res = (int32_t) encoder_get_actualresolution(e); // 2400
		const int32_t safe_res = (res > 0) ? res : 1;

		// 1. Увеличенная постоянная времени инерции (TAU = 320 мс вместо 150 мс)
		// Сглаживает провалы скорости при перехвате ручки пальцами в пределах оборота
		enum { FLYWHEEL_TAU_MS = 320 };

		if (e->flywheel_vel != 0)
		{
			e->flywheel_vel = (int32_t)(((int64_t) e->flywheel_vel * FLYWHEEL_TAU_MS) / (FLYWHEEL_TAU_MS + tstep));
			// Порог полной остановки: менее 0.05 об/сек
			if (local_iabs(e->flywheel_vel) < (safe_res * 256) / 20)
			{
				e->flywheel_vel = 0;
				e->coast_accum = 0;
			}
		}

		// 2. Передача импульса от руки к маховику
		// Коэффициент (1000 / FLYWHEEL_TAU_MS) сохраняет точную калибровку установившейся скорости
		if (nrotate != 0)
		{
			const int32_t impulse = (nrotate * 256 * 1000) / FLYWHEEL_TAU_MS;

			// При смене направления вращения — мгновенное торможение маховика рукой
			if ((e->flywheel_vel > 0 && impulse < 0) || (e->flywheel_vel < 0 && impulse > 0))
			{
				e->flywheel_vel /= 4;
				e->coast_accum = 0;
			}

			e->flywheel_vel += impulse;

			const int32_t max_vel = safe_res * 8 * 256;
			if (e->flywheel_vel > max_vel) e->flywheel_vel = max_vel;
			if (e->flywheel_vel < -max_vel) e->flywheel_vel = -max_vel;
		}
		else if (e->flywheel_vel != 0)
		{
			// 3. Выбег (coasting) при высоком TAU делаем слабее (15% вместо 25%) и с более высоким порогом (2.2 об/с),
			// чтобы при паузе на перехват пальцев частота не "убегала" слишком далеко сама
			const int32_t coast_threshold = (safe_res * 22 / 10) * 256;
			if (local_iabs(e->flywheel_vel) > coast_threshold)
			{
				e->coast_accum += (int32_t)(((int64_t) e->flywheel_vel * tstep * 150) / 1000);
				const int32_t coast_steps = e->coast_accum / 256;
				if (coast_steps != 0)
				{
					e->coast_accum -= coast_steps * 256;
					nrotate += coast_steps;
				}
			}
		}

		// 4. Расчёт множителя jumpsize (нормируем скорость к оборотам в секунду * 100)
		if (nrotate != 0)
		{
			// rps_x100 = (|flywheel_vel| / 256) * 100 / res
			const uint32_t abs_vel = (uint32_t) local_iabs(e->flywheel_vel);
			const uint32_t rps_x100 = (uint32_t)(((uint64_t) abs_vel * 100U) / ((uint64_t) safe_res * 256U));

			// До 1.0 об/сек (100) — точная настройка 1:1 (при 400 имп/об это 1600 шагов на оборот)
			if (rps_x100 <= 100U)
			{
				* jumpsize = 1;
			}
			else
			{
				// Плавная квадратичная кривая разгона:
				// 1.5 об/с -> x2
				// 2.5 об/с -> x6
				// 4.0 об/с -> x20
				// 6.0 об/с -> x51
				const uint32_t excess = rps_x100 - 100U;
				uint32_t mult = 1U + (excess * excess) / 500U;
				if (mult > 15U)
					mult = 15U;
				* jumpsize = mult;
			}
			return nrotate;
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
//	static ticker_t encticker;
//	static ticker_t encticker_sub;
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
//	ticker_initialize(& encticker, ENC_TICKS_PERIOD, encspeed_spool, & encoder1, "encodermain");	// вызывается с частотой ENCTICKS_FREQUENCY (например, 200 Гц) с запрещенными прерываниями.
//	ticker_add(& encticker);
#endif /* WITHENCODER */
#if WITHENCODER_SUB
//	ticker_initialize(& encticker_sub, ENC_TICKS_PERIOD, encspeed_spool, & encoder_sub, "encodersub");	// вызывается с частотой ENCTICKS_FREQUENCY (например, 200 Гц) с запрещенными прерываниями.
//	ticker_add(& encticker_sub);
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
