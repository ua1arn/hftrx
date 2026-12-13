/* $Id$ */
//
// HF Dream Receiver Project
// Declarative Table-Driven Avionics Tile UI Skeleton (800 x 480 px)
//
// Architecture & Coding Style:
//   - Coordinates stored in Flash (.rodata) as int32_t (ui_rect32_t)
//   - Function arguments and return values use int_fast32_t
//   - All local constant arrays inside functions are declared `static const`
//   - Each table entry (ui_widget_t) encapsulates its bounding box,
//     per-widget draw callback (calling the relevant transceiver getter),
//     optional touch handler, static label, and path/parameter tag.
//

#include "hardware.h"
#include "formats.h"
#include "display2.h"
#include "audio.h"
#include "radio.h"
#include "analog_meter.h"
#include "gx_gradient.h"
#include "fontsys.h"

#include <stdio.h>

/* =========================================================================
 * Master 12-Column Grid Geometry Macros (Compile-Time int32_t Coordinates)
 * ========================================================================= */
#define UI_W                800
#define UI_H                480
#define UI_MARGIN           4
#define UI_GAP              3
#define UI_COLS             12
#define UI_INNER_W          (UI_W - 2 * UI_MARGIN)      /* 792 px */

#define TOP_Y0              4
#define TOP_ROW_H           27
#define TOP_ROWS            5
#define TOP_Y1              (TOP_Y0 + TOP_ROWS * TOP_ROW_H + (TOP_ROWS - 1) * UI_GAP) /* 151 */

#define SPEC_Y0             (TOP_Y1 + UI_GAP)           /* 154 */
#define SPEC_Y1             440
#define SPEC_H              128
#define WF_Y0               (SPEC_Y0 + SPEC_H + 2)      /* 284 */
#define WF_Y1               SPEC_Y1                     /* 440 */

#define BOT_Y0              (SPEC_Y1 + UI_GAP)          /* 443 */
#define BOT_Y1              (UI_H - UI_MARGIN)          /* 476 */

/* Compile-time column & row coordinate helpers */
#define GRID_X0(c)          ((int32_t)(UI_MARGIN + ((c) * (UI_INNER_W + UI_GAP)) / UI_COLS))
#define GRID_X1(c)          (((c) >= (UI_COLS - 1)) ? (int32_t)(UI_W - UI_MARGIN) : (int32_t)(UI_MARGIN + (((c) + 1) * (UI_INNER_W + UI_GAP)) / UI_COLS - UI_GAP))
#define GRID_Y0(r)          ((int32_t)(TOP_Y0 + (r) * (TOP_ROW_H + UI_GAP)))
#define GRID_Y1(r)          ((int32_t)(TOP_Y0 + (r) * (TOP_ROW_H + UI_GAP) + TOP_ROW_H))

#define RC_GRID(c0, c1, r0, r1) { GRID_X0(c0), GRID_Y0(r0), GRID_X1(c1), GRID_Y1(r1) }
#define RC_BOT(c)               { GRID_X0(c),  BOT_Y0,      GRID_X1(c),  BOT_Y1 }
#define RC_SPEC()               { UI_MARGIN,   SPEC_Y0,     UI_W - UI_MARGIN, WF_Y1 }

/* Multi-function analog meter geometry (Cols 0..2, Rows 0..4) */
#define METER_X0            GRID_X0(0)
#define METER_Y0            GRID_Y0(0)
#define METER_X1            GRID_X1(2)
#define METER_Y1            GRID_Y1(4)
#define METER_W             (METER_X1 - METER_X0)
#define METER_H             (METER_Y1 - METER_Y0)
#define METER_PIVOT_CX      (METER_X0 + METER_W * 0.5f)
#define METER_PIVOT_CY      (METER_Y0 + METER_H * 1.92f)

/* =========================================================================
 * Avionics Blue & Green Color Palette
 * ========================================================================= */
#define COL_BG              TFTRGB(  2,   6,  10)
#define COL_PANEL_BG        TFTRGB( 10,  18,  26)
#define COL_TILE_BG         TFTRGB( 16,  28,  40)
#define COL_TILE_BLUE       TFTRGB( 14,  72, 118)
#define COL_TILE_GREEN      TFTRGB( 14,  96,  68)
#define COL_VFO_BG          TFTRGB(  8,  16,  26)
#define COL_BORDER          TFTRGB( 38,  68,  92)
#define COL_BORDER_CYAN     TFTRGB( 40, 150, 195)
#define COL_BORDER_GREEN    TFTRGB( 40, 165, 115)
#define COL_WHITE           TFTRGB(245, 252, 255)
#define COL_TEXT            TFTRGB(220, 238, 248)
#define COL_MUTED           TFTRGB(125, 158, 180)
#define COL_BLUE_BRIGHT     TFTRGB( 56, 189, 248)
#define COL_BLUE_SOFT       TFTRGB( 96, 165, 250)
#define COL_GREEN_BRIGHT    TFTRGB( 52, 211, 153)
#define COL_GREEN_NEON      TFTRGB( 34, 197,  94)
#define COL_TEAL            TFTRGB( 45, 212, 191)
#define COL_SPEC_BG         TFTRGB(  5,  11,  18)
#define COL_GRID            TFTRGB( 22,  42,  60)
#define COL_PASSBAND        TFTRGB( 16,  68,  92)

/* =========================================================================
 * Embedded TTF Fonts
 * ========================================================================= */
extern const unifont_t unifont_DejaVuSansMono_Bold_ttf_24_raw;
extern const unifont_t unifont_DejaVuSansMono_Bold_ttf_14_raw;
extern const unifont_t unifont_Eurostile_ttf_14_raw;

#define FONT_VFO_MAIN       (&unifont_DejaVuSansMono_Bold_ttf_24_raw)
#define FONT_VFO_SUB        (&unifont_DejaVuSansMono_Bold_ttf_14_raw)
#define FONT_TILE_VAL       (&unifont_Eurostile_ttf_14_raw)
#define FONT_TILE_LBL       (&unifont_gothic_11x13)
#define FONT_TINY           (&unifont_small)

/* =========================================================================
 * Core Table-Driven Widget Types (int32_t storage, int_fast32_t API)
 * ========================================================================= */
typedef struct ui_rect32_tag
{
	int32_t x0;
	int32_t y0;
	int32_t x1;
	int32_t y1;
} ui_rect32_t;

typedef struct ui_widget_tag ui_widget_t;

typedef void (*ui_draw_fn_t)(const gxdrawb_t * db, const ui_widget_t * self);
typedef void (*ui_touch_fn_t)(const ui_widget_t * self);

struct ui_widget_tag
{
	ui_rect32_t rc;             /* Bounding box in screen pixels (int32_t) */
	ui_draw_fn_t draw;          /* Widget render function with internal getter call */
	ui_touch_fn_t on_touch;     /* Optional touch press callback (NULL if read-only) */
	const char * label;         /* Static caption / title */
	uint32_t tag;               /* Radio path index, parameter ID, or action code */
};

/* =========================================================================
 * Low-Level Primitive Helpers (int_fast32_t coordinates)
 * ========================================================================= */
static int_fast32_t ui_rect_width(const ui_rect32_t * rc)
{
	return (int_fast32_t)(rc->x1 - rc->x0);
}

static int_fast32_t ui_rect_height(const ui_rect32_t * rc)
{
	return (int_fast32_t)(rc->y1 - rc->y0);
}

static int_fast32_t ui_rect_contains(const ui_rect32_t * rc, int_fast32_t x, int_fast32_t y)
{
	return (x >= rc->x0 && x < rc->x1 && y >= rc->y0 && y < rc->y1) ? 1 : 0;
}

static void ui_draw_text_center(
	const gxdrawb_t * db,
	int_fast32_t x0, int_fast32_t y0,
	int_fast32_t x1, int_fast32_t y1,
	const unifont_t * font,
	const char * text,
	COLORPIP_T color
	)
{
	if (text == NULL || text[0] == '\0')
		return;

	uint_fast16_t th = 0;
	const uint_fast16_t tw = unifont_textsize(font, text, TEXTSIZE_AUTO, &th);
	const int_fast32_t w = x1 - x0;
	const int_fast32_t h = y1 - y0;
	int_fast32_t tx = x0 + (w - (int_fast32_t)tw) / 2;
	int_fast32_t ty = y0 + (h - (int_fast32_t)th) / 2;
	if (tx < x0) tx = x0;
	if (ty < y0) ty = y0;

	unifont_text(db, (int_fast16_t)tx, (int_fast16_t)ty, font, text, TEXTSIZE_AUTO, color);
}

static void ui_draw_tile_box(
	const gxdrawb_t * db,
	const ui_rect32_t * rc,
	COLORPIP_T fill_col,
	COLORPIP_T border_col,
	const char * label,
	const char * sublabel,
	const unifont_t * font_main,
	const unifont_t * font_sub,
	COLORPIP_T text_col,
	COLORPIP_T sub_col
	)
{
	const int_fast32_t w = ui_rect_width(rc);
	const int_fast32_t h = ui_rect_height(rc);

	colpip_fill_solid_roundrect(
		db, (int_fast16_t)rc->x0, (int_fast16_t)rc->y0,
		(uint_fast16_t)w, (uint_fast16_t)h,
		2.0f, 255u, 1.0f, border_col, GX_BORDER_ALL, fill_col
	);

	if (label != NULL && sublabel == NULL)
	{
		ui_draw_text_center(db, rc->x0, rc->y0, rc->x1, rc->y1, font_main, label, text_col);
	}
	else if (label != NULL && sublabel != NULL)
	{
		const int_fast32_t mid_y = rc->y0 + (h * 38) / 100;
		ui_draw_text_center(db, rc->x0 + 2, rc->y0 + 1, rc->x1 - 2, mid_y + 2, font_sub, sublabel, sub_col);
		ui_draw_text_center(db, rc->x0 + 2, mid_y,      rc->x1 - 2, rc->y1 - 1, font_main, label, text_col);
	}
}

/* =========================================================================
 * Per-Widget Draw Functions (Each Encapsulates Its Own Getter Calls)
 * ========================================================================= */

/* 1. Multi-Function Analog Meter (S / PO / SWR + Telemetry) */
static void widget_draw_meter(const gxdrawb_t * db, const ui_widget_t * self)
{
	const int_fast32_t x0 = self->rc.x0;
	const int_fast32_t y0 = self->rc.y0;
	const int_fast32_t x1 = self->rc.x1;
	const int_fast32_t y1 = self->rc.y1;
	const int_fast32_t tape_y0 = y1 - 21;
	const int_fast32_t col_w = (x1 - x0) / 3;

	/* Getters */
	int_fast16_t tracemaxi10 = 0;
	const int_fast16_t rssi10 = dsp_rssi10(&tracemaxi10, 0);
	const int_fast16_t agcfence10 = dsp_agcfence10();
	const int tx = hamradio_get_tx();

	adcvalholder_t powerTraceV = 0;
	const adcvalholder_t powerV = board_getadc_filtered_truevalue2(PWRMRRIX, &powerTraceV);
	const int_fast32_t pwr_w = normalize(powerV, 0, maxpwrcali * 16, 100);
	const uint_fast16_t swr_fullscale = (SWRMIN * 40 / 10) - SWRMIN;
	const float swr_val = (get_swr(swr_fullscale) + 10) / 10.0f;
	const uint_fast8_t volt10 = hamradio_get_volt_value();

	char buf[24];
	snprintf(buf, sizeof(buf), "%d dBm", (int)(rssi10 / 10));
	unifont_text(db, (int_fast16_t)(x1 - 50), (int_fast16_t)(y0 + 4), FONT_TINY, buf, TEXTSIZE_AUTO, COL_GREEN_BRIGHT);

	snprintf(buf, sizeof(buf), "SWR %.1f", (double)swr_val);
	ui_draw_text_center(db, x0, tape_y0, x0 + col_w, y1, FONT_TINY, buf, COL_GREEN_BRIGHT);

	snprintf(buf, sizeof(buf), "PWR %dW", (int)pwr_w);
	ui_draw_text_center(db, x0 + col_w, tape_y0, x0 + 2 * col_w, y1, FONT_TINY, buf, COL_BLUE_BRIGHT);

	snprintf(buf, sizeof(buf), "%.1fV", volt10 / 10.0);
	ui_draw_text_center(db, x0 + 2 * col_w, tape_y0, x1, y1, FONT_TINY, buf, COL_WHITE);

	/* Needle & peak marker angles */
	const float dbm = rssi10 / 10.0f;
	const float s_deg = (dbm <= -121.0f) ? -26.0f : ((dbm >= -13.0f) ? 26.0f :
		((dbm <= -73.0f) ? (-26.0f + (dbm + 121.0f) * (26.0f / 48.0f)) : ((dbm + 73.0f) * (26.0f / 60.0f))));
	const float p_deg = (pwr_w <= 0) ? -26.0f : ((pwr_w >= 100) ? 26.0f : (-26.0f + (pwr_w / 100.0f) * 52.0f));
	const float needle_deg = tx ? p_deg : s_deg;

	const float pk_dbm = agcfence10 / 10.0f;
	const float peak_deg = (pk_dbm <= -121.0f) ? -26.0f : ((pk_dbm >= -13.0f) ? 26.0f :
		((pk_dbm <= -73.0f) ? (-26.0f + (pk_dbm + 121.0f) * (26.0f / 48.0f)) : ((pk_dbm + 73.0f) * (26.0f / 60.0f))));

	const analog_diamond_cfg_t peak_bug = {
		METER_PIVOT_CX, METER_PIVOT_CY, 234.0f, 243.0f, 3.0f, 0.8f, COL_BLUE_BRIGHT, COL_BG
	};
	analog_needle_draw_diamond(db, &peak_bug, peak_deg, NULL);

	const analog_needle_cfg_t main_needle = {
		METER_PIVOT_CX, METER_PIVOT_CY, 160.0f, 244.0f, 3.0f, COL_WHITE
	};
	analog_needle_draw_line(db, &main_needle, needle_deg, NULL);
}

/* 2. Top Status Indicator Pill (tag selects indicator ID) */
static void widget_draw_status_pill(const gxdrawb_t * db, const ui_widget_t * self)
{
	char dyn_buf[16];
	const char * text = self->label;
	COLORPIP_T bg = COL_TILE_BG;
	COLORPIP_T fg = COL_MUTED;

	switch (self->tag)
	{
	case 0: /* RX/TX state */
		{
			const int tx = hamradio_get_tx();
			text = tx ? "TX" : "RX A";
			bg = tx ? COL_TILE_GREEN : COL_TILE_BLUE;
			fg = COL_WHITE;
		}
		break;
	case 1: /* PREAMP */
		bg = COL_TILE_GREEN;
		fg = COL_GREEN_BRIGHT;
		break;
	case 4: /* NR */
		bg = COL_TILE_BLUE;
		fg = COL_BLUE_BRIGHT;
		break;
	case 6: /* SPLIT */
	case 7: /* TUNER */
		bg = COL_TILE_GREEN;
		fg = COL_GREEN_BRIGHT;
		break;
	case 8: /* UTC Clock */
		{
			uint_fast8_t h = 0, m = 0, s = 0;
			board_rtc_cached_gettime(&h, &m, &s);
			(void)s;
			snprintf(dyn_buf, sizeof(dyn_buf), "%02u:%02uZ", (unsigned)h, (unsigned)m);
			text = dyn_buf;
			bg = COL_PANEL_BG;
			fg = COL_BLUE_BRIGHT;
		}
		break;
	default:
		break;
	}

	ui_draw_tile_box(db, &self->rc, bg, COL_BORDER, text, NULL, FONT_TILE_LBL, NULL, fg, 0);
}

/* 3. Main VFO A Frequency Tile (includes BW & AGC details ONLY for Main RX) */
static void widget_draw_vfo_main(const gxdrawb_t * db, const ui_widget_t * self)
{
	const uint_fast32_t freq_a = hamradio_get_freq_a();
	char buf[32];

	unifont_text(db, (int_fast16_t)(self->rc.x0 + 8), (int_fast16_t)(self->rc.y0 + 3),
		FONT_TINY, "MAIN VFO A  •  20M  •  BW 2.4k  •  AGC-F", TEXTSIZE_AUTO, COL_BLUE_BRIGHT);

	snprintf(buf, sizeof(buf), "%lu.%03lu.%03lu",
		(unsigned long)(freq_a / 1000000UL),
		(unsigned long)((freq_a / 1000UL) % 1000UL),
		(unsigned long)(freq_a % 1000UL));

	ui_draw_text_center(db, self->rc.x0 + 4, self->rc.y0 + 15, self->rc.x1 - 4, self->rc.y1 - 2, FONT_VFO_MAIN, buf, COL_WHITE);
}

/* 4. Sub VFO B Frequency Tile (no BW/AGC clutter) */
static void widget_draw_vfo_sub(const gxdrawb_t * db, const ui_widget_t * self)
{
	const uint_fast32_t freq_a = hamradio_get_freq_a();
	const uint_fast32_t freq_b = hamradio_get_freq_b();
	const int_fast32_t delta = (int_fast32_t)freq_b - (int_fast32_t)freq_a;
	char buf[32];

	snprintf(buf, sizeof(buf), "SUB VFO B (TX)  •  %+ld", (long)delta);
	unifont_text(db, (int_fast16_t)(self->rc.x0 + 8), (int_fast16_t)(self->rc.y0 + 3),
		FONT_TINY, buf, TEXTSIZE_AUTO, COL_GREEN_BRIGHT);

	snprintf(buf, sizeof(buf), "%lu.%03lu.%03lu",
		(unsigned long)(freq_b / 1000000UL),
		(unsigned long)((freq_b / 1000UL) % 1000UL),
		(unsigned long)(freq_b % 1000UL));

	ui_draw_text_center(db, self->rc.x0 + 4, self->rc.y0 + 15, self->rc.x1 - 4, self->rc.y1 - 2, FONT_VFO_SUB, buf, COL_TEXT);
}

/* 5. Individual Radio Path Mode Tile (tag: 0 = Main Path, 1 = Sub Path) */
static void widget_draw_path_mode(const gxdrawb_t * db, const ui_widget_t * self)
{
	if (self->tag == 0)
	{
		/* TODO: replace with actual Main RX mode getter */
		ui_draw_tile_box(db, &self->rc, COL_TILE_BLUE, COL_BORDER_CYAN, "USB", "MODE", FONT_TILE_VAL, FONT_TINY, COL_WHITE, COL_BLUE_BRIGHT);
	}
	else
	{
		/* TODO: replace with actual Sub RX mode getter */
		ui_draw_tile_box(db, &self->rc, COL_TILE_GREEN, COL_BORDER_GREEN, "CW", "MODE", FONT_TILE_VAL, FONT_TINY, COL_WHITE, COL_GREEN_BRIGHT);
	}
}

/* 6. Parameter Matrix Tile (3x4 grid, tag selects parameter ID) */
static void widget_draw_param_tile(const gxdrawb_t * db, const ui_widget_t * self)
{
	char val_buf[16];
	const char * val_str = "---";
	COLORPIP_T bg = COL_TILE_BG;
	COLORPIP_T val_col = COL_WHITE;
	COLORPIP_T lbl_col = COL_BLUE_BRIGHT;

	switch (self->tag)
	{
	case 0:  val_str = "2.4k"; break; /* FIL1 */
	case 1:  val_str = "100W"; break; /* PWR */
	case 2:  val_str = "+150"; bg = COL_TILE_GREEN; val_col = COL_GREEN_BRIGHT; lbl_col = COL_WHITE; break; /* RIT */
	case 3:  val_str = "OFF";  val_col = COL_MUTED; break; /* XIT */
	case 4:  val_str = "50%";  break; /* AF */
	case 5:  val_str = "80%";  break; /* RF */
	case 6:  val_str = "10Hz"; break; /* STEP */
	case 7:  val_str = "LVL4"; bg = COL_TILE_BLUE; val_col = COL_BLUE_BRIGHT; lbl_col = COL_WHITE; break; /* NR */
	case 8:  val_str = "25dB"; break; /* SQL */
	case 9:  val_str = "35";   break; /* WPM */
	case 10: /* ANT1 + live SWR */
		{
			const uint_fast16_t swr_fs = (SWRMIN * 40 / 10) - SWRMIN;
			const float swr = (get_swr(swr_fs) + 10) / 10.0f;
			snprintf(val_buf, sizeof(val_buf), "1:%.1f", (double)swr);
			val_str = val_buf;
			val_col = COL_GREEN_BRIGHT;
		}
		break;
	case 11: val_str = "OFF";  val_col = COL_MUTED; break; /* APF */
	default: break;
	}

	ui_draw_tile_box(db, &self->rc, bg, COL_BORDER, val_str, self->label, FONT_TILE_LBL, FONT_TINY, val_col, lbl_col);
}

/* 7. Spectrum & Waterfall Dynamic Overlay */
static void widget_draw_spectrum(const gxdrawb_t * db, const ui_widget_t * self)
{
	const int_fast32_t center_x = (self->rc.x0 + self->rc.x1) / 2;
	colpip_fill_solid_roundrect(db, (int_fast16_t)(center_x - 24), SPEC_Y0 + 1, 48, SPEC_H - 2, 0, 120u, 0, 0, GX_BORDER_NONE, COL_PASSBAND);
	colpip_fill_solid_roundrect(db, (int_fast16_t)center_x, SPEC_Y0 + 1, 1, (uint_fast16_t)(WF_Y1 - SPEC_Y0 - 2), 0, 255u, 0, 0, GX_BORDER_NONE, COL_GREEN_BRIGHT);
	unifont_text(db, (int_fast16_t)(self->rc.x0 + 6), SPEC_Y0 + 3, FONT_TINY, "SPAN 100k  |  REF -10 dBm  |  10 dB/DIV", TEXTSIZE_AUTO, COL_BLUE_BRIGHT);
}

/* 8. Bottom Softkey Tile */
static void widget_draw_softkey(const gxdrawb_t * db, const ui_widget_t * self)
{
	const int is_active = (self->tag == 1); /* Example: MODE softkey highlighted */
	ui_draw_tile_box(
		db, &self->rc,
		is_active ? COL_TILE_BLUE : COL_TILE_BG,
		is_active ? COL_BORDER_CYAN : COL_BORDER,
		self->label, NULL,
		FONT_TILE_LBL, NULL,
		COL_WHITE, 0
	);
}

/* =========================================================================
 * Declarative Master UI Table (Flash .rodata)
 * ========================================================================= */
static const ui_widget_t g_ui_widgets[] =
{
	/* Multi-function analog meter (Cols 0..2, Rows 0..4) */
	{ RC_GRID(0, 2, 0, 4), widget_draw_meter,       NULL, NULL,    0 },

	/* Top status indicator row (Cols 3..11, Row 0) */
	{ RC_GRID(3, 3, 0, 0), widget_draw_status_pill, NULL, "RX A",  0 },
	{ RC_GRID(4, 4, 0, 0), widget_draw_status_pill, NULL, "PRE1",  1 },
	{ RC_GRID(5, 5, 0, 0), widget_draw_status_pill, NULL, "ATT 0", 2 },
	{ RC_GRID(6, 6, 0, 0), widget_draw_status_pill, NULL, "NB",    3 },
	{ RC_GRID(7, 7, 0, 0), widget_draw_status_pill, NULL, "NR",    4 },
	{ RC_GRID(8, 8, 0, 0), widget_draw_status_pill, NULL, "NOTCH", 5 },
	{ RC_GRID(9, 9, 0, 0), widget_draw_status_pill, NULL, "SPLIT", 6 },
	{ RC_GRID(10,10,0, 0), widget_draw_status_pill, NULL, "TUNER", 7 },
	{ RC_GRID(11,11,0, 0), widget_draw_status_pill, NULL, "UTC",   8 },

	/* Dual VFO frequency tiles (Cols 3..7) + individual Path Mode tiles (Col 8) */
	{ RC_GRID(3, 7, 1, 2), widget_draw_vfo_main,    NULL, "VFOA",  0 },
	{ RC_GRID(8, 8, 1, 2), widget_draw_path_mode,   NULL, "MODEA", 0 },
	{ RC_GRID(3, 7, 3, 4), widget_draw_vfo_sub,     NULL, "VFOB",  1 },
	{ RC_GRID(8, 8, 3, 4), widget_draw_path_mode,   NULL, "MODEB", 1 },

	/* 12-tile parameter matrix (Cols 9..11 x Rows 1..4) */
	{ RC_GRID(9,  9,  1, 1), widget_draw_param_tile, NULL, "FIL1", 0 },
	{ RC_GRID(10, 10, 1, 1), widget_draw_param_tile, NULL, "PWR",  1 },
	{ RC_GRID(11, 11, 1, 1), widget_draw_param_tile, NULL, "RIT",  2 },
	{ RC_GRID(9,  9,  2, 2), widget_draw_param_tile, NULL, "XIT",  3 },
	{ RC_GRID(10, 10, 2, 2), widget_draw_param_tile, NULL, "AF",   4 },
	{ RC_GRID(11, 11, 2, 2), widget_draw_param_tile, NULL, "RF",   5 },
	{ RC_GRID(9,  9,  3, 3), widget_draw_param_tile, NULL, "STEP", 6 },
	{ RC_GRID(10, 10, 3, 3), widget_draw_param_tile, NULL, "NR",   7 },
	{ RC_GRID(11, 11, 3, 3), widget_draw_param_tile, NULL, "SQL",  8 },
	{ RC_GRID(9,  9,  4, 4), widget_draw_param_tile, NULL, "WPM",  9 },
	{ RC_GRID(10, 10, 4, 4), widget_draw_param_tile, NULL, "ANT1", 10 },
	{ RC_GRID(11, 11, 4, 4), widget_draw_param_tile, NULL, "APF",  11 },

	/* Spectrum & Waterfall area */
	{ RC_SPEC(),             widget_draw_spectrum,   NULL, "SPEC", 0 },

	/* Bottom 12 softkeys (Cols 0..11) */
	{ RC_BOT(0),  widget_draw_softkey, NULL, "BAND",    0 },
	{ RC_BOT(1),  widget_draw_softkey, NULL, "MODE",    1 },
	{ RC_BOT(2),  widget_draw_softkey, NULL, "FILTER",  2 },
	{ RC_BOT(3),  widget_draw_softkey, NULL, "AGC",     3 },
	{ RC_BOT(4),  widget_draw_softkey, NULL, "PRE/ATT", 4 },
	{ RC_BOT(5),  widget_draw_softkey, NULL, "NB / NR", 5 },
	{ RC_BOT(6),  widget_draw_softkey, NULL, "NOTCH",   6 },
	{ RC_BOT(7),  widget_draw_softkey, NULL, "SPLIT",   7 },
	{ RC_BOT(8),  widget_draw_softkey, NULL, "VOX",     8 },
	{ RC_BOT(9),  widget_draw_softkey, NULL, "SPAN",    9 },
	{ RC_BOT(10), widget_draw_softkey, NULL, "REC",     10 },
	{ RC_BOT(11), widget_draw_softkey, NULL, "MENU",    11 }
};

enum { UI_WIDGET_COUNT = (int)(sizeof(g_ui_widgets) / sizeof(g_ui_widgets[0])) };

/* =========================================================================
 * 1. Static Background Initialization (Called Once)
 * ========================================================================= */
void display2_garmin_ui_init_bg(const gxdrawb_t * bg_db)
{
	if (bg_db == NULL || bg_db->buffer == NULL)
		return;

	colpip_fill_solid_roundrect(bg_db, 0, 0, UI_W, UI_H, 0.0f, 255u, 0.0f, 0, GX_BORDER_NONE, COL_BG);

	/* Analog meter static panel & scales */
	static const ui_rect32_t m_rc = RC_GRID(0, 2, 0, 4);
	colpip_fill_solid_roundrect(
		bg_db, (int_fast16_t)m_rc.x0, (int_fast16_t)m_rc.y0,
		(uint_fast16_t)ui_rect_width(&m_rc), (uint_fast16_t)ui_rect_height(&m_rc),
		2.0f, 255u, 1.0f, COL_BORDER, GX_BORDER_ALL, COL_PANEL_BG
	);

	static const analog_dial_t dial = { METER_PIVOT_CX, METER_PIVOT_CY };
	static const scale_sector_t meter_sectors[4] = {
		{ 235.0f, 238.5f, -26.0f,  0.0f, 0.0f, COL_GREEN_NEON,  0 },
		{ 235.0f, 238.5f,   0.0f, 26.0f, 0.0f, COL_BLUE_BRIGHT, 0 },
		{ 198.0f, 200.5f, -26.0f, 15.0f, 0.0f, COL_TEAL,        0 },
		{ 198.0f, 200.5f,  15.0f, 26.0f, 0.0f, COL_BLUE_SOFT,   0 }
	};
	static const scale_mark_t marks_low[] = {
		{ -26.0f, 5.0f, 1.4f, 11.0f, "1" },
		{ -17.3f, 5.0f, 1.4f, 11.0f, "3" },
		{  -8.6f, 5.0f, 1.4f, 11.0f, "5" },
		{   0.0f, 5.0f, 1.4f, 11.0f, "9" }
	};
	static const scale_custom_t scale_low = {
		239.0f, 0.0f, -26.0f, 0.0f, SCALE_TICK_OUTWARD,
		COL_WHITE, COL_WHITE, COL_WHITE, FONT_TINY,
		marks_low, (uint_fast16_t)(sizeof(marks_low) / sizeof(marks_low[0])),
		meter_sectors, (uint_fast16_t)(sizeof(meter_sectors) / sizeof(meter_sectors[0]))
	};
	analog_scale_draw_custom(bg_db, &dial, &scale_low);

	static const scale_mark_t marks_high[] = {
		{ 13.0f, 5.0f, 1.4f, 11.0f, "+20" },
		{ 26.0f, 5.0f, 1.4f, 11.0f, "+60" }
	};
	static const scale_custom_t scale_high = {
		239.0f, 0.0f, 0.0f, 26.0f, SCALE_TICK_OUTWARD,
		COL_BLUE_BRIGHT, COL_BLUE_BRIGHT, COL_BLUE_BRIGHT, FONT_TINY,
		marks_high, (uint_fast16_t)(sizeof(marks_high) / sizeof(marks_high[0])),
		NULL, 0u
	};
	analog_scale_draw_custom(bg_db, &dial, &scale_high);

	const int_fast32_t tape_y0 = m_rc.y1 - 21;
	const int_fast32_t col_w = ui_rect_width(&m_rc) / 3;
	colpip_fill_solid_roundrect(bg_db, (int_fast16_t)m_rc.x0, (int_fast16_t)tape_y0, (uint_fast16_t)ui_rect_width(&m_rc), 1, 0, 255u, 0, 0, GX_BORDER_NONE, COL_BORDER);
	colpip_fill_solid_roundrect(bg_db, (int_fast16_t)(m_rc.x0 + col_w), (int_fast16_t)tape_y0, 1, 21, 0, 255u, 0, 0, GX_BORDER_NONE, COL_BORDER);
	colpip_fill_solid_roundrect(bg_db, (int_fast16_t)(m_rc.x0 + 2 * col_w), (int_fast16_t)tape_y0, 1, 21, 0, 255u, 0, 0, GX_BORDER_NONE, COL_BORDER);
	unifont_text(bg_db, (int_fast16_t)(m_rc.x0 + 6), (int_fast16_t)(m_rc.y0 + 4), FONT_TINY, "S / PO / SWR", TEXTSIZE_AUTO, COL_BLUE_BRIGHT);

	/* Static VFO containers */
	static const ui_rect32_t vfo_a_rc = RC_GRID(3, 7, 1, 2);
	colpip_fill_solid_roundrect(
		bg_db, (int_fast16_t)vfo_a_rc.x0, (int_fast16_t)vfo_a_rc.y0,
		(uint_fast16_t)ui_rect_width(&vfo_a_rc), (uint_fast16_t)ui_rect_height(&vfo_a_rc),
		2.0f, 255u, 1.0f, COL_BORDER_CYAN, GX_BORDER_ALL, COL_VFO_BG
	);

	static const ui_rect32_t vfo_b_rc = RC_GRID(3, 7, 3, 4);
	colpip_fill_solid_roundrect(
		bg_db, (int_fast16_t)vfo_b_rc.x0, (int_fast16_t)vfo_b_rc.y0,
		(uint_fast16_t)ui_rect_width(&vfo_b_rc), (uint_fast16_t)ui_rect_height(&vfo_b_rc),
		2.0f, 255u, 1.0f, COL_BORDER, GX_BORDER_ALL, COL_PANEL_BG
	);

	/* Spectrum & Waterfall static frames + grid */
	const uint_fast16_t spec_w = (uint_fast16_t)(UI_W - 2 * UI_MARGIN);
	colpip_fill_solid_roundrect(bg_db, UI_MARGIN, SPEC_Y0, spec_w, SPEC_H, 0.0f, 255u, 1.0f, COL_BORDER, GX_BORDER_ALL, COL_SPEC_BG);

	for (int gx = 1; gx < 10; ++gx)
	{
		const int_fast16_t xx = (int_fast16_t)(UI_MARGIN + (spec_w * gx) / 10);
		colpip_fill_solid_roundrect(bg_db, xx, SPEC_Y0 + 1, 1, SPEC_H - 2, 0, 255u, 0, 0, GX_BORDER_NONE, COL_GRID);
	}
	for (int gy = 1; gy < 4; ++gy)
	{
		const int_fast16_t yy = (int_fast16_t)(SPEC_Y0 + (SPEC_H * gy) / 4);
		colpip_fill_solid_roundrect(bg_db, UI_MARGIN + 1, yy, spec_w - 2, 1, 0, 255u, 0, 0, GX_BORDER_NONE, COL_GRID);
	}

	colpip_fill_solid_roundrect(bg_db, UI_MARGIN, WF_Y0, spec_w, (uint_fast16_t)(WF_Y1 - WF_Y0), 0.0f, 255u, 1.0f, COL_BORDER, GX_BORDER_ALL, COL_BG);
}

/* =========================================================================
 * 2. Table-Driven Frame Render (Blit Background + Iterate g_ui_widgets)
 * ========================================================================= */
void display2_garmin_ui_draw(
	const gxdrawb_t * db,
	uint_fast8_t xgrid,
	uint_fast8_t ygrid,
	uint_fast8_t xspan,
	uint_fast8_t yspan,
	dctx_t * pctx
	)
{
	(void)xgrid;
	(void)ygrid;
	(void)xspan;
	(void)yspan;
	(void)pctx;

	static PACKEDCOLORPIP_T bg_fb[GXSIZE(UI_W, UI_H)];
	static gxdrawb_t bg_db;
	static uint8_t bg_initialized = 0;

	if (db == NULL || db->buffer == NULL)
		return;

	if (!bg_initialized)
	{
		gxdrawb_initialize(&bg_db, bg_fb, UI_W, UI_H);
		display2_garmin_ui_init_bg(&bg_db);
		dcache_clean(bg_db.cachebase, bg_db.cachesize);
		bg_initialized = 1;
	}

	colpip_bitblt(
		db->cachebase, db->cachesize,
		db, 0, 0,
		bg_db.cachebase, bg_db.cachesize,
		&bg_db, 0, 0,
		UI_W, UI_H,
		BITBLT_FLAG_NONE, 0
	);

	for (int i = 0; i < UI_WIDGET_COUNT; ++i)
	{
		const ui_widget_t * const w = &g_ui_widgets[i];
		if (w->draw != NULL)
			w->draw(db, w);
	}
}

/* =========================================================================
 * 3. Table-Driven Touch Hit-Test Dispatcher (int_fast32_t coordinates)
 * ========================================================================= */
int_fast32_t display2_garmin_ui_touch(int_fast32_t x, int_fast32_t y)
{
	for (int i = 0; i < UI_WIDGET_COUNT; ++i)
	{
		const ui_widget_t * const w = &g_ui_widgets[i];
		if (w->on_touch != NULL && ui_rect_contains(&w->rc, x, y))
		{
			w->on_touch(w);
			return 1;
		}
	}
	return 0;
}
