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

/* 0. Solid color rounded rectangle with optional border */
void colpip_fill_solid_roundrect(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,                   /* Corner radius in pixels (0 = sharp rectangle) */
	uint_fast8_t alpha,             /* Global layer opacity (0..255) */
	COLORPIP_T fill_color,          /* Interior fill color */
	float border_width,             /* Border thickness in pixels (<= 0 = no border) */
	COLORPIP_T border_color         /* Border color */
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
	float feather,                  /* Transition width from border inward in pixels */
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* GX_GRADIENT_H_INCLUDED */
