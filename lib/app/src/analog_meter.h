#ifndef ANALOG_METER_H_INCLUDED
#define ANALOG_METER_H_INCLUDED

#include "src/display/display.h"
#include "fontsys.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Direction of radial tick marks relative to scale arc */
typedef enum scale_tick_dir_tag
{
	SCALE_TICK_INWARD  = 0, /* Ticks extend inward toward pivot axis */
	SCALE_TICK_OUTWARD = 1, /* Ticks extend outward away from pivot axis */
	SCALE_TICK_CENTER  = 2  /* Ticks straddle the arc symmetrically */
} scale_tick_dir_t;

/* Dial pivot geometry */
typedef struct analog_dial_tag
{
	float cx;               /* X-coordinate of pivot axis (can be outside buffer) */
	float cy;               /* Y-coordinate of pivot axis (can be outside buffer) */
} analog_dial_t;

/* Colored arc sector with optional border */
typedef struct scale_sector_tag
{
	float r_inner;          /* Inner radius of sector band in pixels */
	float r_outer;          /* Outer radius of sector band in pixels */
	float start_deg;        /* Start angle in degrees (0 deg = top, CW positive) */
	float end_deg;          /* End angle in degrees */
	float border_width;     /* Border thickness in pixels (0.0f = no border) */
	COLORPIP_T fill_color;  /* Interior fill color */
	COLORPIP_T border_color;/* Outline color */
} scale_sector_t;

/* Single mark entry for non-linear / tabulated scales */
typedef struct scale_mark_tag
{
	float angle_deg;        /* Angular position in degrees */
	float tick_len;         /* Radial length of tick mark in pixels (0 = no tick) */
	float tick_width;       /* Thickness of tick mark in pixels */
	float label_offset;     /* Radial distance from arc_radius to label center (signed) */
	const char * label;     /* Tangential text label (NULL or "" = no label) */
} scale_mark_t;

/* Tabulated / non-linear scale configuration */
typedef struct scale_custom_tag
{
	float arc_radius;               /* Radius of main scale arc in pixels */
	float arc_width;                /* Thickness of main scale arc (0.0f = no arc) */
	float start_deg;                /* Arc start angle in degrees */
	float end_deg;                  /* Arc end angle in degrees */
	scale_tick_dir_t tick_dir;      /* Radial direction of tick marks */
	COLORPIP_T arc_color;           /* Color of main scale arc */
	COLORPIP_T tick_color;          /* Color of tick marks */
	COLORPIP_T label_color;         /* Color of tangential text labels */
	const unifont_t * font;         /* Font descriptor from fontsys.h */
	const scale_mark_t * marks;     /* Array of custom marks */
	uint_fast16_t mark_count;       /* Number of elements in marks array */
	const scale_sector_t * sectors; /* Optional array of colored sectors (NULL if none) */
	uint_fast8_t sector_count;      /* Number of elements in sectors array */
} scale_custom_t;

/* Uniform / linear scale configuration */
typedef struct scale_regular_tag
{
	float arc_radius;               /* Radius of main scale arc in pixels */
	float arc_width;                /* Thickness of main scale arc (0.0f = no arc) */
	float start_deg;                /* Start angle in degrees */
	float end_deg;                  /* End angle in degrees */
	uint_fast16_t divisions;        /* Total number of minor subdivisions */
	uint_fast8_t major_step;        /* Every N-th tick is major (0 = all minor) */
	float minor_tick_len;           /* Length of minor tick marks in pixels */
	float minor_tick_width;         /* Thickness of minor tick marks in pixels */
	float major_tick_len;           /* Length of major tick marks in pixels */
	float major_tick_width;         /* Thickness of major tick marks in pixels */
	float label_offset;             /* Radial offset from arc_radius to label center */
	float val_start;                /* Numeric value at start_deg */
	float val_step;                 /* Numeric increment per major division */
	const char * fmt;               /* printf format string for numeric labels (NULL = none) */
	scale_tick_dir_t tick_dir;      /* Radial direction of tick marks */
	COLORPIP_T arc_color;           /* Color of main scale arc */
	COLORPIP_T tick_color;          /* Color of tick marks */
	COLORPIP_T label_color;         /* Color of tangential text labels */
	const unifont_t * font;         /* Font descriptor from fontsys.h */
	const scale_sector_t * sectors; /* Optional array of colored sectors */
	uint_fast8_t sector_count;      /* Number of elements in sectors array */
} scale_regular_t;

/* Bounding rectangle for fast background restoration */
typedef struct needle_dirty_rect_tag
{
	int_fast16_t x;
	int_fast16_t y;
	uint_fast16_t w;
	uint_fast16_t h;
	uint_fast8_t valid;             /* 1 = valid region inside raster bounds */
} needle_dirty_rect_t;

/* 1. Linear needle configuration */
typedef struct analog_needle_cfg_tag
{
	float cx;                       /* X-coordinate of pivot axis */
	float cy;                       /* Y-coordinate of pivot axis */
	float r_start;                  /* Inner start radius of needle */
	float r_end;                    /* Outer tip radius of needle */
	float thickness;                /* Line thickness in pixels */
	COLORPIP_T color;               /* Needle color */
} analog_needle_cfg_t;

/* 2. Radial diamond marker configuration */
typedef struct analog_diamond_cfg_tag
{
	float cx;                       /* X-coordinate of pivot axis */
	float cy;                       /* Y-coordinate of pivot axis */
	float r_inner;                  /* Inner vertex radius */
	float r_outer;                  /* Outer vertex radius */
	float half_width;               /* Half-width at diamond equator in pixels */
	float border_width;             /* Optional outline thickness in pixels (0 = none) */
	COLORPIP_T fill_color;          /* Interior fill color */
	COLORPIP_T border_color;        /* Outline color */
} analog_diamond_cfg_t;

/* 3. Radial triangle marker configuration */
typedef struct analog_triangle_cfg_tag
{
	float cx;                       /* X-coordinate of pivot axis */
	float cy;                       /* Y-coordinate of pivot axis */
	float r_base;                   /* Radius of triangle base edge */
	float r_tip;                    /* Radius of triangle apex (tip) */
	float half_width;               /* Half-width of triangle base in pixels */
	float border_width;             /* Optional outline thickness in pixels (0 = none) */
	COLORPIP_T fill_color;          /* Interior fill color */
	COLORPIP_T border_color;        /* Outline color */
} analog_triangle_cfg_t;

/* Scale rendering primitives */
void analog_scale_draw_arc(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	float radius,
	float width,
	float start_deg,
	float end_deg,
	COLORPIP_T color
	);

void analog_scale_draw_sector(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	const scale_sector_t * sector
	);

void analog_scale_draw_tick(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	float arc_radius,
	float angle_deg,
	float length,
	float width,
	scale_tick_dir_t dir,
	COLORPIP_T color
	);

void analog_scale_draw_label(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	float radius,
	float angle_deg,
	const char * text,
	const unifont_t * font,
	COLORPIP_T color
	);

void analog_scale_draw_custom(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	const scale_custom_t * cfg
	);

void analog_scale_draw_regular(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	const scale_regular_t * cfg
	);

/* Needle & marker rendering functions */
void analog_needle_draw_line(
	const gxdrawb_t * db,
	const analog_needle_cfg_t * cfg,
	float angle_deg,
	needle_dirty_rect_t * out_dirty
	);

void analog_needle_draw_diamond(
	const gxdrawb_t * db,
	const analog_diamond_cfg_t * cfg,
	float angle_deg,
	needle_dirty_rect_t * out_dirty
	);

void analog_needle_draw_triangle(
	const gxdrawb_t * db,
	const analog_triangle_cfg_t * cfg,
	float angle_deg,
	needle_dirty_rect_t * out_dirty
	);

void analog_needle_restore_bg(
	const gxdrawb_t * dst_db,
	const gxdrawb_t * bg_db,
	const needle_dirty_rect_t * dirty
	);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* ANALOG_METER_H_INCLUDED */
