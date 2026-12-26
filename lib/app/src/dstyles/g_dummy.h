// File: g_dummy.h

enum
{
	BDTH_ALLRXBARS = 24,	// ширина зоны для отображение барграфов на индикаторе
	BDTH_ALLRX = 40,	// ширина зоны для отображение графического окна на индикаторе

	BDTH_LEFTRX = 12,	// ширина индикатора баллов (без плюслв)
	BDTH_RIGHTRX = BDTH_ALLRXBARS - BDTH_LEFTRX,	// ширина индикатора плюсов
	BDTH_SPACERX = 0,
	BDTH_ALLSWR = 13,
	BDTH_SPACESWR = 2,
	BDTH_ALLPWR = 9,
	BDTH_SPACEPWR = 0,

	BDCV_ALLRX = (55),	// количество строк, отведенное под S-метр, панораму, иные отображения
	//
	B_unused
};
enum {
	DLES = 35	// spectrum window upper line
};


enum
{
	PATTERN_SPACE = 0x00,	/* очищаем место за SWR и PWR метром этим символом */
	PATTERN_BAR_FULL = 0xFF,
	PATTERN_BAR_HALF = 0x3c,
	PATTERN_BAR_EMPTYFULL = 0x00,	//0x00
	PATTERN_BAR_EMPTYHALF = 0x00	//0x00
};

enum
{
	DPAGE0,					// Страница, в которой отображаются основные (или все)
	DISPLC_MODCOUNT
};

#if 1//TUNE_TOP > 100000000uL
	#define DISPLC_WIDTH	9	// количество цифр в отображении частоты
#else
	#define DISPLC_WIDTH	8	// количество цифр в отображении частоты
#endif
#define DISPLC_RJ		0	// количество скрытых справа цифр в отображении частоты

// 480/5 = 96, 800/16=50
// 272/5 = 54, 480/16=30 (old)




static const dzone_t dzones [] =
{
	{	0,	0,	0, 0, display2_preparebg,	& dzi_default, REDRSUBSET_SHOW, }, // Стирание фона
	{	0,	0,	0, 0, display2_dummy,	& dzi_default,	REDRSUBSET_SLEEP | REDRSUBSET_MENU },

	{	0, 0, 0, 0, display2_eventmain,	& dzi_default, EVENTSUBSET(DPAGE0) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */
	{	0, 0, 0, 0, display2_eventmenu,	& dzi_default, EVENTSUBSET(PAGEMENU) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */

	{	0,	0,	0, 0, display2_showmain,	& dzi_default, REDRSUBSET_SHOW, }, // запись подготовленного изображения на главный дисплей
};

// последний номер варианта отображения (menuset)
uint_fast8_t display_getpagesmax(void)
{
	return DISPLC_MODCOUNT - 1;
}

// получить параметры отображения частоты (для функции прямого ввода)
uint_fast8_t display_getfreqformat(
	uint_fast8_t * prjv
	)
{
	* prjv = DISPLC_RJ;
	return DISPLC_WIDTH;
}

static const dzone_t * getwalkitem(unsigned i)
{
	return & dzones [i];
}

static unsigned getwalkcount(void)
{
	return ARRAY_SIZE(dzones);
}

#define DISPLC_RADIUS 	0	// радиус закругления углов плиток в dzones

#if WITHMENU
	void display2_getmultimenu(multimenuwnd_t * p)
	{
		p->multilinemenu_max_rows = 15;
		p->ystep = 4;	// количество ячеек разметки на одну строку меню
		p->reverse = 1;
		p->valuew = 8;	/* количество текстовых символов занимаемых полем вывола значения в меню. */
		p->xspan = BDTH_ALLRX;	/* количество знакомест по горизонтали, отдаваемое под меню */
	}
#endif /* WITHMENU */

	/* получить координаты окна с панорамой и/или водопадом. */
	void display2_getpipparams(pipparams_t * p)
	{
		p->x = 0; //GRID2X(0);	// позиция верхнего левого угла в пикселях
		p->y = 0;	// позиция верхнего левого угла в пикселях
		p->w = DIM_X; //GRID2X((BDTH_ALLRX));	// размер по горизонтали в пикселях
		p->h = DIM_Y;				// размер по вертикали в пикселях
		//p->frame = (uintptr_t) 0;
	}
