/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//
// Доработки для LS020 Василий Линывый, livas60@mail.ru
//

#ifndef DISPLAY_H_INCLUDED
#define DISPLAY_H_INCLUDED

#include "hardware.h"	/* зависящие от процессора функции работы с портами */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

// RRRRRRR.GGGGGGGG.BBBBBBBB
typedef uint_fast32_t COLOR24_T;
#define COLOR24(red, green, blue) \
	(  (uint_fast32_t) \
		(	\
			(((uint_fast32_t) (red) << 16) & 0xFF0000u)  | \
			(((uint_fast32_t) (green) << 8) & 0xFF00u) | \
			(((uint_fast32_t) (blue) << 0) & 0xFFu) \
		) \
	)

// Get color components from COLOR24_T value
#define COLOR24_R(v) (((v) >> 16) & 0xFF)
#define COLOR24_G(v) (((v) >> 8) & 0xFF)
#define COLOR24_B(v) (((v) >> 0) & 0xFF)

/* цвет должен корректно преобразовываться в RGB565 и обратно */
#define COLORPIP_KEY	(TFTRGB(0xA0, 0, 0xA0))	// Цвет для прозрачных пикселей

enum gradient_style
{
	GRADIENT_BLUE_YELLOW_RED,		// blue -> yellow -> red
	GRADIENT_BLACK_YELLOW_RED,		// black -> yellow -> red
	GRADIENT_BLACK_YELLOW_GREEN,	// black -> yellow -> green
	GRADIENT_BLACK_RED,				// black -> red
	GRADIENT_BLACK_GREEN,			// black -> green
	GRADIENT_BLACK_BLUE,			// black -> blue
	GRADIENT_BLACK_WHITE			// black -> white
};

COLOR24_T colorgradient(unsigned pos, unsigned maxpos);

#if LCDMODE_DUMMY
	/* При использовании frame buffer цвета восьмибитные */
	typedef uint_fast8_t COLORPIP_T;
	typedef uint8_t PACKEDCOLORPIP_T;

	// для формирования растра с изображением водопада и спектра
	// RRRR.RGGG.GGGB.BBBB
	#define TFTRGB(red, green, blue) 0
	#define TFTALPHA(alpha, color) 0	/* No alpha channel supported in this mode */

#endif


#if LCDMODE_LTDC

	#define DISPLAY_FPS	10	/* обновление показаний частоты десять раз в секунду */
	#define DISPLAYSWR_FPS 10	/* количество обновлений SWR и панорамы за секунду */

	#define LCDMODE_COLORED	1

	#if LCDMODE_LTDC_L24

		typedef uint_fast32_t COLORPIP_T;
		struct rgb_24b
		{
			uint8_t r, g, b;
		} __PACKED;// аттрибут GCC, исключает "дыры" в структуре.

		typedef struct rgb_24b PACKEDCOLORPIP_T;	// 3 байта для последовательной выдачи как RGB для LCDMODE_ILI8961

		// RRRRRRR.GGGGGGGG.BBBBBBBB
		#define TFTRGB(red, green, blue) \
			(  (uint32_t) \
				(	\
					(((uint_fast32_t) (red) << 16) & 0xFF0000)  | \
					(((uint_fast32_t) (green) << 8) & 0xFF00) | \
					(((uint_fast32_t) (blue) << 0) & 0xFF) \
				) \
			)
		#define TFTALPHA(alpha, color) (color)	/* No alpha channel supported in this mode */

		// Get color components from framebuffer value
		#define COLORPIP_A(v) (255)
		#define COLORPIP_R(v) (((v) & 0xFF0000) >> 16)
		#define COLORPIP_G(v) (((v) & 0xFF00) >> 8)
		#define COLORPIP_B(v) (((v) & 0xFF) >> 0)

	#elif LCDMODE_PALETTE256

		/* При использовании frame buffer цвета восьмибитные */
		typedef uint_fast8_t COLORPIP_T;
		typedef uint8_t PACKEDCOLORPIP_T;

		// RRRGGGBB
		#define TFTRGB(red, green, blue) \
			(  (unsigned char) \
				(	\
					(((red) >> 0) & 0xe0)  | \
					(((green) >> 3) & 0x1c) | \
					(((blue) >> 6) & 0x03) \
				) \
			)
		#define TFTALPHA(alpha, color) (color)	/* No alpha channel supported in this mode */
		// Get color components from framebuffer value
		#define COLORPIP_A(v) (255)
		#define COLORPIP_R(v) (((v) & 0xE0) >> 0)
		#define COLORPIP_G(v) (((v) & 0x1C) << 3)
		#define COLORPIP_B(v) (((v) & 0x03) << 6)

	#elif LCDMODE_ARGB8888

		typedef uint_fast32_t COLORPIP_T;
		typedef uint32_t PACKEDCOLORPIP_T;

		// AAAAAAAA.RRRRRRR.GGGGGGGG.BBBBBBBB
		#define TFTRGB(red, green, blue) ( \
			255 * (UINT32_C(1) << 24) | /* Alpha channel value - opaque */ \
			(0xFF & (red)) * (UINT32_C(1) << 16) | \
			(0xFF & (green)) * (UINT32_C(1) << 8) | \
			(0xFF & (blue)) * (UINT32_C(1) << 0) \
		)
		// AAAAAAAA.RRRRRRR.GGGGGGGG.BBBBBBBB
		#define TFTALPHA(alpha, color) \
			(  (uint_fast32_t) ( \
					((uint_fast32_t) (alpha) << 24)  | /* Alpha value, 0: transparent, 255: opaque */ \
					(((uint_fast32_t) (color)) & 0x00FFFFFF) \
				) \
			)

		// Get color components from framebuffer value
		// AAAAAAAA.RRRRRRR.GGGGGGGG.BBBBBBBB
		#define COLORPIP_A(v) ((uint8_t) (((v) & 0xFF000000) >> 24))
		#define COLORPIP_R(v) ((uint8_t) (((v) & 0xFF0000) >> 16))
		#define COLORPIP_G(v) ((uint8_t) (((v) & 0xFF00) >> 8))
		#define COLORPIP_B(v) ((uint8_t) (((v) & 0xFF) >> 0))


	#elif LCDMODE_BGRA8888

		typedef uint_fast32_t COLORPIP_T;
		typedef uint32_t PACKEDCOLORPIP_T;

		// BBBBBBBB.GGGGGGGG.RRRRRRR.AAAAAAAA
		#define TFTRGB(red, green, blue) ( \
			255 * (UINT32_C(1) << 0) | /* Alpha channel value - opaque */ \
			(0xFF & (red)) * (UINT32_C(1) << 8) | \
			(0xFF & (green)) * (UINT32_C(1) << 16) | \
			(0xFF & (blue)) * (UINT32_C(1) << 24) \
		)
		// BBBBBBBB.GGGGGGGG.RRRRRRR.AAAAAAAA
		#define TFTALPHA(alpha, color) \
			(  (uint_fast32_t) ( \
					((uint_fast32_t) (alpha) << 0)  | /* Alpha value, 0: transparent, 255: opaque */ \
					(((uint_fast32_t) (color) << 8) & 0xFFFFFF00) \
				) \
			)

		// BBBBBBBB.GGGGGGGG.RRRRRRR.AAAAAAAA
		// Get color components from framebuffer value
		#define COLORPIP_B(v) ((uint8_t) (((v) & 0xFF000000) >> 24))
		#define COLORPIP_G(v) ((uint8_t) (((v) & 0xFF0000) >> 16))
		#define COLORPIP_R(v) ((uint8_t) (((v) & 0xFF00) >> 8))
		#define COLORPIP_A(v) ((uint8_t) (((v) & 0xFF) >> 0))

	#elif LCDMODE_RGB565

		typedef uint_fast16_t COLORPIP_T;
		typedef uint16_t PACKEDCOLORPIP_T;

		// RRRR.RGGG.GGGB.BBBB
		#define TFTRGB(red, green, blue) ( \
				(uint_fast16_t) (	\
					(((uint_fast16_t) (red) << 8) &   0xF800)  | \
					(((uint_fast16_t) (green) << 3) & 0x07E0) | \
					(((uint_fast16_t) (blue) >> 3) &  0x001F) \
				) \
			)
		#define TFTALPHA(alpha, color) (color)	/* No alpha channel supported in this mode */

		// Get color components from framebuffer value
		#define COLORPIP_A(v) (255)
		#define COLORPIP_R(v) ((uint8_t) ((((v) & 0xF800) >> 8) | (((v) & 0xE000) >> 13)))	// приведение к 8 бит с повторением старших как 3-х младшиз
		#define COLORPIP_G(v) ((uint8_t) ((((v) & 0x07E0) >> 3) | (((v) & 0x0600) >> 9)))	// приведение к 8 бит с повторением старших как 2-х младшиз
		#define COLORPIP_B(v) ((uint8_t) ((((v) & 0x001F) << 3) | (((v) & 0x001C) >> 2)))	// приведение к 8 бит с повторением старших как 3-х младшиз

	#endif /* LCDMODE_PALETTE256 */

#endif /* LCDMODE_LTDC */

// Get color components from RGB565 value
#define RGB565_A(v) (255)
#define RGB565_R(v) ((((v) & 0xF800) >> 8) | (((v) & 0xE000) >> 13))
#define RGB565_G(v) ((((v) & 0x07E0) >> 3) | (((v) & 0x0600) >> 9))
#define RGB565_B(v) ((((v) & 0x001F) << 3) | (((v) & 0x001C) >> 2))

#ifndef DCACHEROWSIZE
	#define GXALIGN 1	/* количество пикселей в строке видеобуфера кратно этому заначению */
#elif defined (LCDMODE_PIXELSIZE)
	#define GXALIGN (DCACHEROWSIZE / LCDMODE_PIXELSIZE)	/* количество пикселей в строке видеобуфера кратно этому заначению */
#else
#define GXALIGN 1	/* количество пикселей в строке видеобуфера кратно этому заначению */
#endif

#define GXADJ(dx) (((dx) + (GXALIGN - 1)) / GXALIGN * GXALIGN)
#define GXSIZE(dx, dy)	((uint_fast32_t) GXADJ((dx)) * (dy))	// размер буфера для цветного растра

// Draw Buffer
typedef struct gxdrawb_tag
{
	PACKEDCOLORPIP_T * buffer;
	int32_t dx;	// горизонтальный размер в пикселях
	int32_t dy;	// вертикальный размер в пикселях
	uintptr_t cachebase;
	int32_t cachesize;
	int32_t stride;
	void * layerv;	// LVGL lv_layer_t *
} gxdrawb_t;

void gxdrawb_initialize(gxdrawb_t * db, PACKEDCOLORPIP_T * buffer, int_fast32_t dx, int_fast32_t dy);
void gxdrawb_initialize_yuv(gxdrawb_t * db, const void * buffer, int_fast32_t dx, int_fast32_t dy);
void gxdrawb_initlvgl(gxdrawb_t * db, void * layer);

enum gxstyle_texthalign
{
	GXSTYLE_HALIGN_LEFT,
	GXSTYLE_HALIGN_CENTER,
	GXSTYLE_HALIGN_RIGHT
};

enum gxstyle_textvalign
{
	GXSTYLE_VALIGN_TOP,
	GXSTYLE_VALIGN_CENTER,
	GXSTYLE_VALIGN_BOTTOM
};

typedef struct unifont_tag unifont_t;

typedef struct gxstyle_tag
{
	PACKEDCOLORPIP_T textcolor, bgcolor;
	uint8_t bgradius;	// радиус углов прямоугольника контура
	uint8_t bgfilled;	// необходимость заполнения прямоугольника контура
	uint_fast16_t bgbackoffw;	// уменьшение размера плашки по горизонтали
	uint_fast16_t bgbackoffh;	// уменьшение размера плашки по вертикали
	enum gxstyle_texthalign	texthalign;
	enum gxstyle_textvalign textvalign;
	const unifont_t * gfont;		// Шрифт, который будет использоваться
#if WITHLVGL
	const void * lvglfont;		// Шрифт, который будет использоваться
#endif /* WITHLVGL */
} gxstyle_t;

#define GXSTYLE_BACKOFF 2	// на столько пикселей уменьшается высота и ширина при наличии радиуса в стиле

void gxstyle_initialize(gxstyle_t * dbstyle);
void gxstyle_textcolor(gxstyle_t * dbstyle, COLORPIP_T fg, COLORPIP_T bg);
void gxstyle_texthalign(gxstyle_t * dbstyle, enum gxstyle_texthalign a);
void gxstyle_textvalign(gxstyle_t * dbstyle, enum gxstyle_textvalign a);
void gxstyle_setfont(gxstyle_t * dbstyle, const unifont_t * font, const void * lvglfont);
void gxstyle_setbgbackoff(gxstyle_t * dbstyle, unsigned x, unsigned y);
void gxstyle_setbgradius(gxstyle_t * dbstyle, unsigned r);
void gxstyle_setbgrfilled(gxstyle_t * dbstyle, unsigned f);

// Интерфейсные функции, специфические для драйвера дисплея - зависящие от типа микросхемы контроллера.
void display_hardware_initialize(void);
void display_reset(void);
void display_initialize(void);
void display_uninitialize(void);
void display_lvgl_initialize(void);
uint32_t display_get_lvformat(void);	/* получить LVGL код формата цвета, используемый в построении  изображений */

void display_gpu_initialize(void);		/* g2d/mdma/gpu/dma2d initialize */

// Используется при выводе на графический индикатор с кординатами и размерами по сетке
void display_text_pix(const gxdrawb_t * db, uint_fast16_t x0, uint_fast16_t y0, const char * s, uint_fast16_t xspan, uint_fast16_t yspan, const gxstyle_t * dbstyle);		// Выдача строки из ОЗУ в указанное место экрана.
// Используется при выводе на графический индикатор с кординатами и размерами в пикселях
// Многострочное отображение
void pix_display_texts(const gxdrawb_t * db, int_fast32_t xpix, int_fast32_t ypix, int_fast32_t w, int_fast32_t h, const gxstyle_t * dbstyle, const char * const * slines, unsigned nlines);

void tc358768_initialize(const videomode_t * vdmode);
void tc358768_wakeup(const videomode_t * vdmode);
void tc358768_deinitialize(void);

// siiI9022A Lattice Semiconductor Corp HDMI Transmitter
void sii9022x_initialize(const videomode_t * vdmode);
void sii9022x_wakeup(const videomode_t * vdmode);
void sii9022x_deinitialize(void);

void panel_initialize(const videomode_t * vdmode);
void panel_wakeup(void);
void panel_deinitialize(void);

void awxxx_hdmi_init(const videomode_t * vdmode, uint_fast32_t inputclock);

/* индивидуальные функции драйвера дисплея - реализованы в соответствующем из файлов */
void display_clear(const gxdrawb_t * db);	// Заполниить цветом фона

// Заполнение буфера сполшным цветом
// Эта функция используется только в тесте
void colpip_fill(
	const gxdrawb_t * db,
	COLORPIP_T color
	);

// Нарисовать закрашенный или пустой прямоугольник
void colpip_rect(
	const gxdrawb_t * db,
	int_fast32_t x1,	// начальная координата
	int_fast32_t y1,	// начальная координата
	int_fast32_t x2,	// конечная координата (включена в заполняемую облсть)
	int_fast32_t y2,	// конечная координата (включена в заполняемую облсть)
	COLORPIP_T color,
	uint_fast8_t fill
	);

// Поставить цветную точку.
void (colpip_point)(
	const gxdrawb_t * db,
	int_fast32_t col,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t row,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	COLORPIP_T color
	);
void (colpip_point_debug)(
	const gxdrawb_t * db,
	int_fast32_t col,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t row,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	COLORPIP_T color,
	const char * file,
	int line
	);
// Поставить цветную точку.
#define colpip_point(db, col, row, color) do { colpip_point_debug((db), (col), (row), (color), __FILE__, __LINE__); } while (0)
/**
 * Blend a foreground color onto an existing pixel pointer with given alpha (0..255).
 * No bounds checking is performed; caller must ensure dst points inside valid buffer memory.
 *
 * @param dst       Pointer to the destination packed pixel in framebuffer
 * @param fg_color  Foreground color in native display format (COLORPIP_T)
 * @param alpha     Opacity of foreground color (0 = fully transparent, 255 = fully opaque)
 */
void colpip_blend_pixel_unchecked(
	PACKEDCOLORPIP_T * dst,
	COLORPIP_T fg_color,
	uint_fast8_t alpha
	);

/**
 * Blend a foreground color onto a framebuffer pixel at (x, y) with bounds checking.
 *
 * @param db        Target draw buffer descriptor
 * @param x         Horizontal pixel coordinate (0 .. db->dx - 1)
 * @param y         Vertical pixel coordinate (0 .. db->dy - 1)
 * @param fg_color  Foreground color in native display format (COLORPIP_T)
 * @param alpha     Opacity of foreground color (0 = fully transparent, 255 = fully opaque)
 */
void colpip_blend_pixel(
	const gxdrawb_t * db,
	int_fast16_t x,
	int_fast16_t y,
	COLORPIP_T fg_color,
	uint_fast8_t alpha
	);

void display_bar(
	const gxdrawb_t * db,
	uint_fast16_t xpix,
	uint_fast16_t ypix,
	uint_fast8_t width,	/* количество знакомест, занимаемых индикатором */
	uint_fast8_t rowspan,	/* количество ячеек по вертикали, занимаемых индикатором */
	int_fast16_t value,		/* значение, которое надо отобразить */
	int_fast16_t tracevalue,		/* значение маркера, которое надо отобразить */
	int_fast16_t topvalue,	/* значение, соответствующее полностью заполненному индикатору */
	uint_fast8_t pattern,	/* DISPLAY_BAR_HALF или DISPLAY_BAR_FULL */
	uint_fast8_t patternmax,	/* DISPLAY_BAR_HALF или DISPLAY_BAR_FULL - для отображения запомненного значения */
	uint_fast8_t emptyp,			/* паттерн для заполнения между штрихами */
	const gxstyle_t * dbstyle	/* foreground and background colors, text alignment */
	);


void display_swrmeter(const gxdrawb_t * db,
		uint_fast16_t x0pix,
		uint_fast16_t y0pix,
		uint_fast16_t colspanpix,
		uint_fast16_t rowspanpix,
		adcvalholder_t f,	// forward,
		adcvalholder_t r,	// reflected (скорректированное)
		adcvalholder_t minforward
		);

/* рисование линии на основном экране произвольным цветом
*/
void
display_line(const gxdrawb_t * db,
	int x1, int y1,
	int x2, int y2,
	COLORPIP_T color
	);

/* заполнение прямоугольника в буфере произвольным цветом
*/
void
colpip_fillrect(
	const gxdrawb_t * db,
	int_fast32_t x, int_fast32_t y, 	// координаты в пикселях
	int_fast32_t w, int_fast32_t h, 	// размеры в пикселях
	COLORPIP_T color
	);

#define FILL_FLAG_NONE		0x00
#define FILL_FLAG_MIXBG		(1u << 0)	// alpha со старым содержимым буферв

/* заполнение прямоугольника в буфере произвольным цветом
*/
void
colpip_rectangle(
	const gxdrawb_t * db,
	int_fast32_t x, int_fast32_t y, 	// координаты в пикселях
	int_fast32_t w, int_fast32_t h, 	// размеры в пикселях
	COLORPIP_T color,
	unsigned fillmask,
	unsigned alpha
	);

// colpip_bitblt & colpip_stretchblt flags
#define BITBLT_FLAG_NONE			0u
#define BITBLT_FLAG_CKEY			(1u << 0)	// colpip_bitblt use keycolor parameter
#define BITBLT_FLAG_XMIRROR			(1u << 1)
#define BITBLT_FLAG_YMIRROR			(1u << 2)
#define BITBLT_FLAG_SRC_ABGR8888	(1u << 3)	/* исходный видеобуфер - ABGR8888 (от LuPng) */
#define BITBLT_FLAG_SRC_YUV420		(1u << 4)	/* исходный видеобуфер - 0x01 Interleaved YUV422( Y1V0Y0U0, 0x0A Planar YUV420 (думаю) */

// скоприовать прямоугольник
void colpip_bitblt(
	uintptr_t dstinvalidateaddr,	int_fast32_t dstinvalidatesize,	// параметры clean invalidate получателя
	const gxdrawb_t * tdb,	// получатель
	int_fast32_t x,	int_fast32_t y,	// позиция получателя
	uintptr_t srcinvalidateaddr,	int_fast32_t srcinvalidatesize,	// параметры clean источника
	const gxdrawb_t * sdb, 	// источник
	int_fast32_t sx,	int_fast32_t sy,	// источник Позиция окна
	int_fast32_t sw,	int_fast32_t sh,	// Размеры окна источника
	unsigned bitbltmask, COLORPIP_T keycolor
	);

// скоприовать прямоугольник с масштабированием
void colpip_stretchblt(
	uintptr_t dstinvalidateaddr,	int_fast32_t dstinvalidatesize,	// параметры clean invalidate получателя
	const gxdrawb_t * tdb,	// получатель
	int_fast32_t x,	int_fast32_t y,	// позиция получателя
	int_fast32_t w,	int_fast32_t h,	// Размеры окна получателя
	uintptr_t srcinvalidateaddr,	int_fast32_t srcinvalidatesize,	// параметры clean источника
	const gxdrawb_t * sdb,	// source buffer
	int_fast32_t sx,	int_fast32_t sy,	// источник Позиция (размеры совпадают с получателем)
	int_fast32_t sw,	int_fast32_t sh,	// Размеры окна источника
	unsigned keyflag, COLORPIP_T keycolor
	);

// копирование с поворотом
void colpip_copyrotate(
	uintptr_t dstinvalidateaddr,	int_fast32_t dstinvalidatesize,	// параметры clean invalidate получателя
	const gxdrawb_t * tdb,	// получатель
	int_fast32_t x,	// начальная координата
	int_fast32_t y,	// начальная координата
	uintptr_t srcinvalidateaddr,	int_fast32_t srcinvalidatesize,	// параметры clean источника
	const gxdrawb_t * sdb,	// source buffer
	int_fast32_t sx,	// начальная координата
	int_fast32_t sy,	// начальная координата
	int_fast32_t w, int_fast32_t h,	// source rectangle size
	uint_fast8_t mx,	// X mirror flag
	uint_fast8_t my,	// X mirror flag
	unsigned angle	// positive CCW angle
	);

uint_fast8_t colpip_hasalpha(void);

/* Нарисовать прямоугольник со скругленными углами */
void
colmain_rounded_rect(
	const gxdrawb_t * db,
	int_fast32_t x1,
	int_fast32_t y1,
	int_fast32_t x2,
	int_fast32_t y2,
	uint_fast8_t r,		// радиус закругления углов
	COLORPIP_T color,
	uint_fast8_t fill
	);

void
polar_to_dek(
		int_fast32_t xc,
		int_fast32_t yc,
		int_fast32_t gs,
		int_fast32_t r,
	uint_fast16_t * x,
	uint_fast16_t * y,
	uint_fast8_t style);

void
colpip_radius(
	const gxdrawb_t * db,
	int xc, int yc,
	unsigned gs,
	unsigned r1, unsigned r2,
	COLORPIP_T color,
	int antialiasing,
	int style);			// 1 - растягивание по горизонтали

void
colpip_segm(
	const gxdrawb_t * db,
	int xc, int yc,
	unsigned gs, unsigned ge,
	unsigned r, int step,
	COLORPIP_T color,
	int antialiasing,
	int style);			// не-0: x2 растягивание по горизонтали

// Нарисовать вертикальную цветную полосу
void
colpip_set_vline_debug(
	const gxdrawb_t * db,
	int_fast32_t x,	// горизонтальная координата начального пикселя (0..dx-1) слева направо
	int_fast32_t y,	// вертикальная координата начального пикселя (0..dy-1) сверху вниз
	int_fast32_t h,	// высота
	COLORPIP_T color,
	const char * file,
	int line
	);

#define colpip_set_vline(db, x, y, h, c) do { colpip_set_vline_debug((db), (x), (y), (h), (c), __FILE__, __LINE__); } while (0)
// Нарисовать горизонтальную цветную полосу
void
colpip_set_hline(
	const gxdrawb_t * db,
	int_fast32_t x,	// горизонтальная координата начального пикселя (0..dx-1) слева направо
	int_fast32_t y,	// вертикальная координата начального пикселя (0..dy-1) сверху вниз
	int_fast32_t w,	// ширина
	COLORPIP_T color
	);

// получить адрес требуемой позиции в буфере
PACKEDCOLORPIP_T *
colpip_mem_at_debug(
	const gxdrawb_t * db,
	int_fast32_t x,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t y,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	const char * file,
	int line
	);

// получить адрес требуемой позиции в буфере
const PACKEDCOLORPIP_T *
colpip_const_mem_at_debug(
	const gxdrawb_t * db,
	int_fast32_t x,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t y,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	const char * file,
	int line
	);

#define colpip_mem_at(a,b,c) (colpip_mem_at_debug((a), (b), (c), __FILE__, __LINE__))
#define colpip_const_mem_at(a,b,c) (colpip_const_mem_at_debug((a), (b), (c), __FILE__, __LINE__))

void colpip_putpixel(const gxdrawb_t * db,
	int_fast32_t x,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t y,	// вертикальная координата пикселя (0..dy-1) сверху вниз
	COLORPIP_T color
	);

void display_snapshot(const gxdrawb_t * db);	/* запись видимого изображения */
void display_snapshot_write(const gxdrawb_t * db);	/* запись видимого изображения в файл */
void display_snapshot_req(void);

#if WITHLTDCHWVBLANKIRQ
	#define LCDMODE_MAIN_PAGES	3	// Используются буферы: один для полготовки изоображения, один готовый к отображению, один текцщий отображаемый
#else /* WITHLTDCHWVBLANKIRQ */
	#define LCDMODE_MAIN_PAGES	2	// Используются буферы: один для полготовки изоображения, один текцщий отображаемый
#endif /* WITHLTDCHWVBLANKIRQ */

PACKEDCOLORPIP_T * colmain_fb_draw(void);		// буфер для построения изображения
void colmain_nextfb(void);	// переключиться на использование для DRAW следующего фреймбуфера, текущий отобразить на основном дисплее
void colmain_nextfb_sub(void);	// переключиться на использование для DRAW следующего фреймбуфера, текущий отобразить на дополнительном дисплее
uint_fast8_t colmain_getindexbyaddr(uintptr_t addr);	// получить индекс видеобуфера по его адресу
void colmain_fb_list(uintptr_t * frames);	// получение массива планирующихся для работы framebuffers

//-----------------------
#define LCDMODE_TVOUT_PAGES	5	// Используются буферы: один для полготовки изоображения, один готовый к отображению, один текцщий отображаемый

// PAL - 720 * 576
// NTSC - 720 * 480
#if WITHHDMITVHW
	// Второй дисплей мастабирует на лету, на вход VI идут кадры, совпадающие с основным дисплеем
	#define TVD_WIDTH  DIM_X
	#define TVD_HEIGHT DIM_Y
	typedef PACKEDCOLORPIP_T PACKEDTVBUFF_T;
	typedef COLORPIP_T TVBUFF_T;
	#define TVMODE_PIXELSIZE LCDMODE_PIXELSIZE
#else /* WITHHDMITVHW */
	#define TVD_WIDTH  720	// PAL width
	#define TVD_HEIGHT 576	// PAL height
	typedef uint8_t PACKEDTVBUFF_T;
	typedef uint_fast8_t TVBUFF_T;
	#define TVMODE_PIXELSIZE 1
#endif /* WITHHDMITVHW */

#define TVD_SIZE (TVD_WIDTH * TVD_HEIGHT)


PACKEDTVBUFF_T * tvout_fb_draw(void);
void tvout_nextfb(void);

#if WITHALPHA
#define DEFAULT_ALPHA WITHALPHA
#else
#define DEFAULT_ALPHA 128	// 0..255
#endif

void display2_xltrgb24(COLOR24_T * xtable);

void hwaccel_bitblt(
	uintptr_t dstinvalidateaddr,	// параметры clean invalidate получателя
	int_fast32_t dstinvalidatesize,
	const gxdrawb_t * tdb,
	uintptr_t srcinvalidateaddr,	// параметры clean источника
	int_fast32_t srcinvalidatesize,
	const gxdrawb_t * sdb,
	int_fast32_t sw,	int_fast32_t sh,	// Размеры окна источника
	unsigned keyflag, COLORPIP_T keycolor
	);

// Установить прозрачность для прямоугольника
void display_transparency(const gxdrawb_t * db,
	int_fast32_t x1, int_fast32_t y1,
	int_fast32_t x2, int_fast32_t y2,
	uint_fast8_t alpha	// на сколько затемнять цвета (0 - чёрный, 255 - без изменений)
	);

int gpu_fillrect(
	uintptr_t dstinvalidateaddr,	// параметры invalidate получателя
	int_fast32_t dstinvalidatesize,
	unsigned tstride,
	PACKEDCOLORPIP_T * __restrict buffer,
	int_fast32_t dx,	// ширина буфера
	int_fast32_t dy,	// высота буфера
	int_fast32_t x,	// позиция
	int_fast32_t y,	// позиция
	int_fast32_t w,	// ширниа
	int_fast32_t h,	// высота
	COLORPIP_T color,	// цвет
	unsigned fillmask,
	unsigned alpha	// 0..255 for FILL_FLAG_MIXBG
	);

void colpip_line(
	const gxdrawb_t * db,
	int xn, int yn,
	int xk, int yk,
	COLORPIP_T color,
	int antialiasing
	);

uint_fast16_t
pix_display_value_big(
	const gxdrawb_t * db,
	int_fast32_t xpix,	// x координата начала вывода значения
	int_fast32_t ypix,	// y координата начала вывода значения
	int_fast32_t w,
	int_fast32_t h,
	int_fast32_t freq,
	uint_fast8_t width, // = 8;	// full width
	uint_fast8_t comma, // = 2;	// comma position (from right, inside width)
	uint_fast8_t comma2,	// = comma + 3;		// comma position (from right, inside width)
	uint_fast8_t rj,	// = 1;		// right truncated
	uint_fast8_t blinkpos,		// позиция, где символ заменён пробелом
	uint_fast8_t blinkstate,	// 0 - пробел, 1 - курсор
	uint_fast8_t withhalf,		// 0 - только большие цифры
	const gxstyle_t * dbstyle,	/* foreground and background colors, text alignment */
	const unifont_t * fontbig,
	const unifont_t * fonthalf,
	char narrowSpace		// символ, отображающийся на месте погашенных точек при отображении. Шириной как точка
	);

void rendered_value_big_initialize(const gxstyle_t * gxstyle, const gxstyle_t * gxstyle2);	// Подготовка отображения больщих символов valid chars: "0123456789 #._"

void display_floodfill(
	const gxdrawb_t * db,
	int_fast32_t x,	// начальная координата
	int_fast32_t y,	// начальная координата
	COLORPIP_T newColor,
	COLORPIP_T oldColor
	);

COLORPIP_T getshadedcolor(
	COLORPIP_T dot, // исходный цвет
	uint_fast8_t alpha	// на сколько затемнять цвета (0 - чёрный, 255 - без изменений)
	);

void display_do_AA(
	const gxdrawb_t * db,
	int_fast32_t col,	// горизонтальная координата пикселя (0..dx-1) слева направо
	int_fast32_t row,	// вертикальная координата пикселя (0..dy-1) сверху вниз)
	int_fast32_t width,
	int_fast32_t height
	);

int display_vtty_putchar(char ch);
void display_vtty_printf(const char * format, ...);
void vtty_printhex(unsigned long voffs, const unsigned char * buff, unsigned length);

int display_vtty_maxx(void);
int display_vtty_maxy(void);
void display_vtty_gotoxy(unsigned x, unsigned y);

void board_lcd_rs(uint_fast8_t v);	// выставить уровень на сигнале lcd register select - не требуется board_update
void board_lcd_reset(uint_fast8_t v);	// выставить уровень на сигнале lcd reset
uint_fast8_t hamradio_get_blinkphase50(void);	/* состояние для мерцающих индикаторов на дисплее - 50% активен */
uint_fast8_t hamradio_get_blinkphase75(void);	/* состояние для мерцающих индикаторов на дисплее - 75% активен */
COLORPIP_T display2_getbgcolor(void);
void display2_setbgcolor(COLORPIP_T c);

void lvglhw_initialize(void);

#if 1//WITHRLEDECOMPRESS

typedef struct
{
	const uint16_t width;
	const uint16_t height;
	const uint16_t * data;
} picRLE_t;

COLORPIP_T convert_565_to_a888(uint16_t color);
void graw_picture_RLE(const gxdrawb_t * db, uint16_t x, uint16_t y, const picRLE_t * picture, PACKEDCOLORPIP_T bg_color);
void graw_picture_RLE_buf(const gxdrawb_t * db, uint16_t x, uint16_t y, const picRLE_t * picture, COLORPIP_T bg_color);

#endif /* WITHRLEDECOMPRESS */

typedef struct pipparams_tag
{
	int_fast32_t x, y, w, h;	// в пикселях
} pipparams_t;

void display2_getpipparams(pipparams_t * p);	/* получить координаты окна с панорамой и/или водопадом. */
void board_set_tvoutformat(uint_fast8_t v);	/* установить видеорежим */
void board_gpu_initialize(void);	// Graphic processor unit
unsigned display2_gettileradius(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */

/* RGB 24-bits color table definition (RGB888). */
#define COLOR_BLACK          TFTRGB(0x00, 0x00, 0x00)
#define COLOR_WHITEALL          TFTRGB(0xFF, 0xFF, 0xFF)
#define COLOR_BLUE           TFTRGB(0x00, 0x00, 0xFF)
#define COLOR_GREEN          TFTRGB(0x00, 0xFF, 0x00)
#define COLOR_RED            TFTRGB(0xFF, 0x00, 0x00)
#define COLOR_NAVY           TFTRGB(0x00, 0x00, 0x80)
#define COLOR_DARKBLUE       TFTRGB(0x00, 0x00, 0x8B)
#define COLOR_DARKGREEN      TFTRGB(0x00, 0x64, 0x00)
#define COLOR_DARKGREEN2     TFTRGB(0x00, 0x20, 0x00)
#define COLOR_DARKCYAN       TFTRGB(0x00, 0x8B, 0x8B)
#define COLOR_CYAN           TFTRGB(0x00, 0xFF, 0xFF)
#define COLOR_TURQUOISE      TFTRGB(0x40, 0xE0, 0xD0)
#define COLOR_INDIGO         TFTRGB(0x4B, 0x00, 0x82)
#define COLOR_DARKRED        TFTRGB(0x80, 0x00, 0x00)
#define COLOR_DARKRED2       TFTRGB(0x40, 0x00, 0x00)
#define COLOR_OLIVE          TFTRGB(0x80, 0x80, 0x00)
#define COLOR_DARKGRAY       TFTRGB(0x80, 0x80, 0x80)
#define COLOR_SKYBLUE        TFTRGB(0x87, 0xCE, 0xEB)
#define COLOR_BLUEVIOLET     TFTRGB(0x8A, 0x2B, 0xE2)
#define COLOR_LIGHTGREEN     TFTRGB(0x90, 0xEE, 0x90)
#define COLOR_DARKVIOLET     TFTRGB(0x94, 0x00, 0xD3)
#define COLOR_YELLOWGREEN    TFTRGB(0x9A, 0xCD, 0x32)
#define COLOR_BROWN          TFTRGB(0xA5, 0x2A, 0x2A)
#define COLOR_GRAY       	 TFTRGB(0xA9, 0xA9, 0xA9)
#define COLOR_SIENNA         TFTRGB(0xA0, 0x52, 0x2D)
#define COLOR_LIGHTBLUE      TFTRGB(0xAD, 0xD8, 0xE6)
#define COLOR_GREENYELLOW    TFTRGB(0xAD, 0xFF, 0x2F)
#define COLOR_SILVER         TFTRGB(0xC0, 0xC0, 0xC0)
#define COLOR_LIGHTGREY      TFTRGB(0xD3, 0xD3, 0xD3)
#define COLOR_LIGHTCYAN      TFTRGB(0xE0, 0xFF, 0xFF)
#define COLOR_VIOLET         TFTRGB(0xEE, 0x82, 0xEE)
#define COLOR_AZUR           TFTRGB(0xF0, 0xFF, 0xFF)
#define COLOR_BEIGE          TFTRGB(0xF5, 0xF5, 0xDC)
#define COLOR_MAGENTA        TFTRGB(0xFF, 0x00, 0xFF)
#define COLOR_TOMATO         TFTRGB(0xFF, 0x63, 0x47)
#define COLOR_GOLD           TFTRGB(0xFF, 0xD7, 0x00)
#define COLOR_ORANGE         TFTRGB(0xFF, 0xA5, 0x00)
#define COLOR_SNOW           TFTRGB(0xFF, 0xFA, 0xFA)
#define COLOR_YELLOW         TFTRGB(0xFF, 0xFF, 0x00)
#define COLOR_BROWN   		 TFTRGB(0xA5, 0x2A, 0x2A)	// коричневый
#define COLOR_PEAR    		 TFTRGB(0xD1, 0xE2, 0x31)	// грушевый

#if defined (COLORPIP_SHADED)
	// LCDMODE_MAIN_L8 also defied

	// цвета
	// 0..COLORPIP_BASE-1 - волопад
	// COLORPIP_BASE..127 - надписи и элементы дизайна
	// то же с кодом больше на 128 - затененные цвета для получения полупрозрачности
	// 0..95 - палитра водопада
	// 96..111 - норм цвета
	// 112..127 - первая степень AA
	// Заполнение палитры производится в display2_xltrgb24()

	#define COLORPIP_YELLOW      (COLORPIP_BASE + 0) // TFTRGB(0xFF, 0xFF, 0x00)
	#define COLORPIP_ORANGE      (COLORPIP_BASE + 1) // TFTRGB(0xFF, 0xA5, 0x00)
	#define COLORPIP_BLACK       (COLORPIP_BASE + 2) // TFTRGB(0x00, 0x00, 0x00)
	#define COLORPIP_WHITE       (COLORPIP_BASE + 3) // TFTRGB(0xFF, 0xFF, 0xFF)
	#define COLORPIP_GRAY        (COLORPIP_BASE + 4) // TFTRGB(0x80, 0x80, 0x80)
	#define COLORPIP_DARKGREEN   (COLORPIP_BASE + 5) // TFTRGB(0x70, 0x70, 0x70) FIXME: use right value
	#define COLORPIP_BLUE        (COLORPIP_BASE + 6) // TFTRGB(0x00, 0x00, 0xFF)
	#define COLORPIP_GREEN       (COLORPIP_BASE + 7) // TFTRGB(0x00, 0xFF, 0x00)
	#define COLORPIP_RED         (COLORPIP_BASE + 8) // TFTRGB(0xFF, 0x00, 0x00)
#else

	// определение основных цветов
	///


	// Заполнение палитры производится в display2_xltrgb24()

	#define COLOR_bgXXO         TFTRGB(0x01, 0x24, 0x37)	// flex radio BG color

	#define COLORPIP_YELLOW      COLOR_YELLOW
	#define COLORPIP_ORANGE      COLOR_ORANGE
	#define COLORPIP_BLACK       COLOR_BLACK
	#define COLORPIP_WHITE       COLOR_WHITEALL
	#define COLORPIP_GRAY        COLOR_GRAY
	#define COLORPIP_CYAN        COLOR_CYAN
	#define COLORPIP_OLIVE		 COLOR_OLIVE
	#define COLORPIP_DARKGRAY    COLOR_DARKGRAY
	#define COLORPIP_DARKGREEN   COLOR_DARKGREEN
	#define COLORPIP_DARKGRED    COLOR_DARKRED
	#define COLORPIP_DARKCYAN    COLOR_DARKCYAN
	#define COLORPIP_DARKBLUE    COLOR_DARKBLUE
	#define COLORPIP_BLUE        COLOR_BLUE
	#define COLORPIP_GREEN       COLOR_GREEN
	#define COLORPIP_RED         COLOR_RED
	#define COLORPIP_DARKRED   	 COLOR_DARKRED
#endif


#endif /* DISPLAY_H_INCLUDED */
