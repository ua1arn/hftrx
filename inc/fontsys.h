/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#ifndef INC_FONTSYS_H_
#define INC_FONTSYS_H_


#include "hardware.h"	/* зависящие от процессора функции работы с портами */

#include "src/display/display.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

//--------------------------------------------------------------
// Структура шрифта одного размера (не более 16 пикселей шириной)
//--------------------------------------------------------------
typedef struct UB_Font_t {
  const uint16_t *table; // Таблица с данными
  uint16_t width;        // Ширина символа (в пикселях)
  uint16_t height;       // Высота символа (в пикселях)
}UB_Font;


//--------------------------------------------------------------
// Структура шрифта одного размера (не более 32 пикселей шириной)
//--------------------------------------------------------------
typedef struct UB_Font32_t {
  const uint32_t *table; // Таблица с данными
  uint16_t width;        // Ширина символа (в пикселях)
  uint16_t height;       // Высота символа (в пикселях)
}UB_Font32;

//--------------------------------------------------------------
// Структура пропорционального шрифта (не более 16 пикселей шириной)
//--------------------------------------------------------------
typedef struct UB_pFont_t {
  const uint16_t *table; // Таблица с данными
  uint16_t height;       // Высота символа (в пикселях)
  uint16_t first_char;   // Первый символ  (Ascii код)
  uint16_t last_char;    // Последний символ (Ascii код)
}UB_pFont;

//--------------------------------------------------------------
// Структура пропорционального шрифта (не более 32 пикселей шириной)
//--------------------------------------------------------------
typedef struct UB_pFont32_t {
  const uint32_t *table; // Таблица с данными
  uint16_t height;       // Высота символа (в пикселях)
  uint16_t first_char;   // Первый символ  (Ascii код)
  uint16_t last_char;    // Последний символ (Ascii код)
}UB_pFont32;


// Поддержка шрифтов Adafruit-GFX-Library
//	https://github.com/adafruit/Adafruit-GFX-Library.git

typedef struct hftrx_GFXglyph_tag
{
	uint16_t bitmapOffset; ///< Pointer into GFXfont->bitmap
	uint8_t width;         ///< Bitmap dimensions in pixels
	uint8_t height;        ///< Bitmap dimensions in pixels
	uint8_t xAdvance;      ///< Distance to advance cursor (x axis)
	int8_t xOffset;        ///< X dist from cursor pos to UL corner
	int8_t yOffset;        ///< Y dist from cursor pos to UL corner
} hftrx_GFXglyph_t;

typedef struct hftrx_GFXfont_tag
{
	uint8_t *bitmap;  ///< Glyph bitmaps, concatenated
	hftrx_GFXglyph_t *glyph;  ///< Glyph array
	uint16_t first;   ///< ASCII extents (first char)
	uint16_t last;    ///< ASCII extents (last char)
	uint8_t yAdvance; ///< Newline distance (Y axis)
} hftrx_GFXfont_t;


// Готовые шрифты
extern UB_pFont gothic_12x16_p;
extern UB_Font gothic_11x13;

typedef struct gxdrawb_tag gxdrawb_t;

typedef struct unifont_tag
{
	uint_fast16_t (* decode)(const struct unifont_tag * font, char cc);	// получение ci
	uint_fast16_t (* totalci)(const struct unifont_tag * font);	// количество символов
	uint_fast8_t (* font_drawwidthci)(const struct unifont_tag * font, uint_fast16_t ci);	// ширина в пиксеях данного символа на экране
	uint_fast8_t (* font_drawheight)(const struct unifont_tag * font);	// высота в пикселях на экране (все символы шрифта одной высоты)
	uint_fast16_t (* font_drawci)(const gxdrawb_t * db, uint_fast16_t xpix, uint_fast16_t ypix, const struct unifont_tag * font, uint_fast16_t ci, COLORPIP_T fg);
	const void * fontraster;		// начало знакогенератора в памяти
	void * fontdata;			// например, для adafruint требуется место с предрасчитаной высотой шрифта и смещением baseline
	const char * label;		// название для диагностики
} unifont_t;
// Поддержка шрифтов TrueType (.ttf) через stb_truetype
typedef struct hftrx_TTFfont_tag
{
	const uint8_t * data;   /* Указатель на вкомпилированный бинарный массив .ttf */
	size_t size;            /* Размер бинарного массива в байтах */
	float pixel_height;     /* Целевая высота шрифта в пикселях */
} hftrx_TTFfont_t;

/* Непрозрачная структура состояния шрифта (определена в fontsys_ttf.c) */
typedef struct ttffont_data_tag ttffont_data_t;

/* Функции (поля unifont_t) для работы с TrueType (.ttf) */
uint_fast8_t ttffont_width(const struct unifont_tag * font, uint_fast16_t ci);
uint_fast8_t ttffont_height(const struct unifont_tag * font);
uint_fast16_t ttffont_decode(const struct unifont_tag * font, char cc);
uint_fast16_t ttffont_totalci(const struct unifont_tag * font);
uint_fast16_t ttffont_render_char(
	const gxdrawb_t * db,
	uint_fast16_t xpix, uint_fast16_t ypix,
	const struct unifont_tag * font,
	uint_fast16_t ci,
	COLORPIP_T fg
	);

#define TEXTSIZE_AUTO UINT16_MAX

// печать строки
uint_fast16_t
unifont_text(
	const gxdrawb_t * db,
	uint_fast16_t x,	// горизонтальная координата пикселя (0..dx-1) слева направо
	uint_fast16_t y,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	const unifont_t * font,
	const char * s,
	size_t slength,		// количество символов для печати или TEXTSIZE_AUTO - если до '\0'
	COLORPIP_T fg		// цвет вывода текста
	);

// получить оба размера текстовой строки
uint_fast16_t
unifont_textsize(
	const unifont_t * font,
	const char * s,
	size_t slength,		// количество символов для печати или TEXTSIZE_AUTO - если до '\0'
	uint_fast16_t * height
	);

// Функции (поля unifont_t) для работы с UB_pFont и UB_Font

// Для моноширинных знакогенераторов
uint_fast8_t ubmfont_width(const struct unifont_tag * font, uint_fast16_t ci);
uint_fast8_t ubmfont_width32(const struct unifont_tag * font, uint_fast16_t ci);
uint_fast8_t ubmfont_height(const unifont_t * font);
uint_fast8_t ubmfont_height32(const unifont_t * font);
uint_fast16_t ubmfont_decode(const unifont_t * font, char cc);
uint_fast16_t ubmfont_decode32(const unifont_t * font, char cc);
uint_fast16_t ubmfont_totalci(const unifont_t * font);
uint_fast16_t ubmfont_totalci32(const unifont_t * font);
uint_fast16_t ubmfont_render_char16(
	const gxdrawb_t * db,
	uint_fast16_t xpix, uint_fast16_t ypix,	// позиция символа в целевом буфере
	const unifont_t * font,
	uint_fast16_t ci,
	COLORPIP_T fg
	);
uint_fast16_t ubmfont_render_char32(
	const gxdrawb_t * db,
	uint_fast16_t xpix, uint_fast16_t ypix,	// позиция символа в целевом буфере
	const unifont_t * font,
	uint_fast16_t ci,
	COLORPIP_T fg
	);

// Для пропорциональных знакогенераторов
uint_fast8_t ubpfont_width(const struct unifont_tag * font, uint_fast16_t ci);
uint_fast8_t ubpfont_width32(const struct unifont_tag * font, uint_fast16_t ci);
uint_fast8_t ubpfont_height(const unifont_t * font);
uint_fast8_t ubpfont_height32(const unifont_t * font);
uint_fast16_t ubpfont_decode(const unifont_t * font, char cc);
uint_fast16_t ubpfont_decode32(const unifont_t * font, char cc);
uint_fast16_t ubpfont_totalci(const unifont_t * font);
uint_fast16_t ubpfont_totalci32(const unifont_t * font);
uint_fast16_t ubpfont_render_char16(
	const gxdrawb_t * db,
	uint_fast16_t xpix, uint_fast16_t ypix,	// позиция символа в целевом буфере
	const unifont_t * font,
	uint_fast16_t ci,
	COLORPIP_T fg
	);
uint_fast16_t ubpfont_render_char32(
	const gxdrawb_t * db,
	uint_fast16_t xpix, uint_fast16_t ypix,	// позиция символа в целевом буфере
	const unifont_t * font,
	uint_fast16_t ci,
	COLORPIP_T fg
	);

extern const unifont_t unifont_big_raw;	// non-cached version
extern const unifont_t unifont_half_raw;	// non-cached version
extern const unifont_t unifont_big2_raw;	// non-cached version
extern const unifont_t unifont_half2_raw;	// non-cached version
extern const unifont_t unifont_big2;
extern const unifont_t unifont_half2;
extern const unifont_t unifont_big;
extern const unifont_t unifont_half;
extern const unifont_t unifont_small;
//extern const unifont_t unifont_small_x2;
extern const unifont_t unifont_small2;
extern const unifont_t unifont_small3;
extern const unifont_t unifont_gothic_11x13;
extern const unifont_t unifont_gothic_12x16p;	// proportional
extern const unifont_t unifont_Tahoma_Regular_88x77;
extern const unifont_t unifont_roboto32;		// aptech
extern const unifont_t unifont_helvNeueTh70;	// aptech
extern const unifont_t unifont_FreeMono9pt7b;	// Adafruit-GFX-Library
extern const unifont_t unifont_FreeMono12pt7b;	// Adafruit-GFX-Library
extern const unifont_t unifont_FreeMono18pt7b;	// Adafruit-GFX-Library
extern const unifont_t unifont_FreeMono24pt7b;	// Adafruit-GFX-Library
extern const unifont_t unifont_FreeSans12pt7b;	// Adafruit-GFX-Library

extern const unifont_t unifont_msgothic_10x13_prop;
extern const unifont_t unifont_msgothic_11x13_mono;
extern const unifont_t unifont_msgothic_13x16_prop;
extern const unifont_t unifont_msgothic_15x17_prop;
extern const unifont_t unifont_msgothic_15x17_mono;

extern const unifont_t unifont_myfont_24_raw;
extern const unifont_t unifont_myfont_24;
extern const unifont_t unifont_myfont_14_raw;
extern const unifont_t unifont_myfont_14;

// todo: заменить на функции получения размера от шрифта
#define SMALLCHARH 15 /* Font height */
#define SMALLCHARW 16 /* Font width */
#define SMALLCHARH2 16 /* Font height */
#define SMALLCHARW2 10 /* Font width */

uint_fast16_t xTFT_PutChar(const gxdrawb_t * db, uint_fast16_t xpix, uint_fast16_t ypix, char Ch, const uint8_t *PtrFont, COLORPIP_T fg);

#ifdef __cplusplus
}
#endif /* __cplusplus */


#endif /* INC_FONTSYS_H_ */
