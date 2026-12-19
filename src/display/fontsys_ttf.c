/* $Id$ */
//
// HF Dream Receiver Project
// Author: Genadi Zavidovskii mgs2001@mail.ru
// UA1ARN
//
// TrueType (.ttf) embedded binary font support via stb_truetype
//

#include "hardware.h"

#if LCDMODE_LTDC || WITHTOUCHGUI

#include "formats.h"
#include "display.h"
#include "fontsys.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

/* =========================================================================
 * Static arena allocator for stb_truetype (no malloc/free required)
 * ========================================================================= */
#ifndef STBTT_STATIC_HEAP_SIZE
#define STBTT_STATIC_HEAP_SIZE (64u * 1024u)
#endif

static uint8_t stbtt_static_heap[STBTT_STATIC_HEAP_SIZE] __attribute__((aligned(8)));
static size_t stbtt_static_offset = 0;

static void * stbtt_static_malloc(size_t size, void * userdata)
{
	(void) userdata;
	const size_t aligned_size = (size + 7u) & ~(size_t) 7u;
	if (stbtt_static_offset + aligned_size > sizeof(stbtt_static_heap))
	{
		ASSERT(0);
		return NULL;
	}
	void * const ptr = & stbtt_static_heap[stbtt_static_offset];
	stbtt_static_offset += aligned_size;
	return ptr;
}

static void stbtt_static_free(void * ptr, void * userdata)
{
	(void) ptr;
	(void) userdata;
}

/* Reset static scratch memory after single glyph rasterization */
static void stbtt_static_reset(void)
{
	stbtt_static_offset = 0;
}

/* Configure stb_truetype to use standard C math and static scratch allocator */
#define STBTT_ifloor(x)   ((int) floorf(x))
#define STBTT_iceil(x)    ((int) ceilf(x))
#define STBTT_sqrt(x)     sqrtf(x)
#define STBTT_pow(x,y)    powf(x,y)
#define STBTT_fmod(x,y)   fmodf(x,y)
#define STBTT_cos(x)      cosf(x)
#define STBTT_acos(x)     acosf(x)
#define STBTT_fabs(x)     fabsf(x)
#define STBTT_malloc(x,u) stbtt_static_malloc((x), (u))
#define STBTT_free(x,u)   stbtt_static_free((x), (u))
#define STBTT_assert(x)   ASSERT(x)

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

typedef struct ttffont_data_tag
{
	uint8_t initialized;
	stbtt_fontinfo info;
	float scale;
	int16_t baseline;
	int16_t height;
} ttffont_data_t;

/* Lazy initialization of stbtt_fontinfo and vertical metrics */
static const ttffont_data_t * ttffont_preparedata(const unifont_t * font)
{
	ttffont_data_t * const data = (ttffont_data_t *) font->fontdata;
	if (! data->initialized)
	{
		const hftrx_TTFfont_t * const ttffont = (const hftrx_TTFfont_t *) font->fontraster;
		const int offset = stbtt_GetFontOffsetForIndex(ttffont->data, 0);
		if (offset >= 0 && stbtt_InitFont(& data->info, ttffont->data, offset))
		{
			int ascent = 0, descent = 0, lineGap = 0;
			int x0 = 0, y0 = 0, x1 = 0, y1 = 0;

			stbtt_GetFontVMetrics(& data->info, & ascent, & descent, & lineGap);

			/* 1. Scale by cap-height ('H') so uppercase/digits match pixel_height */
			if (stbtt_GetCodepointBox(& data->info, 'H', & x0, & y0, & x1, & y1) && (y1 - y0) > 0)
				data->scale = ttffont->pixel_height / (float) (y1 - y0);
			else
				data->scale = stbtt_ScaleForPixelHeight(& data->info, ttffont->pixel_height);

			/* 2. Compute baseline from full ascent to prevent upward clipping above ypix */
			data->baseline = (int16_t) ceilf(ascent * data->scale);
			data->height = (int16_t) ceilf((ascent - descent) * data->scale);
			if (data->height <= 0)
				data->height = (int16_t) ceilf(ttffont->pixel_height);
		}
		data->initialized = 1;
	}
	return data;
}

/* Convert single-byte character (ASCII + CP1251 Cyrillic) to Unicode codepoint */
static uint32_t ttffont_char_to_unicode(char cc)
{
	const uint8_t c = (uint8_t) cc;
	if (c < 0x80u)
		return c;
	if (c >= 0xC0u)
		return 0x0410u + (c - 0xC0u); /* CP1251 А..я -> U+0410..U+044F */
	if (c == 0xA8u)
		return 0x0401u; /* Ё */
	if (c == 0xB8u)
		return 0x0451u; /* ё */
	return c;
}

/* Decode character into TrueType glyph index (returns UINT16_MAX if missing) */
static uint_fast16_t
ttffont_decode(const unifont_t * font, char cc)
{
	const ttffont_data_t * const data = ttffont_preparedata(font);
	if (data->scale <= 0.0f)
		return UINT16_MAX;

	const uint32_t codepoint = ttffont_char_to_unicode(cc);
	const int glyph_index = stbtt_FindGlyphIndex(& data->info, (int) codepoint);
	if (glyph_index <= 0 || glyph_index >= UINT16_MAX)
		return UINT16_MAX;

	return (uint_fast16_t) glyph_index;
}

/* Total number of glyphs in the TrueType font */
static uint_fast16_t
ttffont_totalci(const unifont_t * font)
{
	const ttffont_data_t * const data = ttffont_preparedata(font);
	if (data->scale <= 0.0f)
		return 0;

	return (data->info.numGlyphs > UINT16_MAX) ? UINT16_MAX : (uint_fast16_t) data->info.numGlyphs;
}

/* Horizontal advance width of glyph ci in pixels */
static int_fast32_t
ttffont_width(const unifont_t * font, uint_fast16_t ci)
{
	if (ci == UINT16_MAX)
		return 0;

	const ttffont_data_t * const data = ttffont_preparedata(font);
	if (data->scale <= 0.0f)
		return 0;

	int advanceWidth = 0, leftSideBearing = 0;
	stbtt_GetGlyphHMetrics(& data->info, (int) ci, & advanceWidth, & leftSideBearing);
	const int adv_px = (int) (advanceWidth * data->scale + 0.5f);
	return (adv_px > 255) ? 255u : (uint_fast8_t) adv_px;
}

/* Vertical line height in pixels */
static int_fast32_t
ttffont_height(const unifont_t * font)
{
	const ttffont_data_t * const data = ttffont_preparedata(font);
	return (data->height > 255) ? 255u : (uint_fast8_t) data->height;
}

/* Render anti-aliased glyph ci into target gxdrawb_t buffer */
static int_fast32_t
ttffont_render_char(
	const gxdrawb_t * db,
	int_fast32_t xpix, int_fast32_t ypix,
	const unifont_t * font,
	uint_fast16_t ci,
	COLORPIP_T fg
	)
{
	if (ci == UINT16_MAX)
		return xpix;

	const ttffont_data_t * const data = ttffont_preparedata(font);
	if (data->scale <= 0.0f)
		return xpix;

	int advanceWidth = 0, leftSideBearing = 0;
	stbtt_GetGlyphHMetrics(& data->info, (int) ci, & advanceWidth, & leftSideBearing);
	const int_fast32_t next_x = xpix + (advanceWidth * data->scale + 0.5f);

	stbtt_static_reset();

	int gw = 0, gh = 0, xoff = 0, yoff = 0;
	uint8_t * const bitmap = stbtt_GetGlyphBitmap(
		& data->info,
		data->scale, data->scale,
		(int) ci,
		& gw, & gh, & xoff, & yoff
		);

	if (bitmap != NULL)
	{
		const uint_fast8_t fg_alpha = COLORPIP_A(fg);
		const int_fast32_t dst_x0 = (int_fast16_t) xpix + xoff;
		const int_fast32_t dst_y0 = (int_fast16_t) ypix + data->baseline + yoff;

		for (int_fast32_t row = 0; row < gh; ++ row)
		{
			const int_fast32_t py = dst_y0 + row;
			if (py < 0 || py >= db->dy)
				continue;

			const uint8_t * const src_row = bitmap + row * gw;
			for (int_fast32_t col = 0; col < gw; ++ col)
			{
				const int_fast32_t px = dst_x0 + col;
				if (px < 0 || px >= db->dx)
					continue;

				const uint8_t cov = src_row [col];
				if (cov != 0)
				{
					const uint_fast8_t a = (uint_fast8_t) ((cov * fg_alpha + 127u) / 255u);
					if (a > 0)
					{
						PACKEDCOLORPIP_T * const dst = colpip_mem_at(db, px, py);
						colpip_blend_pixel_unchecked(dst, fg, a);
					}
				}
			}
		}
		stbtt_FreeBitmap(bitmap, NULL);
	}

	stbtt_static_reset();

	return next_x;
}

/* =========================================================================
 * Example font instance declaration
 * ========================================================================= */
#if 1

/* Include compiled binary array:
 * static const uint8_t my_font_ttf[] = { 0x00, 0x01, ... };
 */
#include "fonts_ttf/Eurostile_ttf.h"

static const hftrx_TTFfont_t ttfdesc_Eurostile_ttf_14 =
{
	.data = Eurostile_ttf,
	.size = sizeof Eurostile_ttf,
	.pixel_height = 14.0f
};

static const hftrx_TTFfont_t ttfdesc_Eurostile_ttf_24 =
{
	.data = Eurostile_ttf,
	.size = sizeof Eurostile_ttf,
	.pixel_height = 24.0f
};

static const hftrx_TTFfont_t ttfdesc_Eurostile_ttf_40 =
{
	.data = Eurostile_ttf,
	.size = sizeof Eurostile_ttf,
	.pixel_height = 40.0f
};

static ttffont_data_t unifontdata_Eurostile_ttf_14;

const unifont_t unifont_Eurostile_ttf_14_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_Eurostile_ttf_14,
	.fontdata = & unifontdata_Eurostile_ttf_14,
	.label = "Eurostile_ttf_14_raw"
};

static ttffont_data_t unifontdata_Eurostile_ttf_24;

const unifont_t unifont_Eurostile_ttf_24_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_Eurostile_ttf_24,
	.fontdata = & unifontdata_Eurostile_ttf_24,
	.label = "Eurostile_ttf_24_raw"
};

static ttffont_data_t unifontdata_Eurostile_ttf_40;

const unifont_t unifont_Eurostile_ttf_40_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_Eurostile_ttf_40,
	.fontdata = & unifontdata_Eurostile_ttf_40,
	.label = "Eurostile_ttf_40_raw"
};

/* Include compiled binary array:
 * static const uint8_t my_font_ttf[] = { 0x00, 0x01, ... };
 */
#include "fonts_ttf/DejaVuSansMono_ttf.h"

static const hftrx_TTFfont_t ttfdesc_DejaVuSansMono_Bold_ttf_14 =
{
	.data = DejaVuSansMono_ttf,
	.size = sizeof DejaVuSansMono_ttf,
	.pixel_height = 14.0f
};

static const hftrx_TTFfont_t ttfdesc_DejaVuSansMono_Bold_ttf_24 =
{
	.data = DejaVuSansMono_ttf,
	.size = sizeof DejaVuSansMono_ttf,
	.pixel_height = 24.0f
};

static const hftrx_TTFfont_t ttfdesc_DejaVuSansMono_Bold_ttf_55 =
{
	.data = DejaVuSansMono_ttf,
	.size = sizeof DejaVuSansMono_ttf,
	.pixel_height = 55.0f
};

static const hftrx_TTFfont_t ttfdesc_DejaVuSansMono_Bold_ttf_40 =
{
	.data = DejaVuSansMono_ttf,
	.size = sizeof DejaVuSansMono_ttf,
	.pixel_height = 40.0f
};

static ttffont_data_t unifontdata_DejaVuSansMono_Bold_ttf_55;

const unifont_t unifont_DejaVuSansMono_Bold_ttf_55_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_DejaVuSansMono_Bold_ttf_55,
	.fontdata = & unifontdata_DejaVuSansMono_Bold_ttf_55,
	.label = "DejaVuSansMono_Bold_ttf_55_raw"
};

static ttffont_data_t unifontdata_DejaVuSansMono_Bold_ttf_40;

const unifont_t unifont_DejaVuSansMono_Bold_ttf_40_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_DejaVuSansMono_Bold_ttf_40,
	.fontdata = & unifontdata_DejaVuSansMono_Bold_ttf_40,
	.label = "DejaVuSansMono_Bold_ttf_40_raw"
};

static ttffont_data_t unifontdata_DejaVuSansMono_Bold_ttf_24;

const unifont_t unifont_DejaVuSansMono_Bold_ttf_24_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_DejaVuSansMono_Bold_ttf_24,
	.fontdata = & unifontdata_DejaVuSansMono_Bold_ttf_24,
	.label = "DejaVuSansMono_Bold_ttf_24_raw"
};

static ttffont_data_t unifontdata_DejaVuSansMono_Bold_ttf_14;

const unifont_t unifont_DejaVuSansMono_Bold_ttf_14_raw =
{
	.decode = ttffont_decode,
	.totalci = ttffont_totalci,
	.font_drawwidthci = ttffont_width,
	.font_drawheight = ttffont_height,
	.font_drawci = ttffont_render_char,
	//
	.fontraster = & ttfdesc_DejaVuSansMono_Bold_ttf_14,
	.fontdata = & unifontdata_DejaVuSansMono_Bold_ttf_14,
	.label = "DejaVuSansMono_Bold_ttf_14_raw"
};

#endif

#endif /* LCDMODE_LTDC || WITHTOUCHGUI */
