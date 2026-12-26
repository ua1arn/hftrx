// File: g_x800_y480_veloci_v1.h
// переносной трансивер с сенсорным экраном
// стрелочный S-метр
// TFT панель 5" 800x480
// 480/5 = 96, 800/16=50

#define SWRMAX	(SWRMIN * 40 / 10)	// 4.0 - значение на полной шкале (на этом дизайне нет, просто для того чтобы компилировлось)
enum {
	DLEM = 30,		// Menu window upper line
	DLES = 30 + 9,		// spectrum window upper line
	DLEB = 96 - GRID2Y(1) - 1,		// 96-5	- bottom line
	MIDMENU = 30,
	//
	DLE_unused
};

/* параметры спектра/водопада */
#define BDTH_ALLRX 50 					// ширина зоны для отображение графического окна на индикаторе
#define BDCV_ALLRX ((DLEB - DLES) - 1)	// количество cells, отведенное под панораму и волопад.
#define BDTH_ALL 50 					// ширина индикатора
#define RTTYSPEC 20						// высота, занятая показом спектра при RTTY

/* параметры S-метра */
enum
{
	BDTH_ALLRXBARS = 30,	// ширина зоны для отображение барграфов на индикаторе


	BDTH_LEFTRX = 17,	// ширина индикатора баллов (без плюсов)
	BDTH_RIGHTRX = BDTH_ALLRXBARS - BDTH_LEFTRX,	// ширина индикатора плюсов
	BDTH_SPACERX = 0,
	BDTH_ALLSWR = 16,
	BDTH_SPACESWR = 2,
	BDTH_ALLPWR = 12,
	BDTH_SPACEPWR = 0,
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
#if WITHRTTY
	DPAGE1,					// Страница, в которой отображаются основные (или все)
#endif /* WITHRTTY */
	DISPLC_MODCOUNT
};

enum
{
	PG0 = REDRSUBSET(DPAGE0),
#if WITHRTTY
	PG1 = REDRSUBSET(DPAGE1),
#else /* WITHRTTY */
	PG1 = 0,
#endif /* WITHRTTY */
	PG0_1 = PG0 | PG1,
	PGALL = PG0_1 | REDRSUBSET_MENU,
	PGWFL = PG0,	// страница отображения водопада
	PGSPE = PG0,	// страница отображения панорамы
	PGSWR = PG0,	// страница отоюражения S-meter и SWR-meter
	PGLATCH = REDRSUBSET_LATCH,	// страницы, на которых возможно отображение водопада или панорамы.
	PGSLP = REDRSUBSET_SLEEP,
	PGINI = REDRSUBSET_INIT,
	PGEVENT = REDRSUBSET_EVENT,
	PGunused
};

#define DISPLC_WIDTH	8	// количество цифр в отображении частоты
#define DISPLC_RJ		0	// количество скрытых справа цифр в отображении частоты
#define DISPLC_RADIUS 	5	// радиус закругления углов плиток в dzones

// 480/5 = 96, 800/16=50
// 272/5 = 54, 480/16=30 (old)

// File: g_x800_y480_veloci_v1.h
static const dzone_t dzones [] =
{
	{	0,	0,	0, 0, display2_preparebg,	& dzi_default, REDRSUBSET_SHOW, }, // Стирание фона

	{	0,	0,	160,	25,	display2_ENC1F,	& dzi_compat, PGALL, },
	{	160,	0,	160,	25,	display2_ENC2F,	& dzi_compat, PGALL, },

//	{	0,	0, 	112,	25,	display2_siglevel7, 	& dzi_siglevel, PGALL, },	// signal level dBm
	//{	0,	0, 	80,	25,	display2_smeors5, 	& dzi_compat, PGALL, },	// уровень сигнала в баллах S или dBm
	//{	160,	0,	64,	25,	display2_rxbwval4,	& dzi_rxbwval, PGALL, },	// RX BW value
	{	320,	0,	48,	25,	display2_txrxstate2, 	& dzi_txrx, PGALL, },
	{	368,	0,	80,	25,	display2_att4,		& dzi_attenuator, PGALL, },
	{	448,	0,	64,	25,	display2_preovf3,		& dzi_preamp_ovf, PGALL, },

	{	512,	0,	144,	25,	display2_ENC3F,	& dzi_compat, PGALL, },
	{	656,	0,	144,	25,	display2_ENC4F,	& dzi_compat, PGALL, },



#if WITHBARS
	{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX,	display2_sm_ft857_init,	NULL, PGINI, },	//  Инициализация стрелочного прибора
	{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX, 	display2_sm_ft857_draw,		& dzi_compat, PGALL, },	//  Инициализация стрелочного прибора
//	{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX,	display2_smeter15_init,	NULL, PGINI, },	//  Инициализация стрелочного прибора
//	{   0, 	25,  SM_BG_W_PIX, SM_BG_H_PIX, 	display2_smeter15,		& dzi_compat, PGALL, },	//  Инициализация стрелочного прибора

	//	{   0, 	25,	240,	95,	display2_dummy, 		& dzi_smtr2, PGALL, },	// Placeholder
#endif /* WITHBARS */
#if WITHAFSPECTRE
	{	0,	25,	0,	0,	display2_af_spectre15_init,		NULL, PGINI, },
	{	0,	25,	0,	0,	display2_af_spectre15_latch,	NULL,	PGLATCH, },
	{	0,	25,	SM_BG_W_PIX,	SM_BG_H_PIX,	display2_af_spectre15,			& dzi_compat, PGALL, },
#endif /* WITHAFSPECTRE */

	{	0,	0,	0, 0, 	display2_freqX_init,	& dzi_default, PGINI, },	// MAIN FREQ Частота (большие цифры)

	//{	240, 	25, 	16, 	40,	display2_freqmode_a, & dzi_default, PGALL, },	// Отображение режима настройки VFO A
	{	240, 	25,		80,	25,	display2_mode3_a,	& dzi_modea,	PGALL, },	// SSB/CW/AM/FM/...
	{	240,	50,		80,	25,	display2_lockstate4_a, & dzi_lock_a, PGALL, },	// LOCK
	{	240, 	75,		80,	25,	display2_mode3_b,	& dzi_modeb,	PGALL, },	// SSB/CW/AM/FM/...
	{	240,	100,	80,	25,	display2_lockstate4_b, & dzi_lock_b, PGALL, },	// LOCK
	{	240,	125, 	80,	25,	display2_vfomode5,	& dzi_vfomode, PGALL, },	// SPLIT
	{	320,	125,	80,	25,	display2_dwatch4,	& dzi_dwatch, PGALL, },	// DUAL

	{	320,	25,		288, 55,	display2_freqX_a,	& dzi_freqa, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.
	//{	240,	40,		224, 40,	display2_freqX_a_x075,	& dzi_freqa, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.

	{	656, 	25, 	128,	25, 	display_ritxitoffset, & dzi_default, PGALL, },	//

	// размещены под S-метром (15 ячеек)
	//{	0, 	125,	96,	25,	display2_voltlevelV, & dzi_voltlevel, PGALL, },	// voltmeter with "V"
	{	96, 	125,	96,		25,	display2_currlevelA, & dzi_currlevel, PGALL, },	// PA drain current d.dd with "A"

	{	400,	125,	96,		25,	display2_ant5,	& dzi_antenna, PGALL, },
	{	496, 	125,	64,		25,	display2_byp3,	& dzi_bypass, PGALL, },	// TUNER BYPASS state (optional)
	////{ 	448, 125, 64,		25,	display2_dummy, & dzi_default, PGALL, },	// Placeholder
	//{	512, 	125,	64,		25,	display2_rec3,	& dzi_rec, PGALL, },	// Отображение режима записи аудио фрагмента
	{	640, 	125,	64,		25,	display2_datamode3,	& dzi_datamode, PGALL, },	// DATA mode indicator
	{	704, 	125,	64,		25,	display2_spk3,	& dzi_spk, PGALL, },	// отображение признака включения динамика

	{	640, 	50,		64,		25,	display2_rxbw3,	& dzi_rxbw, PGALL, },	// 3.1 / 0,5 / WID / NAR
	//{	704, 	50,		96,		25,	display2_agc3,	& dzi_agc, PGALL, },	// AGC mode
	{	704,	50,		96,		25,	display2_rxbwval4,	& dzi_rxbwval, PGALL, },	// RX BW value

	{	640, 	75,		64,		25,	display2_nr3,	& dzi_nr, PGALL, },	// NR
	{	704, 	75,		96,		25,	display2_notch5,	& dzi_notch, PGALL, },	// NOTCH on/off

	////{	384,	100,	192,	25,	display2_freqX_b,	& dzi_freqb, PGALL, },	// SUB FREQ 144.150.000
	//{	240, 85, 16, 	40,	display2_freqmode_b, & dzi_default, PGALL, },	// Отображение режима настройки VFO B
	{	320,	85,		224, 	40,	display2_freqX_b_x075,	& dzi_freqb_x075, PGALL, },	// MAIN FREQ Частота Герцы маленьким шрифтом.
	{	576, 100, 		64,		25,	display2_bkin3,	& dzi_bkin, PGALL, },	// BREAK-IN
	{	640, 100,		64,		25,	display2_voxtune3,	& dzi_voxtune, PGALL, },	// VOX

	//{	384, 150,	160,	25,	display2_freqmeter10, & dzi_default, PGALL, },	// измеренная частота опоры
	//{	576, 150,	128,	25,	display2_freqdelta8, & dzi_default, PGALL, },	// выход ЧМ демодулятора

	{	0,	DLES * 5,	BDTH_ALLRX * 16,	(DLEB - DLES - 1) * 5,	display2_wfl_init,		NULL,	PGINI, },	// формирование палитры водопада
	{	0,	DLES * 5,	BDTH_ALLRX * 16,	(DLEB - DLES - 1) * 5,	display2_latchcombo,	NULL,	PGLATCH, },	// формирование данных спектра для последующего отображения спектра или водопада
	{	0,	DLES * 5,	BDTH_ALLRX * 16,	(DLEB - DLES - 1) * 5,	display2_gcombo,		& dzi_gcombo, PGWFL | PGSPE, },// подготовка изображения спектра и волрада

	{	0,	DLEB * 5,	208,	25,	display2_datetime12,	& dzi_datetime12, PGALL,	},	// DATE&TIME Jan-01 13:40
	//{	208,	DLEB * 5,	160,	25,	display2_span9,			& dzi_default, PGALL, },	/* Получить информацию об ошибке настройки в режиме SAM */
#if WITHMGLOOP
	{	208,	DLEB * 5, 	160, 25, display2_mla9,		& dzi_compat, PGALL, },
#endif /* WITHMGLOOP */
	{	368, DLEB * 5,	96,	25,	display2_thermo,		& dzi_thermo, PG0_1, },	// thermo sensor
	{	464, DLEB * 5,	64,	25,	display2_usbsts3,		& dzi_usbact, PG0_1, },	// USB host status
	{	528, DLEB * 5,	48,	25,	display2_btsts2,		& dzi_btact, PG0_1, },	// отображение состояния USB BT
	{	576, DLEB * 5,	128,	25,	display2_classa7,		& dzi_classa, PG0_1, },	// Class-A power amplifier
	//{	704, DLEB * 5, 	96,  25, 	display2_rxctcss5, 		& dzi_compat, PG0_1, },
	{	704, DLEB * 5,	96,	25,	display2_voltlevelV, 	& dzi_voltlevel, PG0_1, },	// voltmeter with "V"
	//{	448, DLEB * 5,	160,	25,	display2_freqmeter10, 	& dzi_default, PGALL, },	// измеренная частота опоры

#if WITHMENU
	{	0, DLEM * 5,	BDTH_ALLRX * 16, (DLEB - DLEM - 1) * 5, display2_multilinemenu_block,	& dzi_compat, REDRSUBSET_MENU, }, //Блок с пунктами меню (группы)
#if WITHAUTOTUNER
	{	464, DLEB * 5,	336,	25,			display2_swrsts20,	& dzi_compat, REDRSUBSET_MENU, },	// SWR METER display
#endif /* WITHAUTOTUNER */
	// Middle bar
	{	0, MIDMENU * 5,	BDTH_ALLRX * 16,	40,	display2_midbar,  	& dzi_compat, PG0, },
#endif /* WITHMENU */

#if WITHRTTY

	{	0, MIDMENU * 5, 		BDTH_ALLRX * 16, 	RTTYSPEC * 5, 						display2_spectrum,	& dzi_compat, PG1, },	// Вывод спектроанализатора
	{	0, (MIDMENU + RTTYSPEC) * 5, 	BDTH_ALLRX * 16, 	(DLEB - MIDMENU - 1 - RTTYSPEC) * 5, 	display2_vtty,		& dzi_compat, PG1, },	// Вывод текущего состояния протокола
	{	0, (MIDMENU + RTTYSPEC) * 5,	 BDTH_ALLRX * 16, 	(DLEB - MIDMENU - 1 - RTTYSPEC) * 5, 	display2_vtty_init,	& dzi_compat, PGINI, },	// Подготовка видеобуфера окна протокола
#endif /* WITHRTTY */

	// sleep mode display
	{	0, 25, 240, 200, display2_clock_draw, & dzi_compat, PGSLP, },
	{	240, 25, 240, 200, display2_voltmeter_draw, & dzi_compat, PGSLP, },
	{	80,	DLEB * 5,	208,	20,	display2_datetime12,		& dzi_datetime12, PGSLP, },	// DATE & TIME // DATE&TIME Jan-01 13:40
	{	320, DLEB * 5,	96,	20,	display2_voltlevelV, 	& dzi_voltlevel, PGSLP, },	// voltmeter with "V"

	{	0, 0, 0, 0, display2_eventmain,	& dzi_default, EVENTSUBSET(DPAGE0) | EVENTSUBSET(DPAGE1) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */
	{	0, 0, 0, 0, display2_eventmenu,	& dzi_default, EVENTSUBSET(PAGEMENU) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */

	{	0,	0,	0, 0, display2_showmain,	& dzi_default, REDRSUBSET_SHOW, }, // запись подготовленного изображения на главный дисплей
};

static const dzone_t dzones_alt [] =
{
	{	0,	0,	0, 0, display2_preparebg,	& dzi_default, REDRSUBSET_SHOW, }, // Стирание фона
	{	0,	0,	0, 0, display2_garmin_ui_draw,	& dzi_default, PGALL, }, // demo


	{	0, 0, 0, 0, display2_eventmain,	& dzi_default, EVENTSUBSET(DPAGE0) | EVENTSUBSET(DPAGE1) | REDRSUBSET_EVENT, }, /* вызов обработчиков, зависящих от режима отображения */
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
	enum { YSTEP = 5 };		// количество ячеек разметки на одну строку меню
	p->multilinemenu_max_rows = (DLEB - DLEM) / YSTEP;
	p->ystep = YSTEP;	// количество ячеек разметки на одну строку меню
	p->reverse = 1;
	p->valuew = 9;	/* количество текстовых символов занимаемых полем вывола значения в меню. */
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

static const char hftrx_layout_html0 [] =
R"##(
<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN" "http://www.w3.org/TR/html4/loose.dtd">
<html>
<head>
<meta charset="utf-8">
<title>HF TRX 800x480</title>
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<!--link rel="stylesheet" type="text/css" href="hftrx.css"-->
<style>
 #id1 { position:absolute; left:0px; top:0px; width:160px; height:25px; }
 #id2 { position:absolute; left:160px; top:0px; width:160px; height:25px; }
 #txrx { position:absolute; left:320px; top:0px; width:48px; height:25px; }
 #ant { position:absolute; left:368px; top:0px; width:80px; height:25px; }
 #ant { position:absolute; left:448px; top:0px; width:64px; height:25px; }
 #id6 { position:absolute; left:512px; top:0px; width:144px; height:25px; }
 #id7 { position:absolute; left:656px; top:0px; width:144px; height:25px; }
 #id9 { position:absolute; left:0px; top:25px; width:240px; height:98px; }
 #mode-a { position:absolute; left:240px; top:25px; width:80px; height:25px; }
 #lock { position:absolute; left:240px; top:50px; width:80px; height:25px; }
 #mode-b { position:absolute; left:240px; top:75px; width:80px; height:25px; }
 #lock { position:absolute; left:240px; top:100px; width:80px; height:25px; }
 #vfomode { position:absolute; left:240px; top:125px; width:80px; height:25px; }

 #id16 { position:absolute; left:320px; top:125px; width:80px; height:25px; }
 #freq-a { position:absolute; left:320px; top:25px; width:288px; height:55px; }
 #default { position:absolute; left:656px; top:25px; width:128px; height:25px; }

 #currlevel { position:absolute; left:96px; top:125px; width:96px; height:25px; }
 #ant { position:absolute; left:400px; top:125px; width:96px; height:25px; }
 #byp { position:absolute; left:496px; top:125px; width:64px; height:25px; }
 #datamode { position:absolute; left:640px; top:125px; width:64px; height:25px; }
 #spk { position:absolute; left:704px; top:125px; width:64px; height:25px; }
 #rxbw { position:absolute; left:640px; top:50px; width:64px; height:25px; }
 #rxbwval { position:absolute; left:704px; top:50px; width:96px; height:25px; }
 #nr { position:absolute; left:640px; top:75px; width:64px; height:25px; }
 #notch { position:absolute; left:704px; top:75px; width:96px; height:25px; }
 #freq-b { position:absolute; left:320px; top:85px; width:224px; height:40px; }
 #bkin { position:absolute; left:576px; top:100px; width:64px; height:25px; }
 #voxtune { position:absolute; left:640px; top:100px; width:64px; height:25px; }

 #gcombo { position:absolute; left:0px; top:195px; width:800px; height:250px; }
 #datetime12 { position:absolute; left:0px; top:450px; width:208px; height:25px; }
 #thermo { position:absolute; left:368px; top:450px; width:96px; height:25px; }
 #usbact { position:absolute; left:464px; top:450px; width:64px; height:25px; }
 #bt { position:absolute; left:528px; top:450px; width:48px; height:25px; }
 #classa { position:absolute; left:576px; top:450px; width:128px; height:25px; }

 #voltlevel { position:absolute; left:704px; top:450px; width:96px; height:25px; }
 #id42 { position:absolute; left:0px; top:150px; width:800px; height:40px; }
</style>
</head>
<body style="background-color:orange;">
 <div id="id1" style="background-color:blue; color:black;">W</div>
 <div id="id2" style="background-color:blue; color:black;">W</div>
 <div id="txrx" style="background-color:blue; color:black;"><img src='txrx'/></div>
 <div id="ant" style="background-color:blue; color:black;"><img src='ant'/></div>
 <div id="ant" style="background-color:blue; color:black;"><img src='ant'/></div>
 <div id="id6" style="background-color:blue; color:black;">W</div>
 <div id="id7" style="background-color:blue; color:black;">W</div>
 <div id="id9" style="background-color:blue; color:black;">W</div>
 <div id="mode-a" style="background-color:blue; color:black;"><img src='mode-a'/></div>
 <div id="lock" style="background-color:blue; color:black;"><img src='lock'/></div>
 <div id="mode-b" style="background-color:blue; color:black;"><img src='mode-b'/></div>
 <div id="lock" style="background-color:blue; color:black;"><img src='lock'/></div>
 <div id="vfomode" style="background-color:blue; color:black;"><img src='vfomode'/></div>
 <div id="id16" style="background-color:blue; color:black;">W</div>
 <div id="freq-a" style="background-color:blue; color:black;"><img src='freq-a'/></div>
 <div id="default" style="background-color:blue; color:black;"><img src='default'/></div>
 <div id="currlevel" style="background-color:blue; color:black;"><img src='currlevel'/></div>
 <div id="ant" style="background-color:blue; color:black;"><img src='ant'/></div>
 <div id="byp" style="background-color:blue; color:black;"><img src='byp'/></div>
 <div id="datamode" style="background-color:blue; color:black;"><img src='datamode'/></div>
 <div id="spk" style="background-color:blue; color:black;"><img src='spk'/></div>
 <div id="rxbw" style="background-color:blue; color:black;"><img src='rxbw'/></div>
 <div id="rxbwval" style="background-color:blue; color:black;"><img src='rxbwval'/></div>
 <div id="nr" style="background-color:blue; color:black;"><img src='nr'/></div>
 <div id="notch" style="background-color:blue; color:black;"><img src='notch'/></div>
 <div id="freq-b" style="background-color:blue; color:black;"><img src='freq-b'/></div>
 <div id="bkin" style="background-color:blue; color:black;"><img src='bkin'/></div>
 <div id="voxtune" style="background-color:blue; color:black;"><img src='voxtune'/></div>
 <div id="gcombo" style="background-color:blue; color:black;"><img src='gcombo'/></div>
 <div id="datetime12" style="background-color:blue; color:black;"><img src='datetime12'/></div>
 <div id="thermo" style="background-color:blue; color:black;"><img src='thermo'/></div>
 <div id="usbact" style="background-color:blue; color:black;"><img src='usbact'/></div>
 <div id="bt" style="background-color:blue; color:black;"><img src='bt'/></div>
 <div id="classa" style="background-color:blue; color:black;"><img src='classa'/></div>
 <div id="voltlevel" style="background-color:blue; color:black;"><img src='voltlevel'/></div>
 <div id="id42" style="background-color:blue; color:black;">W</div>
</body>
</html>
)##";

static const char hftrx_layout_html1 [] =
R"##(
<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN" "http://www.w3.org/TR/html4/loose.dtd">
<html>
<head>
<meta charset="utf-8">
<title>HF TRX 800x480</title>
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<!--link rel="stylesheet" type="text/css" href="hftrx.css"-->
<style>
 #id1 { position:absolute; left:0px; top:0px; width:160px; height:25px; }
 #id2 { position:absolute; left:160px; top:0px; width:160px; height:25px; }
 #txrx { position:absolute; left:320px; top:0px; width:48px; height:25px; }
 #ant { position:absolute; left:368px; top:0px; width:80px; height:25px; }
 #ant { position:absolute; left:448px; top:0px; width:64px; height:25px; }
 #id6 { position:absolute; left:512px; top:0px; width:144px; height:25px; }
 #id7 { position:absolute; left:656px; top:0px; width:144px; height:25px; }
 #id9 { position:absolute; left:0px; top:25px; width:240px; height:98px; }
 #mode-a { position:absolute; left:240px; top:25px; width:80px; height:25px; }
 #lock { position:absolute; left:240px; top:50px; width:80px; height:25px; }
 #mode-b { position:absolute; left:240px; top:75px; width:80px; height:25px; }
 #lock { position:absolute; left:240px; top:100px; width:80px; height:25px; }
 #vfomode { position:absolute; left:240px; top:125px; width:80px; height:25px; }

 #id16 { position:absolute; left:320px; top:125px; width:80px; height:25px; }
 #freq-a { position:absolute; left:320px; top:25px; width:288px; height:55px; }
 #default { position:absolute; left:656px; top:25px; width:128px; height:25px; }

 #currlevel { position:absolute; left:96px; top:125px; width:96px; height:25px; }
 #ant { position:absolute; left:400px; top:125px; width:96px; height:25px; }
 #byp { position:absolute; left:496px; top:125px; width:64px; height:25px; }
 #datamode { position:absolute; left:640px; top:125px; width:64px; height:25px; }
 #spk { position:absolute; left:704px; top:125px; width:64px; height:25px; }
 #rxbw { position:absolute; left:640px; top:50px; width:64px; height:25px; }
 #rxbwval { position:absolute; left:704px; top:50px; width:96px; height:25px; }
 #nr { position:absolute; left:640px; top:75px; width:64px; height:25px; }
 #notch { position:absolute; left:704px; top:75px; width:96px; height:25px; }
 #freq-b { position:absolute; left:320px; top:85px; width:224px; height:40px; }
 #bkin { position:absolute; left:576px; top:100px; width:64px; height:25px; }
 #voxtune { position:absolute; left:640px; top:100px; width:64px; height:25px; }

 #datetime12 { position:absolute; left:0px; top:450px; width:208px; height:25px; }
 #thermo { position:absolute; left:368px; top:450px; width:96px; height:25px; }
 #usbact { position:absolute; left:464px; top:450px; width:64px; height:25px; }
 #bt { position:absolute; left:528px; top:450px; width:48px; height:25px; }
 #classa { position:absolute; left:576px; top:450px; width:128px; height:25px; }

 #voltlevel { position:absolute; left:704px; top:450px; width:96px; height:25px; }
 #id43 { position:absolute; left:0px; top:150px; width:800px; height:100px; }
 #id44 { position:absolute; left:0px; top:250px; width:800px; height:195px; }
</style>
</head>
<body style="background-color:orange;">
 <div id="id1" style="background-color:blue; color:black;">W</div>
 <div id="id2" style="background-color:blue; color:black;">W</div>
 <div id="txrx" style="background-color:blue; color:black;"><img src='txrx'/></div>
 <div id="ant" style="background-color:blue; color:black;"><img src='ant'/></div>
 <div id="ant" style="background-color:blue; color:black;"><img src='ant'/></div>
 <div id="id6" style="background-color:blue; color:black;">W</div>
 <div id="id7" style="background-color:blue; color:black;">W</div>
 <div id="id9" style="background-color:blue; color:black;">W</div>
 <div id="mode-a" style="background-color:blue; color:black;"><img src='mode-a'/></div>
 <div id="lock" style="background-color:blue; color:black;"><img src='lock'/></div>
 <div id="mode-b" style="background-color:blue; color:black;"><img src='mode-b'/></div>
 <div id="lock" style="background-color:blue; color:black;"><img src='lock'/></div>
 <div id="vfomode" style="background-color:blue; color:black;"><img src='vfomode'/></div>
 <div id="id16" style="background-color:blue; color:black;">W</div>
 <div id="freq-a" style="background-color:blue; color:black;"><img src='freq-a'/></div>
 <div id="default" style="background-color:blue; color:black;"><img src='default'/></div>
 <div id="currlevel" style="background-color:blue; color:black;"><img src='currlevel'/></div>
 <div id="ant" style="background-color:blue; color:black;"><img src='ant'/></div>
 <div id="byp" style="background-color:blue; color:black;"><img src='byp'/></div>
 <div id="datamode" style="background-color:blue; color:black;"><img src='datamode'/></div>
 <div id="spk" style="background-color:blue; color:black;"><img src='spk'/></div>
 <div id="rxbw" style="background-color:blue; color:black;"><img src='rxbw'/></div>
 <div id="rxbwval" style="background-color:blue; color:black;"><img src='rxbwval'/></div>
 <div id="nr" style="background-color:blue; color:black;"><img src='nr'/></div>
 <div id="notch" style="background-color:blue; color:black;"><img src='notch'/></div>
 <div id="freq-b" style="background-color:blue; color:black;"><img src='freq-b'/></div>
 <div id="bkin" style="background-color:blue; color:black;"><img src='bkin'/></div>
 <div id="voxtune" style="background-color:blue; color:black;"><img src='voxtune'/></div>
 <div id="datetime12" style="background-color:blue; color:black;"><img src='datetime12'/></div>
 <div id="thermo" style="background-color:blue; color:black;"><img src='thermo'/></div>
 <div id="usbact" style="background-color:blue; color:black;"><img src='usbact'/></div>
 <div id="bt" style="background-color:blue; color:black;"><img src='bt'/></div>
 <div id="classa" style="background-color:blue; color:black;"><img src='classa'/></div>
 <div id="voltlevel" style="background-color:blue; color:black;"><img src='voltlevel'/></div>
 <div id="id43" style="background-color:blue; color:black;">W</div>
 <div id="id44" style="background-color:blue; color:black;">W</div>
</body>
</html>
)##";

const char * display2_gethtml(uint_fast8_t page)
{
	return page ? hftrx_layout_html1 : hftrx_layout_html0;
}

#endif /* WITHRENDERHTML */


