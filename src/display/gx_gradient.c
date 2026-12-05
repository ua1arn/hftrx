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

/* Map parameter t into [0 .. 1] according to spread mode */
static float gradient_apply_spread(float t, gx_gradient_spread_t spread)
{
	if (spread == GX_GRADIENT_PAD)
	{
		if (t <= 0) return 0;
		if (t >= 1) return 1;
		return t;
	}
	else if (spread == GX_GRADIENT_REPEAT)
	{
		t = t - floorf(t);
		return (t < 0) ? (t + 1) : t;
	}
	else /* GX_GRADIENT_REFLECT */
	{
		const float mod2 = fmodf(fabsf(t), 2);
		return (mod2 > 1) ? (2 - mod2) : mod2;
	}
}

/* Fast Euclidean distance using hardware FPU sqrtf */
static inline float gradient_fast_hypot(float x, float y)
{
	return sqrtf(x * x + y * y);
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

	/* Fast path for interior points away from corner arcs */
	if (qx <= 0 && qy <= 0)
	{
		return ((qx > qy) ? qx : qy) - r;
	}

	const float ox = (qx > 0) ? qx : 0;
	const float oy = (qy > 0) ? qy : 0;
	return gradient_fast_hypot(ox, oy) - r;
}

/* Clamp corner radius to half of minimum box dimension */
static inline float gradient_clamp_radius(float radius, uint_fast16_t w, uint_fast16_t h)
{
	if (radius <= 0)
		return 0;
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

	if (border_width <= 0 || mask == 0)
	{
		ctx->bw = 0;
		ctx->has_border = 0;
		ctx->in_cx = ctx->box_cx;
		ctx->in_cy = ctx->box_cy;
		ctx->in_half_w = ctx->half_w;
		ctx->in_half_h = ctx->half_h;
		ctx->in_rx = ctx->r;
		ctx->in_ry = ctx->r;
		return;
	}

	const float b_left   = (mask & GX_BORDER_LEFT)   ? border_width : 0;
	const float b_right  = (mask & GX_BORDER_RIGHT)  ? border_width : 0;
	const float b_top    = (mask & GX_BORDER_UP)     ? border_width : 0;
	const float b_bottom = (mask & GX_BORDER_BOTTOM) ? border_width : 0;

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

	const float avg_bx = 0.5f * (b_left + b_right);
	const float avg_by = 0.5f * (b_top + b_bottom);
	float rx = ctx->r - avg_bx;
	float ry = ctx->r - avg_by;

	if (rx < 0) rx = 0;
	if (ry < 0) ry = 0;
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

	const float qx = fabsf(px - ctx->in_cx) - (ctx->in_half_w - ctx->in_rx);
	const float qy = fabsf(py - ctx->in_cy) - (ctx->in_half_h - ctx->in_ry);
	if (qx <= 0 && qy <= 0)
	{
		return (qx > qy) ? qx : qy;
	}

	if (qx > 0 && qy > 0 && ctx->in_rx > 1e-4f && ctx->in_ry > 1e-4f)
	{
		const float nx = qx / ctx->in_rx;
		const float ny = qy / ctx->in_ry;
		const float d = gradient_fast_hypot(nx, ny);
		const float scale = (d > 1e-5f) ? (gradient_fast_hypot(qx, qy) / d) : (0.5f * (ctx->in_rx + ctx->in_ry));
		return (d - 1) * scale;
	}

	const float ox = (qx > 0) ? qx : 0;
	const float oy = (qy > 0) ? qy : 0;
	return gradient_fast_hypot(ox, oy);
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
	const float k = (span > 1e-6f) ? ((t - p0) / span) : 0;

	const COLORPIP_T c0 = stops[i].color;
	const COLORPIP_T c1 = stops[i + 1].color;

	const int r0 = COLORPIP_R(c0), g0 = COLORPIP_G(c0), b0 = COLORPIP_B(c0);
	const int r1 = COLORPIP_R(c1), g1 = COLORPIP_G(c1), b1 = COLORPIP_B(c1);

	float rf = r0 + (r1 - r0) * k;
	float gf = g0 + (g1 - g0) * k;
	float bf = b0 + (b1 - b0) * k;

#if LCDMODE_RGB565
	static const float bayer2x2[2][2] = {
		{ -0.375f,  0.125f },
		{  0.375f, -0.125f }
	};
	const float dither = bayer2x2[py & 1u][px & 1u];
	rf += dither * 8;
	gf += dither * 4;
	bf += dither * 8;
#else
	(void)px;
	(void)py;
#endif

	int r = rf + 0.5f;
	int g = gf + 0.5f;
	int b = bf + 0.5f;

	if (r < 0) r = 0; else if (r > 255) r = 255;
	if (g < 0) g = 0; else if (g > 255) g = 255;
	if (b < 0) b = 0; else if (b > 255) b = 255;

	const int a0 = COLORPIP_A(c0), a1 = COLORPIP_A(c1);
	int a = a0 + (a1 - a0) * k + 0.5f;
	if (a < 0) a = 0; else if (a > 255) a = 255;
	*out_stop_alpha = a;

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
	*x1 = x + w;
	*y1 = y + h;

	if (*x1 > (int_fast16_t)db->dx) *x1 = db->dx;
	if (*y1 > (int_fast16_t)db->dy) *y1 = db->dy;

	return (*x0 < *x1 && *y0 < *y1);
}

/* Blend fill color and masked border color with subpixel AA using SDF */
static inline void gradient_draw_pixel_with_border(
	PACKEDCOLORPIP_T * dst,
	float fpx, float fpy,
	const gx_border_ctx_t * ctx,
	uint_fast8_t global_alpha,
	COLORPIP_T fill_col,
	uint_fast8_t fill_alpha
	)
{
	if (ctx->r <= 0 && !ctx->has_border)
	{
		const uint_fast16_t a = ((uint_fast16_t)global_alpha * fill_alpha + 127u) / 255u;
		if (a > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, a);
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

	const float outer_cov = (sdf > -0.5f) ? (0.5f - sdf) : 1;

	if (!ctx->has_border)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * fill_alpha + 127u) / 255u;
		if (outer_cov < 1)
		{
			combined = combined * outer_cov + 0.5f;
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (combined > 255u) ? 255u : combined);
		}
		return;
	}

	const float inner_sdf = gradient_inner_box_sdf(fpx, fpy, ctx);

	if (inner_sdf <= -0.5f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * fill_alpha + 127u) / 255u;
		if (outer_cov < 1)
		{
			combined = combined * outer_cov + 0.5f;
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, fill_col, (combined > 255u) ? 255u : combined);
		}
		return;
	}

	if (inner_sdf >= 0.5f)
	{
		uint_fast16_t combined = ((uint_fast16_t)global_alpha * ctx->border_alpha + 127u) / 255u;
		if (outer_cov < 1)
		{
			combined = combined * outer_cov + 0.5f;
		}
		if (combined > 0)
		{
			colpip_blend_pixel_unchecked(dst, ctx->border_col, (combined > 255u) ? 255u : combined);
		}
		return;
	}

	const float border_mix = inner_sdf + 0.5f;
	const float fill_mix = 1 - border_mix;

	const float a_fill = fill_alpha * fill_mix;
	const float a_bord = ctx->border_alpha * border_mix;
	const float a_sum = a_fill + a_bord;

	if (a_sum <= 1e-4f)
		return;

	const float inv_a = 1 / a_sum;
	const float rf = (COLORPIP_R(fill_col) * a_fill + COLORPIP_R(ctx->border_col) * a_bord) * inv_a;
	const float gf = (COLORPIP_G(fill_col) * a_fill + COLORPIP_G(ctx->border_col) * a_bord) * inv_a;
	const float bf = (COLORPIP_B(fill_col) * a_fill + COLORPIP_B(ctx->border_col) * a_bord) * inv_a;

	int ri = rf + 0.5f;
	int gi = gf + 0.5f;
	int bi = bf + 0.5f;
	if (ri > 255) ri = 255;
	if (gi > 255) gi = 255;
	if (bi > 255) bi = 255;

	const COLORPIP_T mixed_col = TFTRGB((uint8_t)ri, (uint8_t)gi, (uint8_t)bi);

	uint_fast16_t combined = (global_alpha * a_sum * outer_cov) / 255 + 0.5f;
	if (combined > 0)
	{
		colpip_blend_pixel_unchecked(dst, mixed_col, (combined > 255u) ? 255u : combined);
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
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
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

	const float inv_len = 1 / grad_len;

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
		const float fpy = py + 0.5f;
		const float dy = fpy - ctx.box_cy;

		float t = ((x0 + 0.5f - ctx.box_cx) * dir_x + dy * dir_y) * inv_len + 0.5f;
		const float dt = dir_x * inv_len;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, px, py, &stop_alpha);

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

	const float inv_rx = 1 / rx;
	const float inv_ry = 1 / ry;

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
		const float fpy = py + 0.5f;
		const float ny = (fpy - cy) * inv_ry;
		const float ny2 = ny * ny;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float nx = (fpx - cx) * inv_rx;
			const float t = sqrtf(nx * nx + ny2);

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, px, py, &stop_alpha);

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

	const float inv_2pi = 1 / (float)(2.0 * M_PI);
	const float offset = start_angle_deg / 360;

	gx_border_ctx_t ctx;
	gradient_init_border_ctx(&ctx, x, y, w, h, radius, border_width, border_color, border_mask);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
		const float fpy = py + 0.5f;
		const float dy = fpy - cy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float dx = fpx - cx;

			float angle = atan2f(dx, -dy) * inv_2pi;
			if (angle < 0)
				angle += 1;

			const float t = angle - offset;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, px, py, &stop_alpha);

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

	const float fx = (feather > 0 && feather < ctx.half_w) ? feather : ctx.half_w;
	const float fy = (feather > 0 && feather < ctx.half_h) ? feather : ctx.half_h;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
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
			const COLORPIP_T col = gradient_sample_color(t, stops, stop_count, spread, px, py, &stop_alpha);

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
	const float dist_r = gradient_fast_hypot(lx, ay) - r_mid;

	if (ay * cos_ha <= lx * sin_ha)
	{
		return fabsf(dist_r) - half_thick;
	}

	const float cap_x = lx * cos_ha + ay * sin_ha;
	const float cap_y = -lx * sin_ha + ay * cos_ha;

	if (round_caps)
	{
		return gradient_fast_hypot(cap_x - r_mid, cap_y) - half_thick;
	}
	else
	{
		const float dx = fabsf(cap_x - r_mid) - half_thick;
		const float ox = (dx > 0) ? dx : 0;
		const float inside = (dx < 0) ? dx : 0;
		return gradient_fast_hypot(ox, cap_y) + inside;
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

	if (r_outer <= 0 || fabsf(sweep_angle_deg) < 1e-4f)
		return;

	if (r_inner < 0)
		r_inner = 0;
	if (r_inner >= r_outer)
		return;

	float start_deg = start_angle_deg;
	float sweep_deg = sweep_angle_deg;
	uint_fast8_t reversed = 0;

	if (sweep_deg < 0)
	{
		start_deg += sweep_deg;
		sweep_deg = -sweep_deg;
		reversed = 1;
	}
	if (sweep_deg > 360)
		sweep_deg = 360;

	const uint_fast8_t is_full_circle = (sweep_deg >= 359.99f) ? 1u : 0u;

	const float r_mid = 0.5f * (r_outer + r_inner);
	const float half_thick = 0.5f * (r_outer - r_inner);
	const float bw = (border_width > 0) ? ((border_width > half_thick) ? half_thick : border_width) : 0;
	const uint_fast8_t border_alpha = COLORPIP_A(border_color);

	const float cap_pad = (round_caps && !is_full_circle) ? half_thick : 0;
	const float pad = r_outer + cap_pad + 2;
	int_fast16_t x0 = (int_fast16_t)floorf(cx - pad);
	int_fast16_t y0 = (int_fast16_t)floorf(cy - pad);
	int_fast16_t x1 = (int_fast16_t)ceilf(cx + pad);
	int_fast16_t y1 = (int_fast16_t)ceilf(cy + pad);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > (int_fast16_t)db->dx) x1 = db->dx;
	if (y1 > (int_fast16_t)db->dy) y1 = db->dy;
	if (x0 >= x1 || y0 >= y1)
		return;

	const float r_max_aa = r_outer + cap_pad + 0.5f;
	const float r_min_aa = (r_inner > cap_pad + 0.5f) ? (r_inner - cap_pad - 0.5f) : 0;
	const float r_max_sq = r_max_aa * r_max_aa;
	const float r_min_sq = r_min_aa * r_min_aa;

	const float deg2rad = (float)(M_PI / 180.0);
	const float start_rad = start_deg * deg2rad;
	const float sweep_rad = sweep_deg * deg2rad;
	const float half_sweep = 0.5f * sweep_rad;
	const float mid_rad = start_rad + half_sweep;

	const float bis_x = sinf(mid_rad);
	const float bis_y = -cosf(mid_rad);

	const float sin_ha = sinf(half_sweep);
	const float cos_ha = cosf(half_sweep);
	const float inv_sweep = 1 / sweep_rad;

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
		const float fpy = py + 0.5f;
		const float dy = fpy - cy;
		const float dy2 = dy * dy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float dx = fpx - cx;
			const float d2 = dx * dx + dy2;

			if (d2 > r_max_sq || d2 < r_min_sq)
			{
				++row;
				continue;
			}

			const float lx = dx * bis_x + dy * bis_y;
			const float ly = bis_x * dy - bis_y * dx;

			float sdf;
			if (is_full_circle)
			{
				sdf = fabsf(sqrtf(d2) - r_mid) - half_thick;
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
				t = 1 - t;

			uint_fast8_t stop_alpha = 255u;
			const COLORPIP_T fill_col = gradient_sample_color(
				t, stops, stop_count, spread,
				px, py, &stop_alpha
				);

			const float outer_cov = (sdf > -0.5f) ? (0.5f - sdf) : 1;

			if (bw <= 0)
			{
				uint_fast16_t combined = ((uint_fast16_t)alpha * stop_alpha + 127u) / 255u;
				if (outer_cov < 1)
					combined = combined * outer_cov + 0.5f;
				if (combined > 0)
					colpip_blend_pixel_unchecked(row, fill_col, (combined > 255u) ? 255u : combined);
			}
			else
			{
				const float inner_sdf = sdf + bw;
				if (inner_sdf <= -0.5f)
				{
					uint_fast16_t combined = ((uint_fast16_t)alpha * stop_alpha + 127u) / 255u;
					if (outer_cov < 1)
						combined = combined * outer_cov + 0.5f;
					if (combined > 0)
						colpip_blend_pixel_unchecked(row, fill_col, (combined > 255u) ? 255u : combined);
				}
				else if (inner_sdf >= 0.5f)
				{
					uint_fast16_t combined = ((uint_fast16_t)alpha * border_alpha + 127u) / 255u;
					if (outer_cov < 1)
						combined = combined * outer_cov + 0.5f;
					if (combined > 0)
						colpip_blend_pixel_unchecked(row, border_color, (combined > 255u) ? 255u : combined);
				}
				else
				{
					const float border_mix = inner_sdf + 0.5f;
					const float fill_mix = 1 - border_mix;
					const float a_fill = stop_alpha * fill_mix;
					const float a_bord = border_alpha * border_mix;
					const float a_sum = a_fill + a_bord;

					if (a_sum > 1e-4f)
					{
						const float inv_a = 1 / a_sum;
						int ri = (COLORPIP_R(fill_col) * a_fill + COLORPIP_R(border_color) * a_bord) * inv_a + 0.5f;
						int gi = (COLORPIP_G(fill_col) * a_fill + COLORPIP_G(border_color) * a_bord) * inv_a + 0.5f;
						int bi = (COLORPIP_B(fill_col) * a_fill + COLORPIP_B(border_color) * a_bord) * inv_a + 0.5f;
						if (ri > 255) ri = 255;
						if (gi > 255) gi = 255;
						if (bi > 255) bi = 255;

						const COLORPIP_T mixed_col = TFTRGB((uint8_t)ri, (uint8_t)gi, (uint8_t)bi);
						uint_fast16_t combined = (alpha * a_sum * outer_cov) / 255 + 0.5f;
						if (combined > 0)
							colpip_blend_pixel_unchecked(row, mixed_col, (combined > 255u) ? 255u : combined);
					}
				}
			}

			++row;
		}
	}
}
/* =========================================================================
 * 6. RADIAL SCALE TICKS WITH OPTIONAL MAJOR TICK EMPHASIS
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
	COLORPIP_T color,
	uint_fast8_t round_caps,
	uint_fast8_t alpha,
	uint_fast16_t major_step,
	float major_length_add,
	float major_thickness_add,
	COLORPIP_T major_color
	)
{
	if (db == NULL || db->buffer == NULL || alpha == 0 || tick_count == 0)
		return;

	if (r_outer <= 0 || r_inner >= r_outer || thickness <= 0)
		return;

	const float deg2rad = (float)(M_PI / 180.0);
	const float step_deg = (tick_count > 1) ? (sweep_angle_deg / (tick_count - 1)) : 0;

	for (uint_fast16_t i = 0; i < tick_count; ++i)
	{
		const uint_fast8_t is_major = (major_step > 0 && (i % major_step) == 0) ? 1u : 0u;
		const float r_in = is_major ? (r_inner - major_length_add) : r_inner;
		const float thick = is_major ? (thickness + major_thickness_add) : thickness;
		const COLORPIP_T col = is_major ? major_color : color;
		const uint_fast8_t col_alpha = COLORPIP_A(col);

		if (col_alpha == 0 || thick <= 0 || r_in >= r_outer)
			continue;

		const float half_w = thick * 0.5f;
		const float ang_rad = (start_angle_deg + i * step_deg) * deg2rad;
		const float dir_x = sinf(ang_rad);
		const float dir_y = -cosf(ang_rad);

		/* Endpoints of the tick segment */
		const float ax = cx + dir_x * r_in;
		const float ay = cy + dir_y * r_in;
		const float bx = cx + dir_x * r_outer;
		const float by = cy + dir_y * r_outer;

		const float pad = half_w + 1.5f;
		int_fast16_t x0 = (int_fast16_t)floorf(((ax < bx) ? ax : bx) - pad);
		int_fast16_t y0 = (int_fast16_t)floorf(((ay < by) ? ay : by) - pad);
		int_fast16_t x1 = (int_fast16_t)ceilf(((ax > bx) ? ax : bx) + pad);
		int_fast16_t y1 = (int_fast16_t)ceilf(((ay > by) ? ay : by) + pad);

		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > (int_fast16_t)db->dx) x1 = db->dx;
		if (y1 > (int_fast16_t)db->dy) y1 = db->dy;
		if (x0 >= x1 || y0 >= y1)
			continue;

		const float seg_len = r_outer - r_in;
		const float half_len = seg_len * 0.5f;
		const float mid_x = (ax + bx) * 0.5f;
		const float mid_y = (ay + by) * 0.5f;

		for (int_fast16_t py = y0; py < y1; ++py)
		{
			PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
			const float fpy = py + 0.5f;
			const float dy = fpy - mid_y;

			for (int_fast16_t px = x0; px < x1; ++px)
			{
				const float fpx = px + 0.5f;
				const float dx = fpx - mid_x;

				/* Local coordinates along tick axis (u) and perpendicular (v) */
				const float u = fabsf(dx * dir_x + dy * dir_y);
				const float v = fabsf(dir_x * dy - dir_y * dx);

				float sdf;
				if (round_caps)
				{
					const float du = (u > half_len) ? (u - half_len) : 0;
					sdf = gradient_fast_hypot(du, v) - half_w;
				}
				else
				{
					const float du = u - half_len;
					const float dv = v - half_w;
					const float ox = (du > 0) ? du : 0;
					const float oy = (dv > 0) ? dv : 0;
					const float inside = (du > dv) ? du : dv;
					sdf = gradient_fast_hypot(ox, oy) + ((inside < 0) ? inside : 0);
				}

				if (sdf < 0.5f)
				{
					const float cov = (sdf > -0.5f) ? (0.5f - sdf) : 1;
					uint_fast16_t combined = ((uint_fast16_t)alpha * col_alpha + 127u) / 255u;
					if (cov < 1)
						combined = combined * cov + 0.5f;
					if (combined > 0)
						colpip_blend_pixel_unchecked(row, col, (combined > 255u) ? 255u : combined);
				}
				++row;
			}
		}
	}
}
/* Exact Euclidean SDF to a symmetric trapezoid along axis u in [u0 .. u1]
 * with half-widths r0 (at u0) and r1 (at u1) */
static inline float gradient_trapezoid_sdf(
	float u, float v,
	float u0, float u1,
	float r0, float r1
	)
{
	const float he = 0.5f * (u1 - u0);
	const float py = u - 0.5f * (u0 + u1);
	const float px = fabsf(v);

	/* k1 = top-right corner (r1, he) */
	const float k1x = r1;
	const float k1y = he;

	/* k2 = edge vector from top-right (r1, he) to bottom-right (r0, -he) */
	const float k2x = r0 - r1;
	const float k2y = -2 * he;

	/* Closest point on horizontal top/bottom caps */
	const float r_end = (py < 0) ? r0 : r1;
	const float cax = px - ((px < r_end) ? px : r_end);
	const float cay = fabsf(py) - he;

	/* Closest point on slanted side edge */
	const float k2_len2 = k2x * k2x + k2y * k2y;
	float t = (k2_len2 > 1e-6f) ? (((px - k1x) * k2x + (py - k1y) * k2y) / k2_len2) : 0;
	if (t < 0) t = 0;
	if (t > 1) t = 1;

	const float cbx = px - (k1x + t * k2x);
	const float cby = py - (k1y + t * k2y);

	const float ca2 = cax * cax + cay * cay;
	const float cb2 = cbx * cbx + cby * cby;
	const float dist = sqrtf((ca2 < cb2) ? ca2 : cb2);

	/* Inside check: left of slanted edge AND between top/bottom caps */
	const float s = (cbx < 0 && cay < 0) ? -1 : 1;
	return s * dist;
}

static inline float gradient_needle_sdf(
	float u, float v,
	float len_tip, float len_tail,
	float hw_pivot, float hw_tip,
	float r_pivot
	)
{
	float d = 1e6f;

	/* 1. Central pivot hub circle */
	if (r_pivot > 0)
	{
		d = gradient_fast_hypot(u, v) - r_pivot;
	}

	/* 2. Tapered front shaft [0 .. len_tip] */
	if (len_tip > 1e-4f && (hw_pivot > 0 || hw_tip > 0))
	{
		const float d_tip = gradient_trapezoid_sdf(u, v, 0, len_tip, hw_pivot, hw_tip);
		if (d_tip < d)
			d = d_tip;
	}

	/* 3. Counterweight tail [-len_tail .. 0] */
	if (len_tail > 1e-4f && hw_pivot > 0)
	{
		const float d_tail = gradient_trapezoid_sdf(u, v, -len_tail, 0, hw_pivot, hw_pivot);
		if (d_tail < d)
			d = d_tail;
	}

	return d;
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

	if (length_tip < 0) length_tip = 0;
	if (length_tail < 0) length_tail = 0;
	if (pivot_radius < 0) pivot_radius = 0;

	const float hw_pivot = (width_pivot > 0) ? (width_pivot * 0.5f) : 0;
	const float hw_tip = (width_tip > 0) ? (width_tip * 0.5f) : 0;

	float max_r = length_tip;
	if (length_tail > max_r) max_r = length_tail;
	if (pivot_radius > max_r) max_r = pivot_radius;
	if (hw_pivot > max_r) max_r = hw_pivot;
	if (hw_tip > max_r) max_r = hw_tip;

	if (max_r <= 0)
		return;

	const float pad = max_r + ((hw_pivot > hw_tip) ? hw_pivot : hw_tip) + 2;
	int_fast16_t x0 = (int_fast16_t)floorf(cx - pad);
	int_fast16_t y0 = (int_fast16_t)floorf(cy - pad);
	int_fast16_t x1 = (int_fast16_t)ceilf(cx + pad);
	int_fast16_t y1 = (int_fast16_t)ceilf(cy + pad);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > (int_fast16_t)db->dx) x1 = db->dx;
	if (y1 > (int_fast16_t)db->dy) y1 = db->dy;
	if (x0 >= x1 || y0 >= y1)
		return;

	const uint_fast8_t fill_alpha = COLORPIP_A(fill_color);
	const uint_fast8_t border_alpha = COLORPIP_A(border_color);
	const float bw = (border_width > 0) ? border_width : 0;

	if (fill_alpha == 0 && (bw <= 0 || border_alpha == 0))
		return;

	const float ang_rad = angle_deg * (float)(M_PI / 180.0);
	const float dir_x = sinf(ang_rad);
	const float dir_y = -cosf(ang_rad);

	for (int_fast16_t py = y0; py < y1; ++py)
	{
		PACKEDCOLORPIP_T * row = colpip_mem_at(db, x0, py);
		const float fpy = py + 0.5f;
		const float dy = fpy - cy;

		for (int_fast16_t px = x0; px < x1; ++px)
		{
			const float fpx = px + 0.5f;
			const float dx = fpx - cx;

			/* u = along needle direction (+ = tip, - = tail), v = perpendicular */
			const float u = dx * dir_x + dy * dir_y;
			const float v = dir_x * dy - dir_y * dx;

			const float sdf = gradient_needle_sdf(
				u, v, length_tip, length_tail, hw_pivot, hw_tip, pivot_radius
				);

			if (sdf >= 0.5f)
			{
				++row;
				continue;
			}

			const float outer_cov = (sdf > -0.5f) ? (0.5f - sdf) : 1;

			if (bw <= 0)
			{
				uint_fast16_t combined = ((uint_fast16_t)alpha * fill_alpha + 127u) / 255u;
				if (outer_cov < 1)
					combined = combined * outer_cov + 0.5f;
				if (combined > 0)
					colpip_blend_pixel_unchecked(row, fill_color, (combined > 255u) ? 255u : combined);
			}
			else
			{
				const float inner_sdf = sdf + bw;
				if (inner_sdf <= -0.5f)
				{
					uint_fast16_t combined = ((uint_fast16_t)alpha * fill_alpha + 127u) / 255u;
					if (outer_cov < 1)
						combined = combined * outer_cov + 0.5f;
					if (combined > 0)
						colpip_blend_pixel_unchecked(row, fill_color, (combined > 255u) ? 255u : combined);
				}
				else if (inner_sdf >= 0.5f)
				{
					uint_fast16_t combined = ((uint_fast16_t)alpha * border_alpha + 127u) / 255u;
					if (outer_cov < 1)
						combined = combined * outer_cov + 0.5f;
					if (combined > 0)
						colpip_blend_pixel_unchecked(row, border_color, (combined > 255u) ? 255u : combined);
				}
				else
				{
					const float border_mix = inner_sdf + 0.5f;
					const float fill_mix = 1 - border_mix;
					const float a_fill = fill_alpha * fill_mix;
					const float a_bord = border_alpha * border_mix;
					const float a_sum = a_fill + a_bord;

					if (a_sum > 1e-4f)
					{
						const float inv_a = 1 / a_sum;
						int ri = (COLORPIP_R(fill_color) * a_fill + COLORPIP_R(border_color) * a_bord) * inv_a + 0.5f;
						int gi = (COLORPIP_G(fill_color) * a_fill + COLORPIP_G(border_color) * a_bord) * inv_a + 0.5f;
						int bi = (COLORPIP_B(fill_color) * a_fill + COLORPIP_B(border_color) * a_bord) * inv_a + 0.5f;
						if (ri > 255) ri = 255;
						if (gi > 255) gi = 255;
						if (bi > 255) bi = 255;

						const COLORPIP_T mixed_col = TFTRGB((uint8_t)ri, (uint8_t)gi, (uint8_t)bi);
						uint_fast16_t combined = (alpha * a_sum * outer_cov) / 255 + 0.5f;
						if (combined > 0)
							colpip_blend_pixel_unchecked(row, mixed_col, (combined > 255u) ? 255u : combined);
					}
				}
			}

			++row;
		}
	}
}

#endif
