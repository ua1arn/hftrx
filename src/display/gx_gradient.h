#ifndef GX_GRADIENT_H_INCLUDED
#define GX_GRADIENT_H_INCLUDED

#include "display.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Gradient color stop (analogous to CSS color-stop: color + offset 0.0..1.0) */
typedef struct gx_gradient_stop_tag
{
	float pos;          /* Normalized offset from 0.0f (0%) to 1.0f (100%) */
	COLORPIP_T color;   /* Color in native display format (TFTRGB / TFTALPHA) */
} gx_gradient_stop_t;

/* Spread behavior outside [0.0 .. 1.0] range */
typedef enum gx_gradient_spread_tag
{
	GX_GRADIENT_PAD,    /* Clamp edge colors beyond 0.0 and 1.0 */
	GX_GRADIENT_REPEAT, /* Repeat pattern (analogous to CSS repeating-*-gradient) */
	GX_GRADIENT_REFLECT /* Mirror pattern back and forth (ping-pong) */
} gx_gradient_spread_t;

/* Border side bitmask */
typedef enum gx_border_mask_tag
{
	GX_BORDER_NONE   = 0x00,
	GX_BORDER_UP     = 0x01,
	GX_BORDER_RIGHT  = 0x02,
	GX_BORDER_BOTTOM = 0x04,
	GX_BORDER_LEFT   = 0x08,
	GX_BORDER_ALL    = (GX_BORDER_UP | GX_BORDER_RIGHT | GX_BORDER_BOTTOM | GX_BORDER_LEFT)
} gx_border_mask_t;

/* 0. Solid color rounded rectangle with optional border */
void colpip_fill_solid_roundrect(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,                   /* Corner radius in pixels (0 = sharp rectangle) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color,        /* Border color */
	uint_fast8_t border_mask,       /* Bitmask of gx_border_mask_t sides */
	COLORPIP_T fill_color           /* Interior fill color */
	);

/* 1. Linear gradient (analogous to CSS linear-gradient(angle, stops...)) */
void colpip_fill_linear_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,                   /* Corner radius in pixels (0 = sharp rectangle) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color,        /* Border color */
	uint_fast8_t border_mask,       /* Bitmask of gx_border_mask_t sides */
	float angle_deg,                /* CSS angle: 0 deg = bottom-to-top, 90 deg = left-to-right */
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	);

/* 2. Radial gradient (analogous to CSS radial-gradient(ellipse at cx cy, stops...)) */
void colpip_fill_radial_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,                   /* Corner radius in pixels (0 = sharp rectangle) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color,        /* Border color */
	uint_fast8_t border_mask,       /* Bitmask of gx_border_mask_t sides */
	float cx, float cy,             /* Center of ellipse in target buffer coordinates */
	float rx, float ry,             /* Semi-axes of ellipse (rx == ry for circle) */
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	);

/* 3. Conic gradient (analogous to CSS conic-gradient(from start_angle at cx cy, stops...)) */
void colpip_fill_conic_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,                   /* Corner radius in pixels (0 = sharp rectangle) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color,        /* Border color */
	uint_fast8_t border_mask,       /* Bitmask of gx_border_mask_t sides */
	float cx, float cy,             /* Center of rotation in target buffer coordinates */
	float start_angle_deg,          /* Starting angle (0 deg = top / 12 o'clock, CW positive) */
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	);

/* 4. Box / rectangular gradient (center-to-edge vignette or beveled frame fill) */
void colpip_fill_box_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,                   /* Corner radius in pixels (0 = sharp rectangle) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color,        /* Border color */
	uint_fast8_t border_mask,       /* Bitmask of gx_border_mask_t sides */
	float feather,                  /* Transition width from border inward in pixels */
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	);

/* 5. Sector arc / gauge bar with angular gradient, optional round caps and border */
void colpip_fill_arc_gradient(
	const gxdrawb_t * db,
	float cx, float cy,             /* Center of arc in target buffer coordinates */
	float r_outer,                  /* Outer radius in pixels */
	float r_inner,                  /* Inner radius in pixels (0 = filled pie sector) */
	float start_angle_deg,          /* Start angle (0 deg = top / 12 o'clock, CW positive) */
	float sweep_angle_deg,          /* Angular span in degrees (-360..360, positive = CW) */
	uint_fast8_t round_caps,        /* 1 = rounded semicircular ends, 0 = flat radial ends */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color,        /* Border color */
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	);

/* 6. Radial scale ticks with optional major tick emphasis */
void colpip_draw_radial_ticks(
	const gxdrawb_t * db,
	float cx, float cy,             /* Center of scale in target buffer coordinates */
	float r_outer,                  /* Outer radius of ticks */
	float r_inner,                  /* Inner radius of minor ticks */
	float start_angle_deg,          /* Start angle (0 deg = top / 12 o'clock, CW positive) */
	float sweep_angle_deg,          /* Angular span in degrees */
	uint_fast16_t tick_count,       /* Total number of ticks (>= 2 for full span) */
	float thickness,                /* Thickness of minor ticks in pixels */
	COLORPIP_T color,               /* Color of minor ticks */
	uint_fast8_t round_caps,        /* 1 = rounded tick ends, 0 = flat tick ends */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	uint_fast16_t major_step,       /* Emphasize every N-th tick (0 = all ticks equal) */
	float major_length_add,         /* Extra inward length for major ticks in pixels */
	float major_thickness_add,      /* Extra thickness for major ticks in pixels */
	COLORPIP_T major_color          /* Color of major ticks */
	);

/* 7. Tapered analog gauge needle with counterweight tail, hub and optional border */
void colpip_draw_gauge_needle(
	const gxdrawb_t * db,
	float cx, float cy,             /* Pivot center in target buffer coordinates */
	float angle_deg,                /* Pointer angle (0 deg = top / 12 o'clock, CW positive) */
	float length_tip,               /* Distance from pivot to pointer tip */
	float length_tail,              /* Distance from pivot to counterweight tail */
	float width_pivot,              /* Total width at pivot base in pixels */
	float width_tip,                /* Total width at pointer tip in pixels */
	float pivot_radius,             /* Radius of central hub circle (0 = none) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	float border_width,             /* Outline thickness in pixels (<= 0 = no outline) */
	COLORPIP_T border_color,        /* Outline color */
	COLORPIP_T fill_color           /* Needle body color */
	);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* GX_GRADIENT_H_INCLUDED */
