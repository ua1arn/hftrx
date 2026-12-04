#include "display_blend.h"

void colpip_blend_pixel_unchecked(
	PACKEDCOLORPIP_T * dst,
	COLORPIP_T fg_color,
	uint_fast8_t alpha
	)
{
	if (alpha == 0)
		return;

	if (alpha == 255)
	{
		*dst = (PACKEDCOLORPIP_T)fg_color;
		return;
	}

	const COLORPIP_T bg = (COLORPIP_T)(*dst);
	const uint_fast16_t inv_a = 255u - alpha;

	const uint_fast8_t r = (uint_fast8_t)((COLORPIP_R(fg_color) * alpha + COLORPIP_R(bg) * inv_a + 127u) / 255u);
	const uint_fast8_t g = (uint_fast8_t)((COLORPIP_G(fg_color) * alpha + COLORPIP_G(bg) * inv_a + 127u) / 255u);
	const uint_fast8_t b = (uint_fast8_t)((COLORPIP_B(fg_color) * alpha + COLORPIP_B(bg) * inv_a + 127u) / 255u);

#if LCDMODE_ARGB8888 || LCDMODE_BGRA8888
	const uint_fast8_t bg_a = COLORPIP_A(bg);
	const uint_fast8_t out_a = (uint_fast8_t)(alpha + ((bg_a * inv_a + 127u) / 255u));
	*dst = (PACKEDCOLORPIP_T)TFTALPHA(out_a, COLOR24(r, g, b));
#elif LCDMODE_LTDC_L24
	PACKEDCOLORPIP_T px;
	px.r = r;
	px.g = g;
	px.b = b;
	*dst = px;
#else
	*dst = (PACKEDCOLORPIP_T)TFTRGB(r, g, b);
#endif
}

void colpip_blend_pixel(
	const gxdrawb_t * db,
	int_fast16_t x,
	int_fast16_t y,
	COLORPIP_T fg_color,
	uint_fast8_t alpha
	)
{
	if (db == NULL || db->buffer == NULL || alpha == 0)
		return;

	if ((uint_fast16_t)x >= db->dx || (uint_fast16_t)y >= db->dy)
		return;

	PACKEDCOLORPIP_T * dst = colpip_mem_at(db, (uint_fast16_t)x, (uint_fast16_t)y);
	colpip_blend_pixel_unchecked(dst, fg_color, alpha);
}
