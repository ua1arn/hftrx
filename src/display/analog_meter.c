#include "analog_meter.h"
#include "display_blend.h"
#include <math.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Maximum stack buffer capacity in pixels for a single rotated scale label */
#define SCALE_LABEL_MAX_PIXELS 4096u

static inline float meter_deg2rad(float deg)
{
	return deg * (float)(M_PI / 180.0);
}

static inline float meter_clampf(float v, float lo, float hi)
{
	return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/* Normalize angle difference into [-180 .. +180] */
static float meter_angle_diff(float a, float b)
{
	float d = fmodf(a - b + 180.0f, 360.0f);
	if (d < 0.0f)
		d += 360.0f;
	return d - 180.0f;
}

/* Check if angle_deg lies within [start_deg .. end_deg] (CW sweep) */
static int meter_angle_in_sector(float angle_deg, float start_deg, float end_deg, float * out_dist_deg)
{
	float sweep = end_deg - start_deg;
	if (sweep < 0.0f)
		sweep += 360.0f;

	float rel = angle_deg - start_deg;
	rel = fmodf(rel, 360.0f);
	if (rel < 0.0f)
		rel += 360.0f;

	if (rel <= sweep)
	{
		const float d_start = rel;
		const float d_end = sweep - rel;
		*out_dist_deg = (d_start < d_end) ? d_start : d_end;
		return 1;
	}

	const float d_start = fabsf(meter_angle_diff(angle_deg, start_deg));
	const float d_end = fabsf(meter_angle_diff(angle_deg, end_deg));
	*out_dist_deg = -((d_start < d_end) ? d_start : d_end);
	return 0;
}

/* =========================================================================
 * SCALE RENDERING PRIMITIVES
 * ========================================================================= */

void analog_scale_draw_arc(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	float radius,
	float width,
	float start_deg,
	float end_deg,
	COLORPIP_T color
	)
{
	if (db == NULL || db->buffer == NULL || dial == NULL || width <= 0.0f || radius <= 0.0f)
		return;

	const float half_w = width * 0.5f;
	const float r_min = radius - half_w - 1.5f;
	const float r_max = radius + half_w + 1.5f;

	int_fast16_t x0 = (int_fast16_t)floorf(dial->cx - r_max);
	int_fast16_t y0 = (int_fast16_t)floorf(dial->cy - r_max);
	int_fast16_t x1 = (int_fast16_t)ceilf(dial->cx + r_max);
	int_fast16_t y1 = (int_fast16_t)ceilf(dial->cy + r_max);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx - 1;
	if (y1 >= (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy - 1;

	const float inv_2pi_deg = 180.0f / (float)M_PI;
	const float deg_per_px = inv_2pi_deg / radius;

	for (int_fast16_t py = y0; py <= y1; ++py)
	{
		const float dy = ((float)py + 0.5f) - dial->cy;
		const float dy2 = dy * dy;

		for (int_fast16_t px = x0; px <= x1; ++px)
		{
			const float dx = ((float)px + 0.5f) - dial->cx;
			const float dist = sqrtf(dx * dx + dy2);

			if (dist < r_min || dist > r_max)
				continue;

			const float radial_sdf = fabsf(dist - radius) - half_w;
			if (radial_sdf >= 0.5f)
				continue;

			float ang = atan2f(dx, -dy) * inv_2pi_deg;
			if (ang < 0.0f)
				ang += 360.0f;

			float ang_dist_deg = 0.0f;
			meter_angle_in_sector(ang, start_deg, end_deg, &ang_dist_deg);
			const float ang_sdf = -ang_dist_deg / deg_per_px;

			const float sdf = (radial_sdf > ang_sdf) ? radial_sdf : ang_sdf;
			if (sdf >= 0.5f)
				continue;

			const float cov = meter_clampf(0.5f - sdf, 0.0f, 1.0f);
			const uint_fast8_t alpha = (uint_fast8_t)(cov * 255.0f + 0.5f);
			colpip_blend_pixel(db, px, py, color, alpha);
		}
	}
}

void analog_scale_draw_sector(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	const scale_sector_t * sector
	)
{
	if (db == NULL || db->buffer == NULL || dial == NULL || sector == NULL)
		return;

	const float r_in = sector->r_inner;
	const float r_out = sector->r_outer;
	if (r_out <= r_in || r_out <= 0.0f)
		return;

	const float pad = sector->border_width + 2.0f;
	const float r_max = r_out + pad;

	int_fast16_t x0 = (int_fast16_t)floorf(dial->cx - r_max);
	int_fast16_t y0 = (int_fast16_t)floorf(dial->cy - r_max);
	int_fast16_t x1 = (int_fast16_t)ceilf(dial->cx + r_max);
	int_fast16_t y1 = (int_fast16_t)ceilf(dial->cy + r_max);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx - 1;
	if (y1 >= (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy - 1;

	const float r_mid = 0.5f * (r_in + r_out);
	const float r_half = 0.5f * (r_out - r_in);
	const float inv_2pi_deg = 180.0f / (float)M_PI;
	const float deg_per_px = inv_2pi_deg / r_mid;
	const float bw = (sector->border_width > 0.0f) ? sector->border_width : 0.0f;

	for (int_fast16_t py = y0; py <= y1; ++py)
	{
		const float dy = ((float)py + 0.5f) - dial->cy;
		const float dy2 = dy * dy;

		for (int_fast16_t px = x0; px <= x1; ++px)
		{
			const float dx = ((float)px + 0.5f) - dial->cx;
			const float dist = sqrtf(dx * dx + dy2);

			if (dist < (r_in - pad) || dist > r_max)
				continue;

			const float radial_sdf = fabsf(dist - r_mid) - r_half;
			if (radial_sdf >= 0.5f)
				continue;

			float ang = atan2f(dx, -dy) * inv_2pi_deg;
			if (ang < 0.0f)
				ang += 360.0f;

			float ang_dist_deg = 0.0f;
			meter_angle_in_sector(ang, sector->start_deg, sector->end_deg, &ang_dist_deg);
			const float ang_sdf = -ang_dist_deg / deg_per_px;

			const float sdf = (radial_sdf > ang_sdf) ? radial_sdf : ang_sdf;
			if (sdf >= 0.5f)
				continue;

			const float outer_cov = meter_clampf(0.5f - sdf, 0.0f, 1.0f);
			COLORPIP_T col = sector->fill_color;

			if (bw > 0.0f && sdf > -(bw + 0.5f))
			{
				const float inner_t = meter_clampf((sdf + bw + 0.5f), 0.0f, 1.0f);
				if (inner_t > 0.5f)
					col = sector->border_color;
			}

			const uint_fast8_t alpha = (uint_fast8_t)(outer_cov * 255.0f + 0.5f);
			colpip_blend_pixel(db, px, py, col, alpha);
		}
	}
}

void analog_scale_draw_tick(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	float arc_radius,
	float angle_deg,
	float length,
	float width,
	scale_tick_dir_t dir,
	COLORPIP_T color
	)
{
	if (db == NULL || db->buffer == NULL || dial == NULL || length <= 0.0f || width <= 0.0f)
		return;

	float r0, r1;
	if (dir == SCALE_TICK_INWARD)
	{
		r0 = arc_radius - length;
		r1 = arc_radius;
	}
	else if (dir == SCALE_TICK_OUTWARD)
	{
		r0 = arc_radius;
		r1 = arc_radius + length;
	}
	else
	{
		r0 = arc_radius - length * 0.5f;
		r1 = arc_radius + length * 0.5f;
	}

	const analog_needle_cfg_t tick_cfg = {
		dial->cx,
		dial->cy,
		r0,
		r1,
		width,
		color
	};
	analog_needle_draw_line(db, &tick_cfg, angle_deg, NULL);
}

/* Bilinear rotated blit from temporary stack buffer onto destination buffer */
static void scale_blit_rotated_label_aa(
	const gxdrawb_t * dst_db,
	float dst_cx,
	float dst_cy,
	const gxdrawb_t * src_db,
	uint_fast16_t src_w,
	uint_fast16_t src_h,
	float angle_deg
	)
{
	const float rad = meter_deg2rad(angle_deg);
	const float cos_a = cosf(rad);
	const float sin_a = sinf(rad);

	const float half_w = 0.5f * (float)src_w;
	const float half_h = 0.5f * (float)src_h;
	const float bound_r = hypotf(half_w, half_h) + 1.5f;

	int_fast16_t x0 = (int_fast16_t)floorf(dst_cx - bound_r);
	int_fast16_t y0 = (int_fast16_t)floorf(dst_cy - bound_r);
	int_fast16_t x1 = (int_fast16_t)ceilf(dst_cx + bound_r);
	int_fast16_t y1 = (int_fast16_t)ceilf(dst_cy + bound_r);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int_fast16_t)dst_db->dx) x1 = (int_fast16_t)dst_db->dx - 1;
	if (y1 >= (int_fast16_t)dst_db->dy) y1 = (int_fast16_t)dst_db->dy - 1;

	for (int_fast16_t py = y0; py <= y1; ++py)
	{
		const float dy = ((float)py + 0.5f) - dst_cy;
		for (int_fast16_t px = x0; px <= x1; ++px)
		{
			const float dx = ((float)px + 0.5f) - dst_cx;

			/* Inverse rotation into source label coordinates */
			const float sx = dx * cos_a + dy * sin_a + half_w - 0.5f;
			const float sy = -dx * sin_a + dy * cos_a + half_h - 0.5f;

			if (sx < -1.0f || sy < -1.0f || sx >= (float)src_w || sy >= (float)src_h)
				continue;

			const int ix0 = (int)floorf(sx);
			const int iy0 = (int)floorf(sy);
			const float fx = sx - (float)ix0;
			const float fy = sy - (float)iy0;

			float acc_a = 0.0f;
			COLORPIP_T sample_col = 0;

			for (int j = 0; j < 2; ++j)
			{
				const int iy = iy0 + j;
				if (iy < 0 || iy >= (int)src_h)
					continue;
				const float wy = (j == 0) ? (1.0f - fy) : fy;

				for (int i = 0; i < 2; ++i)
				{
					const int ix = ix0 + i;
					if (ix < 0 || ix >= (int)src_w)
						continue;
					const float wx = (i == 0) ? (1.0f - fx) : fx;

					const COLORPIP_T p = *colpip_mem_at(src_db, (uint_fast16_t)ix, (uint_fast16_t)iy);
					if (p != COLORPIP_KEY)
					{
						acc_a += wx * wy;
						sample_col = p;
					}
				}
			}

			if (acc_a > 0.01f)
			{
				const uint_fast8_t alpha = (uint_fast8_t)(meter_clampf(acc_a, 0.0f, 1.0f) * 255.0f + 0.5f);
				colpip_blend_pixel(dst_db, px, py, sample_col, alpha);
			}
		}
	}
}

void analog_scale_draw_label(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	float radius,
	float angle_deg,
	const char * text,
	const unifont_t * font,
	COLORPIP_T color
	)
{
	if (db == NULL || dial == NULL || text == NULL || *text == '\0' || font == NULL)
		return;

	uint_fast16_t text_h = 0;
	uint_fast16_t text_w = unifont_textsize(font, text, TEXTSIZE_AUTO, &text_h);
	if (text_w == 0 || text_h == 0)
		return;

	if (GXSIZE(text_w, text_h) > SCALE_LABEL_MAX_PIXELS)
	{
		if (text_h > 64u)
			text_h = 64u;
		text_w = (uint_fast16_t)(SCALE_LABEL_MAX_PIXELS / text_h);
		text_w = (text_w / GXALIGN) * GXALIGN;
		if (text_w == 0)
			return;
	}

	PACKEDCOLORPIP_T stack_buf[SCALE_LABEL_MAX_PIXELS];
	gxdrawb_t tmp_db;
	gxdrawb_initialize(&tmp_db, stack_buf, text_w, text_h);
	colpip_fill(&tmp_db, COLORPIP_KEY);
	unifont_text(&tmp_db, 0, 0, font, text, TEXTSIZE_AUTO, color);

	const float rad = meter_deg2rad(angle_deg);
	const float dst_cx = dial->cx + radius * sinf(rad);
	const float dst_cy = dial->cy - radius * cosf(rad);

	scale_blit_rotated_label_aa(db, dst_cx, dst_cy, &tmp_db, text_w, text_h, angle_deg);
}

void analog_scale_draw_custom(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	const scale_custom_t * cfg
	)
{
	if (db == NULL || dial == NULL || cfg == NULL)
		return;

	if (cfg->sectors != NULL)
	{
		for (uint_fast8_t i = 0; i < cfg->sector_count; ++i)
		{
			analog_scale_draw_sector(db, dial, &cfg->sectors[i]);
		}
	}

	if (cfg->arc_width > 0.0f)
	{
		analog_scale_draw_arc(db, dial, cfg->arc_radius, cfg->arc_width, cfg->start_deg, cfg->end_deg, cfg->arc_color);
	}

	if (cfg->marks != NULL)
	{
		for (uint_fast16_t i = 0; i < cfg->mark_count; ++i)
		{
			const scale_mark_t * m = &cfg->marks[i];
			if (m->tick_len > 0.0f && m->tick_width > 0.0f)
			{
				analog_scale_draw_tick(db, dial, cfg->arc_radius, m->angle_deg, m->tick_len, m->tick_width, cfg->tick_dir, cfg->tick_color);
			}
			if (m->label != NULL && m->label[0] != '\0' && cfg->font != NULL)
			{
				analog_scale_draw_label(db, dial, cfg->arc_radius + m->label_offset, m->angle_deg, m->label, cfg->font, cfg->label_color);
			}
		}
	}
}

void analog_scale_draw_regular(
	const gxdrawb_t * db,
	const analog_dial_t * dial,
	const scale_regular_t * cfg
	)
{
	if (db == NULL || dial == NULL || cfg == NULL || cfg->divisions == 0)
		return;

	if (cfg->sectors != NULL)
	{
		for (uint_fast8_t i = 0; i < cfg->sector_count; ++i)
		{
			analog_scale_draw_sector(db, dial, &cfg->sectors[i]);
		}
	}

	if (cfg->arc_width > 0.0f)
	{
		analog_scale_draw_arc(db, dial, cfg->arc_radius, cfg->arc_width, cfg->start_deg, cfg->end_deg, cfg->arc_color);
	}

	const float step_deg = (cfg->end_deg - cfg->start_deg) / (float)cfg->divisions;
	char label_buf[24];
	uint_fast16_t major_idx = 0;

	for (uint_fast16_t i = 0; i <= cfg->divisions; ++i)
	{
		const float ang = cfg->start_deg + (float)i * step_deg;
		const int is_major = (cfg->major_step > 0 && (i % cfg->major_step) == 0);

		const float tlen = is_major ? cfg->major_tick_len : cfg->minor_tick_len;
		const float twid = is_major ? cfg->major_tick_width : cfg->minor_tick_width;

		if (tlen > 0.0f && twid > 0.0f)
		{
			analog_scale_draw_tick(db, dial, cfg->arc_radius, ang, tlen, twid, cfg->tick_dir, cfg->tick_color);
		}

		if (is_major && cfg->fmt != NULL && cfg->font != NULL)
		{
			const float val = cfg->val_start + (float)major_idx * cfg->val_step;
			snprintf(label_buf, sizeof(label_buf), cfg->fmt, (double)val);
			analog_scale_draw_label(db, dial, cfg->arc_radius + cfg->label_offset, ang, label_buf, cfg->font, cfg->label_color);
			++major_idx;
		}
	}
}

/* =========================================================================
 * NEEDLE & MARKER RENDERING FUNCTIONS
 * ========================================================================= */

static int needle_clip_segment(
	float * x0, float * y0,
	float * x1, float * y1,
	float xmax, float ymax
	)
{
	const float dx = *x1 - *x0;
	const float dy = *y1 - *y0;
	float t0 = 0.0f;
	float t1 = 1.0f;

	const float p[4] = { -dx, dx, -dy, dy };
	const float q[4] = { *x0, xmax - *x0, *y0, ymax - *y0 };

	for (int i = 0; i < 4; ++i)
	{
		if (fabsf(p[i]) < 1e-6f)
		{
			if (q[i] < 0.0f)
				return 0;
		}
		else
		{
			const float r = q[i] / p[i];
			if (p[i] < 0.0f)
			{
				if (r > t1) return 0;
				if (r > t0) t0 = r;
			}
			else
			{
				if (r < t0) return 0;
				if (r < t1) t1 = r;
			}
		}
	}

	const float nx0 = *x0 + t0 * dx;
	const float ny0 = *y0 + t0 * dy;
	const float nx1 = *x0 + t1 * dx;
	const float ny1 = *y0 + t1 * dy;

	*x0 = nx0;
	*y0 = ny0;
	*x1 = nx1;
	*y1 = ny1;
	return 1;
}

static void needle_set_dirty_box(
	const gxdrawb_t * db,
	float min_x, float min_y,
	float max_x, float max_y,
	needle_dirty_rect_t * out_dirty
	)
{
	if (out_dirty == NULL)
		return;

	out_dirty->valid = 0;
	int_fast16_t rx0 = (int_fast16_t)floorf(min_x);
	int_fast16_t ry0 = (int_fast16_t)floorf(min_y);
	int_fast16_t rx1 = (int_fast16_t)ceilf(max_x);
	int_fast16_t ry1 = (int_fast16_t)ceilf(max_y);

	if (rx0 < 0) rx0 = 0;
	if (ry0 < 0) ry0 = 0;
	if (rx1 >= (int_fast16_t)db->dx) rx1 = (int_fast16_t)db->dx - 1;
	if (ry1 >= (int_fast16_t)db->dy) ry1 = (int_fast16_t)db->dy - 1;

	if (rx0 <= rx1 && ry0 <= ry1)
	{
		out_dirty->x = rx0;
		out_dirty->y = ry0;
		out_dirty->w = (uint_fast16_t)(rx1 - rx0 + 1);
		out_dirty->h = (uint_fast16_t)(ry1 - ry0 + 1);
		out_dirty->valid = 1;
	}
}

void analog_needle_draw_line(
	const gxdrawb_t * db,
	const analog_needle_cfg_t * cfg,
	float angle_deg,
	needle_dirty_rect_t * out_dirty
	)
{
	if (out_dirty != NULL)
		out_dirty->valid = 0;

	if (db == NULL || db->buffer == NULL || cfg == NULL || db->dx == 0 || db->dy == 0)
		return;

	const float thickness = (cfg->thickness > 0.2f) ? cfg->thickness : 1.0f;
	const float half_w = thickness * 0.5f;

	const float rad = meter_deg2rad(angle_deg);
	const float sin_a = sinf(rad);
	const float cos_a = cosf(rad);

	float x0 = cfg->cx + cfg->r_start * sin_a;
	float y0 = cfg->cy - cfg->r_start * cos_a;
	float x1 = cfg->cx + cfg->r_end * sin_a;
	float y1 = cfg->cy - cfg->r_end * cos_a;

	if (!needle_clip_segment(&x0, &y0, &x1, &y1, (float)(db->dx - 1u), (float)(db->dy - 1u)))
		return;

	const float seg_dx = x1 - x0;
	const float seg_dy = y1 - y0;
	const float seg_len = hypotf(seg_dx, seg_dy);
	if (seg_len < 1e-4f)
		return;

	const float pad = half_w + 2.0f;
	const float min_x = ((x0 < x1) ? x0 : x1) - pad;
	const float max_x = ((x0 > x1) ? x0 : x1) + pad;
	const float min_y = ((y0 < y1) ? y0 : y1) - pad;
	const float max_y = ((y0 > y1) ? y0 : y1) + pad;
	needle_set_dirty_box(db, min_x, min_y, max_x, max_y, out_dirty);

	const float inv_len = 1.0f / seg_len;
	const float ux = seg_dx * inv_len;
	const float uy = seg_dy * inv_len;

	if (fabsf(seg_dx) >= fabsf(seg_dy))
	{
		const float xs = (x0 < x1) ? x0 : x1;
		const float xe = (x0 > x1) ? x0 : x1;
		const float slope = seg_dy / seg_dx;
		const float y_span = (half_w + 1.0f) / fabsf(ux);

		int_fast16_t ix0 = (int_fast16_t)floorf(xs - half_w - 1.0f);
		int_fast16_t ix1 = (int_fast16_t)ceilf(xe + half_w + 1.0f);
		if (ix0 < 0) ix0 = 0;
		if (ix1 >= (int_fast16_t)db->dx) ix1 = (int_fast16_t)db->dx - 1;

		for (int_fast16_t px = ix0; px <= ix1; ++px)
		{
			const float fpx = (float)px + 0.5f;
			const float y_center = y0 + (fpx - x0) * slope;

			int_fast16_t iy0 = (int_fast16_t)floorf(y_center - y_span);
			int_fast16_t iy1 = (int_fast16_t)ceilf(y_center + y_span);
			if (iy0 < 0) iy0 = 0;
			if (iy1 >= (int_fast16_t)db->dy) iy1 = (int_fast16_t)db->dy - 1;

			for (int_fast16_t py = iy0; py <= iy1; ++py)
			{
				const float rx = fpx - x0;
				const float ry = ((float)py + 0.5f) - y0;

				const float proj = rx * ux + ry * uy;
				const float perp = fabsf(-rx * uy + ry * ux);

				float cap_cov = 1.0f;
				if (proj < 0.0f)
					cap_cov = 1.0f + proj;
				else if (proj > seg_len)
					cap_cov = 1.0f - (proj - seg_len);

				if (cap_cov <= 0.0f)
					continue;
				if (cap_cov > 1.0f)
					cap_cov = 1.0f;

				const float edge_dist = half_w + 0.5f - perp;
				if (edge_dist <= 0.0f)
					continue;

				const float edge_cov = (edge_dist >= 1.0f) ? 1.0f : edge_dist;
				const uint_fast8_t alpha = (uint_fast8_t)(edge_cov * cap_cov * 255.0f + 0.5f);
				colpip_blend_pixel(db, px, py, cfg->color, alpha);
			}
		}
	}
	else
	{
		const float ys = (y0 < y1) ? y0 : y1;
		const float ye = (y0 > y1) ? y0 : y1;
		const float inv_slope = seg_dx / seg_dy;
		const float x_span = (half_w + 1.0f) / fabsf(uy);

		int_fast16_t iy0 = (int_fast16_t)floorf(ys - half_w - 1.0f);
		int_fast16_t iy1 = (int_fast16_t)ceilf(ye + half_w + 1.0f);
		if (iy0 < 0) iy0 = 0;
		if (iy1 >= (int_fast16_t)db->dy) iy1 = (int_fast16_t)db->dy - 1;

		for (int_fast16_t py = iy0; py <= iy1; ++py)
		{
			const float fpy = (float)py + 0.5f;
			const float x_center = x0 + (fpy - y0) * inv_slope;

			int_fast16_t ix0 = (int_fast16_t)floorf(x_center - x_span);
			int_fast16_t ix1 = (int_fast16_t)ceilf(x_center + x_span);
			if (ix0 < 0) ix0 = 0;
			if (ix1 >= (int_fast16_t)db->dx) ix1 = (int_fast16_t)db->dx - 1;

			for (int_fast16_t px = ix0; px <= ix1; ++px)
			{
				const float rx = ((float)px + 0.5f) - x0;
				const float ry = fpy - y0;

				const float proj = rx * ux + ry * uy;
				const float perp = fabsf(-rx * uy + ry * ux);

				float cap_cov = 1.0f;
				if (proj < 0.0f)
					cap_cov = 1.0f + proj;
				else if (proj > seg_len)
					cap_cov = 1.0f - (proj - seg_len);

				if (cap_cov <= 0.0f)
					continue;
				if (cap_cov > 1.0f)
					cap_cov = 1.0f;

				const float edge_dist = half_w + 0.5f - perp;
				if (edge_dist <= 0.0f)
					continue;

				const float edge_cov = (edge_dist >= 1.0f) ? 1.0f : edge_dist;
				const uint_fast8_t alpha = (uint_fast8_t)(edge_cov * cap_cov * 255.0f + 0.5f);
				colpip_blend_pixel(db, px, py, cfg->color, alpha);
			}
		}
	}
}

void analog_needle_draw_diamond(
	const gxdrawb_t * db,
	const analog_diamond_cfg_t * cfg,
	float angle_deg,
	needle_dirty_rect_t * out_dirty
	)
{
	if (out_dirty != NULL)
		out_dirty->valid = 0;

	if (db == NULL || db->buffer == NULL || cfg == NULL || db->dx == 0 || db->dy == 0)
		return;

	const float half_h = 0.5f * (cfg->r_outer - cfg->r_inner);
	const float half_w = cfg->half_width;
	if (half_h <= 0.2f || half_w <= 0.2f)
		return;

	const float r_mid = 0.5f * (cfg->r_inner + cfg->r_outer);
	const float rad = meter_deg2rad(angle_deg);
	const float ux = sinf(rad);
	const float uy = -cosf(rad);

	const float mcx = cfg->cx + r_mid * ux;
	const float mcy = cfg->cy + r_mid * uy;
	const float bw = (cfg->border_width > 0.0f) ? cfg->border_width : 0.0f;
	const float bound_r = hypotf(half_h, half_w) + bw + 2.0f;

	needle_set_dirty_box(db, mcx - bound_r, mcy - bound_r, mcx + bound_r, mcy + bound_r, out_dirty);

	int_fast16_t x0 = (int_fast16_t)floorf(mcx - bound_r);
	int_fast16_t y0 = (int_fast16_t)floorf(mcy - bound_r);
	int_fast16_t x1 = (int_fast16_t)ceilf(mcx + bound_r);
	int_fast16_t y1 = (int_fast16_t)ceilf(mcy + bound_r);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx - 1;
	if (y1 >= (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy - 1;

	/* Normal vector to diamond edge in (along-ray, perp-to-ray) coordinates */
	const float edge_len = hypotf(half_h, half_w);
	const float nx = half_w / edge_len;
	const float ny = half_h / edge_len;
	const float edge_offset = (half_h * half_w) / edge_len;

	for (int_fast16_t py = y0; py <= y1; ++py)
	{
		const float dy = ((float)py + 0.5f) - mcy;
		for (int_fast16_t px = x0; px <= x1; ++px)
		{
			const float dx = ((float)px + 0.5f) - mcx;

			const float along = fabsf(dx * ux + dy * uy);
			const float perp = fabsf(-dx * uy + dy * ux);

			const float sdf = along * nx + perp * ny - edge_offset;
			if (sdf >= 0.5f)
				continue;

			const float cov = meter_clampf(0.5f - sdf, 0.0f, 1.0f);
			COLORPIP_T col = cfg->fill_color;

			if (bw > 0.0f && sdf > -(bw + 0.5f))
			{
				if ((sdf + bw + 0.5f) > 0.5f)
					col = cfg->border_color;
			}

			const uint_fast8_t alpha = (uint_fast8_t)(cov * 255.0f + 0.5f);
			colpip_blend_pixel(db, px, py, col, alpha);
		}
	}
}

void analog_needle_draw_triangle(
	const gxdrawb_t * db,
	const analog_triangle_cfg_t * cfg,
	float angle_deg,
	needle_dirty_rect_t * out_dirty
	)
{
	if (out_dirty != NULL)
		out_dirty->valid = 0;

	if (db == NULL || db->buffer == NULL || cfg == NULL || db->dx == 0 || db->dy == 0)
		return;

	const float signed_h = cfg->r_tip - cfg->r_base;
	const float height = fabsf(signed_h);
	const float half_w = cfg->half_width;
	if (height <= 0.2f || half_w <= 0.2f)
		return;

	const float dir_sign = (signed_h >= 0.0f) ? 1.0f : -1.0f;
	const float r_mid = 0.5f * (cfg->r_base + cfg->r_tip);
	const float rad = meter_deg2rad(angle_deg);
	const float ux = sinf(rad);
	const float uy = -cosf(rad);

	const float mcx = cfg->cx + r_mid * ux;
	const float mcy = cfg->cy + r_mid * uy;
	const float bw = (cfg->border_width > 0.0f) ? cfg->border_width : 0.0f;
	const float bound_r = hypotf(0.5f * height, half_w) + bw + 2.0f;

	needle_set_dirty_box(db, mcx - bound_r, mcy - bound_r, mcx + bound_r, mcy + bound_r, out_dirty);

	int_fast16_t x0 = (int_fast16_t)floorf(mcx - bound_r);
	int_fast16_t y0 = (int_fast16_t)floorf(mcy - bound_r);
	int_fast16_t x1 = (int_fast16_t)ceilf(mcx + bound_r);
	int_fast16_t y1 = (int_fast16_t)ceilf(mcy + bound_r);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int_fast16_t)db->dx) x1 = (int_fast16_t)db->dx - 1;
	if (y1 >= (int_fast16_t)db->dy) y1 = (int_fast16_t)db->dy - 1;

	const float side_len = hypotf(height, half_w);
	const float nx = half_w / side_len;
	const float ny = height / side_len;
	const float side_offset = (height * half_w) / side_len;

	for (int_fast16_t py = y0; py <= y1; ++py)
	{
		const float dy = ((float)py + 0.5f) - cfg->cy;
		for (int_fast16_t px = x0; px <= x1; ++px)
		{
			const float dx = ((float)px + 0.5f) - cfg->cx;

			/* Distance from base along pointing direction: u in [0 .. height] */
			const float r_proj = dx * ux + dy * uy;
			const float u = (r_proj - cfg->r_base) * dir_sign;
			const float perp = fabsf(-dx * uy + dy * ux);

			const float d_base = -u;
			const float d_side = u * nx + perp * ny - side_offset;
			const float sdf = (d_base > d_side) ? d_base : d_side;

			if (sdf >= 0.5f)
				continue;

			const float cov = meter_clampf(0.5f - sdf, 0.0f, 1.0f);
			COLORPIP_T col = cfg->fill_color;

			if (bw > 0.0f && sdf > -(bw + 0.5f))
			{
				if ((sdf + bw + 0.5f) > 0.5f)
					col = cfg->border_color;
			}

			const uint_fast8_t alpha = (uint_fast8_t)(cov * 255.0f + 0.5f);
			colpip_blend_pixel(db, px, py, col, alpha);
		}
	}
}

void analog_needle_restore_bg(
	const gxdrawb_t * dst_db,
	const gxdrawb_t * bg_db,
	const needle_dirty_rect_t * dirty
	)
{
	if (dst_db == NULL || bg_db == NULL || dirty == NULL || !dirty->valid)
		return;

	colpip_bitblt(
		dst_db->cachebase, dst_db->cachesize,
		dst_db, (uint_fast16_t)dirty->x, (uint_fast16_t)dirty->y,
		bg_db->cachebase, bg_db->cachesize,
		bg_db, (uint_fast16_t)dirty->x, (uint_fast16_t)dirty->y,
		dirty->w, dirty->h,
		BITBLT_FLAG_NONE, 0
	);
}
