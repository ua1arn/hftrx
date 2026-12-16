/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//
#include "hardware.h"

#if LCDMODE_LTDC || WITHTOUCHGUI

#include "formats.h"
#include "fontsys.h"

#include <string.h>

// Используется при выводе на графический индикатор,
// transparent background - не меняем цвет фона.
uint_fast16_t
unifont_text(
	const gxdrawb_t * db,
	int_fast32_t xpix,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t ypix,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	const unifont_t * font,
	const char * s,
	size_t slength,		// количество символов для печати или TEXTSIZE_AUTO - если до '\0'
	COLORPIP_T fg		// цвет вывода текста
	)
{
	ASSERT(s != NULL);
    slength = (slength == TEXTSIZE_AUTO) ? strlen(s) : slength;
	while (slength --)
	{
		xpix = font->font_drawci(db, xpix, ypix, font, font->decode(font, * s ++), fg);
	}
	return xpix;
}

// получить оба размера текстовой строки
uint_fast16_t
unifont_textsize(
	const unifont_t * font,
	const char * s,
	size_t slength,		// количество символов для печати или TEXTSIZE_AUTO - если до '\0'
	uint_fast16_t * height
	)
{
	uint_fast16_t w = 0;
	ASSERT(font);
	ASSERT(s);
	ASSERT(height);

	slength = (slength == TEXTSIZE_AUTO) ? strlen(s) : slength;
	* height = font->font_drawheight(font);
	while (slength --)
		w += font->font_drawwidthci(font, font->decode(font, * s ++));
	return w;
}

// *********************************************************************************************************************


typedef struct ufcache_tag
{
	int32_t cellw;	// размер поля символа по горизонтали
	int32_t cellh;	// размер поля символа по вертикали
	PACKEDCOLORPIP_T * rendered;	// буфер
	gxdrawb_t dbv;
	PACKEDCOLORPIP_T fg;	// цыет символа, использовавшийся при создании алманаха
	PACKEDCOLORPIP_T bg;	// цыет фона, использовавшийся при создании алманаха
} ufcache_t;

static uint_fast16_t ufcached_decode(const struct unifont_tag * font, char cc)
{
	const unifont_t * const pf = (const unifont_t *) font->fontraster;	// parent unifont_t object
	return pf->decode(pf, cc);
}

static uint_fast16_t ufcached_totalci(const struct unifont_tag * font)
{
	const unifont_t * const pf = (const unifont_t *) font->fontraster;	// parent unifont_t object
	ASSERT(pf->totalci);
	return pf->totalci(pf);
}

static int_fast32_t ufcached_drawwidth(const struct unifont_tag * font, uint_fast16_t ci)	// ширина в пиксеях данного символа (может быть меньше чем поле width)
{
	const unifont_t * const pf = (const unifont_t *) font->fontraster;	// parent unifont_t object
	return pf->font_drawwidthci(pf, ci);
}

static int_fast32_t ufcached_drawheight(const struct unifont_tag * font)	// высота в пикселях (се символы шрифта одной высоты)
{
	const unifont_t * const pf = (const unifont_t *) font->fontraster;	// parent unifont_t object
	return pf->font_drawheight(pf);
}

static int_fast32_t ufcached_drawci(const gxdrawb_t * db, int_fast32_t xpix, int_fast32_t ypix, const struct unifont_tag * font, uint_fast16_t ci, COLORPIP_T fg)
{
	const unifont_t * const pf = (const unifont_t *) font->fontraster;	// parent unifont_t object
#if WITHPRERENDER
	ufcache_t * const cache = (ufcache_t *) font->fontdata;
	const uint_fast16_t width2 = pf->font_drawwidthci(pf, ci);	// number of bits (start from LSB first byte in raster)
	if (cache->rendered && width2)
	{
		// для случая когда горизонтальные пиксели в видеопямяти располагаются подряд
		/* копируем изображение БЕЗ цветового ключа */
		/* dcache_clean исходного изображения уже выполнено при построении изображения. */
		colpip_bitblt(
				db->cachebase, db->cachesize,
				db,
				xpix, ypix,	// координаты в окне получатля
				cache->dbv.cachebase, 0 * cache->dbv.cachesize,
				& cache->dbv,
				ci * cache->cellw, 0,	// координаты окна источника
				width2, cache->cellh, // размер окна источника
				BITBLT_FLAG_NONE, COLORPIP_KEY
				);

		return xpix + width2;
	}

#endif /* WITHPRERENDER */

	return pf->font_drawci(db, xpix, ypix, pf, ci, fg);

}

// предварительныый рендеринг всех символов шрифта
static void ufcached_prerender(const unifont_t * font, COLORPIP_T fg, COLORPIP_T bg)
{
	const unifont_t * const pf = (const unifont_t *) font->fontraster;	// parent unifont_t object
	ufcache_t * const cache = (ufcache_t *) font->fontdata;
	const uint_fast16_t cicount = pf->totalci(pf);
	int_fast32_t w;
	uint_fast16_t ci;
	for (ci = 0, w = 0; ci < cicount; ++ ci)
	{
		w = slmax32(w, pf->font_drawwidthci(pf, ci));
	}
	cache->cellw = w;	// самый большой размер
	cache->cellh = pf->font_drawheight(pf);
	cache->fg = fg;
	cache->bg = bg;
	cache->rendered = NULL;

	PACKEDCOLORPIP_T * const b = (PACKEDCOLORPIP_T *) aligned_alloc(DCACHEROWSIZE, GXSIZE(cache->cellw * cicount, cache->cellh) * sizeof (PACKEDCOLORPIP_T));
	ASSERT(b);
	if (b == NULL)
		return;
	cache->rendered = b;
	gxdrawb_initialize(& cache->dbv, b, cache->cellw * cicount, cache->cellh);
	// заполнение фона
	colpip_fillrect(& cache->dbv, 0, 0, cache->cellw * cicount, cache->cellh, bg);	/* при alpha==0 все биты цвета становятся 0 */

	uint_fast16_t xpix = 0;
	for (ci = 0; ci < cicount; ++ ci, xpix += cache->cellw)
	{
		const uint_fast16_t ypix = 0;
		pf->font_drawci(& cache->dbv, xpix, ypix, pf, ci, fg);
		display_do_AA(& cache->dbv, xpix, ypix, pf->font_drawwidthci(pf, ci), cache->cellh);
	}
	dcache_clean(cache->dbv.cachebase, cache->dbv.cachesize);
}

// Шрифты, использующие предваритеотное создание альманаха всех символов
static ufcache_t unifont_big0;
const unifont_t unifont_big =
{
	.decode = ufcached_decode,
	.totalci = ufcached_totalci,
	.font_drawwidthci = ufcached_drawwidth,
	.font_drawheight = ufcached_drawheight,
	.font_drawci = ufcached_drawci,
	//
	.fontraster = & unifont_big_raw,	// "fonts/adafruit_36x54.h"
	//.fontraster = & unifont_Eurostile_ttf_40_raw,
	.fontdata = & unifont_big0,
	.label = "unifont_big"
};

static ufcache_t unifont_half0;
const unifont_t unifont_half =
{
	.decode = ufcached_decode,
	.totalci = ufcached_totalci,
	.font_drawwidthci = ufcached_drawwidth,
	.font_drawheight = ufcached_drawheight,
	.font_drawci = ufcached_drawci,
	//
	.fontraster = & unifont_half_raw,	// "fonts/adafruit_28x54.h"
	//.fontraster = & unifont_Eurostile_ttf_40_raw,
	.fontdata = & unifont_half0,
	.label = "unifont_half"
};

static ufcache_t unifont_big20;
const unifont_t unifont_big2 =
{
	.decode = ufcached_decode,
	.totalci = ufcached_totalci,
	.font_drawwidthci = ufcached_drawwidth,
	.font_drawheight = ufcached_drawheight,
	.font_drawci = ufcached_drawci,
	//
	.fontraster = & unifont_big2_raw,	// "fonts/adafruit_27x40.h"
	//.fontraster = & unifont_Eurostile_ttf_24_raw,
	.fontdata = & unifont_big20,
	.label = "unifont_big2"
};

static ufcache_t unifont_half20;
const unifont_t unifont_half2 =
{
	.decode = ufcached_decode,
	.totalci = ufcached_totalci,
	.font_drawwidthci = ufcached_drawwidth,
	.font_drawheight = ufcached_drawheight,
	.font_drawci = ufcached_drawci,
	//
	.fontraster = & unifont_half2_raw,	// "fonts/adafruit_21x40.h"
	//.fontraster = & unifont_Eurostile_ttf_24_raw,
	.fontdata = & unifont_half20,
	.label = "unifont_half2"
};


void rendered_value_big_initialize(const gxstyle_t * gxstyle, const gxstyle_t * gxstyle2)
{
#if WITHPRERENDER
	const COLORPIP_T fg = gxstyle->textcolor;
	const COLORPIP_T bg = gxstyle->bgcolor;
	const COLORPIP_T fg2 = gxstyle2->textcolor;
	const COLORPIP_T bg2 = gxstyle2->bgcolor;

	ufcached_prerender(& unifont_big, fg, bg);
	ufcached_prerender(& unifont_half, fg, bg);
	ufcached_prerender(& unifont_big2, fg2, bg2);
	ufcached_prerender(& unifont_half2, fg2, bg2);
#endif /* WITHPRERENDER */
}

#endif /* LCDMODE_LTDC || WITHTOUCHGUI */

// **********************************

