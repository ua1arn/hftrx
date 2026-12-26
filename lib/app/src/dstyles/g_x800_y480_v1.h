// File: g_x800_y480_v1.h
	// вариант без сенсорного экрана
	// стрелочный S-метр
	// TFT панель AT070TN90
	// 480/5 = 96, 800/16=50

	#define SWRMAX	(SWRMIN * 40 / 10)	// 4.0 - значение на полной шкале (на этом дизайне нет, просто для того чтобы компилировлось)

	enum {
		DLES = 31,		// spectrum window upper line
        DLE1 = 96 - GRID2Y(1) - 1,		// 96-5
		DLE_unused
	};

	enum
	{
		BDTH_ALLRXBARS = 30,	// ширина зоны для отображение барграфов на индикаторе

		BDTH_ALLRX = 50, 		// ширина зоны для отображение графического окна на индикаторе
		BDCV_ALLRX = DLE1 - DLES - 1,	// количество строк, отведенное под панораму и волопад.

		BDTH_LEFTRX = 17,	// ширина индикатора баллов (без плюсов)
		BDTH_RIGHTRX = BDTH_ALLRXBARS - BDTH_LEFTRX,	// ширина индикатора плюсов
		BDTH_SPACERX = 0,
		BDTH_ALLSWR = 16,
		BDTH_SPACESWR = 2,
		BDTH_ALLPWR = 12,
		BDTH_SPACEPWR = 0,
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

	#define DISPLC_WIDTH	8	// количество цифр в отображении частоты
	#define DISPLC_RJ		1	// количество скрытых справа цифр в отображении частоты
	#define DISPLC_RADIUS 	5	// радиус закругления углов плиток в dzones

	// 480/5 = 96, 800/16=50
	// 272/5 = 54, 480/16=30 (old)
	
	// File: g_x800_y480_v1.h
	static const dzone_t dzones [] =
	{

		{	0,	0,	0, 0, display2_preparebg,	& dzi_default, REDRSUBSET_SHOW, }, // Стирание фона

		{	0,	0, 	128, 25, display2_siglevel7, 	& dzi_compat, PGALL, },	// signal level dBm
		//{	0,	0, 	96, 25, display2_smeors5, 	& dzi_compat, PGALL, },	// уровень сигнала в баллах S или dBm
		{	160,	0,	80, 25, display2_rxbwval4,	& dzi_compat, PGALL, },	// RX BW value
		{	240,	0,	48, 25, display2_txrxstate2, 	& dzi_compat, PGALL, },
		{	288, 0,	64, 25, display2_byp3,		& dzi_compat, PGALL, },	// TUNER BYPASS state (optional)
		{	352,	0,	96, 25, display2_ant5,		& dzi_compat, PGALL, },
		{	448,	0,	80, 25, display2_att4,		& dzi_compat, PGALL, },
		{	528,	0,	64, 25, display2_preovf3,		& dzi_compat, PGALL, },
	#if WITHBARS
//		{   0, 	25,  0, 0, display2_smeter15_init, & dzi_compat, PGINI, },	//  Инициализация стрелочного прибора
//		{   0, 	25,	SM_BG_W_PIX, SM_BG_H_PIX, display2_smeter15, 	& dzi_compat, PGALL, },	// Изображение стрелочного прибора
		{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX,	display2_sm_ft857_init,	NULL, PGINI, },	//  Инициализация стрелочного прибора
		{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX, 	display2_sm_ft857_draw,		& dzi_compat, PGALL, },	//  Инициализация стрелочного прибора
	#endif /* WITHBARS */
	#if WITHAFSPECTRE
		{	0,	25,	0, 0, display2_af_spectre15_init,	& dzi_compat, PGINI, },
		{	0,	25,	0, 0, display2_af_spectre15_latch,	& dzi_compat,	PGLATCH, },
		{	0,	25,	SM_BG_W_PIX,	SM_BG_H_PIX, display2_af_spectre15,		& dzi_compat, PG0, },
	#endif /* WITHAFSPECTRE */

		//{	240, 25, 	16, 	40,	display2_freqmode_a, & dzi_default, PGALL, },	// Отображение режима настройки VFO A
		{	240, 25,	80, 	25, 	display2_mode3_a,		& dzi_compat,	PGALL, },	// SSB/CW/AM/FM/...
		{	240,	50,	80, 	25, 	display2_lockstate4_a, 	& dzi_compat, PGALL, },	// LOCK A
		{	320,	25,	0, 	0, display2_freqX_init,		& dzi_compat, PGINI, },	// MAIN FREQ Частота (большие цифры)
		{	320,	25,	336, 55, display2_freqX_a,		& dzi_compat, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.

		{	240, 75,	80, 	25, 	display2_mode3_b,		& dzi_compat,	PGALL, },	// SSB/CW/AM/FM/...
		{	240,	100,	80, 	25, 	display2_lockstate4_b, 	& dzi_compat, PGALL, },	// LOCK B
		{	240,	125,	80, 	25, 	display2_vfomode5,		& dzi_compat, PGALL, },	// SPLIT
		{	320,	125,	80,	25,	display2_dwatch4,		& dzi_compat, PGALL, },	// DUAL
		{	400, 125,	64, 	25, 	display2_mainsub3,		& dzi_compat, PGALL, },	// main/sub RX: A/A, A/B, B/A, etc

		// размещены под S-метром (15 ячеек)
		{	0, 	125,	96, 25, display2_voltlevelV, 		& dzi_compat, PGALL, },	// voltmeter with "V"
		{	96, 	125,	128, 25, display2_currlevelA,		& dzi_compat, PGALL, },	// PA drain current d.dd with "A"

		{	320,	85,	192, 40, 	display2_freqX_b_x075,	& dzi_compat, PGALL, },	// SUB FREQ

		{	640, 0,	160, 45, 	display2_fnblock9,		& dzi_compat, PGALL, },	// FUNC menu item label & value

		{	640, 50,	64, 25, 	display2_rxbw3,			& dzi_compat, PGALL, },	// 3.1 / 0,5 / WID / NAR
		{	704, 50,	96, 25, 	display2_notch5,		& dzi_compat, PGALL, },	// NOTCH on/off

		{	640, 75,	64, 	25, 	display2_datamode3,	& dzi_compat, PGALL, },	// DATA mode indicator
		{	704, 75,	96, 	25, 	display2_voxtune3,		& dzi_compat, PGALL, },	// VOX

		{	704, 100,	64, 	25, 	display2_nr3,			& dzi_compat, PGALL, },	// NR : was: AGC


		{	512, 125,	64, 25, display2_rec3,		& dzi_compat, PGALL, },	// Отображение режима записи аудио фрагмента
		{	576, 125,	64, 25, display2_spk3,		& dzi_compat, PGALL, },	// отображение признака включения динамика
		{	640, 125, 64, 25, display2_bkin3,		& dzi_compat, PGALL, },	// BREAK-IN
		{	704,	125,	96, 25, display2_wpm5, 		& dzi_compat, PGALL, },	// 22WPM

		//{	384, 150,	160, 25, display2_freqmeter10, & dzi_compat, PGALL, },	// измеренная частота опоры
		//{	576, 150,	128, 25, display2_freqdelta8, & dzi_compat, PGALL, },	// выход ЧМ демодулятора

	#if WITHSPECTRUMWF
		{	0,	DLES * 5,	BDTH_ALLRX * 16, BDCV_ALLRX * 5, display2_wfl_init,	& dzi_compat,	PGINI, },	// формирование палитры водопада
		{	0,	DLES * 5,	BDTH_ALLRX * 16, BDCV_ALLRX * 5,	display2_latchcombo,	& dzi_compat,	PGLATCH, },	// формирование данных спектра для последующего отображения спектра или водопада
		{	0,	DLES * 5,	BDTH_ALLRX * 16, BDCV_ALLRX * 5, display2_gcombo,	& dzi_compat, PG0, },// подготовка изображения спектра
	#endif /* WITHSPECTRUMWF */
		{	0,	DLE1 * 5,	208, 25, display2_datetime12,	& dzi_compat, PG0, },	// DATE&TIME Jan-01 13:40
	#if WITHMGLOOP
		{	208, DLE1 * 5, 	160, 25, display2_mla9,		& dzi_compat, PG0, },
	#else /* WITHMGLOOP */
		{	208,	DLE1 * 5,	160, 25, display2_span9,		& dzi_compat, PG0, },	/* полоса обзора панорамы */
	#endif /* WITHMGLOOP */
		{	368, DLE1 * 5,	96, 25, display2_thermo,		& dzi_compat, PG0, },	// thermo sensor
		{	464, DLE1 * 5,	64, 25, display2_usbsts3,		& dzi_compat, PG0, },	// USB host status
		{	528, DLE1 * 5,	48, 25, display2_btsts2,		& dzi_compat, PG0, },	// USB host status
		{	576, DLE1 * 5,	128, 25, display2_classa7,		& dzi_compat, PG0, },	// Class-A power amplifier
		//{	448, DLE1 * 5,	160, 25, display2_freqmeter10, & dzi_compat, PGALL, },	// измеренная частота опоры

	#if WITHMENU
		{	0,				DLES * 5,	BDTH_ALLRX * 16, (DLE1 - DLES - 1) * 5, display2_multilinemenu_block,	& dzi_compat, REDRSUBSET_MENU, }, //Блок с пунктами меню (группы)
	#if WITHAUTOTUNER
		{	0, 	DLE1 * 5,	448, 25, display2_mla9,	& dzi_compat, PGALL, },	// SWR METER display
		{	448, DLE1 * 5,	320, 25, display2_swrsts20,	& dzi_compat, REDRSUBSET_MENU, },	// SWR METER display
	#endif /* WITHAUTOTUNER */
	#endif /* WITHMENU */

		// sleep mode display
		{	80,	125,	192, 25, display2_datetime12,	& dzi_compat, PGSLP, },	// DATE & TIME // DATE&TIME Jan-01 13:40
		{	320, 125,	80, 25, display2_voltlevelV, & dzi_compat, PGSLP, },	// voltmeter with "V"

	#if 0
		{	0,	0,	800, (96 - 5) * 5, display2_vtty_init,	& dzi_compat,	PGINI, },	// Подготовка видеобуфера окна протокола
		{	0,	0, 800, (96 - 5) * 5, display2_vtty,	& dzi_compat, PG0, },		// Вывод текущего состояния протокола
		//{	0,	((DIM_Y - GRID2Y(5)) / 5) * 5, 144, 25, display2_freqsof9,	& dzi_compat, PG0, },		// Вывод текущего состояния протокола
	#endif

		//{	0, 0,	0, 0, display2_demorect, & dzi_compat, PGALL, },	// voltmeter with "V"

		{	0, 0, 0, 0, display2_eventmain,	& dzi_default, EVENTSUBSET(DPAGE0) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */
		{	0, 0, 0, 0, display2_eventmenu,	& dzi_default, EVENTSUBSET(PAGEMENU) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */

		{	0,	0,	0, 0, display2_showmain,	& dzi_compat, REDRSUBSET_SHOW, }, // запись подготовленного изображения на главный дисплей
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
		p->valuew = 10;	/* количество текстовых символов занимаемых полем вывола значения в меню. */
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
 #id1 { position:absolute; left:0px; top:0px; width:112px; height:20px; }
 #id2 { position:absolute; left:160px; top:0px; width:64px; height:20px; }
 #id3 { position:absolute; left:240px; top:0px; width:32px; height:20px; }
 #id4 { position:absolute; left:288px; top:0px; width:48px; height:20px; }
 #id5 { position:absolute; left:352px; top:0px; width:48px; height:20px; }
 #id6 { position:absolute; left:416px; top:0px; width:80px; height:20px; }
 #id7 { position:absolute; left:512px; top:0px; width:64px; height:20px; }
 #id8 { position:absolute; left:592px; top:0px; width:48px; height:20px; }
 #id10 { position:absolute; left:0px; top:20px; width:240px; height:100px; }
 #freq-a { position:absolute; left:240px; top:30px; width:336px; height:65px; }
 #id13 { position:absolute; left:656px; top:0px; width:144px; height:20px; }
 #id14 { position:absolute; left:656px; top:20px; width:144px; height:20px; }
 #id15 { position:absolute; left:592px; top:50px; width:48px; height:20px; }
 #id16 { position:absolute; left:656px; top:50px; width:48px; height:20px; }
 #id17 { position:absolute; left:736px; top:50px; width:48px; height:20px; }
 #id18 { position:absolute; left:592px; top:75px; width:48px; height:20px; }
 #id19 { position:absolute; left:656px; top:75px; width:48px; height:20px; }
 #id20 { position:absolute; left:720px; top:75px; width:80px; height:20px; }
 #id21 { position:absolute; left:240px; top:100px; width:48px; height:20px; }
 #id22 { position:absolute; left:320px; top:100px; width:48px; height:20px; }
 #id23 { position:absolute; left:384px; top:100px; width:192px; height:20px; }
 #id24 { position:absolute; left:592px; top:100px; width:48px; height:20px; }
 #id25 { position:absolute; left:656px; top:100px; width:48px; height:20px; }
 #id26 { position:absolute; left:720px; top:100px; width:64px; height:20px; }
 #id27 { position:absolute; left:16px; top:125px; width:80px; height:20px; }
 #id28 { position:absolute; left:112px; top:125px; width:96px; height:20px; }
 #id29 { position:absolute; left:528px; top:125px; width:48px; height:20px; }
 #id30 { position:absolute; left:592px; top:125px; width:48px; height:20px; }
 #id31 { position:absolute; left:656px; top:125px; width:48px; height:20px; }
 #id32 { position:absolute; left:720px; top:125px; width:80px; height:20px; }
 #id33 { position:absolute; left:0px; top:455px; width:192px; height:20px; }
 #id34 { position:absolute; left:208px; top:455px; width:144px; height:20px; }
 #id35 { position:absolute; left:368px; top:455px; width:64px; height:20px; }
 #id36 { position:absolute; left:448px; top:455px; width:48px; height:20px; }
 #id37 { position:absolute; left:512px; top:455px; width:32px; height:20px; }
 #id38 { position:absolute; left:560px; top:455px; width:112px; height:20px; }
</style>
</head>
<body style="background-color:orange;">
 <div id="id1" style="background-color:blue; color:black;">WWWWWWW</div>
 <div id="id2" style="background-color:blue; color:black;">WWWW</div>
 <div id="id3" style="background-color:blue; color:black;">WW</div>
 <div id="id4" style="background-color:blue; color:black;">WWW</div>
 <div id="id5" style="background-color:blue; color:black;">WWW</div>
 <div id="id6" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id7" style="background-color:blue; color:black;">WWWW</div>
 <div id="id8" style="background-color:blue; color:black;">WWW</div>
 <div id="id10" style="background-color:blue; color:black;">WWWWWWWWWWWWWWW</div>
 <div id="freq-a" style="background-color:blue; color:black;"><img src='freq-a'/></div>
 <div id="id13" style="background-color:blue; color:black;">WWWWWWWWW</div>
 <div id="id14" style="background-color:blue; color:black;">WWWWWWWWW</div>
 <div id="id15" style="background-color:blue; color:black;">WWW</div>
 <div id="id16" style="background-color:blue; color:black;">WWW</div>
 <div id="id17" style="background-color:blue; color:black;">WWW</div>
 <div id="id18" style="background-color:blue; color:black;">WWW</div>
 <div id="id19" style="background-color:blue; color:black;">WWW</div>
 <div id="id20" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id21" style="background-color:blue; color:black;">WWW</div>
 <div id="id22" style="background-color:blue; color:black;">WWW</div>
 <div id="id23" style="background-color:blue; color:black;">WWWWWWWWWWWW</div>
 <div id="id24" style="background-color:blue; color:black;">WWW</div>
 <div id="id25" style="background-color:blue; color:black;">WWW</div>
 <div id="id26" style="background-color:blue; color:black;">WWWW</div>
 <div id="id27" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id28" style="background-color:blue; color:black;">WWWWWW</div>
 <div id="id29" style="background-color:blue; color:black;">WWW</div>
 <div id="id30" style="background-color:blue; color:black;">WWW</div>
 <div id="id31" style="background-color:blue; color:black;">WWW</div>
 <div id="id32" style="background-color:blue; color:black;">WWWWW</div>
 <div id="id33" style="background-color:blue; color:black;">WWWWWWWWWWWW</div>
 <div id="id34" style="background-color:blue; color:black;">WWWWWWWWW</div>
 <div id="id35" style="background-color:blue; color:black;">WWWW</div>
 <div id="id36" style="background-color:blue; color:black;">WWW</div>
 <div id="id37" style="background-color:blue; color:black;">WW</div>
 <div id="id38" style="background-color:blue; color:black;">WWWWWWW</div>
</body>
</html>
)##";

	const char * display2_gethtml(uint_fast8_t page)
	{
		return hftrx_layout_html;
	}

#endif /* WITHRENDERHTML */

