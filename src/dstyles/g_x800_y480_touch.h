// File: g_x800_y480_touch.h
	// Вариант с сенсорным экраном
	// TFT панель AT070TN90
	// 480/5 = 96, 800/16=50

	#if WITHSHOWSWRPWR	/* на дисплее одновременно отображаются SWR-meter и PWR-meter */
		//					"012345678901234567890123456789"
		#define SWRPWRMAP	"1    2    3    4  0%   |  100%"
		#define SWRMAX	(SWRMIN * 40 / 10)	// 4.0 - значение на полной шкале
	#else
		#warning Should be defined WITHSHOWSWRPWR
	#endif
	//						"012345678901234567890123456789"
	#define SMETERMAP		"1   3   5   7   9  +20 +40 +60"
	enum
	{
		BDTH_ALLRXBARS = 30,	// ширина зоны для отображение барграфов на индикаторе
		BDTH_ALLRX = 50, //DIM_X / GRID2X(1),	// ширина зоны для отображение графического окна на индикаторе
		BDCV_ALLRX = (51),	// количество строк, отведенное под S-метр, панораму, иные отображения

		BDTH_LEFTRX = 17,	// ширина индикатора баллов (без плюсов)
		BDTH_RIGHTRX = BDTH_ALLRXBARS - BDTH_LEFTRX,	// ширина индикатора плюсов
		BDTH_SPACERX = 0,
		BDTH_ALLSWR = 16,
		BDTH_SPACESWR = 2,
		BDTH_ALLPWR = 12,
		BDTH_SPACEPWR = 0,

		/* совмещение на одном экрание водопада и панорамы */
	};
	enum {
		DLES = 35,		// spectrum window upper line
        DLE1 = 93,		//
		DLE_unused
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

	enum
	{
		PG0 = REDRSUBSET(DPAGE0),
		PGALL = PG0 | REDRSUBSET_MENU,
		PGWFL = PG0,	// страница отображения водопада
		PGSPE = PG0,	// страница отображения панорамы
		PGSWR = PG0,	// страница отоюражения S-meter и SWR-meter
		PGLATCH = REDRSUBSET_LATCH,	// страницы, на которых возможно отображение водопада или панорамы.
		PGSLP = REDRSUBSET_SLEEP,
		PGINI = REDRSUBSET_INIT,
		PGunused
	};

	#if 1//TUNE_TOP > 100000000uL
		#define DISPLC_WIDTH	9	// количество цифр в отображении частоты
	#else
		#define DISPLC_WIDTH	8	// количество цифр в отображении частоты
	#endif
	#define DISPLC_RJ		0	// количество скрытых справа цифр в отображении частоты

	// 480/5 = 96, 800/16=50
	// 272/5 = 54, 480/16=30 (old)
	
	
	// File: g_x800_y480_touch.h
	static const dzone_t dzones [] =
	{
			{	0,	0,	0, 0, display2_preparebg,	& dzi_default, REDRSUBSET_SHOW, }, // Стирание фона
		//{	160,	0,	96,	0,	display2_rxbwval6alt,	& dzi_default, PGALL, },	// RX BW value
		{	272,	0,	32,	0,	display2_txrxstate2, & dzi_txrx, PGALL, },
		{	320,	0,	80,	0,	display2_ant5,		& dzi_antenna, PGALL, },
		{	416,	0,	64,	0,	display2_att4,		& dzi_attenuator, PGALL, },
		{	496,	0,	48,	0,	display2_preovf3,	& dzi_default, PGALL, },
		{	560,	0,	16,	0,	display2_genham1,	& dzi_default, PGALL, },	// Отображение режима General Coverage / HAM bands
		{	608,	0,	64,	0,	display2_lockstate4_a, & dzi_default, PGALL, },	// LOCK
		{	688, 0,	80,	0,	display2_notch5,	& dzi_default, PGALL, },	// NOTCH on/off
		{	688, 25,	48,	0,	display2_voxtune3,	& dzi_default, PGALL, },	// VOX
		{	752, 25,	48,	0,	display2_datamode3,	& dzi_default, PGALL, },	// DATA mode indicator
		{	752, 75,	48,	0,	display2_usbsts3,	& dzi_default, PGALL, },	// USB host status
		{	752, 100,	48,	0,	display2_rec3,		& dzi_default, PGALL, },	// Отображение режима записи аудио фрагмента
#if WITHBARS
		{    0, 20,  0,	0,	display2_smeter15_init,& dzi_default, PGINI, },	//  Инициализация стрелочного прибора
		{    0, 20,  SM_BG_W_PIX, SM_BG_H_PIX, display2_smeter15, 	& dzi_compat, PGALL, },	// Изображение стрелочного прибора
#endif /* WITHBARS */
#if WITHAFSPECTRE
		{	0,	20,	0,	0,	display2_af_spectre15_init,	& dzi_default, PGINI, },
		{	0,	20,	0,	0,	display2_af_spectre15_latch,	& dzi_default,	PGLATCH, },
		{	0,	20,	SM_BG_W_PIX,	SM_BG_H_PIX,	display2_af_spectre15,		& dzi_default, PGSPE, },
#endif /* WITHAFSPECTRE */

//		{   752, 100, 48,	0,	display2_bkin3,		& dzi_default, PGALL, },
	#if WITHENCODER2
//		{	656, 0,	144,	0,	display2_fnlabel9,	& dzi_default, PGALL, },	// FUNC item label
//		{	656,	20,	144,	0,	display2_fnvalue9,	& dzi_default, PGALL, },	// FUNC item value
//		{	720, 75,	80,	0,	display2_notch5,		& dzi_default, PGALL, },	// NOTCH on/off
	#else /* WITHENCODER2 */
		{	720, 0,	80,	0,	display2_notch5,		& dzi_default, PGALL, },	// FUNC item label
		{	720,	20,	80,	0,	display2_notchfreq5,	& dzi_default, PGALL, },	// FUNC item value
	#endif /* WITHENCODER2 */

//		{	736, 100,	48,	0,	display2_agc3,		& dzi_default, PGALL, },	// AGC mode
//		{	736, 125,	48,	0,	display2_voxtune3,	& dzi_default, PGALL, },	// VOX
//		{	736, 150,	48,	0,	display2_datamode3,	& dzi_default, PGALL, },	// DATA mode indicator
//		{	736, 175,	48,	0,	display2_nr3,		& dzi_default, PGALL, },	// NR
		{	688, 75,	48,	0,	display2_atu3,		& dzi_tune, PGALL, },	// TUNER state (optional)
		{	688, 100,	48,	0,	display2_byp3,		& dzi_bypass, PGALL, },	// TUNER BYPASS state (optional)

		{	272,	35,	0,	0,	display2_freqX_init,	& dzi_default, PGINI, },	// MAIN FREQ Частота (большие цифры)
		{	272,	35,	336,	55,	display2_freqX_a,	& dzi_freqa, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.
		{	608, 50,	48,	0,	display2_mode3_a,	& dzi_modea,	PGALL, },	// SSB/CW/AM/FM/...
		{	688, 50,	48,	0,	display2_rxbw3,		& dzi_rxbw, PGALL, },	// 3.1 / 0,5 / WID / NAR
		{	752, 50,	48,	0,	display2_nr3,		& dzi_default, PGALL, },	// NR : was: AGC
		{	608, 75,	48,	0,	display2_mainsub3,	& dzi_default, PGALL, },	// main/sub RX: A/A, A/B, B/A, etc

		{	688,	75,	48,	0,	display2_vfomode3,	& dzi_default, PGALL, },	// SPLIT
		{	416,	100,	0,	0,	display2_freqX_b,	& dzi_freqb, PGALL, },	// SUB FREQ
		{	608, 100,	48,	0,	display2_mode3_b,	& dzi_modeb,	PGALL, },	// SSB/CW/AM/FM/...

#if 1
		// на освободившеемя место добавить статусную строку с различной информацией
//		{	0,	125,	0,	0,	display2_legend,	& dzi_default, PGSWR, },	// Отображение оцифровки шкалы S-метра
//		{	0,	150,	0,	0,	display2_bars,		& dzi_default, PGSWR, },	// S-METER, SWR-METER, POWER-METER
		{	0,	0, 64,	0,	display2_siglevel4, 	& dzi_default, PGSWR, },	// signal level dBm
//		{	576, 150,	128,	0,	display2_freqdelta8, & dzi_default, PGSWR, },	// выход ЧМ демодулятора
	#if WITHSPECTRUMWF || WITHAFSPECTRE
		{	0,	DLES * 5,	BDTH_ALLRX * 16,	BDCV_ALLRX * 5,	display2_wfl_init,	& dzi_default,	PGINI, },	// формирование палитры водопада
		{	0,	DLES * 5,	BDTH_ALLRX * 16,	BDCV_ALLRX * 5,	display2_latchcombo,	& dzi_default,	PGLATCH, },	// формирование данных спектра для последующего отображения спектра или водопада
		{	0,	DLES * 5,	BDTH_ALLRX * 16,	BDCV_ALLRX * 5,	display2_gcombo,	& dzi_default, PGSPE, },// подготовка изображения спектра
	#endif /* WITHSPECTRUMWF */
#else
		{	0,	125,	0,	0,	display2_adctest,	& dzi_default, PGSWR, },	// ADC raw data print
#endif
	#if WITHAMHIGHKBDADJ
		//{	XX, DLE1 * 5,	0,	0,	display_amfmhighcut4,& dzi_default, PGALL, },	// 3.70
	#endif /* WITHAMHIGHKBDADJ */
		//{	XX,	DLE1 * 5,	128,	0,	display_samfreqdelta8, & dzi_default, PGALL, },	/* Получить информацию об ошибке настройки в режиме SAM */
		// sleep mode display
		{	80,	125,	192,	0,	display2_datetime12, & dzi_default, PGSLP, },	// DATE & TIME // DATE&TIME Jan-01 13:40
		{	320, 125,	80,	0,	display2_voltlevelV, & dzi_voltlevel, PGSLP, },	// voltmeter with "V"
		{	0,	DLES * 5, 0,	0,	gui_WM_walkthrough, & dzi_default, PGWFL | PGSPE, },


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
		p->y = GRID2Y(DLES);	// позиция верхнего левого угла в пикселях
		p->w = DIM_X; //GRID2X((BDTH_ALLRX));	// размер по горизонтали в пикселях
		p->h = GRID2Y(BDCV_ALLRX);				// размер по вертикали в пикселях
	}
	#define DISPLC_RADIUS 	0	// радиус закругления углов плиток в dzones
