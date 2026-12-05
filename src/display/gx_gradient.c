#include "hardware.h"
#include "gx_gradient.h"
#include <math.h>

#ifdef WITHLTDCHW

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Map parameter t into [0.0 .. 1.0] according to spread mode */
static float gradient_apply_spread(float t, gx_gradient_spread_t spread)
{
	if (spread == GX_GRADIENT_PAD)
	{
		if (t <= 0.0f) return 0.0f;
		if (t >= 1.0f) return 1.0f;
		return t;
	}
	else if (spread == GX_GRADIENT_REPEAT)
	{
		t = t - floorf(t);
		return (t < 0.0f) ? (t + 1.0f) : t;
	}
	else /* GX_GRADIENT_REFLECT */
	{
		const float mod2 = fmodf(fabsf(t), 2.0f);
		return (mod2 > 1.0f) ? (2.0f - mod2) : mod2;
	}
}

/* Signed distance function (SDF) to rounded rectangle centered at (cx, cy) */
static inline float gradient_rounded_box_sdf(
	float px, float py,
	float cx, float cy,
	float half_w, float half_h,
	float r
	)
{
	const float qx = fabsf(px - cx) - (half_w - r);
	const float qy = fabsf(py - cy) - (half_h - r);
	const float ox = (qx > 0.0f) ? qx : 0.0f;
	const float oy = (qy > 0.0f) ? qy : 0.0f;
	const float inside = (qx > qy) ? qx : qy;
	return hypotf(ox, oy) + ((inside < 0.0f) ? inside : 0.0f) - r;
}

/* Extract alpha channel from COLORPIP_T */
static inline uint_fast8_t gradient_extract_color_alpha(COLORPIP_T c)
{
	return COLORPIP_A(c);
}

/* Sample interpolated color and combined alpha from gradient stops */
static COLORPIP_T gradient_sample_color(
	float t,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread,
	uint_fast16_t px,
	uint_fast16_t py,
	uint_fast8_t * out_stop_alpha
	)
{
	if (stop_count == 0)
	{
		*out_stop_alpha = 0;
		return 0;
	}

	if (stop_count == 1)
	{
		*out_stop_alpha = gradient_extract_color_alpha(stops[0].color);
		return stops[0].color;
	}

	t = gradient_apply_spread(t, spread);

	if (t <= stops[0].pos)
	{
		*out_stop_alpha = gradient_extract_color_alpha(stops[0].color);
		return stops[0].color;
	}

	if (t >= stops[stop_count - 1].pos)
	{
		*out_stop_alpha = gradient_extract_color_alpha(stops[stop_count - 1].color);
		return stops[stop_count - 1].color;
	}

	uint_fast8_t i = 0;
	while (i + 1 < stop_count - 1 && t > stops[i + 1].pos)
	{
		++i;
	}

	const float p0 = stops[i].pos;
	const float p1 = stops[i + 1].pos;
	const float span = p1 - p0;
	const float k = (span > 1e-6f) ? ((t - p0) / span) : 0.0f;

	const COLORPIP_T c0 = stops[i].color;
	const COLORPIP_T c1 = stops[i + 1].color;

	const int r0 = COLORPIP_R(c0), g0 = COLORPIP_G(c0), b0 = COLORPIP_B(c0);
	const int r1 = COLORPIP_R(c1), g1 = COLORPIP_G(c1), b1 = COLORPIP_B(c1);

	float rf = (float)r0 + (float)(r1 - r0) * k;
	float gf = (float)g0 + (float)(g1 - g0) * k;
	float bf = (float)b0 + (float)(b1 - b0) * k;

#if LCDMODE_RGB565
	/* 2x2 Bayer ordered dithering matrix to eliminate 16-bit color banding */
	static const float bayer2x2[2][2] = {
		{ -0.375f,  0.125f },
		{  0.375f, -0.125f }
	};
	const float dither = bayer2x2[py & 1u][px & 1u];
	rf += dither * 8.0f;
	gf += dither * 4.0f;
	bf += dither * 8.0f;
#else
	(void)px;
	(void)py;
#endif

	int r = (int)(rf + 0.5f);
	int g = (int)(gf + 0.5f);
	int b = (int)(bf + 0.5f);

	if (r < 0) r = 0; else if (r > 255) r = 255;
	if (g < 0) g = 0; else if (g > 255) g = 255;
	if (b < 0) b = 0; else if (b > 255) b = 255;

#if LCDMODE_ARGB8888 || LCDMODE_BGRA8888
	const int a0 = COLORPIP_A(c0), a1 = COLORPIP_A(c1);
	int a = (int)((float)a0 + (float)(a1 - a0) * k + 0.5f);
	if (a < 0) a = 0; else if (a > 255) a = 255;
	*out_stop_alpha = (uint_fast8_t)a;
	return TFTALPHA(255u, TFTRGB((uint8_t)r, (uint8_t)g, (uint8_t)b));
#else
	*out_stop_alpha = 255u;
	return TFTRGB((uint8_t)r, (uint8_t)g, (uint8_t)b);
#endif
}

/* Clip destination rectangle to target gxdrawb_t bounds */
static int gradient_clip_rect(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	int_fast16_t * x0, int_fast16_t * y0,
	int_fast16_t * x1, int_fast16_t * y1
	)
{
	if (db == NULL || db->buffer == NULL || w == 0 || h == 0)
		return 0;

	*x0 = (x < 0) ? 0 : x;
	*y0 = (y < 0) ? 0 : y;
	*x1 = x + (int_fast16_t)w;
	*y1 = y + (int_fast16_t)h;

	if (*x1 > (int_fast16_t)db->dx) *x1 = (int_fast16_t)db->dx;
	if (*y1 > (int_fast16_t)db->dy) *y1 = (int_fast16_t)db->dy;

	return (*x0 < *x1 && *y0 < *y1);
}

/* Clamp corner radius to half of minimum box dimension */
static inline float gradient_clamp_radius(float radius, uint_fast16_t w, uint_fast16_t h)
{
	if (radius <= 0.0f)
		return 0.0f;
	const float max_r = 0.5f * (float)((w < h) ? w : h);
	return (radius > max_r) ? max_r : radius;
}

/* Clamp border width so it does not exceed half of minimum box dimension */
static inline float gradient_clamp_border(float border_width, uint_fast16_t w, uint_fast16_t h)
{
	if (border_width <= 0.0f)
		return 0.0f;
	const float max_b = 0.5f * (float)((w < h) ? w : h);
	return (border_width > max_b) ? max_b : border_width;
}

/* Blend fill color and border color with subpixel AA using SDF */
static inline void gradient_draw_pixel_with_border(
	PACKEDCOLORPIP_T * dst,
	float fpx, float fpy,
	float box_cx, float box_cy,
	float half_w, float half_h,
	float r,
	uint_fast8_t global_alpha,
	COLORPIP_T fill_col,
	uint_fast8_t fill_alpha,
	float border_w,
	COLORPIP_T border_col,
	uint_fast8_t border_alpha
	)
{
	/* Fast path: sharp rectangle with no border */
	if (r <= 0.0f && border_w <= 0.0f)
	{
		const uint_fast16_t a = ((uint_fast16_t)global_alpha * (uint_fast16_t)fill_alpha + 127u) / 255u;
		if (a > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (uint_fast8_t)a);
		}
		return;
	}

	const float sdf = gradient_rounded_box_sdf(fpx, fpy, box_cx, box_cy, half_w, half_h, r);

	/* Outside outer boundary */
	if (sdf >= 0.5f)
		return;

	/* Outer edge subpixel coverage [0.0 .. 1.0] */
	const float outer_cov = (sdf > -0.5f) ? (0.5f - sdf) : 1.0f;

	/* Case 1: No border */
	if (border_w <= 0.0f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * (uint_fast16_t)fill_alpha + 127u) / 255u;
		if (outer_cov < 1.0f)
		{
			combined = (uint_fast16_t)((float)combined * outer_cov + 0.5f);
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
		}
		return;
	}

	/* Case 2: Deep inside fill area (before inner border edge AA zone) */
	const float inner_sdf = sdf + border_w;
	if (inner_sdf <= -0.5f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * (uint_fast16_t)fill_alpha + 127u) / 255u;
		if (outer_cov < 1.0f)
		{
			combined = (uint_fast16_t)((float)combined * outer_cov + 0.5f);
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
		}
		return;
	}

	/* Case 3: Pure border area (after inner border edge AA zone) */
	if (inner_sdf >= 0.5f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * (uint_fast16_t)border_alpha + 127u) / 255u;
		if (outer_cov < 1.0f)
		{
			combined = (uint_fast16_t)((float)combined * outer_cov + 0.5f);
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, border_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
		}
		return;
	}

	/* Case 4: Anti-aliased transition zone between fill and border (-0.5 < inner_sdf < 0.5) */
	const float border_mix = inner_sdf + 0.5f; /* 0.0 = pure fill, 1.0 = pure border */
	const float fill_mix = 1.0f - border_mix;

	const float a_fill = (float)fill_alpha * fill_mix;
	const float a_bord = (float)border_alpha * border_mix;
	const float a_sum = a_fill + a_bord;

	if (a_sum <= 1e-4f)
		return;

	const float inv_a = 1.0f / a_sum;
	const float rf = ((float)COLORPIP_R(fill_col) * a_fill + (float)COLORPIP_R(border_col) * a_bord) * inv_a;
	const float gf = ((float)COLORPIP_G(fill_col) * a_fill + (float)COLORPIP_G(border_col) * a_bord) * inv_a;
	const float bf = ((float)COLORPIP_B(fill_col) * a_fill + (float)COLORPIP_B(border_col) * a_bord) * inv_a;

	int ri = (int)(rf + 0.5f);
	int gi = (int)(gf + 0.5f);
	int bi = (int)(bf + 0.5f);
	if (ri > 255) ri = 255;
	if (gi > 255) gi = 255;
	if (bi > 255) bi = 255;

#if LCDMODE_ARGB8888 || LCDMODE_BGRA8888
	const COLORPIP_T mixed_col = TFTALPHA(255u, TFTRGB((uint8_t)ri, (uint8_t)gi, (uint8_t)bi));
#else
	const COLORPIP_T mixed_col = TFTRGB((uint8_t)ri, (uint8_t)gi, (uint8_t)bi);
#endif

	uint_fast16_t combined = (uint_fast16_t)(((float)global_alpha * a_sum * outer_cov) / 255.0f + 0.5f);
	if (combined > 0)
	{
		colpip_blend_pixel_unchecked(dst, mixed_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
	}
}

/* =========================================================================
 * 0. SOLID COLOR ROUNDED RECTANGLE WITH OPTIONAL BORDER
 * ========================================================================= */
void colpip_fill_solid_roundrect(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,
	uint_fast8_t alpha,
	COLORPIP_T fill_color,
	float border_width,
	COLORPIP_T border_color
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1))
		return;

	const float half_w = (float)w * 0.5f;
	const float half_h = (float)h * 0.5f;
	const float box_cx = (float)x + half_w;
	const float box_cy = (float)y + half_h;
	const float r = gradient_clamp_radius(radius, w, h);
	const float bw = gradient_clamp_border(border_width, w, h);

	const uint_fast8_t fill_alpha = gradient_extract_color_alpha(fill_color);
	const uint_fast8_t border_alpha = gradient_extract_color_alpha(border_color);

	if (fill_alpha == 0 && (bw <= 0.0f || border_alpha == 0))
		return;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = (float)py + 0.5f;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = (float)px + 0.5f;
			gradient_draw_pixel_with_border(
				row, fpx, fpy, box_cx, box_cy, half_w, half_h, r,
				alpha, fill_color, fill_alpha, bw, border_color, border_alpha
				);
			++row;
		}
	}
}

/* =========================================================================
 * 1. LINEAR GRADIENT (CSS linear-gradient)
 * ========================================================================= */
void colpip_fill_linear_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,
	uint_fast8_t alpha,
	float border_width,
	COLORPIP_T border_color,
	float angle_deg,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1) || stops == NULL || stop_count == 0)
		return;

	const float rad = angle_deg * (float)(M_PI / 180.0);
	const float dir_x = sinf(rad);
	const float dir_y = -cosf(rad);

	const float grad_len = fabsf((float)w * dir_x) + fabsf((float)h * dir_y);
	if (grad_len < 1e-5f)
		return;

	const float inv_len = 1.0f / grad_len;
	const float half_w = (float)w * 0.5f;
	const float half_h = (float)h * 0.5f;
	const float box_cx = (float)x + half_w;
	const float box_cy = (float)y + half_h;
	const float r = gradient_clamp_radius(radius, w, h);
	const float bw = gradient_clamp_border(border_width, w, h);
	const uint_fast8_t border_alpha = gradient_extract_color_alpha(border_color);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = (float)py + 0.5f;
		const float dy = fpy - box_cy;

		float t = (((float)x0 + 0.5f - box_cx) * dir_x + dy * dir_y) * inv_len + 0.5f;
		const float dt = dir_x * inv_len;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = (float)px + 0.5f;
			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, box_cx, box_cy, half_w, half_h, r,
				alpha, col, stop_alpha, bw, border_color, border_alpha
				);
			++row;
			t += dt;
		}
	}
}

/* =========================================================================
 * 2. RADIAL GRADIENT (CSS radial-gradient)
 * ========================================================================= */
void colpip_fill_radial_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,
	uint_fast8_t alpha,
	float border_width,
	COLORPIP_T border_color,
	float cx, float cy,
	float rx, float ry,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1) || stops == NULL || stop_count == 0)
		return;

	if (rx < 1e-5f || ry < 1e-5f)
		return;

	const float inv_rx = 1.0f / rx;
	const float inv_ry = 1.0f / ry;
	const float half_w = (float)w * 0.5f;
	const float half_h = (float)h * 0.5f;
	const float box_cx = (float)x + half_w;
	const float box_cy = (float)y + half_h;
	const float r = gradient_clamp_radius(radius, w, h);
	const float bw = gradient_clamp_border(border_width, w, h);
	const uint_fast8_t border_alpha = gradient_extract_color_alpha(border_color);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = (float)py + 0.5f;
		const float ny = (fpy - cy) * inv_ry;
		const float ny2 = ny * ny;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = (float)px + 0.5f;
			const float nx = (fpx - cx) * inv_rx;
			const float t = sqrtf(nx * nx + ny2);

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, box_cx, box_cy, half_w, half_h, r,
				alpha, col, stop_alpha, bw, border_color, border_alpha
				);
			++row;
		}
	}
}

/* =========================================================================
 * 3. CONIC GRADIENT (CSS conic-gradient)
 * ========================================================================= */
void colpip_fill_conic_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,
	uint_fast8_t alpha,
	float border_width,
	COLORPIP_T border_color,
	float cx, float cy,
	float start_angle_deg,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1) || stops == NULL || stop_count == 0)
		return;

	const float inv_2pi = 1.0f / (float)(2.0 * M_PI);
	const float offset = start_angle_deg / 360.0f;
	const float half_w = (float)w * 0.5f;
	const float half_h = (float)h * 0.5f;
	const float box_cx = (float)x + half_w;
	const float box_cy = (float)y + half_h;
	const float r = gradient_clamp_radius(radius, w, h);
	const float bw = gradient_clamp_border(border_width, w, h);
	const uint_fast8_t border_alpha = gradient_extract_color_alpha(border_color);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = (float)py + 0.5f;
		const float dy = fpy - cy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = (float)px + 0.5f;
			const float dx = fpx - cx;

			float angle = atan2f(dx, -dy) * inv_2pi;
			if (angle < 0.0f)
				angle += 1.0f;

			const float t = angle - offset;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, box_cx, box_cy, half_w, half_h, r,
				alpha, col, stop_alpha, bw, border_color, border_alpha
				);
			++row;
		}
	}
}

/* =========================================================================
 * 4. BOX / RECTANGULAR GRADIENT (center-to-edge fill)
 * ========================================================================= */
void colpip_fill_box_gradient(
	const gxdrawb_t * db,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,
	uint_fast8_t alpha,
	float border_width,
	COLORPIP_T border_color,
	float feather,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1) || stops == NULL || stop_count == 0)
		return;

	const float half_w = (float)w * 0.5f;
	const float half_h = (float)h * 0.5f;
	const float box_cx = (float)x + half_w;
	const float box_cy = (float)y + half_h;
	const float r = gradient_clamp_radius(radius, w, h);
	const float bw = gradient_clamp_border(border_width, w, h);
	const uint_fast8_t border_alpha = gradient_extract_color_alpha(border_color);

	const float fx = (feather > 0.0f && feather < half_w) ? feather : half_w;
	const float fy = (feather > 0.0f && feather < half_h) ? feather : half_h;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = (float)py + 0.5f;
		const float dist_y = fabsf(fpy - box_cy);
		const float ty = (dist_y - (half_h - fy)) / fy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = (float)px + 0.5f;
			const float dist_x = fabsf(fpx - box_cx);
			const float tx = (dist_x - (half_w - fx)) / fx;
			const float t = (tx > ty) ? tx : ty;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, box_cx, box_cy, half_w, half_h, r,
				alpha, col, stop_alpha, bw, border_color, border_alpha
				);
			++row;
		}
	}
}

#endif
