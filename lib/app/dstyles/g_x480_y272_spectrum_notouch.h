// File: g_x480_y272_spectrum_notouch.h
	// TFT панель SONY PSP-1000
	// 272/5 = 54, 480/16=30

	#if WITHSHOWSWRPWR	/* на дисплее одновременно отображаются SWR-meter и PWR-meter */
		//					"012345678901234567890123"
		#define SWRPWRMAP	"1   2   3   4  0% | 100%"
		#define SWRMAX	(SWRMIN * 40 / 10)	// 4.0 - значение на полной шкале
	#else
		//					"012345678901234567890123"
		#define POWERMAP	"0    25    50   75   100"
		#define SWRMAP		"1   |   2  |   3   |   4"	//
		#define SWRMAX	(SWRMIN * 40 / 10)	// 4.0 - значение на полной шкале
	#endif
	//						"012345678901234567890123"
	#define SMETERMAP		"1  3  5  7  9 +20 +40 60"
	enum
	{
		BDTH_ALLRX = 30,	// ширина зоны для отображение полосы на индикаторе
		BDTH_ALLRXBARS = 24,	// ширина зоны для отображение полосы на индикаторе
		BDTH_LEFTRX = 12,	// ширина индикатора баллов
		BDTH_RIGHTRX = BDTH_ALLRXBARS - BDTH_LEFTRX,	// ширина индикатора плюсов
		BDTH_SPACERX = 0,
	#if WITHSHOWSWRPWR	/* на дисплее одновременно отображаются SWR-meter и PWR-meter */
		BDTH_ALLSWR = 13,
		BDTH_SPACESWR = 2,
		BDTH_ALLPWR = 9,
		BDTH_SPACEPWR = 0,
	#else /* WITHSHOWSWRPWR */
		BDTH_ALLSWR = BDTH_ALLRXBARS,
		BDTH_SPACESWR = BDTH_SPACERX,
		BDTH_ALLPWR = BDTH_ALLRXBARS,
		BDTH_SPACEPWR = BDTH_SPACERX,
	#endif /* WITHSHOWSWRPWR */

		BDCV_ALLRX = (27),	// количество строк (ячееек), отведенное под S-метр, панораму, иные отображения
		BDCH_ALLRX = (30),	// количество колонок (ячееек), отведенное под S-метр, панораму, иные отображения
		//
		B_unused
	};

	enum
	{
		PATTERN_SPACE = 0x00,	/* очищаем место за SWR и PWR метром этим символом */
		PATTERN_BAR_FULL = 0xFF,
		PATTERN_BAR_HALF = 0x3c,
		PATTERN_BAR_EMPTYFULL = 0x00,	//0x00
		PATTERN_BAR_EMPTYHALF = 0x00	//0x00
	};

	/* совмещение на одном экрание водопада и панорамы */
	enum
	{
		DPAGE0,					// Страница, в которой отображаются основные (или все)
		DISPLC_MODCOUNT
	};

	enum
	{
		PG0 = REDRSUBSET(DPAGE0),
		PGNOMEMU = PG0,
		PGALL = PG0 | REDRSUBSET_MENU,
		PGWFL = PG0,	// страница отображения водопада
		PGSPE = PG0,	// страница отображения панорамы
		PGSWR = PGALL,	// страница отоюражения S-meter и SWR-meter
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

	#define MENU1ROW 24

	// 272/5 = 54, 480/16=30
	// Main frequency indicator 56 lines height = 12 cells
	// File: g_x480_y272_spectrum_notouch.h
	static const dzone_t dzones [] =
	{
		{	0,	0,	0, 	0, 	display2_preparebg,	& dzi_default, REDRSUBSET_SHOW, }, // Стирание фона

		{	0,	0,	32,	15,	display2_txrxstate2, & dzi_txrx, PGALL, },
		{	48,	0,	80,	15,	display2_ant5,		& dzi_antenna, PGALL, },
		{	144,	0,	64,	15,	display2_att4,		& dzi_attenuator, PGALL, },
		{	224,	0,	48,	15,	display2_preovf3,	& dzi_default, PGALL, },
		{	288,	0,	16,	15,	display_lockstate1,	& dzi_default, PGALL, },	// LOCK (*)

	#if WITHENCODER2
		{	336, 0,	144,	30,	display2_fnblock9,	& dzi_default, PGALL, },	// FUNC menu item label & value
		{	400, 55,	80,	15,	display2_notch5,		& dzi_default, PGALL, },	// NOTCH on/off
	#else /* WITHENCODER2 */
		{	400, 0,	80,	15,	display2_notch5,		& dzi_default, PGALL, },	// FUNC item label
		{	400,	15,	80,	15,	display2_notchfreq5,	& dzi_default, PGALL, },	// FUNC item value
	#endif /* WITHENCODER2 */

		{	400, 70,	80,	15,	display2_nr3,		& dzi_default, PGALL, },	// NR
//		{	400,	75,	80,	15,	display2_agc3,		& dzi_default, PGALL, },	// AGC mode
		{	400,	85,	80,	15,	display2_voxtune3,	& dzi_default, PGNOMEMU, },	// VOX

		{	0,	15,	336,	55,	display2_freqX_init,	& dzi_default, PGINI, },	// MAIN FREQ Частота (большие цифры)
		{	0,	15,	336,	55,	display2_freqX_a,	& dzi_freqa, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.
		{	336,	40,	48,	15,	display2_mode3_a,	& dzi_modea,	PGALL, },	// SSB/CW/AM/FM/...
		{	336,	55,	48,	15,	display2_rxbw3,		& dzi_rxbw, PGALL, },	// 3.1 / 0,5 / WID / NAR
		{	400,	40,	80,	15,	display2_datamode3,	& dzi_default, PGALL, },	// DATA mode indicator

		{	0,	70,	48,	15,	display2_rec3,		& dzi_default, PGALL, },	// Отображение режима записи аудио фрагмента
		{	0,	70,	48,	15,	display2_mainsub3,	& dzi_default, PGALL, },	// main/sub RX: A/A, A/B, B/A, etc

		{	80,	70,	48,	15,	display2_vfomode3,	& dzi_default, PGALL, },	// SPLIT - не очень нужно при наличии индикации на A/B (display2_mainsub3) яркостью.
		{	144,	70,	176,	15,	display2_freqX_b,	& dzi_default, PGALL, },	// SUB FREQ
		{	336,	70,	48,	15,	display2_mode3_b,	& dzi_modeb,	PGALL, },	// SSB/CW/AM/FM/...

		{	0,	85,	BDTH_ALLRXBARS * 16,	15,	display2_legend,	& dzi_default, PGALL, },	// Отображение оцифровки шкалы S-метра, PWR & SWR-метра
		{	0,	105,	BDTH_ALLRXBARS * 16,	5,	display2_bars,		& dzi_default, PGALL, },	// S-METER, SWR-METER, POWER-METER
		{	400, 100, 80,	15,	display2_smeors5, 	& dzi_default, PGALL, },	// уровень сигнала в баллах S или dBm

		{	0,	120,	BDCH_ALLRX * 16,	BDCV_ALLRX * 5,	display2_wfl_init,	& dzi_default,	PGINI, },	// формирование палитры водопада
		{	0,	120,	BDCH_ALLRX * 16,	BDCV_ALLRX * 5,	display2_latchcombo,	& dzi_default,	PGLATCH, },	// формирование данных спектра для последующего отображения спектра или водопада
		{	0,	120,	BDCH_ALLRX * 16,	BDCV_ALLRX * 5,	display2_gcombo,	& dzi_default, PGSPE, },// подготовка изображения спектра

	#if WITH_LPFBOARD_UA1CEI
		/* плата без тюнера - можем использовать это место */
		{	0,	255,	80,	15,	display_time5,		& dzi_default, PG0,	},	// TIME
		{	96, 	255,	48,	15,	display2_rec3,		& dzi_default, PG0, },	// Отображение режима записи аудио фрагмента
		{	160, 255,	48,	15,	display2_usbsts3,                                                                      	& dzi_default, PGALL, },	// USB host status
	#else /* WITH_LPFBOARD_UA1CEI */
		//{	0,	255,	128,	15,	display_samfreqdelta8, & dzi_default, PGALL, },	/* Получить информацию об ошибке настройки в режиме SAM */
		{	0,	255,	80,	15,	display_time5,		& dzi_default, PG0,	},	// TIME
		{	96, 	255,	48,	15,	display2_classa3,		& dzi_default, PG0, },	// ClassA indication
		//{	96, 	255,	48,	15,	display2_atu3,		& dzi_tune, PG0, },	// TUNER state (optional)
		{	160, 255,	48,	15,	display2_byp3,		& dzi_bypass, PG0, },	// TUNER BYPASS state (optional)
	#endif /* WITH_LPFBOARD_UA1CEI */
		{	224, 255,	80,	15,	display2_thermoC,	& dzi_default, PG0, },	// thermo sensor 20.7C
		{	304, 255,	80,	15,	display2_currlevel, & dzi_default, PG0, },	// PA drain current d.dd without "A"
		{	400, 255,	80,	15,	display2_voltlevelV, & dzi_voltlevel, PG0, },	// voltmeter with "V"
	#if WITHAMHIGHKBDADJ
		{	400, 255,	80,	15,	display_amfmhighcut5,& dzi_default, PGALL, },	// 13.70
	#endif /* WITHAMHIGHKBDADJ */

		// menu display
		{	0, MENU1ROW * 5,	BDTH_ALLRX * 16, (51 - MENU1ROW) * 5, display2_multilinemenu_block,	& dzi_compat, REDRSUBSET_MENU, }, //Блок с пунктами меню (группы)
	#if WITHAUTOTUNER
		{	0, 255,	320,	15,	display2_swrsts20,	& dzi_default, REDRSUBSET_MENU, },	// SWR METER display
	#endif /* WITHAUTOTUNER */

		// sleep mode display
		{	80,	120,	192,	15,	display2_datetime12,	& dzi_datetime12, PGSLP, },	// DATE & TIME // DATE&TIME Jan-01 13:40
		{	320, 120,	80,	15,	display2_voltlevelV, & dzi_voltlevel, PGSLP, },	// voltmeter with "V"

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

	void display2_getmultimenu(multimenuwnd_t * p)
	{
		enum { YSTEP = 3 };		// количество ячеек разметки на одну строку меню
		p->multilinemenu_max_rows = (51 - MENU1ROW) / YSTEP;
		p->ystep = YSTEP;	// количество ячеек разметки на одну строку меню
		p->reverse = 1;
		p->valuew = 8;	/* количество текстовых символов занимаемых полем вывола значения в меню. */
		p->xspan = BDTH_ALLRX;	/* количество знакомест по горизонтали, отдаваемое под меню */
	}

	/* получить координаты окна с панорамой и/или водопадом. */
	void display2_getpipparams(pipparams_t * p)
	{
		p->x = 0; //GRID2X(0);	// позиция верхнего левого угла в пикселях
		p->y = GRID2Y(28);	// позиция верхнего левого угла в пикселях
		p->w = DIM_X; //GRID2X((BDTH_ALLRX));	// размер по горизонтали в пикселях
		p->h = GRID2Y(BDCV_ALLRX);				// размер по вертикали в пикселях
	}
	#define DISPLC_RADIUS 	0	// радиус закругления углов плиток в dzones
