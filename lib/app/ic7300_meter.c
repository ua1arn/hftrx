#include "hardware.h"
#include "formats.h"
#include "display2.h"
#include "audio.h"
#include "radio.h"
#include "analog_meter.h"
#include "src/display/gx_gradient.h"
#include "fontsys.h"

/* Dial geometry for 240 x 100 px window */
#define METER_W             240u
#define METER_H             100u
#define METER_PIVOT_CX      120.0f
#define METER_PIVOT_CY      226.0f

/* S-meter & PO angular sweep (-27.0 .. +27.0 deg) */
#define MAIN_ANGLE_START    (-27.00f)
#define MAIN_ANGLE_S9       (  0.00f)
#define MAIN_ANGLE_END      ( 27.00f)

/* SWR angular sweep (-24.0 .. +24.0 deg) */
#define SWR_ANGLE_START     (-24.00f)
#define SWR_ANGLE_END       ( 24.00f)
#define SWR_ANGLE_SPAN      (SWR_ANGLE_END - SWR_ANGLE_START)

/* Convert input signal in dBm (-121 .. -13 dBm) to needle angle in degrees */
float ic7300_smeter_dbm_to_angle(float dbm)
{
	if (dbm <= -121.0f)
		return MAIN_ANGLE_START;
	if (dbm >= -13.0f)
		return MAIN_ANGLE_END;

	if (dbm <= -73.0f)
	{
		/* S1 (-121 dBm) to S9 (-73 dBm): 27.0 deg over 48 dB */
		return MAIN_ANGLE_START + (dbm - (-121.0f)) * ((MAIN_ANGLE_S9 - MAIN_ANGLE_START) / 48.0f);
	}
	else
	{
		/* S9 (-73 dBm) to S9+60dB (-13 dBm): 27.0 deg over 60 dB */
		return MAIN_ANGLE_S9 + (dbm - (-73.0f)) * ((MAIN_ANGLE_END - MAIN_ANGLE_S9) / 60.0f);
	}
}

/* Convert RF output power in Watts (0 .. 100 W) to needle/sector angle in degrees */
float ic7300_po_watts_to_angle(float watts)
{
	float t;

	if (watts <= 0.0f)
		return MAIN_ANGLE_START;
	if (watts >= 100.0f)
		return MAIN_ANGLE_END;

	/* Non-linear power detector curve matching IC-7300 style scale */
	if (watts <= 10.0f)
		t = (watts / 10.0f) * 0.25f;
	else if (watts <= 50.0f)
		t = 0.25f + ((watts - 10.0f) / 40.0f) * 0.45f;
	else
		t = 0.70f + ((watts - 50.0f) / 50.0f) * 0.30f;

	return MAIN_ANGLE_START + t * (MAIN_ANGLE_END - MAIN_ANGLE_START);
}

/* Convert VSWR (1.0 .. inf) to sector/needle angle in degrees */
float ic7300_swr_to_angle(float swr)
{
	float t;

	if (swr <= 1.0f)
		return SWR_ANGLE_START;
	if (swr >= 10.0f)
		return SWR_ANGLE_END;

	if (swr <= 1.5f)
		t = (swr - 1.0f) * (0.20f / 0.5f);
	else if (swr <= 2.0f)
		t = 0.20f + (swr - 1.5f) * (0.16f / 0.5f);
	else if (swr <= 3.0f)
		t = 0.36f + (swr - 2.0f) * (0.16f / 1.0f);
	else if (swr <= 5.0f)
		t = 0.52f + (swr - 3.0f) * (0.18f / 2.0f);
	else
		t = 0.70f + (swr - 5.0f) * (0.30f / 5.0f);

	return SWR_ANGLE_START + t * SWR_ANGLE_SPAN;
}

/* Render static dial background (dark panel + S-meter, PO, SWR scales + static labels) */
void ic7300_meter_init_background(const gxdrawb_t * bg_db)
{
	if (bg_db == NULL || bg_db->buffer == NULL)
		return;

	static const analog_dial_t dial = {
		METER_PIVOT_CX,
		METER_PIVOT_CY
	};

	const COLORPIP_T col_bg      = TFTRGB(14, 16, 18);
	const COLORPIP_T col_white   = TFTRGB(235, 240, 245);
	const COLORPIP_T col_yellow  = TFTRGB(235, 215, 45);
	const COLORPIP_T col_red     = TFTRGB(235, 50, 40);
	const COLORPIP_T col_green   = TFTRGB(45, 195, 75);

	/* 1. Solid dark background with subtle border */
	colpip_fill_solid_roundrect(
		bg_db,
		0, 0, METER_W, METER_H,
		4.0f, 255u, 1.0f, TFTRGB(40, 44, 50), GX_BORDER_ALL,
		col_bg
	);

	/* 2. Top scale: S-meter (S1..S9 white, +20..+60 dB red) */
	static const scale_sector_t smeter_sectors[2] = {
		{ 199.0f, 202.0f, MAIN_ANGLE_START, MAIN_ANGLE_S9,  0.0f, col_green, 0 },
		{ 199.0f, 202.0f, MAIN_ANGLE_S9,    MAIN_ANGLE_END, 0.0f, col_red,   0 }
	};

	/* White ticks and labels: S1..S9 */
	static const scale_mark_t smeter_marks_low[] = {
		{ -27.00f, 5.0f, 1.4f,  0.0f, NULL }, /* S1 */
		{ -23.62f, 3.0f, 1.0f,  0.0f, NULL }, /* S2 */
		{ -20.25f, 5.0f, 1.4f,  0.0f, NULL }, /* S3 */
		{ -16.87f, 3.0f, 1.0f,  0.0f, NULL }, /* S4 */
		{ -13.50f, 5.0f, 1.4f, 10.5f, "5"  }, /* S5 */
		{ -10.12f, 3.0f, 1.0f,  0.0f, NULL }, /* S6 */
		{  -6.75f, 5.0f, 1.4f,  0.0f, NULL }, /* S7 */
		{  -3.37f, 3.0f, 1.0f,  0.0f, NULL }, /* S8 */
		{   0.00f, 5.0f, 1.4f, 10.5f, "9"  }  /* S9 */
	};

	static const scale_custom_t smeter_scale_low = {
		203.0f, 1.4f,
		MAIN_ANGLE_START, MAIN_ANGLE_S9,
		SCALE_TICK_OUTWARD,
		col_white,
		col_white,
		col_white,
		&unifont_gothic_11x13,
		smeter_marks_low, (uint_fast16_t)(sizeof(smeter_marks_low) / sizeof(smeter_marks_low[0])),
		smeter_sectors, (uint_fast16_t)(sizeof(smeter_sectors) / sizeof(smeter_sectors[0]))
	};

	analog_scale_draw_custom(bg_db, &dial, &smeter_scale_low);

	/* Red ticks and labels: +20, +40, +60 */
	static const scale_mark_t smeter_marks_high[] = {
		{   4.50f, 3.0f, 1.0f,  0.0f, NULL  }, /* +10 */
		{   9.00f, 5.0f, 1.4f, 10.5f, "+20" }, /* +20 */
		{  13.50f, 3.0f, 1.0f,  0.0f, NULL  }, /* +30 */
		{  18.00f, 5.0f, 1.4f, 10.5f, "+40" }, /* +40 */
		{  22.50f, 3.0f, 1.0f,  0.0f, NULL  }, /* +50 */
		{  27.00f, 5.0f, 1.4f, 10.5f, "+60" }  /* +60 */
	};

	static const scale_custom_t smeter_scale_high = {
		203.0f, 1.4f,
		MAIN_ANGLE_S9, MAIN_ANGLE_END,
		SCALE_TICK_OUTWARD,
		col_red,
		col_red,
		col_red,
		&unifont_gothic_11x13,
		smeter_marks_high, (uint_fast16_t)(sizeof(smeter_marks_high) / sizeof(smeter_marks_high[0])),
		NULL, 0u
	};

	analog_scale_draw_custom(bg_db, &dial, &smeter_scale_high);

	/* 3. Middle scale: Power Output (PO 10..100%) */
	static const scale_mark_t po_marks[] = {
		{ -27.00f, 4.0f, 1.2f,  0.0f, NULL  }, /* 0 */
		{ -20.25f, 3.5f, 1.1f,  0.0f, NULL  }, /* 5 */
		{ -13.50f, 4.5f, 1.3f, -9.5f, "10"  }, /* 10 */
		{  -6.75f, 3.0f, 1.0f,  0.0f, NULL  }, /* 20 */
		{   0.00f, 3.5f, 1.1f,  0.0f, NULL  }, /* 30 */
		{   5.40f, 4.5f, 1.3f, -9.5f, "50"  }, /* 50 */
		{  10.80f, 4.5f, 1.3f,  0.0f, NULL  }, /* 60 */
		{  18.90f, 4.5f, 1.3f, -9.5f, "100" }, /* 100 */
		{  27.00f, 4.5f, 1.3f,  0.0f, NULL  }  /* MAX */
	};

	static const scale_custom_t po_scale = {
		197.5f, 1.1f,
		MAIN_ANGLE_START, MAIN_ANGLE_END,
		SCALE_TICK_INWARD,
		col_white,
		col_white,
		col_white,
		&unifont_gothic_11x13,
		po_marks, (uint_fast16_t)(sizeof(po_marks) / sizeof(po_marks[0])),
		NULL, 0u
	};

	analog_scale_draw_custom(bg_db, &dial, &po_scale);

	/* 4. Bottom scale: SWR (1 .. 1.5 .. 2 .. 3 .. 5 .. inf) */
	static const scale_mark_t swr_marks[] = {
		{ -24.00f, 4.5f, 1.3f,  8.5f, "1"   },
		{ -19.20f, 2.5f, 1.0f,  0.0f, NULL  },
		{ -14.40f, 4.5f, 1.3f,  8.5f, "1.5" },
		{ -10.56f, 2.5f, 1.0f,  0.0f, NULL  },
		{  -6.72f, 4.5f, 1.3f,  8.5f, "2"   },
		{   0.96f, 4.5f, 1.3f,  8.5f, "3"   },
		{   9.60f, 4.0f, 1.2f,  0.0f, NULL  },
		{  24.00f, 4.5f, 1.3f,  0.0f, NULL  }
	};

	static const scale_custom_t swr_scale = {
		168.0f, 1.2f,
		SWR_ANGLE_START, SWR_ANGLE_END,
		SCALE_TICK_OUTWARD,
		col_white,
		col_white,
		col_white,
		&unifont_gothic_11x13,
		swr_marks, (uint_fast16_t)(sizeof(swr_marks) / sizeof(swr_marks[0])),
		NULL, 0u
	};

	analog_scale_draw_custom(bg_db, &dial, &swr_scale);

	/* 5. Static corner & scale identifiers matching the display layout */
	unifont_text(bg_db,   8, 12, &unifont_gothic_12x16p, "S",   TEXTSIZE_AUTO, col_yellow);
	unifont_text(bg_db, 214, 12, &unifont_gothic_11x13,  "dB",  TEXTSIZE_AUTO, col_red);
	unifont_text(bg_db,  12, 46, &unifont_gothic_11x13,  "P",   TEXTSIZE_AUTO, col_yellow);
	unifont_text(bg_db, 216, 46, &unifont_gothic_11x13,  "%",   TEXTSIZE_AUTO, col_yellow);
	unifont_text(bg_db,  10, 62, &unifont_gothic_11x13,  "SWR", TEXTSIZE_AUTO, col_yellow);
	unifont_text(bg_db, 212, 62, &unifont_gothic_11x13,  "oo",  TEXTSIZE_AUTO, col_yellow);
}

/* Render dynamic frame: copy static background and draw yellow needle + optional peak marker */
void ic7300_meter_render_frame(
	const gxdrawb_t * screen_db,
	uint_fast16_t dst_x,
	uint_fast16_t dst_y,
	const gxdrawb_t * bg_db,
	float main_needle_deg,
	float peak_hold_deg,
	int show_peak
	)
{
	if (screen_db == NULL || bg_db == NULL)
		return;

	/* 1. Blit pre-rendered static background into target frame buffer */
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

	const COLORPIP_T col_needle      = TFTRGB(235, 220, 40);
	const COLORPIP_T col_peak        = TFTRGB(235, 55, 45);
	const COLORPIP_T col_peak_border = TFTRGB(20, 20, 20);

	/* 2. Draw optional Peak Hold diamond marker on the upper S/PO arc */
	if (show_peak)
	{
		const analog_diamond_cfg_t peak_diamond = {
			dial.cx,
			dial.cy,
			198.5f,
			208.0f,
			3.0f,
			0.8f,
			col_peak,
			col_peak_border
		};
		analog_needle_draw_diamond(screen_db, &peak_diamond, peak_hold_deg, NULL);
	}

	/* 3. Draw primary yellow meter needle */
	const analog_needle_cfg_t main_needle = {
		dial.cx,
		dial.cy,
		154.0f,
		207.5f,
		3.2f,
		col_needle
	};
	analog_needle_draw_line(screen_db, &main_needle, main_needle_deg, NULL);
}

static PACKEDCOLORPIP_T ic7300_smbg_fb[GXSIZE(METER_W, METER_H)];
static gxdrawb_t ic7300_smbg;

/* Widget initialization (240 x 100 px -> 15 x 5 grid cells depending on GRID2X/GRID2Y) */
void display2_sm_ic7300_init(
	const gxdrawb_t * db,
	uint_fast8_t xgrid,
	uint_fast8_t ygrid,
	uint_fast8_t xspan,
	uint_fast8_t yspan,
	dctx_t * pctx
	)
{
	const uint_fast16_t xspanpix = GRID2X(xspan);
	const uint_fast16_t yspanpix = GRID2Y(yspan);

	ASSERT(xspanpix == METER_W);
	ASSERT(yspanpix == METER_H);

	gxdrawb_initialize(&ic7300_smbg, ic7300_smbg_fb, METER_W, METER_H);
	ic7300_meter_init_background(&ic7300_smbg);
	dcache_clean(ic7300_smbg.cachebase, ic7300_smbg.cachesize);
}

/* Widget frame update */
void display2_sm_ic7300_draw(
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

	ASSERT(xspanpix == ic7300_smbg.dx);
	ASSERT(yspanpix == ic7300_smbg.dy);

	int_fast16_t tracemaxi10;
	const int_fast16_t rssi10 = dsp_rssi10(&tracemaxi10, pathi);
	const int_fast16_t agcfence10 = dsp_agcfence10();

	adcvalholder_t powerTraceV;
	const adcvalholder_t powerV = board_getadc_filtered_truevalue2(PWRMRRIX, &powerTraceV);
	const int_fast32_t gp = normalize(powerV, 0, maxpwrcali * 16, 100);
	const int_fast32_t gptrace = normalize(powerTraceV, 0, maxpwrcali * 16, 100);

	const int tx = hamradio_get_tx();
	const float active_deg = tx ? ic7300_po_watts_to_angle((float)gp) : ic7300_smeter_dbm_to_angle(rssi10 / 10.0f);
	const float peak_deg   = tx ? ic7300_po_watts_to_angle((float)gptrace) : ic7300_smeter_dbm_to_angle(agcfence10 / 10.0f);

	ic7300_meter_render_frame(
		db,
		x0pix, y0pix,
		&ic7300_smbg,
		active_deg,
		peak_deg,
		1
	);
}
