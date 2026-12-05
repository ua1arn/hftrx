#include "hardware.h"
#include "gx_gradient.h"
#include <math.h>

#ifdef WITHLTDCHW

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Precomputed geometry for outer box and inner border-inset box */
typedef struct gx_border_ctx_tag
{
	float box_cx;
	float box_cy;
	float half_w;
	float half_h;
	float r;

	float in_cx;
	float in_cy;
	float in_half_w;
	float in_half_h;
	float in_rx;
	float in_ry;

	float bw;
	COLORPIP_T border_col;
	uint_fast8_t border_alpha;
	uint_fast8_t has_border;
} gx_border_ctx_t;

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

/* Clamp corner radius to half of minimum box dimension */
static inline float gradient_clamp_radius(float radius, uint_fast16_t w, uint_fast16_t h)
{
	if (radius <= 0.0f)
		return 0.0f;
	const float max_r = 0.5f * ((w < h) ? w : h);
	return (radius > max_r) ? max_r : radius;
}

/* Initialize outer and masked inner border geometry */
static void gradient_init_border_ctx(
	gx_border_ctx_t * ctx,
	int_fast16_t x, int_fast16_t y,
	uint_fast16_t w, uint_fast16_t h,
	float radius,
	float border_width,
	COLORPIP_T border_color,
	uint_fast8_t border_mask
	)
{
	ctx->half_w = w * 0.5f;
	ctx->half_h = h * 0.5f;
	ctx->box_cx = x + ctx->half_w;
	ctx->box_cy = y + ctx->half_h;
	ctx->r = gradient_clamp_radius(radius, w, h);

	const uint_fast8_t mask = border_mask & GX_BORDER_ALL;
	ctx->border_col = border_color;
	ctx->border_alpha = COLORPIP_A(border_color);

	if (border_width <= 0.0f || mask == 0)
	{
		ctx->bw = 0.0f;
		ctx->has_border = 0;
		ctx->in_cx = ctx->box_cx;
		ctx->in_cy = ctx->box_cy;
		ctx->in_half_w = ctx->half_w;
		ctx->in_half_h = ctx->half_h;
		ctx->in_rx = ctx->r;
		ctx->in_ry = ctx->r;
		return;
	}

	const float b_left   = (mask & GX_BORDER_LEFT)   ? border_width : 0.0f;
	const float b_right  = (mask & GX_BORDER_RIGHT)  ? border_width : 0.0f;
	const float b_top    = (mask & GX_BORDER_UP)     ? border_width : 0.0f;
	const float b_bottom = (mask & GX_BORDER_BOTTOM) ? border_width : 0.0f;

	float in_x0 = x + b_left;
	float in_x1 = x + w - b_right;
	float in_y0 = y + b_top;
	float in_y1 = y + h - b_bottom;

	if (in_x0 > in_x1)
	{
		const float mid_x = 0.5f * (in_x0 + in_x1);
		in_x0 = mid_x;
		in_x1 = mid_x;
	}
	if (in_y0 > in_y1)
	{
		const float mid_y = 0.5f * (in_y0 + in_y1);
		in_y0 = mid_y;
		in_y1 = mid_y;
	}

	ctx->bw = border_width;
	ctx->has_border = 1;
	ctx->in_cx = 0.5f * (in_x0 + in_x1);
	ctx->in_cy = 0.5f * (in_y0 + in_y1);
	ctx->in_half_w = 0.5f * (in_x1 - in_x0);
	ctx->in_half_h = 0.5f * (in_y1 - in_y0);

	/* Inner corner radius adapts smoothly if adjacent borders are omitted */
	const float avg_bx = 0.5f * (b_left + b_right);
	const float avg_by = 0.5f * (b_top + b_bottom);
	float rx = ctx->r - avg_bx;
	float ry = ctx->r - avg_by;

	if (rx < 0.0f) rx = 0.0f;
	if (ry < 0.0f) ry = 0.0f;
	if (rx > ctx->in_half_w) rx = ctx->in_half_w;
	if (ry > ctx->in_half_h) ry = ctx->in_half_h;

	ctx->in_rx = rx;
	ctx->in_ry = ry;
}

/* Signed distance to inner fill region (supports asymmetric border mask) */
static inline float gradient_inner_box_sdf(float px, float py, const gx_border_ctx_t * ctx)
{
	if (ctx->in_rx == ctx->in_ry)
	{
		return gradient_rounded_box_sdf(
			px, py,
			ctx->in_cx, ctx->in_cy,
			ctx->in_half_w, ctx->in_half_h,
			ctx->in_rx
			);
	}

	/* Elliptical corner approximation when horizontal and vertical border insets differ */
	const float qx = fabsf(px - ctx->in_cx) - (ctx->in_half_w - ctx->in_rx);
	const float qy = fabsf(py - ctx->in_cy) - (ctx->in_half_h - ctx->in_ry);
	if (qx > 0.0f && qy > 0.0f && ctx->in_rx > 1e-4f && ctx->in_ry > 1e-4f)
	{
		const float nx = qx / ctx->in_rx;
		const float ny = qy / ctx->in_ry;
		const float d = hypotf(nx, ny);
		const float scale = (d > 1e-5f) ? (hypotf(qx, qy) / d) : (0.5f * (ctx->in_rx + ctx->in_ry));
		return (d - 1.0f) * scale;
	}

	const float ox = (qx > 0.0f) ? qx : 0.0f;
	const float oy = (qy > 0.0f) ? qy : 0.0f;
	const float inside = (qx > qy) ? qx : qy;
	return hypotf(ox, oy) + ((inside < 0.0f) ? inside : 0.0f);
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
		*out_stop_alpha = COLORPIP_A(stops[0].color);
		return stops[0].color;
	}

	t = gradient_apply_spread(t, spread);

	if (t <= stops[0].pos)
	{
		*out_stop_alpha = COLORPIP_A(stops[0].color);
		return stops[0].color;
	}

	if (t >= stops[stop_count - 1].pos)
	{
		*out_stop_alpha = COLORPIP_A(stops[stop_count - 1].color);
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

	float rf = r0 + (r1 - r0) * k;
	float gf = g0 + (g1 - g0) * k;
	float bf = b0 + (b1 - b0) * k;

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

	const int a0 = COLORPIP_A(c0), a1 = COLORPIP_A(c1);
	int a = (int)(a0 + (a1 - a0) * k + 0.5f);
	if (a < 0) a = 0; else if (a > 255) a = 255;
	*out_stop_alpha = (uint_fast8_t)a;

	return TFTRGB((uint8_t)r, (uint8_t)g, (uint8_t)b);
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

/* Blend fill color and border color using precomputed outer and inner SDFs */
static inline void gradient_blend_sdf_fill_and_border(
	PACKEDCOLORPIP_T * dst,
	float outer_sdf,
	float inner_sdf,
	uint_fast8_t has_border,
	uint_fast8_t global_alpha,
	COLORPIP_T fill_col,
	uint_fast8_t fill_alpha,
	COLORPIP_T border_col,
	uint_fast8_t border_alpha
	)
{
	/* Outside outer boundary */
	if (outer_sdf >= 0.5f)
		return;

	/* Outer edge subpixel coverage [0.0 .. 1.0] */
	const float outer_cov = (outer_sdf > -0.5f) ? (0.5f - outer_sdf) : 1.0f;

	/* Case 1: No border or deep inside fill area */
	if (!has_border || inner_sdf <= -0.5f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * (uint_fast16_t)fill_alpha + 127u) / 255u;
		if (outer_cov < 1.0f)
		{
			combined = (uint_fast16_t)(combined * outer_cov + 0.5f);
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
		}
		return;
	}

	/* Case 2: Pure border area */
	if (inner_sdf >= 0.5f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * (uint_fast16_t)border_alpha + 127u) / 255u;
		if (outer_cov < 1.0f)
		{
			combined = (uint_fast16_t)(combined * outer_cov + 0.5f);
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, border_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
		}
		return;
	}

	/* Case 3: Anti-aliased transition zone between fill and border (-0.5 < inner_sdf < 0.5) */
	const float border_mix = inner_sdf + 0.5f;
	const float fill_mix = 1.0f - border_mix;

	const float a_fill = fill_alpha * fill_mix;
	const float a_bord = border_alpha * border_mix;
	const float a_sum = a_fill + a_bord;

	if (a_sum <= 1e-4f)
		return;

	const float inv_a = 1.0f / a_sum;
	const float rf = (COLORPIP_R(fill_col) * a_fill + COLORPIP_R(border_col) * a_bord) * inv_a;
	const float gf = (COLORPIP_G(fill_col) * a_fill + COLORPIP_G(border_col) * a_bord) * inv_a;
	const float bf = (COLORPIP_B(fill_col) * a_fill + COLORPIP_B(border_col) * a_bord) * inv_a;

	int ri = (int)(rf + 0.5f);
	int gi = (int)(gf + 0.5f);
	int bi = (int)(bf + 0.5f);
	if (ri > 255) ri = 255;
	if (gi > 255) gi = 255;
	if (bi > 255) bi = 255;

	const COLORPIP_T mixed_col = TFTRGB((uint8_t)ri, (uint8_t)gi, (uint8_t)bi);

	uint_fast16_t combined = (uint_fast16_t)((global_alpha * a_sum * outer_cov) / 255.0f + 0.5f);
	if (combined > 0)
	{
		colpip_blend_pixel_unchecked(dst, mixed_col, (uint_fast8_t)((combined > 255u) ? 255u : combined));
	}
}

/* Blend fill color and masked border color with subpixel AA using box SDF */
static inline void gradient_draw_pixel_with_border(
	PACKEDCOLORPIP_T * dst,
	float fpx, float fpy,
	const gx_border_ctx_t * ctx,
	uint_fast8_t global_alpha,
	COLORPIP_T fill_col,
	uint_fast8_t fill_alpha
	)
{
	/* Fast path: sharp rectangle with no border */
	if (ctx->r <= 0.0f && !ctx->has_border)
	{
		const uint_fast16_t a = ((uint_fast16_t)global_alpha * (uint_fast16_t)fill_alpha + 127u) / 255u;
		if (a > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (uint_fast8_t)a);
		}
		return;
	}

	const float sdf = gradient_rounded_box_sdf(
		fpx, fpy,
		ctx->box_cx, ctx->box_cy,
		ctx->half_w, ctx->half_h,
		ctx->r
		);

	if (sdf >= 0.5f)
		return;

	const float inner_sdf = ctx->has_border ? gradient_inner_box_sdf(fpx, fpy, ctx) : -1.0f;
	gradient_blend_sdf_fill_and_border(
		dst, sdf, inner_sdf, ctx->has_border,
		global_alpha, fill_col, fill_alpha,
		ctx->border_col, ctx->border_alpha
		);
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
	float border_width,
	COLORPIP_T border_color,
	uint_fast8_t border_mask,
	COLORPIP_T fill_color
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1))
		return;

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	const uint_fast8_t fill_alpha = COLORPIP_A(fill_color);

	if (fill_alpha == 0 && (!ctx.has_border || ctx.border_alpha == 0))
		return;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = py + 0.5f;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			gradient_draw_pixel_with_border(
				row, fpx, fpy, &ctx,
				alpha, fill_color, fill_alpha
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
	uint_fast8_t border_mask,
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

	const float grad_len = fabsf(w * dir_x) + fabsf(h * dir_y);
	if (grad_len < 1e-5f)
		return;

	const float inv_len = 1.0f / grad_len;

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = py + 0.5f;
		const float dy = fpy - ctx.box_cy;

		float t = ((x0 + 0.5f - ctx.box_cx) * dir_x + dy * dir_y) * inv_len + 0.5f;
		const float dt = dir_x * inv_len;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, &ctx,
				alpha, col, stop_alpha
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
	uint_fast8_t border_mask,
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

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = py + 0.5f;
		const float ny = (fpy - cy) * inv_ry;
		const float ny2 = ny * ny;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float nx = (fpx - cx) * inv_rx;
			const float t = sqrtf(nx * nx + ny2);

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, &ctx,
				alpha, col, stop_alpha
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
	uint_fast8_t border_mask,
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

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = py + 0.5f;
		const float dy = fpy - cy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float dx = fpx - cx;

			float angle = atan2f(dx, -dy) * inv_2pi;
			if (angle < 0.0f)
				angle += 1.0f;

			const float t = angle - offset;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, &ctx,
				alpha, col, stop_alpha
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
	uint_fast8_t border_mask,
	float feather,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	)
{
	int_fast16_t x0, y0, x1, y1;
	if (alpha == 0 || !gradient_clip_rect(db, x, y, w, h, &x0, &y0, &x1, &y1) || stops == NULL || stop_count == 0)
		return;

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	const float fx = (feather > 0.0f && feather < ctx.half_w) ? feather : ctx.half_w;
	const float fy = (feather > 0.0f && feather < ctx.half_h) ? feather : ctx.half_h;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = py + 0.5f;
		const float dist_y = fabsf(fpy - ctx.box_cy);
		const float ty = (dist_y - (ctx.half_h - fy)) / fy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float dist_x = fabsf(fpx - ctx.box_cx);
			const float tx = (dist_x - (ctx.half_w - fx)) / fx;
			const float t = (tx > ty) ? tx : ty;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, (uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha);

			gradient_draw_pixel_with_border(
				row, fpx, fpy, &ctx,
				alpha, col, stop_alpha
				);
			++row;
		}
	}
}

/* =========================================================================
 * 5. SECTOR ARC / GAUGE BAR WITH ANGULAR GRADIENT & SMOOTH CAPS
 * ========================================================================= */
static inline float gradient_arc_sdf(
	float lx, float ly,
	float sin_ha, float cos_ha,
	float r_mid, float half_thick,
	uint_fast8_t round_caps
	)
{
	const float ay = fabsf(ly);
	const float dist_r = hypotf(lx, ay) - r_mid;

	if (ay * cos_ha <= lx * sin_ha)
	{
		return fabsf(dist_r) - half_thick;
	}

	const float cap_x = lx * cos_ha + ay * sin_ha;
	const float cap_y = -lx * sin_ha + ay * cos_ha;

	if (round_caps)
	{
		return hypotf(cap_x - r_mid, cap_y) - half_thick;
	}
	else
	{
		const float dx = fabsf(cap_x - r_mid) - half_thick;
		const float ox = (dx > 0.0f) ? dx : 0.0f;
		const float inside = (dx < 0.0f) ? dx : 0.0f;
		return hypotf(ox, cap_y) + inside;
	}
}

void colpip_fill_arc_gradient(
	const gxdrawb_t * db,
	float cx, float cy,
	float r_outer,
	float r_inner,
	float start_angle_deg,
	float sweep_angle_deg,
	uint_fast8_t round_caps,
	uint_fast8_t alpha,
	float border_width,
	COLORPIP_T border_color,
	const gx_gradient_stop_t * stops,
	uint_fast8_t stop_count,
	gx_gradient_spread_t spread
	)
{
	if (db == NULL || db->buffer == NULL || alpha == 0 || stops == NULL || stop_count == 0)
		return;

	if (r_outer <= 0.0f || fabsf(sweep_angle_deg) < 1e-4f)
		return;

	if (r_inner < 0.0f)
		r_inner = 0.0f;
	if (r_inner >= r_outer)
		return;

	float start_deg = start_angle_deg;
	float sweep_deg = sweep_angle_deg;
	uint_fast8_t reversed = 0;

	if (sweep_deg < 0.0f)
	{
		start_deg += sweep_deg;
		sweep_deg = -sweep_deg;
		reversed = 1;
	}
	if (sweep_deg > 360.0f)
		sweep_deg = 360.0f;

	const uint_fast8_t is_full_circle = (sweep_deg >= 359.99f) ? 1u : 0u;

	const float r_mid = 0.5f * (r_outer + r_inner);
	const float half_thick = 0.5f * (r_outer - r_inner);
	const float bw = (border_width > 0.0f) ? ((border_width > half_thick) ? half_thick : border_width) : 0.0f;
	const uint_fast8_t has_border = (bw > 0.0f) ? 1u : 0u;
	const uint_fast8_t border_alpha = COLORPIP_A(border_color);

	const float pad = r_outer + (round_caps && !is_full_circle ? half_thick : 0.0f) + 2.0f;
	int_fast16_t x0 = (int_fast16_t)floorf(cx - pad);
	int_fast16_t y0 = (int_fast16_t)floorf(cy - pad);
	int_fast16_t x1 = (int_fast16_t)ceilf(cx + pad);
	int_fast16_t y1 = (int_fast16_t)ceilf(cy + pad);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx;
	if (y1 > (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy;
	if (x0 >= x1 || y0 >= y1)
		return;

	const float deg2rad = (float)(M_PI / 180.0);
	const float start_rad = start_deg * deg2rad;
	const float sweep_rad = sweep_deg * deg2rad;
	const float half_sweep = 0.5f * sweep_rad;
	const float mid_rad = start_rad + half_sweep;

	const float bis_x = sinf(mid_rad);
	const float bis_y = -cosf(mid_rad);

	const float sin_ha = sinf(half_sweep);
	const float cos_ha = cosf(half_sweep);
	const float inv_sweep = 1.0f / sweep_rad;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float fpy = py + 0.5f;
		const float dy = fpy - cy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float dx = fpx - cx;

			const float lx = dx * bis_x + dy * bis_y;
			const float ly = bis_x * dy - bis_y * dx;

			float sdf;
			if (is_full_circle)
			{
				sdf = fabsf(hypotf(dx, dy) - r_mid) - half_thick;
			}
			else
			{
				sdf = gradient_arc_sdf(lx, ly, sin_ha, cos_ha, r_mid, half_thick, round_caps);
			}

			if (sdf >= 0.5f)
			{
				++row;
				continue;
			}

			const float rel_angle = atan2f(ly, lx);
			float t = (rel_angle + half_sweep) * inv_sweep;
			if (reversed)
				t = 1.0f - t;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T fill_col = gradient_sample_color(
				t, stops, stop_count, spread,
				(uint_fast16_t)px, (uint_fast16_t)py, &stop_alpha
				);

			gradient_blend_sdf_fill_and_border(
				row, sdf, sdf + bw, has_border,
				alpha, fill_col, stop_alpha,
				border_color, border_alpha
				);
			++row;
		}
	}
}

/* =========================================================================
 * 6. RADIAL SCALE TICKS (DIAL GRADUATIONS)
 * ========================================================================= */
void colpip_draw_radial_ticks(
	const gxdrawb_t * db,
	float cx, float cy,
	float r_outer,
	float r_inner,
	float start_angle_deg,
	float sweep_angle_deg,
	uint_fast16_t tick_count,
	float thickness,
	uint_fast8_t round_caps,
	uint_fast8_t alpha,
	COLORPIP_T color
	)
{
	if (db == NULL || db->buffer == NULL || alpha == 0 || tick_count == 0 || thickness <= 0.0f)
		return;

	if (r_inner > r_outer)
	{
		const float tmp = r_inner;
		r_inner = r_outer;
		r_outer = tmp;
	}
	if (r_outer <= 0.0f)
		return;

	const uint_fast8_t col_alpha = COLORPIP_A(color);
	if (col_alpha == 0)
		return;

	const float half_thick = 0.5f * thickness;
	const float deg2rad = (float)(M_PI / 180.0);
	const float step_deg = (tick_count > 1) ? (sweep_angle_deg / (tick_count - 1)) : 0.0f;

	for (uint_fast16_t i = 0; i < tick_count; ++i)
	{
		const float angle_rad = (start_angle_deg + step_deg * i) * deg2rad;
		const float ux = sinf(angle_rad);
		const float uy = -cosf(angle_rad);

		const float ax = cx + ux * r_inner;
		const float ay = cy + uy * r_inner;
		const float bx = cx + ux * r_outer;
		const float by = cy + uy * r_outer;

		const float min_x = (ax < bx) ? ax : bx;
		const float max_x = (ax > bx) ? ax : bx;
		const float min_y = (ay < by) ? ay : by;
		const float max_y = (ay > by) ? ay : by;

		const float pad = half_thick + 1.5f;
		int_fast16_t x0 = (int_fast16_t)floorf(min_x - pad);
		int_fast16_t y0 = (int_fast16_t)floorf(min_y - pad);
		int_fast16_t x1 = (int_fast16_t)ceilf(max_x + pad);
		int_fast16_t y1 = (int_fast16_t)ceilf(max_y + pad);

		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx;
		if (y1 > (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy;
		if (x0 >= x1 || y0 >= y1)
			continue;

		const float seg_len = r_outer - r_inner;

		for (int_fast16_t py = y0; py < y1; ++py)
		{
			PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
			const float dy = py + 0.5f - ay;

			for (int_fast16_t px = x0; px < x1; ++px)
			{
				const float dx = px + 0.5f - ax;

				/* Project onto tick axis (along) and perpendicular (perp) */
				const float along = dx * ux + dy * uy;
				const float perp = fabsf(ux * dy - uy * dx);

				float sdf;
				if (round_caps)
				{
					float clamped = along;
					if (clamped < 0.0f) clamped = 0.0f;
					else if (clamped > seg_len) clamped = seg_len;
					sdf = hypotf(along - clamped, perp) - half_thick;
				}
				else
				{
					const float d_along = fabsf(along - 0.5f * seg_len) - 0.5f * seg_len;
					const float d_perp = perp - half_thick;
					const float ox = (d_along > 0.0f) ? d_along : 0.0f;
					const float oy = (d_perp > 0.0f) ? d_perp : 0.0f;
					const float inside = (d_along > d_perp) ? d_along : d_perp;
					sdf = hypotf(ox, oy) + ((inside < 0.0f) ? inside : 0.0f);
				}

				if (sdf < 0.5f)
				{
					const float cov = (sdf > -0.5f) ? (0.5f - sdf) : 1.0f;
					uint_fast16_t combined = (uint_fast16_t)((alpha * col_alpha * cov) / 255.0f + 0.5f);
					if (combined > 0)
					{
						colpip_blend_pixel_unchecked(row, color, (uint_fast8_t)((combined > 255u) ? 255u : combined));
					}
				}
				++row;
			}
		}
	}
}

/* =========================================================================
 * 7. ANALOG GAUGE NEEDLE (TAPERED POINTER + OPTIONAL PIVOT HUB)
 * ========================================================================= */

/* Exact SDF to an isosceles trapezoid along X from x_start to x_end
 * with half-widths r_start at x_start and r_end at x_end */
static inline float gradient_tapered_segment_sdf(
	float px, float py,
	float x_start, float x_end,
	float r_start, float r_end
	)
{
	const float len = x_end - x_start;
	const float ay = fabsf(py);

	if (len <= 1e-5f)
	{
		const float r_max = (r_start > r_end) ? r_start : r_end;
		return hypotf(px - x_start, ay) - r_max;
	}

	const float lx = px - x_start;
	const float dr = r_end - r_start;
	const float side_len2 = len * len + dr * dr;

	/* Project onto slanted side edge */
	float t = (lx * len + (ay - r_start) * dr) / side_len2;
	if (t < 0.0f) t = 0.0f;
	else if (t > 1.0f) t = 1.0f;

	const float proj_x = t * len;
	const float proj_y = r_start + t * dr;
	const float d_side = hypotf(lx - proj_x, ay - proj_y);

	/* Determine sign relative to slanted side */
	const float cross = (lx * dr) - ((ay - r_start) * len);
	const float signed_side = (cross >= 0.0f) ? d_side : -d_side;

	/* Distance to end caps at lx = 0 and lx = len */
	const float d_caps = fabsf(lx - 0.5f * len) - 0.5f * len;

	const float ox = (d_caps > 0.0f) ? d_caps : 0.0f;
	const float oy = (signed_side > 0.0f) ? signed_side : 0.0f;
	const float inside = (d_caps > signed_side) ? d_caps : signed_side;

	return hypotf(ox, oy) + ((inside < 0.0f) ? inside : 0.0f);
}

void colpip_draw_gauge_needle(
	const gxdrawb_t * db,
	float cx, float cy,
	float angle_deg,
	float length_tip,
	float length_tail,
	float width_pivot,
	float width_tip,
	float pivot_radius,
	uint_fast8_t alpha,
	float border_width,
	COLORPIP_T border_color,
	COLORPIP_T fill_color
	)
{
	if (db == NULL || db->buffer == NULL || alpha == 0)
		return;

	if (length_tail < 0.0f) length_tail = 0.0f;
	if (width_pivot < 0.0f) width_pivot = 0.0f;
	if (width_tip < 0.0f) width_tip = 0.0f;

	const float r_tail = 0.5f * width_pivot;
	const float r_tip = 0.5f * width_tip;
	const float r_max_side = (r_tail > r_tip) ? r_tail : r_tip;
	const float r_hub = (pivot_radius > 0.0f) ? pivot_radius : 0.0f;

	float max_extent = hypotf(length_tip, r_max_side);
	const float tail_extent = hypotf(length_tail, r_max_side);
	if (tail_extent > max_extent) max_extent = tail_extent;
	if (r_hub > max_extent) max_extent = r_hub;

	if (max_extent <= 0.0f)
		return;

	const uint_fast8_t fill_alpha = COLORPIP_A(fill_color);
	const uint_fast8_t border_alpha = COLORPIP_A(border_color);
	const uint_fast8_t has_border = (border_width > 0.0f && border_alpha > 0) ? 1u : 0u;

	if (fill_alpha == 0 && !has_border)
		return;

	const float pad = max_extent + 2.0f;
	int_fast16_t x0 = (int_fast16_t)floorf(cx - pad);
	int_fast16_t y0 = (int_fast16_t)floorf(cy - pad);
	int_fast16_t x1 = (int_fast16_t)ceilf(cx + pad);
	int_fast16_t y1 = (int_fast16_t)ceilf(cy + pad);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx;
	if (y1 > (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy;
	if (x0 >= x1 || y0 >= y1)
		return;

	const float rad = angle_deg * (float)(M_PI / 180.0);
	const float ux = sinf(rad);
	const float uy = -cosf(rad);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, (uint_fast16_t)x0, (uint_fast16_t)py);
		const float dy = py + 0.5f - cy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float dx = px + 0.5f - cx;

			/* Needle local coordinates: lx along pointer direction, ly perpendicular */
			const float lx = dx * ux + dy * uy;
			const float ly = ux * dy - uy * dx;

			float sdf = gradient_tapered_segment_sdf(lx, ly, -length_tail, length_tip, r_tail, r_tip);

			if (r_hub > 0.0f)
			{
				const float hub_sdf = hypotf(dx, dy) - r_hub;
				if (hub_sdf < sdf)
					sdf = hub_sdf;
			}

			if (sdf < 0.5f)
			{
				gradient_blend_sdf_fill_and_border(
					row, sdf, sdf + border_width, has_border,
					alpha, fill_color, fill_alpha,
					border_color, border_alpha
					);
			}
			++row;
		}
	}
}

#endif
