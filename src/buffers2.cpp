/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//
#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "buffers.h"
#include "clocks.h"
#include "formats.h"	// for debug prints

#include "mslist.h"
#include "audio.h"
#include "display/display.h"
#include "fontsys.h"
#include <atomic>

//#define WITHSEQTEST (1 && WITHDEBUG)
//#define WITHBUFFERSDEBUG (1 && WITHDEBUG)

#define DBG_PERIOD 100    // ms

#define WITHRESAMPLERS 1

#ifndef BUFOVERSIZE
	#define BUFOVERSIZE 1
#endif /* BUFOVERSIZE */

//#undef RAMNC
//#define RAMNC
#define RAMNCRX RAMNC	// память буферов приёма откуда-либо
#define RAMNCTX RAMNC	// память буферов передачи куда-либо

// Adaptive Jitter Buffer / Sample Slipping
// Одна из задач resampler - привести частоту кодека к требуемой для 48 кГц (lrckf=24576000, (clk=24571428)) = 0.99981396484375
// Для USB - исправляемая погрешность = 0.02% - один сэмпл добавить/убрать на 5000 сэмплов
static const unsigned SKIPSAMPLES_HDMI = 2000; // раз в 50 сэмплов добавление/удаление одного сэмпла
static const unsigned SKIPSAMPLES_BT = 50; // раз в 50 сэмплов добавление/удаление одного сэмпла
static const unsigned SKIPSAMPLES_USB = 5000;	// раз в 5000 сэмплов добавление/удаление одного сэмпла
static const unsigned SKIPSAMPLES_ETH = 5000;	// раз в 5000 сэмплов добавление/удаление одного сэмпла

static const unsigned SKIPSAMPLES_NOSLIPPING = 5;	//
static uintptr_t getfilled_dmabuffer16tx(void);

#if HARDWARE_NCORES > 2

#define VOICE16RX_CAPACITY 		(8 * BUFOVERSIZE)	// прием от кодекв
#define VOICE16TX_CAPACITY 		(16 * BUFOVERSIZE)	// должно быть достаточное количество буферов чтобы запомнить буфер с выхода speex
#define VOICE16TXMONI_CAPACITY 	(32 * BUFOVERSIZE)	// во столько же на сколько буфр от кодека больше чем буфер к кодеку (если наоборот - минимум)
#define VOICE16REC_CAPACITY 	(32 * BUFOVERSIZE)	// во столько же на сколько буфр от кодека больше чем буфер к кодеку (если наоборот - минимум)

#else

#define VOICE16RX_CAPACITY         (16 * BUFOVERSIZE)    // прием от кодекв
#define VOICE16TX_CAPACITY         (32 * BUFOVERSIZE)    // должно быть достаточное количество буферов чтобы запомнить буфер с выхода speex
#define VOICE16TXMONI_CAPACITY     (64 * BUFOVERSIZE)    // во столько же на сколько буфр от кодека больше чем буфер к кодеку (если наоборот - минимум)
#define VOICE16REC_CAPACITY     (64 * BUFOVERSIZE)    // во столько же на сколько буфр от кодека больше чем буфер к кодеку (если наоборот - минимум)
#endif

#define HDMI48TX_CAPACITY 		(32 * BUFOVERSIZE)

#define VOICE16RX_SLIPPING 0	// прием от кодека - требуется ли sample slipping
#define VOICE16TX_SLIPPING 0	// передача в кодек - требуется ли sample slipping
#define HDMI48TX_SLIPPING 1

#define UACINRTS192_CAPACITY ((48 / OUTSAMPLES_AUDIO48) * 32 * BUFOVERSIZE)
#define UACINRTS96_CAPACITY ((48 / OUTSAMPLES_AUDIO48) * 32 * BUFOVERSIZE)
#define UACIN48_CAPACITY ((48 / OUTSAMPLES_AUDIO48) * 32 * BUFOVERSIZE)	// должно быть достаточное количество буферов чтобы запомнить буфер с выхода speex

#define UACOUT48_CAPACITY ((48 / OUTSAMPLES_AUDIO48) * 32 * BUFOVERSIZE)

#define SPEEX_CAPACITY (5 * BUFOVERSIZE)

#define VOICE32RX_CAPACITY (16 * BUFOVERSIZE)
#define VOICE32TX_CAPACITY (16 * BUFOVERSIZE)

#define AUDIOREC_CAPACITY (18 * BUFOVERSIZE)

// usb host for audio
#define USBHUACOUT_FMT_CHANNELS_AUDIO48 2
#define USBHUACIN_FMT_CHANNELS_AUDIO48 2

#define USBHOSTIN48_CAPACITY  ((48 / USBHOUTSAMPLES_AUDIO48) * 32 * BUFOVERSIZE)
#define USBHOSTOUT48_CAPACITY ((48 / USBHOUTSAMPLES_AUDIO48) * 32 * BUFOVERSIZE)

#define BTSSCALE 1	// влияет на задержку

#define BTIN48_CAPACITY 4
#define BTOUT48_CAPACITY 16

#define MESSAGE_CAPACITY (12)
#define MESSAGE_IRQL IRQL_SYSTEM

#define MODEM8_CAPACITY (8)
#define MODEM8_IRQL IRQL_SYSTEM

#if WITHUSBHW
	#include "usb/usb200.h"
	#include "usb/usbch9.h"
#endif /* WITHUSBHW */

#include <string.h>		// for memset

static __INLINE void smp_rmb(void)
{
#if CPUSTYLE_RISCV
	__ASM volatile("fence r, r" : : : "memory");
#elif defined(__CORTEX_M)
	__ASM volatile("dmb" : : : "memory");
#elif defined(__aarch64__)
	__ASM volatile("dmb ishld" : : : "memory");
#elif defined(__ARM_ARCH) && (__ARM_ARCH >= 7)
	__ASM volatile("dmb ish" : : : "memory");
#else
	__ASM volatile("" : : : "memory");
#endif
}
static __INLINE void smp_wmb(void)
{
#if CPUSTYLE_RISCV
	__ASM volatile("fence w, w" : : : "memory");
#elif defined(__CORTEX_M)
	__ASM volatile("dmb" : : : "memory");
#elif defined(__aarch64__) || (defined(__ARM_ARCH) && (__ARM_ARCH >= 7))
	__ASM volatile("dmb ishst" : : : "memory");
#else
	__ASM volatile("" : : : "memory");
#endif
}

static __INLINE void smp_mb(void)
{
#if CPUSTYLE_RISCV
	__ASM volatile("fence rw, rw" : : : "memory");
#elif defined(__CORTEX_M)
	__ASM volatile("dmb" : : : "memory");
#elif defined(__aarch64__) || (defined(__ARM_ARCH) && (__ARM_ARCH >= 7))
	__ASM volatile("dmb ish" : : : "memory");
#else
	__ASM volatile("" : : : "memory");
#endif
}

#if defined CODEC1_TYPE
	adapter_t afcodecrx;		/* от микрофона */
	adapter_t afcodectx;		/* к наушникам */
#endif /* defined CODEC1_TYPE */

#if defined CODEC2_TYPE
	adapter_t ifcodecrx;		/* канал от FPGA к процессору */
	adapter_t ifcodectx;		/* канал от процессора к FPGA */
	adapter_t ifspectrumin96;	/* канал от FPGA к процессору */
	adapter_t ifspectrumin192;	/* канал от FPGA к процессору */
#endif /* defined CODEC2_TYPE */

#if WITHVITA49RX
	adapter_t vita49rx;	/* канал передачи в поток vita-49 */
	transform_t rts96tovita49;
#endif /* WITHVITA49RX */
#if WITHVITA49TX
	adapter_t vita49tx;	/* канал получения данных из потока vita-49 для пердачи в эфир */
	transform_t vita49torts96;
#endif /* WITHVITA49TX */

static adapter_t adhdmi48tx;			/* к HDMI */

#if WITHRTS96
	static adapter_t rts96in;	/* Аудиоданные (спектр) в компютер из трансивера */
#endif /* WITHRTS96 */

#if WITHRTS192
	static adapter_t rts192in;	/* Аудиоданные (спектр) в компютер из трансивера */
#endif /* WITHRTS96 */

#if WITHUSEAUDIOREC
	static adapter_t sdcardio;
#endif /* WITHUSEAUDIOREC */

#if WITHRTS96
transform_t if2rts96out;	// преобразование из выхода панорамы FPGA в формат UAB AUDIO RTS
#endif /* WITHRTS96 */

#if WITHRTS192
transform_t if2rts192out;	// преобразование из выхода панорамы FPGA в формат UAB AUDIO RTS
#endif /* WITHRTS192 */

#if WITHINTEGRATEDDSP

#if WITHUSBHW && WITHUSBUAC

static volatile uint_fast8_t uacinalt = UACINALT_NONE;		/* выбор альтернативной конфигурации для UAC IN interface */
static volatile uint_fast8_t uacinrtsalt = UACINRTSALT_NONE;		/* выбор альтернативной конфигурации для RTS UAC IN interface */
static volatile uint_fast8_t uacoutalt = UACOUTALT_NONE;

#else /* WITHUSBHW && WITHUSBUAC */

static const uint_fast8_t uacinalt = 0;		/* выбор альтернативной конфигурации для UAC IN interface */
static const uint_fast8_t uacinrtsalt = 0;		/* выбор альтернативной конфигурации для RTS UAC IN interface */
static const uint_fast8_t uacoutalt = 0;

#endif /* WITHUSBHW && WITHUSBUAC */

#if WITHUSBHW && defined (WITHUSBHW_HOST)

static volatile uint_fast8_t usbhostinalt  = 0;
static volatile uint_fast8_t usbhostoutalt = 0;
#else
static const uint_fast8_t    usbhostinalt  = 0;
static const uint_fast8_t    usbhostoutalt = 0;
#endif

#if WITHRTS192 || WITHRTS96

	static subscribeint32_t uacinrtssubscribe;

#endif /* WITHRTS96 */


#endif /* WITHINTEGRATEDDSP */


template<typename apptype, int ss, int nch>
class adapters
{
public:
	const char * name;
	adapter_t adp;
	adapters(int leftbit, int rightspace, const char * aname) :
		name(aname)
	{
		adpt_initialize(& adp, leftbit, rightspace, name);
	}

	// преобразование в буфер из внутреннего представления
	unsigned poke_LE(uint8_t * buff, apptype ch0, apptype ch1)
	{
		switch (nch)
		{
		case 1:
			switch (ss)
			{
			case 2:
				// 16 bit values - mono
				USBD_poke_u16(buff + 0 * ss, adpt_output(& adp, ch0));
				break;
			case 3:
				// 24 bit values - mono
				USBD_poke_u24(buff + 0 * ss, adpt_output(& adp, ch0));
				break;
			case 4:
				// 32 bit values - mono
				USBD_poke_u32(buff + 0 * ss, adpt_output(& adp, ch0));
				break;
			}
			break;

		case 2:
			switch (ss)
			{
			case 2:
				// 16 bit values - stereo
				USBD_poke_u16(buff + 0 * ss, adpt_output(& adp, ch0));
				USBD_poke_u16(buff + 1 * ss, adpt_output(& adp, ch1));
				break;
			case 3:
				// 24 bit values - stereo
				USBD_poke_u24(buff + 0 * ss, adpt_output(& adp, ch0));
				USBD_poke_u24(buff + 1 * ss, adpt_output(& adp, ch1));
				break;
			case 4:
				// 32 bit values - stereo
				USBD_poke_u32(buff + 0 * ss, adpt_output(& adp, ch0));
				USBD_poke_u32(buff + 1 * ss, adpt_output(& adp, ch1));
				break;
			}
			break;
		}
		return ss * nch;
	}

	// преобразование в буфер из внутреннего представления
	unsigned poke_IEEE_FLOAT(uint8_t * buff, apptype ch0, apptype ch1)
	{
		switch (nch)
		{
		case 1:
			switch (ss)
			{
			case 4:
				// 32 bit values - mono
				USBD_poke_IEEE_FLOAT(buff + 0 * ss, ch0);
				break;
			}
			break;

		case 2:
			switch (ss)
			{
			case 4:
				// 32 bit values - stereo
				USBD_poke_IEEE_FLOAT(buff + 0 * ss, ch0);
				USBD_poke_IEEE_FLOAT(buff + 1 * ss, ch1);
				break;
			}
			break;
		}
		return ss * nch;
	}


	// преобразование в буфер из внутреннего представления
	unsigned poketransf_LE(const transform_t * tfm, uint8_t * buff, apptype ch0, apptype ch1)
	{
		switch (nch)
		{
		case 1:
			switch (ss)
			{
			case 2:
				// 16 bit values - mono
				USBD_poke_u16(buff + 0 * ss, transform_do32(tfm, ch0));
				break;
			case 3:
				// 24 bit values - mono
				USBD_poke_u24(buff + 0 * ss, transform_do32(tfm, ch0));
				break;
			case 4:
				// 32 bit values - mono
				USBD_poke_u32(buff + 0 * ss, transform_do32(tfm, ch0));
				break;
			}
			break;

		case 2:
			switch (ss)
			{
			case 2:
				// 16 bit values - stereo
				USBD_poke_u16(buff + 0 * ss, transform_do32(tfm, ch0));
				USBD_poke_u16(buff + 1 * ss, transform_do32(tfm, ch1));
				break;
			case 3:
				// 24 bit values - stereo
				USBD_poke_u24(buff + 0 * ss, transform_do32(tfm, ch0));
				USBD_poke_u24(buff + 1 * ss, transform_do32(tfm, ch1));
				break;
			case 4:
				// 32 bit values - stereo
				USBD_poke_u32(buff + 0 * ss, transform_do32(tfm, ch0));
				USBD_poke_u32(buff + 1 * ss, transform_do32(tfm, ch1));
				break;
			}
			break;
		}
		return ss * nch;
	}

	// преобразование в буфер из внутреннего представления
	unsigned poketransf_IEEE_FLOAT(const transform_t * tfm, uint8_t * buff, apptype ch0, apptype ch1)
	{
		switch (nch)
		{
		case 1:
			switch (ss)
			{
			case 4:
				// 32 bit values - mono
				USBD_poke_IEEE_FLOAT(buff + 0 * ss, (float) transform_do32(tfm, ch0) / INT32_MAX);
				break;
			}
			break;

		case 2:
			switch (ss)
			{
			case 4:
				// 32 bit values - stereo
				USBD_poke_IEEE_FLOAT(buff + 0 * ss, (float) transform_do32(tfm, ch0) / INT32_MAX);
				USBD_poke_IEEE_FLOAT(buff + 1 * ss, (float) transform_do32(tfm, ch1) / INT32_MAX);
				break;
			}
			break;
		}
		return ss * nch;
	}

	// во внутреннее представление из буфера
	unsigned peek_LE(const uint8_t * buff, apptype * dest)
	{
		switch (nch)
		{
		case 1:
			switch (ss)
			{
			case 2:
				// 16 bit values - mono
				dest [0] = adpt_input(& adp, USBD_peek_u16(buff + 0 * ss));
				break;
			case 3:
				// 24 bit values - mono
				dest [0] = adpt_input(& adp, USBD_peek_u24(buff + 0 * ss));
				break;
			case 4:
				// 32 bit values - mono
				dest [0] = adpt_input(& adp, USBD_peek_u32(buff + 0 * ss));
				break;
			}
			break;

		case 2:
			switch (ss)
			{
			case 2:
				// 16 bit values - stereo
				dest [0] = adpt_input(& adp, USBD_peek_u16(buff + 0 * ss));
				dest [1] = adpt_input(& adp, USBD_peek_u16(buff + 1 * ss));
				break;
			case 3:
				// 24 bit values - stereo
				dest [0] = adpt_input(& adp, USBD_peek_u24(buff + 0 * ss));
				dest [1] = adpt_input(& adp, USBD_peek_u24(buff + 1 * ss));
				break;
			case 4:
				// 32 bit values - stereo
				dest [0] = adpt_input(& adp, USBD_peek_u32(buff + 0 * ss));
				dest [1] = adpt_input(& adp, USBD_peek_u32(buff + 1 * ss));
				break;
			}
			break;
		}
		return ss * nch;
	}

	// во внутреннее представление из буфера
	unsigned peek_IEEE_FLOAT(const uint8_t * buff, apptype * dest)
	{
		switch (nch)
		{
		case 1:
			switch (ss)
			{
			case 4:
				// 32 bit values - mono
				dest [0] = USBD_peek_IEEE_FLOAT(buff + 0 * ss);
				break;
			}
			break;

		case 2:
			switch (ss)
			{
			case 4:
				// 32 bit values - stereo
				dest [0] = USBD_peek_IEEE_FLOAT(buff + 0 * ss);
				dest [1] = USBD_peek_IEEE_FLOAT(buff + 1 * ss);
				break;
			}
			break;
		}
		return ss * nch;
	}

	static int sssize() { return ss * nch; }

};


//////////////////////

class fqmeter
{
	unsigned debugcount;
	std::atomic<unsigned> ms100;
public:
	fqmeter() : debugcount(0), ms100(0)
	{

	}

	void pass(unsigned samples)
	{
		debugcount += samples;
	}

	// Get Hz value
	unsigned getfreq()
	{
		unsigned v = debugcount;
		debugcount = 0;

		unsigned v100ms = ms100;
		ms100 = 0;

		if (v100ms == 0)
			return 0;
		return v * 10 / v100ms;
	}
	void spool100ms()
	{
		ms100 += 100 / DBG_PERIOD;
	}
};

template <typename element_t>
struct buffitem
{
	LIST_ENTRY item;
	void * tag0;
	void * tag2;
	ALIGNX_BEGIN  element_t v ALIGNX_END;
	void * tag3;
};

// HASCHECKREADY - функция get_readybuffer может вернуть false
template <typename buffitem_t, int needsampleslipping, int HASCHECKREADY, int SKIPSAMPLES>
class blists
{
	typedef typeof(buffitem_t::v) element_t;
public:
	LCLSPINLOCK_t irqllock;
	IRQL_t irqllockarg;
#if WITHBUFFERSDEBUG
	int errallocate;
	int saveount;
	int errforced;
#endif /* WITHBUFFERSDEBUG */

	int readycount;
	int freecount;
	LIST_ENTRY freelist;
	LIST_ENTRY readylist;
	const char * name;
	unsigned wbskip;	// сколько блоков пропускаем без контроля расхожденеия скорости
	unsigned wbadded;
	unsigned wbdeleted;
	unsigned wbgatoffs [3];		// смещения в буфере для формирования нового блока
	unsigned wbgatsize [3];		// рамеры
	unsigned wbgatix;			// Текуший инлдекс параметров для заполнения выходного буфера
	element_t * workbuff;		// буфер - источник данных, над которым выполняется ресэмплинг (не валиден если wbgatcnt == 3)

	fqmeter fqin, fqout;

	// параметры реакции ресэмплера
	int MINMLEVEL, NORMLEVEL, MAXLEVEL;
	std::atomic<bool> outready;

public:
//	blists() :
//		name("uninited")
//	{
//		PRINTF("dmahandle(%s)\n", name);
//
//	}
	blists(IRQL_t airql, const char * aname, buffitem_t * const storage, unsigned capacity) :
		irqllockarg(airql),
#if WITHBUFFERSDEBUG
		errallocate(0),
		saveount(0),
		errforced(0),
#endif /* WITHBUFFERSDEBUG */
		readycount(0),
		freecount(capacity),
		name(aname),
		wbskip(0),	// сколько блоков пропускаем без контроля расхожденеия скорости
		wbadded(0),
		wbdeleted(0),
		wbgatix(ARRAY_SIZE(wbgatsize)),	// состояние - нет ничего для формирования нового блокв
		workbuff(NULL),
		MINMLEVEL(needsampleslipping ? 1 * capacity / 4 : 0),
		NORMLEVEL(needsampleslipping ? 2 * capacity / 4 : capacity / 4),	// без sampleslipping используется только этот параметр
		MAXLEVEL(needsampleslipping ? 3 * capacity / 4 : 0),
		outready(false)	// накоплено нужное количество буферов для старта
	{
		InitializeListHead(& freelist);
		InitializeListHead(& readylist);
		IRQLSPINLOCK_INITIALIZE(& irqllock);
		for (unsigned i = 0; i < capacity; ++ i)
		{
			buffitem_t * const p = & storage [i];
			p->tag0 = this;
			p->tag2 = p;
			p->tag3 = p;
			InsertHeadList(& freelist, & p->item);
		}
		//PRINTF("%s: %u[%u]\n", name, (unsigned) sizeof (storage [0].v.buff), capacity);
 	}

	/* готовность буферов с "гистерезисом". */
	void fiforeadyupdate()
	{
		outready = outready ? readycount != 0 : readycount >= NORMLEVEL;
	}

	// сохранить в списке свободных
	void release_buffer(element_t * addr)
	{
		smp_mb();
		buffitem_t * const p = CONTAINING_RECORD(addr, buffitem_t, v);
		ASSERT3(p->tag0 == this, __FILE__, __LINE__, name);
		ASSERT3(p->tag2 == p, __FILE__, __LINE__, name);
		ASSERT3(p->tag3 == p, __FILE__, __LINE__, name);
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);

		InsertHeadList(& freelist, & p->item);
		++ freecount;

		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
	}

	// сохранить в списке готовых
	void save_readybuffer(element_t * addr)
	{
		smp_wmb();
		buffitem_t * const p = CONTAINING_RECORD(addr, buffitem_t, v);
		ASSERT3(p->tag0 == this, __FILE__, __LINE__, name);
		ASSERT3(p->tag2 == p, __FILE__, __LINE__, name);
		ASSERT3(p->tag3 == p, __FILE__, __LINE__, name);

		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);

		InsertHeadList(& readylist, & p->item);
		++ readycount;
		fiforeadyupdate();
#if WITHBUFFERSDEBUG
		fqin.pass(get_datasize() / (addr->ss * addr->nch));
		++ saveount;
#endif /* WITHBUFFERSDEBUG */

		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
	}

	// получить из списка готовых
	bool get_readybuffer_raw(element_t * * dest, uint_fast32_t timeMS = 0)
	{
		if (timeMS != 0)
		{
			// Запрос с ненулевым аргументом timeMS может возникнуть только из выделенных потоков
			if (local_waitlist(& readylist, & irqllock, irqllockarg, timeMS) != 0)
			{
				return false; // timeout
			}
		}

		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
		if (! IsListEmpty(& readylist))
		{
			const PRLIST_ENTRY t = RemoveTailList(& readylist);
			ASSERT(readycount != 0);
			-- readycount;
			fiforeadyupdate();
#if WITHBUFFERSDEBUG
			fqout.pass(get_datasize() / (element_t::ss * element_t::nch));
#endif /* WITHBUFFERSDEBUG */
			IRQLSPIN_UNLOCK(& irqllock, oldIrql);
			smp_rmb();
			buffitem_t * const p = CONTAINING_RECORD(t, buffitem_t, item);
			ASSERT3(p->tag0 == this, __FILE__, __LINE__, name);
			ASSERT3(p->tag2 == p, __FILE__, __LINE__, name);
			ASSERT3(p->tag3 == p, __FILE__, __LINE__, name);
			* dest = & p->v;
			return true;
		}
		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
		return false;
	}

	// получить из списка свободных
	bool get_freebuffer_raw(element_t * * dest)
	{
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
		if (! IsListEmpty(& freelist))
		{
			const PRLIST_ENTRY t = RemoveTailList(& freelist);
			ASSERT3(freecount != 0, __FILE__, __LINE__, name);
			-- freecount;
			IRQLSPIN_UNLOCK(& irqllock, oldIrql);
			smp_rmb();
			buffitem_t * const p = CONTAINING_RECORD(t, buffitem_t, item);
			ASSERT3(p->tag0 == this, __FILE__, __LINE__, name);
			ASSERT3(p->tag2 == p, __FILE__, __LINE__, name);
			ASSERT3(p->tag3 == p, __FILE__, __LINE__, name);
			* dest = & p->v;
			return true;
		}
#if WITHBUFFERSDEBUG
		++ errallocate;
#endif /* WITHBUFFERSDEBUG */
		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
		return false;
	}

	// получить не более нужного количества буферов из списка заполненных
	unsigned take_readys(LIST_ENTRY * list, unsigned n)
	{
		unsigned v = 0;
		IRQL_t oldIrql;

		InitializeListHead(list);
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
		while (n -- && ! IsListEmpty(& readylist))
		{
			const PRLIST_ENTRY t = RemoveTailList(& readylist);
			ASSERT3(readycount, __FILE__, __LINE__, name);
			-- readycount;
			InsertHeadList(list, t);
			++ v;
		}
		fiforeadyupdate();
		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
		smp_rmb();
		return v;
	}

	void save_frees(LIST_ENTRY * list)
	{
		smp_mb();
		IRQL_t oldIrql;

		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
		while (! IsListEmpty(list))
		{
			const PRLIST_ENTRY t = RemoveTailList(list);
			buffitem_t * const p = CONTAINING_RECORD(t, buffitem_t, item);
			ASSERT3(p->tag0 == this, __FILE__, __LINE__, name);
			ASSERT3(p->tag2 == p, __FILE__, __LINE__, name);
			ASSERT3(p->tag3 == p, __FILE__, __LINE__, name);
			InsertHeadList(& freelist, t);
			++ freecount;
		}
		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
	}

	bool get_readybuffer(element_t * * dest, uint_fast32_t timeMS = 0)
	{
		if (needsampleslipping)
		{
			const unsigned wbgss = element_t::ss * element_t::nch; // количество байтов одного сэмпла на все каналы
			const unsigned total = get_datasize();                 // полный размер буфера
			const unsigned SKIPBUFFS = SKIPSAMPLES / (total / wbgss);

			IRQL_t oldIrql;
			IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
			const bool stoutready = outready;
			const int streadycount = readycount;
			IRQLSPIN_UNLOCK(& irqllock, oldIrql);

			if (! stoutready)
				return false; // входной буфер ещё не накопил начальный уровень

			if (wbskip != 0)
			{
				-- wbskip;
				return get_readybufferarj(dest, false, false);
			}
			else if (streadycount <= MINMLEVEL)
			{
				++ wbadded;
				wbskip = SKIPBUFFS;
				return get_readybufferarj(dest, true, false);
			}
			else if (streadycount >= MAXLEVEL)
			{
				++ wbdeleted;
				wbskip = SKIPBUFFS;
				return get_readybufferarj(dest, false, true);
			}
			else
			{
				return get_readybufferarj(dest, false, false);
			}
		}

		if (timeMS == 0 && HASCHECKREADY)
		{
			if (! outready)
				return false;
		}

		return get_readybuffer_raw(dest, timeMS);
	}

	// получить из списка свободных, если нет - ошибка
	bool get_freebuffer(element_t * * dest)
	{
		return get_freebuffer_raw(dest);
	}

	// получить из списка свободных, если нет - из готовых
	bool get_freebufferforced(element_t * * dest)
	{
		if (get_freebuffer_raw(dest))
			return true;

		// сбрасываем количество до половины (NORMLEVEL)
		LIST_ENTRY list;
		take_readys(& list, NORMLEVEL);
		save_frees(& list);
#if WITHBUFFERSDEBUG
		++ errforced;
#endif /* WITHBUFFERSDEBUG */

		return get_freebuffer_raw(dest);
	}

	// получить из списка свободных, если нет - из готовых
	bool get_readybufferforced_nopurge(element_t * * dest)
	{
		if (get_readybuffer_raw(dest))
			return true;
#if WITHBUFFERSDEBUG
		++ errforced;
#endif /* WITHBUFFERSDEBUG */
		return get_freebuffer_raw(dest);
	}

	static int_fast32_t get_cachesize(void)
	{
		return offsetof(element_t, pad) - offsetof(element_t, buff);
	}

	static int_fast32_t get_datasize(void)
	{
		return sizeof element_t::buff;
	}

	void debug()
	{
#if WITHBUFFERSDEBUG
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
		unsigned fin = fqin.getfreq();
		unsigned fout = fqout.getfreq();
		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
		//PRINTF("%s:s=%d,a=%d,o=%d,f=%d ", name, saveount, errallocate, readycount, freecount);
		const int r = readycount;
		const int f = freecount;
		PRINTF(" %s:e=%d,E=%d,y=%d,f=%d,%uk/%uk", name, errallocate, errforced, r, f, (unsigned) ((fin + 500) / 1000), (unsigned) ((fout + 500) / 1000));
		if (needsampleslipping)
		{
			PRINTF("+%u,-%u", wbadded, wbdeleted);
		}
#endif /* WITHBUFFERSDEBUG */
	}

	void debugslow()
	{
#if WITHBUFFERSDEBUG
		IRQL_t oldIrql;
		IRQLSPIN_LOCK_YIELD(& irqllock, & oldIrql, irqllockarg);
		unsigned fin = fqin.getfreq();
		unsigned fout = fqout.getfreq();
		IRQLSPIN_UNLOCK(& irqllock, oldIrql);
		//PRINTF("%s:s=%d,a=%d,o=%d,f=%d ", name, saveount, errallocate, readycount, (unsigned) freecount);
		PRINTF(" %s:e=%d,y=%d,f=%d,%uH/%uH", name, errallocate, (unsigned) readycount, (unsigned) freecount, (unsigned) fin, (unsigned) fout);
		if (needsampleslipping)
		{
			PRINTF("+%u,-%u", wbadded, wbdeleted);
		}
#endif /* WITHBUFFERSDEBUG */
	}

	void spool100ms()
	{
#if WITHBUFFERSDEBUG
		fqin.spool100ms();
		fqout.spool100ms();
#endif /* WITHBUFFERSDEBUG */
	}

	///////////
	/// Adaptive Jitter Buffer / Sample Slipping

	// Гарантированно получене полного буфера или отказ
	// исполнение команд на добавление или удаление одного семплв
	int get_readybufferarj(element_t * * dest, bool add, bool del)
	{
		const unsigned wbgss = element_t::ss * element_t::nch;	// кодчиество байтов одного сэмпла на вссе каналы
		const unsigned total = get_datasize();
		const unsigned wbgatixtotal = ARRAY_SIZE(wbgatsize);	// все элементы выданы

		// ситуация, когда позиция источника и получателя
		// выровнены на границу буфера и нет запросов на ресэмплинг
		if (wbgatixtotal == wbgatix && ! add && ! del)
		{
			return get_readybuffer_raw(dest);
		}

		// в остальных случаях заполняем новый буфер
		while(! get_freebufferforced(dest))	// выходной буфер
			ASSERT(0);

		// Цикл, пока не наберем требуемого колчиества samples в выходной буфер
		for (unsigned score = 0; score < total;)
		{
			if (wbgatix >= wbgatixtotal)
			{
				// Данных нет в workbuff
				if (! get_readybuffer_raw(& workbuff))
				{
					release_buffer(* dest);	// освбодождаем ранее полученный буфер результата
					return false;			// Данных нет и в источнике
				}

				// Есть полный буфер в workbuff
				wbgatoffs [wbgatixtotal - 1] = 0;
				wbgatsize [wbgatixtotal - 1] = total;

				wbgatix = wbgatixtotal - 1;
			}

			// выполнение ресэмплинга
			if (add)
			{
				// ещё остались данные
				// Добавляем sample
				ASSERT(wbgatix > 0);
				wbgatoffs [wbgatix - 1] = wbgatoffs [wbgatix];
				wbgatsize [wbgatix - 1] = wbgss;
				wbgatix -= 1;
				add = false;
			}
			else if (del)
			{
				// ещё остались данные
				// удаляем sample
				ASSERT(wbgatsize [wbgatix] >= wbgss);
				wbgatoffs [wbgatix] += wbgss;
				wbgatsize [wbgatix] -= wbgss;
				del = false;
			}

			// формируем содержимое выходного буфера
			{
				const unsigned chunk = ulmin32(total - score, wbgatsize [wbgatix]);
				memcpy((uint8_t *) (* dest)->buff + score, (uint8_t *) workbuff->buff + wbgatoffs [wbgatix], chunk);	// копируем остаток предыдущего буфера
				score += chunk;
				wbgatoffs [wbgatix] += chunk;
				wbgatsize [wbgatix] -= chunk;
				if (0 == wbgatsize [wbgatix])
				{
					if (++ wbgatix >= wbgatixtotal)
					{
						release_buffer(workbuff);
					}
				}
			}
		}
		// выходной буфер готов
		return true;
	}
};

template <typename sample_t, typename element_t, int needsampleslipping, int HASCHECKREADY, int skipsamples>
class dmahandle: public blists<element_t, needsampleslipping, HASCHECKREADY, skipsamples>
{
	typedef blists<element_t, needsampleslipping, HASCHECKREADY, skipsamples> parent_t;
	typedef typeof (element_t::v) wel_t;
	typedef typeof (wel_t::buff [0]) rawsample_t;
	wel_t * wb;
	unsigned wbn;
	wel_t * rb;
	unsigned rbn;


public:
	dmahandle(IRQL_t airql, const char * aname, element_t * storage, unsigned capacity) :
		parent_t(airql, aname, storage, capacity),
		wb(NULL),
		wbn(0),
		rb(NULL),
		rbn(0)
	{
		//ARM_MORPH(arm_fill)(0, prev, ARRAY_SIZE(prev));
		memset(prev, 0, sizeof prev);
	}

	// поэлементное заполнение буферов
	void savedata(sample_t ch0, sample_t ch1, int32_t v3, unsigned (* putcbf)(rawsample_t * b, sample_t ch0, sample_t ch1, int32_t v3))
	{
		if (wb == NULL)
		{
			while (! parent_t::get_freebufferforced(& wb))
			{
				// первичное получение должно срабатывать.
				ASSERT3(0, __FILE__, __LINE__, parent_t::name);
			}
			wbn = 0;
		}
		wbn += putcbf(wb->buff + wbn, ch0, ch1, v3);
		if (wbn >= ARRAY_SIZE(wb->buff))
		{
			parent_t::save_readybuffer(wb);
			wb = NULL;
		}
	}

	// поэлементное заполнение буферов
	void savedata_raw(sample_t ch0, sample_t ch1, unsigned (* putcbf)(rawsample_t * b, rawsample_t ch0, rawsample_t ch1))
	{
		if (wb == NULL)
		{
			while (! parent_t::get_freebufferforced(& wb))
			{
				// первичное получение должно срабатывать.
				ASSERT3(0, __FILE__, __LINE__, parent_t::name);
			}
			wbn = 0;
		}
		wbn += putcbf(wb->buff + wbn, ch0, ch1);
		if (wbn >= ARRAY_SIZE(wb->buff))
		{
			parent_t::save_readybuffer(wb);
			wb = NULL;
		}
	}

	uint_fast8_t fetchdata(sample_t * dest, unsigned (* getcbf)(typeof (wel_t::buff [0]) * b, sample_t * dest))
	{
		if (rb == NULL)
		{
			if (! parent_t::get_readybuffer(& rb))
				return 0;
			rbn = 0;
		}
		rbn += getcbf(rb->buff + rbn, dest);
		if (rbn >= ARRAY_SIZE(rb->buff))
		{
			parent_t::release_buffer(rb);
			rb = NULL;
		}
		return 1;
	}

	FLOAT_t prev [2];	// for resamplers

};


#if defined(WITHRTS96) && defined(WITHRTS192)
	#error Configuration Error: WITHRTS96 and WITHRTS192 can not be used together
#endif /* defined(WITHRTS96) && defined(WITHRTS192) */


#if WITHINTEGRATEDDSP

//////////////////////////////////
// Система буферизации аудиоданных
//

enum { CNT16RX = DMABUFFSIZE16RX / DMABUFFSTEP16RX };
enum { CNT16TX = DMABUFFSIZE16TX / DMABUFFSTEP16TX };
enum { CNT16MONI = DMABUFFSIZE16MONI / DMABUFFSTEP16MONI };
enum { CNT32RX = DMABUFFSIZE32RX / DMABUFFSTEP32RX };
enum { CNT32TX = DMABUFFSIZE32TX / DMABUFFSTEP32TX };
//enum { CNT32RTS96 = DMABUFFSIZE32RTS96 / DMABUFFSTEP32RTS96 };
//enum { VOICESMIKE16NORMAL = 6 };	// Нормальное количество буферов в очереди
//enum { MIKELEVEL = 6 };
//enum { PHONESLEVEL = 6 };

// Denoise operations

typedef ALIGNX_BEGIN struct denoise16
{
	ALIGNX_BEGIN speexel_t buff [NTRX * FIRBUFSIZE] ALIGNX_END;
	enum { ss = 1, nch = NTRX };	// stub for sample slipping support
} ALIGNX_END denoise16_t;

typedef buffitem<denoise16_t> denoise16buf_t;
typedef dmahandle<FLOAT_t, denoise16buf_t, 0, 0, SKIPSAMPLES_NOSLIPPING> denoise16dma_t;

// буферы: один заполняется, один воспроизводлится и два свободных (с одинм бывают пропуски).
static __NO_INIT denoise16buf_t denoise16buf [SPEEX_CAPACITY];

static denoise16dma_t denoise16list(IRQL_REALTIME, "denoise16", denoise16buf, ARRAY_SIZE(denoise16buf));

// получить готоввый
uint_fast8_t takespeexready(speexel_t * * dest, uint_fast32_t timeMS)
{
	denoise16_t * addr;
	if (denoise16list.get_readybuffer(& addr, timeMS))
	{
		* dest = addr->buff;
		return 1;
	}
	return 0;
}

// получить свободный
speexel_t * allocatespeexbuffer(void)
{
	denoise16_t * addr;
	while (! denoise16list.get_freebufferforced(& addr))
	{
		ASSERT(0);
	}
	return addr->buff;
}

// Освобождение буфера
void releasespeexbuffer(speexel_t * t)
{
	denoise16_t * const p = CONTAINING_RECORD(t, denoise16_t, buff);
	denoise16list.release_buffer(p);
}

// сохранение для обработки буфера
void savespeexbuffer(speexel_t * t)
{
	denoise16_t * const p = CONTAINING_RECORD(t, denoise16_t, buff);
	denoise16list.save_readybuffer(p);
}

#if defined CODEC1_TYPE

// DMA data from codec
typedef ALIGNX_BEGIN struct voice16rx_tag
{
	ALIGNX_BEGIN aubufv_t buff [DMABUFFSIZE16RX] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = sizeof (aubufv_t), nch = DMABUFFSTEP16RX };	// sample slipping support
} ALIGNX_END voice16rx_t;

typedef buffitem<voice16rx_t> voice16rxbuf_t;

// DMA data to codec
typedef ALIGNX_BEGIN struct voice16tx_tag
{
	ALIGNX_BEGIN aubufv_t buff [DMABUFFSIZE16TX] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = sizeof (aubufv_t), nch = DMABUFFSTEP16TX };	// sample slipping support
} ALIGNX_END voice16tx_t;

typedef buffitem<voice16tx_t> voice16txbuf_t;

//typedef adapters<FLOAT_t, (int) UACOUT_AUDIO48_SAMPLEBYTES, (int) UACOUT_FMT_CHANNELS_AUDIO48> voice16txadpt_t;

typedef dmahandle<FLOAT_t, voice16rxbuf_t, 1, 1, SKIPSAMPLES_HDMI> voice16rxdma_t;
typedef dmahandle<FLOAT_t, voice16txbuf_t, 1, 1, SKIPSAMPLES_HDMI> voice16txdma_t;

#if WITHFPGAPIPE_CODEC1
static voice16rxbuf_t voice16rxbuf [VOICE16RX_CAPACITY];
static voice16txbuf_t voice16txbuf [VOICE16TX_CAPACITY];
#else
static RAMNCRX voice16rxbuf_t voice16rxbuf [VOICE16RX_CAPACITY];
static RAMNCTX voice16txbuf_t voice16txbuf [VOICE16TX_CAPACITY];
#endif

static voice16rxdma_t codec16rx(IRQL_REALTIME, "16rx", voice16rxbuf, ARRAY_SIZE(voice16rxbuf));		// from codec
static voice16txdma_t codec16tx(IRQL_REALTIME, "16tx", voice16txbuf, ARRAY_SIZE(voice16txbuf));		// to codec

static int_fast32_t cachesize_dmabuffer16rx(void)
{
	return codec16rx.get_cachesize();
}

static int_fast32_t cachesize_dmabuffer16tx(void)
{
	return codec16tx.get_cachesize();
}

static int_fast32_t datasize_dmabuffer16rx(void)
{
	return codec16rx.get_datasize();
}

static int_fast32_t datasize_dmabuffer16tx(void)
{
	return codec16tx.get_datasize();
}

// can not be zero
static uintptr_t allocate_dmabuffer16rx(void)
{
	voice16rx_t * dest;
	while (! codec16rx.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

// may be zero
// open for EHCI
static uintptr_t getfilled_dmabuffer16rx(void)
{
	voice16rx_t * dest;
	if (! codec16rx.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) dest->buff;
}

void release_dmabuffer16rx(uintptr_t addr)
{
	ASSERT(addr);
	voice16rx_t * const p = CONTAINING_RECORD(addr, voice16rx_t, buff);
	codec16rx.release_buffer(p);
}

void save_dmabuffer16rx(uintptr_t addr)
{
	ASSERT(addr);
	voice16rx_t * const p = CONTAINING_RECORD(addr, voice16rx_t, buff);
	codec16rx.save_readybuffer(p);
}

const buf_vtable_t dmabuffer16rx_vtable =
{
	allocate_dmabuffer16rx,
	getfilled_dmabuffer16rx,
	release_dmabuffer16rx,
	save_dmabuffer16rx,
	cachesize_dmabuffer16rx,
	datasize_dmabuffer16rx,
	voice16rx_t::ss,
	"dmabuffer16rx_vtable"
};

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned getcbf_dmabuffer16rx(aubufv_t * b, FLOAT_t * dest)
{
	enum { L, R };
#if (WITHCODEC1_WHBLOCK_LINEIN || WITHCODEC1_WHBLOCK_FMIN) && defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_AWHWCODEC)
	dest [L] = adpt_input(& afcodecrx, b [DMABUFF16RX_LEFT]);
	dest [R] = adpt_input(& afcodecrx, b [DMABUFF16RX_RIGHT]);
#else
	dest [L] = adpt_input(& afcodecrx, b [DMABUFF16RX_MIKE]);
	dest [R] = adpt_input(& afcodecrx, b [DMABUFF16RX_MIKE]);
#endif
	return DMABUFFSTEP16RX;
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabuffer16tx(aubufv_t * b, FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
	b [DMABUFF16TX_LEFT] = adpt_output(& afcodectx, ch0);
	b [DMABUFF16TX_RIGHT] = adpt_output(& afcodectx, ch1);
	return DMABUFFSTEP16TX;
}

// Возвращает количество элементов буфера, обработанных за вызов
//static unsigned putcbf_dmabuffer16rx(aubufv_t * b, FLOAT_t ch0, FLOAT_t ch1)
//{
//	b [DMABUFF16RX_LEFT] = adpt_output(& afcodecrx, ch0);
//	b [DMABUFF16RX_RIGHT] = adpt_output(& afcodecrx, ch1);
//	return DMABUFFSTEP16RX;
//}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabuffer16rx_raw(aubufv_t * b, aubufv_t ch0, aubufv_t ch1)
{
	b [DMABUFF16RX_LEFT] = ch0;
	b [DMABUFF16RX_RIGHT] = ch1;
	return DMABUFFSTEP16RX;
}

// Возвращает не-ноль если данные есть
uint_fast8_t elfetch_dmabuffer16rx(FLOAT_t * dest)
{
	return codec16rx.fetchdata(dest, getcbf_dmabuffer16rx);
}

void elfill_dmabuffer16tx(FLOAT_t ch0, FLOAT_t ch1)
{
	codec16tx.savedata(ch0, ch1, 0, putcbf_dmabuffer16tx);
}

/* Перенос из FPGA PIPE в формируемый буфер виртуального кодекв */
//static void elfill_dmabuffer16rx(FLOAT_t ch0, FLOAT_t ch1)
//{
//	codec16rx.savedata(ch0, ch1, putcbf_dmabuffer16rx);
//}

/* Перенос из FPGA PIPE в формируемый буфер виртуального кодекв */
void elfill_dmabuffer16rx_raw(aubufv_t ch0, aubufv_t ch1)
{
	codec16rx.savedata_raw(ch0, ch1, putcbf_dmabuffer16rx_raw);
}

// Поэлементное заполнение DMA буфера AF DAC
static void savesampleout16stereo_float(void * ctx, FLOAT_t ch0, FLOAT_t ch1)
{
	elfill_dmabufferrx16rec(ch0, ch1);	// аудиоданные - выход приемника
}

// Used at initialization DMA
// can not be zero
uintptr_t allocate_dmabuffer16tx(void)
{
	voice16tx_t * dest;
	while (! codec16tx.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

void release_dmabuffer16tx(uintptr_t addr)
{
	ASSERT(addr);
	voice16tx_t * const p = CONTAINING_RECORD(addr, voice16tx_t, buff);
	codec16tx.release_buffer(p);
}

// open for EHCI
static void save_dmabuffer16tx(uintptr_t addr)
{
	ASSERT(addr);
	voice16tx_t * const p = CONTAINING_RECORD(addr, voice16tx_t, buff);
	codec16tx.save_readybuffer(p);
}

const buf_vtable_t dmabuffer16tx_vtable =
{
	allocate_dmabuffer16tx,
	getfilled_dmabuffer16tx,
	release_dmabuffer16tx,
	save_dmabuffer16tx,
	cachesize_dmabuffer16tx,
	datasize_dmabuffer16tx,
	voice16tx_t::ss,
	"dmabuffer16tx_vtable"
};

///////////////

static void dsp_loopback(unsigned nsamples)
{
	enum { L = 0, R = 1 };

	// Требуется обработать указанное количество сэмплов
	while (nsamples --)
	{
		FLOAT_t v [2];

#if WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE)
		// Канал от USB в наушники
		if (elfetch_dmabufferuacout48(v))
			elfill_dmabuffer16tx(v [L], v [R]);
#endif

#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE)
		// Канал от микрофона в USB
		if (elfetch_dmabuffer16rx(v))
			recordsampleUAC(v [L], v [R]);
#endif

	}
}


// can not be zero
static uintptr_t getfilled_dmabuffer16tx(void)
{
#if WITHUSBHEADSET
	dsp_loopback(CNT16TX);
#elif defined CODEC1_TYPE
	dsp_fillphones(CNT16TX);
#endif

	voice16tx_t * dest;
	while (! codec16tx.get_readybuffer(& dest) && ! codec16tx.get_freebufferforced(& dest))
		ASSERT(0);

#if 0
	// тестирование вывода на кодек
	for (unsigned i = 0; i < ARRAY_SIZE(dest->buff); i += DMABUFFSTEP16TX)
	{
		dest->buff [i + DMABUFF16TX_LEFT] = adpt_output(& afcodectx, get_lout());
		dest->buff [i + DMABUFF16TX_RIGHT] = adpt_output(& afcodectx, get_rout());
	}
	//printhex32(0, phones->buff, sizeof phones->buff);
#endif

	return (uintptr_t) dest->buff;
}
#endif /* defined CODEC1_TYPE */

////////////////////////////////////////////////////
///
#if WITHHDMITVHW

// DMA data to codec
typedef ALIGNX_BEGIN struct hdmi48tx_tag
{
	ALIGNX_BEGIN hdmi48bufv_t buff [DMABUFFSIZEHDMI48TX] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = sizeof (hdmi48bufv_t), nch = DMABUFFSTEPHDMI48TX };	// sample slipping support
} ALIGNX_END hdmi48tx_t;

typedef buffitem<hdmi48tx_t> hdmi48txbuf_t;

typedef dmahandle<FLOAT_t, hdmi48txbuf_t, HDMI48TX_SLIPPING, 1, SKIPSAMPLES_HDMI> hdmi48txdma_t;

static RAMNCTX hdmi48txbuf_t hdmi48txbuf [HDMI48TX_CAPACITY];


static hdmi48txdma_t hdmi48tx(IRQL_REALTIME, "hdtx", hdmi48txbuf, ARRAY_SIZE(hdmi48txbuf));		// to codec

/* CPU to HDMI */
static uintptr_t allocate_dmabufferhdmi48tx(void) /* take free buffer CPU to HDMI */
{
	hdmi48tx_t * dest;
	while (! hdmi48tx.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;

}


// can not be zero
static uintptr_t getfilled_dmabufferhdmi48tx(void) /* take from queue CPU to HDMI */
{

	hdmi48tx_t * dest;
	if (hdmi48tx.get_readybuffer(& dest))
		return (uintptr_t) dest->buff;
	if (hdmi48tx.get_freebufferforced(& dest))
	{
		memset(dest->buff, 0, sizeof dest->buff);
		return (uintptr_t) dest->buff;
	}
	ASSERT(0);
	for (;;)
		;

    while (! hdmi48tx.get_readybuffer(& dest) && ! hdmi48tx.get_freebufferforced(& dest))
        ASSERT(0);
#if 0
	// тестирование вывода на кодек
	for (unsigned i = 0; i < ARRAY_SIZE(dest->buff); i += DMABUFFSTEPHDMI48TX)
	{
		dest->buff [i + 0] = adpt_output(& adhdmi48tx, get_lout());
		dest->buff [i + 1] = adpt_output(& adhdmi48tx, get_rout());
	}
	//printhex32(0, phones->buff, sizeof phones->buff);
#endif

	return (uintptr_t) dest->buff;
}


static void release_dmabufferhdmi48tx(uintptr_t addr)  /* release CPU to HDMI */
{
	ASSERT(addr);
	hdmi48tx_t * const p = CONTAINING_RECORD(addr, hdmi48tx_t, buff);
	hdmi48tx.release_buffer(p);
}

static void save_dmabufferhdmi48tx(uintptr_t addr) /* save to queue CPU to HDMI */
{
	ASSERT(addr);
	hdmi48tx_t * const p = CONTAINING_RECORD(addr, hdmi48tx_t, buff);
	hdmi48tx.save_readybuffer(p);
}

static int_fast32_t cachesize_dmabufferhdmi48tx(void) /* parameter for cache manipulation functions CPU to HDMI */
{
	return hdmi48tx.get_cachesize();
}

static int_fast32_t datasize_dmabufferhdmi48tx(void) /* parameter for DMA CPU to HDMI */
{
	return hdmi48tx.get_datasize();
}

const buf_vtable_t dmabufferhdmi48tx_vtable =
{
	allocate_dmabufferhdmi48tx,
	getfilled_dmabufferhdmi48tx,
	release_dmabufferhdmi48tx,
	save_dmabufferhdmi48tx,
	cachesize_dmabufferhdmi48tx,
	datasize_dmabufferhdmi48tx,
	hdmi48tx_t::ss,
	"dmabufferhdmi48tx_vtable"
};


// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabufferhdmi48tx(hdmi48bufv_t * b, FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
	b [0] = adpt_output(& adhdmi48tx, ch0);
	b [1] = adpt_output(& adhdmi48tx, ch1);
	return DMABUFFSTEPHDMI48TX;
}

void elfill_dmabufferhdmi48tx(FLOAT_t ch0, FLOAT_t ch1)
{
	hdmi48tx.savedata(ch0, ch1, 0, putcbf_dmabufferhdmi48tx);
}

#endif /* WITHHDMITVHW */

////////////////////////////////////////////////////
///

// Sidetone
typedef ALIGNX_BEGIN struct moni16_tag
{
	ALIGNX_BEGIN FLOAT_t buff [DMABUFFSIZE16MONI] ALIGNX_END;
	enum { ss = sizeof (FLOAT_t), nch = DMABUFFSTEP16MONI };	// stub for sample slipping support
} ALIGNX_END moni16_t;

typedef buffitem<moni16_t> moni16buf_t;

// sidetone forming
// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabuffer16moni(FLOAT_t * b, FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
	ASSERT(DMABUFFSTEP16MONI == 2);
	b [0] = ch0;
	b [1] = ch1;
	return DMABUFFSTEP16MONI;
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned getcbf_dmabuffer16moni(FLOAT_t * b, FLOAT_t * dest)
{
	dest [0] = b [0];
	dest [1] = b [1];
	return DMABUFFSTEP16MONI;
}



typedef dmahandle<FLOAT_t, moni16buf_t, 0, 1, SKIPSAMPLES_NOSLIPPING> moni16txdma_t;

static __NO_INIT moni16buf_t moni16buf [VOICE16TXMONI_CAPACITY];
static __NO_INIT moni16buf_t rx16recbuf [VOICE16REC_CAPACITY];

static moni16txdma_t moni16(IRQL_REALTIME, "16moni", moni16buf, ARRAY_SIZE(moni16buf));		// аудиоданные - самоконтроль (ключ, голос).
static moni16txdma_t rx16rec(IRQL_REALTIME, "rx16rec", rx16recbuf, ARRAY_SIZE(rx16recbuf));	// аудиоданные - выход приемника

///////////////////////////////////
///

//// Возвращает не-ноль если данные есть
//uint_fast8_t elfetch_dmabuffer16moni(FLOAT_t * dest)
//{
//	return moni16.fetchdata(dest, getcbf_dmabuffer16moni);
//}
//
//// sidetone forming
//void elfill_dmabuffer16moni(FLOAT_t ch0, FLOAT_t ch1)
//{
//	moni16.savedata(ch0, ch1, putcbf_dmabuffer16moni);
//}
//
//
//// Возвращает не-ноль если данные есть
//uint_fast8_t elfetch_dmabufferrx16rec(FLOAT_t * dest)
//{
//	return rx16rec.fetchdata(dest, getcbf_dmabuffer16moni);
//}
//
//// выход приемника после фильтра
//void elfill_dmabufferrx16rec(FLOAT_t ch0, FLOAT_t ch1)
//{
//	rx16rec.savedata(ch0, ch1, putcbf_dmabuffer16moni);
//}

///////////////////////////////////
///

// I/Q data to FPGA or IF CODEC
typedef ALIGNX_BEGIN struct voices32tx_tag
{
	ALIGNX_BEGIN IFDACvalue_t buff [DMABUFFSIZE32TX] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = sizeof (IFDACvalue_t), nch = DMABUFFSTEP32TX };	// sample slipping support
} ALIGNX_END voice32tx_t;

typedef buffitem<voice32tx_t> voice32txbuf_t;

static RAMNCTX voice32txbuf_t voice32txbuf [VOICE32TX_CAPACITY];

typedef dmahandle<FLOAT_t, voice32txbuf_t, 0, 0, SKIPSAMPLES_NOSLIPPING> voice32txdma_t;

//static voice32txlist_t voice32tx(IRQL_REALTIME, "32tx");
static voice32txdma_t voice32tx(IRQL_REALTIME, "32tx", voice32txbuf, ARRAY_SIZE(voice32txbuf));

int_fast32_t cachesize_dmabuffer32tx(void)
{
	return voice32tx.get_cachesize();
}

int_fast32_t datasize_dmabuffer32tx(void)
{
	return voice32tx.get_datasize();
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabuffer32tx(IFDACvalue_t * buff, FLOAT_t ch0, FLOAT_t ch1, int32_t delta)
{

#if WITHTXCPATHCALIBRATE && 0
	buff [DMABUF32TXI] = adpt_outputexact(& ifcodectx, ch0);
	buff [DMABUF32TXQ] = adpt_outputexact(& ifcodectx, ch1);
#else /* WITHTXCPATHCALIBRATE */
	buff [DMABUF32TXI] = adpt_output(& ifcodectx, ch0);
	buff [DMABUF32TXQ] = adpt_output(& ifcodectx, ch1);
#endif /* WITHTXCPATHCALIBRATE */
#if WITHFPGAPIPE_NCORX0
	buff [DMABUF32TX_NCO1] = delta;
#endif /* WITHFPGAPIPE_NCORX0 */
#if WITHLFM && defined (DDS1_TYPE) && (DDS1_TYPE == DDS_TYPE_ZYNQ_PL)
	if (iflfmactive())
	{
		ftw_t v = dspfpga_get_nco1();
		xcz_dds_ftw(& v);
		v = dspfpga_get_ncorts();
		xcz_dds_rts(& v);
	}
#endif /* WITHLFM && defined (DDS1_TYPE) && (DDS1_TYPE == DDS_TYPE_ZYNQ_PL) */

	return DMABUFFSTEP32TX;
}

void elfill_dmabuffer32tx(FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
	voice32tx.savedata(ch0, ch1, v3, putcbf_dmabuffer32tx);
}

void release_dmabuffer32tx(uintptr_t addr)
{
	ASSERT(addr);
	voice32tx_t * const p = CONTAINING_RECORD(addr, voice32tx_t, buff);
	voice32tx.release_buffer(p);
}

// can not be zero
uintptr_t allocate_dmabuffer32tx(void)
{
	voice32tx_t * dest;
	while (! voice32tx.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

void save_dmabuffer32tx(uintptr_t addr)
{
	ASSERT(addr);
	voice32tx_t * const p = CONTAINING_RECORD(addr, voice32tx_t, buff);
	voice32tx.save_readybuffer(p);
}

#if WITHFPGAPIPE_CODEC1

// копирование полей для кодека в передаваемый на FPGA буфер
static uintptr_t
pipe_dmabuffer32tx_codec1(uintptr_t addr32tx, uintptr_t addr16tx)
{
	// Предполагается что типы данных позволяют транзитом передавать сэмплы, не беспокоясь о преобразовании форматов

	IFDACvalue_t * const tx32 = (IFDACvalue_t *) addr32tx;
	aubufv_t * const tx16 = (aubufv_t *) addr16tx;
	unsigned i;
	const FLOAT_t scale = 1.0 / 32;	// for test

	ASSERT((unsigned) CNT32TX == (unsigned) CNT16TX);
	ASSERT(DMABUFFSTEP16TX >= 2);
	ASSERT(sizeof * tx32 == sizeof * tx16);
	for (i = 0; i < (unsigned) CNT32TX; ++ i)
	{
		tx32 [i * DMABUFFSTEP32TX + DMABUFF32TX_CODEC1_LEFT] = tx16 [i * DMABUFFSTEP16TX + DMABUFF16TX_LEFT];
		tx32 [i * DMABUFFSTEP32TX + DMABUFF32TX_CODEC1_RIGHT] = tx16 [i * DMABUFFSTEP16TX + DMABUFF16TX_RIGHT];
//		tx32 [i * DMABUFFSTEP32TX + DMABUFF32TX_CODEC1_LEFT] = adpt_outputexact(& afcodectx, get_lout() * scale);
//		tx32 [i * DMABUFFSTEP32TX + DMABUFF32TX_CODEC1_RIGHT] = adpt_outputexact(& afcodectx, get_rout() * scale);
	}
	return addr32tx;
}

#endif /* WITHFPGAPIPE_CODEC1 */

// can not be be zero
uintptr_t getfilled_dmabuffer32tx(void)
{
#if ! defined CODEC1_TYPE
	dsp_fillphones(CNT32TX);
#endif
	unsigned i;
	voice32tx_t * dest;
	while (! voice32tx.get_readybuffer(& dest) && ! voice32tx.get_freebufferforced(& dest))
		ASSERT(0);
	const uintptr_t addr = (uintptr_t) dest->buff;
	// дополнение совместно передаваемыми данными

#if WITHFPGAPIPE_CODEC1
	/* при необходимости добавляем слоты для передачи на кодек */
	const uintptr_t addr16 = getfilled_dmabuffer16tx();
	pipe_dmabuffer32tx_codec1(addr, addr16);	// копирование полей для кодека в передаваемый на FPGA буфер
	release_dmabuffer16tx(addr16);	/* освобождаем буфер как переданный */
#endif /* WITHFPGAPIPE_CODEC1 */

	/* Слоты с информацией о частоте приёма */
	for (i = 0; i < (unsigned) CNT32TX; ++ i)
	{
		IFDACvalue_t * const buff = dest->buff + i * DMABUFFSTEP32TX;
	#if WITHFPGAPIPE_NCORX0
		buff [DMABUF32TX_NCO1] += dspfpga_get_nco1();
		//buff [DMABUF32TX_NCO1] = dspfpga_get_nco1();
	#endif /* WITHFPGAPIPE_NCORX0 */
	#if WITHFPGAPIPE_NCORX1
		buff [DMABUF32TX_NCO2] = dspfpga_get_nco2();
	#endif /* WITHFPGAPIPE_NCORX1 */
	#if WITHFPGAPIPE_NCORTS
		buff [DMABUF32TX_NCORTS] = dspfpga_get_ncorts();
	#endif /* WITHFPGAPIPE_NCORTS */
	}
	return addr;
}


// I/Q data from FPGA or IF CODEC
// I/Q data from FPGA or IF CODEC
typedef ALIGNX_BEGIN struct voices32rx_tag
{
	ALIGNX_BEGIN IFADCvalue_t buff [DMABUFFSIZE32RX] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = sizeof (IFADCvalue_t), nch = DMABUFFSTEP32RX };	// sample slipping support
} ALIGNX_END voice32rx_t;

typedef buffitem<voice32rx_t> voice32rxbuf_t;

static RAMNCRX voice32rxbuf_t voice32rxbuf [VOICE32RX_CAPACITY];

typedef dmahandle<int_fast32_t, voice32rxbuf_t, 0, 0, SKIPSAMPLES_NOSLIPPING> voice32rxdma_t;

static voice32rxdma_t voice32rx(IRQL_REALTIME, "32rx", voice32rxbuf, ARRAY_SIZE(voice32rxbuf));

int_fast32_t cachesize_dmabuffer32rx(void)
{
	return voice32rx.get_cachesize();
}

int_fast32_t datasize_dmabuffer32rx(void)
{
	return voice32rx.get_datasize();
}

void release_dmabuffer32rx(uintptr_t addr)
{
	ASSERT(addr);
	voice32rx_t * const p = CONTAINING_RECORD(addr, voice32rx_t, buff);
	voice32rx.release_buffer(p);
}

// can not be zero
uintptr_t allocate_dmabuffer32rx(void)
{
	voice32rx_t * dest;
	while (! voice32rx.get_freebufferforced(& dest))
		ASSERT(0);
//	memset(dest->buff, 0, sizeof dest->buff);
//	dcache_clean((uintptr_t) dest->buff, voice32rx.get_cachesize());
	return (uintptr_t) dest->buff;
}

// can be zero
// not used
uintptr_t getfilled_dmabuffer32rx(void)
{
	voice32rx_t * dest;
	if (! voice32rx.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) dest->buff;
}


// thread function
static int buffprocess_thread(void * ctx)
{
	(void) ctx;
	for (;;)
	{
		voice32rx_t * dest;
		if (voice32rx.get_readybuffer(& dest, LOCAL_WAITINFINITY) == false)
			continue;
		process_dmabuffer32rx(dest->buff);
		voice32rx.release_buffer(dest);

		dsp_processtx(CNT32RX);	/* выборка семплов из источников звука и формирование потока на передатчик */
	}
	return 0;
}

// dpc function
static void dsphftrxproc_spool_user(void * ctx)
{
	voice32rx_t * dest;

	if (voice32rx.get_readybuffer(& dest))
	{
		process_dmabuffer32rx(dest->buff);
		voice32rx.release_buffer(dest);
		dsp_processtx(CNT32RX);	/* выборка семплов из источников звука и формирование потока на передатчик */
	}
}

void save_dmabuffer32rx(uintptr_t addr)
{
	ASSERT(addr);
	voice32rx_t * const p = CONTAINING_RECORD(addr, voice32rx_t, buff);
	voice32rx.save_readybuffer(p);
}

///////////////////////////////////////
///

#if WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE)

// USB AUDIO OUT

typedef struct
{
	ALIGNX_BEGIN  uint8_t buff [UAC_GROUPING_DMAC * UACOUT_AUDIO48_DATASIZE_DMAC] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = UACOUT_AUDIO48_SAMPLEBYTES, nch = UACOUT_FMT_CHANNELS_AUDIO48 };	// sample slipping support
} uacout48_t;

typedef buffitem<uacout48_t> uacout48buf_t;

static RAMNCRX uacout48buf_t uacout48buf [UACOUT48_CAPACITY];

typedef dmahandle<FLOAT_t, uacout48buf_t, 1, 1, SKIPSAMPLES_USB> uacout48dma_t;

typedef adapters<FLOAT_t, (int) UACOUT_AUDIO48_SAMPLEBYTES, (int) UACOUT_FMT_CHANNELS_AUDIO48> uacout48adpt_t;

static uacout48dma_t uacout48(IRQL_REALTIME, "uaco48", uacout48buf, ARRAY_SIZE(uacout48buf));

static uacout48adpt_t uacout48adpt(UACOUT_AUDIO48_SAMPLEBYTES * 8, 0, "uaco48");

int_fast32_t cachesize_dmabufferuacout48(void)
{
	return uacout48.get_cachesize();
}

int_fast32_t datasize_dmabufferuacout48(void)
{
	return uacout48.get_datasize();
}

// can not be zero
uintptr_t allocate_dmabufferuacout48(void)
{
	uacout48_t * dest;
	while (! uacout48.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

// may be zero
uintptr_t getfilled_dmabufferuacout48(void)
{
	uacout48_t * dest;
	if (! uacout48.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) dest->buff;
}

void release_dmabufferuacout48(uintptr_t addr)
{
	ASSERT(addr);
	uacout48_t * const p = CONTAINING_RECORD(addr, uacout48_t, buff);
	uacout48.release_buffer(p);
}

void save_dmabufferuacout48(uintptr_t addr)
{
	ASSERT(addr);
	uacout48_t * const p = CONTAINING_RECORD(addr, uacout48_t, buff);
	if (uacoutalt != UACOUTALT_AUDIO48)
	{
		uacout48.release_buffer(p);
		return;
	}
	uacout48.save_readybuffer(p);
}

const buf_vtable_t dmabufferuacout48_vtable =
{
	allocate_dmabufferuacout48,
	getfilled_dmabufferuacout48,
	release_dmabufferuacout48,
	save_dmabufferuacout48,
	cachesize_dmabufferuacout48,
	datasize_dmabufferuacout48,
	uacout48_t::ss,
	"dmabufferuacout48_vtable"
};

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned getcbf_dmabufferuacout48(uint8_t * b, FLOAT_t * dest)
{
	return uacout48adpt.peek_LE(b, dest);
}

// Возвращает не-ноль если данные есть
uint_fast8_t elfetch_dmabufferuacout48(FLOAT_t * dest)
{
	if (uacout48.fetchdata(dest, getcbf_dmabufferuacout48))
	{
		// WITHUSBUACOUT test
		enum { L, R };
	//	dest [L] = get_lout();	// левый канал
	//	dest [R] = get_rout();	// правый канал
	//	dest [R] = dest [L];
		return 1;
	}
	return 0;
}

#endif /* WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE) */

#if 0

typedef struct
{
	ALIGNX_BEGIN  uint8_t buff [1500] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = 2, nch = 2 };
} eth0io_t;

typedef buffitem<eth0io_t> eth0iobuf_t;

static RAMNC eth0iobuf_t eth0iobuf [33];	// количество буферов

typedef dmahandle<int_fast16_t, eth0iobuf_t, 1, 1, SKIPSAMPLES_ETH> eth0iodma_t;

static eth0iodma_t eth0iodma(IRQL_REALTIME, "eth0io", eth0iobuf, ARRAY_SIZE(eth0iobuf));

/* Ethernet0 buffers */
// can not be zero
uintptr_t allocate_dmabuffereth0io(void)
{
	eth0io_t * dest;
	while (! eth0iodma.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) & dest->buff;
}

// can not be zero
uintptr_t getfilled_dmabuffereth0io(void)
{
	eth0io_t * dest;
	while (! eth0iodma.get_readybuffer(& dest) && ! eth0iodma.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) & dest->buff;
	return 0;
}

void save_dmabuffereth0io(uintptr_t addr)
{
	ASSERT(addr);
	eth0io_t * const p = CONTAINING_RECORD(addr, eth0io_t, buff);
	eth0iodma.save_readybuffer(p);
}


void release_dmabuffereth0io(uintptr_t addr)
{
	ASSERT(addr);
	eth0io_t * const p = CONTAINING_RECORD(addr, eth0io_t, buff);
	eth0iodma.release_buffer(p);
}

int_fast32_t cachesize_dmabuffereth0io(void) /* parameter for cache manipulation functions Ethernet0 buffers */
{
	return eth0iodma.get_cachesize();
}

int_fast32_t datasize_dmabuffereth0io(void) /* parameter for DMA Ethernet0 buffers */
{
	return eth0iodma.get_datasize();
}

#endif

#if WITHUSBHW && (defined (WITHUSBHW_HOST) || defined (WITHUSBHW_EHCI))

// USB HOST AUDIO OUT (Host DSP -> Device)

typedef struct
{
	ALIGNX_BEGIN  uint8_t buff [USBHUAC_GROUPING_DMAC * USBHUACIN_AUDIO48_DATASIZE_DMAC] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = USBHUACIN_AUDIO48_SAMPLEBYTES, nch = USBHUACIN_FMT_CHANNELS_AUDIO48 };
} usbhostout48_t;

typedef buffitem<usbhostout48_t> usbhostout48buf_t;

static RAMNCTX usbhostout48buf_t usbhostout48buf [USBHOSTOUT48_CAPACITY];

typedef dmahandle<FLOAT_t, usbhostout48buf_t, 1, 1, SKIPSAMPLES_USB> usbhostout48dma_t;

typedef adapters<FLOAT_t, (int) USBHUACIN_AUDIO48_SAMPLEBYTES, (int) USBHUACIN_FMT_CHANNELS_AUDIO48> usbhostout48adpt_t;

static usbhostout48adpt_t usbhostout48adpt(USBHUACIN_AUDIO48_SAMPLEBYTES * 8, 0, "uhout48");

static usbhostout48dma_t usbhostout48(IRQL_REALTIME, "uhout48", usbhostout48buf, ARRAY_SIZE(usbhostout48buf));

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned usbhostout48_putcbf(uint8_t * b, FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
	return usbhostout48adpt.poke_LE(b, ch0, ch1);
}

int_fast32_t cachesize_dmabufferusbhostout48(void)
{
	return usbhostout48.get_cachesize();
}

int_fast32_t datasize_dmabufferusbhostout48(void)
{
	return usbhostout48.get_datasize();
}

void elfill_dmabufferusbhostout48(FLOAT_t ch0, FLOAT_t ch1)
{
	usbhostout48.savedata(ch0, ch1, 0, usbhostout48_putcbf);
}

// can not be zero
uintptr_t allocate_dmabufferusbhostout48(void)
{
	usbhostout48_t * dest;
	while (! usbhostout48.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

/* may be zero (returns 0 when queue is empty so uac_tx_pull_from_dsp pads silence without starving DSP) */
uintptr_t getfilled_dmabufferusbhostout48(void)
{
	usbhostout48_t * dest;
	if (! usbhostout48.get_readybuffer(& dest))
	{
		return 0;
	}
	return (uintptr_t) dest->buff;
}

void save_dmabufferusbhostout48(uintptr_t addr)
{
	ASSERT(addr);
	usbhostout48_t * const p = CONTAINING_RECORD(addr, usbhostout48_t, buff);
	usbhostout48.save_readybuffer(p);
}

void release_dmabufferusbhostout48(uintptr_t addr)
{
	usbhostout48_t * const p = CONTAINING_RECORD(addr, usbhostout48_t, buff);
	usbhostout48.release_buffer(p);
}

const buf_vtable_t g_uac_host_out48_vt = {
    .allocate  = allocate_dmabufferusbhostout48,
    .getfilled = getfilled_dmabufferusbhostout48,
    .release   = release_dmabufferusbhostout48,
    .save      = save_dmabufferusbhostout48,
    .cachesize = cachesize_dmabufferusbhostout48,
    .datasize  = datasize_dmabufferusbhostout48,
	usbhostout48_t::ss,
	"g_uac_host_out48_vt"
};
#endif

#if WITHUSBHW && (defined (WITHUSBHW_HOST) || defined (WITHUSBHW_EHCI))

// USB HOST AUDIO IN (Device -> Host DSP)

typedef struct
{
	ALIGNX_BEGIN  uint8_t buff [USBHUAC_GROUPING_DMAC * USBHUACOUT_AUDIO48_DATASIZE_DMAC] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = USBHUACOUT_AUDIO48_SAMPLEBYTES, nch = USBHUACOUT_FMT_CHANNELS_AUDIO48 };	// sample slipping support
} usbhostin48_t;

typedef buffitem<usbhostin48_t> usbhostin48buf_t;

static RAMNCRX usbhostin48buf_t usbhostin48buf [USBHOSTIN48_CAPACITY];

typedef dmahandle<FLOAT_t, usbhostin48buf_t, 1, 1, SKIPSAMPLES_USB> usbhostin48dma_t;

typedef adapters<FLOAT_t, (int) USBHUACOUT_AUDIO48_SAMPLEBYTES, (int) USBHUACOUT_FMT_CHANNELS_AUDIO48> usbhostin48adpt_t;

static usbhostin48dma_t usbhostin48(IRQL_REALTIME, "uhin48", usbhostin48buf, ARRAY_SIZE(usbhostin48buf));

static usbhostin48adpt_t usbhostin48adpt(USBHUACOUT_AUDIO48_SAMPLEBYTES * 8, 0, "uhin48");

int_fast32_t cachesize_dmabufferusbhostin48(void)
{
	return usbhostin48.get_cachesize();
}

int_fast32_t datasize_dmabufferusbhostin48(void)
{
	return usbhostin48.get_datasize();
}

// can not be zero
uintptr_t allocate_dmabufferusbhostin48(void)
{
	usbhostin48_t * dest;
	while (! usbhostin48.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

// may be zero
uintptr_t getfilled_dmabufferusbhostin48(void)
{
	usbhostin48_t * dest;
	if (! usbhostin48.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) dest->buff;
}

void release_dmabufferusbhostin48(uintptr_t addr)
{
	ASSERT(addr);
	usbhostin48_t * const p = CONTAINING_RECORD(addr, usbhostin48_t, buff);
	usbhostin48.release_buffer(p);
}

void save_dmabufferusbhostin48(uintptr_t addr)
{
	ASSERT(addr);
	usbhostin48_t * const p = CONTAINING_RECORD(addr, usbhostin48_t, buff);
	if (usbhostinalt == 0)
	{
		usbhostin48.release_buffer(p);
		return;
	}
	usbhostin48.save_readybuffer(p);
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned getcbf_dmabufferusbhostin48(uint8_t * b, FLOAT_t * dest)
{
	return usbhostin48adpt.peek_LE(b, dest);
}

// Возвращает не-ноль если данные есть
uint_fast8_t elfetch_dmabufferusbhostin48(FLOAT_t * dest)
{
	if (usbhostin48.fetchdata(dest, getcbf_dmabufferusbhostin48))
	{
		return 1;
	}
	return 0;
}

const buf_vtable_t g_uac_host_in48_vt = {
    .allocate  = allocate_dmabufferusbhostin48,
    .getfilled = getfilled_dmabufferusbhostin48,
    .release   = release_dmabufferusbhostin48,
    .save      = save_dmabufferusbhostin48,
    .cachesize = cachesize_dmabufferusbhostin48,
    .datasize  = datasize_dmabufferusbhostin48,
	usbhostin48_t::ss,
	"g_uac_host_in48_vt"
};

#endif /* WITHUSBHW && defined (WITHUSBHW_HOST) */

/**
 * @brief Instance structure for the floating-point transposed direct form II Biquad cascade filter.
 */
typedef struct
{
        uint8_t numStages;         /**< number of 2nd order stages in the filter.  Overall order is 2*numStages. */
        float64_t *pState;         /**< points to the array of state coefficients.  The array is of length 4*numStages. */
  const float64_t *pCoeffs;        /**< points to the array of coefficients.  The array is of length 5*numStages. */
} arm_biquad_cascade_stereo_df2T_instance_f64;

/**
  @ingroup groupFilters
 */

/**
  @addtogroup BiquadCascadeDF2T
  @{
 */

/**
  @brief         Initialization function for the floating-point transposed direct form II Biquad cascade filter.
  @param[in,out] S           points to an instance of the filter data structure.
  @param[in]     numStages   number of 2nd order stages in the filter.
  @param[in]     pCoeffs     points to the filter coefficients.
  @param[in]     pState      points to the state buffer.

  @par           Coefficient and State Ordering
                   The coefficients are stored in the array <code>pCoeffs</code> in the following order:
  <pre>
      {b10, b11, b12, a11, a12, b20, b21, b22, a21, a22, ...}
  </pre>
  @par
                   where <code>b1x</code> and <code>a1x</code> are the coefficients for the first stage,
                   <code>b2x</code> and <code>a2x</code> are the coefficients for the second stage,
                   and so on.  The <code>pCoeffs</code> array contains a total of <code>5*numStages</code> values.
  @par
                   The <code>pState</code> is a pointer to state array.
                   Each Biquad stage has 2 state variables <code>d1,</code> and <code>d2</code> for each channel.
                   The 2 state variables for stage 1 are first, then the 2 state variables for stage 2, and so on.
                   The state array has a total length of <code>2*numStages</code> values.
                   The state variables are updated after each block of data is processed; the coefficients are untouched.
 */

ARM_DSP_ATTRIBUTE void arm_biquad_cascade_stereo_df2T_init_f64(
        arm_biquad_cascade_stereo_df2T_instance_f64 * S,
        uint8_t numStages,
  const float64_t * pCoeffs,
        float64_t * pState)
{
  /* Assign filter stages */
  S->numStages = numStages;

  /* Assign coefficient pointer */
  S->pCoeffs = pCoeffs;

  /* Clear state buffer and size is always 4 * numStages */
  memset(pState, 0, (4U * (uint32_t) numStages) * sizeof(float64_t));

  /* Assign state pointer */
  S->pState = pState;
}

ARM_DSP_ATTRIBUTE void arm_biquad_cascade_stereo_df2T_f64(
  const arm_biquad_cascade_stereo_df2T_instance_f64 * S,
  const float64_t * pSrc,
        float64_t * pDst,
        uint32_t blockSize)
{
  const float64_t *pIn = pSrc;                         /* Source pointer */
        float64_t *pOut = pDst;                        /* Destination pointer */
        float64_t *pState = S->pState;                 /* State pointer */
  const float64_t *pCoeffs = S->pCoeffs;               /* Coefficient pointer */
        float64_t acc1a, acc1b;                        /* Accumulator */
        float64_t b0, b1, b2, a1, a2;                  /* Filter coefficients */
        float64_t Xn1a, Xn1b;                          /* Temporary input */
        float64_t d1a, d2a, d1b, d2b;                  /* State variables */
        uint32_t sample, stage = S->numStages;         /* Loop counters */

    do
    {
        /* Reading the coefficients */
        b0 = pCoeffs[0];
        b1 = pCoeffs[1];
        b2 = pCoeffs[2];
        a1 = pCoeffs[3];
        a2 = pCoeffs[4];

        /* Reading the state values */
        d1a = pState[0];
        d2a = pState[1];
        d1b = pState[2];
        d2b = pState[3];

        pCoeffs += 5U;

#if defined (ARM_MATH_LOOPUNROLL)

    /* Loop unrolling: Compute 8 outputs at a time */
        sample = blockSize >> 3U;

        while (sample > 0U) {
          /* y[n] = b0 * x[n] + d1 */
          /* d1 = b1 * x[n] + a1 * y[n] + d2 */
          /* d2 = b2 * x[n] + a2 * y[n] */

/*  1 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  2 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  3 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  4 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  5 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  6 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  7 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

/*  8 */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          *pOut++ = acc1a;
          *pOut++ = acc1b;

          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

          /* decrement loop counter */
          sample--;
        }

        /* Loop unrolling: Compute remaining outputs */
        sample = blockSize & 0x7U;

#else

        /* Initialize blkCnt with number of samples */
        sample = blockSize;

#endif /* #if defined (ARM_MATH_LOOPUNROLL) */

        while (sample > 0U) {
          /* Read the input */
          Xn1a = *pIn++; /* Channel a */
          Xn1b = *pIn++; /* Channel b */

          /* y[n] = b0 * x[n] + d1 */
          acc1a = (b0 * Xn1a) + d1a;
          acc1b = (b0 * Xn1b) + d1b;

          /* Store the result in the accumulator in the destination buffer. */
          *pOut++ = acc1a;
          *pOut++ = acc1b;

          /* Every time after the output is computed state should be updated. */
          /* d1 = b1 * x[n] + a1 * y[n] + d2 */
          d1a = ((b1 * Xn1a) + (a1 * acc1a)) + d2a;
          d1b = ((b1 * Xn1b) + (a1 * acc1b)) + d2b;

          /* d2 = b2 * x[n] + a2 * y[n] */
          d2a = (b2 * Xn1a) + (a2 * acc1a);
          d2b = (b2 * Xn1b) + (a2 * acc1b);

          /* decrement loop counter */
          sample--;
        }

        /* Store the updated state variables back into the state array */
        pState[0] = d1a;
        pState[1] = d2a;

        pState[2] = d1b;
        pState[3] = d2b;

        pState += 4U;

        /* The current stage output is given as the input to the next stage */
        pIn = pDst;

        /* Reset the output working pointer */
        pOut = pDst;

        /* Decrement the loop counter */
        stage--;

    } while (stage > 0U);

}

#if WITHRESAMPLERS


#define BTIO44P1_SAMPLEBYTES 2
#define BTIO44P1_CHANNELS 2

#define BTIO32_SAMPLEBYTES 2
#define BTIO32_CHANNELS 2

#define BTIO16_SAMPLEBYTES 2
#define BTIO16_CHANNELS 1

#define BTIO8_SAMPLEBYTES 2
#define BTIO8_CHANNELS 1

// resampling 44.1 <-> 48 делается на интервале 10 мс

// Буфер на стороне 48 кГц
typedef struct
{
	ALIGNX_BEGIN  FLOAT_t buff [BTSSCALE * 480 * 2] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = sizeof (FLOAT_t), nch = 2 };	// sample slipping support
} btio48k_t;


// Буфер на стороне 44.1 кГц
typedef struct
{
	ALIGNX_BEGIN  int16_t buff [BTSSCALE * 441 * BTIO44P1_CHANNELS] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = sizeof (int16_t), nch = BTIO44P1_CHANNELS };	// sample slipping support
} btio44p1k_t;

// Буфер на стороне 32 кГц
typedef struct
{
	ALIGNX_BEGIN  int16_t buff [BTSSCALE * 320 * BTIO32_CHANNELS] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = sizeof (int16_t), nch = BTIO32_CHANNELS };	// sample slipping support
} btio32k_t;

// Буфер на стороне 16 кГц
typedef struct
{
	ALIGNX_BEGIN  int16_t buff [BTSSCALE * 160 * BTIO16_CHANNELS] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = sizeof (int16_t), nch = BTIO16_CHANNELS };	// sample slipping support
} btio16k_t;

// Буфер на стороне 8 кГц
typedef struct
{
	ALIGNX_BEGIN  int16_t buff [BTSSCALE * 80 * BTIO8_CHANNELS] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = sizeof (int16_t), nch = BTIO8_CHANNELS };	// sample slipping support
} btio8k_t;

// Буфер на стороне 8 кГц
typedef struct
{
	ALIGNX_BEGIN  int16_t buff [BTSSCALE * 80 * 2] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = sizeof (int16_t), nch = 2 };	// sample slipping support
} btio8k2ch_t;

typedef adapters<FLOAT_t, (int) BTIO44P1_SAMPLEBYTES, (int) BTIO44P1_CHANNELS> btioadpt_t;
static btioadpt_t btioadpt(BTIO44P1_SAMPLEBYTES * 8, 0, "btioadpt");

typedef buffitem<btio48k_t> btio48kbuf_t;
typedef buffitem<btio44p1k_t> btio44p1kbuf_t;
typedef buffitem<btio32k_t> btio32kbuf_t;
typedef buffitem<btio16k_t> btio16kbuf_t;
typedef buffitem<btio8k_t> btio8kbuf_t;
typedef buffitem<btio8k2ch_t> btio8kbuf2ch_t;

typedef dmahandle<FLOAT_t, btio48kbuf_t, 1, 1, SKIPSAMPLES_BT> btio48kdmaRS_t;

typedef dmahandle<int16_t, btio44p1kbuf_t, 0, 0, SKIPSAMPLES_BT> btio44p1kdma_t;
typedef dmahandle<int16_t, btio32kbuf_t, 0, 0, SKIPSAMPLES_BT> btio32kdma_t;
typedef dmahandle<int16_t, btio16kbuf_t, 0, 0, SKIPSAMPLES_BT> btio16kdma_t;
typedef dmahandle<int16_t, btio8kbuf_t, 0, 0, SKIPSAMPLES_BT> btio8kdma_t;
typedef dmahandle<int16_t, btio8kbuf2ch_t, 0, 0, SKIPSAMPLES_BT> btio8kdma2ch_t;

static __NO_INIT btio44p1kbuf_t  btout44p1kbuf [4];
static __NO_INIT btio32kbuf_t  btout32kbuf [4];
static __NO_INIT btio16kbuf_t  btout16kbuf [4];
static __NO_INIT btio8kbuf_t  btout8kbuf [4];

static __NO_INIT btio48kbuf_t  btout48kbuf [BTOUT48_CAPACITY];

static __NO_INIT btio44p1kbuf_t  btin44p1kbuf [4];
static __NO_INIT btio32kbuf_t  btin32kbuf [4];
static __NO_INIT btio16kbuf_t  btin16kbuf [4];
static __NO_INIT btio8kbuf_t  btin8kbuf [4];
static __NO_INIT btio8kbuf2ch_t  btin8kbuf2ch [4];

static __NO_INIT btio48kbuf_t  btin48kbuf [BTIN48_CAPACITY];

/* Канал из трансивера в BT */
// сторона DSP
static btio48kdmaRS_t btin48k(IRQL_REALTIME, "btin48k", btin48kbuf, ARRAY_SIZE(btin48kbuf));
// сторона BT
static btio44p1kdma_t btin44p1k(IRQL_REALTIME, "btin44p1k", btin44p1kbuf, ARRAY_SIZE(btin44p1kbuf));
static btio32kdma_t btin32k(IRQL_REALTIME, "btin32k", btin32kbuf, ARRAY_SIZE(btin32kbuf));
static btio16kdma_t btin16k(IRQL_REALTIME, "btin16k", btin16kbuf, ARRAY_SIZE(btin16kbuf));
static btio8kdma_t btin8k(IRQL_REALTIME, "btin8k", btin8kbuf, ARRAY_SIZE(btin8kbuf));
static btio8kdma2ch_t btin8k2ch(IRQL_REALTIME, "btin8k2ch", btin8kbuf2ch, ARRAY_SIZE(btin8kbuf2ch));

/* Канал из BT в трансивер */
// сторона DSP
static btio48kdmaRS_t btout48k(IRQL_REALTIME, "btout48k", btout48kbuf, ARRAY_SIZE(btout48kbuf));
// сторона BT
static btio44p1kdma_t btout44p1k(IRQL_REALTIME, "btout44p1k", btout44p1kbuf, ARRAY_SIZE(btout44p1kbuf));
static btio32kdma_t btout32k(IRQL_REALTIME, "btout32k", btout32kbuf, ARRAY_SIZE(btout32kbuf));
static btio16kdma_t btout16k(IRQL_REALTIME, "btout16k", btout16kbuf, ARRAY_SIZE(btout16kbuf));
static btio8kdma_t btout8k(IRQL_REALTIME, "btout8k", btout8kbuf, ARRAY_SIZE(btout8kbuf));

/* Канал из BT в трансивер. Фильтрация на стороне 48k */
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltout44p1k;
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltout32k;
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltout16k;
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltout8k;

/* Канал из трансивера в BT. фильтрация на входной стороне */
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltin44p1k;
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltin32k;
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltin16k;
static ARM_MORPH(arm_biquad_cascade_stereo_df2T_instance) fltin8k2ch;
static ARM_MORPH(arm_biquad_cascade_df2T_instance) fltin8k;


// Continuous linear interpolation helper across 10 ms buffer boundaries
static inline FLOAT_t lerp_sample(FLOAT_t a, FLOAT_t b, FLOAT_t frac)
{
	return a + (b - a) * frac;
}

// Decimate and downmix btin8k (8 kHz mono) from btin48k (48 kHz stereo)
// Ratio: 480 -> 80 frames per 10 ms block (6:1)
static bool resample_downnRS_btin8k(int16_t * dst, unsigned ndst, unsigned ndstch, unsigned nsrc, unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btin48k.get_readybuffer(& addr))
		return false;

	FLOAT_t * const src = addr->buff;
	ASSERT(ndst == BTSSCALE * 80 * ndstch);
	ASSERT(nsrc == BTSSCALE * 480 * nsrcch);
	ASSERT(1 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;

	// Apply anti-aliasing low-pass filter prior to 6:1 decimation
	ARM_MORPH(arm_biquad_cascade_df2T)(& fltin8k, src, src, srcframes);

	// Exact 6:1 decimation with stereo-to-mono downmix (0.5 * (L + R))
	// Fixes previous out-of-bounds write to dst[dsti * 2 + 1] and 6x gain clipping
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const unsigned srci = dsti * 6;
		const FLOAT_t mono = (FLOAT_t) 0.5 * (src [srci * 2 + 0] + src [srci * 2 + 1]);
		dst [dsti] = adpt_output(& btioadpt.adp, mono);
	}

	btin48k.release_buffer(addr);
	return true;
}

// Decimate and downmix btin8k (8 kHz stereo) from btin48k (48 kHz stereo)
// Ratio: 480 -> 80 frames per 10 ms block (6:1)
static bool resample_downnRS_btin8k2ch(int16_t * dst, unsigned ndst, unsigned ndstch, unsigned nsrc, unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btin48k.get_readybuffer(& addr))
		return false;

	FLOAT_t * const src = addr->buff;
	ASSERT(ndst == BTSSCALE * 80 * ndstch);
	ASSERT(nsrc == BTSSCALE * 480 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;

	// Apply anti-aliasing low-pass filter prior to 6:1 decimation
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltin8k2ch, src, src, srcframes);

	// Exact 6:1 decimation with stereo-to-mono downmix (0.5 * (L + R))
	// Fixes previous out-of-bounds write to dst[dsti * 2 + 1] and 6x gain clipping
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const unsigned srci = dsti * 6;
		//const FLOAT_t mono = (FLOAT_t) 0.5 * (src [srci * 2 + 0] + src [srci * 2 + 1]);
		dst [dsti * 2 + 0] = adpt_output(& btioadpt.adp, src [srci * 2 + 0]);
		dst [dsti * 2 + 1] = adpt_output(& btioadpt.adp, src [srci * 2 + 1]);
	}

	btin48k.release_buffer(addr);
	return true;
}

// Upsample and upmix btout8k (8 kHz mono) to btout48k (48 kHz stereo)
// Ratio: 80 -> 480 frames per 10 ms block (1:6)
static bool resample_upRS_btout8k(const int16_t * const src, const unsigned nsrc, const unsigned nsrcch)
{
	// Retain last sample from the previous 10 ms block to eliminate boundary clicks
	btio48k_t * addr;
	if (! btout48k.get_freebuffer(& addr))
		return false;

	FLOAT_t * const dst = addr->buff;
	const unsigned ndst = ARRAY_SIZE(addr->buff);
	const unsigned ndstch = addr->nch;
	ASSERT(ndst == BTSSCALE * 480 * ndstch);
	ASSERT(nsrc == BTSSCALE * 80 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(1 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;

	// Exact 1:6 linear interpolation with mono-to-stereo channel duplication
	for (unsigned srci = 0; srci < srcframes; ++ srci)
	{
		const FLOAT_t s0 = (srci == 0) ? btout48k.prev [0] : adpt_input(& btioadpt.adp, src [srci - 1]);
		const FLOAT_t s1 = adpt_input(& btioadpt.adp, src [srci]);

		for (unsigned k = 0; k < 6; ++ k)
		{
			const FLOAT_t y = lerp_sample(s0, s1, (FLOAT_t) (k + 1) / (FLOAT_t) 6.0);
			const unsigned base = (srci * 6 + k) * 2;
			dst [base + 0] = y;
			dst [base + 1] = y;
		}
	}

	btout48k.prev [0] = adpt_input(& btioadpt.adp, src [srcframes - 1]);

	// Anti-imaging low-pass filter
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltout8k, dst, dst, dstframes);
	btout48k.save_readybuffer(addr);
	return true;
}

// Resample and fill btin32k (32 kHz stereo) from btin48k (48 kHz stereo)
// Ratio: 480 -> 320 frames per 10 ms block (3:2) using integer phase accumulator
static bool resample_downnRS_btin32k(int16_t * dst, unsigned ndst, unsigned ndstch, unsigned nsrc, unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btin48k.get_readybuffer(& addr))
		return false;

	FLOAT_t * const src = addr->buff;
	ASSERT(ndst == BTSSCALE * 320 * ndstch);
	ASSERT(nsrc == BTSSCALE * 480 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;
	const FLOAT_t inv_dst = (FLOAT_t) 1.0 / (FLOAT_t) dstframes;

	// Apply anti-aliasing low-pass filter prior to 3:2 decimation
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltin32k, src, src, srcframes);

	unsigned idx0 = 0;
	unsigned acc = 0;
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const unsigned idx1 = (idx0 + 1 < srcframes) ? (idx0 + 1) : idx0;
		const FLOAT_t frac = (FLOAT_t) acc * inv_dst;

		const FLOAT_t l = lerp_sample(src [idx0 * 2 + 0], src [idx1 * 2 + 0], frac);
		const FLOAT_t r = lerp_sample(src [idx0 * 2 + 1], src [idx1 * 2 + 1], frac);

		dst [dsti * 2 + 0] = adpt_output(& btioadpt.adp, l);
		dst [dsti * 2 + 1] = adpt_output(& btioadpt.adp, r);

		acc += srcframes;
		while (acc >= dstframes)
		{
			acc -= dstframes;
			++ idx0;
		}
	}

	btin48k.release_buffer(addr);
	return true;
}

// Upsample btout32k (32 kHz stereo) to btout48k (48 kHz stereo)
// Ratio: 320 -> 480 frames per 10 ms block (2:3) using integer phase accumulator
static bool resample_upRS_btout32k(const int16_t * const src, const unsigned nsrc, const unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btout48k.get_freebuffer(& addr))
		return false;

	FLOAT_t * const dst = addr->buff;
	const unsigned ndst = ARRAY_SIZE(addr->buff);
	const unsigned ndstch = addr->nch;
	ASSERT(ndst == BTSSCALE * 480 * ndstch);
	ASSERT(nsrc == BTSSCALE * 320 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;
	const FLOAT_t inv_dst = (FLOAT_t) 1.0 / (FLOAT_t) dstframes;

	unsigned idx1 = 0;
	unsigned acc = 0;
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const FLOAT_t frac = (FLOAT_t) acc * inv_dst;

		const FLOAT_t s0_l = (idx1 == 0) ? btout48k.prev [0] : adpt_input(& btioadpt.adp, src [(idx1 - 1) * 2 + 0]);
		const FLOAT_t s0_r = (idx1 == 0) ? btout48k.prev [1] : adpt_input(& btioadpt.adp, src [(idx1 - 1) * 2 + 1]);
		const FLOAT_t s1_l = adpt_input(& btioadpt.adp, src [idx1 * 2 + 0]);
		const FLOAT_t s1_r = adpt_input(& btioadpt.adp, src [idx1 * 2 + 1]);

		dst [dsti * 2 + 0] = lerp_sample(s0_l, s1_l, frac);
		dst [dsti * 2 + 1] = lerp_sample(s0_r, s1_r, frac);

		acc += srcframes;
		if (acc >= dstframes)
		{
			acc -= dstframes;
			++ idx1;
		}
	}

	btout48k.prev [0] = adpt_input(& btioadpt.adp, src [(srcframes - 1) * 2 + 0]);
	btout48k.prev [1] = adpt_input(& btioadpt.adp, src [(srcframes - 1) * 2 + 1]);

	// Anti-imaging low-pass filter
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltout32k, dst, dst, dstframes);
	btout48k.save_readybuffer(addr);
	return true;
}

// Decimate and downmix btin16k (16 kHz mono) from btin48k (48 kHz stereo)
// Ratio: 480 -> 160 frames per 10 ms block (3:1)
static bool resample_downnRS_btin16k(int16_t * dst, unsigned ndst, unsigned ndstch, unsigned nsrc, unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btin48k.get_readybuffer(& addr))
		return false;

	FLOAT_t * const src = addr->buff;
	ASSERT(ndst == BTSSCALE * 160 * ndstch);
	ASSERT(nsrc == BTSSCALE * 480 * nsrcch);
	ASSERT(1 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;

	// Apply anti-aliasing low-pass filter prior to 3:1 decimation
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltin16k, src, src, srcframes);

	// Exact 3:1 decimation with stereo-to-mono downmix (0.5 * (L + R))
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const unsigned srci = dsti * 3;
		const FLOAT_t mono = (FLOAT_t) 0.5 * (src [srci * 2 + 0] + src [srci * 2 + 1]);
		dst [dsti] = adpt_output(& btioadpt.adp, mono);
	}

	btin48k.release_buffer(addr);
	return true;
}

// Upsample and upmix btout16k (16 kHz mono) to btout48k (48 kHz stereo)
// Ratio: 160 -> 480 frames per 10 ms block (1:3)
static bool resample_upRS_btout16k(const int16_t * const src, const unsigned nsrc, const unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btout48k.get_freebuffer(& addr))
		return false;

	FLOAT_t * const dst = addr->buff;
	const unsigned ndst = ARRAY_SIZE(addr->buff);
	const unsigned ndstch = addr->nch;
	ASSERT(ndst == BTSSCALE * 480 * ndstch);
	ASSERT(nsrc == BTSSCALE * 160 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(1 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;

	// Exact 1:3 linear interpolation with mono-to-stereo channel duplication
	for (unsigned srci = 0; srci < srcframes; ++ srci)
	{
		const FLOAT_t s0 = (srci == 0) ? btout48k.prev [0] : adpt_input(& btioadpt.adp, src [srci - 1]);
		const FLOAT_t s1 = adpt_input(& btioadpt.adp, src [srci]);

		const FLOAT_t y0 = lerp_sample(s0, s1, (FLOAT_t) (1.0 / 3.0));
		const FLOAT_t y1 = lerp_sample(s0, s1, (FLOAT_t) (2.0 / 3.0));
		const FLOAT_t y2 = s1;

		const unsigned base = srci * 3 * 2;
		dst [base + 0] = y0; dst [base + 1] = y0;
		dst [base + 2] = y1; dst [base + 3] = y1;
		dst [base + 4] = y2; dst [base + 5] = y2;
	}

	btout48k.prev [0] = adpt_input(& btioadpt.adp, src [srcframes - 1]);

	// Anti-imaging low-pass filter
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltout16k, dst, dst, dstframes);
	btout48k.save_readybuffer(addr);
	return true;
}

// Resample and fill btin44p1k (44.1 kHz stereo) from btin48k (48 kHz stereo)
// Ratio: 480 -> 441 frames per 10 ms block (160:147) using integer phase accumulator
static bool resample_downnRS_btin44p1k(int16_t * dst, unsigned ndst, unsigned ndstch, unsigned nsrc, unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btin48k.get_readybuffer(& addr))
		return false;

	FLOAT_t * const src = addr->buff;
	ASSERT(ndst == BTSSCALE * 441 * ndstch);
	ASSERT(nsrc == BTSSCALE * 480 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;
	const FLOAT_t inv_dst = (FLOAT_t) 1.0 / (FLOAT_t) dstframes;

	// Apply anti-aliasing low-pass filter prior to decimation
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltin44p1k, src, src, srcframes);

	unsigned idx0 = 0;
	unsigned acc = 0;
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const unsigned idx1 = (idx0 + 1 < srcframes) ? (idx0 + 1) : idx0;
		const FLOAT_t frac = (FLOAT_t) acc * inv_dst;

		const FLOAT_t l = lerp_sample(src [idx0 * 2 + 0], src [idx1 * 2 + 0], frac);
		const FLOAT_t r = lerp_sample(src [idx0 * 2 + 1], src [idx1 * 2 + 1], frac);

		dst [dsti * 2 + 0] = adpt_output(& btioadpt.adp, l);
		dst [dsti * 2 + 1] = adpt_output(& btioadpt.adp, r);

		acc += srcframes;
		while (acc >= dstframes)
		{
			acc -= dstframes;
			++ idx0;
		}
	}

	btin48k.release_buffer(addr);
	return true;
}

// Upsample btout44p1k (44.1 kHz stereo) to btout48k (48 kHz stereo)
// Ratio: 441 -> 480 frames per 10 ms block (147:160) using integer phase accumulator
static bool resample_upRS_btout44p1k(const int16_t * const src, const unsigned nsrc, const unsigned nsrcch)
{
	btio48k_t * addr;
	if (! btout48k.get_freebuffer(& addr))
		return false;

	FLOAT_t * const dst = addr->buff;
	const unsigned ndst = ARRAY_SIZE(addr->buff);
	const unsigned ndstch = addr->nch;
	ASSERT(ndst == BTSSCALE * 480 * ndstch);
	ASSERT(nsrc == BTSSCALE * 441 * nsrcch);
	ASSERT(2 == ndstch);
	ASSERT(2 == nsrcch);

	const unsigned srcframes = nsrc / nsrcch;
	const unsigned dstframes = ndst / ndstch;
	const FLOAT_t inv_dst = (FLOAT_t) 1.0 / (FLOAT_t) dstframes;

	unsigned idx1 = 0;
	unsigned acc = 0;
	for (unsigned dsti = 0; dsti < dstframes; ++ dsti)
	{
		const FLOAT_t frac = (FLOAT_t) acc * inv_dst;

		const FLOAT_t s0_l = (idx1 == 0) ? btout48k.prev [0] : adpt_input(& btioadpt.adp, src [(idx1 - 1) * 2 + 0]);
		const FLOAT_t s0_r = (idx1 == 0) ? btout48k.prev [1] : adpt_input(& btioadpt.adp, src [(idx1 - 1) * 2 + 1]);
		const FLOAT_t s1_l = adpt_input(& btioadpt.adp, src [idx1 * 2 + 0]);
		const FLOAT_t s1_r = adpt_input(& btioadpt.adp, src [idx1 * 2 + 1]);

		dst [dsti * 2 + 0] = lerp_sample(s0_l, s1_l, frac);
		dst [dsti * 2 + 1] = lerp_sample(s0_r, s1_r, frac);

		acc += srcframes;
		if (acc >= dstframes)
		{
			acc -= dstframes;
			++ idx1;
		}
	}

	btout48k.prev [0] = adpt_input(& btioadpt.adp, src [(srcframes - 1) * 2 + 0]);
	btout48k.prev [1] = adpt_input(& btioadpt.adp, src [(srcframes - 1) * 2 + 1]);

	// Anti-imaging low-pass filter
	ARM_MORPH(arm_biquad_cascade_stereo_df2T)(& fltout44p1k, dst, dst, dstframes);
	btout48k.save_readybuffer(addr);
	return true;
}


// Возвращает количество элементов буфера, обработанных за вызов
static unsigned getcbf_dmabufferbtout48(FLOAT_t * b, FLOAT_t * dest)
{
	dest [0] = b [0];
	dest [1] = b [1];
	return 2;
}


// Функции обмена звуком черз Bluetooth
// Resampling к/от 44.1 делается прозрачно

// Эта функция получает аудиосэмплы на 48k из USB BT адаптера, после ресэмплинга
uint_fast8_t elfetch_dmabufferbtout48(FLOAT_t * dest)
{
	return btout48k.fetchdata(dest, getcbf_dmabufferbtout48);
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabufferbtio48(FLOAT_t * b, FLOAT_t ch0, FLOAT_t ch1, int32_t ch_unused)
{
	b [0] = ch0;
	b [1] = ch1;
	return 2;
}

// Возвращает количество элементов буфера, обработанных за вызов
//static unsigned putcbf_dmabufferbtio44p1k(int16_t * b, int16_t ch0, int16_t ch1)
//{
//	b [0] = ch0;
//	b [1] = ch1;
//	return 2;
//}

// функция вызываетя с частотой 48k
// передача аудиоданных в USB BT адаптер
void elfill_dmabufferbtin48(FLOAT_t ch0, FLOAT_t ch1)
{
	btin48k.savedata(ch0, ch1, 0, putcbf_dmabufferbtio48);
}


///////
// can not be zero
static uintptr_t allocate_dmabufferbtout44p1k(void)
{
	btio44p1k_t * dest;
	while (! btout44p1k.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) & dest->buff;
}

// can be zero
/* take from queue BT audio from radio, sample rate 16000 */
static uintptr_t getfilled_dmabufferbtout44p1k(void)
{
	btio44p1k_t * dest;
	if (! btout44p1k.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) & dest->buff;
}

static void save_dmabufferbtout44p1k(uintptr_t addr)
{
	ASSERT(addr);
	btio44p1k_t * const p = CONTAINING_RECORD(addr, btio44p1k_t, buff);
	resample_upRS_btout44p1k(p->buff, ARRAY_SIZE(p->buff), p->nch);
	btout44p1k.release_buffer(p);
}

static void release_dmabufferbtout44p1k(uintptr_t addr)
{
	ASSERT(addr);
	btio44p1k_t * const p = CONTAINING_RECORD(addr, btio44p1k_t, buff);
	btout44p1k.release_buffer(p);
}

static int_fast32_t datasize_dmabufferbtout44p1k(void)
{
	return btout44p1k.get_datasize();
}

static int_fast32_t cachesize_dmabufferbtout44p1k(void)
{
	return btout44p1k.get_cachesize();
}

/* Канал из BT в DSP трансивера */
const buf_vtable_t btout44p1k_vtable = {
    .allocate  = allocate_dmabufferbtout44p1k,
    .getfilled = getfilled_dmabufferbtout44p1k,
    .release   = release_dmabufferbtout44p1k,
    .save      = save_dmabufferbtout44p1k,
    .cachesize = cachesize_dmabufferbtout44p1k,
    .datasize  = datasize_dmabufferbtout44p1k,
	btio44p1k_t::ss,
	"btout44p1k_vtable"
};

///////
///

// can not be zero
static uintptr_t allocate_dmabufferbtout32k(void)
{
	btio32k_t * dest;
	while (! btout32k.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) & dest->buff;
}

static void save_dmabufferbtout32k(uintptr_t addr)
{
	ASSERT(addr);
	btio32k_t * const p = CONTAINING_RECORD(addr, btio32k_t, buff);
	resample_upRS_btout32k(p->buff, ARRAY_SIZE(p->buff), p->nch);
	btout32k.release_buffer(p);
}

// can be zero
/* take from queue BT audio from radio, sample rate 16000 */
static uintptr_t getfilled_dmabufferbtout32k(void)
{
	btio32k_t * dest;
	if (! btout32k.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) & dest->buff;
}

static void release_dmabufferbtout32k(uintptr_t addr)
{
	ASSERT(addr);
	btio32k_t * const p = CONTAINING_RECORD(addr, btio32k_t, buff);
	btout32k.release_buffer(p);
}

static int_fast32_t datasize_dmabufferbtout32k(void)
{
	return btout32k.get_datasize();
}

static int_fast32_t cachesize_dmabufferbtout32k(void)
{
	return btout32k.get_cachesize();
}

/* Канал из BT в DSP трансивера */
const buf_vtable_t btout32k_vtable = {
    .allocate  = allocate_dmabufferbtout32k,
    .getfilled = getfilled_dmabufferbtout32k,
    .release   = release_dmabufferbtout32k,
    .save      = save_dmabufferbtout32k,
    .cachesize = cachesize_dmabufferbtout32k,
    .datasize  = datasize_dmabufferbtout32k,
	btio32k_t::ss,
	"btout32k_vtable"
};

/////////////
///

// can not be zero
static uintptr_t allocate_dmabufferbtout16k(void)
{
	btio16k_t * dest;
	while (! btout16k.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) & dest->buff;
}

//void release_dmabufferbttout16(uintptr_t addr);
static void save_dmabufferbtout16k(uintptr_t addr)
{
	ASSERT(addr);
	btio16k_t * const p = CONTAINING_RECORD(addr, btio16k_t, buff);
	resample_upRS_btout16k(p->buff, ARRAY_SIZE(p->buff), p->nch);
	btout16k.release_buffer(p);
}

static int_fast32_t datasize_dmabufferbtout16k(void)
{
	return btout16k.get_datasize();
}

static int_fast32_t cachesize_dmabufferbtout16k(void)
{
	return btout16k.get_cachesize();
}

static void release_dmabufferbtout16k(uintptr_t addr)
{
	ASSERT(addr);
	btio16k_t * const p = CONTAINING_RECORD(addr, btio16k_t, buff);
	btout16k.release_buffer(p);
}

// can be zero
/* take from queue BT audio from radio, sample rate 16000 */
static uintptr_t getfilled_dmabufferbtout16k(void)
{
	btio16k_t * dest;
	if (! btout16k.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) & dest->buff;
}

/* Канал из BT в DSP трансивера */
const buf_vtable_t btout16k_vtable = {
    .allocate  = allocate_dmabufferbtout16k,
    .getfilled = getfilled_dmabufferbtout16k,
    .release   = release_dmabufferbtout16k,
    .save      = save_dmabufferbtout16k,
    .cachesize = cachesize_dmabufferbtout16k,
    .datasize  = datasize_dmabufferbtout16k,
	btio16k_t::ss,
	"btout16k_vtable"
};

/////////////
///

// can not be zero
static uintptr_t allocate_dmabufferbtout8k(void)
{
	btio8k_t * dest;
	while (! btout8k.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) & dest->buff;
}
// can be zero
/* take from queue BT audio from radio, sample rate 8000 */
static uintptr_t getfilled_dmabufferbtout8k(void)
{
	btio8k_t * dest;
	if (! btout8k.get_readybuffer(& dest))
		return 0;
	return (uintptr_t) & dest->buff;
}

static void save_dmabufferbtout8k(uintptr_t addr)
{
	ASSERT(addr);
	btio8k_t * const p = CONTAINING_RECORD(addr, btio8k_t, buff);
	resample_upRS_btout8k(p->buff, ARRAY_SIZE(p->buff), p->nch);
	btout8k.release_buffer(p);
}

static void release_dmabufferbtout8k(uintptr_t addr)
{
	ASSERT(addr);
	btio8k_t * const p = CONTAINING_RECORD(addr, btio8k_t, buff);
	btout8k.release_buffer(p);
}

static int_fast32_t datasize_dmabufferbtout8k(void)
{
	return btout8k.get_datasize();
}

static int_fast32_t cachesize_dmabufferbtout8k(void)
{
	return btout8k.get_cachesize();
}

/* Канал из BT в DSP трансивера */
const buf_vtable_t btout8k_vtable = {
    .allocate  = allocate_dmabufferbtout8k,
    .getfilled = getfilled_dmabufferbtout8k,
    .release   = release_dmabufferbtout8k,
    .save      = save_dmabufferbtout8k,
    .cachesize = cachesize_dmabufferbtout8k,
    .datasize  = datasize_dmabufferbtout8k,
	btio8k_t::ss,
	"btout8k_vtable"
};


/////////////
///

// can be zero
/* take from queue BT audio from radio, sample rate 8000 */
/* Канал из трансивера в BT */
static uintptr_t getfilled_dmabufferbtin44p1k(void)
{
	btio44p1k_t * dest;
	if (! btin44p1k.get_freebufferforced(& dest))
		return 0;
	if (resample_downnRS_btin44p1k(dest->buff, ARRAY_SIZE(dest->buff), dest->nch, ARRAY_SIZE(btio48k_t::buff), btio48k_t::nch))
		return (uintptr_t) & dest->buff;
	btin44p1k.release_buffer(dest);
	return 0;
}

/* Канал из трансивера в BT */
static void release_dmabufferbtin44p1k(uintptr_t addr)
{
	ASSERT(addr);
	btio44p1k_t * const p = CONTAINING_RECORD(addr, btio44p1k_t, buff);
	btin44p1k.release_buffer(p);
}

/* Канал из трансивера в BT */
static uintptr_t allocate_dmabufferbtin44p1k(void)
{
	ASSERT(0);
	return 0;
}

/* Канал из трансивера в BT */
static void save_dmabufferbtin44p1k(uintptr_t addr)
{
	ASSERT(addr);
	ASSERT(0);
}

/* Канал из трансивера в BT */
static int_fast32_t datasize_dmabufferbtin44p1k(void)
{
	return btin44p1k.get_datasize();
}

/* Канал из трансивера в BT */
static int_fast32_t cachesize_dmabufferbtin44p1k(void)
{
	return btin44p1k.get_cachesize();
}

/* Канал из трансивера в BT */
const buf_vtable_t btin44p1k_vtable = {
    .allocate  = allocate_dmabufferbtin44p1k,
    .getfilled = getfilled_dmabufferbtin44p1k,
    .release   = release_dmabufferbtin44p1k,
    .save      = save_dmabufferbtin44p1k,
    .cachesize = cachesize_dmabufferbtin44p1k,
    .datasize  = datasize_dmabufferbtin44p1k,
	btio44p1k_t::ss,
	"btin44p1k_vtable"
};

/////////////
///

// can be zero
/* take from queue BT audio from radio, sample rate 8000 */
/* Канал из трансивера в BT */
static uintptr_t getfilled_dmabufferbtin32k(void)
{
	btio32k_t * dest;
	if (! btin32k.get_freebufferforced(& dest))
		return 0;
	if (resample_downnRS_btin32k(dest->buff, ARRAY_SIZE(dest->buff), dest->nch, ARRAY_SIZE(btio48k_t::buff), btio48k_t::nch))
		return (uintptr_t) & dest->buff;
	btin32k.release_buffer(dest);
	return 0;
}

/* Канал из трансивера в BT */
static void release_dmabufferbtin32k(uintptr_t addr)
{
	ASSERT(addr);
	btio32k_t * const p = CONTAINING_RECORD(addr, btio32k_t, buff);
	btin32k.release_buffer(p);
}

/* Канал из трансивера в BT */
static uintptr_t allocate_dmabufferbtin32k(void)
{
	ASSERT(0);
	return 0;
}

/* Канал из трансивера в BT */
static void save_dmabufferbtin32k(uintptr_t addr)
{
	ASSERT(0);
}

/* Канал из трансивера в BT */
static int_fast32_t datasize_dmabufferbtin32k(void)
{
	return btin32k.get_datasize();
}

/* Канал из трансивера в BT */
static int_fast32_t cachesize_dmabufferbtin32k(void)
{
	return btin32k.get_cachesize();
}

/* Канал из трансивера в BT */
const buf_vtable_t btin32k_vtable = {
    .allocate  = allocate_dmabufferbtin32k,
    .getfilled = getfilled_dmabufferbtin32k,
    .release   = release_dmabufferbtin32k,
    .save      = save_dmabufferbtin32k,
    .cachesize = cachesize_dmabufferbtin32k,
    .datasize  = datasize_dmabufferbtin32k,
	btio32k_t::ss,
	"btin32k_vtable"
};

/////////////
///

// can be zero
/* take from queue BT audio from radio, sample rate 8000 */
/* Канал из трансивера в BT */
static uintptr_t getfilled_dmabufferbtin16k(void)
{
	btio16k_t * dest;
	if (! btin16k.get_freebufferforced(& dest))
		return 0;
	if (resample_downnRS_btin16k(dest->buff, ARRAY_SIZE(dest->buff), dest->nch, ARRAY_SIZE(btio48k_t::buff), btio48k_t::nch))
		return (uintptr_t) & dest->buff;
	btin16k.release_buffer(dest);
	return 0;
}

/* Канал из трансивера в BT */
static void release_dmabufferbtin16k(uintptr_t addr)
{
	ASSERT(addr);
	btio16k_t * const p = CONTAINING_RECORD(addr, btio16k_t, buff);
	btin16k.release_buffer(p);
}

/* Канал из трансивера в BT */
static uintptr_t allocate_dmabufferbtin16k(void)
{
	ASSERT(0);
	return 0;
}

/* Канал из трансивера в BT */
static void save_dmabufferbtin16k(uintptr_t addr)
{
	ASSERT(0);
}

/* Канал из трансивера в BT */
static int_fast32_t datasize_dmabufferbtin16k(void)
{
	return btin16k.get_datasize();
}

/* Канал из трансивера в BT */
static int_fast32_t cachesize_dmabufferbtin16k(void)
{
	return btin16k.get_cachesize();
}

/* Канал из трансивера в BT */
const buf_vtable_t btin16k_vtable = {
    .allocate  = allocate_dmabufferbtin16k,
    .getfilled = getfilled_dmabufferbtin16k,
    .release   = release_dmabufferbtin16k,
    .save      = save_dmabufferbtin16k,
    .cachesize = cachesize_dmabufferbtin16k,
    .datasize  = datasize_dmabufferbtin16k,
	btio16k_t::ss,
	"btin16k_vtable"
};


/////////////
///

// can be zero
/* take from queue BT audio from radio, sample rate 8000 */
/* Канал из трансивера в BT */
static uintptr_t getfilled_dmabufferbtin8k(void)
{
	btio8k_t * dest;
	if (! btin8k.get_freebufferforced(& dest))
		return 0;
	if (resample_downnRS_btin8k(dest->buff, ARRAY_SIZE(dest->buff), dest->nch, ARRAY_SIZE(btio48k_t::buff), btio48k_t::nch))
		return (uintptr_t) & dest->buff;
	btin8k.release_buffer(dest);
	return 0;
}

/* Канал из трансивера в BT */
static void release_dmabufferbtin8k(uintptr_t addr)
{
	ASSERT(addr);
	btio8k_t * const p = CONTAINING_RECORD(addr, btio8k_t, buff);
	btin8k.release_buffer(p);
}

/* Канал из трансивера в BT */
static uintptr_t allocate_dmabufferbtin8k(void)
{
	ASSERT(0);
	return 0;
}

/* Канал из трансивера в BT */
static void save_dmabufferbtin8k(uintptr_t addr)
{
	ASSERT(0);
}

/* Канал из трансивера в BT */
static int_fast32_t datasize_dmabufferbtin8k(void)
{
	return btin8k.get_datasize();
}

/* Канал из трансивера в BT */
static int_fast32_t cachesize_dmabufferbtin8k(void)
{
	return btin8k.get_cachesize();
}

/* Канал из трансивера в BT */
const buf_vtable_t btin8k_vtable = {
    .allocate  = allocate_dmabufferbtin8k,
    .getfilled = getfilled_dmabufferbtin8k,
    .release   = release_dmabufferbtin8k,
    .save      = save_dmabufferbtin8k,
    .cachesize = cachesize_dmabufferbtin8k,
    .datasize  = datasize_dmabufferbtin8k,
	btio8k_t::ss,
	"btin8k_vtable"
};

///////////
// Возвращает количество элементов буфера, обработанных за вызов
static unsigned getcbf_dmabufferbtin8k2ch(int16_t * b, int16_t * dest)
{
	dest [0] = b [0];
	dest [1] = b [1];
	return 2;
}

// Возвращает не-ноль если данные есть
// преобразование из DSP 48000 к внешней 8000
// используется при пердаче в сеть
uint_fast8_t elfetch_dmabufferbtin8k2ch(int16_t * dest)
{
	return btin8k2ch.fetchdata(dest, getcbf_dmabufferbtin8k2ch);
}

///////////////////////////////
///

#endif /* WITHRESAMPLERS */


#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE)

typedef enum
{
	BUFFTAG_UACIN48 = 44,
	BUFFTAG_RTS192,
	BUFFTAG_RTS96,
	//
	BUFFTAG_total
} uacintag_t;

// USB AUDIO RTS IN

#if WITHRTS192

typedef struct
{
	uacintag_t tag;
	ALIGNX_BEGIN  uint8_t buff [UAC_GROUPING_DMAC * UACIN_RTS192_DATASIZE_DMAC] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = UACIN_RTS192_SAMPLEBYTES, nch = UACIN_FMT_CHANNELS_RTS192 };	// sample slipping support
} uacinrts192_t;

typedef buffitem<uacinrts192_t> uacinrts192buf_t;
static RAMNCTX uacinrts192buf_t uacinrts192buf [UACINRTS192_CAPACITY];

typedef dmahandle<int_fast32_t, uacinrts192buf_t, 1, 1, SKIPSAMPLES_USB> uacinrts192dma_t;

typedef adapters<int_fast32_t, (int) UACIN_RTS192_SAMPLEBYTES, (int) UACIN_FMT_CHANNELS_RTS192> uacinrts192adpt_t;

static uacinrts192dma_t uacinrts192(IRQL_REALTIME, "uacin192", uacinrts192buf, ARRAY_SIZE(uacinrts192buf));
static uacinrts192adpt_t uacinrts192adpt(UACIN_RTS192_SAMPLEBYTES * 8, 0, "uacin192");

static int_fast32_t cachesize_dmabufferuacinrts192(void)
{
	return uacinrts192.get_cachesize();
}

static int_fast32_t datasize_dmabufferuacinrts192(void)
{
	return uacinrts192.get_datasize();
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabufferuacinrts192(uint8_t * b, int_fast32_t ch0, int_fast32_t ch1)
{
	return uacinrts192adpt.poketransf_LE(& if2rts192out, b, ch0, ch1);
}

void elfill_dmabufferuacinrts192(int_fast32_t ch0, int_fast32_t ch1)
{
	uacinrts192.savedata(ch0, ch1, 0, putcbf_dmabufferuacinrts192);
}

// can not be zero
static uintptr_t allocate_dmabufferuacinrts192(void)
{
	uacinrts192_t * dest;
	while (! uacinrts192.get_freebufferforced(& dest))
		ASSERT(0);
	dest->tag = BUFFTAG_RTS192;
	return (uintptr_t) & dest->buff;
}

// can not be zero
static uintptr_t getfilled_dmabufferuacinrts192(void)
{
	uacinrts192_t * dest;
	while (! uacinrts192.get_readybuffer(& dest) && ! uacinrts192.get_freebufferforced(& dest))
		ASSERT(0);
	dest->tag = BUFFTAG_RTS192;
	return (uintptr_t) & dest->buff;
	return 0;
}

static void save_dmabufferuacinrts192(uintptr_t addr)
{
	ASSERT(addr);
	uacinrts192_t * const p = CONTAINING_RECORD(addr, uacinrts192_t, buff);
	ASSERT(p->tag == BUFFTAG_RTS192);
	uacinrts192.save_readybuffer(p);
}


static void release_dmabufferuacinrts192(uintptr_t addr)
{
	ASSERT(addr);
	uacinrts192_t * const p = CONTAINING_RECORD(addr, uacinrts192_t, buff);
	ASSERT(p->tag == BUFFTAG_RTS192);
	uacinrts192.release_buffer(p);
}


const buf_vtable_t dmabufferuacinrts192_vtable =
{
	allocate_dmabufferuacinrts192,
	getfilled_dmabufferuacinrts192,
	release_dmabufferuacinrts192,
	save_dmabufferuacinrts192,
	cachesize_dmabufferuacinrts192,
	datasize_dmabufferuacinrts192,
	uacinrts192_t::ss,
	"dmabufferuacinrts192_vtable"
};
#endif

//#elif WITHRTS96

#if WITHRTS96

typedef struct
{
	uacintag_t tag;
	ALIGNX_BEGIN  uint8_t buff [UAC_GROUPING_DMAC * UACIN_RTS96_DATASIZE_DMAC] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = UACIN_RTS96_SAMPLEBYTES, nch = UACIN_FMT_CHANNELS_RTS96 };	// sample slipping support
} uacinrts96_t;

typedef buffitem<uacinrts96_t> uacinrts96buf_t;
static RAMNCTX uacinrts96buf_t uacinrts96buf [UACINRTS96_CAPACITY];

typedef dmahandle<int_fast32_t, uacinrts96buf_t, 1, 1, SKIPSAMPLES_USB> uacinrts96dma_t;

typedef adapters<int_fast32_t, (int) UACIN_RTS96_SAMPLEBYTES, (int) UACIN_FMT_CHANNELS_RTS96> uacinrts96adpt_t;

static uacinrts96dma_t uacinrts96(IRQL_REALTIME, "uacin96", uacinrts96buf, ARRAY_SIZE(uacinrts96buf));
static uacinrts96adpt_t uacinrts96adpt(UACIN_RTS96_SAMPLEBYTES * 8, 0, "uacin96");

static int_fast32_t cachesize_dmabufferuacinrts96(void)
{
	return uacinrts96.get_cachesize();
}

static int_fast32_t datasize_dmabufferuacinrts96(void)
{
	return uacinrts96.get_datasize();
}

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned putcbf_dmabufferuacinrts96(uint8_t * b, int_fast32_t ch0, int_fast32_t ch1, int32_t delta)
{
	return uacinrts96adpt.poketransf_LE(& if2rts96out, b, ch0, ch1);
}

void elfill_dmabufferuacinrts96(int_fast32_t ch0, int_fast32_t ch1)
{
	uacinrts96.savedata(ch0, ch1, 0, putcbf_dmabufferuacinrts96);
}

// can not be zero
static uintptr_t allocate_dmabufferuacinrts96(void)
{
	uacinrts96_t * dest;
	while (! uacinrts96.get_freebufferforced(& dest))
		ASSERT(0);
	dest->tag = BUFFTAG_RTS96;
	return (uintptr_t) & dest->buff;
}

// can not be zero
static uintptr_t getfilled_dmabufferuacinrts96(void)
{
	uacinrts96_t * dest;
	while (! uacinrts96.get_readybuffer(& dest) && ! uacinrts96.get_freebufferforced(& dest))
		ASSERT(0);
	dest->tag = BUFFTAG_RTS96;
	return (uintptr_t) & dest->buff;
	return 0;
}

static void save_dmabufferuacinrts96(uintptr_t addr)
{
	ASSERT(addr);
	uacinrts96_t * const p = CONTAINING_RECORD(addr, uacinrts96_t, buff);
	ASSERT(p->tag == BUFFTAG_RTS96);
	uacinrts96.save_readybuffer(p);
}


static void release_dmabufferuacinrts96(uintptr_t addr)
{
	ASSERT(addr);
	uacinrts96_t * const p = CONTAINING_RECORD(addr, uacinrts96_t, buff);
	ASSERT(p->tag == BUFFTAG_RTS96);
	uacinrts96.release_buffer(p);
}

const buf_vtable_t dmabufferuacinrts96_vtable =
{
	allocate_dmabufferuacinrts96,
	getfilled_dmabufferuacinrts96,
	release_dmabufferuacinrts96,
	save_dmabufferuacinrts96,
	cachesize_dmabufferuacinrts96,
	datasize_dmabufferuacinrts96,
	uacinrts96_t::ss,
	"dmabufferuacinrts96_vtable"
};
#endif

// USB AUDIO IN

typedef struct
{
	uacintag_t tag;
	ALIGNX_BEGIN  uint8_t buff [UAC_GROUPING_DMAC * UACIN_AUDIO48_DATASIZE_DMAC] ALIGNX_END;
	ALIGNX_BEGIN  uint8_t pad ALIGNX_END;	// для вычисления размера требуемого для операций с кеш памятью
	enum { ss = UACIN_AUDIO48_SAMPLEBYTES, nch = UACIN_FMT_CHANNELS_AUDIO48 };
} uacin48_t;

typedef buffitem<uacin48_t> uacin48buf_t;

static RAMNCTX uacin48buf_t uacin48buf [UACIN48_CAPACITY];

typedef dmahandle<FLOAT_t, uacin48buf_t, 1, 1, SKIPSAMPLES_USB> uacin48dma_t;


typedef adapters<FLOAT_t, (int) UACIN_AUDIO48_SAMPLEBYTES, (int) UACIN_FMT_CHANNELS_AUDIO48> uacin48adpt_t;

static uacin48adpt_t uacin48adpt(UACIN_AUDIO48_SAMPLEBYTES * 8, 0, "uacin48");

static uacin48dma_t uacin48(IRQL_REALTIME, "uacin48", uacin48buf, ARRAY_SIZE(uacin48buf));

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned uacin48_putcbf(uint8_t * b, FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
	return uacin48adpt.poke_LE(b, ch0, ch1);
}

int_fast32_t cachesize_dmabufferuacin48(void)
{
	return uacin48.get_cachesize();

}

int_fast32_t datasize_dmabufferuacin48(void)
{
	return uacin48.get_datasize();

}

void elfill_dmabufferuacin48(FLOAT_t ch0, FLOAT_t ch1)
{
	uacin48.savedata(ch0, ch1, 0, uacin48_putcbf);
}

// can not be zero
uintptr_t allocate_dmabufferuacin48(void)
{
	uacin48_t * dest;
	while (! uacin48.get_freebufferforced(& dest))
		ASSERT(0);
	dest->tag = BUFFTAG_UACIN48;
	return (uintptr_t) dest->buff;
}

// can not be zero
uintptr_t getfilled_dmabufferuacin48(void)
{
	uacin48_t * dest;
	if (uacin48.get_readybuffer(& dest) || uacin48.get_freebufferforced(& dest))
	{
		dest->tag = BUFFTAG_UACIN48;
		return (uintptr_t) & dest->buff;
	}
	uacin48.debug();
	PRINTF("uacin48.readycount=%u\n", (unsigned) uacin48.readycount);
	ASSERT(0);
	return 0;
}

void save_dmabufferuacin48(uintptr_t addr)
{
	ASSERT(addr);
	uacin48_t * const p = CONTAINING_RECORD(addr, uacin48_t, buff);
	ASSERT(p->tag == BUFFTAG_UACIN48);
	uacin48.save_readybuffer(p);
}

void release_dmabufferuacin48(uintptr_t addr)
{
	ASSERT(addr);
	uacin48_t * const p = CONTAINING_RECORD(addr, uacin48_t, buff);
	uacin48.release_buffer(p);
}

/* освободить буфер одного из типов, которые могут использоваться для передаяи аудиоданных в компьютер по USB */
void release_dmabufferuacinX(uintptr_t addr)
{
	ASSERT(addr);
	//ASSERT(addr != 0);
	uacin48_t * const p = CONTAINING_RECORD(addr, uacin48_t, buff);
	switch (p->tag)
	{
#if WITHRTS96
	case BUFFTAG_RTS96:
		release_dmabufferuacinrts96(addr);
		return;
#endif /* WITHRTS96 */

#if WITHRTS192
	case BUFFTAG_RTS192:
		release_dmabufferuacinrts192(addr);
		return;
#endif /* WITHRTS192 */

	case BUFFTAG_UACIN48:
		release_dmabufferuacin48(addr);
		return;

	default:
		PRINTF(PSTR("release_dmabufferuacinX: wrong tag value: p=%p, %02X\n"), p, p->tag);
		for (;;)
			;

	}
}

const buf_vtable_t dmabufferuacin48_vtable =
{
	allocate_dmabufferuacin48,
	getfilled_dmabufferuacin48,
	release_dmabufferuacin48,
	save_dmabufferuacin48,
	cachesize_dmabufferuacin48,
	datasize_dmabufferuacin48,
	uacin48_t::ss,
	"dmabufferuacin48_vtable"
};

#endif /* WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE) */

// Выдача в USB UAC (Device)
void recordsampleUAC(FLOAT_t left, FLOAT_t right)
{
#if 0
	// test tone for all audio outputs
	left = get_lout();
	right = get_rout();
#endif
#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE)
	if (uacinalt == UACINALT_AUDIO48)
	{
		elfill_dmabufferuacin48(left, right);
	}
#endif /* WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE) */
}

// Выдача в USB UAC (Host)
void recordsampleHOSTUAC(FLOAT_t left, FLOAT_t right)
{
#if 0
	// test tone for all audio outputs
	left = get_lout();
	right = get_rout();
#endif
#if WITHUSBHW && defined (WITHUSBHW_HOST)
	if (usbhostoutalt != 0)
	{
		elfill_dmabufferusbhostout48(left, right);
	}
#endif /* WITHUSBHW && defined (WITHUSBHW_HOST) */
}

// Поэлементное чтение буфера UAC OUT / USB Host IN
uint_fast8_t getsampmleusb(FLOAT32P_t * v)
{
#if WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE)
	if (elfetch_dmabufferuacout48(v->ivqv))
	{
		return 1;
	}
#endif
	return 0;
}

//////////////////////////////////////////
// Поэлементное чтение буфера AF ADC

// в паре значений, возвращаемых данной функцией, vi получает значение от микрофона. vq зарезервированно для работы ISB (две независимых боковых)
// При отсутствии данных в очереди - возвращаем 0
uint_fast8_t getsampmlemike(FLOAT32P_t * v)
{
	return elfetch_dmabuffer16rx(v->ivqv);
}

uint_fast8_t getsampmleusbmike(FLOAT32P_t * v)
{
#if WITHUSBHW && defined (WITHUSBHW_HOST)
	if (elfetch_dmabufferusbhostin48(v->ivqv))
	{
		return 1;
	}
#endif
	return 0;
}


// в паре значений, возвращаемых данной функцией, vi получает значение от микрофона. vq зарезервированно для работы ISB (две независимых боковых)
// При отсутствии данных в очереди - возвращаем 0
uint_fast8_t getsampmlefromrxbt(FLOAT32P_t * v)
{
#if WITHUSEUSBBT
	return elfetch_dmabufferbtout48(v->ivqv);
#endif /* WITHUSEUSBBT */
	return 0;
}

// звук для самоконтроля
void savemonistereo(FLOAT_t ch0, FLOAT_t ch1)
{
	elfill_dmabuffermoni16(ch0, ch1);
}

#endif /* WITHINTEGRATEDDSP */

// message buffers
/* Cообщения от уровня обработчиков прерываний к user-level функциям. */

typedef struct
{
	messagetypes_t type;
	uint8_t buff [MSGBUFFERSIZE8];
	enum { ss = 1, nch = 1 };	// stub for sample slipping support
} message8buff_t;

typedef buffitem<message8buff_t> message8v_t;
static __NO_INIT message8v_t message8v [MESSAGE_CAPACITY];

// Данному интерфейсу не требуется побайтный доступ или ресэмплниг
typedef blists<message8v_t, 0, 0, SKIPSAMPLES_NOSLIPPING> message8list_t;

static message8list_t message8(MESSAGE_IRQL, "msg8", message8v, ARRAY_SIZE(message8v));

// Освобождение обработанного буфера сообщения
void releasemsgbuffer(uint8_t * dest)
{
	message8buff_t * const p = CONTAINING_RECORD(dest, message8buff_t, buff);
	message8.release_buffer(p);
}
// Буфер для формирования сообщения
size_t takemsgbufferfree(uint8_t * * dest)
{
	message8buff_t * addr;
	if (message8.get_freebuffer(& addr))
	{
		* dest = addr->buff;
		return sizeof addr->buff;
	}
	return 0;
}
// поместить сообщение в очередь к исполнению
void placesemsgbuffer(messagetypes_t type, uint8_t * dest)
{
	message8buff_t * const p = CONTAINING_RECORD(dest, message8buff_t, buff);
	p->type = type;
	message8.save_readybuffer(p);
}

// Буферы с принятымти от обработчиков прерываний сообщениями
messagetypes_t takemsgready(uint8_t * * dest)
{
	message8buff_t * addr;
	if (message8.get_readybuffer(& addr))
	{
		* dest = addr->buff;
		return addr->type;
	}
	return MSGT_EMPTY;
}

#if WITHMODEM

typedef struct modems8
{
	LIST_ENTRY item;
	size_t length;
	uint8_t buff [MODEMBUFFERSIZE8];
} modems8_t;

// Данному интерфейсу не требуется побайтный доступ или ресэмплниг
typedef blists<modems8_t, MODEM8_CAPACITY> modems8list_t;

static __NO_INIT modems8list_t modems8list(MODEM8_IRQL, "mdm8");

//static LIST_HEAD modemsfree8;		// Свободные буферы
//static LIST_HEAD modemsrx8;	// Буферы с принятымти через модем данными
//static LIST_ENTRY modemstx8;	// Буферы с данными для передачи через модем


// Буферы с принятымти через модем данными
size_t takemodemrxbuffer(uint8_t * * dest)
{
	IRQL_t oldIrql;
	RiseIrql(IRQL_REALTIME, & oldIrql);
	if (! IsListEmpty(& modemsrx8))
	{
		PRLIST_ENTRY t = RemoveTailList(& modemsrx8);
		LowerIrql(oldIrql);
		modems8_t * const p = CONTAINING_RECORD(t, modems8_t, item);
		* dest = p->buff;
		return p->length;
	}
	LowerIrql(oldIrql);
	* dest = NULL;
	return 0;
}

// Буферы для заполнения данными
size_t takemodembuffer(uint8_t * * dest)
{
	IRQL_t oldIrql;
	RiseIrql(IRQL_REALTIME, & oldIrql);
	if (! IsListEmpty(& modemsfree8))
	{
		PRLIST_ENTRY t = RemoveTailList(& modemsfree8);
		LowerIrql(oldIrql);
		modems8_t * const p = CONTAINING_RECORD(t, modems8_t, item);
		* dest = p->buff;
		return (MODEMBUFFERSIZE8 * sizeof p->buff [0]);
	}
	LowerIrql(oldIrql);
	* dest = NULL;
	return 0;
}

// Готов буфер с принятыми данными
void savemodemrxbuffer(uint8_t * dest, size_t length)
{
	IRQL_t oldIrql;
	modems8_t * const p = CONTAINING_RECORD(dest, modems8_t, buff);
	p->length = length;
	RiseIrql(IRQL_REALTIME, & oldIrql);
	InsertHeadList(& modemsrx8, & p->item);
	LowerIrql(oldIrql);
}

void releasemodembuffer(uint8_t * dest)
{
	modems8_t * const p = CONTAINING_RECORD(dest, modems8_t, buff);
	IRQL_t oldIrql;
	RiseIrql(IRQL_REALTIME, & oldIrql);
	InsertHeadList(& modemsfree8, & p->item);
	LowerIrql(oldIrql);
}

#endif /* WITHMODEM */

#if WITHUSEAUDIOREC

// работа с аудиофайлами на накопителе

typedef ALIGNX_BEGIN struct recordswav48
{
	ALIGNX_BEGIN int16_t buff [AUDIORECBUFFSIZE16] ALIGNX_END;
//	unsigned startdata;
//	unsigned topdata;
#if WITHUSEAUDIOREC2CH
	enum { ss = 1, nch = 2 };	// stub for sample slipping support
#else /* WITHUSEAUDIOREC2CH */
	enum { ss = 1, nch = 1 };	// stub for sample slipping support
#endif /* WITHUSEAUDIOREC2CH */
} ALIGNX_END recordswav48_t;

typedef buffitem<recordswav48_t> recordswav48buf_t;

static __NO_INIT recordswav48buf_t recordswav48buf [AUDIOREC_CAPACITY];

// буферы: один заполняется, один воспроизводлится и два свободных (с одинм бывают пропуски).
typedef dmahandle<FLOAT_t, recordswav48buf_t, 0, 0, SKIPSAMPLES_NOSLIPPING> recordswav48dma_t;

static recordswav48dma_t recordswav48dma(IRQL_REALTIME, "rec", recordswav48buf, ARRAY_SIZE(recordswav48buf));

// Возвращает количество элементов буфера, обработанных за вызов
static unsigned recordswav48_putcbf(int16_t * buff, FLOAT_t ch0, FLOAT_t ch1, int32_t v3)
{
#if WITHUSEAUDIOREC2CH

	// Запись звука на SD CARD в стерео
	buff [0] = adpt_output(& sdcardio, ch0);
	buff [1] = adpt_output(& sdcardio, ch1);
	return 2;

#else /* WITHUSEAUDIOREC2CH */

	// Запись звука на SD CARD в моно
	buff [0] = adpt_output(& sdcardio, ch0);
	return 1;

#endif /* WITHUSEAUDIOREC2CH */
}

void elfill_recordswav48(FLOAT_t ch0, FLOAT_t ch1)
{
	recordswav48dma.savedata(ch0, ch1, 0, recordswav48_putcbf);
}

// user-mode function
unsigned takerecordbuffer(void * * dest)
{
	recordswav48_t * p;
	if (recordswav48dma.get_readybuffer(& p))
	{
		* dest = p->buff;
		return (AUDIORECBUFFSIZE16 * sizeof p->buff [0]);
	}
	return 0;
}

// user-mode function
unsigned takefreerecordbuffer(void * * dest)
{
	recordswav48_t * p;
	if (recordswav48dma.get_freebuffer(& p))
	{
		* dest = p->buff;
		return (AUDIORECBUFFSIZE16 * sizeof p->buff [0]);
	}
	return 0;
}

#if 0

// поддержка воспроизведения файлов

static void saveplaybuffer(void * dest, unsigned used)
{
	recordswav48_t * const p = CONTAINING_RECORD(dest, recordswav48_t, buff);
	p->startdata = 0;	// первый сэмпл в буфере
	p->topdata = used / sizeof p->buff [0];	// количество сэмплов

	recordswav48dma.save_readybuffer(p);
}

/* data to play */
unsigned savesamplesplay(
	const void * buff,
	unsigned length
	)
{
	void * p;
	unsigned size;

	size = takefreerecordbuffer(& p);

	if (size == 0)
	{
		//PRINTF("savesamplesplay: length=%u - no memory\n", length);
		return 0;
	}

	//PRINTF("savesamplesplay: length=%u\n", length);
	unsigned chunk = ulmin32(size, length);
	memcpy(p, buff, chunk);
	saveplaybuffer(p, chunk);
	return chunk;
}


/* Получение пары (левый и правый) сжмплов для воспроизведения через аудиовыход трансивера
 * или для переачи
 * Возврат 0, если нет ничего для воспроизведения.
 */
uint_fast8_t takewavsample(FLOAT32P_t * rv, uint_fast8_t suspend)
{
	static recordswav48_t * p = NULL;
	static unsigned n;
	if (p == NULL)
	{
		if (recordswav48dma.get_readybuffer(& p))
		{
			n = p->startdata;	// reset samples count
		}
		else
		{
			// Нет данных для воспроизведения
			return 0;
		}
	}

	const FLOAT_t sample = adpt_input(& sdcardio, p->buff [n]);
	rv->IV = sample;
	rv->QV = sample;

	if (++ n >= AUDIORECBUFFSIZE16 || n >= p->topdata)
	{
		// Last sample used
		recordswav48dma.release_buffer(p);
		p = NULL;
		//PRINTF("Release record buffer\n");
	}
	return 1;	// Сэмпл считан
}

#endif

void releaserecordbuffer(void * dest)
{
	recordswav48_t * const p = CONTAINING_RECORD(dest, recordswav48_t, buff);
	recordswav48dma.release_buffer(p);
}

void saverecordbuffer(void * dest)
{
	recordswav48_t * const p = CONTAINING_RECORD(dest, recordswav48_t, buff);
	recordswav48dma.save_readybuffer(p);
}

#endif /* WITHUSEAUDIOREC */

// Запись на SD CARD
void recordsampleSD(FLOAT_t left, FLOAT_t right)
{
#if WITHUSEAUDIOREC && ! (WITHWAVPLAYER || WITHSENDWAV)

	elfill_recordswav48(left, right);

#endif /* WITHUSEAUDIOREC && ! (WITHWAVPLAYER || WITHSENDWAV) */
}

//////////////////////////////////
///
///

#if WITHUSBUAC && WITHUSBHW && defined (WITHUSBHW_DEVICE)

#if WITHRTS96

	// Поэлементное заполнение буфера RTS96

	// Вызывается из ARM_REALTIME_PRIORITY обработчика прерывания
	// vl, vr: 32 bit, signed - преобразуем к требуемому формату для передачи по USB здесь.
	void savesampleout96stereo(void * ctx, int_fast32_t ch0, int_fast32_t ch1)
	{
#if WITHUSBUACIN
#if WITHUSBUACIN2
	#if WITHRTS96 && WITHINTEGRATEDDSP
		if (uacinrtsalt == UACINRTSALT_RTS96)
		{
			elfill_dmabufferuacinrts96(ch0, ch1);
		}
	#endif /* WITHRTS96 */
	#if WITHRTS192 && WITHINTEGRATEDDSP
	#endif /* WITHRTS192 */
#else
	#if WITHRTS96
		if (uacinalt == UACINALT_RTS96)
		{
			elfill_dmabufferuacinrts96(ch0, ch1);
		}
	#endif /* WITHRTS96 */
	#if WITHRTS192
	#endif /* WITHRTS192 */
#endif /* WITHUSBUACIN2 */
#endif /* WITHUSBUACIN */
	}

#endif /* WITHRTS96 */

#if WITHRTS192

	// Поэлементное заполнение буфера RTS192

	void savesampleout192stereo(void * ctx, int_fast32_t ch0, int_fast32_t ch1)
	{
#if WITHUSBUACIN2
	#if WITHRTS96
	#endif /* WITHRTS96 */
	#if WITHRTS192
		if (uacinrtsalt == UACINRTSALT_RTS192)
		{
			elfill_dmabufferuacinrts192(ch0, ch1);
		}
	#endif /* WITHRTS192 */
#else
	#if WITHRTS96
	#endif /* WITHRTS96 */
	#if WITHRTS192
		if (uacinalt == UACINALT_RTS192)
		{
			elfill_dmabufferuacinrts192(ch0, ch1);
		}
	#endif /* WITHRTS192 */
#endif /* WITHUSBUACIN2 */
	}

#endif /* WITHRTS192 */

#endif /* WITHUSBUAC */


#if WITHINTEGRATEDDSP

static void
savesampleout16tospeex(void * ctx, FLOAT_t ch0, FLOAT_t ch1)
{
	static speexel_t * buff = NULL;
	static unsigned n;

	if (buff == NULL)
	{
		buff = allocatespeexbuffer();
		n = 0;
	}

	buff [n] = ch0;		// sample value
#if WITHUSEDUALWATCH
	buff [n + FIRBUFSIZE] = ch1;	// sample value
#endif /* WITHUSEDUALWATCH */

	n += 1;

	if (n >= FIRBUFSIZE)
	{
		savespeexbuffer(buff);
		buff = NULL;
	}
}

deliverylist_t rtstargetsint;	// выход обработчика DMA приема от FPGA
deliverylist_t speexoutfloat;	// выход speex и фильтра
deliverylist_t afdemodoutfloat;	// выход приемника
deliverylist_t speexinfloat;	// вход speex

#endif /* WITHINTEGRATEDDSP */

#if WITHINTEGRATEDDSP

void elfill_dmabufferrx16rec(FLOAT_t ch0, FLOAT_t ch1)
{
	rx16rec.savedata(ch0, ch1, 0, putcbf_dmabuffer16moni);
}

void elfill_dmabuffermoni16(FLOAT_t ch0, FLOAT_t ch1)
{
	moni16.savedata(ch0, ch1, 0, putcbf_dmabuffer16moni);
}

uint_fast8_t voicerec16_get(FLOAT32P_t * v)
{
	return rx16rec.fetchdata(v->ivqv, getcbf_dmabuffer16moni);
}

uint_fast8_t voicemoni16_get(FLOAT32P_t * v)
{
	return moni16.fetchdata(v->ivqv, getcbf_dmabuffer16moni);
}

#endif /* WITHINTEGRATEDDSP */

#if WITHINTEGRATEDDSP

#if WITHUSBUAC && defined (WITHUSBHW_DEVICE)

//static uint_fast8_t isaudio48(void)
//{
//#if WITHUSBHW && WITHUSBUAC && defined (WITHUSBHW_DEVICE)
//	return UACINALT_AUDIO48 == uacinalt;
//#else /* WITHUSBHW && WITHUSBUAC && defined (WITHUSBHW_DEVICE) */
//	return 0;
//#endif /* WITHUSBHW && WITHUSBUAC && defined (WITHUSBHW_DEVICE) */
//}

// UAC OUT samplerate
int_fast32_t dsp_get_samplerateuacout(void)
{
	return dsp_get_sampleratetx();
}

#if WITHRTS192 && WITHUSBHW && WITHUSBUAC

static uint_fast8_t isrts192(void)
{
#if WITHUSBHW && WITHUSBUAC
	#if WITHUSBUACIN2 && WITHRTS192
		return UACINRTSALT_RTS192 == uacinrtsalt;
	#elif WITHRTS192
		return UACINALT_RTS192 == uacinalt;
	#else /* WITHUSBUACIN2 */
		return 0;
	#endif /* WITHUSBUACIN2 */
#else /* WITHUSBHW && WITHUSBUAC */
	return 0;
#endif /* WITHUSBHW && WITHUSBUAC */
}

#endif /* WITHRTS192 && WITHUSBHW && WITHUSBUAC */

#if WITHRTS96 && WITHUSBHW && WITHUSBUAC && defined (WITHUSBHW_DEVICE)

//static uint_fast8_t isrts96(void)
//{
//#if WITHUSBHW && WITHUSBUAC
//	#if WITHUSBUACIN2 && WITHRTS96
//		return uacinrtsalt == UACINRTSALT_RTS96;
//	#elif WITHRTS96
//		return uacinalt == UACINALT_RTS96;
//	#else /* WITHUSBUACIN2 */
//		return 0;
//	#endif /* WITHUSBUACIN2 */
//#else /* WITHUSBHW && WITHUSBUAC */
//	return 0;
//#endif /* WITHUSBHW && WITHUSBUAC */
//}

#endif

#else

//static uint_fast8_t isrts96(void)
//{
//	return 0;
//}

#endif /*  WITHRTS96 && WITHUSBHW && WITHUSBUAC && defined (WITHUSBHW_DEVICE) */

#if WITHRTS192 && 0
// Этой функцией пользуются обработчики прерываний DMA
// обработать буфер после оцифровки - отдельный канал спектроанализатора
void save_dmabuffer32rts192(uintptr_t addr)
{
	ASSERT(addr);
	//ASSERT(addr != 0);
	voice32rts192_t * const p = CONTAINING_RECORD(addr, voice32rts192_t, u.buff);

	unsigned i;
	for (i = 0; i < DMABUFFSIZE32RTS192; i += DMABUFFSTEP32RTS192)
	{
		const int32_t * const b = (const int32_t *) & p->u.buff [i];

        //saveIQRTSxx(NULL, b [0], b [1]);
        deliveryint(& rtstargetsint, b [0], b [1]);
	}

	release_dmabuffer32rts192(addr);
}
#endif /* WITHRTS192 */


//////////////////////////////////////////
///


#if WITHUSBUAC && WITHUSBHW

/* +++ UAC OUT data save */

/* получить буфер одного из типов, которые могут использоваться для передаяи аудиоданных в компьютер по USB */
uintptr_t getfilled_dmabufferuacinX(uint_fast16_t * sizep)
{
	switch (uacinalt)
	{
	case UACINALT_NONE:
		return 0;

	case UACINALT_AUDIO48:
		* sizep = datasize_dmabufferuacin48();
		return getfilled_dmabufferuacin48();

#if ! WITHUSBUACIN2

#if WITHRTS96
	case UACINALT_RTS96:
		* sizep = datasize_dmabufferuacinrts96();
		return getfilled_dmabufferuacinrts96();
#endif /* WITHRTS192 */

#if WITHRTS192
	case UACINALT_RTS192:
		* sizep = datasize_dmabufferuacinrts192();
		return getfilled_dmabufferuacinrts192();
#endif /* WITHRTS192 */

#endif /* ! WITHUSBUACIN2 */

	default:
		PRINTF(PSTR("getfilled_dmabufferuacinX: uacinalt=%u\n"), uacinalt);
		ASSERT(0);
		return 0;
	}
}

#if WITHUSBUACIN2

/* получить буфер одного из типов, которые могут использоваться для передаяи аудиоданных в компьютер по USB */
uintptr_t getfilled_dmabufferuacinrtsX(uint_fast16_t * sizep)
{
	switch (uacinrtsalt)
	{
	case UACINRTSALT_NONE:
		return 0;

#if WITHUSBUACIN2 && WITHUSBHW

#if WITHRTS96
	case UACINRTSALT_RTS96:
		* sizep = datasize_dmabufferuacinrts96();
		return getfilled_dmabufferuacinrts96();
#endif /* WITHRTS192 */

#if WITHRTS192
	case UACINRTSALT_RTS192:
		* sizep = datasize_dmabufferuacinrts192();
		return getfilled_dmabufferuacinrts192();
#endif /* WITHRTS192 */

#endif /* WITHUSBUACIN2 && WITHUSBHW */

	default:
		PRINTF(PSTR("getfilled_dmabufferuacinrtsX: uacinrtsalt=%u\n"), uacinrtsalt);
		ASSERT(0);
		return 0;
	}
}

#endif /* WITHUSBUACIN2 */

#endif /* WITHUSBUAC */

/* предполагается что тут значения нормирования в диапазоне -1..+1 */
void deliveryfloat(deliverylist_t * RESTRICTED_POINTER list, FLOAT_t ch0, FLOAT_t ch1)
{
	PRLIST_ENTRY t;
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	for (t = list->head.Blink; t != & list->head; t = t->Blink)
	{
		subscribefloat_t * const p = CONTAINING_RECORD(t, subscribefloat_t, item);
		(p->cb)(p->ctx, ch0, ch1);
	}
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

/* предполагается что тут значения нормирования в диапазоне -1..+1 */
void deliveryfloat_buffer(deliverylist_t * RESTRICTED_POINTER list, const FLOAT_t * ch0, const FLOAT_t * ch1, unsigned n)
{
	IRQL_t oldIrql;
	PRLIST_ENTRY t;

	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	for (t = list->head.Blink; t != & list->head; t = t->Blink)
	{
		subscribefloat_t * const p = CONTAINING_RECORD(t, subscribefloat_t, item);
		unsigned i;
		for (i = 0; i < n; ++ i)
		{
			(p->cb)(p->ctx, ch0 [i], ch1 [i]);
		}
	}
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

void deliveryint(deliverylist_t * RESTRICTED_POINTER list, int_fast32_t ch0, int_fast32_t ch1)
{
	IRQL_t oldIrql;
	PRLIST_ENTRY t;

	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	for (t = list->head.Blink; t != & list->head; t = t->Blink)
	{
		subscribeint32_t * const p = CONTAINING_RECORD(t, subscribeint32_t, item);
		(p->cb)(p->ctx, ch0, ch1);
	}
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

void subscribefloat(deliverylist_t * RESTRICTED_POINTER list, subscribefloat_t * target, void * ctx, void (* pfn)(void * ctx, FLOAT_t ch0, FLOAT_t ch1))
{
	IRQL_t oldIrql;

	target->cb = pfn;
	target->ctx = ctx;
	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	InsertHeadList(& list->head, & target->item);
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

void unsubscribefloat(deliverylist_t * RESTRICTED_POINTER list, subscribefloat_t * target)
{
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	RemoveEntryList(& target->item);
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

void subscribeint32(deliverylist_t * RESTRICTED_POINTER list, subscribeint32_t * target, void * ctx, void (* pfn)(void * ctx, int_fast32_t ch0, int_fast32_t ch1))
{
	IRQL_t oldIrql;

	target->cb = pfn;
	target->ctx = ctx;
	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	InsertHeadList(& list->head, & target->item);
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

void unsubscribeint32(deliverylist_t * RESTRICTED_POINTER list, subscribeint32_t * target)
{
	IRQL_t oldIrql;

	IRQLSPIN_LOCK_YIELD(& list->listlock, & oldIrql, list->irql);
	RemoveEntryList(& target->item);
	IRQLSPIN_UNLOCK(& list->listlock, oldIrql);
}

void deliverylist_initialize(deliverylist_t * RESTRICTED_POINTER list, IRQL_t irqlv)
{
	InitializeListHead(& list->head);
	list->irql = irqlv;
	IRQLSPINLOCK_INITIALIZE(& list->listlock);
}

#endif /* WITHINTEGRATEDDSP */


#if WITHLTDCHW

// работа с видеобуферами

/* Frame buffer for display 0 */
typedef ALIGNX_BEGIN struct colmain0fb
{
	ALIGNX_BEGIN PACKEDCOLORPIP_T buff [GXSIZE(DIM_X, DIM_Y)] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = 1, nch = GXSIZE(DIM_X, DIM_Y) * sizeof (PACKEDCOLORPIP_T) };	// stub for sample slipping support
} ALIGNX_END colmain0fb_t;

typedef buffitem<colmain0fb_t> colmain0fbbuf_t;

static __NO_INIT colmain0fbbuf_t colmain0fbbuf [LCDMODE_MAIN_PAGES];
typedef blists<colmain0fbbuf_t, 0, 0, SKIPSAMPLES_NOSLIPPING> colmain0fblist_t;
static colmain0fblist_t colmain0fblist(IRQL_OVERREALTIME, "fb0", colmain0fbbuf, ARRAY_SIZE(colmain0fbbuf));

// can not be zero
uintptr_t allocate_dmabuffercolmain0fb(void) /* take free buffer Frame buffer for display 0 */
{
	colmain0fb_t * dest;
	// если нет свободного - берём из очереди готовых к отображению - он уже не нужен, будет новое изображение
	while (! colmain0fblist.get_freebuffer_raw(& dest) && ! colmain0fblist.get_readybuffer_raw(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
}

uintptr_t getfilled_dmabuffercolmain0fb(void) /* take from queue Frame buffer for display 0 */
{
	colmain0fb_t * dest;
	if (! colmain0fblist.get_readybuffer_raw(& dest))
		return 0;
	return (uintptr_t) dest->buff;
}

void release_dmabuffercolmain0fb(uintptr_t addr)  /* release Frame buffer for display 0 */
{
	ASSERT(addr);
	colmain0fb_t * const p = CONTAINING_RECORD(addr, colmain0fb_t, buff);
	colmain0fblist.release_buffer(p);
}

void save_dmabuffercolmain0fb(uintptr_t addr) /* save to queue Frame buffer for display 0 */
{
	ASSERT(addr);
	// поддерживаем один элемент в очереди готовых
	colmain0fb_t * old;
	if (colmain0fblist.get_readybuffer_raw(& old))
		colmain0fblist.release_buffer(old);
	colmain0fb_t * const p = CONTAINING_RECORD(addr, colmain0fb_t, buff);
	colmain0fblist.save_readybuffer(p);
}

int_fast32_t cachesize_dmabuffercolmain0fb(void) /* parameter for cache manipulation functions Frame buffer for display 0 */
{
	return colmain0fblist.get_cachesize();
}

int_fast32_t datasize_dmabuffercolmain0fb(void) /* parameter for DMA Frame buffer for display 0 */
{
	return colmain0fblist.get_datasize();
}

#if defined (TCONTV_PTR)

/* Frame buffer for display 1 */
typedef ALIGNX_BEGIN struct colmain1fb
{
	ALIGNX_BEGIN PACKEDTVBUFF_T buff [(TVD_SIZE * 3 + 1) / 2] ALIGNX_END;
	ALIGNX_BEGIN uint8_t pad ALIGNX_END;
	enum { ss = 1, nch = GXSIZE(DIM_X, DIM_Y) * sizeof (uint8_t) };	// stub for sample slipping support
} ALIGNX_END colmain1fb_t;

typedef buffitem<colmain1fb_t> colmain1fbbuf_t;

static __NO_INIT colmain1fbbuf_t colmain1fbbuf [LCDMODE_TVOUT_PAGES];
typedef blists<colmain1fbbuf_t, 0, 0, SKIPSAMPLES_NOSLIPPING> colmain1fblist_t;
static colmain1fblist_t colmain1fblist(IRQL_OVERREALTIME, "fb1", colmain1fbbuf, ARRAY_SIZE(colmain1fbbuf));

// can not be zero
uintptr_t allocate_dmabuffercolmain1fb(void) /* take free buffer Frame buffer for display 1 */
{
	colmain1fb_t * dest;
#if 0
	while (! colmain1fblist.get_freebufferforced(& dest))
		ASSERT(0);
	return (uintptr_t) dest->buff;
#else
	// если нет свободного - берём из очереди готовых к отображению - он уже не нужен, будет новое изображение
	while (! colmain1fblist.get_freebuffer_raw(& dest) && ! colmain1fblist.get_readybuffer_raw(& dest))
		ASSERT(0);
#endif
	return (uintptr_t) dest->buff;
}

uintptr_t getfilled_dmabuffercolmain1fb(void) /* take from queue Frame buffer for display 1 */
{
	colmain1fb_t * dest;
	if (! colmain1fblist.get_readybuffer_raw(& dest))
		return 0;
	return (uintptr_t) dest->buff;
}

void release_dmabuffercolmain1fb(uintptr_t addr)  /* release Frame buffer for display 1 */
{
	ASSERT(addr);
	colmain1fb_t * const p = CONTAINING_RECORD(addr, colmain1fb_t, buff);
	colmain1fblist.release_buffer(p);
}

void save_dmabuffercolmain1fb(uintptr_t addr) /* save to queue Frame buffer for display 1 */
{
	ASSERT(addr);
	// поддерживаем один элемент в очереди готовых
	colmain1fb_t * old;
	if (colmain1fblist.get_readybuffer_raw(& old))
		colmain1fblist.release_buffer(old);
	colmain1fb_t * const p = CONTAINING_RECORD(addr, colmain1fb_t, buff);
	colmain1fblist.save_readybuffer(p);
}

int_fast32_t cachesize_dmabuffercolmain1fb(void) /* parameter for cache manipulation functions Frame buffer for display 1 */
{
	return colmain1fblist.get_cachesize();
}

int_fast32_t datasize_dmabuffercolmain1fb(void) /* parameter for DMA Frame buffer for display 1 */
{
	return colmain1fblist.get_datasize();
}
#endif /* defined (TCONTV_PTR) */

#if WITHLTDCHWVBLANKIRQ

#if defined (TCONTV_PTR)

static uintptr_t fb1;
static uintptr_t lastset1fb;

PACKEDTVBUFF_T *
tvout_fb_draw(void)
{
	if (fb1 == 0)
	{
		fb1 = allocate_dmabuffercolmain1fb();
	}
	return (PACKEDTVBUFF_T *) fb1;
}

/* поставить на отображение этот буфер, запросить следующий */
void tvout_nextfb(void)
{
	if (fb1 != 0)
	{
	//	char s [32];
	//	local_snprintf_P(s, 32, "F=%08lX", (unsigned long) fb1);
	//	display_text(db, 0, 0, s, & dbstylev);
		dcache_clean_invalidate(fb1, cachesize_dmabuffercolmain1fb());
		save_dmabuffercolmain1fb(fb1);
	}
	fb1 = allocate_dmabuffercolmain1fb();
}

#endif	/* defined (TCONTV_PTR) */

static uintptr_t fb0;
static uintptr_t lastset0fb;

PACKEDCOLORPIP_T *
colmain_fb_draw(void)
{
	if (fb0 == 0)
	{
		fb0 = allocate_dmabuffercolmain0fb();
	}
	ASSERT(fb0);
	return (PACKEDCOLORPIP_T *) fb0;
}

/* поставить на отображение этот буфер, запросить следующий */
void colmain_nextfb(void)
{
	if (fb0 != 0)
	{
	//	char s [32];
	//	local_snprintf_P(s, 32, "F=%08lX", (unsigned long) fb0);
	//	display_text(db, 0, 0, s, & dbstylev);
#if WITHHDMITVHW && 0
		// тест с отличающимся изображением
		// дублирование буфера
		gxdrawb_t fbtfb0;
		gxdrawb_initialize(& fbtfb0, (PACKEDCOLORPIP_T *) fb0, DIM_X, DIM_Y);
		gxdrawb_t fbtvdb;
		gxdrawb_initialize(& fbtvdb, tvout_fb_draw(), TVD_WIDTH, TVD_HEIGHT);

		colpip_bitblt(
			fbtvdb.cachebase, fbtvdb.cachesize,
			& fbtvdb,
			0, 0,			/* позиция прямоугольника - получателя */
			(uintptr_t) fb0, datasize_dmabuffercolmain0fb(),
			& fbtfb0,
			0, 0, DIM_X, DIM_Y,			/* позиция прямоугольника и размеры источника */
			BITBLT_FLAG_NONE | 0*BITBLT_FLAG_CKEY, 0
			);
		// тестирование двухмониторной системы с отличающимся изображением
		colpip_fillrect(& fbtvdb, TVD_WIDTH / 4, TVD_HEIGHT / 4, TVD_WIDTH / 2, TVD_HEIGHT / 2, COLOR_RED);
		unifont_text(& fbtvdb, TVD_WIDTH / 4, TVD_HEIGHT / 4, & unifont_FreeMono24pt7b, "HDMI TEST", TEXTSIZE_AUTO, COLOR_WHITEALL);
		tvout_nextfb();
#endif /* WITHHDMITVHW */
		dcache_clean_invalidate(fb0, cachesize_dmabuffercolmain0fb());
		save_dmabuffercolmain0fb(fb0);
	}
	fb0 = allocate_dmabuffercolmain0fb();
	ASSERT(fb0);
}
/* поставить на отображение этот буфер, запросить следующий */
void colmain_nextfb_sub(void)
{
	if (fb0 != 0)
	{
	//	char s [32];
	//	local_snprintf_P(s, 32, "F=%08lX", (unsigned long) fb0);
	//	display_text(db, 0, 0, s, & dbstylev);
#if WITHHDMITVHW && 0

		// дублирование буфера
		gxdrawb_t fbtfb0;
		gxdrawb_initialize(& fbtfb0, (PACKEDCOLORPIP_T *) fb0, DIM_X, DIM_Y);
		gxdrawb_t fbtvdb;
		gxdrawb_initialize(& fbtvdb, tvout_fb_draw(), TVD_WIDTH, TVD_HEIGHT);

		colpip_bitblt(
			fbtvdb.cachebase, fbtvdb.cachesize,
			& fbtvdb,
			0, 0,			/* позиция прямоугольника - получателя */
			(uintptr_t) fb0, datasize_dmabuffercolmain0fb(),
			& fbtfb0,
			0, 0, DIM_X, DIM_Y,	/* позиция прямоугольника и размеры источника */
			BITBLT_FLAG_NONE | 0*BITBLT_FLAG_CKEY, 0
			);
		tvout_nextfb();
#endif /* WITHHDMITVHW */
//		dcache_clean_invalidate(fb0, cachesize_dmabuffercolmain0fb());
//		save_dmabuffercolmain0fb(fb0);
	}
	else
	{
		fb0 = allocate_dmabuffercolmain0fb();
		ASSERT(fb0);
	}
}

// Update framebuffer if needed
void hardware_ltdc_vblank(int rtmixid)
{
	switch (rtmixid)
	{
#if defined (RTMIXIDLCD)
	case RTMIXIDLCD:
		/* main display */
		{
			const uintptr_t fb = getfilled_dmabuffercolmain0fb();
			if (fb != 0)
			{
				hardware_ltdc_main_set_no_vsync(rtmixid, fb);
				if (lastset0fb != 0)
				{
					release_dmabuffercolmain0fb(lastset0fb);
				}
				lastset0fb = fb;
			}
		}
		break;
#endif
#if defined (RTMIXIDTV)
	case RTMIXIDTV:
		/* TVOUT / HDMI display */
		{
			const uintptr_t fb = getfilled_dmabuffercolmain1fb();
			if (fb != 0)
			{
				hardware_ltdc_main_set_no_vsync(rtmixid, fb);
				if (lastset1fb != 0)
				{
					release_dmabuffercolmain1fb(lastset1fb);
				}
				lastset1fb = fb;
			}
		}
		break;
#endif
	}
}

#else /* WITHLTDCHWVBLANKIRQ */

static uint_fast8_t drawframe;

PACKEDCOLORPIP_T *
colmain_fb_draw(void)
{
	return colmain0fbbuf [drawframe].v.buff;
}

/* поставить на отображение этот буфер, запросить следующий */
void colmain_nextfb(void)
{
	const uintptr_t fb0 = (uintptr_t) colmain_fb_draw();
	dcache_clean_invalidate(fb0, cachesize_dmabuffercolmain0fb());

#if defined(RTMIXIDTV)
#if 0
	// тест с отличающимся изображением
	{
		const uintptr_t fb1 = (uintptr_t) tvout_fb_draw();
		// дублирование буфера
		gxdrawb_t fbtfb0;
		gxdrawb_initialize(& fbtfb0, (PACKEDCOLORPIP_T *) fb0, DIM_X, DIM_Y);
		gxdrawb_t fbtvdb;
		gxdrawb_initialize(& fbtvdb, (PACKEDCOLORPIP_T *) fb1, TVD_WIDTH, TVD_HEIGHT);

		colpip_bitblt(
			fbtvdb.cachebase, fbtvdb.cachesize,
			& fbtvdb,
			0, 0,			/* позиция прямоугольника - получателя */
			(uintptr_t) fb0, datasize_dmabuffercolmain0fb(),
			& fbtfb0,
			0, 0, DIM_X, DIM_Y,			/* позиция прямоугольника и размеры источника */
			BITBLT_FLAG_NONE | 0*BITBLT_FLAG_CKEY, 0
			);
		// тестирование двухмониторной системы с отличающимся изображением
		colpip_fillrect(& fbtvdb, TVD_WIDTH / 4, TVD_HEIGHT / 4, TVD_WIDTH / 2, TVD_HEIGHT / 2, COLOR_RED);
		unifont_text(& fbtvdb, TVD_WIDTH / 4, TVD_HEIGHT / 4, & unifont_FreeMono24pt7b, "HDMI TEST", TEXTSIZE_AUTO, COLOR_WHITEALL);
		tvout_nextfb();
	}
#else
	hardware_ltdc_main_set(RTMIXIDTV, fb0);
#endif
#endif /* WITHHDMITVHW */
#if defined(RTMIXIDLCD)
	hardware_ltdc_main_set(RTMIXIDLCD, fb0);
#endif /* RTMIXIDLCD */

	drawframe = (drawframe + 1) % LCDMODE_MAIN_PAGES;	// переключиться на использование для DRAW следующего фреймбуфера
}

#if defined (TCONTV_PTR)

static uint_fast8_t drawtvframe;

PACKEDTVBUFF_T *
tvout_fb_draw(void)
{
	return (PACKEDTVBUFF_T *) colmain1fbbuf [drawtvframe].v.buff;
}

/* поставить на отображение этот буфер, запросить следующий */
void tvout_nextfb(void)
{
	const uintptr_t frame = (uintptr_t) tvout_fb_draw();
	dcache_clean_invalidate(frame, cachesize_dmabuffercolmain1fb());
	hardware_ltdc_main_set(RTMIXIDTV, frame);
	drawtvframe = (drawtvframe + 1) % LCDMODE_TVOUT_PAGES;	// переключиться на использование для DRAW следующего фреймбуфера
}

#endif	/* defined (TCONTV_PTR) */

#endif /* WITHLTDCHWVBLANKIRQ */

// Вспомогательная функция - для систем где видеоконтроллер работает со своим массивом видеобуферов
// получить индекс видеобуфера по его адресу
uint_fast8_t colmain_getindexbyaddr(uintptr_t addr)
{
	uint_fast8_t i;
	for (i = 0; i < LCDMODE_MAIN_PAGES; ++ i)
	{
		if ((uintptr_t) colmain0fbbuf [i].v.buff == addr)
			return i;
	}
	ASSERT(0);
	return 0;
}

// Вспомогательная функция - для систем где видеоконтроллер работает со своим массивом видеобуферов
// получение массива планирующихся для работы framebuffers
void colmain_fb_list(uintptr_t * frames)
{
	unsigned i;
	for (i = 0; i < LCDMODE_MAIN_PAGES; ++ i)
	{
		frames [i] = (uintptr_t) colmain0fbbuf [i].v.buff;
	}
}

#else /* WITHLTDCHW */

/* поставить на отображение этот буфер, запросить следующий */
// dummy function
void colmain_nextfb(void)
{
}

// буфер для построения изображения
// dummy function
PACKEDCOLORPIP_T * colmain_fb_draw(void)
{
	return NULL;
}

// заполнение прямоугольной области в видеобуфере
// dummy function
void colpip_fillrect(
	PACKEDCOLORPIP_T * dst,
	uint_fast16_t dx,	// ширина буфера
	uint_fast16_t dy,	// высота буфера
	uint_fast16_t x,	// начальная координата
	uint_fast16_t y,	// начальная координата
	uint_fast16_t w,	// ширниа
	uint_fast16_t h,	// высота
	COLORPIP_T color	// цвет
	)
{
}

#endif /* WITHLTDCHW */

#if WITHBUFFERSDEBUG

void buffers_diagnostics(void)
{
#if WITHUSEUSBBT
	btout44p1k.debug();
	btout32k.debug();
	btout16k.debug();
	btout8k.debug();
#endif
#if WITHUSBHW && defined (WITHUSBHW_HOST)
	usbhostin48.debug();
	usbhostout48.debug();
#endif
#if WITHINTEGRATEDDSP
#if 0
	//denoise16list.debug();
#if defined CODEC1_TYPE
	codec16rx.debug();
	codec16tx.debug();
#endif
	moni16.debug();
	voice32tx.debug();
	voice32rx.debug();
#endif
#if 0
	// USB
#if WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE) && 1
	// OUT pipes
	uacout48.debug();
#endif
#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE) && 1
	// IN pipes
#if WITHRTS192
	uacinrts192.debug();
#endif
#if WITHRTS96 && 0
	uacinrts96.debug();
#endif
	uacin48.debug();
#endif
#endif
#if WITHHDMITVHW && 1
	hdmi48tx.debug();
#endif /* WITHHDMITVHW */
	//message8.debug();

#if WITHLTDCHW && 0
	colmain0fblist.debugslow();
#if defined (TCONTV_PTR)
	colmain1fblist.debugslow();
#endif /* defined (TCONTV_PTR) */
#endif /* WITHLTDCHW */

	PRINTF("\n");
#endif /* WITHINTEGRATEDDSP */
}

#if WITHLTDCHW
#endif /* WITHLTDCHW */

/* вызывается из обработчика таймерного прерывания */
static void buffers_spool(void * ctx)
{
#if WITHUSEUSBBT
	btout44p1k.spool100ms();
	btout32k.spool100ms();
	btout16k.spool100ms();
	btout8k.spool100ms();
#endif

#if WITHUSBHW && defined (WITHUSBHW_HOST)
	usbhostin48.spool100ms();
	usbhostout48.spool100ms();
#endif
#if WITHINTEGRATEDDSP
	// internal sources/targets
	denoise16list.spool100ms();
#if defined CODEC1_TYPE
	codec16rx.spool100ms();
	codec16tx.spool100ms();
#endif
	moni16.spool100ms();
	voice32tx.spool100ms();
	voice32rx.spool100ms();
	// USB
#if WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE)
	uacout48.spool100ms();
#endif
#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE)
#if WITHRTS192
	uacinrts192.spool100ms();
#endif
#if WITHRTS96
	uacinrts96.spool100ms();
#endif
#endif
#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE)
	uacin48.spool100ms();
#endif /* WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE) */
#if WITHHDMITVHW
	hdmi48tx.spool100ms();
#endif /* WITHHDMITVHW */
#endif /* WITHINTEGRATEDDSP */
	//message8.spool100ms();

#if WITHLTDCHW
	colmain0fblist.spool100ms();
#if defined (TCONTV_PTR)
	colmain1fblist.spool100ms();
#endif /* defined (TCONTV_PTR) */
#endif /* WITHLTDCHW */
}

#else /* WITHBUFFERSDEBUG */

void buffers_diagnostics(void)
{
}

#endif /* WITHBUFFERSDEBUG */


//////////////////////////////////////////

// Адаптер - преобразователь формата из внешнего по отношению к DSP блоку формата.
// Внешние форматы - целочисленные - в основном определяются типами зранящимися в DMA буфере данными.
// Внутренний формат - FLOAT_t в диапазоне -1 .. +1

void adpt_initialize(
	adapter_t * adp,
	int leftbit,	// Номер бита слева от знакового во внешнем формате в значащих разрядах
	int rightspace,	// количество незанятых битов справа.
	const char * name
	)
{
	const int signpos = leftbit - 1;
	const FLOAT_t outfence = db2ratio(- (FLOAT_t) 0.03);
	/* Форматы с павающей точкой обеспечивают точное представление степеней двойки */
	adp->inputK = LDEXPF(1, - signpos);
	adp->outputK = LDEXPF(1, signpos) * outfence;
	adp->outputKexact = LDEXPF(1, signpos);
	adp->rightspace = rightspace;
	adp->leftbit = leftbit;
	adp->lshift32 = 32 - leftbit - rightspace;
	adp->rshift32 = 32 - leftbit;
	//PRINTF("adpt_initialize: leftbit=%d, rightspace=%d, lshift32=%d, rshift32=%d\n", leftbit, rightspace, adp->lshift32, adp->rshift32);
	adp->name = name;
}

// Преобразование значения целочисленного типа во внутреннее представление.
FLOAT_t adpt_input(const adapter_t * adp, int32_t v)
{
	return (FLOAT_t) ((v << adp->lshift32) >> adp->rshift32) * adp->inputK;
}

// Преобразование во внешнее (целочисленное) представление.
int32_t adpt_output(const adapter_t * adp, FLOAT_t v)
{
	v = FMINF(FMAXF(v, - 1), + 1);	// ограничить
	return (int32_t) (adp->outputK * v) << adp->rightspace;
}

// точное преобразование во внешнее представление.
int32_t adpt_outputexact(const adapter_t * adp, FLOAT_t v)
{
	v = FMINF(FMAXF(v, - 1), + 1);	// ограничить
	return (int32_t) (adp->outputKexact * v) << adp->rightspace;
}

// точное преобразование между внешними целочисленными представлениями.
void transform_initialize(
	transform_t * tfm,
	const adapter_t * informat,
	const adapter_t * outformat
	)
{
	const int inwidth = informat->leftbit + informat->rightspace;
	const int outwidth = outformat->leftbit + outformat->rightspace;
	tfm->lshift32 = 32 - inwidth;
	tfm->rshift32 = 32 - outwidth;
	tfm->lshift64 = 64 - inwidth;
	tfm->rshift64 = 64 - outwidth;
}

// точное преобразование между внешними целочисленными представлениями.
// Знаковое число 32 бит
int32_t transform_do32(
	const transform_t * tfm,
	int32_t v
	)
{
	return (v << tfm->lshift32) >> tfm->rshift32;
}

// точное преобразование между внешними целочисленными представлениями.
// Знаковое число 64 бит
int64_t transform_do64(
	const transform_t * tfm,
	int64_t v
	)
{
	return (v << tfm->lshift64) >> tfm->rshift64;
}

void buffers_start(void)
{
#if WITHINTEGRATEDDSP

#if WITHRTOS && 1
	#warning rx process in thread
	static __NO_INIT __ALIGNED(DCACHEROWSIZE) uint8_t procthread [16 * 1024 * 1024];
	VERIFY(thread_create_user(buffprocess_thread, NULL, procthread, sizeof procthread, TTASK_AFFINITY_AUDIOPROC, "buffprocess_thread"));

#else



	{
		#warning rx process in spool
		enum { TXSPOOLCORE = HARDWARE_NCORES - 1 };
		PRINTF("buffers_start: rx process in spool, TXSPOOLCORE=%d\n", (int) TXSPOOLCORE);
		static dpcobj_t dpc;
		dpcobj_initialize(& dpc, dsphftrxproc_spool_user, NULL, "dsphftrxproc_spool_dpc");
		board_dpc_addentry(& dpc, TXSPOOLCORE);
	}

#endif /* ! TXSPOOLCOND */

#endif /* WITHINTEGRATEDDSP */
}
// инициализация системы буферов
void buffers_initialize(void)
{

#if WITHBUFFERSDEBUG
	static ticker_t buffticker;
	ticker_initialize(& buffticker, DBG_PERIOD, buffers_spool, NULL, "buffticker");
	ticker_add(& buffticker);
#endif /* WITHBUFFERSDEBUG */


#if defined CODEC1_TYPE
	/* Аудиокодек */
	adpt_initialize(& afcodecrx, WITHADAPTERCODEC1WIDTH, WITHADAPTERCODEC1SHIFT, "afcodecrx");
	adpt_initialize(& afcodectx, WITHADAPTERCODEC1WIDTH, WITHADAPTERCODEC1SHIFT, "afcodectx");
#endif /* defined CODEC1_TYPE */

	adpt_initialize(& adhdmi48tx, WITHADAPTERHDMIWIDTH, WITHADAPTERHDMISHIFT, "hdmi48tx");

#if defined CODEC2_TYPE
	/* IF codec / FPGA */
	adpt_initialize(& ifcodecrx, WITHADAPTERIFADCWIDTH, WITHADAPTERIFADCSHIFT, "ifcodecrx");
	adpt_initialize(& ifcodectx, WITHADAPTERIFDACWIDTH, WITHADAPTERIFDACSHIFT, "ifcodectx");
#endif /* defined CODEC2_TYPE */

#if WITHUSEAUDIOREC
	/* SD CARD */
	adpt_initialize(& sdcardio, audiorec_getwidth(), 0, "sdcardio");
#endif /* WITHUSEAUDIOREC */

#if WITHRTS96 && WITHINTEGRATEDDSP
	/* канал квадратур USB AUDIO */
	adpt_initialize(& ifspectrumin96, WITHADAPTERRTS96_WIDTH, WITHADAPTERRTS96_SHIFT, "ifspectrumin96");
	adpt_initialize(& rts96in, UACIN_RTS96_SAMPLEBYTES * 8, 0, "rts96in");
	transform_initialize(& if2rts96out, & ifspectrumin96, & rts96in);
#endif /* WITHRTS96 */
#if WITHRTS192 && WITHINTEGRATEDDSP
	/* канал квадратур USB AUDIO */
	adpt_initialize(& ifspectrumin192, WITHADAPTERRTS192_WIDTH, WITHADAPTERRTS192_SHIFT, "ifspectrumin192");
	adpt_initialize(& rts192in, UACIN_RTS192_SAMPLEBYTES * 8, 0, "rts192in");
	transform_initialize(& if2rts192out, & ifspectrumin192, & rts192in);
#endif /* WITHRTS192 */

#if WITHVITA49RX
	/* VITA 49.0-2015 streaming source support */
	adpt_initialize(& vita49rx, zzzUACIN_RTS192_SAMPLEBYTES * 8, 0, "vita49rx");
	transform_initialize(& rts96tovita49, & ifspectrumin96, & vita49rx);
#endif /* WITHVITA49RX */
#if WITHVITA49TX
	/* VITA 49.0-2015 streaming sink support */
	adapter_t vita49tx;	/* канал приёма из потока vita-49 для пердачи в эфир */
	adpt_initialize(& vita49tx, zzzUACIN_RTS192_SAMPLEBYTES * 8, 0, "vita49tx");
	transform_initialize(& vita49torts96, & vita49rx, & ifspectrumin96);
#endif /* WITHVITA49TX */

#if WITHINTEGRATEDDSP

	deliverylist_initialize(& rtstargetsint, IRQL_REALTIME);
	deliverylist_initialize(& speexoutfloat, IRQL_REALTIME);
	deliverylist_initialize(& afdemodoutfloat, IRQL_REALTIME);
	deliverylist_initialize(& speexinfloat, IRQL_REALTIME);


#if WITHSKIPUSERMODE

	// Обход user mode шумоподавителя
	static subscribefloat_t afsample16register;
	subscribefloat(& afdemodoutfloat, & afsample16register, NULL, savesampleout16stereo_float);

#else /* WITHSKIPUSERMODE */

	static subscribefloat_t afsample16register;
	static subscribefloat_t afsample16registertospeex;

#if defined CODEC1_TYPE
	subscribefloat(& speexoutfloat, & afsample16register, NULL, savesampleout16stereo_float);
#endif /* defined CODEC1_TYPE */
	subscribefloat(& afdemodoutfloat, & afsample16registertospeex, NULL, savesampleout16tospeex);

#endif /* WITHSKIPUSERMODE */

//	ASSERT((DMABUFFSIZE_UACIN % HARDWARE_RTSDMABYTES) == 0);
//	ASSERT((DMABUFFSIZE32RTS192 % HARDWARE_RTSDMABYTES) == 0);
//	ASSERT((DMABUFFSIZE96RTS % HARDWARE_RTSDMABYTES) == 0);

#if WITHRTS192 && WITHUSBUACIN && WITHUSBHW && defined (WITHUSBHW_DEVICE)

	subscribeint32(& rtstargetsint, & uacinrtssubscribe, NULL, savesampleout192stereo);

#elif WITHRTS96 && WITHUSBUACIN && WITHUSBHW && defined (WITHUSBHW_DEVICE)

	subscribeint32(& rtstargetsint, & uacinrtssubscribe, NULL, savesampleout96stereo);

#endif /* WITHRTS192 */

#if WITHRESAMPLERS

	#define BTAUDIO_LPF_STAGES 3
	iir_filter_t f0_in;		/* in: Канал из трансивера в BT. фильтрация на входной стороне */
	iir_filter_t f0_out;	/* out: Канал из BT в трансивер. Фильтрация на стороне 48k */
	const FLOAT_t fcoeff = (FLOAT_t) 0.9;
	const FLOAT_t dspsamplerate = dsp_get_sampleraterx();	// 48 kHz
	{
		const FLOAT_t btsamplerate = 44100;
		static FLOAT_t coeffs [BIQUAD_COEFF_IN_STAGE * BTAUDIO_LPF_STAGES];
		// 44.1 kHz -> 48 kHz
		static FLOAT_t stateout [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		// 48 kHz -> 44.1 kHz kHz
		static FLOAT_t statein [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		biquad_create(& f0_in, BTAUDIO_LPF_STAGES);
		biquad_create(& f0_out, BTAUDIO_LPF_STAGES);
		biquad_init_lowpass(& f0_in, btsamplerate, btsamplerate / 2 * fcoeff);
		biquad_init_lowpass(& f0_out, dspsamplerate, btsamplerate / 2 * fcoeff);
		fill_biquad_coeffs(& f0_in, coeffs);
		fill_biquad_coeffs(& f0_out, coeffs);

		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltout44p1k, BTAUDIO_LPF_STAGES, coeffs, stateout);
		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltin44p1k, BTAUDIO_LPF_STAGES, coeffs, statein);
	}

	{
		const FLOAT_t btsamplerate = 32000;
		static FLOAT_t coeffs [BIQUAD_COEFF_IN_STAGE * BTAUDIO_LPF_STAGES];
		// 32 kHz -> 48 kHz
		static FLOAT_t stateout [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		// 48 kHz -> 32 kHz kHz
		static FLOAT_t statein [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		biquad_create(& f0_in, BTAUDIO_LPF_STAGES);
		biquad_create(& f0_out, BTAUDIO_LPF_STAGES);
		biquad_init_lowpass(& f0_in, btsamplerate, btsamplerate / 2 * fcoeff);
		biquad_init_lowpass(& f0_out, dspsamplerate, btsamplerate / 2 * fcoeff);
		fill_biquad_coeffs(& f0_in, coeffs);
		fill_biquad_coeffs(& f0_out, coeffs);

		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltout32k, BTAUDIO_LPF_STAGES, coeffs, stateout);
		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltin32k, BTAUDIO_LPF_STAGES, coeffs, statein);
	}

	{
		const FLOAT_t btsamplerate = 16000;
		static FLOAT_t coeffs [BIQUAD_COEFF_IN_STAGE * BTAUDIO_LPF_STAGES];
		// 16 kHz -> 48 kHz
		static FLOAT_t stateout [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		// 48 kHz -> 16 kHz kHz
		static FLOAT_t statein [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		biquad_create(& f0_in, BTAUDIO_LPF_STAGES);
		biquad_create(& f0_out, BTAUDIO_LPF_STAGES);
		biquad_init_lowpass(& f0_in, btsamplerate, btsamplerate / 2 * fcoeff);
		biquad_init_lowpass(& f0_out, dspsamplerate, btsamplerate / 2 * fcoeff);
		fill_biquad_coeffs(& f0_in, coeffs);
		fill_biquad_coeffs(& f0_out, coeffs);

		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltout16k, BTAUDIO_LPF_STAGES, coeffs, stateout);
		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltin16k, BTAUDIO_LPF_STAGES, coeffs, statein);
	}

	{
		const FLOAT_t btsamplerate = 8000;
		static FLOAT_t coeffs [BIQUAD_COEFF_IN_STAGE * BTAUDIO_LPF_STAGES];
		// 8 kHz -> 48 kHz
		static FLOAT_t stateout [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		// 48 kHz -> 8 kHz kHz
		static FLOAT_t statein [2 * 4 * BTAUDIO_LPF_STAGES];	// stereo, state buffer and size is always 4 * numStages
		biquad_create(& f0_in, BTAUDIO_LPF_STAGES);
		biquad_create(& f0_out, BTAUDIO_LPF_STAGES);
		biquad_init_lowpass(& f0_in, btsamplerate, btsamplerate / 2 * fcoeff);
		biquad_init_lowpass(& f0_out, dspsamplerate, btsamplerate / 2 * fcoeff);
		fill_biquad_coeffs(& f0_in, coeffs);
		fill_biquad_coeffs(& f0_out, coeffs);

		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltout8k, BTAUDIO_LPF_STAGES, coeffs, stateout);
		ARM_MORPH(arm_biquad_cascade_stereo_df2T_init)(& fltin8k2ch, BTAUDIO_LPF_STAGES, coeffs, statein);
		ARM_MORPH(arm_biquad_cascade_df2T_init)(& fltin8k, BTAUDIO_LPF_STAGES, coeffs, statein);
	}

#endif /* WITHUSEUSBBT */

#endif /* WITHINTEGRATEDDSP */
}

void
buffers_set_uacinalt(uint_fast8_t v, uint_fast8_t ep)	/* выбор альтернативной конфигурации для UAC IN interface */
{
#if WITHUSBHW && WITHUSBUAC && WITHINTEGRATEDDSP
	//PRINTF(PSTR("buffers_set_uacinalt: v=%d\n"), (int) v);
	uacinalt = v;
#endif /* WITHINTEGRATEDDSP */
}

void
buffers_set_uacinrtsalt(uint_fast8_t v, uint_fast8_t ep)	/* выбор альтернативной конфигурации для UAC IN interface */
{
#if WITHUSBHW && WITHUSBUAC && WITHINTEGRATEDDSP
	//PRINTF(PSTR("buffers_set_uacinrtsalt: v=%d\n"), (int) v);
	uacinrtsalt = v;
#endif /* WITHINTEGRATEDDSP */
}

uint_fast8_t buffers_get_uacoutactive(void)
{
#if WITHUSBHW && WITHUSBUAC && WITHINTEGRATEDDSP
	return uacoutalt != UACOUTALT_NONE;
#else /* WITHINTEGRATEDDSP */
	return 0;
#endif /* WITHINTEGRATEDDSP */
}

void
buffers_set_uacoutalt(uint_fast8_t v, uint_fast8_t ep)	/* выбор альтернативной конфигурации для UAC OUT interface */
{
#if WITHUSBHW && WITHUSBUAC && WITHINTEGRATEDDSP
	//PRINTF(PSTR("buffers_set_uacoutalt: v=%d\n"), (int) v);
	uacoutalt = v;
#endif /* WITHINTEGRATEDDSP */
}

void buffers_set_usbhostinalt(uint_fast8_t v, uint_fast8_t ep_no)
{
	(void) ep_no;
#if WITHUSBHW && defined (WITHUSBHW_HOST) && WITHINTEGRATEDDSP
	PRINTF("buffers_set_usbhostinalt: state=%d, ep=0x%02X\n", v, ep_no);
	usbhostinalt = v;
#else
	(void) v;
#endif
}

void buffers_set_usbhostoutalt(uint_fast8_t v, uint_fast8_t ep_no)
{
	(void) ep_no;
#if WITHUSBHW && defined (WITHUSBHW_HOST) && WITHINTEGRATEDDSP
	PRINTF("buffers_set_usbhostoutalt: state=%d, ep=0x%02X\n", v, ep_no);
	usbhostoutalt = v;
#else
	(void) v;
#endif
}

#if WITHINTEGRATEDDSP

const buf_vtable_t dmabuffer32rx_vtable =
{
	allocate_dmabuffer32rx,
	getfilled_dmabuffer32rx,
	release_dmabuffer32rx,
	save_dmabuffer32rx,
	cachesize_dmabuffer32rx,
	datasize_dmabuffer32rx,
	voice32rx_t::ss,
	"dmabuffer32rx_vtable"
};

const buf_vtable_t dmabuffer32tx_vtable =
{
	allocate_dmabuffer32tx,
	getfilled_dmabuffer32tx,
	release_dmabuffer32tx,
	save_dmabuffer32tx,
	cachesize_dmabuffer32tx,
	datasize_dmabuffer32tx,
	voice32tx_t::ss,
	"dmabuffer32tx_vtable"
};

#if 0
const buf_vtable_t dmabuffer32tx_sub_vtable =
{
	allocate_dmabuffer32tx_sub,
	getfilled_dmabuffer32tx_sub,
	release_dmabuffer32tx_sub,
	save_dmabuffer32tx_sub,
	cachesize_dmabuffer32tx_sub,
	datasize_dmabuffer32tx_sub,
	voice32tx_t::ss,
	"dmabuffer32tx_sub_vtable"
};
#endif


#endif

