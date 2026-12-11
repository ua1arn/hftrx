#include "hardware.h"
#include "formats.h"
#include "display2.h"
#include "audio.h"
#include "radio.h"
#include "analog_meter.h"
#include "gx_gradient.h"
#include "fontsys.h"

/* Dial geometry for 240 x 100 px window */
#define METER_W             240u
#define METER_H             100u
#define METER_PIVOT_CX      120.0f
#define METER_PIVOT_CY      236.0f

/* S-meter & PO angular sweep (-26.5 .. +26.5 deg) */
#define MAIN_ANGLE_START    (-26.50f)
#define MAIN_ANGLE_S9       (  3.50f)
#define MAIN_ANGLE_END      ( 26.50f)

/* SWR angular sweep (1.5x narrower than main scales: -17.67 .. +17.67 deg) */
#define SWR_ANGLE_START     (-17.67f)
#define SWR_ANGLE_END       ( 17.67f)
#define SWR_ANGLE_SPAN      (SWR_ANGLE_END - SWR_ANGLE_START)

/* Convert input signal in dBm (-121 .. -13 dBm) to needle angle in degrees */
float smeter_dbm_to_angle(float dbm)
{
	if (dbm <= -121.0f)
		return MAIN_ANGLE_START;
	if (dbm >= -13.0f)
		return MAIN_ANGLE_END;

	if (dbm <= -73.0f)
	{
		/* Linear S1 (-121 dBm) to S9 (-73 dBm): 30.0 deg over 48 dB */
		return MAIN_ANGLE_START + (dbm - (-121.0f)) * ((MAIN_ANGLE_S9 - MAIN_ANGLE_START) / 48.0f);
	}
	else
	{
		/* Linear S9 (-73 dBm) to S9+60dB (-13 dBm): 23.0 deg over 60 dB */
		return MAIN_ANGLE_S9 + (dbm - (-73.0f)) * ((MAIN_ANGLE_END - MAIN_ANGLE_S9) / 60.0f);
	}
}

/* Convert RF output power in Watts (0 .. 100 W) to needle/sector angle in degrees */
float po_watts_to_angle(float watts)
{
	float t;

	if (watts <= 0.0f)
		return MAIN_ANGLE_START;
	if (watts >= 100.0f)
		return MAIN_ANGLE_END;

	/* Compressed power detector curve matching FT-857D scale */
	if (watts <= 10.0f)
		t = (watts / 10.0f) * 0.22f;
	else if (watts <= 33.0f)
		t = 0.22f + ((watts - 10.0f) / 23.0f) * 0.26f;
	else if (watts <= 50.0f)
		t = 0.48f + ((watts - 33.0f) / 17.0f) * 0.18f;
	else
		t = 0.66f + ((watts - 50.0f) / 50.0f) * 0.34f;

	return MAIN_ANGLE_START + t * (MAIN_ANGLE_END - MAIN_ANGLE_START);
}

/* Convert VSWR (1.0 .. 4.0) to sector angle in degrees */
float swr_to_angle(float swr)
{
	float t;

	if (swr <= 1.0f)
		return SWR_ANGLE_START;
	if (swr >= 4.0f)
		return SWR_ANGLE_END;

	if (swr <= 1.5f)
		t = (swr - 1.0f) * (0.28f / 0.5f);
	else if (swr <= 2.0f)
		t = 0.28f + (swr - 1.5f) * (0.22f / 0.5f);
	else if (swr <= 3.0f)
		t = 0.50f + (swr - 2.0f) * (0.30f / 1.0f);
	else
		t = 0.80f + (swr - 3.0f) * (0.20f / 1.0f);

	return SWR_ANGLE_START + t * SWR_ANGLE_SPAN;
}

/* Render static dial background (backlight gradient + 3 scales + empty sector tracks) */
void ft857_meter_init_background(const gxdrawb_t * bg_db)
{
	if (bg_db == NULL || bg_db->buffer == NULL)
		return;

	static const gx_gradient_stop_t bg_stops[3] = {
		{ 0.00f, TFTRGB(255, 224, 150) },
		{ 0.65f, TFTRGB(235, 182,  92) },
		{ 1.00f, TFTRGB(165, 112,  42) }
	};

	static const analog_dial_t dial = {
		METER_PIVOT_CX,
		METER_PIVOT_CY
	};

	/* 1. Warm amber radial backlight with 8 px rounded corners */
	colpip_fill_radial_gradient(
		bg_db,
		0, 0, METER_W, METER_H,
		8.0f, 255u, 0.0, COLORPIP_RED, GX_BORDER_NONE,
		120.0f, 78.0f,
		145.0f, 85.0f,
		bg_stops, 3u,
		GX_GRADIENT_PAD
	);

	/* 2. Top scale: Linear S-meter (S1..S9 +20..+60 dB) */
	static const scale_sector_t smeter_sectors[2] = {
		{ 210.0f, 215.0f, MAIN_ANGLE_START, MAIN_ANGLE_S9,  0.5f, TFTRGB( 40, 165,  60), TFTRGB( 20,  90,  30) },
		{ 210.0f, 215.0f, MAIN_ANGLE_S9,    MAIN_ANGLE_END, 0.5f, TFTRGB(215,  45,  35), TFTRGB(120,  20,  15) }
	};

	static const scale_mark_t smeter_marks[] = {
		{ -26.50f, 4.5f, 1.3f,  9.5f, "S1"  },
		{ -22.75f, 2.8f, 0.9f,  0.0f, NULL  },
		{ -19.00f, 4.5f, 1.3f,  9.5f, "3"   },
		{ -15.25f, 2.8f, 0.9f,  0.0f, NULL  },
		{ -11.50f, 4.5f, 1.3f,  9.5f, "5"   },
		{  -7.75f, 2.8f, 0.9f,  0.0f, NULL  },
		{  -4.00f, 4.5f, 1.3f,  9.5f, "7"   },
		{  -0.25f, 2.8f, 0.9f,  0.0f, NULL  },
		{   3.50f, 4.5f, 1.3f,  9.5f, "9"   },
		{   7.33f, 2.8f, 0.9f,  0.0f, NULL  },
		{  11.17f, 4.5f, 1.3f,  9.5f, "+20" },
		{  15.00f, 2.8f, 0.9f,  0.0f, NULL  },
		{  18.83f, 4.5f, 1.3f,  9.5f, "+40" },
		{  22.67f, 2.8f, 0.9f,  0.0f, NULL  },
		{  26.50f, 4.5f, 1.3f,  9.5f, "+60" }
	};

	static const scale_custom_t smeter_scale = {
		215.0f, 1.2f,
		MAIN_ANGLE_START, MAIN_ANGLE_END,
		SCALE_TICK_OUTWARD,
		TFTRGB(35, 25, 15),
		TFTRGB(35, 25, 15),
		TFTRGB(25, 20, 12),
		&unifont_gothic_12x16p,//&unifont_msgothic_10x13_prop,
		smeter_marks, (uint_fast16_t)(sizeof(smeter_marks) / sizeof(smeter_marks[0])),
		smeter_sectors, (uint_fast16_t)(sizeof(smeter_sectors) / sizeof(smeter_sectors[0]))
	};

	analog_scale_draw_custom(bg_db, &dial, &smeter_scale);

	/* 3. Middle scale: PO (5..100 W) + empty 4 px Peak Hold track */
	static const scale_sector_t po_track_bg[1] = {
		{ 183.5f, 187.5f, MAIN_ANGLE_START, MAIN_ANGLE_END, 0.7f, TFTRGB(210, 165, 85), TFTRGB(95, 70, 35) }
	};

	static const scale_mark_t po_marks[] = {
		{ -26.50f, 4.0f, 1.2f,  8.5f, "PO"  },
		{ -20.67f, 3.8f, 1.1f,  8.5f, "5"   },
		{ -14.84f, 4.0f, 1.2f,  8.5f, "10"  },
		{  -7.95f, 3.8f, 1.1f,  8.5f, "20"  },
		{  -1.06f, 4.0f, 1.2f,  8.5f, "33"  },
		{   8.48f, 4.0f, 1.2f,  8.5f, "50"  },
		{  17.49f, 3.8f, 1.1f,  8.5f, "75"  },
		{  26.50f, 4.0f, 1.2f,  8.5f, "100" }
	};

	static const scale_custom_t po_scale = {
		192.0f, 1.1f,
		MAIN_ANGLE_START, MAIN_ANGLE_END,
		SCALE_TICK_INWARD,
		TFTRGB(35, 25, 15),
		TFTRGB(35, 25, 15),
		TFTRGB(25, 20, 12),
		&unifont_gothic_12x16p,//&unifont_gothic_11x13,
		po_marks, (uint_fast16_t)(sizeof(po_marks) / sizeof(po_marks[0])),
		po_track_bg, (uint_fast16_t)(sizeof(po_track_bg) / sizeof(po_track_bg[0]))
	};

	analog_scale_draw_custom(bg_db, &dial, &po_scale);

	/* 4. Bottom scale: Narrow SWR (1..4) with 4 px sector track */
	static const scale_sector_t swr_track_bg[1] = {
		{ 169.5f, 173.5f, SWR_ANGLE_START, SWR_ANGLE_END, 0.7f, TFTRGB(210, 165, 85), TFTRGB(95, 70, 35) }
	};

	static const scale_mark_t swr_marks[] = {
		{ -22.50f, 0.0f, 0.0f, -6.5f, "SWR" },
		{ -17.67f, 3.5f, 1.1f, -6.5f, "1"   },
		{  -7.78f, 3.5f, 1.0f, -6.5f, "1.5" },
		{   0.00f, 3.5f, 1.1f, -6.5f, "2"   },
		{  10.60f, 3.5f, 1.0f, -6.5f, "3"   },
		{  17.67f, 3.5f, 1.1f, -6.5f, "4"   }
	};

	static const scale_custom_t swr_scale = {
		166.5f, 0.0f,
		SWR_ANGLE_START, SWR_ANGLE_END,
		SCALE_TICK_INWARD,
		TFTRGB(35, 25, 15),
		TFTRGB(35, 25, 15),
		TFTRGB(25, 20, 12),
		&unifont_gothic_12x16p,//&unifont_small,
		swr_marks, (uint_fast16_t)(sizeof(swr_marks) / sizeof(swr_marks[0])),
		swr_track_bg, (uint_fast16_t)(sizeof(swr_track_bg) / sizeof(swr_track_bg[0]))
	};

	analog_scale_draw_custom(bg_db, &dial, &swr_scale);
}

/* Render frame: copy entire background to target buffer at (dst_x, dst_y) and draw needles/sectors on top */
void ft857_meter_render_frame(
	const gxdrawb_t * screen_db,
	uint_fast16_t dst_x,
	uint_fast16_t dst_y,
	const gxdrawb_t * bg_db,
	float main_signal_deg,
	float main_signal_peak_deg,
	float po_peak_deg,
	float swr_val
	)
{
	if (screen_db == NULL || bg_db == NULL)
		return;

	/* 1. Copy pre-rendered background into target buffer */
	colpip_bitblt(
		screen_db->cachebase, screen_db->cachesize,
		screen_db, dst_x, dst_y,
		bg_db->cachebase, bg_db->cachesize,
		bg_db, 0, 0,
		bg_db->dx, bg_db->dy,
		BITBLT_FLAG_NONE, 0
	);

	/* Pivot shifted to widget position on target screen */
	const analog_dial_t dial = {
		(float)dst_x + METER_PIVOT_CX,
		(float)dst_y + METER_PIVOT_CY
	};

	/* 2. Draw PO Peak Hold sector (4 px wide: R = 183.5 .. 187.5) */
	if (po_peak_deg > MAIN_ANGLE_START + 0.3f)
	{
		const scale_sector_t po_fill = {
			183.5f, 187.5f,
			MAIN_ANGLE_START, po_peak_deg,
			0.0f,
			TFTRGB(235, 105, 20),
			0
		};
		analog_scale_draw_sector(screen_db, &dial, &po_fill);
	}

	/* 3. Draw SWR sector (4 px wide: R = 169.5 .. 173.5, green <= 2.0, red > 2.0) */
	const float swr_deg = swr_to_angle(swr_val);
	if (swr_deg > SWR_ANGLE_START + 0.3f)
	{
		const float r_inner = 168.5f;          /* Inner radius of sector band in pixels */
		const float r_outer = 178.5f;          /* Outer radius of sector band in pixels */
		const float green_end = (swr_deg < 0.0f) ? swr_deg : 0.0f;
		if (green_end > SWR_ANGLE_START + 0.2f)
		{
			const scale_sector_t swr_green = {
				r_inner, r_outer,
				SWR_ANGLE_START, green_end,
				0.0f,
				TFTRGB(35, 175, 65),
				0
			};
			analog_scale_draw_sector(screen_db, &dial, &swr_green);
		}
		if (swr_deg > 0.0f)
		{
			const scale_sector_t swr_red = {
				r_inner, r_outer,
				0.0f, swr_deg,
				0.0f,
				TFTRGB(220, 40, 35),
				0
			};
			analog_scale_draw_sector(screen_db, &dial, &swr_red);
		}
	}

	/* 4. Draw S-meter Peak Hold diamond marker (pass NULL for dirty rect) */
	const analog_diamond_cfg_t smeter_diamond = {
		dial.cx,
		dial.cy,
		210.5f,
		221.0f,
		3.2f,
		0.8f,
		TFTRGB(230, 50, 30),
		TFTRGB(30, 15, 10)
	};
	analog_needle_draw_diamond(screen_db, &smeter_diamond, main_signal_peak_deg, NULL);

	/* 5. Draw primary linear needle (pass NULL for dirty rect) */
	const analog_needle_cfg_t main_needle = {
		dial.cx,
		dial.cy,
		180.0f,
		220.5f,
		4.5f,
		TFTRGB(25, 20, 15)
	};
	analog_needle_draw_line(screen_db, &main_needle, main_signal_deg, NULL);
}


static PACKEDCOLORPIP_T smbg_fb [GXSIZE(GRID2X(SM_BG_W_CELLS), GRID2Y(SM_BG_H_CELLS))];
static gxdrawb_t smbg;
static needle_dirty_rect_t d1, d2;

// ширина занимаемого места - 15 ячеек (240/16 = 15)
void
display2_sm_ft857_init(
	const gxdrawb_t * db,
	uint_fast8_t xgrid,
	uint_fast8_t ygrid,
	uint_fast8_t xspan,
	uint_fast8_t yspan,
	dctx_t * pctx
	)
{
	const uint_fast16_t x0pix = GRID2X(xgrid);
	const uint_fast16_t y0pix = GRID2Y(ygrid);
	const uint_fast16_t xspanpix = GRID2X(xspan);
	const uint_fast16_t yspanpix = GRID2Y(yspan);

	gxdrawb_initialize(& smbg, smbg_fb, xspanpix, yspanpix);
	ft857_meter_init_background(& smbg);
	dcache_clean(smbg.cachebase, smbg.cachesize);
}

void
display2_sm_ft857_draw(
	const gxdrawb_t * db,
	uint_fast8_t xgrid,
	uint_fast8_t ygrid,
	uint_fast8_t xspan,
	uint_fast8_t yspan,
	dctx_t * pctx
	)
{
	const uint_fast8_t pathi = 0;
	const uint_fast16_t x0pix = GRID2X(xgrid);
	const uint_fast16_t y0pix = GRID2Y(ygrid);
	const uint_fast16_t xspanpix = GRID2X(xspan);
	const uint_fast16_t yspanpix = GRID2Y(yspan);
	int_fast16_t tracemaxi10;
	const int_fast16_t rssi10 = dsp_rssi10(& tracemaxi10, pathi);	/* получить значение уровня сигнала для s-метра в 0.1 дБмВт */
	const int_fast16_t agcfence10 = dsp_agcfence10();	// may be INT16_MAX
	adcvalholder_t powerTraceV;
	const adcvalholder_t powerV = board_getadc_filtered_truevalue2(PWRMRRIX, & powerTraceV);	// без возможных тормозов на SPI при чтении
	int_fast32_t gp = normalize(powerV, 0, maxpwrcali * 16, 100);
	int_fast32_t gptrace = normalize(powerTraceV, 0, maxpwrcali * 16, 100);
	const uint_fast16_t swr_fullscale = (SWRMIN * 40 / 10) - SWRMIN;	// количество рисок в шкале ииндикатора
	const int_fast32_t swrV = get_swr(swr_fullscale);
	const int tx = hamradio_get_tx();
	float signal_angle = smeter_dbm_to_angle(rssi10 / 10.0f);
	float power_angle = po_watts_to_angle(gp);
	ASSERT(xspanpix == smbg.dx);
	ASSERT(yspanpix == smbg.dy);
	ft857_meter_render_frame(
			db,
			x0pix, y0pix,	// получатель - позиция
			& smbg,
			tx ? power_angle : signal_angle, smeter_dbm_to_angle(agcfence10 / 10.0f),
			power_angle, (swrV + 10) / 10.f);
}

#include "gx_gradient.h"

void draw_analog_meter(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t size,
	float value_norm /* Текущее значение от 0.0f до 1.0f */
	)
{
	if (value_norm < 0) value_norm = 0;
	if (value_norm > 1) value_norm = 1;

	const float cx = x + size * 0.5f;
	const float cy = y + size * 0.5f;
	const float r_base = size * 0.5f;

	/* 1. Корпус прибора (темный скругленный квадрат с металлической фаской) */
	colpip_fill_solid_roundrect(
		db, x, y, size, size,
		size * 0.14f,               /* скругление углов */
		255,
		3.0f,                       /* толщина внешней рамки */
		TFTRGB(130, 140, 150),
		GX_BORDER_ALL,
		TFTRGB(22, 26, 30)
		);

	/* 2. Внутренний циферблат (радиальный градиент для эффекта глубины и подсветки) */
	static const gx_gradient_stop_t dial_bg_stops[] = {
		{ 0.0f, TFTRGB(42, 48, 56) },
		{ 0.8f, TFTRGB(24, 28, 33) },
		{ 1.0f, TFTRGB(14, 16, 20) }
	};
	const float dial_r = r_base * 0.88f;
	colpip_fill_radial_gradient(
		db,
		x + (size - dial_r * 2) * 0.5f,
		y + (size - dial_r * 2) * 0.5f,
		dial_r * 2, dial_r * 2,
		dial_r,                     /* radius == half_w превращает прямоугольник в круг */
		255,
		1.5f, TFTRGB(65, 72, 80), GX_BORDER_ALL,
		cx, cy - r_base * 0.1f,     /* легкое смещение блика вверх */
		dial_r, dial_r,
		dial_bg_stops, 3, GX_GRADIENT_PAD
		);

	/* 3. Цветная дуга зон шкалы (зеленая -> желтая -> красная зона перегрузки) */
	static const gx_gradient_stop_t scale_zone_stops[] = {
		{ 0.00f, TFTRGB(30, 190, 95)  },
		{ 0.65f, TFTRGB(235, 190, 20) },
		{ 0.82f, TFTRGB(235, 55, 55)  },
		{ 1.00f, TFTRGB(235, 55, 55)  }
	};
	colpip_fill_arc_gradient(
		db, cx, cy,
		r_base * 0.78f,             /* внешний радиус дуги */
		r_base * 0.72f,             /* внутренний радиус дуги */
		-135.0f, 270.0f,            /* от -135° до +135° */
		1,                          /* скругленные торцы */
		180,                        /* полупрозрачность, чтобы не перебивать деления */
		0, 0,
		scale_zone_stops, 4, GX_GRADIENT_PAD
		);

	/* 4. Радиальные деления шкалы (21 штрих, каждый 5-й — крупный) */
	colpip_draw_radial_ticks(
		db, cx, cy,
		r_base * 0.68f,             /* внешний радиус рисок */
		r_base * 0.59f,             /* внутренний радиус мелких рисок */
		-135.0f, 270.0f,
		21,                         /* всего 21 деление (20 интервалов по 5%) */
		1.4f,                       /* толщина мелких штрихов */
		TFTRGB(180, 190, 200),
		1,                          /* скругленные концы штрихов */
		255,
		5,                          /* каждый 5-й штрих выделяем */
		r_base * 0.06f,             /* удлиняем крупные штрихи к центру */
		1.2f,                       /* утолщаем крупные штрихи */
		TFTRGB(255, 255, 255)       /* ярко-белый цвет основных делений */
		);

	/* 5. Стрелка прибора (динамическая часть) */
	const float needle_angle = -135.0f + value_norm * 270.0f;
	colpip_draw_gauge_needle(
		db, cx, cy,
		needle_angle,
		r_base * 0.74f,             /* длина рабочей части стрелки */
		r_base * 0.18f,             /* длина противовеса */
		r_base * 0.045f,            /* ширина у оси */
		1.5f,                       /* ширина на кончике */
		r_base * 0.09f,             /* радиус центральной оси (ступицы) */
		255,
		1.0f, TFTRGB(40, 10, 10),   /* темная окантовка для контраста */
		TFTRGB(245, 65, 50)         /* ярко-оранжево-красная стрелка */
		);

	/* 6. Декоративный колпачок поверх оси стрелки */
	const float cap_r = r_base * 0.05f;
	colpip_fill_solid_roundrect(
		db,
		cx - cap_r, cy - cap_r,
		cap_r * 2, cap_r * 2,
		cap_r,
		255,
		1.0f, TFTRGB(90, 100, 110), GX_BORDER_ALL,
		TFTRGB(35, 40, 45)
		);
}

#include "gx_gradient.h"

void draw_mechanical_clock(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t size,
	uint8_t hours,      /* 0..23 */
	uint8_t minutes,    /* 0..59 */
	uint8_t seconds,    /* 0..59 */
	uint16_t millis     /* 0..999 (для плавного хода секундной стрелки) */
	)
{
	const float cx = x + size * 0.5f;
	const float cy = y + size * 0.5f;
	const float r_outer = size * 0.5f;

	/* 1. Внешний стальной корпус (безель) с коническим металлическим бликом */
	static const gx_gradient_stop_t bezel_stops[] = {
		{ 0.00f, TFTRGB(190, 198, 208) },
		{ 0.25f, TFTRGB(95,  105, 118) },
		{ 0.50f, TFTRGB(210, 218, 228) },
		{ 0.75f, TFTRGB(85,  95,  108) },
		{ 1.00f, TFTRGB(190, 198, 208) }
	};
	colpip_fill_conic_gradient(
		db, x, y, size, size,
		r_outer,
		255,
		2.0f, TFTRGB(50, 56, 64), GX_BORDER_ALL,
		cx, cy, 35.0f,
		bezel_stops, 5, GX_GRADIENT_PAD
		);

	/* 2. Внутренний рант (ступенька между безелем и стеклом) */
	const float r_inner_bezel = r_outer * 0.91f;
	colpip_fill_solid_roundrect(
		db,
		cx - r_inner_bezel, cy - r_inner_bezel,
		r_inner_bezel * 2, r_inner_bezel * 2,
		r_inner_bezel,
		255,
		2.5f, TFTRGB(30, 34, 40), GX_BORDER_ALL,
		TFTRGB(18, 22, 28)
		);

	/* 3. Циферблат с радиальным градиентом (эффект глубокого эмалевого покрытия) */
	static const gx_gradient_stop_t dial_stops[] = {
		{ 0.00f, TFTRGB(36, 44, 58) },
		{ 0.75f, TFTRGB(20, 25, 34) },
		{ 1.00f, TFTRGB(10, 13, 18) }
	};
	const float r_dial = r_outer * 0.87f;
	colpip_fill_radial_gradient(
		db,
		cx - r_dial, cy - r_dial,
		r_dial * 2, r_dial * 2,
		r_dial,
		255,
		1.0f, TFTRGB(70, 80, 95), GX_BORDER_ALL,
		cx, cy - r_dial * 0.15f,
		r_dial, r_dial,
		dial_stops, 3, GX_GRADIENT_PAD
		);

	/* 4. Декоративное гильоше-кольцо внутри шкалы */
	colpip_fill_arc_gradient(
		db, cx, cy,
		r_dial * 0.72f, r_dial * 0.71f,
		0.0f, 360.0f,
		0, 90,
		0, 0,
		bezel_stops, 5, GX_GRADIENT_PAD
		);

	/* 5. Минутные и часовые деления (60 штрихов, каждый 5-й — крупный часовой маркер) */
	colpip_draw_radial_ticks(
		db, cx, cy,
		r_dial * 0.94f,             /* внешний край рисок */
		r_dial * 0.86f,             /* внутренний край минутных рисок */
		0.0f, 354.0f,               /* 60 делений с шагом 6° (0° .. 354°) */
		60,
		1.2f,                       /* толщина минутных рисок */
		TFTRGB(160, 170, 185),
		0,                          /* прямые концы */
		255,
		5,                          /* каждый 5-й штрих — часовой */
		r_dial * 0.09f,             /* удлиняем часовые маркеры к центру */
		2.2f,                       /* делаем часовые маркеры шире */
		TFTRGB(245, 248, 255)       /* ярко-белый цвет часовых меток */
		);
	/* 5.1. Арабские цифры 1..12 шрифтом unifont_gothic_12x16p */
	{
		static const char * const hour_labels[12] = {
			"12", "1", "2", "3", "4", "5",
			"6",  "7", "8", "9", "10", "11"
		};

		/* Радиус окружности, по которой располагаются центры цифр */
		const float r_nums = r_dial * 0.66f;
		const float deg2rad = (float)(M_PI / 180.0);
		const COLORPIP_T num_color = TFTRGB(235, 240, 248);

		for (uint_fast8_t h = 0; h < 12; ++h)
		{
			const float ang_rad = (h * 30.0f) * deg2rad;
			const float nx = cx + sinf(ang_rad) * r_nums;
			const float ny = cy - cosf(ang_rad) * r_nums;

			/* Получаем точные ширину и высоту строки в пикселях */
			uint_fast16_t str_h = 0;
			const uint_fast16_t str_w = unifont_textsize(&unifont_gothic_12x16p, hour_labels[h], TEXTSIZE_AUTO, &str_h);

			/* Центрируем прямоугольник текста относительно точки (nx, ny) */
			int_fast16_t tx = (int_fast16_t)(nx - str_w * 0.5f + 0.5f);
			int_fast16_t ty = (int_fast16_t)(ny - str_h * 0.5f + 0.5f);
			if (tx < 0) tx = 0;
			if (ty < 0) ty = 0;

			unifont_text(db, tx, ty, &unifont_gothic_12x16p, hour_labels[h], TEXTSIZE_AUTO, num_color);
		}
	}

	/* 6. Вычисление точных углов стрелок (0° = 12 часов) */
	const float sec_exact = seconds + millis * 0.001f;
	const float min_exact = minutes + sec_exact * (1.0f / 60.0f);
	const float hour_exact = (hours % 12) + min_exact * (1.0f / 60.0f);

	const float angle_sec  = sec_exact * 6.0f;    /* 360 / 60 */
	const float angle_min  = min_exact * 6.0f;    /* 360 / 60 */
	const float angle_hour = hour_exact * 30.0f;  /* 360 / 12 */

	/* 7. Часовая стрелка (широкая, с темной окантовкой) */
	colpip_draw_gauge_needle(
		db, cx, cy,
		angle_hour,
		r_dial * 0.54f,             /* длина до кончика */
		r_dial * 0.12f,             /* противовес */
		r_dial * 0.065f,            /* ширина у оси */
		r_dial * 0.025f,            /* ширина на кончике */
		r_dial * 0.075f,            /* радиус ступицы */
		255,
		1.2f, TFTRGB(12, 15, 20),
		TFTRGB(230, 235, 245)
		);

	/* 8. Минутная стрелка (длинная и более узкая) */
	colpip_draw_gauge_needle(
		db, cx, cy,
		angle_min,
		r_dial * 0.80f,             /* длина до кончика */
		r_dial * 0.16f,             /* противовес */
		r_dial * 0.050f,            /* ширина у оси */
		r_dial * 0.016f,            /* ширина на кончике */
		r_dial * 0.060f,            /* радиус ступицы */
		255,
		1.2f, TFTRGB(12, 15, 20),
		TFTRGB(245, 248, 255)
		);

	/* 9. Секундная стрелка (тонкая, контрастная, с длинным противовесом) */
	colpip_draw_gauge_needle(
		db, cx, cy,
		angle_sec,
		r_dial * 0.88f,             /* длина до кончика */
		r_dial * 0.24f,             /* длинный противовес */
		r_dial * 0.022f,            /* ширина у оси */
		0.8f,                       /* острое острие */
		r_dial * 0.042f,            /* радиус центральной шайбы */
		255,
		0.8f, TFTRGB(40, 10, 10),
		TFTRGB(235, 60, 45)
		);

	/* 10. Центральный металлический пин (ось крепления стрелок) */
	const float pin_r = r_dial * 0.022f;
	colpip_fill_solid_roundrect(
		db,
		cx - pin_r, cy - pin_r,
		pin_r * 2, pin_r * 2,
		pin_r,
		255,
		0.8f, TFTRGB(60, 65, 75), GX_BORDER_ALL,
		TFTRGB(210, 215, 225)
		);
}

void
display2_clock_draw(
	const gxdrawb_t * db,
	uint_fast8_t xgrid,
	uint_fast8_t ygrid,
	uint_fast8_t xspan,
	uint_fast8_t yspan,
	dctx_t * pctx
	)
{
	const uint_fast8_t pathi = 0;
	const uint_fast16_t x0pix = GRID2X(xgrid);
	const uint_fast16_t y0pix = GRID2Y(ygrid);
	const uint_fast16_t xspanpix = GRID2X(xspan);
	const uint_fast16_t yspanpix = GRID2Y(yspan);
	uint_fast8_t hour, minute, seconds;

	board_rtc_cached_gettime(& hour, & minute, & seconds);

	const uint_fast16_t size = ulmin(xspanpix, yspanpix);
	const uint_fast16_t cx_off = (xspanpix - size) / 2;
	const uint_fast16_t cy_off = (yspanpix - size) / 2;

	draw_mechanical_clock(db, x0pix + cx_off, y0pix + cy_off, size, hour, minute, seconds, 0);
}
#include "gx_gradient.h"
#include "fontsys.h"
#include <stdio.h>

void draw_panel_voltmeter(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float v_min,        /* Начало шкалы (например, 0.0f) */
	float v_max,        /* Конец шкалы (например, 15.0f или 30.0f) */
	float voltage,      /* Текущее измеряемое напряжение */
	const char * unit   /* Единица измерения, например "V" или "DC V" */
	)
{
	if (w < 40 || h < 30 || v_max <= v_min)
		return;

	/* Нормализация значения в диапазон [0.0 .. 1.0] с небольшим запасом за упоры */
	float norm = (voltage - v_min) / (v_max - v_min);
	if (norm < -0.03f) norm = -0.03f;
	if (norm > 1.03f)  norm = 1.03f;

	/* 1. Внешний черный карболитовый корпус щитового прибора */
	const float corner_r = (w < h ? w : h) * 0.08f;
	colpip_fill_solid_roundrect(
		db, x, y, w, h,
		corner_r,
		255,
		2.0f, TFTRGB(95, 102, 110), GX_BORDER_ALL,
		TFTRGB(24, 27, 31)
		);

	/* 2. Светлое «бумажное» окно циферблата в верхней части прибора */
	const float pad = (w < h ? w : h) * 0.08f;
	const int_fast16_t win_x = x + pad;
	const int_fast16_t win_y = y + pad;
	const uint_fast16_t win_w = w - pad * 2;
	const uint_fast16_t win_h = h * 0.68f;

	static const gx_gradient_stop_t paper_stops[] = {
		{ 0.00f, TFTRGB(245, 243, 235) }, /* теплый белый сверху */
		{ 0.80f, TFTRGB(228, 224, 212) },
		{ 1.00f, TFTRGB(195, 190, 178) }  /* легкая тень по краям рамки */
	};
	colpip_fill_box_gradient(
		db, win_x, win_y, win_w, win_h,
		corner_r * 0.6f,
		255,
		2.0f, TFTRGB(55, 60, 68), GX_BORDER_ALL,
		pad * 1.2f,
		paper_stops, 3, GX_GRADIENT_PAD
		);

	/* 3. Расчет геометрии дуги шкалы (ось стрелки находится внизу корпуса) */
	const float cx = x + w * 0.5f;
	const float cy = y + h * 0.86f;

	/* Подбираем радиус дуги так, чтобы она вписывалась и по высоте окна, и по ширине при размахе 90° */
	const float r_by_h = (cy - win_y) * 0.86f;
	const float r_by_w = (win_w * 0.5f) * 1.22f; /* 1 / sin(45°) ≈ 1.41, берем с запасом */
	const float r_arc = (r_by_h < r_by_w) ? r_by_h : r_by_w;

	const float start_deg = -45.0f;
	const float sweep_deg = 90.0f;

	/* 4. Тонкая дуга шкалы с выделением рабочей/опасной зоны (например, после 80% — красная) */
	static const gx_gradient_stop_t scale_arc_stops[] = {
		{ 0.00f, TFTRGB(25, 28, 32)   },
		{ 0.78f, TFTRGB(25, 28, 32)   },
		{ 0.80f, TFTRGB(210, 35, 35)  },
		{ 1.00f, TFTRGB(210, 35, 35)  }
	};
	colpip_fill_arc_gradient(
		db, cx, cy,
		r_arc, r_arc - 1.5f,
		start_deg, sweep_deg,
		0, 255,
		0, 0,
		scale_arc_stops, 4, GX_GRADIENT_PAD
		);

	/* 5. Деления шкалы (31 штрих = 30 интервалов, каждый 5-й крупный, каждый 10-й оцифрован) */
	colpip_draw_radial_ticks(
		db, cx, cy,
		r_arc + r_arc * 0.07f,      /* внешний край рисок */
		r_arc - 1.5f,               /* внутренний край мелких рисок */
		start_deg, sweep_deg,
		31,                         /* 30 делений */
		1.1f,                       /* толщина мелких штрихов */
		TFTRGB(30, 34, 38),
		0, 255,
		5,                          /* каждый 5-й штрих крупнее */
		r_arc * 0.045f,             /* выступают дальше наружу/внутрь */
		0.8f,
		TFTRGB(15, 18, 22)
		);

	/* 6. Оцифровка основных точек шкалы (4 подписи: 0%, 33%, 66%, 100%) */
	{
		const float r_labels = r_arc * 0.76f;
		const float deg2rad = (float)(M_PI / 180.0);
		const COLORPIP_T text_col = TFTRGB(20, 24, 28);
		char buf[16];

		for (uint_fast8_t i = 0; i <= 3; ++i)
		{
			const float frac = i / 3.0f;
			const float val = v_min + (v_max - v_min) * frac;
			snprintf(buf, sizeof(buf), "%.0f", (double)val);

			const float ang_rad = (start_deg + sweep_deg * frac) * deg2rad;
			const float lx = cx + sinf(ang_rad) * r_labels;
			const float ly = cy - cosf(ang_rad) * r_labels;

			uint_fast16_t th = 0;
			const uint_fast16_t tw = unifont_textsize(&unifont_gothic_11x13, buf, TEXTSIZE_AUTO, &th);
			int_fast16_t tx = (int_fast16_t)(lx - tw * 0.5f + 0.5f);
			int_fast16_t ty = (int_fast16_t)(ly - th * 0.5f + 0.5f);
			if (tx < 0) tx = 0;
			if (ty < 0) ty = 0;

			unifont_text(db, tx, ty, &unifont_gothic_11x13, buf, TEXTSIZE_AUTO, text_col);
		}

		/* Обозначение единицы измерения ("V") в центре шкалы */
		if (unit != NULL && unit[0] != '\0')
		{
			uint_fast16_t uh = 0;
			const uint_fast16_t uw = unifont_textsize(&unifont_gothic_12x16p, unit, TEXTSIZE_AUTO, &uh);
			const int_fast16_t ux = (int_fast16_t)(cx - uw * 0.5f + 0.5f);
			const int_fast16_t uy = (int_fast16_t)(cy - r_arc * 0.46f - uh * 0.5f + 0.5f);
			unifont_text(db, ux, uy, &unifont_gothic_12x16p, unit, TEXTSIZE_AUTO, TFTRGB(45, 50, 58));
		}
	}

	/* 7. Тонкая ножевидная стрелка вольтметра */
	const float needle_angle = start_deg + norm * sweep_deg;
	colpip_draw_gauge_needle(
		db, cx, cy,
		needle_angle,
		r_arc * 1.04f,              /* кончик заходит прямо на риски */
		0,                          /* противовес скрыт под нижней крышкой */
		r_arc * 0.035f,             /* ширина у основания */
		1.0f,                       /* тонкое ножевидное острие */
		r_arc * 0.05f,
		255,
		0.6f, TFTRGB(120, 20, 20),
		TFTRGB(215, 35, 35)         /* классическая красная стрелка */
		);

	/* 8. Нижняя декоративная накладка корпуса (закрывает ось стрелки, как у щитовых приборов) */
	const int_fast16_t cap_y = win_y + win_h - 2;
	const uint_fast16_t cap_h = (y + h) - cap_y;
	if (cap_h > 4)
	{
		colpip_fill_solid_roundrect(
			db, x, cap_y, w, cap_h,
			corner_r,
			255,
			2.0f, TFTRGB(95, 102, 110),
			GX_BORDER_LEFT | GX_BORDER_RIGHT | GX_BORDER_BOTTOM,
			TFTRGB(24, 27, 31)
			);

		/* Горизонтальная фаска на стыке окна и нижней крышки */
		colpip_fill_solid_roundrect(
			db, win_x, cap_y, win_w, 3,
			0, 255, 0, 0, GX_BORDER_NONE,
			TFTRGB(55, 60, 68)
			);
	}
}

#include "gx_gradient.h"
#include "fontsys.h"
#include <math.h>
#include <stdio.h>

void draw_vma961_voltmeter(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t size,
	float v_min,        /* Начало шкалы (например, 0.0f) */
	float v_max,        /* Конец шкалы (например, 15.0f, 30.0f или 300.0f) */
	float value,        /* Текущее измеряемое значение */
	const char * unit   /* Единица измерения, например "V", "A" или "W" */
	)
{
	if (size < 60 || v_max <= v_min)
		return;

	const float span = v_max - v_min;
	float norm = (value - v_min) / span;
	if (norm < -0.03f) norm = -0.03f;
	if (norm > 1.03f)  norm = 1.03f;

	const float border_w = size * 0.065f;
	const float corner_r = size * 0.035f;

	/* 1. Белый циферблат с тенью по краям и широкой черной рамкой корпуса */
	static const gx_gradient_stop_t dial_stops[] = {
		{ 0.00f, TFTRGB(248, 250, 252) },
		{ 0.82f, TFTRGB(238, 241, 245) },
		{ 1.00f, TFTRGB(205, 210, 218) }
	};
	colpip_fill_box_gradient(
		db, x, y, size, size,
		corner_r,
		255,
		border_w, TFTRGB(22, 24, 28), GX_BORDER_ALL,
		border_w * 1.4f,
		dial_stops, 3, GX_GRADIENT_PAD
		);

	/* Внутренняя область циферблата */
	const float in_x = x + border_w;
	const float in_y = y + border_w;
	const float in_s = size - border_w * 2;

	/* 2. Ось стрелки смещена в правый нижний угол (как у VMA-961) */
	const float cx = in_x + in_s * 0.78f;
	const float cy = in_y + in_s * 0.78f;
	const float r_arc = in_s * 0.66f;

	/* 3. Тонкая дуга шкалы от -90° (9 часов) до 0° (12 часов) */
	static const gx_gradient_stop_t arc_stops[] = {
		{ 0.0f, TFTRGB(25, 28, 32) }
	};
	colpip_fill_arc_gradient(
		db, cx, cy,
		r_arc, r_arc - 1.3f,
		-90.0f, 90.0f,
		0, 255,
		0, 0,
		arc_stops, 1, GX_GRADIENT_PAD
		);

	/* 4. Равномерные деления шкалы: 31 штрих (30 интервалов), каждый 5-й крупный */
	const COLORPIP_T tick_col = TFTRGB(25, 28, 32);
	colpip_draw_radial_ticks(
		db, cx, cy,
		r_arc + r_arc * 0.06f,      /* внешний край мелких рисок */
		r_arc - 1.3f,               /* внутренний край рисок */
		-90.0f, 90.0f,
		31,                         /* 30 делений по всей дуге */
		1.1f,                       /* толщина мелких штрихов */
		tick_col,
		0, 255,
		5,                          /* каждый 5-й штрих крупный (7 основных меток: 0, 5, 10, 15, 20, 25, 30) */
		r_arc * 0.035f,
		0.7f,
		tick_col
		);

	/* 5. Числовые подписи (4 основные точки: 0%, 33.3%, 66.7%, 100% диапазона) */
	{
		const float r_txt = r_arc * 0.76f;
		const float deg2rad = (float)(M_PI / 180.0);
		const char * fmt = (span >= 15.0f) ? "%.0f" : ((span >= 3.0f) ? "%.1f" : "%.2f");
		char buf[16];

		for (uint_fast8_t i = 0; i <= 3; ++i)
		{
			const float frac = i / 3.0f;
			const float val = v_min + span * frac;
			snprintf(buf, sizeof(buf), fmt, (double)val);

			const float ang = -90.0f + frac * 90.0f;
			const float rad = ang * deg2rad;
			const float tx_c = cx + sinf(rad) * r_txt;
			const float ty_c = cy - cosf(rad) * r_txt;

			uint_fast16_t th = 0;
			const uint_fast16_t tw = unifont_textsize(&unifont_gothic_12x16p, buf, TEXTSIZE_AUTO, &th);
			int_fast16_t tx = (int_fast16_t)(tx_c - tw * 0.5f + 0.5f);
			int_fast16_t ty = (int_fast16_t)(ty_c - th * 0.5f + 0.5f);
			if (tx < 0) tx = 0;
			if (ty < 0) ty = 0;

			unifont_text(db, tx, ty, &unifont_gothic_12x16p, buf, TEXTSIZE_AUTO, tick_col);
		}
	}

	/* 6. Символ единицы измерения (unit) в левом верхнем секторе и маркировка внизу */
	{
		if (unit != NULL && unit[0] != '\0')
		{
			uint_fast16_t vh = 0;
			const uint_fast16_t vw = unifont_textsize(&unifont_gothic_12x16p, unit, TEXTSIZE_AUTO, &vh);
			int_fast16_t ux = (int_fast16_t)(in_x + in_s * 0.14f - vw * 0.5f);
			int_fast16_t uy = (int_fast16_t)(in_y + in_s * 0.24f - vh * 0.5f);
			if (ux < 0) ux = 0;
			if (uy < 0) uy = 0;

			unifont_text(db, ux, uy, &unifont_gothic_12x16p, unit, TEXTSIZE_AUTO, tick_col);
		}

		unifont_text(
			db,
			(uint_fast16_t)(in_x + in_s * 0.08f),
			(uint_fast16_t)(in_y + in_s * 0.89f),
			&unifont_gothic_11x13, "= 1.5  VMA-961", TEXTSIZE_AUTO, TFTRGB(55, 60, 68)
			);
	}

	/* 7. Черная стрелка прибора с тонким острием */
	const float needle_angle = -90.0f + norm * 90.0f;
	colpip_draw_gauge_needle(
		db, cx, cy,
		needle_angle,
		r_arc * 1.05f,              /* кончик доходит до середины делений */
		r_arc * 0.08f,              /* короткий хвостовик */
		r_arc * 0.042f,             /* ширина у оси */
		1.0f,                       /* тонкий кончик */
		r_arc * 0.085f,             /* крупная ступица оси */
		255,
		0.6f, TFTRGB(80, 85, 92),
		TFTRGB(20, 22, 26)
		);

	/* 8. Декоративный вырез-накладка вокруг оси в правом нижнем углу и винт корректора */
	const float hub_r = r_arc * 0.14f;
	colpip_fill_solid_roundrect(
		db,
		cx - hub_r, cy - hub_r,
		hub_r * 2, hub_r * 2,
		hub_r,
		255,
		1.2f, TFTRGB(150, 155, 162), GX_BORDER_ALL,
		TFTRGB(235, 238, 242)
		);

	const float screw_r = hub_r * 0.55f;
	colpip_fill_solid_roundrect(
		db,
		cx - screw_r, cy - screw_r,
		screw_r * 2, screw_r * 2,
		screw_r,
		255,
		1.0f, TFTRGB(90, 95, 102), GX_BORDER_ALL,
		TFTRGB(210, 214, 220)
		);
	colpip_fill_solid_roundrect(
		db,
		cx - screw_r * 0.7f, cy - 1.0f,
		screw_r * 1.4f, 2.0f,
		0, 255, 0, 0, GX_BORDER_NONE,
		TFTRGB(70, 75, 82)
		);
}

void
display2_voltmeter_draw(
	const gxdrawb_t * db,
	uint_fast8_t xgrid,
	uint_fast8_t ygrid,
	uint_fast8_t xspan,
	uint_fast8_t yspan,
	dctx_t * pctx
	)
{
	const uint_fast8_t pathi = 0;
	const uint_fast16_t x0pix = GRID2X(xgrid);
	const uint_fast16_t y0pix = GRID2Y(ygrid);
	const uint_fast16_t xspanpix = GRID2X(xspan);
	const uint_fast16_t yspanpix = GRID2Y(yspan);
	const uint_fast16_t size = ulmin(xspanpix, yspanpix);

	/* Подставьте актуальную функцию чтения напряжения питания в вашем проекте */
	uint_fast8_t volt = hamradio_get_volt_value();	// Напряжение в сотнях милливольт т.е. 151 = 15.1 вольта
	const float voltage = volt / 10.0f; /* например, 13.8f */

	//draw_panel_voltmeter(db, x0pix, y0pix, xspanpix, yspanpix, 0.0f, 15.0f, voltage, "V");
	const uint_fast16_t cx_off = (xspanpix - size) / 2;
	const uint_fast16_t cy_off = (yspanpix - size) / 2;
	draw_vma961_voltmeter(db, x0pix + cx_off, y0pix + cy_off, size, 0, 15, voltage, "V");

}

