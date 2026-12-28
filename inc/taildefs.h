/* $Id$ */
#ifndef TAILDEFS_H_INCLUDED
#define TAILDEFS_H_INCLUDED


#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

// В зависимости от типа платы - какие микросхемы применены в синтезаторе

#ifndef HARDWARE_H_INCLUDED
	#error PLEASE, DO NOT USE THIS FILE DIRECTLY. USE FILE "hardware.h" INSTEAD.
#endif

typedef enum
{
	SPIC_MODE0,
	SPIC_MODE1,
	SPIC_MODE2,
	SPIC_MODE3,
	//
	SPIC_MODES_COUNT
} spi_modes_t;

#define	SPISPEED400k	400000u	/* 400 kHz для низкоскоростных микросхем */

typedef enum
{
	SPIC_SPEED200k,	/* 200 kHz для XPT2046  */
	SPIC_SPEED400k,	/* 400 kHz для MCP3208, DS1305 */
	SPIC_SPEED1M,	/* 1 MHz для XPT2046 */
	SPIC_SPEED2M,	/* 2 MHz для XPT2046 */
	SPIC_SPEED4M,	/* 4 MHz для CS4272 */
	SPIC_SPEED10M,	/* 10 MHz для ILI9341 */
	SPIC_SPEED12M,	/* 12 MHz */
	SPIC_SPEED24M,	/* 24 MHz - на системах с Allwinner */
	SPIC_SPEED25M,	/* 25 MHz  */
	SPIC_SPEED50M,	/* 50 MHz  */

	SPIC_SPEEDFAST,
	SPIC_SPEEDUFAST,	// Скорость для загрузки FPGA
#if WITHUSESDCARD
	SPIC_SPEEDSDCARD,	// Переключаемая скоростть - 400 кГц или требуемая для SD карты
#endif /* WITHUSESDCARD */
	//
	SPIC_SPEEDS_COUNT
} spi_speeds_t;

#define MULTIVFO ((HYBRID_NVFOS > 1) && (LO1MODE_HYBRID || LO1MODE_FIXSCALE))

#define LO1DIVIDEVCO (HYBRID_OCTAVE_80_160 || HYBRID_OCTAVE_128_256 || FIXSCALE_48M0_X1_DIV256)

#if defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI570)
	#define LO1MODE_DIRECT	1
	#define SYNTH_R1 1
	#define PLL1_FRACTIONAL_LENGTH	28	/* Si570: lower 28 bits is a fractional part */
	#undef DDS1_CLK_MUL
	#define DDS1_CLK_MUL	1
	#undef DDS1_CLK_DIV
	#define DDS1_CLK_DIV	1
#endif

#if defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_SI5351A)
	#define LO1MODE_DIRECT	1
	#define SYNTH_R1 1
	#define PLL1_FRACTIONAL_LENGTH	10	/* Si5351a: lower 10 bits is a fractional part */
	#undef DDS1_CLK_MUL
	#define DDS1_CLK_MUL	1
	#undef DDS1_CLK_DIV
	#define DDS1_CLK_DIV	1
	#undef DDS2_CLK_MUL
	#define DDS2_CLK_MUL	1
	#undef DDS2_CLK_DIV
	#define DDS2_CLK_DIV	1
#endif

#if defined(PLL1_TYPE) && (PLL1_TYPE == PLL_TYPE_NONE)
	#define	PLL1_FRACTIONAL_LENGTH 0
	#define SYNTH_R1	1
	#undef DDS1_CLK_MUL
	#define DDS1_CLK_MUL	1
	#undef DDS1_CLK_DIV
	#define DDS1_CLK_DIV	1
#endif

#if defined (SPI_A2) && defined (SPI_A1) && defined (SPI_A0)
	// Три вывода формируют адрес
	// значения параметра target для выбора получателей на шите SPI
	#define SPI_CSEL0 (0 * SPI_A2 | 0 * SPI_A1 | 0 * SPI_A0)
	#define SPI_CSEL1 (0 * SPI_A2 | 0 * SPI_A1 | 1 * SPI_A0)
	#define SPI_CSEL2 (0 * SPI_A2 | 1 * SPI_A1 | 0 * SPI_A0)
	#define SPI_CSEL3 (0 * SPI_A2 | 1 * SPI_A1 | 1 * SPI_A0)
	#define SPI_CSEL4 (1 * SPI_A2 | 0 * SPI_A1 | 0 * SPI_A0)
	#define SPI_CSEL5 (1 * SPI_A2 | 0 * SPI_A1 | 1 * SPI_A0)
	#define SPI_CSEL6 (1 * SPI_A2 | 1 * SPI_A1 | 0 * SPI_A0)
	#define SPI_CSEL7 (1 * SPI_A2 | 1 * SPI_A1 | 1 * SPI_A0)

	#define SPI_ADDRESS_BITS (SPI_A2 | SPI_A1 | SPI_A0)	// маска, включающая все адресные биты

#elif defined (SPI_A1) && defined (SPI_A0)
	// Два вывода формируют адрес
	// значения параметра target для выбора получателей на шите SPI
	#define SPI_CSEL0 (0 * SPI_A1 | 0 * SPI_A0)
	#define SPI_CSEL1 (0 * SPI_A1 | 1 * SPI_A0)
	#define SPI_CSEL2 (1 * SPI_A1 | 0 * SPI_A0)
	#define SPI_CSEL3 (1 * SPI_A1 | 1 * SPI_A0)

	#define SPI_ADDRESS_BITS (SPI_A1 | SPI_A0)	// маска, включающая все адресные биты


#elif defined (SPI_A0)
	// Один вывод формируют адрес
	// значения параметра target для выбора получателей на шите SPI
	#define SPI_CSEL0 (0 * SPI_A0)
	#define SPI_CSEL1 (1 * SPI_A0)

	#define SPI_ADDRESS_BITS (SPI_A1 | SPI_A0)	// маска, включающая все адресные биты

#else
	// нет дешифратора адреса - прямое управление сигналами CS имеющихся SPI устройств.
#endif

// +++ TWI
/* TWI (I2C) interface */
#define I2C_RETRIES 3	/* количество повторов */

/* target device speed */
typedef struct i2c_parameters
{
	uint8_t ch;
	uint8_t usdelayv;	/* время задержки на полпериода скрости обмпена при программном формировании I2C */
} i2cp_t;

#define I2CP_I2C1	0	/* i2c_xxx */
#define I2CP_I2C2	1	/* i2c2_xxx */

void i2cp_intiialize(i2cp_t * p, unsigned ch, unsigned freq);	/* канал и скорость обмена */

#define I2C_READ_ACK 0  // i2c_read parameter
#define I2C_READ_ACK_1 1  // i2c_read parameter
#define I2C_READ_NACK 2		// ack_type - last parameterr in read block
#define I2C_READ_ACK_NACK 3		// чтение первого и единственного байта по I2C

void i2c_initialize(void);
void i2c_start(uint_fast8_t address);
void i2c_read(uint8_t * pdata, uint_fast8_t acknak);
void i2c_write(uint_fast8_t data);
void i2c_write_withrestart(uint_fast8_t data);	// запись, после чего restart
void i2c_waitsend(void);	// Вызвать после последнего i2c_write()
void i2c_stop(void);

// Работа со вторым каналом I2C
void i2c2_start(uint_fast8_t address);
void i2c2_read(uint8_t * pdata, uint_fast8_t acknak);
void i2c2_write(uint_fast8_t data);
void i2c2_write_withrestart(uint_fast8_t data);	// запись, после чего restart
void i2c2_waitsend(void);	// Вызвать после последнего i2c_write()
void i2c2_stop(void);

void i2cp_i2c_initialize(void);

/* Версии функций с указанием скорости и порта I2C */
void i2cp_start(const i2cp_t * p, uint_fast8_t address);
void i2cp_read(const i2cp_t * p, uint8_t * pdata, uint_fast8_t acknak);
void i2cp_write(const i2cp_t * p, uint_fast8_t data);
void i2cp_write_withrestart(const i2cp_t * p, uint_fast8_t data);	// запись, после чего restart
void i2cp_waitsend(const i2cp_t * p);	// Вызвать после последнего i2c_write()
void i2cp_stop(const i2cp_t * p);

void hardware_twi_master_configure(void);


#if WITHTWIHW
#define TWIBASEconcat(base, index) base ## index

#if CPUSTYLE_R7S721
	typedef struct st_riic TWI_t;
	#define TWIBASENAME(port) TWIBASEconcat(& RIIC, port)
#elif CPUSTYLE_ALLWINNER
	typedef TWI_TypeDef TWI_t;
	#define TWIBASENAME(port) TWIBASEconcat(TWI, port)
#elif CPUSTYLE_STM32F
	typedef TWI_TypeDef TWI_t;
	#define TWIBASENAME(port) TWIBASEconcat(I2C, port)
#elif CPUSTYLE_STM32MP1
	typedef TWI_TypeDef TWI_t;
#elif CPUSTYLE_ROCKCHIP
	typedef TWI_TypeDef TWI_t;
	#define TWIBASENAME(port) TWIBASEconcat(I2C, port)
#elif CPUSTYLE_XC7Z
	//typedef void /*SPI_Registers */ TWI_t;
	typedef XIicPs TWI_t;
	#define TWIBASENAME(port) TWIBASEconcat(xc7z_iicps, port)
//	#define TWIHARD_PTR TWI0	// TODO: move to cpu configuration
#else
	typedef void TWI_t;
#endif

#else	/* WITHTWIHW */
	typedef void TWI_t;
#endif /* WITHTWIHW */

int i2chwx_read(TWI_t * twi, uint16_t slave_address8b, uint8_t * buf, uint32_t size);
int i2chwx_write(TWI_t * twi, uint16_t slave_address8b, const uint8_t * buf, uint32_t size);
int i2chwx_write2(TWI_t * twi, uint16_t slave_address8b, const uint8_t * buf, uint32_t size, const uint8_t * buf2, uint32_t size2);
int i2chwx_exchange(TWI_t * twi, uint16_t slave_address8b, const uint8_t * wbuf, uint32_t wsize, uint8_t * rbuf, uint32_t rsize);	// Use repeated start without stop

/* return non-zero then error */
// LSB of slave_address8b ignored */
int i2chw_read(uint16_t slave_address8b, uint8_t * buf, uint32_t size);
int i2chw_write(uint16_t slave_address8b, const uint8_t * buf, uint32_t size);
int i2chw_write2(uint16_t slave_address8b, const uint8_t * buf, uint32_t size, const uint8_t * buf2, uint32_t size2);
int i2chw_exchange(uint16_t slave_address8b, const uint8_t * wbuf, uint32_t wsize, uint8_t * rbuf, uint32_t rsize);	// Use repeated start without stop
// --- TWI

typedef struct irqlspinlock_tag {
	ALIGNX_BEGIN volatile uint8_t lock ALIGNX_END;
#if WITHDEBUG
	const char * file;
	int line;
	uint_fast8_t cpuid;
#endif /* WITHDEBUG */
} LCLSPINLOCK_t;

#if WITHDEBUG
	#define IRQLSPINLOCK_INIT { 0, "z", 0, 255 }
	#define IRQLSPINLOCK_INITIALIZE(p) do { (p)->lock = 0; (p)->file = "n"; (p)->line = 0, (p)->cpuid = 255; } while (0)
	#define IRQLSPINLOCK_UNINITIALIZE(p) do { } while (0)
#else /* WITHDEBUG */
	#define IRQLSPINLOCK_INIT { 0, }
	#define IRQLSPINLOCK_INITIALIZE(p) do { (p)->lock = 0; } while (0)
	#define IRQLSPINLOCK_UNINITIALIZE(p) do { } while (0)
#endif /* WITHDEBUG */

/* newIRQL - уровень приоритета, прерывания с которым и ниже которого требуется запретить */
/* Работа с текущим ядром */
void RiseIrql_DEBUG(IRQL_t newIRQL, IRQL_t * oldIrql, const char * file, int line);
#define RiseIrql(newIRQL, oldIrqlv2) do { RiseIrql_DEBUG((newIRQL), (oldIrqlv2), __FILE__, __LINE__); } while (0)

/* Работа с текущим ядром */
void LowerIrql_DEBUG(IRQL_t newIRQL, const char * file, int line);
#define LowerIrql(newIRQL) do { LowerIrql_DEBUG((newIRQL), __FILE__, __LINE__); } while (0)

void InitializeIrql(IRQL_t newIRQL);

#if WITHSMPSYSTEM
	/* Пока привязка процессора обрабатывающего прерывание по приоритету. */
	#define TARGETCPU_SYSTEM (1u << 0)		// CPU #0
	#define TARGETCPU_RT 	(1u << 1)		// CPU #1
	#define TARGETCPU_OVRT 	(1u << 0)		// CPU #0

	void lclspin_lock(LCLSPINLOCK_t * __restrict lock, const char * file, int line);
	void lclspin_lock_yield(LCLSPINLOCK_t * __restrict lock, const char * file, int line);
	int lclspin_traylock(LCLSPINLOCK_t * __restrict lock, const char * file, int line);
	void lclspin_unlock(LCLSPINLOCK_t * __restrict lock);
	void lclspin_enable(void);	// Allwinner H3 - может работать с блокировками только после включения MMU

	#define LCLSPIN_LOCK(p) do { lclspin_lock(p, __FILE__, __LINE__); } while (0)
	#define LCLSPIN_LOCK_YIELD(p) do { lclspin_lock_yield(p, __FILE__, __LINE__); } while (0)
	#define LCLSPIN_TRAYLOCK(p) (lclspin_traylock(p, __FILE__, __LINE__))
	#define LCLSPIN_UNLOCK(p) do { lclspin_unlock(p); } while (0)

#else /* WITHSMPSYSTEM */
	/* Единственный процесор. */
	#define TARGETCPU_SYSTEM (1u << 0)		// CPU #0
	#define TARGETCPU_RT (1u << 0)			// CPU #0
	#define TARGETCPU_OVRT (1u << 0)		// CPU #0

	#define LCLSPIN_LOCK(p) do { (void) p; } while (0)
	#define LCLSPIN_LOCK_YIELD(p) do { (void) p; } while (0)
	#define LCLSPIN_TRAYLOCK(p) ((void) p, 1)
	#define LCLSPIN_UNLOCK(p) do { (void) p; } while (0)
	#define SPIN_LOCK2(p, f, l) do { (void) p; } while (0)
	#define SPIN_UNLOCK2(p) do { (void) p; } while (0)

#endif /* WITHSMPSYSTEM */

	/* Захват spinlock с установкой требуемого IRQL и сохранением ранее установленного */
	#define IRQLSPIN_LOCK(p, oldIrql, newirql) do { RiseIrql((newirql), (oldIrql)); LCLSPIN_LOCK((p)); } while (0)
	#define IRQLSPIN_LOCK_YIELD(p, oldIrql, newirql) do { RiseIrql((newirql), (oldIrql)); LCLSPIN_LOCK_YIELD((p)); } while (0)
	#define IRQLSPIN_UNLOCK(p, oldIrql) do { LCLSPIN_UNLOCK((p)); LowerIrql(oldIrql); } while (0)

#include "mslist.h"
	int local_waitlist(PRLIST_ENTRY list, LCLSPINLOCK_t * lock, IRQL_t irql, uint_fast32_t timeMS);

	// wait expected state of variable
	// return non-zero: timeout error
	// timeMS may be LOCAL_WAITINFINITY

	#define USBSYS_IRQL IRQL_SYSTEM
	#define CATSYS_IRQL IRQL_SYSTEM
	#define TICKER_IRQL IRQL_SYSTEM
	#define BRDSYS_IRQL IRQL_BOARD
	#define LFMSYS_IRQL IRQL_REALTIME
	#define DPCSYS_IRQL	IRQL_REALTIME
	#define ELKEY_IRQL 	IRQL_OVERREALTIME

	typedef void (* udpcfn_t)(void *);
	typedef struct dpcobj_tag
	{
		void * tag1;
		LIST_ENTRY item;
		uint8_t coreid;	// в какой список включили - 0..HARDWARE_NCORES-1
		uint8_t flag;
		udpcfn_t fn;
		void * ctx;
		uint8_t delflag;	// помечена для удаления
		char name [32];
		void * tag2;
	} dpcobj_t;

	void dpcobj_initialize(dpcobj_t * dp, udpcfn_t func, void * arg, const char * name);
	void board_dpc_processing(void);	// user-mode функция обработки списков запросов dpc на текущем процессоре
	uint_fast8_t board_dpc_coreid(void);	// получить core id текушего потока
	uint_fast8_t board_dpc_display_coreid(void);	// получить core id для UI потока
	uint_fast8_t board_dpc_addentry(dpcobj_t * dp, uint_fast8_t coreid);	// Запрос периодического вызова user-mode функциии (0 - уже помещён в список)
	uint_fast8_t board_dpc_call(dpcobj_t * dp, uint_fast8_t coreid); // Запрос отложенного вызова user-mode функции (0 - ранее запрошенный вызов еще не выполнился)
	uint_fast8_t board_dpc_delentry(dpcobj_t * dp);	// Удаление периодического вызова

	void board_dpc_initialize(void);	/* инициализация списка user-mode опросных функций */

uint_fast16_t usbd_dfu_get_xfer_size(uint_fast8_t alt);
uint_fast32_t usbd_dfu_get_area_base(uint_fast8_t alt);
uint_fast32_t usbd_dfu_get_area_size(uint_fast8_t alt);

void board_update(void);		/* вызвать эту функцию для вывода теневых значений в регистры */
uint_fast8_t hamradio_get_ft8cn(void);
void hamradio_tick_sof(void);

typedef uint_least64_t ftw_t;	/* тип, подходящий по размерам для хранения промежуточных результатов вычислений */
typedef uint_least64_t phase_t;

enum
{
	BOARD_CATMUX_USBCDC,
	BOARD_CATMUX_BTSPP,
	BOARD_CATMUX_DIN8,
	BOARD_CATMUX_count
};

void board_set_catmux(uint_fast8_t n);	// выбор одного из каналов CAT
uint_fast8_t board_get_catmux(void);
enum
{
	ELKEY_PADDLE_NONE = 0x00,
	ELKEY_PADDLE_DIT = 0x01,
	ELKEY_PADDLE_DASH = 0x02,
};

void hardware_elkey_timer_initialize(void);
void hardware_elkey_set_speed(uint_fast32_t ticksfreq);
void hardware_elkey_ports_initialize(void); // Инициализация входов электронного ключа, входа CAT_DTR
void hardware_ptt_port_initialize(void);	// Инициализация входа PTT, входа CAT_RTS и TXDISABLE

uint_fast8_t hardware_elkey_getpaddle(uint_fast8_t reverse);
uint_fast8_t hardware_get_ptt(void);
uint_fast8_t hardware_get_tune(void);	/* запрос от внешней аппаратуры на переход в режим TUNE */
uint_fast8_t hardware_get_txdisable(void);
void board_keybeep_enable(uint_fast8_t state);

#define MENUNONVRAM ((nvramaddress_t) ~ 0)		// такой адрес, что не соответствует ни одному настраиваемому параметру.

void save_i32(nvramaddress_t addr, uint_fast32_t v);	/* сохранение по указанному индексу в FRAM одного 32-битного слова */
uint_fast32_t restore_i32(nvramaddress_t addr); /* выборка по указанному индексу из FRAM одного 32-битного слова */
void save_i24(nvramaddress_t addr, uint_fast32_t v);	/* сохранение по указанному индексу в FRAM одного 24-битного слова */
uint_fast32_t restore_i24(nvramaddress_t addr); /* выборка по указанному индексу из FRAM одного 24-битного слова */
void save_i16(nvramaddress_t addr, uint_fast16_t v); /* сохранение по указанному индексу в FRAM одного 16-битного слова */
uint_fast16_t restore_i16(nvramaddress_t addr); /* выборка по указанному индексу из FRAM одного 16-битного слова */
void save_i8(nvramaddress_t addr, uint_fast8_t v); /* сохранение по указанному индексу в FRAM одного байта */
uint_fast8_t restore_i8(nvramaddress_t addr); /* выборка по указанному индексу из FRAM одного байта */

void nvram_write(nvramaddress_t addr, const uint8_t * data, unsigned len);
void nvram_read(nvramaddress_t addr, uint8_t * data, unsigned len);

uint_fast8_t board_get_adcinputs(void);	/* получить количество каналов АЦП, задействованных в устройстве - без MRR (mirror, cache) */
uint_fast8_t board_get_adcch(uint_fast8_t index);	/* получить канал АЦП но индексу в таблице */

void board_adc_initialize(void);
void board_usb_initialize(void);
void board_usb_activate(void);
void board_usb_deactivate(void);
void board_usb_deinitialize(void);


void board_adc_store_data(uint_fast8_t i, adcvalholder_t v);

void usbd_descriptors_initialize(uint_fast8_t HSdesc, uint_fast8_t ft8cnv);

struct descholder
{
	const uint8_t * data;
	unsigned size;
};

#define USBD_CONFIGCOUNT 4

extern struct descholder MsftStringDescr [1];	// Microsoft OS String Descriptor
extern struct descholder MsftCompFeatureDescr [1];	// Microsoft Compatible ID Feature Descriptor
extern struct descholder StringDescrTbl [];
extern struct descholder DeviceDescrTbl [1];	// Только одно
extern struct descholder ConfigDescrTbl [USBD_CONFIGCOUNT];
extern struct descholder DeviceQualifierTbl [USBD_CONFIGCOUNT];
extern struct descholder OtherSpeedConfigurationTbl [USBD_CONFIGCOUNT];
extern struct descholder BinaryDeviceObjectStoreTbl [1];
extern struct descholder HIDReportDescrTbl [1];
uint_fast8_t usbd_get_stringsdesc_count(void);
extern struct descholder ExtOsPropDescTbl [32];
extern struct descholder OtgDescTbl [1];

uint_fast16_t usbd_getuacinrtsmaxpacket(void);
uint_fast16_t usbd_getuacinmaxpacket(void);
uint_fast16_t usbd_getuacoutmaxpacket(void);

#define	 USBD_WCID_VENDOR_CODE 							0x44U	// WCID devices support

/* bmRequestType D6..5 Type */
#define  USB_REQ_TYPE_STANDARD                             0x00U
#define  USB_REQ_TYPE_CLASS                                0x20U
#define  USB_REQ_TYPE_VENDOR                               0x40U
#define  USB_REQ_TYPE_RESERVED                             0x60U

/* bmRequestType D4..0 Recipient */
#define  USB_REQ_RECIPIENT_DEVICE                          0x00U
#define  USB_REQ_RECIPIENT_INTERFACE                       0x01U
#define  USB_REQ_RECIPIENT_ENDPOINT                        0x02U
#define  USB_REQ_RECIPIENT_OTHER                           0x03U

/* Table 9-4. Standard Request Codes  */
/* bRequest , Value */
#define  USB_REQ_GET_STATUS                                0x00U
#define  USB_REQ_CLEAR_FEATURE                             0x01U
#define  USB_REQ_SET_FEATURE                               0x03U
#define  USB_REQ_SET_ADDRESS                               0x05U
#define  USB_REQ_GET_DESCRIPTOR                            0x06U
#define  USB_REQ_SET_DESCRIPTOR                            0x07U
#define  USB_REQ_GET_CONFIGURATION                         0x08U
#define  USB_REQ_SET_CONFIGURATION                         0x09U
#define  USB_REQ_GET_INTERFACE                             0x0AU
#define  USB_REQ_SET_INTERFACE                             0x0BU
#define  USB_REQ_SYNCH_FRAME                               0x0CU

/* Table 9-5. Descriptor Types of USB Specifications */
#define  USB_DESC_TYPE_DEVICE                              0x01U
#define  USB_DESC_TYPE_CONFIGURATION                       0x02U
#define  USB_DESC_TYPE_STRING                              0x03U
#define  USB_DESC_TYPE_INTERFACE                           0x04U
#define  USB_DESC_TYPE_ENDPOINT                            0x05U
#define  USB_DESC_TYPE_DEVICE_QUALIFIER                    0x06U
#define  USB_DESC_TYPE_OTHER_SPEED_CONFIGURATION           0x07U
#define  USB_DESC_TYPE_INTERFACE_POWER                     0x08U
#define  USB_DESC_TYPE_HID                                 0x21U
#define  USB_DESC_TYPE_HID_REPORT                          0x22U
#define  USB_DESC_TYPE_IAD                              0x0BU
#define  USB_DESC_TYPE_OTG                              0x09U
#define  USB_DESC_TYPE_BOS                              0x0FU

#define  USB_REQ_TYPE_STANDARD                          0x00U
#define  USB_REQ_TYPE_CLASS                             0x20U
#define  USB_REQ_TYPE_VENDOR                            0x40U
#define  USB_REQ_TYPE_MASK                              0x60U
#define  USB_REQ_TYPE_DIR                               0x80U	// IN for non-zero

#define USB_OTG_HS_MAX_PACKET_SIZE           512U
#define USB_OTG_FS_MAX_PACKET_SIZE            64U
#define USB_OTG_MAX_EP0_SIZE                  64U

#ifdef __cplusplus
}
#endif /* __cplusplus */

#if CPUSTYLE_R7S721
	#define RAMFUNC_NONILINE // __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 // __attribute__((__section__(".ramfunc")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_STM32MP1
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	#define RAMNOINIT_D1	__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_A64
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_T507
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_A733
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_A133
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_T113
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_T153
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_H3
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_V3S
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_VM14
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_F133
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_XC7Z
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	#define RAMNOINIT_D1	__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif (CPUSTYLE_STM32H7XX)
	//	ITCMRAM (rwx) : ORIGIN = 0x00000000, LENGTH = 64K	/* ITCMRAM-RAM */
	//	FLASH (rx)    : ORIGIN = 0x08000000, LENGTH = 2048K	/* FLASH on AXIM interface */
	//	DTCMRAM (rwx) : ORIGIN = 0x20000000, LENGTH = 128K	/* DTCMRAM Data DTCMRAM-RAM */
	//	RAM_D1 (xrw)  : ORIGIN = 0x24000000, LENGTH = 512K	/* AXI SRAM - LTDC frame buffer */
	//	RAM_D2 (xrw)  : ORIGIN = 0x30000000, LENGTH = 288K	/* SRAM1, SRAM2, SRAM3 */
	//	RAM_D3 (xrw)  : ORIGIN = 0x38000000, LENGTH = 64K	/* SRAM4 */
	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE __attribute__((noinline,__section__(".itcm")))  // удаление управления noinline добавило 2-3 процента быстродействия __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 __attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 - память доступная лоя DMA обмена */
	#define RAM_D1			__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			__attribute__((section(".ram_d2"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			__attribute__((section(".ram_d3"))) /* размещение в памяти SRAM_D3 */
	//#define RAMFRAMEBUFF	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		__attribute__((section(".ram_d1"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	//#define IDMA_RAM __attribute__((section(".vram")))
	#define IDMA_RAM __attribute__((section(".ram_d1")))

#elif (CPUSTYLE_STM32F7XX) && WITHSDRAMHW
//	#pragma name .data .sdramdata
//	#pragma name .bss .sdrambss
	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE __attribute__((noinline,__section__(".itcm")))  // удаление управления noinline добавило 2-3 процента быстродействия __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 __attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	//__attribute__((section(".sdrambss"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			__attribute__((section(".sdramdata"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".sdramdata")))

#elif (CPUSTYLE_STM32F7XX)
	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE __attribute__((noinline,__section__(".itcm")))  // удаление управления noinline добавило 2-3 процента быстродействия __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 __attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	//__attribute__((section(".sdram"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".sdram"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM //__attribute__((section(".sdramdata")))

#elif CPUSTYLE_STM32F4XX && (defined (STM32F429xx) || defined(STM32F407xx))
	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE  //__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 // __attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	//__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM //__attribute__((section(".sdramdata")))

#elif CPUSTYLE_STM32F4XX
	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE // __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 // __attribute__((__section__(".ramfunc")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	//__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM //__attribute__((section(".sdramdata")))

#elif CPUSTYLE_STM32L0XX
	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE //__attribute__((noinline,__section__(".itcm")))  // удаление управления noinline добавило 2-3 процента быстродействия __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 //__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	//__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM //__attribute__((section(".sdramdata")))

#elif CPUSTYLE_RK356X
	#define RAMFUNC_NONILINE ////__attribute__((__section__(".itcm"), noinline))
	#define RAMFUNC			 ////__attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	////__attribute__((section(".framebuff")))	/* память доступная лоя DMA обмена */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM			////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM		////__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA		//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC __attribute__((section(".ramnc")))
	#define IDMA_RAM __attribute__((section(".vram")))

#elif CPUSTYLE_ARM && 0

	#define VTRATTR	__attribute__ ((section("vtable"), used, aligned(256 * 4)))
	#define RAMFUNC_NONILINE __attribute__((noinline,__section__(".itcm")))  // удаление управления noinline добавило 2-3 процента быстродействия __attribute__((__section__(".ramfunc"), noinline))
	#define RAMFUNC			 __attribute__((__section__(".itcm")))
	//#define RAMNOINIT_D1	__attribute__((section(".noinit"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D1			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D2			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D1 */
	#define RAM_D3			//__attribute__((section(".bss"))) /* размещение в памяти SRAM_D2 */
	//#define RAMFRAMEBUFF	//__attribute__((section(".framebuff"))) /* размещение в памяти SRAM_D1 */
	#define RAMDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM */
	#define RAMBIGDTCM	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIGDTCM_MDMA	//__attribute__((section(".dtcm"))) /* размещение в памяти DTCM на процессорах где её много */
	#define RAMBIG			//__attribute__((section(".ram_d1"))) /* размещение в памяти SRAM_D1 */
	#define RAMNC //__attribute__((section(".ramnc")))
	#define IDMA_RAM //__attribute__((section(".vram")))

#else

	#error Undefined CPUSTYLE_xxxx

#endif

#if CPUSTYLE_XC7Z
#include "xc7z_inc.h"
#endif

#if WITHTOUCHGUI
#include "gui.h"
#include "src/simple-gui/gui_user_ext.h"
#endif /* WITHTOUCHGUI */

#if WITHUSESDCARD && WITHUSEEMMC
#error Now eMMC and SDCARD not supported together
#endif

#define WITHLINEINGAINMIN	0		/* код управления усилением входа с линии */
#define WITHLINEINGAINMAX	255		/* код управления усилением входа с линии */

#define WITHMIKEINGAINMIN	0		/* код управления усилением входа с микрофона, %  */
#define WITHMIKEINGAINMAX	100		/* код управления усилением входа с микрофона, %  */

#if WITHPOTIFGAIN
	// потенциометром
	#define	BOARD_IFGAIN_MIN	0		/* код управления усилением ВЧ тракта */
	#define	BOARD_IFGAIN_MAX	255		/* код управления усилением ВЧ тракта */
#else /* WITHPOTIFGAIN */
	// валкодером
	#define	BOARD_IFGAIN_MIN	0		/* код управления усилением ВЧ тракта */
	#define	BOARD_IFGAIN_MAX	25		/* код управления усилением ВЧ тракта */
#endif /* WITHPOTIFGAIN */

#if WITHPOTAFGAIN
	// потенциометром
	#define	BOARD_AFGAIN_MIN	0		/* код управления усилением НЧ тракта */
	#define	BOARD_AFGAIN_MAX	255		/* код управления усилением НЧ тракта */
#else /* WITHPOTAFGAIN */
	// валкодером
	#define	BOARD_AFGAIN_MIN	0		/* код управления усилением НЧ тракта */
	#define	BOARD_AFGAIN_MAX	25		/* код управления усилением НЧ тракта */
#endif /* WITHPOTAFGAIN */

#if defined (WITHUSBUACIN) && defined (WITHUSBUACOUT)
	#define WITHUSBUAC 1
#elif defined (WITHUSBUACIN)
	#define WITHUSBUAC 1
#elif defined (WITHUSBUACOUT)
	#define WITHUSBUAC 1
#elif WITHUSBUAC
	#define WITHUSBUACIN	1
	#define WITHUSBUACOUT	1
#endif /* WITHUSBUAC */

#if 0
#elif WIHSPIDFHW || WIHSPIDFSW
	// T113-s versions
	#define USBD_DFU_FLASH_XFER_SIZE 256	// match to (Q)SPI FLASH MEMORY page size
	#define USBD_DFU_FLASHNAME "W25Q128JV"
#else
	#define USBD_DFU_FLASH_XFER_SIZE 4096 //512	// match to (Q)SPI FLASH MEMORY page size
	#define USBD_DFU_FLASHNAME "SDCARD"
#endif

// Зависит от порядка устройств в const struct drvfunc * const drvfuncs []
#if (WITHUSESDCARD || WITHUSEEMMC) && WITHUSEUSBFLASH
	#define WITHISUF2RAWDISK_DEV 1	// device для FatFS diskio, используемый загрузчиком UF2 или DFU для записи прошивки
	#define FATFSAUDIORECDISK_NAME "0:"	// префикс имени файла для f_open - диск используемый для хранения аудиоданных или оригиналов файлов для записи на диск загрузчика
#elif (WITHUSESDCARD || WITHUSEEMMC) && ! WITHUSEUSBFLASH
	#define WITHISBOOTLOADERRAWDISK_DEV 0	// device для FatFS diskio, используемый загрузчиком
	#define WITHISUF2RAWDISK_DEV 0	// device для FatFS diskio, используемый загрузчиком UF2 или DFU для записи прошивки
	#define FATFSAUDIORECDISK_NAME "0:"	// префикс имени файла для f_open - диск используемый для хранения аудиоданных или оригиналов файлов для записи на диск загрузчика

#else
	#define FATFSBOOTDISK_NAME "0:"	// префикс имени файла для f_open - диск используемый для хранения файлов, используемый загрузчиком
	#define WITHISBOOTLOADERRAWDISK_DEV 0	// device для FatFS diskio, используемый загрузчиком
#endif

#endif /* TAILDEFS_H_INCLUDED */
