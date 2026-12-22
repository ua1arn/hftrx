// File: g_x800_y480_lvgl.h
	// вариант без сенсорного экрана
	// стрелочный S-метр
	// TFT панель AT070TN90
	// 480/5 = 96, 800/16=50

	#define SWRMAX	(SWRMIN * 40 / 10)	// 4.0 - значение на полной шкале (на этом дизайне нет, просто для того чтобы компилировлось)

	enum {
		DLES = 31,		// spectrum window upper line
        DLE1 = 96 - GRID2Y(1),		// 96-5
		DLE_unused
	};

	enum
	{
		BDTH_ALLRXBARS = 30,	// ширина зоны для отображение барграфов на индикаторе

		BDTH_ALLRX = 50, 		// ширина зоны для отображение графического окна на индикаторе
		BDCV_ALLRX = (DLE1 - DLES - 1),	// количество строк, отведенное под панораму и волопад.

		BDTH_LEFTRX = 17,	// ширина индикатора баллов (без плюсов)
		BDTH_RIGHTRX = BDTH_ALLRXBARS - BDTH_LEFTRX,	// ширина индикатора плюсов
		BDTH_SPACERX = 0,
		BDTH_ALLSWR = 16,
		BDTH_SPACESWR = 2,
		BDTH_ALLPWR = 12,
		BDTH_SPACEPWR = 0,

		BDTH_ALL = 50, 		// ширина индикатора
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

	enum
	{
		DPAGE0,					// Страница, в которой отображаются основные (или все)
		DISPLC_MODCOUNT
	};

	enum
	{
		PG0 = REDRSUBSET(DPAGE0),
		PGALL = PG0 | REDRSUBSET_MENU,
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
	
	// File: g_x800_y480_lvgl.h
	static const dzone_t dzones [] =
	{
		{	0,	0, 	112, 25, display2_dummy, 	& dzi_siglevel, PGALL, },	// signal level dBm
		{	160,	0,	64, 25, display2_dummy,	& dzi_rxbwval, PGALL, },	// RX BW value
		{	240,	0,	32, 25, display2_dummy, 	& dzi_txrx, PGALL, },
		{	288, 0,	48, 25, display2_dummy,		& dzi_tune, PGALL, },	// TUNER state (optional)
		{	352, 0,	48, 25, display2_dummy,		& dzi_bypass, PGALL, },	// TUNER BYPASS state (optional)
		{	416,	0,	80, 25, display2_dummy,		& dzi_antenna, PGALL, },
		{	496,	0,	80, 25, display2_dummy,		& dzi_attenuator, PGALL, },
		{	576,	0,	80, 25, display2_dummy,		& dzi_preamp_ovf, PGALL, },
	#if WITHBARS
		{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX, display2_smeter15_init, & dzi_default, PGINI, },	//  Инициализация стрелочного прибора
		{   0, 	25,	SM_BG_W_PIX, SM_BG_H_PIX, display2_smeter15, 	& dzi_smtr2, PGALL, },	// Изображение стрелочного прибора
	#endif /* WITHBARS */
	#if WITHAFSPECTRE
		{	0,	25,	SM_BG_W_PIX, SM_BG_H_PIX, display2_af_spectre15_init,	& dzi_default, PGINI, },
		{	0,	25,	0, 0, display2_af_spectre15_latch,	& dzi_default,	PGLATCH, },
		{	0,	25,	SM_BG_W_PIX,	SM_BG_H_PIX, display2_af_spectre15,		& dzi_default, PG0, },
	#endif /* WITHAFSPECTRE */

		{	240,	35,	336, 75, display2_dummy,		& dzi_freqa, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.

		{	656, 0,	144, 50, display2_fnblock9,	& dzi_compat, PGALL, },	// FUNC menu item label & value

		//{	576,	25,	80, 25, display2_dummy,		& dzi_default, PGALL, },	// placeholder
		{	576, 50,	80, 25, display2_dummy,		& dzi_modea,	PGALL, },	// SSB/CW/AM/FM/...
		{	656, 50,	64, 25, display2_dummy,		& dzi_rxbw, PGALL, },	// 3.1 / 0,5 / WID / NAR
		{	720, 50,	80, 25, display2_dummy,		& dzi_agc, PGALL, },	// AGC mode

		{	576, 75,	80, 25, display2_dummy,		& dzi_nr, PGALL, },	// NR : was: AGC
		{	656, 75,	64, 25, display2_dummy,		& dzi_datamode, PGALL, },	// DATA mode indicator
		{	720, 75,	80, 25, display2_dummy,		& dzi_notch, PGALL, },	// NOTCH on/off

		{	240, 100,	48, 25, display2_mainsub3,	& dzi_default, PGALL, },	// main/sub RX: A/A, A/B, B/A, etc
		{	320,	100,	48, 25, display2_dummy,		& dzi_vfomode, PGALL, },	// SPL
		{	384,	100,	192, 25, display2_dummy,		& dzi_freqb, PGALL, },	// SUB FREQ
		{	576, 100,	80, 25, display2_dummy,		& dzi_modeb,	PGALL, },	// SSB/CW/AM/FM/...
		{	656, 100,	64, 25, display2_dummy,		& dzi_voxtune, PGALL, },	// VOX
		{	720,	100,	80, 25, display2_dummy, 		& dzi_lock_a, PGALL, },	// LOCK

		// размещены под S-метром (15 ячеек)
		{	16, 	125,	80, 25, display2_dummy, & dzi_voltlevel, PGALL, },	// voltmeter with "V"
		{	112, 	125,	96, 25, display2_dummy, & dzi_currlevel, PGALL, },	// PA drain current d.dd with "A"

		//{	224, 125,
		//{	304, 125,
		//{	368, 125,
		//{	432, 125,
		{	528, 125,	48, 25, display2_dummy,		& dzi_rec, PGALL, },	// Отображение режима записи аудио фрагмента
		{	576, 125,	80, 25, display2_dummy,		& dzi_spk, PGALL, },	// отображение признака включения динамика
		{	656, 125, 64, 25, display2_dummy,		& dzi_bkin, PGALL, },	// BREAK-IN
		{	720,	125,	80, 25, display2_dummy, 		& dzi_wpm, PGALL, },	// 22WPM

		//{	384, 150,	160, 25, display2_freqmeter10, & dzi_default, PGALL, },	// измеренная частота опоры
		//{	592, 150,	128, 25, display2_freqdelta8, & dzi_default, PGALL, },	// выход ЧМ демодулятора

	#if WITHSPECTRUMWF
		{	0,	DLES * 5,	BDTH_ALLRX * 16, BDCV_ALLRX * 5, display2_wfl_init,	& dzi_default,	PGINI, },	// формирование палитры водопада
		{	0,	DLES * 5,	BDTH_ALLRX * 16, BDCV_ALLRX * 5,	display2_latchcombo,	& dzi_default,	PGLATCH, },	// формирование данных спектра для последующего отображения спектра или водопада
		{	0,	DLES * 5,	BDTH_ALLRX * 16, BDCV_ALLRX * 5, display2_dummy,	& dzi_gcombo, PG0, },// подготовка изображения спектра
	#endif /* WITHSPECTRUMWF */

		{	0,	DLE1 * 5,	192, 25, display2_dummy,		& dzi_datetime12, PGALL,	},	// DATE&TIME Jan-01 13:40
		{	208,	DLE1 * 5,	144, 25, display2_span9,		& dzi_default, PGALL, },	/* Получить информацию об ошибке настройки в режиме SAM */
		{	368, DLE1 * 5,	64, 25, display2_thermo,		& dzi_default, PGALL, },	// thermo sensor
		{	448, DLE1 * 5,	48, 25, display2_dummy,		& dzi_usbact, PG0, },	// USB host status
		{	512, DLE1 * 5,	112, 25, display2_dummy,		& dzi_classa, PGALL, },	// Class-A power amplifier
		//{	448, DLE1 * 5,	160, 25, display2_freqmeter10, & dzi_default, PGALL, },	// измеренная частота опоры

	#if WITHMENU

		{	0,				DLES * 5,	BDTH_ALL * 16, (DLE1 - DLES - 1) * 5, display2_multilinemenu_block,	& dzi_compat, REDRSUBSET_MENU, }, //Блок с пунктами меню (группы)
	#if WITHAUTOTUNER
		{	448, 			DLE1 * 5,	320, 25, display2_swrsts20,	& dzi_default, REDRSUBSET_MENU, },	// SWR METER display
	#endif /* WITHAUTOTUNER */
	#endif /* WITHMENU */

		// sleep mode display
		{	80,	125,	192, 25, display2_dummy,	& dzi_datetime12, PGSLP, },	// DATE & TIME // DATE&TIME Jan-01 13:40
		{	320, 125,	80, 25, display2_dummy, & dzi_voltlevel, PGSLP, },	// voltmeter with "V"

	#if 0
		{	0,	0,	800, (96 - 5) * 5, display2_vtty_init,	& dzi_default,	PGINI, },	// Подготовка видеобуфера окна протокола
		{	0,	0, 800, (96 - 5) * 5, display2_vtty,	& dzi_default, PG0, },		// Вывод текущего состояния протокола
		//{	0,	((DIM_Y - GRID2Y(5)) / 5) * 5, 144, 25, display2_freqsof9,	& dzi_default, PG0, },		// Вывод текущего состояния протокола
	#endif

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
		enum { YSTEP = 5 };		// количество ячеек разметки на одну строку меню
		p->multilinemenu_max_rows = (DLE1 - DLES) / YSTEP;
		p->ystep = YSTEP;	// количество ячеек разметки на одну строку меню
		p->reverse = 1;
		p->valuew = 8;	/* количество текстовых символов занимаемых полем вывола значения в меню. */
		p->xspan = BDTH_ALLRX;	/* количество знакомест по горизонтали, отдаваемое под меню */
	}
#endif /* WITHMENU */

	/* получить координаты окна с панорамой и/или водопадом. */
	void display2_getpipparams(pipparams_t * p)
	{
		p->x = GRID2X(0);	// позиция верхнего левого угла в пикселях
		p->y = GRID2Y(DLES);	// позиция верхнего левого угла в пикселях
		p->w = GRID2X((BDTH_ALLRX));	// размер по горизонтали в пикселях
		p->h = GRID2Y(BDCV_ALLRX);				// размер по вертикали в пикселях
	}
	#define DISPLC_RADIUS 	0	// радиус закругления углов плиток в dzones

#if WITHRENDERHTML

static const char hftrx_layout_html [] =
R"##(
<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN" "http://www.w3.org/TR/html4/loose.dtd">
<html>
<head>
<meta charset="utf-8">
<title>HF TRX 800x480</title>
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<!--link rel="stylesheet" type="text/css" href="hftrx.css"-->
<style>
 #id2 { position:absolute; left:0px; top:0px; width:112px; height:20px; }
 #id3 { position:absolute; left:160px; top:0px; width:64px; height:20px; }
 #id4 { position:absolute; left:240px; top:0px; width:32px; height:20px; }
 #id5 { position:absolute; left:288px; top:0px; width:48px; height:20px; }
 #id6 { position:absolute; left:352px; top:0px; width:48px; height:20px; }
 #id7 { position:absolute; left:416px; top:0px; width:80px; height:20px; }
 #id8 { position:absolute; left:512px; top:0px; width:64px; height:20px; }
 #id9 { position:absolute; left:592px; top:0px; width:48px; height:20px; }
 #id11 { position:absolute; left:0px; top:20px; width:240px; height:100px; }
 #id13 { position:absolute; left:240px; top:30px; width:336px; height:65px; }
 #id14 { position:absolute; left:656px; top:0px; width:144px; height:20px; }
 #id15 { position:absolute; left:656px; top:20px; width:144px; height:20px; }
 #id16 { position:absolute; left:592px; top:50px; width:48px; height:20px; }
 #id17 { position:absolute; left:656px; top:50px; width:48px; height:20px; }
 #id18 { position:absolute; left:736px; top:50px; width:48px; height:20px; }
 #id19 { position:absolute; left:592px; top:75px; width:48px; height:20px; }
 #id20 { position:absolute; left:656px; top:75px; width:48px; height:20px; }
 #id21 { position:absolute; left:720px; top:75px; width:80px; height:20px; }
 #id23 { position:absolute; left:320px; top:100px; width:48px; height:20px; }
 #id24 { position:absolute; left:384px; top:100px; width:192px; height:20px; }
 #id25 { position:absolute; left:592px; top:100px; width:48px; height:20px; }
 #id26 { position:absolute; left:656px; top:100px; width:48px; height:20px; }
 #id27 { position:absolute; left:720px; top:100px; width:64px; height:20px; }
 #id28 { position:absolute; left:16px; top:125px; width:80px; height:20px; }
 #id29 { position:absolute; left:112px; top:125px; width:96px; height:20px; }
 #id30 { position:absolute; left:528px; top:125px; width:48px; height:20px; }
 #id31 { position:absolute; left:592px; top:125px; width:48px; height:20px; }
 #id32 { position:absolute; left:656px; top:125px; width:48px; height:20px; }
 #id33 { position:absolute; left:720px; top:125px; width:80px; height:20px; }
 #id34 { position:absolute; left:592px; top:150px; width:128px; height:20px; }
 #id37 { position:absolute; left:0px; top:175px; width:800px; height:275px; }
 #id38 { position:absolute; left:0px; top:455px; width:192px; height:20px; }
 #id39 { position:absolute; left:208px; top:455px; width:144px; height:20px; }
 #id40 { position:absolute; left:368px; top:455px; width:64px; height:20px; }
 #id41 { position:absolute; left:448px; top:455px; width:48px; height:20px; }
 #id42 { position:absolute; left:512px; top:455px; width:112px; height:20px; }
 .on { background-color:red; color:white }
 .off { background-color:green; color:black }
</style>
</head>
<body style="background-color:orange;">
 <div id="id2" class="on">WWWWWWW</div>
 <div id="id3" class="on">WWWW</div>
 <div id="id4" class="on off">WW</div>
 <div id="id5" style="background-color:blue; color:black;">WWW</div>
 <div id="id6" style="background-color:blue; color:black;">WWW</div>
 <div id="id7" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id8" style="background-color:blue; color:black;">WWWW</div>
 <div id="id9" style="background-color:blue; color:black;">WWW</div>
 <div id="id11" style="background-color:blue; color:black;"><img src='smeter'/></div>
 <div id="id13" style="background-color:blue; color:black;"><img src='bigfreq'/></div>
 <div id="id14" style="background-color:blue; color:black;">WWWWWWWWW</div>
 <div id="id15" style="background-color:blue; color:black;">WWWWWWWWW</div>
 <div id="id16" style="background-color:blue; color:black;">WWW</div>
 <div id="id17" style="background-color:blue; color:black;">WWW</div>
 <div id="id18" style="background-color:blue; color:black;">WWW</div>
 <div id="id19" style="background-color:blue; color:black;">WWW</div>
 <div id="id20" style="background-color:blue; color:black;">WWW</div>
 <div id="id21" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id23" style="background-color:blue; color:black;">WWW</div>
 <div id="id24" style="background-color:blue; color:black;">WWWWWWWWWWWW</div>
 <div id="id25" style="background-color:blue; color:black;">WWW</div>
 <div id="id26" style="background-color:blue; color:black;">WWW</div>
 <div id="id27" style="background-color:blue; color:black;">WWWW</div>
 <div id="id28" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id29" style="background-color:blue; color:black;">WWWWWW</div>
 <div id="id30" style="background-color:blue; color:black;">WWW</div>
 <div id="id31" style="background-color:blue; color:black;">WWW</div>
 <div id="id32" style="background-color:blue; color:black;">WWW</div>
 <div id="id33" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id34" style="background-color:blue; color:black;">WWWWWWWW</div>
 <div id="id37" style="background-color:blue; color:black;"><img src='waterfal'/></div>
 <div id="id38" style="background-color:blue; color:black;">Q</div>
 <div id="id39" style="background-color:blue; color:black;">WWWWWWWWW</div>
 <div id="id40" style="background-color:blue; color:black;">WWWW</div>
 <div id="id41" style="background-color:blue; color:black;">WWW</div>
 <div id="id42" style="background-color:blue; color:black;">WWWWWWW</div>
</body>
</html>
)##";

	const char * display2_gethtml(uint_fast8_t page)
	{
		return hftrx_layout_html;
	}

#endif /* WITHRENDERHTML */

