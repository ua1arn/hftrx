/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "board.h"

#include "audio.h"
#include "buffers.h"

#include "formats.h"	// for debug prints
#include "gpio.h"
#include "clocks.h"

typedef struct codechw
{
	void (* initialize_rx)(void);	/* инициализация периферии процессора для приёма данных от кодека */
	void (* initialize_tx)(void);	/* инициализация периферии процессора для передачи данных в кодек */
	void (* initializedma_rx)(const buf_vtable_t * vtbl);	/* инициализация DMA процессора для приёма данных от кодека */
	void (* initializedma_tx)(const buf_vtable_t * vtbl);	/* инициализация DMA процессора для передачи данных в кодек */
	void (* enable_rx)(uint_fast8_t state);	/* разрешение приёма данных от кодека */
	void (* enable_tx)(uint_fast8_t state);	/* разрешение передачи данных в кодек */
	const buf_vtable_t * vtbl_rx;
	const buf_vtable_t * vtbl_tx;
	const char * label;
} codechw_t;

static void hardware_dummy_dma_initialize(const buf_vtable_t * vtbl)
{

}
static void hardware_dummy_initialize(void)
{

}

static void hardware_dummy_enable(uint_fast8_t state)
{

}

#if CPUSTYLE_A733
#define DMAC DMA0
#define DMAC_NS_IRQn DMA0_CPUX_NS_IRQn
#endif

#ifndef HARDWARE_I2S0HW_USEDMA
	#define HARDWARE_I2S0HW_USEDMA 1
#endif /* HARDWARE_I2S0HW_USEDMA */
#ifndef HARDWARE_I2S1HW_USEDMA
	#define HARDWARE_I2S1HW_USEDMA 1
#endif /* HARDWARE_I2S1HW_USEDMA */
#ifndef HARDWARE_I2S2HW_USEDMA
	#define HARDWARE_I2S2HW_USEDMA 1
#endif /* HARDWARE_I2S2HW_USEDMA */
#ifndef HARDWARE_I2S3HW_USEDMA
	#define HARDWARE_I2S3HW_USEDMA 1
#endif /* HARDWARE_I2S3HW_USEDMA */


static const buf_vtable_t dummy_vtable =
{
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
};

#if WITHINTEGRATEDDSP

static const buf_vtable_t dmabuffer16rx_vtable =
{
	allocate_dmabuffer16rx,
	getfilled_dmabuffer16rx,
	release_dmabuffer16rx,
	save_dmabuffer16rx,
	cachesize_dmabuffer16rx,
	datasize_dmabuffer16rx,
};

static const buf_vtable_t dmabuffer16tx_vtable =
{
	allocate_dmabuffer16tx,
	getfilled_dmabuffer16tx,
	release_dmabuffer16tx,
	save_dmabuffer16tx,
	cachesize_dmabuffer16tx,
	datasize_dmabuffer16tx,
};

static const buf_vtable_t dmabufferhdmi48tx_vtable =
{
	allocate_dmabufferhdmi48tx,
	getfilled_dmabufferhdmi48tx,
	release_dmabufferhdmi48tx,
	save_dmabufferhdmi48tx,
	cachesize_dmabufferhdmi48tx,
	datasize_dmabufferhdmi48tx,
};

static const buf_vtable_t dmabuffer16rx8k_vtable =
{
	allocate_dmabuffer16rx8k,
	getfilled_dmabuffer16rx8k,
	release_dmabuffer16rx8k,
	save_dmabuffer16rx8k,
	cachesize_dmabuffer16rx8k,
	datasize_dmabuffer16rx8k,
};

static const buf_vtable_t dmabuffer16tx8k_vtable =
{
	allocate_dmabuffer16tx8k,
	getfilled_dmabuffer16tx8k,
	release_dmabuffer16tx8k,
	save_dmabuffer16tx8k,
	cachesize_dmabuffer16tx8k,
	datasize_dmabuffer16tx8k,
};

static const buf_vtable_t dmabuffer32rx_vtable =
{
	allocate_dmabuffer32rx,
	getfilled_dmabuffer32rx,
	release_dmabuffer32rx,
	save_dmabuffer32rx,
	cachesize_dmabuffer32rx,
	datasize_dmabuffer32rx,
};

static const buf_vtable_t dmabuffer32tx_vtable =
{
	allocate_dmabuffer32tx,
	getfilled_dmabuffer32tx,
	release_dmabuffer32tx,
	save_dmabuffer32tx,
	cachesize_dmabuffer32tx,
	datasize_dmabuffer32tx,
};

static const buf_vtable_t dmabuffer32tx_sub_vtable =
{
	allocate_dmabuffer32tx_sub,
	getfilled_dmabuffer32tx_sub,
	release_dmabuffer32tx_sub,
	save_dmabuffer32tx_sub,
	cachesize_dmabuffer32tx_sub,
	datasize_dmabuffer32tx_sub,
};

static const buf_vtable_t dmabufferuacout48_vtable =
{
	allocate_dmabufferuacout48,
	getfilled_dmabufferuacout48,
	release_dmabufferuacout48,
	save_dmabufferuacout48,
	cachesize_dmabufferuacout48,
	datasize_dmabufferuacout48,
};

static const buf_vtable_t dmabufferuacin48_vtable =
{
	allocate_dmabufferuacin48,
	getfilled_dmabufferuacin48,
	release_dmabufferuacin48,
	save_dmabufferuacin48,
	cachesize_dmabufferuacin48,
	datasize_dmabufferuacin48,
};

static const buf_vtable_t dmabufferuacinrts96_vtable =
{
	allocate_dmabufferuacinrts96,
	getfilled_dmabufferuacinrts96,
	release_dmabufferuacinrts96,
	save_dmabufferuacinrts96,
	cachesize_dmabufferuacinrts96,
	datasize_dmabufferuacinrts96,
};

static const buf_vtable_t dmabufferuacinrts192_vtable =
{
	allocate_dmabufferuacinrts192,
	getfilled_dmabufferuacinrts192,
	release_dmabufferuacinrts192,
	save_dmabufferuacinrts192,
	cachesize_dmabufferuacinrts192,
	datasize_dmabufferuacinrts192,
};

//static const buf_vtable_t dmabuffer32rts192_vtable =
//{
//	allocate_dmabuffer32rts192,
//	getfilled_dmabuffer32rts192,
//	release_dmabuffer32rts192,
//	save_dmabuffer32rts192,
//	cachesize_dmabuffer32rts192,
//	datasize_dmabuffer32rts192,
//};


// This memory will now be read via DMA
static uintptr_t
dma_invalidate(const buf_vtable_t * vtbl, uintptr_t addr)
{
	const int_fast32_t sz = vtbl->cachesize();
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((sz % DCACHEROWSIZE) == 0);
	dcache_invalidate(addr, sz);
	return addr;
}

// This memory will now be written somewhere via DMA
// Content will not be needed afterwards
static uintptr_t
dma_flush(const buf_vtable_t * vtbl, uintptr_t addr)
{
	const int_fast32_t sz = vtbl->cachesize();
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((sz % DCACHEROWSIZE) == 0);
	dcache_clean_invalidate(addr, sz);
	return addr;
}

// Сейчас в эту память будем читать по DMA
static uintptr_t 
dma_invalidate16rx(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer16rx() % DCACHEROWSIZE) == 0);
	dcache_invalidate(addr, cachesize_dmabuffer16rx());
	return addr;
}

// Сейчас эта память будет записываться по DMA куда-то
// Потом содержимое не требуется
static uintptr_t
dma_flush16tx(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer16tx() % DCACHEROWSIZE) == 0);
	dcache_clean_invalidate(addr, cachesize_dmabuffer16tx());
	return addr;
}

// Сейчас эта память будет записываться по DMA куда-то
// Потом содержимое не требуется
static uintptr_t
dma_flushhdmi48tx(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabufferhdmi48tx() % DCACHEROWSIZE) == 0);
	dcache_clean_invalidate(addr, cachesize_dmabufferhdmi48tx());
	return addr;
}

// Сейчас в эту память будем читать по DMA
static uintptr_t
dma_invalidate16rx8k(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer16rx8k() % DCACHEROWSIZE) == 0);
	dcache_invalidate(addr, cachesize_dmabuffer16rx8k());
	return addr;
}

// Сейчас эта память будет записываться по DMA куда-то
// Потом содержимое не требуется
static uintptr_t
dma_flush16tx8k(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer16tx8k() % DCACHEROWSIZE) == 0);
	dcache_clean_invalidate(addr, cachesize_dmabuffer16tx8k());
	return addr;
}

// Сейчас в эту память будем читать по DMA
static uintptr_t
dma_invalidate32rts192(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabufferuacinrts192() % DCACHEROWSIZE) == 0);
	dcache_invalidate(addr,  cachesize_dmabuffer32rts192());
	return addr;
}

// Сейчас в эту память будем читать по DMA
uintptr_t
dma_invalidate32rx(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer32rx() % DCACHEROWSIZE) == 0);
	dcache_invalidate(addr, cachesize_dmabuffer32rx());
	return addr;
}

// Сейчас эта память будет записываться по DMA куда-то
// Потом содержимое не требуется
static uintptr_t dma_flush32tx(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer32tx() % DCACHEROWSIZE) == 0);
	dcache_clean_invalidate(addr, cachesize_dmabuffer32tx());
	return addr;
}

// Сейчас эта память будет записываться по DMA куда-то
// Потом содержимое не требуется
static uintptr_t dma_flush32tx_sub(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabuffer32tx_sub() % DCACHEROWSIZE) == 0);
	dcache_clean_invalidate(addr, cachesize_dmabuffer32tx_sub());
	return addr;
}

#if CPUSTYLE_STM32F || CPUSTYLE_STM32MP1

/* DMA word length parameter */
#define FPGAIF_DMA_SxCR_xSIZE		0x02u	// 10: word (32-bit)
#define FPGARTS_DMA_SxCR_xSIZE		0x02uL	// 10: word (32-bit)

#if CODEC1_FRAMEBITS == 32
	#define CODEC1_DMA_SxCR_xSIZE		0x01u	// 01: half-word (16-bit)

#else /*  CODEC1_FRAMEBITS == 64 */
	// 2*32, 2*24
	#define CODEC1_DMA_SxCR_xSIZE		0x02u	// 10: word (32-bit)

#endif /*  CODEC1_FRAMEBITS == 64 */

#define DMA_SxCR_PL_VALUE 0u		// STM32xxx DMA Priority level

enum
{
#if defined (WITHFPGAIF_FRAMEBITS)

	FPGAIF_SAI_CR1_DS = 0x07, // 6: data size - 24 bit, 7: 32 bit, 4: 16 bit

	NBSLOT_TX_SAIFPGA = WITHFPGAIF_FRAMEBITS / 32,
	NBSLOT_RX_SAIFPGA = WITHFPGAIF_FRAMEBITS / 32,
	// Количество битов в SLOTEN_TX_xxx и SLOTEN_RX_xxx должно быть равно
	// значениям DMABUFFSTEP32RX и DMABUFFSTEP32TX соответственно.
	#if WITHFPGAIF_FRAMEBITS == 256
		// FPGA версия
		#define DMABUFFSTEP32RX	8
		SLOTEN_RX_SAIFPGA = 0x00FF,

		// На передачу во всех версиях FPGA используется один и тот же блок
		// В каждой половине фрейма используется первый слот (первые 32 бита после переключения WS)
		#define DMABUFFSTEP32TX	8
		SLOTEN_TX_SAIFPGA = 0x00FF,

	#elif WITHFPGAIF_FRAMEBITS == 64
		//#if WITHRTS96 || WITHUSEDUALWATCH
		//	#error WITHRTS96 or WITHUSEDUALWATCH unsupported with 64-bit frame length
		//#endif /* WITHRTS96 || WITHUSEDUALWATCH */
		//#define DMABUFFSTEP32RX	(WITHFPGAIF_FRAMEBITS / 32) //2	// 2 - каждому сэмплу соответствует два числа в DMA буфере	- I/Q
		// Аппаратный кодек
		SLOTEN_RX_SAIFPGA = 0x0003,
		SLOTEN_TX_SAIFPGA = 0x0003,
	#else
		#error Unexpected WITHFPGAIF_FRAMEBITS value
	#endif

#endif /* defined (WITHFPGAIF_FRAMEBITS) */

#if defined (WITHFPGARTS_FRAMEBITS)

	FPGARTS_SAI_CR1_DS = 0x07, // 6: data size - 24 bit, 7: 32 bit, 4: 16 bit

	NBSLOT_SAIRTS = WITHFPGARTS_FRAMEBITS / 32,
	// Количество битов в SLOTEN_TX_xxx и SLOTEN_RX_xxx должно быть равно
	// значениям DMABUFFSTEP32RX и DMABUFFSTEP32TX соответственно.
	#if WITHFPGARTS_FRAMEBITS == 256
		// FPGA версия
		#if WITHUSEDUALWATCH
			SLOTEN_RX_SAIRTS = 0x00FF,
		#else /* WITHUSEDUALWATCH */
			SLOTEN_RX_SAIRTS = 0x00FF,
		#endif /* WITHUSEDUALWATCH */

		// На передачу во всех версиях FPGA используется один и тот же блок
		// В каждой половине фрейма используется первый слот (первые 32 бита после переключения WS)
		SLOTEN_TX_SAIRTS = 0x0011,

	#elif WITHFPGARTS_FRAMEBITS == 64
		// Аудио кодек
		SLOTEN_RX_SAIRTS = 0x0003,
		SLOTEN_TX_SAIRTS = 0x0003,
	#else
		#error Unexpected WITHFPGARTS_FRAMEBITS value
	#endif

#endif /* defined (WITHFPGARTS_FRAMEBITS) */

#if defined (CODEC1_FRAMEBITS)

	#if CODEC1_FRAMEBITS == 64
		SAIAUDIO_SAI_CR1_DS = 0x07, // 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
	#elif CODEC1_FRAMEBITS == 32
		SAIAUDIO_SAI_CR1_DS = 0x04, // 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
	#else /* CODEC1_FRAMEBITS */
		#error Unexpected CODEC1_FRAMEBITS value
	#endif /* CODEC1_FRAMEBITS */
	NBSLOT_RX_SAIAUDIO = 2,	/* DMABUFFSTEP16RX всегда стерео */
	NBSLOT_TX_SAIAUDIO = 2,	/* DMABUFFSTEP16TX всегда стерео */
	// Количество битов в SLOTEN_TX_xxx и SLOTEN_RX_xxx должно быть равно
	// значению DMABUFFSTEP16TX/DMABUFFSTEP16RX соответственно.
	SLOTEN_RX_SAIAUDIO = 0x0003,
	SLOTEN_TX_SAIAUDIO = 0x0003,

#endif /* defined (CODEC1_FRAMEBITS) */

		enum_finish
};

uintptr_t stm32_dmaswap(volatile uint32_t * reg, uintptr_t newaddr)
{
	uintptr_t addr = * reg;
	* reg = newaddr;
	return addr;
}
//
#if WITHI2SCLOCKFROMPIN
	static uint_fast32_t 
	calcdivround_exti2s(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		)
	{
		return (EXTI2S_FREQ + freq / 2) / freq;
	}
#else /* WITHI2SCLOCKFROMPIN */
	static uint_fast32_t 
	calcdivround_plli2s(
		uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
		)
	{
		return (PLLI2S_FREQ_OUT + freq / 2) / freq;
	}
#endif /* WITHI2SCLOCKFROMPIN */


#if 0

#define DMAERR(dma, dmastream, status, control, errorf, resetf) do { \
		if (((dma)->status & errorf) != 0) \
		{ \
			(dma)->control = resetf; \
			PRINTF("DMAERR " # dmastream " " # errorf " M0AR=%p M1AR=%p" "\n", (dmastream)->M0AR, (dmastream)->M1AR); \
			(dmastream)->CR &= ~ DMA_SxCR_EN; \
			while ((dmastream)->CR & DMA_SxCR_EN) \
				; \
			(dmastream)->CR |= DMA_SxCR_EN; \
		} \
	} while (0)

// формируется строка вроде такой:
// DMAERR(DMA1, DMA1_Stream3, LISR, LIFCR, DMA_LISR_TEIF3, DMA_LIFCR_CTEIF3);

#define HANDLEERRORS(d, s, hl) do { \
		DMAERR(DMA ## d, DMA ## d ## _Stream ## s, hl ## ISR, hl ## IFCR, DMA_ ## hl ## ISR_TEIF ## s, DMA_ ## hl ## IFCR_CTEIF ## s); /* TE */ \
		DMAERR(DMA ## d, DMA ## d ## _Stream ## s, hl ## ISR, hl ## IFCR, DMA_ ## hl ## ISR_DMEIF ## s, DMA_ ## hl ## IFCR_CDMEIF ## s); /* DME */ \
		DMAERR(DMA ## d, DMA ## d ## _Stream ## s, hl ## ISR, hl ## IFCR, DMA_ ## hl ## ISR_FEIF ## s, DMA_ ## hl ## IFCR_CFEIF ## s); /* FE */ \
	} while (0)

#else

	#define HANDLEERRORS(d, s, hl) /* */
#endif

/* получение битов режима I2S для каналов обммена с кодеком */
static portholder_t stm32xxx_i2scfgr_afcodec(void)
{
#if WITHI2SCLOCKFROMPIN
	const uint_fast32_t i2sdivider = calcdivround_exti2s(ARMI2SMCLK);
#else /* WITHI2SCLOCKFROMPIN */
	const uint_fast32_t i2sdivider = calcdivround_plli2s(ARMI2SMCLK);
#endif /* WITHI2SCLOCKFROMPIN */
	const portholder_t i2soddv = (i2sdivider % 2) != 0;
	const portholder_t i2sdiv = i2sdivider / 2;

	const portholder_t i2scfgr =
		SPI_I2SCFGR_I2SMOD |	// 1: I2S/PCM mode is selected

#if CODEC1_FRAMEBITS == 64
		//(UINT32_C(1) << SPI_I2SCFGR_DATFMT_Pos) |	// 1: the data inside the SPI2S_RXDR or SPI2S_TXDR are left aligned.
		//(UINT32_C(1) << SPI_I2SCFGR_FIXCH_Pos) |		// 1: the channel length in slave mode is supposed to be 16 or 32 bits (according to CHLEN)
		//(UINT32_C(1) << SPI_I2SCFGR_CHLEN_Pos) |		// 1: 32-bit wide audio channel
		(2u << SPI_I2SCFGR_DATLEN_Pos) |	// 00: 16-bit data length, 01: 24-bit data length, 10: 32-bit data length

#elif CODEC1_FRAMEBITS == 32
	#if defined (SPI_I2SCFGR_FIXCH_Pos)
		//(UINT32_C(1) << SPI_I2SCFGR_DATFMT_Pos) |	// 1: the data inside the SPI2S_RXDR or SPI2S_TXDR are left aligned.
		(UINT32_C(1) << SPI_I2SCFGR_FIXCH_Pos) |		// 1: the channel length in slave mode is supposed to be 16 or 32 bits (according to CHLEN)
	#endif /* defined (SPI_I2SCFGR_FIXCH_Pos) */
		//(0u << SPI_I2SCFGR_CHLEN_Pos) |		// 0: 16-bit wide audio channel
		(0u << SPI_I2SCFGR_DATLEN_Pos) |	// 00: 16-bit data length, 01: 24-bit data length, 10: 32-bit data length

#else /* CODEC1_FRAMEBITS == 64 */
		//(0u << SPI_I2SCFGR_FIXCH_Pos) |		// 0: the channel length in slave mode is different from 16 or 32 bits (CHLEN not taken into account)
		//(0u << SPI_I2SCFGR_CHLEN_Pos) |		// 0: 16-bit wide audio channel
		(0u << SPI_I2SCFGR_DATLEN_Pos) |	// 00: 16-bit data length, 01: 24-bit data length, 10: 32-bit data length

#endif /* CODEC1_FRAMEBITS == 64 */
		(0u << SPI_I2SCFGR_CKPOL_Pos) |
		(0u << SPI_I2SCFGR_I2SSTD_Pos) |	// 00: I2S Philips standard
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
		((i2sdiv << SPI_I2SCFGR_I2SDIV_Pos) & SPI_I2SCFGR_I2SDIV) |
		(SPI_I2SCFGR_ODD * i2soddv) |
		SPI_I2SCFGR_MCKOE_Msk |
#endif /* CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 */
		0;

	return i2scfgr;
}

// Обработчик прерывания DMA по приему I2S - I2S2_EXT
void RAMFUNC_NONILINE DMA1_Stream3_IRQHandler_codec1_rx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA1->LISR & DMA_LISR_TCIF3) != 0)
	{
		DMA1->LIFCR = DMA_LIFCR_CTCIF3;	// Clear TC interrupt flag

		const uint_fast8_t b = (DMA1_Stream3->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			save_dmabuffer16rx(stm32_dmaswap(& DMA1_Stream3->M0AR, dma_invalidate16rx(allocate_dmabuffer16rx())));
		}
		else
		{
			save_dmabuffer16rx(stm32_dmaswap(& DMA1_Stream3->M1AR, dma_invalidate16rx(allocate_dmabuffer16rx())));
		}
	}

	//DMAERR(DMA1, DMA1_Stream3, LISR, LIFCR, DMA_LISR_TEIF3, DMA_LIFCR_CTEIF3);
	HANDLEERRORS(1, 3, L);
}

// Обработчик прерывания DMA по приему I2S - I2S3
void RAMFUNC_NONILINE DMA1_Stream0_IRQHandler_codec1_rx(void)
{
	if ((DMA1->LISR & DMA_LISR_TCIF0) != 0)
	{
		DMA1->LIFCR = DMA_LIFCR_CTCIF0;	// Clear TC interrupt flag

		const uint_fast8_t b = (DMA1_Stream0->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			save_dmabuffer16rx(stm32_dmaswap(& DMA1_Stream0->M0AR, dma_invalidate16rx(allocate_dmabuffer16rx())));
		}
		else
		{
			save_dmabuffer16rx(stm32_dmaswap(& DMA1_Stream0->M1AR, dma_invalidate16rx(allocate_dmabuffer16rx())));
		}
	}

	//DMAERR(DMA1, DMA1_Stream0, LISR, LIFCR, DMA_LISR_TEIF0, DMA_LIFCR_CTEIF0);
	HANDLEERRORS(1, 0, L);
}

// Обработчик прерывания DMA по передаче I2S2
// Use dcache_clean
void RAMFUNC_NONILINE DMA1_Stream4_IRQHandler_codec1_tx(void)
{
	if ((DMA1->HISR & DMA_HISR_TCIF4) != 0)
	{
		DMA1->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream

		const uint_fast8_t b = (DMA1_Stream4->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			release_dmabuffer16tx(stm32_dmaswap(& DMA1_Stream4->M0AR, dma_flush16tx(getfilled_dmabuffer16tx())));
		}
		else
		{
			release_dmabuffer16tx(stm32_dmaswap(& DMA1_Stream4->M1AR, dma_flush16tx(getfilled_dmabuffer16tx())));
		}
	}

	//DMAERR(DMA1, DMA1_Stream4, HISR, HIFCR, DMA_HISR_TEIF4, DMA_HIFCR_CTEIF4);
	HANDLEERRORS(1, 4, H);
}

// Инициализация DMA по передаче I2S2
// Use dcache_clean
static void 
DMA_I2S2_TX_initialize_codec1(const buf_vtable_t * vtbl)
{
	/* SPI2_TX - Stream4, Channel0 */ 
	/* DMA для передачи по I2S2*/
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA1EN; // включил DMA1
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2LPENSETR = RCC_MP_AHB2LPENSETR_DMA1LPEN; // включил DMA1
	(void) RCC->MP_AHB2LPENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA1_Stream4->PAR = (uintptr_t) & SPI2->TXDR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA1_Stream4->PAR = (uintptr_t) & SPI2->TXDR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 0;
	DMA1_Stream4->PAR = (uintptr_t) & SPI2->DR;

#endif /* CPUSTYLE_STM32MP1 */

	ASSERT((DMA1_Stream4->CR & DMA_SxCR_EN) == 0);
	DMA1_Stream4->M0AR = dma_flush16tx(allocate_dmabuffer16tx());
    DMA1_Stream4->M1AR = dma_flush16tx(allocate_dmabuffer16tx());
	DMA1_Stream4->NDTR = (DMA1_Stream4->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE16TX * DMA_SxNDT_0);
	DMA1_Stream4->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA1_Stream4->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		1 * DMA_SxCR_DIR_0 |	// направление - память - периферия
		1 * DMA_SxCR_MINC |		// инкремент памяти
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) |	// длина в памяти - 16b/32b
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos) |	// длина в SPI_DR- 16b/32b
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |		// M0AR selected
		1 * DMA_SxCR_DBM |		// double buffer mode seelcted
		0;
#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel4->CCR = 40 * DMAMUX_CxCR_DMAREQ_ID_0;	// SPI2_TX
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */

	DMA1->HIFCR = DMA_HISR_TCIF4;	// Clear TC interrupt flag соответствующий stream
	DMA1_Stream4->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA1_Stream4_IRQn, DMA1_Stream4_IRQHandler_codec1_tx);

	DMA1_Stream4->CR |= DMA_SxCR_EN;
}

#if defined (I2S2ext)
/* Инициализация DMA для прёма по I2S2ext*/
static void 
DMA_I2S2ext_rx_init_audio(void)
{
	const uint_fast8_t ch = 3;
	/* I2S2_EXT_RX - Stream3, Channel3 */ 
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	DMA1_Stream3->PAR = (uintptr_t) & I2S2ext->DR;

    DMA1_Stream3->M0AR = dma_invalidate16rx(allocate_dmabuffer16rx());
    DMA1_Stream3->M1AR = dma_invalidate16rx(allocate_dmabuffer16rx());
	DMA1_Stream3->NDTR = (DMA1_Stream3->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE16RX * DMA_SxNDT_0);

	DMA1_Stream3->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA1_Stream3->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) |	// длина в памяти - 16b/32b
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos) |	// длина в SPI_DR- 16b/32b
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |		// M0AR selected
		1 * DMA_SxCR_DBM |		// double buffer mode seelcted
		0;

	DMA1->LIFCR = DMA_LISR_TCIF3;	// Clear TC interrupt flag
	DMA1_Stream3->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA1_Stream3_IRQn, DMA1_Stream3_IRQHandler_codec1_rx);

	DMA1_Stream3->CR |= DMA_SxCR_EN;
}

#endif /* defined (I2S2ext) */

/* Инициализация DMA для прёма по I2S3 */
static void 
DMA_I2S3_RX_initialize_codec1(const buf_vtable_t * vtbl)
{
	/* I2S3_RX - DMA1, Stream0, Channel0 */ 
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA1EN; // включил DMA1
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA1_Stream0->PAR = (uintptr_t) & SPI3->RXDR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA1_Stream0->PAR = (uintptr_t) & SPI3->RXDR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 0;
	DMA1_Stream0->PAR = (uintptr_t) & SPI3->DR;

#endif /* CPUSTYLE_STM32MP1 */

    DMA1_Stream0->M0AR = dma_invalidate16rx(allocate_dmabuffer16rx());
    DMA1_Stream0->M1AR = dma_invalidate16rx(allocate_dmabuffer16rx());
	DMA1_Stream0->NDTR = (DMA1_Stream0->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE16RX * DMA_SxNDT_0);

	DMA1_Stream0->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA1_Stream0->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) |	// длина в памяти - 16b/32b
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos) |	// длина в SPI_DR- 16b/32b
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |		// M0AR selected
		1 * DMA_SxCR_DBM |		// double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel0->CCR = 61 * DMAMUX_CxCR_DMAREQ_ID_0;	// SPI3_RX
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */

	DMA1->LIFCR = DMA_LISR_TCIF0;	// Clear TC interrupt flag
	DMA1_Stream0->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA1_Stream0_IRQn, DMA1_Stream0_IRQHandler_codec1_rx);

	DMA1_Stream0->CR |= DMA_SxCR_EN;
}

/* Инициализация DMA для прёма по I2S2 (дуплекс) */
static void
DMA_I2S2_RX_initialize_codec1(const buf_vtable_t * vtbl)
{
	/* I2S2_RX - DMA1, Stream0, Channel0 */
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA1EN; // включил DMA1
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2LPENSETR = RCC_MP_AHB2LPENSETR_DMA1LPEN; // включил DMA1
	(void) RCC->MP_AHB2LPENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA1_Stream0->PAR = (uintptr_t) & SPI2->RXDR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA1_Stream0->PAR = (uintptr_t) & SPI2->RXDR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;	// включил DMA1
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 0;
	DMA1_Stream0->PAR = (uintptr_t) & SPI2->DR;

#endif /* CPUSTYLE_STM32MP1 */

    DMA1_Stream0->M0AR = dma_invalidate16rx(allocate_dmabuffer16rx());
    DMA1_Stream0->M1AR = dma_invalidate16rx(allocate_dmabuffer16rx());
	DMA1_Stream0->NDTR = (DMA1_Stream0->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE16RX * DMA_SxNDT_0);

	DMA1_Stream0->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA1_Stream0->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) |	// длина в памяти - 16b/32b
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos) |	// длина в SPI_DR- 16b/32b
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |		// M0AR selected
		1 * DMA_SxCR_DBM |		// double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel0->CCR = 39 * DMAMUX_CxCR_DMAREQ_ID_0;	// SPI2_RX
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA1->LIFCR = DMA_LISR_TCIF0;	// Clear TC interrupt flag
	DMA1_Stream0->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA1_Stream0_IRQn, DMA1_Stream0_IRQHandler_codec1_rx);

	DMA1_Stream0->CR |= DMA_SxCR_EN;
}

#if defined (I2S2ext)
// Интерфейс к НЧ кодеку
static void 
hardware_i2s2_i2s2ext_master_duplex_initialize_codec1(void)		/* инициализация I2S на STM32F429 */
{
	// SPI2 - master transmit
	// I2S2ext - slave receive

#if WITHI2SCLOCKFROMPIN
	// тактовая частота на SPI2 (I2S) подается с внешнего генератора, в процессор вводится через MCK сигнал интерфейса
	#if defined (STM32F446xx)
		//RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_I2S2SRC)) |
		//	1 * RCC_DCKCFGR_I2S2SRC_0 |	// 01: I2S APB2 clock frequency = I2S_CKIN Alternate function input frequency
		//	0;
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_I2S1SRC)) |
			1 * RCC_DCKCFGR_I2S1SRC_0 |	// 01: I2S APB1 clock frequency = I2S_CKIN Alternate function input frequency
			0;
	#else /* defined (STM32F446xx) */
		RCC->CFGR |= RCC_CFGR_I2SSRC;	// На STM32F446xx этого бита нет
	#endif /* defined (STM32F446xx) */

	//arm_hardware_pioc_altfn50(UINT32_C(1) << 9, AF_SPI2);	// PC9 - MCLK source - I2S_CKIN signal - перенесено в процессорно-зависимый header.
#else /* WITHI2SCLOCKFROMPIN */

	// Возможно использовать только режим с MCLK=256*Fs
	//
	// MCK: Master Clock (mapped separately) is used, when the I2S is configured in master
	// mode (and when the MCKOE bit in the SPI_I2SPR register is set), to output this
	// additional clock generated at a preconfigured frequency rate equal to 256 * FS, where
	// FS is the audio sampling frequency.

	#if defined (STM32F446xx)
		#error Reviev STM32F446xx registers programming
	#else /* defined (STM32F446xx) */
		// Частота сравнения та же самая, что и в основной PLL
		// PLLI2SR (at 28) = output divider of VCO frequency
		RCC->PLLI2SCFGR = (RCC->PLLI2SCFGR & ~ (RCC_PLLI2SCFGR_PLLI2SN | RCC_PLLI2SCFGR_PLLI2SR)) |
			((PLLI2SN_MUL << RCC_PLLI2SCFGR_PLLI2SN_Pos) & RCC_PLLI2SCFGR_PLLI2SN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
			2 * RCC_PLLI2SCFGR_PLLI2SR_0 |		// PLLI2SR bits - output divider, 2..7 - константа в calcdivround_plli2s().
			0;
			
		RCC->CR |= RCC_CR_PLLI2SON;				// Включил PLL
		while ((RCC->CR & RCC_CR_PLLI2SRDY) == 0)	// пока заработает PLL
			;
	#endif /* defined (STM32F446xx) */

#endif /* WITHI2SCLOCKFROMPIN */

	// Теперь настроим модуль SPI.
#if CPUSTYLE_STM32H7XX
	RCC->APB1LENR |= RCC_APB1LENR_SPI2EN; // Подать тактирование
	__DSB();
#else /* CPUSTYLE_STM32H7XX */
	RCC->APB1ENR |= RCC_APB1ENR_SPI2EN; // Подать тактирование
	__DSB();
#endif /* CPUSTYLE_STM32H7XX */
	        
	const portholder_t i2scfgr = stm32xxx_i2scfgr_afcodec();

	I2S2ext->I2SCFGR = i2scfgr | 1 * SPI_I2SCFGR_I2SCFG_0;	// 10: Master - transmit, 11: Master - receive, 01: Slave - receive
 	SPI2->I2SCFGR = i2scfgr | 2 * SPI_I2SCFGR_I2SCFG_0; // 10: Master - transmit, 11: Master - receive
#if WITHI2SCLOCKFROMPIN
	const portholder_t i2sdivider = calcdivround_exti2s(ARMI2SMCLK);
#else /* WITHI2SCLOCKFROMPIN */
	const portholder_t i2sdivider = calcdivround_plli2s(ARMI2SMCLK);
#endif /* WITHI2SCLOCKFROMPIN */
	const portholder_t i2soddv = (i2sdivider % 2) != 0;
	const portholder_t i2sdiv = i2sdivider / 2;

	// note: SPI_I2SPR_I2SDIV should be >= 2
#if WITHI2SCLOCKFROMPIN
	PRINTF(PSTR("hardware_i2s2_i2s2ext_master_duplex_initialize_codec1: 1 I2S i2sdivider=%lu, ARMI2SMCLK=%lu, EXTI2S_FREQ=%lu\n"), (unsigned long) calcdivround_exti2s(ARMI2SMCLK), (unsigned long) ARMI2SMCLK, (unsigned long) EXTI2S_FREQ);
#else /* WITHI2SCLOCKFROMPIN */
	PRINTF(PSTR("hardware_i2s2_i2s2ext_master_duplex_initialize_codec1: 2 I2S i2sdivider=%lu, ARMI2SMCLK=%lu, PLLI2S_FREQ_OUT=%lu\n"), (unsigned long) calcdivround_plli2s(ARMI2SMCLK), (unsigned long) ARMI2SMCLK, (unsigned long) PLLI2S_FREQ_OUT);
#endif /* WITHI2SCLOCKFROMPIN */

#if CPUSTYLE_STM32MP1
	// Done in stm32xxx_i2scfgr_afcodec

#elif CPUSTYLE_STM32H7XX
	// Done in stm32xxx_i2scfgr_afcodec

#else
	const portholder_t i2spr = 
		((i2sdiv << SPI_I2SPR_I2SDIV_Pos) & SPI_I2SPR_I2SDIV) | 
		(SPI_I2SPR_ODD * i2soddv) | 
		SPI_I2SPR_MCKOE |
		0;
	I2S2ext->I2SPR = i2spr;
	SPI2->I2SPR = i2spr;
#endif

#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	SPI2->CFG2 |= SPI_CFG2_AFCNTR_Msk; // 1: the peripheral keeps always control of all associated GPIOs
#endif /* CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 */
	// Подключить I2S к выводам процессора
	I2S2HW_I2S2EXTHW_MASTER_INITIALIZE();	// hardware_i2s2_i2s2ext_master_duplex_initialize_codec1
}

#endif /* defined (I2S2ext) */


// Интерфейс к НЧ кодеку
static void 
hardware_i2s2_slave_tx_initialize_codec1(void)		/* инициализация I2S2 */
{
	//PRINTF(PSTR("hardware_i2s2_slave_tx_initialize_codec1\n"));

#if CPUSTYLE_STM32MP1
	RCC->MP_APB1ENSETR = RCC_MP_APB1ENSETR_SPI2EN; // Подать тактирование
	(void) RCC->MP_APB1ENSETR;
	RCC->MP_APB1LPENSETR = RCC_MP_APB1LPENSETR_SPI2LPEN; // Подать тактирование
	(void) RCC->MP_APB1LPENSETR;

#elif CPUSTYLE_STM32H7XX
	RCC->APB1LENR |= RCC_APB1LENR_SPI2EN; // Подать тактирование
	(void) RCC->APB1LENR;

#else /* CPUSTYLE_STM32H7XX */
	RCC->APB1ENR |= RCC_APB1ENR_SPI2EN; // Подать тактирование
	(void) RCC->APB1ENR;

#endif /* CPUSTYLE_STM32H7XX */
	        
	const portholder_t i2scfgr = stm32xxx_i2scfgr_afcodec();

 	SPI2->I2SCFGR = i2scfgr | 0 * SPI_I2SCFGR_I2SCFG_0; // 00: Slave - transmit

#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	SPI2->CFG2 |= SPI_CFG2_AFCNTR_Msk; // 1: the peripheral keeps always control of all associated GPIOs
#endif /* CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 */

#if CPUSTYLE_STM32H7XX
	SPI2->CFG2 |= SPI_CFG2_IOSWP;	// оставлено тут и не перенесено в I2S2HW_INITIALIZE потому что есть нсаледованная аппаратура и для STM32H7 и для STM32F7
#endif /* CPUSTYLE_STM32H7XX */

	// Подключить I2S к выводам процессора
	I2S2HW_SLAVE_INITIALIZE();

	//PRINTF(PSTR("hardware_i2s2_slave_tx_initialize_codec1 done\n"));
}


// Интерфейс к НЧ кодеку
static void 
hardware_i2s3_slave_rx_initialize_codec1(void)		/* инициализация I2S3 STM32F4xx */
{
	//PRINTF(PSTR("hardware_i2s3_slave_rx_initialize_codec1\n"));

#if CPUSTYLE_STM32MP1
	RCC->MP_APB1ENSETR = RCC_MP_APB1ENSETR_SPI3EN_Msk; // Подать тактирование
	(void) RCC->MP_APB1ENSETR;
	RCC->MP_APB1LPENSETR = RCC_MP_APB1LPENSETR_SPI3LPEN_Msk; // Подать тактирование
	(void) RCC->MP_APB1LPENSETR;
#elif CPUSTYLE_STM32H7XX
	RCC->APB1LENR |= RCC_APB1LENR_SPI3EN_Msk; // Подать тактирование
	(void) RCC->APB1LENR;
#else /* CPUSTYLE_STM32H7XX */
	RCC->APB1ENR |= RCC_APB1ENR_SPI3EN_Msk; // Подать тактирование
	(void) RCC->APB1ENR;
#endif /* CPUSTYLE_STM32H7XX */
	        
	const portholder_t i2scfgr = stm32xxx_i2scfgr_afcodec();

 	SPI3->I2SCFGR = i2scfgr | 1 * SPI_I2SCFGR_I2SCFG_0;	// 10: Master - transmit, 11: Master - receive, 01: Slave - receive

#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	SPI3->CFG2 |= SPI_CFG2_AFCNTR_Msk; // 1: the peripheral keeps always control of all associated GPIOs
#endif /* CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 */

#if CPUSTYLE_STM32H7XX
	//SPI3->CFG2 |= SPI_CFG2_IOSWP;
#endif /* CPUSTYLE_STM32H7XX */

	// Подключить I2S к выводам процессора
	I2S3HW_SLAVE_RX_INITIALIZE();	// hardware_i2s3_slave_rx_initialize_codec1

	//PRINTF(PSTR("hardware_i2s3_slave_rx_initialize_codec1 done\n"));
}

static void i2c2mclkout(void)
{
#if WITHI2SCLOCKFROMPIN
	// тактовая частота на SPI2 (I2S) подается с внешнего генератора, в процессор вводится через MCK сигнал интерфейса
	#if defined (STM32F446xx)
		//RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_I2S2SRC)) |
		//	1 * RCC_DCKCFGR_I2S2SRC_0 |	// 01: I2S APB2 clock frequency = I2S_CKIN Alternate function input frequency
		//	0;
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_I2S1SRC)) |
			1 * RCC_DCKCFGR_I2S1SRC_0 |	// 01: I2S APB1 clock frequency = I2S_CKIN Alternate function input frequency
			0;
		(void) RCC->DCKCFGR;
	#elif CPUSTYLE_STM32MP1
		// RCC SPI/I2S2,3 kernel clock selection register
		//	0x0: pll4_p_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled
		RCC->SPI2S23CKSELR = (RCC->SPI2S23CKSELR & ~ (RCC_SPI2S23CKSELR_SPI23SRC_Msk)) |
			((0x02uL << RCC_SPI2S23CKSELR_SPI23SRC_Pos) & RCC_SPI2S23CKSELR_SPI23SRC_Msk) |
			0;
		(void) RCC->SPI2S23CKSELR;
	#elif CPUSTYLE_STM32H7XX
		// SPI123SEL[2:0]: SPI/I2S1,2 and 3 kernel clock source selection
		//	000: pll1_q_ck clock selected as SPI/I2S1,2 and 3 kernel clock (default after reset)
		//	001: pll2_p_ck clock selected as SPI/I2S1,2 and 3 kernel clock
		//	010: pll3_p_ck clock selected as SPI/I2S1,2 and 3 kernel clock
		//	011: I2S_CKIN clock selected as SPI/I2S1,2 and 3 kernel clock
		//	100: per_ck clock selected as SPI/I2S1,2 and 3 kernel clock
		//	others: reserved, the kernel clock is disabled
		RCC->D2CCIP1R = (RCC->D2CCIP1R & ~ (RCC_D2CCIP1R_SPI123SEL_Msk)) |
			((0x03uL << RCC_D2CCIP1R_SPI123SEL_Pos) & RCC_D2CCIP1R_SPI123SEL_Msk) |
			0;
		(void) RCC->D2CCIP1R;

	#else /* defined (STM32F446xx) */
		RCC->CFGR |= RCC_CFGR_I2SSRC;
		(void) RCC->CFGR;
	#endif /* defined (STM32F446xx) */

#else /* WITHI2SCLOCKFROMPIN */

	// Возможно использовать только режим с MCLK=256*Fs
	#if defined (STM32F446xx)
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_I2S2SRC)) |
			0 * RCC_DCKCFGR_I2S2SRC_0 |		 // 00: I2S2 clock frequency = f(PLLI2S_R)
			//1 * RCC_DCKCFGR_I2S2SRC_0 |	 // 01: I2S2 clock frequency = I2S_CKIN Alternate function input frequency
			//2 * RCC_DCKCFGR_I2S2SRC_0 |	 // 10: I2S2 clock frequency = HSI/HSE depends on PLLSRC bit (PLLCFGR[22])
			0;
		// Частота сравнения та же самая, что и в основной PLL
		// PLLI2SR (at 28) = output divider of VCO frequency
		RCC->PLLI2SCFGR = (RCC->PLLI2SCFGR & ~ (RCC_PLLI2SCFGR_PLLI2SN | RCC_PLLI2SCFGR_PLLI2SR)) |
			((PLLI2SN_MUL << RCC_PLLI2SCFGR_PLLI2SN_Pos) & RCC_PLLI2SCFGR_PLLI2SN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
			2 * RCC_PLLI2SCFGR_PLLI2SR_0 |		// PLLI2SR bits - output divider, 2..7 - константа в calcdivround_plli2s().
			0;

		RCC->CR |= RCC_CR_PLLI2SON;				// Включил PLL
		while ((RCC->CR & RCC_CR_PLLI2SRDY) == 0)	// пока заработает PLL
			;
	#else /* defined (STM32F446xx) */
		//
		// MCK: Master Clock (mapped separately) is used, when the I2S is configured in master
		// mode (and when the MCKOE bit in the SPI_I2SPR register is set), to output this
		// additional clock generated at a preconfigured frequency rate equal to 256 * FS, where
		// FS is the audio sampling frequency.


		// Частота сравнения та же самая, что и в основной PLL
		// PLLI2SR (at 28) = output divider of VCO frequency
		RCC->PLLI2SCFGR = (RCC->PLLI2SCFGR & ~ (RCC_PLLI2SCFGR_PLLI2SN | RCC_PLLI2SCFGR_PLLI2SR)) |
			((PLLI2SN_MUL << RCC_PLLI2SCFGR_PLLI2SN_Pos) & RCC_PLLI2SCFGR_PLLI2SN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
			2 * RCC_PLLI2SCFGR_PLLI2SR_0 |		// PLLI2SR bits - output divider, 2..7 - константа в calcdivround_plli2s().
			0;

		RCC->CR |= RCC_CR_PLLI2SON;				// Включил PLL
		while ((RCC->CR & RCC_CR_PLLI2SRDY) == 0)	// пока заработает PLL
			;
	#endif /* defined (STM32F446xx) */

#endif /* WITHI2SCLOCKFROMPIN */
}

// Интерфейс к НЧ кодеку
/* инициализация I2S2 STM32MP1 (и возможно STM32H7xx) */
static void
hardware_i2s2_slave_duplex_initialize_codec1(void)
{
	//PRINTF(PSTR("hardware_i2s2_slave_duplex_initialize_codec1\n"));

#if CPUSTYLE_STM32MP1
	RCC->MP_APB1ENSETR = RCC_MP_APB1ENSETR_SPI2EN_Msk; // Подать тактирование
	(void) RCC->MP_APB1ENSETR;
	RCC->MP_APB1LPENSETR = RCC_MP_APB1LPENSETR_SPI2LPEN_Msk; // Подать тактирование
	(void) RCC->MP_APB1LPENSETR;

#elif CPUSTYLE_STM32H7XX
	RCC->APB1LENR |= RCC_APB1LENR_SPI2EN_Msk; // Подать тактирование
	(void) RCC->APB1LENR;

#else /* CPUSTYLE_STM32H7XX */
	RCC->APB1ENR |= RCC_APB1ENR_SPI2EN_Msk; // Подать тактирование
	(void) RCC->APB1ENR;

#endif /* CPUSTYLE_STM32H7XX */

	i2c2mclkout();

	const portholder_t i2scfgr = stm32xxx_i2scfgr_afcodec();

 	SPI2->I2SCFGR = i2scfgr |
 			(4u << SPI_I2SCFGR_I2SCFG_Pos) |	// 100: slave - full duplex
			0;

#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	SPI2->CFG2 |= SPI_CFG2_AFCNTR_Msk; // 1: the peripheral keeps always control of all associated GPIOs
#endif /* CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 */

	// Подключить I2S к выводам процессора
	I2S2HW_SLAVE_INITIALIZE();	// hardware_i2s2_slave_duplex_initialize_codec1

	//PRINTF(PSTR("hardware_i2s2_slave_duplex_initialize_codec1 done\n"));
}


// Интерфейс к НЧ кодеку
/* инициализация I2S2 STM32MP1 (и возможно STM32H7xx) */
static void
hardware_i2s2_master_duplex_initialize_codec1(void)
{
	//PRINTF(PSTR("hardware_i2s2_master_duplex_initialize_codec1\n"));

#if CPUSTYLE_STM32MP1
	RCC->MP_APB1ENSETR = RCC_MP_APB1ENSETR_SPI2EN_Msk; // Подать тактирование
	(void) RCC->MP_APB1ENSETR;
	RCC->MP_APB1LPENSETR = RCC_MP_APB1LPENSETR_SPI2LPEN_Msk; // Подать тактирование
	(void) RCC->MP_APB1LPENSETR;

#elif CPUSTYLE_STM32H7XX
	RCC->APB1LENR |= RCC_APB1LENR_SPI2EN_Msk; // Подать тактирование
	(void) RCC->APB1LENR;

#else /* CPUSTYLE_STM32H7XX */
	RCC->APB1ENR |= RCC_APB1ENR_SPI2EN_Msk; // Подать тактирование
	(void) RCC->APB1ENR;

#endif /* CPUSTYLE_STM32H7XX */

	i2c2mclkout();

	const portholder_t i2scfgr = stm32xxx_i2scfgr_afcodec();

 	SPI2->I2SCFGR = i2scfgr |
 			(5u << SPI_I2SCFGR_I2SCFG_Pos) |	// 101: master - full duplex
			0;

#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	SPI2->CFG2 |= SPI_CFG2_AFCNTR_Msk; // 1: the peripheral keeps always control of all associated GPIOs
#endif /* CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1 */

	// Подключить I2S к выводам процессора
	I2S2HW_MASTER_INITIALIZE();	// hardware_i2s2_master_duplex_initialize_codec1

	//PRINTF(PSTR("hardware_i2s2_master_duplex_initialize_codec1 done\n"));
}

/* разрешение работы I2S  */
// Интерфейс к НЧ кодеку
static void
hardware_i2s2_duplex_enable_codec1(uint_fast8_t state)
{
#if defined (I2S2ext)

	I2S2ext->CR2 |= SPI_CR2_RXDMAEN_Msk; // DMA по приему (slave)
	SPI2->CR2 |= SPI_CR2_TXDMAEN_Msk; // DMA по передаче
	I2S2ext->I2SCFGR |= SPI_I2SCFGR_I2SE_Msk;		// I2S enable (slave enabled first)
	(void) I2S2ext->I2SCFGR;
	SPI2->I2SCFGR |= SPI_I2SCFGR_I2SE_Msk;		// I2S enable
	(void) SPI2->I2SCFGR;

#elif CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1

	/* SPI/I2S поддерживает дуплекс (и два канала DMA). */
	SPI2->CFG1 |= SPI_CFG1_TXDMAEN_Msk; // DMA по передаче
	SPI2->CFG1 |= SPI_CFG1_RXDMAEN_Msk; // DMA по приёму
	SPI2->CR1 |= SPI_CR1_SPE_Msk;		// I2S enable
	(void) SPI2->CR1;
	SPI2->CR1 |= SPI_CR1_CSTART_Msk;	// I2S run
	(void) SPI2->CR1;

#else /* CPUSTYLE_STM32H7XX */

	SPI2->CR2 |= SPI_CR2_TXDMAEN_Msk; // DMA по передаче
	SPI2->CR2 |= SPI_CR2_RXDMAEN_Msk; // DMA по передаче
	(void) SPI2->CR2;
	SPI2->I2SCFGR |= SPI_I2SCFGR_I2SE_Msk;		// I2S enable
	(void) SPI2->I2SCFGR;

#endif /* CPUSTYLE_STM32H7XX */
}

/* разрешение работы I2S на STM32F4xx */
// Интерфейс к НЧ кодеку
static void
hardware_i2s2_tx_enable_codec1(uint_fast8_t state)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1
	SPI2->CFG1 |= SPI_CFG1_TXDMAEN_Msk; // DMA по передаче
	SPI2->CR1 |= SPI_CR1_SPE_Msk;		// I2S enable
	SPI2->CR1 |= SPI_CR1_CSTART_Msk;	// I2S run
	__DSB();
#else /* CPUSTYLE_STM32H7XX */
	SPI2->CR2 |= SPI_CR2_TXDMAEN_Msk; // DMA по передаче
	SPI2->I2SCFGR |= SPI_I2SCFGR_I2SE_Msk;		// I2S enable
	__DSB();
#endif /* CPUSTYLE_STM32H7XX */
}

/* разрешение работы I2S на STM32F4xx */
// Интерфейс к НЧ кодеку
static void 
hardware_i2s3_rx_enable_codec1(uint_fast8_t state)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1

	SPI3->CFG1 |= SPI_CFG1_RXDMAEN_Msk; // DMA по приёму
	SPI3->CR1 |= SPI_CR1_SPE_Msk;		// I2S enable
	SPI3->CR1 |= SPI_CR1_CSTART_Msk;	// I2S run
	__DSB();

#else /* CPUSTYLE_STM32H7XX */

	SPI3->CR2 |= SPI_CR2_RXDMAEN_Msk; // DMA по приёму
	SPI3->I2SCFGR |= SPI_I2SCFGR_I2SE_Msk;		// I2S enable
	__DSB();

#endif /* CPUSTYLE_STM32H7XX */
}


/* разрешение работы I2S на STM32F4xx */
// Интерфейс к НЧ кодеку
static void
hardware_i2s2_rx_enable(uint_fast8_t state)
{
#if CPUSTYLE_STM32H7XX || CPUSTYLE_STM32MP1

	SPI2->CFG1 |= SPI_CFG1_RXDMAEN_Msk; // DMA по приёму
	SPI2->CR1 |= SPI_CR1_SPE_Msk;		// I2S enable
	SPI2->CR1 |= SPI_CR1_CSTART_Msk;	// I2S run
	__DSB();

#else /* CPUSTYLE_STM32H7XX */

	SPI2->CR2 |= SPI_CR2_RXDMAEN_Msk; // DMA по приёму
	SPI2->I2SCFGR |= SPI_I2SCFGR_I2SE_Msk;		// I2S enable
	__DSB();

#endif /* CPUSTYLE_STM32H7XX */
}



#if WITHI2SI2S2EXTFULLDUPLEXHW

// платы, где используются DMA_I2S2 и DMA_I2S2ext
static const codechw_t audiocodechw_i2s2_i2s2ext_duplex_master =
{
	hardware_i2s2_i2s2ext_master_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMA_I2S2ext_rx_init_audio,			// DMA по приёму канал 3
	DMA_I2S2_TX_initialize_codec1,				// DMA по передаче канал 0
	hardware_i2s2_duplex_enable_codec1,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s2-i2s2ext-duplex-master"
};

#else /* WITHI2SI2S2EXTFULLDUPLEXHW */

// Используется I2S2 в дуплексном режиме
static const codechw_t audiocodechw_i2s2_duplex_slave =
{
	hardware_i2s2_slave_duplex_initialize_codec1,	/* Интерфейс к НЧ кодеку - микрофон и наушники */
	hardware_dummy_initialize,
	DMA_I2S2_RX_initialize_codec1,					// DMA по приёму SPI2_RX
	DMA_I2S2_TX_initialize_codec1,					// DMA по передаче SPI2_TX
	hardware_i2s2_duplex_enable_codec1,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s2-duplex-slave"
};

// Используется I2S2 в дуплексном режиме
static const codechw_t audiocodechw_i2s2_duplex_master =
{
	hardware_i2s2_master_duplex_initialize_codec1,	/* Интерфейс к НЧ кодеку - микрофон и наушники */
	hardware_dummy_initialize,
	DMA_I2S2_RX_initialize_codec1,					// DMA по приёму SPI2_RX
	DMA_I2S2_TX_initialize_codec1,					// DMA по передаче SPI2_TX
	hardware_i2s2_duplex_enable_codec1,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s2-duplex-master"
};

#endif /* WITHI2SI2S2EXTFULLDUPLEXHW */

static const codechw_t audiocodechw_i2s2_tx_slave =
{
	hardware_dummy_initialize,	/* Интерфейс к НЧ кодеку - микрофон */
	hardware_i2s2_slave_tx_initialize_codec1,	/* Интерфейс к НЧ кодеку - наушники */
	hardware_dummy_dma_initialize,					// DMA по приёму SPI3_RX - DMA1, Stream0, Channel0
	DMA_I2S2_TX_initialize_codec1,					// DMA по передаче канал 0
	hardware_dummy_enable,
	hardware_i2s2_tx_enable_codec1,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s2-tx-slave"
};

static const codechw_t audiocodechw_i2s3_rx_slave =
{
	hardware_i2s3_slave_rx_initialize_codec1,	/* Интерфейс к НЧ кодеку - микрофон */
	hardware_dummy_initialize,	/* Интерфейс к НЧ кодеку - наушники */
	DMA_I2S3_RX_initialize_codec1,					// DMA по приёму SPI3_RX - DMA1, Stream0, Channel0
	hardware_dummy_dma_initialize,					// DMA по передаче канал 0
	hardware_i2s3_rx_enable_codec1,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s3-rx-slave"
};


#if WITHSAI1HW || WITHSAI2HW || WITHSAI3HW || WITHSAI4HW

	#if WITHSAICLOCKFROMPIN
		static uint_fast32_t 
		calcdivround_extsai(
			uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
			)
		{
			return (EXTSAI_FREQ + freq / 2) / freq;
		}
	#elif WITHSAICLOCKFROMI2S

	#else
		static uint_fast32_t 
		calcdivround_pllsai(
			uint_fast32_t freq		/* требуемая частота на выходе делителя, в герцах. */
			)
		{
			return (PLLSAI_FREQ_OUT + freq / 2) / freq;
		}
	#endif


	/*
		RM0090, SAI xConfiguration register 1 (SAI_xCR1) (chapter 29.17.1).
		MCKDIV[3:0] value description:

		0000: Divides by 1 the master clock input.
		Otherwise, The Master clock frequency is calculated accordingly to the following formula:
		MCLK_x = SAI_CK_x / (MCKDIV[3:0] * 2)
	*/
	static uint32_t mckdivform(uint32_t divider)
	{
		if (divider == 1)
			return 0;
		return divider / 2;
	}

static void hardware_sai1_sai2_clock_selection(void)
{
	//PRINTF(PSTR("hardware_sai1_sai2_clock_selection\n"));

#if WITHSAICLOCKFROMPIN
	
	// Тактовая частота на SAI1 подается с внешнего генератора, в процессор вводится
	// через MCK сигнал интерфейса.
	// SAI2 синхронизируется от SAI1

	#if defined (STM32F446xx)
		// clock sources:
		// RCC_DCKCFGR_SAI1SRC:
		// 0: SAI1 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1 clock frequency = f(PLL_R)
		// 3: I2S_CKIN Alternate function input frequency
		// RCC_DCKCFGR_SAI2SRC
		// 0: SAI2 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI2 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI2 clock frequency = f(PLL_R)
		// 3: SAI2 clock frequency = HSI/HSE depends on PLLSRC (PLLCFGR[22])

		// SAI part of DCKCFGR
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_SAI1SRC | RCC_DCKCFGR_SAI2SRC)) |
			(3 * RCC_DCKCFGR_SAI1SRC_0) |	// I2S APB1 clock source selection
			(3 * RCC_DCKCFGR_SAI2SRC_0) |	// I2S APB2 clock source selection
			0;

	#elif CPUSTYLE_STM32F7XX
		// moved to lowlevel_stm32f7xx_pll_initialize
		//
		/*
		RCC->CFGR = (RCC->CFGR & ~ (RCC_CFGR_I2SSRC)) |
				1 * RCC_CFGR_I2SSRC |	// 1: External clock mapped on the I2S_CKIN pin used as I2S clock source
				0;
		// SAI part of DCKCFGR1
		RCC->DCKCFGR1 = (RCC->DCKCFGR1 & ~ (RCC_DCKCFGR1_SAI1SEL | RCC_DCKCFGR1_SAI2SEL)) |
			(2 * RCC_DCKCFGR1_SAI1SEL_0) |	// 10: SAI1 clock frequency = Alternate function input frequency
			(2 * RCC_DCKCFGR1_SAI2SEL_0) |	// 10: SAI2 clock frequency = Alternate function input frequency
			0;
		*/
	#elif CPUSTYLE_STM32H7XX
		// clock sources:
		//	000: pll1_q_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock (default after reset)
		//	001: pll2_p_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	010: pll3_p_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	011: I2S_CKIN clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	100: per_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	others: reserved, the kernel clock is disabled
		//	Note: I2S_CKIN is an external clock taken from a pin.
		RCC->D2CCIP1R = (RCC->D2CCIP1R & ~ (RCC_D2CCIP1R_SAI1SEL_Msk | RCC_D2CCIP1R_SAI23SEL_Msk)) |
			(3u << RCC_D2CCIP1R_SAI1SEL_Pos) |		// SAI1 clock source selection
			(3u << RCC_D2CCIP1R_SAI23SEL_Pos) |	// SAI2, SAI3 clock source selection
			0;
		(void) RCC->D2CCIP1R;

	#elif CPUSTYLE_STM32MP1
		// clock sources:
		//	0x0: pll4_q_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled

		RCC->SAI1CKSELR = (RCC->SAI1CKSELR & ~ (RCC_SAI1CKSELR_SAI1SRC_Msk)) |
				(2u << RCC_SAI1CKSELR_SAI1SRC_Pos) |
				0;
		(void) RCC->SAI1CKSELR;

		//	0x0: pll4_q_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: spdif_ck_symb clock from SPDIFRX selected as kernel peripheral clock
		//	0x5: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled

		RCC->SAI2CKSELR = (RCC->SAI2CKSELR & ~ (RCC_SAI2CKSELR_SAI2SRC_Msk)) |
				(2u << RCC_SAI2CKSELR_SAI2SRC_Pos) |
				0;
		(void) RCC->SAI2CKSELR;

		//	0x0: pll4_q_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled

		RCC->SAI3CKSELR = (RCC->SAI3CKSELR & ~ (RCC_SAI3CKSELR_SAI3SRC_Msk)) |
				(2u << RCC_SAI3CKSELR_SAI3SRC_Pos) |
				0;
		(void) RCC->SAI3CKSELR;

	#else /* defined (STM32F446xx) */
		// clock sources:
		// 0: SAI1-B clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1-B clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1-B clock frequency = Alternate function input frequency

		// SAI part of DCKCFGR
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_SAI1ASRC | RCC_DCKCFGR_SAI1BSRC)) |
			(2 * RCC_DCKCFGR_SAI1ASRC_0) |	// SAI1-A clock source selection
			(2 * RCC_DCKCFGR_SAI1BSRC_0) |	// SAI1-B clock source selection
			0;

	#endif /* defined (STM32F446xx) */

#elif WITHSAICLOCKFROMI2S
		// from I2S PLL
	#if defined (STM32F446xx)
		// clock sources:
		// RCC_DCKCFGR_SAI1SRC:
		// 0: SAI1 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1 clock frequency = f(PLL_R)
		// 3: I2S_CKIN Alternate function input frequency
		// RCC_DCKCFGR_SAI2SRC
		// 0: SAI2 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI2 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI2 clock frequency = f(PLL_R)
		// 3: SAI2 clock frequency = HSI/HSE depends on PLLSRC (PLLCFGR[22])

		//#error Reviev STM32F446xx registers programming
		// SAI part of DCKCFGR
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_SAI1SRC | RCC_DCKCFGR_SAI2SRC)) |
			(1 * RCC_DCKCFGR_SAI1SRC_0) |	// I2S APB1 clock source selection
			(1 * RCC_DCKCFGR_SAI2SRC_0) |	// I2S APB2 clock source selection
			0;

	#elif CPUSTYLE_STM32F7XX
		// clock sources:
		// RCC_DCKCFGR_SAI1SRC:
		// 0: SAI1 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1 clock frequency = f(PLL_R)
		// 3: I2S_CKIN Alternate function input frequency
		// RCC_DCKCFGR_SAI2SRC
		// 0: SAI2 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI2 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI2 clock frequency = f(PLL_R)
		// 3: SAI2 clock frequency = HSI/HSE depends on PLLSRC (PLLCFGR[22])

		//#error Reviev STM32F446xx registers programming
		// SAI part of DCKCFGR
		RCC->DCKCFGR1 = (RCC->DCKCFGR1 & ~ (RCC_DCKCFGR1_SAI1SEL | RCC_DCKCFGR1_SAI2SEL)) |
			(1 * RCC_DCKCFGR1_SAI1SEL_0) |	// SAI1 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
			(1 * RCC_DCKCFGR1_SAI2SEL_0) |	// SAI2 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
			0;

	#elif CPUSTYLE_STM32H7XX
		// clock sources:
		//	000: pll1_q_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock (default after reset)
		//	001: pll2_p_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	010: pll3_p_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	011: I2S_CKIN clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	100: per_ck clock selected as SAI1 and DFSDM1 Aclk kernel clock
		//	others: reserved, the kernel clock is disabled
		//	Note: I2S_CKIN is an external clock taken from a pin.
		RCC->D2CCIP1R = (RCC->D2CCIP1R & ~ (RCC_D2CCIP1R_SAI1SEL | RCC_D2CCIP1R_SAI23SEL)) |
			(UINT32_C(1) << RCC_D2CCIP1R_SAI1SEL_Pos) |	// PLL2 Q
			(UINT32_C(1) << RCC_D2CCIP1R_SAI23SEL_Pos) |
			0;

	#elif CPUSTYLE_STM32MP1
		#warning TODO: implement for CPUSTYLE_STM32MP1
		// clock sources:
		//	0x0: pll4_q_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled

		RCC->SAI1CKSELR = (RCC->SAI1CKSELR & ~ (RCC_SAI1CKSELR_SAI1SRC_Msk)) |
				(XuL << RCC_SAI1CKSELR_SAI1SRC_Pos) |
				0;
		(void) RCC->SAI1CKSELR;

		//	0x0: pll4_q_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: spdif_ck_symb clock from SPDIFRX selected as kernel peripheral clock
		//	0x5: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled

		RCC->SAI2CKSELR = (RCC->SAI2CKSELR & ~ (RCC_SAI2CKSELR_SAI2SRC_Msk)) |
				(XuL << RCC_SAI2CKSELR_SAI2SRC_Pos) |
				0;
		(void) RCC->SAI2CKSELR;

		//	0x0: pll4_q_ck clock selected as kernel peripheral clock (default after reset)
		//	0x1: pll3_q_ck clock selected as kernel peripheral clock
		//	0x2: I2S_CKIN clock selected as kernel peripheral clock
		//	0x3: per_ck clock selected as kernel peripheral clock
		//	0x4: pll3_r_ck clock selected as kernel peripheral clock
		//	others: reserved, the kernel clock is disabled

		RCC->SAI3CKSELR = (RCC->SAI3CKSELR & ~ (RCC_SAI3CKSELR_SAI3SRC_Msk)) |
				(XuL << RCC_SAI3CKSELR_SAI3SRC_Pos) |
				0;
		(void) RCC->SAI3CKSELR;

	#else /* defined (STM32F446xx) */
		RCC->PLLI2SCFGR = 
			(RCC->PLLI2SCFGR & ~ (RCC_PLLI2SCFGR_PLLI2SQ)) |
			(2 * RCC_PLLI2SCFGR_PLLI2SQ_0) |	// PLLI2SQ: PLLI2S division factor for SAI1 clock - 2..7 - эта константа используется в calcdivround_pllsai().
			0;
		// clock sources:
		// 0: SAI1-B clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1-B clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1-B clock frequency = Alternate function input frequency
		// SAI part of DCKCFGR
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_SAI1ASRC | RCC_DCKCFGR_SAI1BSRC)) |
			(1 * RCC_DCKCFGR_SAI1ASRC_0) |	// SAI1-A clock source selection
			(1 * RCC_DCKCFGR_SAI1BSRC_0) |	// SAI1-B clock source selection
			0;
	#endif /* defined (STM32F446xx) */

#else /* WITHSAICLOCKFROMI2S */
	// Для SAI используется отдельная PLL
	// Частота сравнения та же самая, что и в основной PLL
	// PLLSAIDIVQ
	#if defined (STM32F446xx)
		// clock sources:
		// RCC_DCKCFGR_SAI1SRC:
		// 0: SAI1 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1 clock frequency = f(PLL_R)
		// 3: I2S_CKIN Alternate function input frequency
		// RCC_DCKCFGR_SAI2SRC
		// 0: SAI2 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI2 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI2 clock frequency = f(PLL_R)
		// 3: SAI2 clock frequency = HSI/HSE depends on PLLSRC (PLLCFGR[22])
		//#error Reviev STM32F446xx registers programming

		// SAI part of DCKCFGR
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_SAI1SRC | RCC_DCKCFGR_SAI2SRC)) |
			(0 * RCC_DCKCFGR_SAI1SRC_0) |	// I2S APB1 clock source selection
			(0 * RCC_DCKCFGR_SAI2SRC_0) |	// I2S APB2 clock source selection
			0;

	#elif CPUSTYLE_STM32F7XX
		// setup PLLSAI
		RCC->PLLSAICFGR = 
			(RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN | RCC_PLLSAICFGR_PLLSAIQ)) |
			((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
			((2u << RCC_PLLSAICFGR_PLLSAIQ_Pos) & RCC_PLLSAICFGR_PLLSAIQ) |	// PLLSAI division factor for SAI1 clock: 2..15 - эта константа используется в calcdivround_pllsai().
			0;
		// clock sources:
		// RCC_DCKCFGR_SAI1SRC:
		// 0: SAI1 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1 clock frequency = f(PLL_R)
		// 3: I2S_CKIN Alternate function input frequency
		// RCC_DCKCFGR_SAI2SRC
		// 0: SAI2 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI2 clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI2 clock frequency = f(PLL_R)
		// 3: SAI2 clock frequency = HSI/HSE depends on PLLSRC (PLLCFGR[22])
		//#error Reviev STM32F446xx registers programming

		// SAI part of DCKCFGR
		RCC->DCKCFGR1 = (RCC->DCKCFGR1 & ~ (RCC_DCKCFGR1_SAI1SEL | RCC_DCKCFGR1_SAI2SEL)) |
			(0 * RCC_DCKCFGR1_SAI1SEL_0) |	// SAI1 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ 
			(0 * RCC_DCKCFGR1_SAI2SEL_0) |	// SAI2 clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ 
			0;

		RCC->CR |= RCC_CR_PLLSAION;				// Включил PLL
		while ((RCC->CR & RCC_CR_PLLSAIRDY) == 0)	// пока заработает PLL
			;

	#else /* defined (STM32F446xx) */
		// setup PLLSAI
		RCC->PLLSAICFGR = 
			(RCC->PLLSAICFGR & ~ (RCC_PLLSAICFGR_PLLSAIN | RCC_PLLSAICFGR_PLLSAIQ)) |
			((SAIREF1_MUL << RCC_PLLSAICFGR_PLLSAIN_Pos) & RCC_PLLSAICFGR_PLLSAIN) |	// PLLI2SN bits = multiplier, freq=192..432 MHz, vale = 2..432
			((2u << RCC_PLLSAICFGR_PLLSAIQ_Pos) & RCC_PLLSAICFGR_PLLSAIQ) |	// PLLSAI division factor for SAI1 clock: 2..15 - эта константа используется в calcdivround_pllsai().
			0;
		// clock sources:
		// 0: SAI1-B clock frequency = f(PLLSAI_Q) / PLLSAIDIVQ
		// 1: SAI1-B clock frequency = f(PLLI2S_Q) / PLLI2SDIVQ
		// 2: SAI1-B clock frequency = Alternate function input frequency
		// SAI part of DCKCFGR
		RCC->DCKCFGR = (RCC->DCKCFGR & ~ (RCC_DCKCFGR_PLLSAIDIVQ | RCC_DCKCFGR_SAI1ASRC | RCC_DCKCFGR_SAI1BSRC)) |
			((0UL << 8) & RCC_DCKCFGR_PLLSAIDIVQ) |	// PLLSAI division factor for SAI1 clock 0..31, dividers = 1..32
			(0 * RCC_DCKCFGR_SAI1ASRC_0) |	// SAI1-A clock source selection
			(0 * RCC_DCKCFGR_SAI1BSRC_0) |	// SAI1-B clock source selection
			0;

		RCC->CR |= RCC_CR_PLLSAION;				// Включил PLL
		while ((RCC->CR & RCC_CR_PLLSAIRDY) == 0)	// пока заработает PLL
			;
	#endif /* defined (STM32F446xx) */
#endif /* WITHSAICLOCKFROMI2S */
	//PRINTF(PSTR("hardware_sai1_sai2_clock_selection done\n"));
}

static void hardware_sai_a_tx_b_rx_initialize_codec1(SAI_Block_TypeDef * sai_A, SAI_Block_TypeDef * sai_B, int master)
{
	sai_A->CR1 &= ~ SAI_xCR1_SAIEN;
	sai_B->CR1 &= ~ SAI_xCR1_SAIEN;

	// extclock = 24.576 MHz
	// if SAI_xCR1_NODIV == 1, ws=384 kHz
	//const uint32_t mckval = 0;	// divider = 1, ws = 96 kHz
	//const uint32_t mckval = 1;	// divider = 2, ws = 48 kHz
	//const uint32_t mckval = 2;	// divider = 4, ws = 24 kHz
	//const uint32_t mckval = 3;	// divider = 6, ws = 16 kHz
	//const uint32_t mckval = 4;	// divider = 8, ws = 12 kHz

	// SAI_xCR1_CKSTR:
	// 0: Signals generated by the SAI change on SCK rising edge,
	//		while signals received by the SAI are sampled on the SCK falling edge.
	// 1: Signals generated by the SAI change on SCK falling edge,
	//		while signals received by the SAI are sampled on the SCK rising edge.
	const uint_fast8_t nodiv = 0;
#if WITHSAICLOCKFROMPIN
	const uint_fast8_t mckdiv = mckdivform(calcdivround_extsai(ARMSAIMCLK));
#elif WITHSAICLOCKFROMI2S
	const uint_fast8_t mckdiv = mckdivform(calcdivround_plli2s(ARMSAIMCLK));
#else
		// from own PLL
	const uint_fast8_t mckdiv = mckdivform(calcdivround_pllsai(ARMSAIMCLK));
#endif
	// CR1 value
	const portholder_t commoncr1 =
		(1 * SAI_xCR1_OUTDRIV) |	//
		//(0 * SAI_xCR1_MONO) |	// stereo MODE - with IQ pairs - see DMABUFFSIZE32
		(1 * SAI_xCR1_DMAEN) |	// 1: DMA enable
		(1 * SAI_xCR1_CKSTR) |	// 0: данные на выходе меняются по нарастающему фронту, 1: по спадающему
		(SAIAUDIO_SAI_CR1_DS * SAI_xCR1_DS_0) |	// 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
		(0 * SAI_xCR1_PRTCFG_0) |	// 0: free protocol
		(nodiv * SAI_xCR1_NODIV) |	// 1: no MCKDIV value
		((mckdiv * SAI_xCR1_MCKDIV_0) & SAI_xCR1_MCKDIV) |	// MCKDIV vale = 4 bits
		0;

#if WITHSAICLOCKFROMPIN
	PRINTF(PSTR("hardware_saiX_a_tx_b_rx_initialize_codec1: 1 SAIx MCKDIV=%lu, ARMSAIMCLK=%lu, EXTSAI_FREQ=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) EXTSAI_FREQ);
#elif WITHSAICLOCKFROMI2S
	PRINTF(PSTR("hardware_saiX_a_tx_b_rx_initialize_codec1: 2 SAIx MCKDIV=%lu, ARMSAIMCLK=%lu, PLLI2S_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLI2S_FREQ_OUT);
#else
	PRINTF(PSTR("hardware_saiX_a_tx_b_rx_initialize_codec1: 3 SAIx MCKDIV=%lu, ARMSAIMCLK=%lu, PLLSAI_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLSAI_FREQ_OUT);
#endif

	sai_A->CR1 =
		commoncr1 |
		(0 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: 0: audio sub-block in asynchronous mode.
		((master ? 0 : 2) * SAI_xCR1_MODE_0) |	// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;
	sai_B->CR1 =
		commoncr1 |
		(1 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio sub-block must be configured in slave mode
		((master ? 3 : 3) * SAI_xCR1_MODE_0) |		// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;

	// CR2 value
	const portholder_t commoncr2 =
		//(2 * SAI_xCR2_FTH_0) |
		0;
	sai_A->CR2 =
		commoncr2 |
		0;
	sai_B->CR2 =
		commoncr2 |
		0;
	// SLOTR value
	const portholder_t commonslotr =
		(0 * SAI_xSLOTR_SLOTSZ_0) |	// 00: The slot size is equivalent to the data size (specified in DS[3:0] in the SAI_xCR1 register).
		//SAI_xSLOTR_SLOTEN |			// all slots enabled
		//(3UL << 16) |
		//(1 * SAI_xSLOTR_FBOFF_0) | // slot offset - "1" for I2S 24 bit in 32 bit slot
		0;
	sai_A->SLOTR =
		((SLOTEN_TX_SAIAUDIO << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// TX slots enabled
		((NBSLOT_TX_SAIAUDIO - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;
	sai_B->SLOTR =
		((SLOTEN_RX_SAIAUDIO << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// RX slots enabled
		((NBSLOT_RX_SAIAUDIO - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;

	// FRCR value
	const portholder_t comm_frcr =
		((CODEC1_FRAMEBITS - 1) * SAI_xFRCR_FRL_0) |
		(1 * SAI_xFRCR_FSDEF) |		/* FS signal is a start of frame signal + channel side identification - must be set for I2S */
		((CODEC1_FRAMEBITS / 2 - 1) * SAI_xFRCR_FSALL_0) |
		(1 * SAI_xFRCR_FSOFF) |		/* 1: FS is asserted one bit before the first bit of the slot 0. Classic I2S form Philips Semiconductors. "0" value for Sony I2S specs. */
		(0 * SAI_xFRCR_FSPO) |	/* 0: канал с индексом 0 передается при "0" на WS - перывм. */
		0;
	// FRAME CONTROL REGISTER
	sai_A->FRCR =
		comm_frcr |
		0;
	sai_B->FRCR =
		comm_frcr |
		0;
}

static void hardware_sai_a_tx_b_rx_initialize_fpga(SAI_Block_TypeDef * sai_A, SAI_Block_TypeDef * sai_B, int master)
{
	sai_A->CR1 &= ~ SAI_xCR1_SAIEN;
	sai_B->CR1 &= ~ SAI_xCR1_SAIEN;

	// extclock = 24.576 MHz
	// if SAI_xCR1_NODIV == 1, ws=384 kHz
	//const uint32_t mckval = 0;	// divider = 1, ws = 96 kHz
	//const uint32_t mckval = 1;	// divider = 2, ws = 48 kHz
	//const uint32_t mckval = 2;	// divider = 4, ws = 24 kHz
	//const uint32_t mckval = 3;	// divider = 6, ws = 16 kHz
	//const uint32_t mckval = 4;	// divider = 8, ws = 12 kHz
	//
	// SAI_xCR1_CKSTR:
	// 0: Signals generated by the SAI change on SCK rising edge,
	//		while signals received by the SAI are sampled on the SCK falling edge.
	// 1: Signals generated by the SAI change on SCK falling edge,
	//		while signals received by the SAI are sampled on the SCK rising edge.
#if WITHSAICLOCKFROMPIN
	const uint_fast8_t nodiv = 0;
	const uint_fast8_t mckdiv = 2; //mckdivform(calcdivround_extsai(ARMSAIMCLK));
#elif WITHSAICLOCKFROMI2S
	//const uint_fast8_t nodiv = 0;
	//const uint_fast8_t mckdiv = mckdivform(calcdivround_plli2s(ARMSAIMCLK));
#else
	// from own PLL
	//const uint_fast8_t nodiv = 0;
	//const uint_fast8_t mckdiv = mckdivform(calcdivround_pllsai(ARMSAIMCLK));
#endif

	// CR1 value
	const portholder_t commoncr1 =
		(1 * SAI_xCR1_OUTDRIV) |	//
		//(0 * SAI_xCR1_MONO) |	// stereo MODE - with IQ pairs - see DMABUFFSIZE32
		(1 * SAI_xCR1_DMAEN) |	// 1: DMA enable
		(1 * SAI_xCR1_CKSTR) |	// 0: данные на выходе меняются по нарастающему фронту, 1: по спадающему
		(FPGAIF_SAI_CR1_DS * SAI_xCR1_DS_0) |	// 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
		(0 * SAI_xCR1_PRTCFG_0) |	// 0: free protocol
		(nodiv * SAI_xCR1_NODIV) |	// 1: no MCKDIV value
		((mckdiv * SAI_xCR1_MCKDIV_0) & SAI_xCR1_MCKDIV) |	// MCKDIV vale = 4 bits
		0;

#if WITHSAICLOCKFROMPIN
	//PRINTF(PSTR("hardware_sai1_slave_duplex_initialize_fpga: 1 SAI2 MCKDIV=%lu, ARMSAIMCLK=%lu, EXTSAI_FREQ=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) EXTSAI_FREQ);
#elif WITHSAICLOCKFROMI2S
	//PRINTF(PSTR("hardware_sai1_slave_duplex_initialize_fpga: 2 SAI2 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLI2S_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLI2S_FREQ_OUT);
#else
	//PRINTF(PSTR("hardware_sai1_slave_duplex_initialize_fpga: 3 SAI2 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLSAI_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLSAI_FREQ_OUT);
#endif

	sai_A->CR1 =
		commoncr1 |
		(0 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: 0: audio sub-block in asynchronous mode.
		((master ? 0 : 2) * SAI_xCR1_MODE_0) |	// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;
	sai_B->CR1 =
		commoncr1 |
		(1 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio sub-block must be configured in slave mode
		((master ? 3 : 3) * SAI_xCR1_MODE_0) |		// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;

	// CR2 value
	const portholder_t commoncr2 =
		//(2 * SAI_xCR2_FTH_0) |
		0;
	sai_A->CR2 =
		commoncr2 |
		0;
	sai_B->CR2 =
		commoncr2 |
		0;
	// SLOTR value
	const portholder_t commonslotr =
		(0 * SAI_xSLOTR_SLOTSZ_0) |	// 00: The slot size is equivalent to the data size (specified in DS[3:0] in the SAI_xCR1 register).
		//SAI_xSLOTR_SLOTEN |			// all slots enabled
		//(3UL << 16) |
		//(1 * SAI_xSLOTR_FBOFF_0) | // slot offset - "1" for I2S 24 bit in 32 bit slot
		0;
	sai_A->SLOTR =
		((SLOTEN_TX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// TX slots enabled
		((NBSLOT_TX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;
	sai_B->SLOTR =
		((SLOTEN_RX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// RX slots enabled
		((NBSLOT_RX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;

	// FRCR value
	const portholder_t comm_frcr =
		((WITHFPGAIF_FRAMEBITS - 1) * SAI_xFRCR_FRL_0) |
		(1 * SAI_xFRCR_FSDEF) |		/* FS signal is a start of frame signal + channel side identification - must be set for I2S */
		((WITHFPGAIF_FRAMEBITS / 2 - 1) * SAI_xFRCR_FSALL_0) |
		(1 * SAI_xFRCR_FSOFF) |		/* 1: FS is asserted one bit before the first bit of the slot 0. Classic I2S form Philips Semiconductors. "0" value for Sony I2S specs. */
		(0 * SAI_xFRCR_FSPO) |	/* 0: канал с индексом 0 передается при "0" на WS - перывм. */
		0;
	// FRAME CONTROL REGISTER
	sai_A->FRCR =
		comm_frcr |
		0;
	sai_B->FRCR =
		comm_frcr |
		0;
}

static void hardware_sai1_a_tx_b_rx_master_initialize_codec1(void)		/* инициализация SAI2 на STM32F4xx */
{
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI1EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI1EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */

	hardware_sai1_sai2_clock_selection();
	hardware_sai_a_tx_b_rx_initialize_codec1(SAI1_Block_A, SAI1_Block_B, 1);
	SAI1HW_INITIALIZE();
}

static void hardware_sai1_a_tx_b_rx_slave_initialize_codec1(void)		/* инициализация SAI2 на STM32F4xx */
{
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI1EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI1EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */

	hardware_sai1_sai2_clock_selection();
	hardware_sai_a_tx_b_rx_initialize_codec1(SAI1_Block_A, SAI1_Block_B, 0);
	SAI1HW_INITIALIZE();
}

#if WITHSAI2HW

static void hardware_sai2_a_tx_b_rx_master_initialize_codec1(void)		/* инициализация SAI2 на STM32F4xx */
{
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI2EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI2EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */

	hardware_sai1_sai2_clock_selection();
	hardware_sai_a_tx_b_rx_initialize_codec1(SAI2_Block_A, SAI2_Block_B, 1);
	SAI2HW_INITIALIZE();
}

static void hardware_sai2_a_tx_b_rx_slave_initialize_fpga(void)		/* инициализация SAI1 */
{
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI2EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_SAI2LPEN; //подать тактирование
	(void) RCC->MP_APB2LPENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI2EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */

	hardware_sai1_sai2_clock_selection();
	hardware_sai_a_tx_b_rx_initialize_fpga(SAI2_Block_A, SAI2_Block_B, 0);
	SAI2HW_INITIALIZE();
}

static void hardware_sai2_a_tx_b_rx_master_initialize_fpga(void)		/* инициализация SAI2 */
{
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI2EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_SAI2LPEN; //подать тактирование
	(void) RCC->MP_APB2LPENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI2EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */

	hardware_sai1_sai2_clock_selection();
	hardware_sai_a_tx_b_rx_initialize_fpga(SAI2_Block_A, SAI2_Block_B, 1);
	SAI2HW_INITIALIZE();
}

static void hardware_sai2_a_enable_codec1(uint_fast8_t state)		/* разрешение работы SAI2 на STM32F4xx */
{
	// при dual watch используется SAI2, но
	// через него не передаются данные.
	// Для работы синхронизации запукаются обе части - и приём и передача - в SAI2

	if (state != 0)
	{
		SAI2_Block_A->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

static void hardware_sai2_b_enable_codec1(uint_fast8_t state)		/* разрешение работы SAI2 на STM32F4xx */
{
	// при dual watch используется SAI2, но
	// через него не передаются данные.
	// Для работы синхронизации запукаются обе части - и приём и передача - в SAI2

	if (state != 0)
	{
		SAI2_Block_B->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

#endif /* WITHSAI2HW */

#endif /* WITHSAI1HW || WITHSAI2HW || WITHSAI3HW || WITHSAI4HW */

#if WITHSAI1HW

// DMA по приему SAI1 - обработчик прерывания
// RX	SAI1_B	DMA2	Stream 5	Channel 0
// SAI1_B_RX
void RAMFUNC_NONILINE DMA2_Stream5_IRQHandler_fpga_rx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF5) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF5;	// Clear TC interrupt flag соответствующий stream

		const uint_fast8_t b = (DMA2_Stream5->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			save_dmabuffer32rx(stm32_dmaswap(& DMA2_Stream5->M0AR, dma_invalidate32rx(allocate_dmabuffer32rx())));
		}
		else
		{
			save_dmabuffer32rx(stm32_dmaswap(& DMA2_Stream5->M1AR, dma_invalidate32rx(allocate_dmabuffer32rx())));
		}
	}

	//DMAERR(DMA2, DMA2_Stream5, HISR, HIFCR, DMA_HISR_TEIF5, DMA_HIFCR_CTEIF5);
	HANDLEERRORS(2, 5, H);
}

// DMA по передаче SAI1 - обработчик прерывания
// TX	SAI1_A	DMA2	Stream 1	Channel 0
// Use dcache_clean
void DMA2_Stream1_IRQHandler_fpga_tx(void)
{
	if ((DMA2->LISR & DMA_LISR_TCIF1) != 0)
	{
		DMA2->LIFCR = DMA_LIFCR_CTCIF1;	// Clear TC interrupt flag

		const uint_fast8_t b = (DMA2_Stream1->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			release_dmabuffer32tx(stm32_dmaswap(& DMA2_Stream1->M0AR, dma_flush32tx(getfilled_dmabuffer32tx())));
		}
		else
		{
			release_dmabuffer32tx(stm32_dmaswap(& DMA2_Stream1->M1AR, dma_flush32tx(getfilled_dmabuffer32tx())));
		}
	}

	//DMAERR(DMA2, DMA2_Stream1, LISR, LIFCR, DMA_LISR_TEIF1, DMA_LIFCR_CTEIF1);
	HANDLEERRORS(2, 1, L);
}

// DMA по передаче SAI1 - инициализация
// TX	SAI1_A	DMA2	Stream 1	Channel 0
// Use dcache_clean
static void DMA_SAI1_A_TX_initialize_fpga(void)
{
	/* SAI1_A - Stream1, Channel0 */ 
	/* DMA для передачи по I2S2*/
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream1->PAR = (uintptr_t) & SAI1_Block_A->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream1->PAR = (uintptr_t) & SAI1_Block_A->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 0;
	DMA2_Stream1->PAR = (uintptr_t) & SAI1_Block_A->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream1->M0AR = dma_flush32tx(allocate_dmabuffer32tx());
	DMA2_Stream1->M1AR = dma_flush32tx(allocate_dmabuffer32tx());
	DMA2_Stream1->NDTR = (DMA2_Stream1->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32TX * DMA_SxNDT_0);

	DMA2_Stream1->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream1->CR =
		ch * DMA_SxCR_CHSEL_0 | //канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		1 * DMA_SxCR_DIR_0 | //направление - память - периферия
		1 * DMA_SxCR_MINC | //инкремент памяти
		2 * DMA_SxCR_MSIZE_0 | //длина в памяти - 32 bit
		2 * DMA_SxCR_PSIZE_0 | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT | // M0AR selected
		1 * DMA_SxCR_DBM | // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel9->CCR = 87 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI1_A
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->LIFCR = DMA_LISR_TCIF1 | DMA_LISR_TEIF1;	// Clear TC interrupt flag
	DMA2_Stream1->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream1_IRQn, DMA2_Stream1_IRQHandler_fpga_tx);

	DMA2_Stream1->CR |= DMA_SxCR_EN;
}

/* DMA для прёма по SAI_1_B  - инициализация */
// RX	SAI1_B	DMA2	Stream 5	Channel 0
static void DMA_SAI1_B_RX_initialize_fpga(void)
{
	/* SAI1_B - Stream5, Channel0 */ 
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;

	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream5->PAR = (uintptr_t) & SAI1_Block_B->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;

	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream5->PAR = (uintptr_t) & SAI1_Block_B->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 0;
	DMA2_Stream5->PAR = (uintptr_t) & SAI1_Block_B->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream5->M0AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMA2_Stream5->M1AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMA2_Stream5->NDTR = (DMA2_Stream5->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32RX * DMA_SxNDT_0);

	DMA2_Stream5->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode

	DMA2_Stream5->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		2 * DMA_SxCR_MSIZE_0 | //длина в памяти - 32 bit
		2 * DMA_SxCR_PSIZE_0 | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |	// M0AR selected
		1 * DMA_SxCR_DBM |	 // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel13->CCR = 88 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI1_B
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = (DMA_HIFCR_CTCIF5 /* | DMA_HIFCR_CTEIF5 */);	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream5->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream5_IRQn, DMA2_Stream5_IRQHandler_fpga_rx);

	DMA2_Stream5->CR |= DMA_SxCR_EN;
}

static void hardware_sai1_master_duplex_initialize_v3d_fpga(void)		/* инициализация SAI1 на STM32F4xx */
{
	hardware_sai1_sai2_clock_selection();

	// Теперь настроим модуль SAI.
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI1EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_SAI1LPEN; //подать тактирование
	(void) RCC->MP_APB2LPENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI1EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */
	

	SAI1_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	SAI1_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;

	// extclock = 24.576 MHz
	// if SAI_xCR1_NODIV == 1, ws=384 kHz
	//const uint32_t mckval = 0;	// divider = 1, ws = 96 kHz
	//const uint32_t mckval = 1;	// divider = 2, ws = 48 kHz
	//const uint32_t mckval = 2;	// divider = 4, ws = 24 kHz
	//const uint32_t mckval = 3;	// divider = 6, ws = 16 kHz
	//const uint32_t mckval = 4;	// divider = 8, ws = 12 kHz

	// SAI_xCR1_CKSTR:
	// 0: Signals generated by the SAI change on SCK rising edge, 
	//		while signals received by the SAI are sampled on the SCK falling edge.
	// 1: Signals generated by the SAI change on SCK falling edge, 
	//		while signals received by the SAI are sampled on the SCK rising edge.

	const uint_fast8_t nodiv = 0;
#if WITHSAICLOCKFROMPIN
	const uint_fast8_t mckdiv = mckdivform(calcdivround_extsai(ARMSAIMCLK));
#elif WITHSAICLOCKFROMI2S
	const uint_fast8_t mckdiv = mckdivform(calcdivround_plli2s(ARMSAIMCLK));
#else
		// from own PLL
	const uint_fast8_t mckdiv = mckdivform(calcdivround_pllsai(ARMSAIMCLK));
#endif
		
	// CR1 value
	const portholder_t commoncr1 =
		(1 * SAI_xCR1_OUTDRIV) |	//
		//(0 * SAI_xCR1_MONO) |	// stereo MODE - with IQ pairs - see DMABUFFSIZE32
		(1 * SAI_xCR1_DMAEN) |	// 1: DMA enable 
		(1 * SAI_xCR1_CKSTR) |	// 0: данные на выходе меняются по нарастающему фронту, 1: по спадающему
		(7 * SAI_xCR1_DS_0) |	// 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
		(0 * SAI_xCR1_PRTCFG_0) |	// 0: free protocol
		(nodiv * SAI_xCR1_NODIV) |	// 1: no MCKDIV value
		((mckdiv * SAI_xCR1_MCKDIV_0) & SAI_xCR1_MCKDIV) |	// MCKDIV vale = 4 bits
		0;

#if WITHSAICLOCKFROMPIN
	PRINTF(PSTR("hardware_sai1_master_duplex_initialize_fpga: 1 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, EXTSAI_FREQ=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) EXTSAI_FREQ);
#elif WITHSAICLOCKFROMI2S
	PRINTF(PSTR("hardware_sai1_master_duplex_initialize_fpga: 2 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLI2S_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLI2S_FREQ_OUT);
#else
	PRINTF(PSTR("hardware_sai1_master_duplex_initialize_fpga: 3 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLSAI_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLSAI_FREQ_OUT);
#endif

	// v3d specific
	SAI1_Block_A->CR1 = 
		commoncr1 |
		(1 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: 0: audio sub-block in asynchronous mode.
		(0 * SAI_xCR1_MODE_0) |	// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;
	SAI1_Block_B->CR1 =
		commoncr1 |
		(0 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio sub-block must be configured in slave mode
		(1 * SAI_xCR1_MODE_0) |		// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;

	// CR2 value
	const portholder_t commoncr2 =
		//(2 * SAI_xCR2_FTH_0) |
		0;
	SAI1_Block_A->CR2 =
		commoncr2 |
		0;
	SAI1_Block_B->CR2 =
		commoncr2 |
		0;
	// SLOTR value
	const portholder_t commonslotr =
		(0 * SAI_xSLOTR_SLOTSZ_0) |	// 00: The slot size is equivalent to the data size (specified in DS[3:0] in the SAI_xCR1 register).
		//SAI_xSLOTR_SLOTEN |			// all slots enabled
		//(3UL << 16) |
		//(1 * SAI_xSLOTR_FBOFF_0) | // slot offset - "1" for I2S 24 bit in 32 bit slot
		0;
	SAI1_Block_A->SLOTR =
		((SLOTEN_TX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// TX slots enabled
		((NBSLOT_TX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;
	SAI1_Block_B->SLOTR =
		((SLOTEN_RX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// RX slots enabled
		((NBSLOT_RX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;

	// FRCR value
	const portholder_t comm_frcr =
		((WITHFPGAIF_FRAMEBITS - 1) * SAI_xFRCR_FRL_0) |
		(1 * SAI_xFRCR_FSDEF) |		/* FS signal is a start of frame signal + channel side identification - must be set for I2S */
		((WITHFPGAIF_FRAMEBITS / 2 - 1) * SAI_xFRCR_FSALL_0) |
		(1 * SAI_xFRCR_FSOFF) |		/* 1: FS is asserted one bit before the first bit of the slot 0. Classic I2S form Philips Semiconductors. "0" value for Sony I2S specs. */
		(0 * SAI_xFRCR_FSPO) |	/* 0: канал с индексом 0 передается при "0" на WS - перывм. */
		0;
	// FRAME CONTROL REGISTER
	SAI1_Block_A->FRCR =
		comm_frcr |
		0;
	SAI1_Block_B->FRCR =
		comm_frcr |
		0;

	SAI1HW_INITIALIZE();
}

static void hardware_sai1_master_duplex_initialize_fpga(void)		/* инициализация SAI1 на STM32F4xx */
{
	hardware_sai1_sai2_clock_selection();

	// Теперь настроим модуль SAI.
#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI1EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_SAI1LPEN; //подать тактирование
	(void) RCC->MP_APB2LPENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI1EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */


	SAI1_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	SAI1_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;

	// extclock = 24.576 MHz
	// if SAI_xCR1_NODIV == 1, ws=384 kHz
	//const uint32_t mckval = 0;	// divider = 1, ws = 96 kHz
	//const uint32_t mckval = 1;	// divider = 2, ws = 48 kHz
	//const uint32_t mckval = 2;	// divider = 4, ws = 24 kHz
	//const uint32_t mckval = 3;	// divider = 6, ws = 16 kHz
	//const uint32_t mckval = 4;	// divider = 8, ws = 12 kHz

	// SAI_xCR1_CKSTR:
	// 0: Signals generated by the SAI change on SCK rising edge,
	//		while signals received by the SAI are sampled on the SCK falling edge.
	// 1: Signals generated by the SAI change on SCK falling edge,
	//		while signals received by the SAI are sampled on the SCK rising edge.

	const uint_fast8_t nodiv = 0;
#if WITHSAICLOCKFROMPIN
	const uint_fast8_t mckdiv = mckdivform(calcdivround_extsai(ARMSAIMCLK));
#elif WITHSAICLOCKFROMI2S
	const uint_fast8_t mckdiv = mckdivform(calcdivround_plli2s(ARMSAIMCLK));
#else
		// from own PLL
	const uint_fast8_t mckdiv = mckdivform(calcdivround_pllsai(ARMSAIMCLK));
#endif

	// CR1 value
	const portholder_t commoncr1 =
		(1 * SAI_xCR1_OUTDRIV) |	//
		//(0 * SAI_xCR1_MONO) |	// stereo MODE - with IQ pairs - see DMABUFFSIZE32
		(1 * SAI_xCR1_DMAEN) |	// 1: DMA enable
		(1 * SAI_xCR1_CKSTR) |	// 0: данные на выходе меняются по нарастающему фронту, 1: по спадающему
		(FPGAIF_SAI_CR1_DS * SAI_xCR1_DS_0) |	// 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
		(0 * SAI_xCR1_PRTCFG_0) |	// 0: free protocol
		(nodiv * SAI_xCR1_NODIV) |	// 1: no MCKDIV value
		((mckdiv * SAI_xCR1_MCKDIV_0) & SAI_xCR1_MCKDIV) |	// MCKDIV vale = 4 bits
		0;

#if WITHSAICLOCKFROMPIN
	PRINTF(PSTR("hardware_sai1_master_duplex_initialize_fpga: 1 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, EXTSAI_FREQ=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) EXTSAI_FREQ);
#elif WITHSAICLOCKFROMI2S
	PRINTF(PSTR("hardware_sai1_master_duplex_initialize_fpga: 2 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLI2S_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLI2S_FREQ_OUT);
#else
	PRINTF(PSTR("hardware_sai1_master_duplex_initialize_fpga: 3 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLSAI_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLSAI_FREQ_OUT);
#endif

	SAI1_Block_A->CR1 =
		commoncr1 |
		(0 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: 0: audio sub-block in asynchronous mode.
		(0 * SAI_xCR1_MODE_0) |	// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;
	SAI1_Block_B->CR1 = 
		commoncr1 |
		(1 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio sub-block must be configured in slave mode
		(3 * SAI_xCR1_MODE_0) |		// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;

	// CR2 value
	const portholder_t commoncr2 =
		//(2 * SAI_xCR2_FTH_0) |
		0;
	SAI1_Block_A->CR2 = 
		commoncr2 |
		0;
	SAI1_Block_B->CR2 = 
		commoncr2 |
		0;
	// SLOTR value
	const portholder_t commonslotr =
		(0 * SAI_xSLOTR_SLOTSZ_0) |	// 00: The slot size is equivalent to the data size (specified in DS[3:0] in the SAI_xCR1 register).
		//SAI_xSLOTR_SLOTEN |			// all slots enabled
		//(3UL << 16) |
		//(1 * SAI_xSLOTR_FBOFF_0) | // slot offset - "1" for I2S 24 bit in 32 bit slot
		0;
	SAI1_Block_A->SLOTR = 
		((SLOTEN_TX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// TX slots enabled
		((NBSLOT_TX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;
	SAI1_Block_B->SLOTR = 
		((SLOTEN_RX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// RX slots enabled
		((NBSLOT_RX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;

	// FRCR value
	const portholder_t comm_frcr =
		((WITHFPGAIF_FRAMEBITS - 1) * SAI_xFRCR_FRL_0) |
		(1 * SAI_xFRCR_FSDEF) |		/* FS signal is a start of frame signal + channel side identification - must be set for I2S */
		((WITHFPGAIF_FRAMEBITS / 2 - 1) * SAI_xFRCR_FSALL_0) |
		(1 * SAI_xFRCR_FSOFF) |		/* 1: FS is asserted one bit before the first bit of the slot 0. Classic I2S form Philips Semiconductors. "0" value for Sony I2S specs. */
		(0 * SAI_xFRCR_FSPO) |	/* 0: канал с индексом 0 передается при "0" на WS - перывм. */
		0;
	// FRAME CONTROL REGISTER
	SAI1_Block_A->FRCR =
		comm_frcr |
		0;
	SAI1_Block_B->FRCR =
		comm_frcr |
		0;

	SAI1HW_INITIALIZE();
}

static void hardware_sai1_slave_duplex_initialize_fpga(void)		/* инициализация SAI1 на STM32F4xx */
{
	hardware_sai1_sai2_clock_selection();

#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI1EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_SAI1LPEN; //подать тактирование
	(void) RCC->MP_APB2LPENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI1EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */
	
	SAI1_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	SAI1_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;

	// extclock = 24.576 MHz
	// if SAI_xCR1_NODIV == 1, ws=384 kHz
	//const uint32_t mckval = 0;	// divider = 1, ws = 96 kHz
	//const uint32_t mckval = 1;	// divider = 2, ws = 48 kHz
	//const uint32_t mckval = 2;	// divider = 4, ws = 24 kHz
	//const uint32_t mckval = 3;	// divider = 6, ws = 16 kHz
	//const uint32_t mckval = 4;	// divider = 8, ws = 12 kHz
	//
	// SAI_xCR1_CKSTR:
	// 0: Signals generated by the SAI change on SCK rising edge, 
	//		while signals received by the SAI are sampled on the SCK falling edge.
	// 1: Signals generated by the SAI change on SCK falling edge, 
	//		while signals received by the SAI are sampled on the SCK rising edge.
	//const uint_fast8_t nodiv = 0;
#if WITHSAICLOCKFROMPIN
	//const uint_fast8_t mckdiv = mckdivform(calcdivround_extsai(ARMSAIMCLK));
#elif WITHSAICLOCKFROMI2S
	//const uint_fast8_t mckdiv = mckdivform(calcdivround_plli2s(ARMSAIMCLK));
#else
		// from own PLL
	//const uint_fast8_t mckdiv = mckdivform(calcdivround_pllsai(ARMSAIMCLK));
#endif

	// CR1 value
	const portholder_t commoncr1 =
		(1 * SAI_xCR1_OUTDRIV) |	//
		//(0 * SAI_xCR1_MONO) |	// stereo MODE - with IQ pairs - see DMABUFFSIZE32
		(1 * SAI_xCR1_DMAEN) |	// 1: DMA enable 
		(1 * SAI_xCR1_CKSTR) |	// 0: данные на выходе меняются по нарастающему фронту, 1: по спадающему
		(FPGAIF_SAI_CR1_DS * SAI_xCR1_DS_0) |	// 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
		(0 * SAI_xCR1_PRTCFG_0) |	// 0: free protocol
		//(nodiv * SAI_xCR1_NODIV) |	// 1: no MCKDIV value
		//((mckdiv * SAI_xCR1_MCKDIV_0) & SAI_xCR1_MCKDIV) |	// MCKDIV vale = 4 bits
		0;

#if WITHSAICLOCKFROMPIN
	//PRINTF(PSTR("hardware_sai1_slave_duplex_initialize_fpga: 1 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, EXTSAI_FREQ=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) EXTSAI_FREQ);
#elif WITHSAICLOCKFROMI2S
	//PRINTF(PSTR("hardware_sai1_slave_duplex_initialize_fpga: 2 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLI2S_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLI2S_FREQ_OUT);
#else
	//PRINTF(PSTR("hardware_sai1_slave_duplex_initialize_fpga: 3 SAI1 MCKDIV=%lu, ARMSAIMCLK=%lu, PLLSAI_FREQ_OUT=%lu\n"), (unsigned long) mckdiv, (unsigned long) ARMSAIMCLK, (unsigned long) PLLSAI_FREQ_OUT);
#endif

	SAI1_Block_A->CR1 = 
		commoncr1 |
		(0 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: 0: audio sub-block in asynchronous mode.
		(2 * SAI_xCR1_MODE_0) |	// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;
	SAI1_Block_B->CR1 = 
		commoncr1 |
		(1 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio sub-block must be configured in slave mode
		(3 * SAI_xCR1_MODE_0) |		// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;

	// CR2 value
	const portholder_t commoncr2 =
		//(2 * SAI_xCR2_FTH_0) |
		0;
	SAI1_Block_A->CR2 = 
		commoncr2 |
		0;
	SAI1_Block_B->CR2 = 
		commoncr2 |
		0;
	// SLOTR value
	const portholder_t commonslotr =
		(0 * SAI_xSLOTR_SLOTSZ_0) |	// 00: The slot size is equivalent to the data size (specified in DS[3:0] in the SAI_xCR1 register).
		//SAI_xSLOTR_SLOTEN |			// all slots enabled
		//(3UL << 16) |
		//(1 * SAI_xSLOTR_FBOFF_0) | // slot offset - "1" for I2S 24 bit in 32 bit slot
		0;
	SAI1_Block_A->SLOTR = 
		((SLOTEN_TX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// TX slots enabled
		((NBSLOT_TX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;
	SAI1_Block_B->SLOTR = 
		((SLOTEN_RX_SAIFPGA << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// RX slots enabled
		((NBSLOT_RX_SAIFPGA - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		commonslotr |
		0;

	// FRCR value
	const portholder_t comm_frcr =
		((WITHFPGAIF_FRAMEBITS - 1) * SAI_xFRCR_FRL_0) |
		(1 * SAI_xFRCR_FSDEF) |		/* FS signal is a start of frame signal + channel side identification - must be set for I2S */
		((WITHFPGAIF_FRAMEBITS / 2 - 1) * SAI_xFRCR_FSALL_0) |
		(1 * SAI_xFRCR_FSOFF) |		/* 1: FS is asserted one bit before the first bit of the slot 0. Classic I2S form Philips Semiconductors. "0" value for Sony I2S specs. */
		(0 * SAI_xFRCR_FSPO) |	/* 0: канал с индексом 0 передается при "0" на WS - перывм. */
		0;
	// FRAME CONTROL REGISTER
	SAI1_Block_A->FRCR =
		comm_frcr |
		0;
	SAI1_Block_B->FRCR =
		comm_frcr |
		0;

	//PRINTF(PSTR("SAI1_Block_A->CR1=0X%08lX;\n"), SAI1_Block_A->CR1);
	//PRINTF(PSTR("SAI1_Block_A->CR2=0X%08lX;\n"), SAI1_Block_A->CR2);
	//PRINTF(PSTR("SAI1_Block_A->SLOTR=0X%08lX;\n"), SAI1_Block_A->SLOTR);
	//PRINTF(PSTR("SAI1_Block_A->FRCR=0X%08lX;\n"), SAI1_Block_A->FRCR);

	//PRINTF(PSTR("SAI1_Block_B->CR1=0X%08lX;\n"), SAI1_Block_B->CR1);
	//PRINTF(PSTR("SAI1_Block_B->CR2=0X%08lX;\n"), SAI1_Block_B->CR2);
	//PRINTF(PSTR("SAI1_Block_B->SLOTR=0X%08lX;\n"), SAI1_Block_B->SLOTR);
	//PRINTF(PSTR("SAI1_Block_B->FRCR=0X%08lX;\n"), SAI1_Block_B->FRCR);

	SAI1HW_INITIALIZE();
}

static void hardware_sai1_a_enable_fpga(uint_fast8_t state)		/* разрешение работы SAI1 на STM32F4xx */
{
	if (state != 0)
	{
		SAI1_Block_A->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI1_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

static void hardware_sai1_b_enable_fpga(uint_fast8_t state)		/* разрешение работы SAI1 на STM32F4xx */
{
	if (state != 0)
	{
		SAI1_Block_B->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI1_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

#endif /* WITHSAI1HW */

#if WITHSAI2HW

#if WITHFPGARTS_FRAMEBITS == 32

	#define SAI2_RTS_DMA_SxCR_xSIZE		0x01uL	// 01: half-word (16-bit)

#else /*  WITHFPGARTS_FRAMEBITS == 64 */

	// 2*32, 2*24
	#define SAI2_RTS_DMA_SxCR_xSIZE		0x02uL	// 10: word (32-bit)

#endif /*  CODEC1_FRAMEBITS == 64 */

// DMA по приему SAI2 - обработчик прерывания
// RX	SAI2_B	DMA2	Stream7	Channel 3
void RAMFUNC_NONILINE DMA2_Stream7_IRQHandler_codec1_rx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF7) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF7;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_B->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream7->CR & DMA_SxCR_CT) != 0;


		if (b != 0)
		{
			const uintptr_t addr = DMA2_Stream7->M0AR;
			DMA2_Stream7->M0AR = dma_invalidate16rx(allocate_dmabuffer16rx());
			save_dmabuffer16rx(addr);		// помещается в очередь
		}
		else
		{
			const uintptr_t addr = DMA2_Stream7->M1AR;
			DMA2_Stream7->M1AR = dma_invalidate16rx(allocate_dmabuffer16rx());
			save_dmabuffer16rx(addr);
		}
	}

	//DMAERR(DMA2, DMA2_Stream7, HISR, HIFCR, DMA_HISR_TEIF7, DMA_HIFCR_CTEIF7);
	HANDLEERRORS(2, 7, H);
}

// DMA по приему SAI2 - обработчик прерывания
// RX	SAI2_B	DMA2	Stream7	Channel 3
void RAMFUNC_NONILINE DMA2_Stream7_IRQHandler_fpga_rx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF7) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF7;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_B->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream7->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			const uintptr_t addr = DMA2_Stream7->M0AR;
			DMA2_Stream7->M0AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
			save_dmabuffer32rx(addr);
		}
		else
		{
			const uintptr_t addr = DMA2_Stream7->M1AR;
			DMA2_Stream7->M1AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
			save_dmabuffer32rx(addr);
		}
	}

	//DMAERR(DMA2, DMA2_Stream7, HISR, HIFCR, DMA_HISR_TEIF7, DMA_HIFCR_CTEIF7);
	HANDLEERRORS(2, 7, H);
}

// DMA по приему SAI2 - обработчик прерывания
// RX	SAI2_B	DMA2	Stream7	Channel 3
void RAMFUNC_NONILINE DMA2_Stream7_IRQHandler_fpga_rts192_rx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF7) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF7;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_B->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream7->CR & DMA_SxCR_CT) != 0;
		if (b != 0)
		{
			const uintptr_t addr = DMA2_Stream7->M0AR;
			DMA2_Stream7->M0AR = dma_invalidate32rts192(allocate_dmabuffer32rts192());
			save_dmabuffer32rts192(addr);
		}
		else
		{
			const uintptr_t addr = DMA2_Stream7->M1AR;
			DMA2_Stream7->M1AR = dma_invalidate32rts192(allocate_dmabuffer32rts192());
			save_dmabuffer32rts192(addr);
		}
	}

	//DMAERR(DMA2, DMA2_Stream7, HISR, HIFCR, DMA_HISR_TEIF7, DMA_HIFCR_CTEIF7);
	HANDLEERRORS(2, 7, H);
}

// DMA по приему SAI2 - обработчик прерывания
// RX	SAI2_B	DMA2	Stream7	Channel 3
void RAMFUNC_NONILINE DMA2_Stream7_IRQHandler_wfm_rx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF7) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF7;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_B->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream7->CR & DMA_SxCR_CT) != 0;


		if (b != 0)
		{
			const uintptr_t addr = DMA2_Stream7->M0AR;
			DMA2_Stream7->M0AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
			save_dmabuffer32rx(addr);
		}
		else
		{
			const uintptr_t addr = DMA2_Stream7->M1AR;
			DMA2_Stream7->M1AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
			save_dmabuffer32rx(addr);
		}
	}

	//DMAERR(DMA2, DMA2_Stream7, HISR, HIFCR, DMA_HISR_TEIF7, DMA_HIFCR_CTEIF7);
	HANDLEERRORS(2, 7, H);
}

// TX	SAI2_A	DMA2	Stream 4	Channel 3
// Use dcache_clean
void DMA2_Stream4_IRQHandler_codec1_tx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF4) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_A->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream4->CR & DMA_SxCR_CT) != 0;


		if (b != 0)
		{
			release_dmabuffer16tx(DMA2_Stream4->M0AR);
			DMA2_Stream4->M0AR = dma_flush16tx(getfilled_dmabuffer16tx());
		}
		else
		{
			release_dmabuffer16tx(DMA2_Stream4->M1AR);
			DMA2_Stream4->M1AR = dma_flush16tx(getfilled_dmabuffer16tx());
		}
	}

	//DMAERR(DMA2, DMA2_Stream4, HISR, HIFCR, DMA_HISR_TEIF4, DMA_HIFCR_CTEIF4);
	HANDLEERRORS(2, 4, H);
}

// TX	SAI2_A	DMA2	Stream 4	Channel 3
// Use dcache_clean
void DMA2_Stream4_IRQHandler_fpga_tx(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF4) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_A->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream4->CR & DMA_SxCR_CT) != 0;


		if (b != 0)
		{
			release_dmabuffer32tx(DMA2_Stream4->M0AR);
			DMA2_Stream4->M0AR = dma_flush32tx(getfilled_dmabuffer32tx());
		}
		else
		{
			release_dmabuffer32tx(DMA2_Stream4->M1AR);
			DMA2_Stream4->M1AR =  dma_flush32tx(getfilled_dmabuffer32tx());
		}
	}

	//DMAERR(DMA2, DMA2_Stream4, HISR, HIFCR, DMA_HISR_TEIF4, DMA_HIFCR_CTEIF4);
	HANDLEERRORS(2, 4, H);
}

// TX	SAI2_A	DMA2	Stream 4	Channel 3
// Use dcache_clean
void DMA2_Stream4_IRQHandler_32tx_sub(void)
{
	// проверка условия может потребоваться при добавлении обработчика ошибки
	if ((DMA2->HISR & DMA_HISR_TCIF4) != 0)
	{
		DMA2->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream
		ASSERT((SAI2_Block_A->SR & SAI_xSR_OVRUDR_Msk) == 0);
		const uint_fast8_t b = (DMA2_Stream4->CR & DMA_SxCR_CT) != 0;


		if (b != 0)
		{
			release_dmabuffer32tx_sub(DMA2_Stream4->M0AR);
			DMA2_Stream4->M0AR = dma_flush32tx_sub(getfilled_dmabuffer32tx_sub());
		}
		else
		{
			release_dmabuffer32tx_sub(DMA2_Stream4->M1AR);
			DMA2_Stream4->M1AR = dma_flush32tx_sub(getfilled_dmabuffer32tx_sub());
		}
	}

	//DMAERR(DMA2, DMA2_Stream4, HISR, HIFCR, DMA_HISR_TEIF4, DMA_HIFCR_CTEIF4);
	HANDLEERRORS(2, 4, H);
}

// TX	SAI2_A	DMA2	Stream 4	Channel 3
// Use dcache_clean
static void DMA_SAI2_A_TX_initialize_32TXSUB(void)
{

#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 3;
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream4->M0AR = dma_flush32tx_sub(allocate_dmabuffer32tx_sub());
	DMA2_Stream4->M1AR = dma_flush32tx_sub(allocate_dmabuffer32tx_sub());
	DMA2_Stream4->NDTR = (DMA2_Stream4->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32TXSUB * DMA_SxNDT_0);

	DMA2_Stream4->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream4->CR =
		ch * DMA_SxCR_CHSEL_0 | //канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		1 * DMA_SxCR_DIR_0 | //направление - память - периферия
		1 * DMA_SxCR_MINC | //инкремент памяти
		2 * DMA_SxCR_MSIZE_0 | //длина в памяти - 32 bit
		2 * DMA_SxCR_PSIZE_0 | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT | // M0AR selected
		1 * DMA_SxCR_DBM | // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel12->CCR = 89 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_A
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream4->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream4_IRQn, DMA2_Stream4_IRQHandler_32tx_sub);

	DMA2_Stream4->CR |= DMA_SxCR_EN;
}

// TX	SAI2_A	DMA2	Stream 4	Channel 3
// Use dcache_clean
static void DMA_SAI2_A_TX_initialize_codec1(void)
{
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 3;
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream4->M0AR = dma_flush16tx(allocate_dmabuffer16tx());
	DMA2_Stream4->M1AR = dma_flush16tx(allocate_dmabuffer16tx());
	DMA2_Stream4->NDTR = (DMA2_Stream4->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE16TX * DMA_SxNDT_0);

	DMA2_Stream4->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream4->CR =
		ch * DMA_SxCR_CHSEL_0 | //канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		1 * DMA_SxCR_DIR_0 | //направление - память - периферия
		1 * DMA_SxCR_MINC | //инкремент памяти
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) | //длина в памяти - 16 bit
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos) | //длина в DR - 16 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT | // M0AR selected
		1 * DMA_SxCR_DBM | // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel12->CCR = 89 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_A
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream4->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream4_IRQn, DMA2_Stream4_IRQHandler_codec1_tx);

	DMA2_Stream4->CR |= DMA_SxCR_EN;
}

// TX	SAI2_A	DMA2	Stream 4	Channel 3
// Use dcache_clean
static void DMA_SAI2_A_TX_initialize_fpga(const buf_vtable_t * vtbl)
{
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	const uint_fast8_t ch = 3;
	DMA2_Stream4->PAR = (uintptr_t) & SAI2_Block_A->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream4->M0AR =  dma_flush32tx(allocate_dmabuffer32tx());
	DMA2_Stream4->M1AR =  dma_flush32tx(allocate_dmabuffer32tx());
	DMA2_Stream4->NDTR = (DMA2_Stream4->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32TX * DMA_SxNDT_0);

	DMA2_Stream4->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream4->CR =
		ch * DMA_SxCR_CHSEL_0 | //канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		1 * DMA_SxCR_DIR_0 | //направление - память - периферия
		1 * DMA_SxCR_MINC | //инкремент памяти
		(FPGAIF_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) | //длина в памяти - 32 bit
		(FPGAIF_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos) | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT | // M0AR selected
		1 * DMA_SxCR_DBM | // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel12->CCR = 89 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_A
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = DMA_HIFCR_CTCIF4;	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream4->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream4_IRQn, DMA2_Stream4_IRQHandler_fpga_tx);

	DMA2_Stream4->CR |= DMA_SxCR_EN;
}

/* DMA для прёма по SAI_2_B  - инициализация */
//	RX	SAI2_B	DMA2	Stream7	Channel 0	
static void DMA_SAI2_B_RX_initialize_RTS192(void)
{
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	/* DMA2	Stream7	Channel 0 */
	const uint_fast8_t ch = 0;
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream7->M0AR = dma_invalidate32rts192(allocate_dmabuffer32rts192());
	DMA2_Stream7->M1AR = dma_invalidate32rts192(allocate_dmabuffer32rts192());
	DMA2_Stream7->NDTR = (DMA2_Stream7->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32RTS192 * DMA_SxNDT_0);

	DMA2_Stream7->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream7->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		2 * DMA_SxCR_MSIZE_0 | //длина в памяти - 32 bit
		2 * DMA_SxCR_PSIZE_0 | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |	// M0AR selected
		1 * DMA_SxCR_DBM |	 // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel15->CCR = 90 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_B
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = (DMA_HIFCR_CTCIF7 /*| DMA_HIFCR_CTEIF7 */);	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream7->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream7_IRQn, DMA2_Stream7_IRQHandler_fpga_rts192_rx);

	DMA2_Stream7->CR |= DMA_SxCR_EN;
}

/* DMA для прёма по SAI_2_B  - инициализация */
//	RX	SAI2_B	DMA2	Stream7	Channel 0	
static void DMA_SAI2_B_RX_initialize_codec1(void)
{
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#else /* CPUSTYLE_STM32MP1 */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	/* DMA2	Stream7	Channel 0 */
	const uint_fast8_t ch = 0;
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream7->M0AR = dma_invalidate16rx(allocate_dmabuffer16rx());
	DMA2_Stream7->M1AR = dma_invalidate16rx(allocate_dmabuffer16rx());
	DMA2_Stream7->NDTR = (DMA2_Stream4->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE16RX * DMA_SxNDT_0);

	DMA2_Stream7->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream7->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) | //длина в памяти - 16/32 bit
		(CODEC1_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos)  | //длина в DR - 16/32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |	// M0AR selected
		1 * DMA_SxCR_DBM |	 // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel15->CCR = 90 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_B
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = (DMA_HIFCR_CTCIF7 /*| DMA_HIFCR_CTEIF7 */);	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream7->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream7_IRQn, DMA2_Stream7_IRQHandler_codec1_rx);

	DMA2_Stream7->CR |= DMA_SxCR_EN;
}

/* DMA для прёма по SAI_2_B  - инициализация */
//	RX	SAI2_B	DMA2	Stream7	Channel 0
static void DMA_SAI2_B_RX_initialize_fpga(const buf_vtable_t * vtbl)
{
#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#else /* CPUSTYLE_STM32MP1 */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	/* DMA2	Stream7	Channel 0 */
	const uint_fast8_t ch = 0;
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream7->M0AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMA2_Stream7->M1AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMA2_Stream7->NDTR = (DMA2_Stream4->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32RX * DMA_SxNDT_0);

	DMA2_Stream7->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream7->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		(FPGAIF_DMA_SxCR_xSIZE << DMA_SxCR_MSIZE_Pos) | //длина в памяти - 32 bit
		(FPGAIF_DMA_SxCR_xSIZE << DMA_SxCR_PSIZE_Pos)  | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |	// M0AR selected
		1 * DMA_SxCR_DBM |	 // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel15->CCR = 90 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_B
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = (DMA_HIFCR_CTCIF7 /*| DMA_HIFCR_CTEIF7 */);	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream7->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream7_IRQn, DMA2_Stream7_IRQHandler_fpga_rx);

	DMA2_Stream7->CR |= DMA_SxCR_EN;
}

#if WITHFPGARTS_FRAMEBITS
/* инициализация SAI2 */
// Обмен 24-битами в 32-х битном слове (три первых слота в каждой половине фрейма) =
// аудиоданные начиная с младшего байта - для прямой передачи в USB AUDIO
static void hardware_sai2_slave_duplex_initialize_WFM(void)
{
	PRINTF(PSTR("hardware_sai2_slave_duplex_initialize_WFM start\n"));
	hardware_sai1_sai2_clock_selection();

#if CPUSTYLE_STM32MP1
	// Теперь настроим модуль SAI.
	RCC->MP_APB2ENSETR = RCC_MP_APB2ENSETR_SAI2EN; //подать тактирование
	(void) RCC->MP_APB2ENSETR;
	RCC->MP_APB2LPENSETR = RCC_MP_APB2LPENSETR_SAI2LPEN; //подать тактирование
	(void) RCC->MP_APB2LPENSETR;
#else /* CPUSTYLE_STM32MP1 */
	// Теперь настроим модуль SAI.
	RCC->APB2ENR |= RCC_APB2ENR_SAI2EN; //подать тактирование
	(void) RCC->APB2ENR;
#endif /* CPUSTYLE_STM32MP1 */
	

	SAI2_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	SAI2_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;

	// SAI_xCR1_CKSTR:
	// 0: Signals generated by the SAI change on SCK rising edge, 
	//		while signals received by the SAI are sampled on the SCK falling edge.
	// 1: Signals generated by the SAI change on SCK falling edge, 
	//		while signals received by the SAI are sampled on the SCK rising edge.

	// CR1 value (синхронизация с SAI1)
	const portholder_t commoncr1 =
		(1 * SAI_xCR1_OUTDRIV) |	//
		//(0 * SAI_xCR1_MONO) |	// stereo MODE - with IQ pairs - see DMABUFFSIZE32
		(1 * SAI_xCR1_DMAEN) |	// 1: DMA enable 
		(1 * SAI_xCR1_CKSTR) |	// 0: данные на выходе меняются по нарастающему фронту, 1: по спадающему
		(FPGARTS_SAI_CR1_DS * SAI_xCR1_DS_0) |	// 6: data size - 24 bit, 7: 32 bit, 4: 16 bit
		(0 * SAI_xCR1_PRTCFG_0) |	// 0: free protocol
		//(1 * SAI_xCR1_NODIV) |	// 1: no MCKDIV value
		0;

	// SAI_xCR1_SYNCEN values:
	// 0: audio sub-block in asynchronous mode.
	// 1: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio 	sub-block must be configured in slave mode
	// 2: audio sub-block is synchronous with an external SAI embedded peripheral. In this case the audio sub-block should be configured in Slave mode.
	// 3: Reserved

	SAI2_Block_A->CR1 = 
		commoncr1 |
		(2 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: 2: audio sub-block is synchronous with an external SAI embedded peripheral. In this case the audio sub-block should be configured in Slave mode.
		(2 * SAI_xCR1_MODE_0) |	// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;
	SAI2_Block_B->CR1 = 
		commoncr1 |
		(1 * SAI_xCR1_SYNCEN_0) |	// SYNChronization ENable: audio sub-block is synchronous with the other internal audio sub-block. In this case, the audio sub-block must be configured in slave mode
		(3 * SAI_xCR1_MODE_0) |		// 0: Master transmitter, 1: Master receiver, 2: Slave transmitter, 3: Slave receiver
		0;

	// CR2 value
	const portholder_t commoncr2 =
		//(2 * SAI_xCR2_FTH_0) |
		0;
	SAI2_Block_A->CR2 = 
		commoncr2 |
		0;
	SAI2_Block_B->CR2 = 
		commoncr2 |
		0;
	// SLOTR value
	const portholder_t commonslotr =
		(0 * SAI_xSLOTR_SLOTSZ_0) |	// 00: The slot size is equivalent to the data size (specified in DS[3:0] in the SAI_xCR1 register).
		((NBSLOT_SAIRTS - 1) * SAI_xSLOTR_NBSLOT_0) | // Number of slots in audio Frame
		//SAI_xSLOTR_SLOTEN |			// all slots enabled
		//(3UL << 16) |
		//(1 * SAI_xSLOTR_FBOFF_0) | // slot offset - "1" for I2S 24 bit in 32 bit slot
		0;
	SAI2_Block_A->SLOTR = 
		((SLOTEN_TX_SAIRTS << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// TX slots enabled
		commonslotr |
		0;
	SAI2_Block_B->SLOTR = 
		((SLOTEN_RX_SAIRTS << SAI_xSLOTR_SLOTEN_Pos) & SAI_xSLOTR_SLOTEN_Msk) |			// RX slots enabled
		commonslotr |
		0;

	// FRCR value
	const portholder_t comm_frcr =
		((WITHFPGARTS_FRAMEBITS - 1) * SAI_xFRCR_FRL_0) |
		(1 * SAI_xFRCR_FSDEF) |		/* FS signal is a start of frame signal + channel side identification - must be set for I2S */
		((WITHFPGARTS_FRAMEBITS / 2 - 1) * SAI_xFRCR_FSALL_0) |
		(1 * SAI_xFRCR_FSOFF) |		/* 1: FS is asserted one bit before the first bit of the slot 0. Classic I2S form Philips Semiconductors. "0" value for Sony I2S specs. */
		(0 * SAI_xFRCR_FSPO) |	/* 0: канал с индексом 0 передается при "0" на WS - перывм. */
		0;
	// FRAME CONTROL REGISTER
	SAI2_Block_A->FRCR =
		comm_frcr |
		0;
	SAI2_Block_B->FRCR =
		comm_frcr |
		0;

	// Формируем синхронизацию для SAI2
	// SAI_GCR_SYNCOUT: 1: Block A used for further synchronization for others SAI
	SAI1->GCR = (SAI1->GCR & ~ (SAI_GCR_SYNCIN | SAI_GCR_SYNCOUT)) |
		0 * SAI_GCR_SYNCIN_0 |
		1 * SAI_GCR_SYNCOUT_0 |
		0;

	// Получаем синхронизацию от SAI1
	// SAI2 can select the synchronization from SAI1 by setting SAI2 SYNCIN to 0
	SAI2->GCR = (SAI2->GCR & ~ (SAI_GCR_SYNCIN | SAI_GCR_SYNCOUT)) |
		0 * SAI_GCR_SYNCIN_0 |
		0 * SAI_GCR_SYNCOUT_0 |
		0;

	SAI2HW_INITIALIZE();
	PRINTF(PSTR("hardware_sai2_slave_duplex_initialize_WFM done\n"));
}

static void hardware_sai2_a_enable_WFM(uint_fast8_t state)		/* разрешение работы SAI2 на STM32F4xx */
{
	// при dual watch используется SAI2, но
	// через него не передаются данные.
	// Для работы синхронизации запукаются обе части - и приём и передача - в SAI2

	if (state != 0)
	{
		SAI2_Block_A->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

static void hardware_sai2_b_enable_WFM(uint_fast8_t state)		/* разрешение работы SAI2 на STM32F4xx */
{
	// при dual watch используется SAI2, но
	// через него не передаются данные.
	// Для работы синхронизации запукаются обе части - и приём и передача - в SAI2

	if (state != 0)
	{
		SAI2_Block_B->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

#endif /* WITHFPGARTS_FRAMEBITS */


/* DMA для прёма по SAI_2_B  - инициализация */
//	RX	SAI2_B	DMA2	Stream7	Channel 0	
static void DMA_SAI2_B_RX_initializeWFM(void)
{
	PRINTF(PSTR("DMA_SAI2_B_RX_initializeWFM start.\n"));

#if CPUSTYLE_STM32MP1
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMA2EN; // включил DMA2
	(void) RCC->MP_AHB2ENSETR;
	RCC->MP_AHB2ENSETR = RCC_MP_AHB2ENSETR_DMAMUXEN; // включил DMAMUX
	(void) RCC->MP_AHB2ENSETR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#elif CPUSTYLE_STM32H7XX
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	enum { ch = 0, DMA_SxCR_CHSEL_0 = 0 };
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#else /* others */
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;	// включил DMA2
	(void) RCC->AHB1ENR;
	/* DMA2	Stream7	Channel 0 */
	const uint_fast8_t ch = 0;
	DMA2_Stream7->PAR = (uintptr_t) & SAI2_Block_B->DR;

#endif /* CPUSTYLE_STM32MP1 */

	DMA2_Stream7->M0AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMA2_Stream7->M1AR = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMA2_Stream7->NDTR = (DMA2_Stream7->NDTR & ~ DMA_SxNDT) |
		(DMABUFFSIZE32RX * DMA_SxNDT_0);

	DMA2_Stream7->FCR &= ~ (DMA_SxFCR_FEIE_Msk | DMA_SxFCR_DMDIS_Msk);	// use direct mode
	DMA2_Stream7->CR =
		ch * DMA_SxCR_CHSEL_0 | // канал
		0 * DMA_SxCR_MBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_PBURST_0 |	// 0: single transfer
		0 * DMA_SxCR_DIR_0 |	// 00: Peripheral-to-memory
		1 * DMA_SxCR_MINC |		//инкремент памяти
		2 * DMA_SxCR_MSIZE_0 | //длина в памяти - 32 bit
		2 * DMA_SxCR_PSIZE_0 | //длина в DR - 32 bit
		(DMA_SxCR_PL_VALUE << DMA_SxCR_PL_Pos) |		// Priority level - High
		0 * DMA_SxCR_CT |	// M0AR selected
		1 * DMA_SxCR_DBM |	 // double buffer mode seelcted
		0;

#if CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX
	// DMAMUX init
	// DMAMUX1 channels 0 to 7 are connected to DMA1 channels 0 to 7
	// DMAMUX1 channels 8 to 15 are connected to DMA2 channels 0 to 7
	DMAMUX1_Channel15->CCR = 90 * DMAMUX_CxCR_DMAREQ_ID_0;	// SAI2_B
#endif /* CPUSTYLE_STM32MP1 || CPUSTYLE_STM32H7XX */


	DMA2->HIFCR = (DMA_HIFCR_CTCIF7 /*| DMA_HIFCR_CTEIF7 */);	// Clear TC interrupt flag соответствующий stream
	DMA2_Stream7->CR |= DMA_SxCR_TCIE;	// Разрешаем прерывания от DMA

	arm_hardware_set_handler_realtime(DMA2_Stream7_IRQn, DMA2_Stream7_IRQHandler_wfm_rx);

	DMA2_Stream7->CR |= DMA_SxCR_EN;
	PRINTF(PSTR("DMA_SAI2_B_RX_initializeWFM done.\n"));
}

static void hardware_sai2_a_enable_fpga(uint_fast8_t state)		/* разрешение работы SAI1 на STM32F4xx */
{
	if (state != 0)
	{
		SAI2_Block_A->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

static void hardware_sai2_b_enable_fpga(uint_fast8_t state)		/* разрешение работы SAI1 на STM32F4xx */
{
	if (state != 0)
	{
		SAI2_Block_B->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

static void hardware_sai2_a_enable_wfm(uint_fast8_t state)		/* разрешение работы SAI1 на STM32F4xx */
{
	if (state != 0)
	{
		SAI2_Block_A->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_A->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

static void hardware_sai2_b_enable_wfm(uint_fast8_t state)		/* разрешение работы SAI1 на STM32F4xx */
{
	if (state != 0)
	{
		SAI2_Block_B->CR1 |= SAI_xCR1_SAIEN;
	}
	else
	{
		SAI2_Block_B->CR1 &= ~ SAI_xCR1_SAIEN;
	}
}

#if WITHCODEC1_SAI1_A_TX_B_RX_MASTER
static const codechw_t audiocodechw_sai1_a_tx_b_rx_master =
{
	hardware_sai1_a_tx_b_rx_master_initialize_codec1,	/* Интерфейс к НЧ кодеку - микрофон */
	hardware_dummy_initialize,
	DMA_SAI1_B_RX_initialize_codec1,					// DMA по приёму
	DMA_SAI1_A_TX_initialize_codec1,					// DMA по передаче
	hardware_sai1_b_enable_codec1,
	hardware_sai1_a_enable_codec1,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-sai1-a-tx-b-rx-master"
};
#endif /* WITHCODEC1_SAI1_A_TX_B_RX_MASTER */

#if WITHCODEC1_SAI2_A_TX_B_RX_MASTER
static const codechw_t audiocodechw_sai2_a_tx_b_rx_master =
{
	hardware_sai2_a_tx_b_rx_master_initialize_codec1,	/* Интерфейс к НЧ кодеку - микрофон */
	hardware_dummy_initialize,
	DMA_SAI2_B_RX_initialize_codec1,					// DMA по приёму
	DMA_SAI2_A_TX_initialize_codec1,					// DMA по передаче
	hardware_sai2_b_enable_codec1,
	hardware_sai2_a_enable_codec1,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-sai1-a-tx-b-rx-master"
};
#endif /* WITHCODEC1_SAI2_A_TX_B_RX_MASTER */

static const codechw_t fpgacodechw_sai2_a_tx_b_rx_slave =
{
	hardware_sai2_a_tx_b_rx_slave_initialize_fpga,
	hardware_dummy_initialize,
	DMA_SAI2_B_RX_initialize_fpga,
	DMA_SAI2_A_TX_initialize_fpga,
	hardware_sai2_b_enable_fpga,
	hardware_sai2_a_enable_fpga,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-sai2-slave"
};

static const codechw_t fpgacodechw_sai2_a_tx_b_rx_master =
{
	hardware_sai2_a_tx_b_rx_master_initialize_fpga,
	hardware_dummy_initialize,
	DMA_SAI2_B_RX_initialize_fpga,
	DMA_SAI2_A_TX_initialize_fpga,
	hardware_sai2_b_enable_fpga,
	hardware_sai2_a_enable_fpga,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-sai2-master"
};

#if WITHFPGARTS_FRAMEBITS
	// other CPUs
	static const codechw_t fpgaspectrumhw_rx_sai2 =
	{
		hardware_sai2_slave_duplex_initialize_WFM,
		hardware_dummy_initialize,
		DMA_SAI2_B_RX_initializeWFM,
		hardware_dummy_initialize,
		hardware_sai2_b_enable_wfm,
		hardware_sai2_a_enable_wfm,
		"sai2-fpga spectrum or WFM"
	};
#endif /* WITHFPGARTS_FRAMEBITS */

#endif /* WITHSAI2HW */

#if WITHSAI1HW

	static const codechw_t fpgacodechw_sai1_a_tx_b_rx_master =
	{
		hardware_sai1_master_duplex_initialize_fpga,
		hardware_dummy_initialize,
		DMA_SAI1_B_RX_initialize_fpga,
		DMA_SAI1_A_TX_initialize_fpga,
		hardware_sai1_b_enable_fpga,
		hardware_sai1_a_enable_fpga,
		& dmabuffer32rx_vtable,
		& dmabuffer32tx_vtable,
		"fpgacodechw-sai1-master"
	};

	static const codechw_t fpgacodechw_sai1_a_tx_b_rx_slave =
	{
		hardware_sai1_slave_duplex_initialize_fpga,
		hardware_dummy_initialize,
		DMA_SAI1_B_RX_initialize_fpga,
		DMA_SAI1_A_TX_initialize_fpga,
		hardware_sai1_b_enable_fpga,
		hardware_sai1_a_enable_fpga,
		& dmabuffer32rx_vtable,
		& dmabuffer32tx_vtable,
		"fpgacodechw-sai1-slave"
	};

#endif /* WITHSAI1HW */

#elif CPUSTYLE_ALLWINNER && defined (DMAC)


#define WITHSHORTLIST 1

#if WITHSHORTLIST
	// A733: 0x08 - DMA_TIMEOUT_IRQ_EN
	#define DMAC_IRQ_EN_FLAG_VALUE (1*(UINT32_C(1) << 2) | 0*(UINT32_C(1) << 1))	// 0x04: Queue, 0x02: Pkq, 0x01: half
	#define DMACRINGSTAGES 1
#else
	#define DMAC_IRQ_EN_FLAG_VALUE (0*(UINT32_C(1) << 2) | 1*(UINT32_C(1) << 1))	// 0x04: Queue, 0x02: Pkq, 0x01: half
	#define DMACRINGSTAGES 2
#endif

#define RAMNCDESC RAMNC

/* DMA каналы на...
 * Allwinner T113-s3. 0..7
 * Allwinner T507/H616 - 0..15
 * Allwinner A733 - 0..15 (два DMAC)
 *
 * */
enum
{
	DMAC_FPGA_TX_Ch,		// Multiplexed
	DMAC_FPGA_RX_Ch,		// Multiplexed
	DMAC_AudioCodec_TX_Ch,	// Audio
	DMAC_AudioCodec_RX_Ch, DMAC_DMIC_RX_Ch = DMAC_AudioCodec_RX_Ch,	// Audio
	DMAC_USBUAC48_TX_Ch,	// Audio UAC48 IN
	DMAC_USBUAC48_RX_Ch,	// Audio UAC48 OUT
	DMAC_USBUACRTS_TX_Ch,	// Spectrum UACRTS IN
	//
	DMAC_HDMI_TX_Ch,		// Audio to HDMI
	//
	DMAC_Ch_Total
};

// Field in parameterDMAC
#define DMAC_delay 0//(UINT32_C(1) << 8)

#define DMAC_MODE_REGN_VALUE_UACIN (0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2))	// mode: DMA_DST_MODE, DMA_SRC_MODE
#define DMAC_MODE_REGN_VALUE_UACOUT (0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2))	// // mode: DMA_DST_MODE, DMA_SRC_MODE


#define DMAC_DESC_CFG	0	/* параметры и старшие биты адресов истояника/приемника */
#define DMAC_DESC_SRC	1	/* адрес источника */
#define DMAC_DESC_DST	2	/* адрес получателя */
#define DMAC_DESC_LEN	3	/* размер */
#define DMAC_DESC_PRM	4	/* Parameter */
#define DMAC_DESC_LINK	5	/* адрес сдедующего дескриптора */

#define DMAC_DESC_SIZE	(DCACHEROWSIZE / sizeof (uint32_t))	/* Требуется 6 - но для упрощения работы с кеш-памятью сделано больше */

#define DMAC_REG0_MASK(ch) ((ch) >= 8 ? UINT32_C(0) : (UINT32_C(1) << ((ch) * 4)))
#define DMAC_REG1_MASK(ch) ((ch) < 8 ? UINT32_C(0) : (UINT32_C(1) << (((ch) - 8) * 4)))


/* Обработчики прерываний от DMAC в зависимости от номера канала */
#if CPUSTYLE_A64 || CPUSTYLE_V3S
	static void (* dmac_handlers [8])(void * ctx, unsigned dmach, unsigned irqbits);
	static void * dmac_ctx [16];
#else
	static void (* dmac_handlers [16])(void * ctx, unsigned dmach, unsigned irqbits);
	static void * dmac_ctx [16];
#endif


// A733: bit 9 of Parameter word in descriptor parameter is bit33 of next descriptor address
static uintptr_t DMAC_get_linkreg(uint_fast32_t regv)
{
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		return regv & ~ UINT32_C(0x03);				// Link Address
	}
	else
	{
		return ((UINT64_C(0x03) & regv) << 32) | (regv & ~ (UINT32_C(0x03)));				// Link Address
	}
}

// Помещает 34 бита адреса в значение
static uint_fast32_t DMAC_pack_linkreg(uintptr_t addr)
{
	ASSERT((addr & UINT32_C(0x03)) == 0);
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		return addr & ~ UINT32_C(0x03);				// Link Address
	}
	else
	{
		return (ptr_lo32(addr) & ~ UINT32_C(0x03)) | (ptr_hi32(addr) & 0x03);				// Link Address
	}
}

static void DMAC_desc_set_dst(volatile uint32_t * desc, uintptr_t addr)
{
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		desc [DMAC_DESC_DST] = addr;					// Destination Address

	}
	else
	{
		uint_fast32_t param = desc [DMAC_DESC_PRM]; // 19:18  DMA transfers the higher 2 bits of the 34-bit destination address
		param &= ~ DMAC_PARAM_DEST_ADDR_HIBITS_Msk;	// higher 3 bits of 35 bit address A733, 2 bits of 34 bit address in T507
		param |= DMAC_PARAM_DEST_ADDR_HIBITS_Msk & (ptr_hi32(addr) << DMAC_PARAM_DEST_ADDR_HIBITS_Pos);
		desc [DMAC_DESC_PRM] = param;
		desc [DMAC_DESC_DST] = ptr_lo32(addr);	// Destination Address
	}

}

static void DMAC_desc_set_src(volatile uint32_t * desc, uintptr_t addr)
{
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		desc [DMAC_DESC_SRC] = addr;				// Source Address

	}
	else
	{
		uint_fast32_t param = desc [DMAC_DESC_PRM]; 	// 17:16 DMA transfers the high 2 bits of the 34-bit source address
		param &= ~ DMAC_PARAM_SRC_ADDR_HIBITS_Msk;
		param |= DMAC_PARAM_SRC_ADDR_HIBITS_Msk & (ptr_hi32(addr) << DMAC_PARAM_SRC_ADDR_HIBITS_Pos);
		desc [DMAC_DESC_PRM] = param;
		desc [DMAC_DESC_SRC] = ptr_lo32(addr);	// Source Address
	}
}

static uintptr_t DMAC_desc_get_src(const volatile uint32_t * desc)
{
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		return desc [DMAC_DESC_SRC];	// Source Address
	}
	else
	{
		const uint_fast32_t param = desc [DMAC_DESC_PRM]; // 17:16 DMA transfers the high 2 bits of the 34-bit source address
		const uint_fast32_t addr = desc [DMAC_DESC_SRC];	// Source Address
		return ((uintptr_t) (param & DMAC_PARAM_SRC_ADDR_HIBITS_Msk) << (32 - DMAC_PARAM_SRC_ADDR_HIBITS_Pos)) | addr;
	}
}

static uintptr_t DMAC_desc_get_dst(const volatile uint32_t * desc)
{
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		return desc [DMAC_DESC_DST];	// Destination Address
	}
	else
	{
		const uint_fast32_t param = desc [DMAC_DESC_PRM]; // 19:18  DMA transfers the higher 2 bits of the 34-bit destination address
		const uint_fast32_t addr = desc [DMAC_DESC_DST];	// Destination Address
		return ((uintptr_t) (param & DMAC_PARAM_DEST_ADDR_HIBITS_Msk) << (32 - DMAC_PARAM_DEST_ADDR_HIBITS_Pos)) | addr;
	}
}

static void DMAC_desc_set_link(volatile uint32_t * desc, uintptr_t next)
{
	const uint_fast32_t reg = DMAC_pack_linkreg(next);
	if (sizeof (uintptr_t) == sizeof (uint32_t))
	{
		// A733: bit 9 of Parameter word in descriptor parameter is bit33 of next descriptor address
		desc [DMAC_DESC_LINK] = reg;
#if defined DMAC_PARAM_LINK_ADDR33_Msk
		desc [DMAC_DESC_PRM] &= ~ DMAC_PARAM_LINK_ADDR33_Msk;
#endif /* defined DMAC_PARAM_LINK_ADDR33_Msk */
	}
	else
	{
#if defined DMAC_PARAM_LINK_ADDR33_Msk
		// A733: bit 9 of Parameter word in descriptor parameter is bit33 of next descriptor address
		// True link address (in byte mode) = { Parameter [9], Link[1:0], Link[31:2],2’b00}.
		const unsigned bit33 = (ptr_hi32(next) >> 3) & 0x01;
		desc [DMAC_DESC_PRM] = (desc [DMAC_DESC_PRM] & ~ DMAC_PARAM_LINK_ADDR33_Msk) | bit33 * (UINT32_C(1) << DMAC_PARAM_LINK_ADDR33_Pos);
#endif /* defined DMAC_PARAM_LINK_ADDR33_Msk */
		desc [DMAC_DESC_LINK] = reg;
	}
}

static void DMAC_SetLink(unsigned dmach, uintptr_t descraddr)
{
	const uint_fast32_t reg = DMAC_pack_linkreg(descraddr);
	DMAC->CH [dmach].DMAC_DESC_ADDR_REGN = reg;
#if 0
	// долгая операция = в случае schedulaer приводит к сбоям
	if (local_wait32mask(& DMAC->CH [dmach].DMAC_DESC_ADDR_REGN, UINT32_MAX, reg, 50))
	{
		TP();
	}
#else
	while (DMAC->CH [dmach].DMAC_DESC_ADDR_REGN != reg)
		;
#endif
}

/* Обработчик прерывания от DMAC */
static void DMAC_NS_IRQHandler(void)
{
	// 0x04: Queue, 0x02: Pkq, 0x01: half
	const unsigned flag = 0x07;
	unsigned dmach;

#if CPUSTYLE_A64 || CPUSTYLE_V3S

	const uint_fast32_t reg0 = DMAC->DMAC_IRQ_PEND_REG & DMAC->DMAC_IRQ_EN_REG;
	DMAC->DMAC_IRQ_PEND_REG = reg0;	// Write 1 to clear the pending status.

	for (dmach = 0; dmach < 8; ++ dmach)
	{
		const portholder_t maskreg0 = DMAC_REG0_MASK(dmach) * flag;
		if ((reg0 & maskreg0) != 0)
		{
			dmac_handlers [dmach](dmac_ctx [dmach], dmach, reg0 >> (dmach - 0) * 4);
		}
	}

#elif CPUSTYLE_A733

	for (dmach = 0; dmach < 16; ++ dmach)
	{
		const uint_fast32_t pending = DMAC->CH [dmach].DMA_IRQ_PEND_REG & DMAC->CH [dmach].DMA_IRQ_EN_REG;
		DMAC->CH [dmach].DMA_IRQ_PEND_REG = pending;	// reset interrupt
		if ((pending) != 0)
		{
			dmac_handlers [dmach](dmac_ctx [dmach], dmach, pending);
		}
	}

#else /* CPUSTYLE_A64 || CPUSTYLE_V3S */

	const uint_fast32_t reg0 = DMAC->DMAC_IRQ_PEND_REG0 & DMAC->DMAC_IRQ_EN_REG0;
	const uint_fast32_t reg1 = DMAC->DMAC_IRQ_PEND_REG1 & DMAC->DMAC_IRQ_EN_REG1;
	DMAC->DMAC_IRQ_PEND_REG0 = reg0;	// Write 1 to clear the pending status.
	DMAC->DMAC_IRQ_PEND_REG1 = reg1;	// Write 1 to clear the pending status.

	for (dmach = 0; dmach < 8; ++ dmach)
	{
		const uint_fast32_t maskreg0 = DMAC_REG0_MASK(dmach) * flag;
		if ((reg0 & maskreg0) != 0)
		{
			dmac_handlers [dmach](dmac_ctx [dmach], dmach, reg0 >> (dmach - 0) * 4);
		}
	}
	for (dmach = 8; dmach < 16; ++ dmach)
	{
		const uint_fast32_t maskreg1 = DMAC_REG1_MASK(dmach) * flag;
		if ((reg1 & maskreg1) != 0)
		{
			dmac_handlers [dmach](dmac_ctx [dmach], dmach, reg1 >> (dmach - 8) * 4);
		}
	}

#endif /* CPUSTYLE_A64 */
}

typedef struct dmac_list_tag
{
	//ALIGNX_BEGIN volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	volatile uint32_t (* descr0) [DMAC_DESC_SIZE];
	const buf_vtable_t * vtbl;
	unsigned start;
	unsigned end;
	unsigned dmach;
} dmac_list_t;

static void dmac_list_initilaize(dmac_list_t * dl, volatile uint32_t descr [] [DMAC_DESC_SIZE], unsigned dmach, const buf_vtable_t * vtbl)
{
	dl->descr0 = descr;
	dl->vtbl = vtbl;
	dl->dmach = dmach;
	dl->start = 0;
	dl->end = DMAC_DESC_SIZE - 1;
}

// TODO: старшие биты адреса получателя и адреса источника находяться в поле descraddr [DMAC_DESC_PRM]
// T113-S3
// 20:18 DMA transfers the higher 2 bits of the 34-bit destination address
// 17:16 DMA transfers the high 2 bits of the 34-bit source address
// A733
// 17:15 DMA transfers the higher 3 bits of the 35-bit destination address
// 13:11 DMA transfers the high 3 bits of the 35-bit source address

// irqbits: 0x04: Queue, 0x02: Pkq, 0x01: half
static uintptr_t DMAC_swap(void * ctx, unsigned dmach, uintptr_t newaddr, unsigned ix, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
#if WITHSHORTLIST
	volatile uint32_t * const desc = tl->descr0 [0];
	const uintptr_t descraddr = (uintptr_t) desc;
	// Дождаться завершения операций
	const uint_fast32_t mask =
		(UINT32_C(1) << 31) |	// MBUS FIFO Status - есть несеолько каналов... как с остальнымми?
		(UINT32_C(1) << dmach) |	// 1: Busy
		0;
	while (DMAC->DMAC_STA_REG & mask)
		;
//	ASSERT(!(DMAC->CH [dmach].DMAC_EN_REGN & (UINT32_C(1) << 0));
//	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
//	while (DMAC->CH [dmach].DMAC_EN_REGN & (UINT32_C(1) << 0))
//		;
#else
//	ASSERT(tl->dmach == dmach);
//	ASSERT(irqbits & 0x02);
	// Ждём, пока канал приступит к следующему дескриптору
	while (0 == DMAC->CH [dmach].DMAC_BCNT_LEFT_REGN)
		;

	const uintptr_t descraddr = DMAC_get_linkreg(DMAC->CH [dmach].DMAC_FDESC_ADDR_REGN);	// только что обработанный дескриптор
	volatile uint32_t * const desc = (volatile uint32_t *) descraddr;
#endif

	if (DMAC_DESC_DST == ix)
	{
		const uintptr_t addr = DMAC_desc_get_dst(desc);
		DMAC_desc_set_dst(desc, newaddr);
		dcache_clean(descraddr, DMAC_DESC_SIZE * sizeof (uint32_t));
#if WITHSHORTLIST
		DMAC_SetLink(dmach, descraddr);
		DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
#endif
		return addr;
	}
	else
	{
		const uintptr_t addr = DMAC_desc_get_src(desc);
		DMAC_desc_set_src(desc, newaddr);
		dcache_clean(descraddr, DMAC_DESC_SIZE * sizeof (uint32_t));

#if WITHSHORTLIST
		DMAC_SetLink(dmach, descraddr);
		DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
#endif
		return addr;
	}
}

static uintptr_t DMAC_TX_swap(void * ctx, unsigned dmach, uintptr_t newaddr, unsigned irqbits)
{
	const unsigned ix = DMAC_DESC_SRC;
	return DMAC_swap(ctx, dmach, newaddr, ix, irqbits);
}

static uintptr_t DMAC_RX_swap(void * ctx, unsigned dmach, uintptr_t newaddr, unsigned irqbits)
{
	const unsigned ix = DMAC_DESC_DST;
	return DMAC_swap(ctx, dmach, newaddr, ix, irqbits);
}

/* Universal RX DMA completion handler */
static void DMAC_common_RX_Handler(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_invalidate(vtbl, vtbl->allocate());
	const uintptr_t addr = DMAC_RX_swap(ctx, dmach, newaddr, irqbits);

	/* Enqueue newly received buffer */
	vtbl->save(addr);
}

/* Universal TX DMA completion handler */
static void DMAC_common_TX_Handler(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flush(vtbl, vtbl->getfilled());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Release just transmitted buffer */
	vtbl->release(addr);
}

// Link=0xFFFFF800 for last
static uintptr_t damc_list_next(volatile uint32_t descr0 [] [DMAC_DESC_SIZE], unsigned len, unsigned i)
{
#if WITHSHORTLIST
	return 0xFFFFF800;
#else
	const unsigned inext = (i + 1) % len;
	return (uintptr_t) descr0 [inext];
#endif
}

static void DMAC_SetHandler(unsigned dmach, void * ctx, unsigned flag, void (* handler)(void * ctx, unsigned dmach, unsigned irqbits))
{
	ASSERT(dmach < ARRAY_SIZE(dmac_handlers));
	dmac_handlers [dmach] = handler;
	dmac_ctx [dmach] = ctx;

#if CPUSTYLE_A64 || CPUSTYLE_V3S

	arm_hardware_set_handler_realtime(DMAC_IRQn, DMAC_NS_IRQHandler);
	DMAC->DMAC_IRQ_EN_REG = (DMAC->DMAC_IRQ_EN_REG & ~ (DMAC_REG0_MASK(dmach) * 0x07)) | DMAC_REG0_MASK(dmach) * flag;

#elif CPUSTYLE_T113 || CPUSTYLE_F133

    arm_hardware_set_handler_realtime(DMAC_NS_IRQn, DMAC_NS_IRQHandler);
    DMAC->DMAC_IRQ_EN_REG0 = (DMAC->DMAC_IRQ_EN_REG0 & ~ (DMAC_REG0_MASK(dmach) * 0x07)) | DMAC_REG0_MASK(dmach) * flag;
    DMAC->DMAC_IRQ_EN_REG1 = (DMAC->DMAC_IRQ_EN_REG1 & ~ (DMAC_REG1_MASK(dmach) * 0x07)) | DMAC_REG1_MASK(dmach) * flag;

#elif CPUSTYLE_T507

	DMAC->DMAC_SEC_REG &= ~ (UINT32_C(1) << dmach);
	arm_hardware_set_handler_realtime(DMAC_IRQn, DMAC_NS_IRQHandler);
	DMAC->DMAC_IRQ_EN_REG0 = (DMAC->DMAC_IRQ_EN_REG0 & ~ (DMAC_REG0_MASK(dmach) * 0x07)) | DMAC_REG0_MASK(dmach) * flag;
	DMAC->DMAC_IRQ_EN_REG1 = (DMAC->DMAC_IRQ_EN_REG1 & ~ (DMAC_REG1_MASK(dmach) * 0x07)) | DMAC_REG1_MASK(dmach) * flag;

#elif CPUSTYLE_A133
    #warning CPUSTYLE_A133 to be implemented

#elif CPUSTYLE_A733

	DMAC->CH [dmach].DMA_IRQ_EN_REG = (DMAC->CH [dmach].DMA_IRQ_EN_REG & ~ UINT32_C(0x0F)) | flag;
    arm_hardware_set_handler_realtime(DMAC_NS_IRQn, DMAC_NS_IRQHandler);

#else
	#error Unhandled CPUSTYLE_xxx

#endif /* CPUSTYLE_A64 */
}

static void DMAC_clock_initialize(DMAC_TypeDef * dmac)
{
#if CPUSTYLE_T507

	CCU->MBUS_MAT_CLK_GATING_REG |= (UINT32_C(1) << 0);	// DMA_MCLK_GATING
	CCU->DMA_BGR_REG |= (UINT32_C(1) << 0);			// DMA_GATING 1: Pass clock Note: The working clock of DMA is from AHB1.
	CCU->DMA_BGR_REG |= (UINT32_C(1) << 16);			// DMA_RST 1: De-assert reset

#elif CPUSTYLE_A64

	CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 6);	// DMA_GATING
	CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 6);	// DMA_RST

#elif CPUSTYLE_V3S

	CCU->BUS_CLK_GATING_REG0 |= (UINT32_C(1) << 6);	// DMA_GATING
	CCU->BUS_SOFT_RST_REG0 |= (UINT32_C(1) << 6);	// DMA_RST

#elif (CPUSTYLE_T113 || CPUSTYLE_F133)
	// T113-s3, F133-A
	CCU->MBUS_CLK_REG |= (UINT32_C(1) << 30);		// MBUS Reset 1: De-assert reset
	CCU->MBUS_MAT_CLK_GATING_REG |= (UINT32_C(1) << 0);	// Gating MBUS Clock For DMA
	CCU->DMA_BGR_REG |= (UINT32_C(1) << 0);			// DMA_GATING 1: Pass clock
	CCU->DMA_BGR_REG |= (UINT32_C(1) << 16);		// DMA_RST 1: De-assert reset

#elif CPUSTYLE_A133
    #warning CPUSTYLE_A133 to be implemented

#elif CPUSTYLE_A733
	CCU->DMA0_BGR_REG |= (UINT32_C(1) << 0);			// DMA0_GATING 1: Pass clock
	CCU->DMA0_BGR_REG |= (UINT32_C(1) << 16);			// DMA0_RST 1: De-assert reset
	CCU->DMA1_BGR_REG |= (UINT32_C(1) << 0);			// DMA1_GATING 1: Pass clock
	CCU->DMA1_BGR_REG |= (UINT32_C(1) << 16);			// DMA1_RST 1: De-assert reset
	CCU->MBUS_GATE_EN_REG |= (UINT32_C(1) << 3);	// DMA1_MCLK_EN
	CCU->MBUS_GATE_EN_REG |= (UINT32_C(1) << 0);	// DMA0_MCLK_EN

#else
	#error Unhandled CPUSTYLE_xxx

#endif /* CPUSTYLE_A64 */

	DMAC->DMAC_AUTO_GATE_REG |= (UINT32_C(1) << 2);	// DMA_MCLK_CIRCUIT 1: Auto gating disabled
	DMAC->DMAC_AUTO_GATE_REG |= 0x07;
}

static unsigned ratio2div(unsigned ratio)
{
	enum divs
	{
		CLKD_Div1 = 0x01,
		CLKD_Div2,		// 0x02
		CLKD_Div4,		// 0x03
		CLKD_Div6,		// 0x04
		CLKD_Div8,		// 0x05
		CLKD_Div12,		// 0x06
		CLKD_Div16,		// 0x07
		CLKD_Div24,		// 0x08
		CLKD_Div32,		// 0x09
		CLKD_Div48,		// 0x0A
		CLKD_Div64,		// 0x0B
		CLKD_Div96,		// 0x0C
		CLKD_Div128,	// 0x0D
		CLKD_Div176,	// 0x0E
		CLKD_Div192,	// 0x0F
	};
	switch (ratio)
	{
	case 1:		return CLKD_Div1;
	case 2:		return CLKD_Div2;
	case 4:		return CLKD_Div4;
	case 6:		return CLKD_Div6;
	case 8:		return CLKD_Div8;
	case 12:	return CLKD_Div12;
	case 16:	return CLKD_Div16;
	case 24:	return CLKD_Div24;
	case 32:	return CLKD_Div32;
	case 48:	return CLKD_Div48;
	case 64:	return CLKD_Div64;
	case 96:	return CLKD_Div96;
	case 128:	return CLKD_Div128;
	case 176:	return CLKD_Div176;
	case 192:	return CLKD_Div192;
	default:
		PRINTF("ratio2div: unsupported ratio=%u\n", ratio);
		TP();
		return CLKD_Div192;
	}
}

// I2S_PCM_FMT0 Sample Resolution
static unsigned width2fmt(unsigned width)
{
	switch (width)
	{
	case 8:			return 0x01;
	case 12:		return 0x02;
	case 16:		return 0x03;
	case 20:		return 0x04;
	case 24:		return 0x05;
	case 28:		return 0x06;
	case 32:		return 0x07;
	default:
		TP();
		PRINTF("width2fmt: unsupported width=%u\n", width);
		return 0x07;
	}
}

/* Установить для заданного канала I2S требуемый DINx и слот */
static void aw_i2s_setchsrc(I2S_PCM_TypeDef * i2s, unsigned ch, unsigned slot, unsigned rxsdi)
{
#if CPUSTYLE_T507

	/* в каждом регистре управления для восьми каналов */
	const portholder_t mask0 = power8((UINT32_C(1) << ch) >> 0);	// биты в I2Sn_SDINCHMAP0 - каналы 3..0
	const portholder_t mask1 = power8((UINT32_C(1) << ch) >> 4);	// биты в I2Sn_SDINCHMAP1 - каналы 7..4
	const portholder_t mask2 = power8((UINT32_C(1) << ch) >> 8);	// биты в I2Sn_SDINCHMAP2 - каналы 11..8
	const portholder_t mask3 = power8((UINT32_C(1) << ch) >> 12);	// биты в I2Sn_SDINCHMAP3 - каналы 15..12

	const portholder_t ALLMASK = 0x3F;
	const portholder_t field =
		((portholder_t) rxsdi << 4) |	// RX Channel Select (0..3 - SDI0..SDI3)
		((portholder_t) slot << 0) |	// RX Channel Mapping (0..15 - sample position)
		0;

	i2s->I2Sn_SDINCHMAP [0] = (i2s->I2Sn_SDINCHMAP [0] & ~ (mask0 * ALLMASK)) | (mask0 * field);
	i2s->I2Sn_SDINCHMAP [1] = (i2s->I2Sn_SDINCHMAP [1] & ~ (mask1 * ALLMASK)) | (mask1 * field);
	i2s->I2Sn_SDINCHMAP [2] = (i2s->I2Sn_SDINCHMAP [2] & ~ (mask2 * ALLMASK)) | (mask2 * field);
	i2s->I2Sn_SDINCHMAP [3] = (i2s->I2Sn_SDINCHMAP [3] & ~ (mask3 * ALLMASK)) | (mask3 * field);

#elif CPUSTYLE_A64
#elif CPUSTYLE_T113 || CPUSTYLE_F133 || CPUSTYLE_A733

	/* в каждом регистре управления для восьми каналов */
	const portholder_t mask3 = power8((UINT32_C(1) << ch) >> 0);	// биты в I2S_PCM_RXCHMAP3 - каналы 3..0
	const portholder_t mask2 = power8((UINT32_C(1) << ch) >> 4);	// биты в I2S_PCM_RXCHMAP2 - каналы 7..4
	const portholder_t mask1 = power8((UINT32_C(1) << ch) >> 8);	// биты в I2S_PCM_RXCHMAP1 - каналы 11..8
	const portholder_t mask0 = power8((UINT32_C(1) << ch) >> 12);	// биты в I2S_PCM_RXCHMAP0 - каналы 15..12

	const portholder_t ALLMASK = 0x3F;
	const portholder_t field =
		((portholder_t) rxsdi << 4) |	// RX Channel Select (0..3 - SDI0..SDI3)
		((portholder_t) slot << 0) |	// RX Channel Mapping (0..15 - sample position)
		0;

	i2s->I2S_PCM_RXCHMAP [0] = (i2s->I2S_PCM_RXCHMAP [0] & ~ (mask0 * ALLMASK)) | (mask0 * field);
	i2s->I2S_PCM_RXCHMAP [1] = (i2s->I2S_PCM_RXCHMAP [1] & ~ (mask1 * ALLMASK)) | (mask1 * field);
	i2s->I2S_PCM_RXCHMAP [2] = (i2s->I2S_PCM_RXCHMAP [2] & ~ (mask2 * ALLMASK)) | (mask2 * field);
	i2s->I2S_PCM_RXCHMAP [3] = (i2s->I2S_PCM_RXCHMAP [3] & ~ (mask3 * ALLMASK)) | (mask3 * field);

#elif CPUSTYLE_A733
	#warning CPUSTYLE_A733 to be implemented

#else
	#warning Unexpected CPUSTYLE_xxx
#endif
}

/* I2S/PCM RX Channel Mapping Registers initialization */
/* Простое отображение каналов с последовательно увеличивающимся номером */
static void I2S_fill_RXCHMAP(
	I2S_PCM_TypeDef * i2s,
	unsigned rxsdi,
	unsigned NCH
	)
{
	unsigned chnl;
	for (chnl = 0; chnl < NCH; ++ chnl)
	{
		aw_i2s_setchsrc(i2s, chnl, chnl, rxsdi);
	}
}

/* I2S/PCM TX0 Channel Mapping Registers initialization */
/* Простое отображение каналов с последовательно увеличивающимся номером */
static void I2S_fill_TXxCHMAP(
	I2S_PCM_TypeDef * i2s,
	unsigned txoffs,	// 0..3 - I2S_PCM_TX0..I2S_PCM_TX3
	unsigned txsdo_UNUSED,		// 0..3 - DOUT0..DOUT3
	unsigned NSLOTS
	)
{
#if CPUSTYLE_A64
	//#warning Implement for CPUSTYLE_A64

#elif CPUSTYLE_V3S
	//#warning Implement for CPUSTYLE_V3S

#elif CPUSTYLE_T507
	//#warning Implement for CPUSTYLE_T507

#elif CPUSTYLE_T113 || CPUSTYLE_F133 || CPUSTYLE_A733

	__IO uint32_t * const reg = & i2s->I2S_PCM_TX0CHMAP0 + txoffs * 2;

	unsigned chnl;
	for (chnl = 0; chnl < NSLOTS; ++ chnl)
	{
		const portholder_t mask1 = power4((UINT32_C(1) << chnl) >> 0);	// биты в I2S_PCM_TX0CHMAP1 - каналы 7..0
		const portholder_t mask0 = power4((UINT32_C(1) << chnl) >> 8);	// биты в I2S_PCM_TX0CHMAP0 - каналы 15..8

		const portholder_t ALLMASK = 0x0F;
		const portholder_t field = (portholder_t) chnl << 0;

		reg [0] = (reg [0] & ~ ALLMASK) | mask0 * field;
		reg [1] = (reg [1] & ~ ALLMASK) | mask1 * field;
	}
#endif
}

//void I2S_PCM0_IrqHandler(void)
//{
//	const uint_fast32_t ista = I2S0->I2S_PCM_ISTA;
//	I2S0->I2S_PCM_ISTA = ista;
//	PRINTF("I2S_PCM0_IrqHandler: ista=%08" PRIXFAST32 "\n", ista);
//	ASSERT(0);
//}

//void I2S_PCM1_IrqHandler(void)
//{
//	const uint_fast32_t ista = I2S1->I2S_PCM_ISTA;
//	I2S1->I2S_PCM_ISTA = ista;
//	PRINTF("I2S_PCM1_IrqHandler: ista=%08" PRIXFAST32 "\n", ista);
//	ASSERT(0);
//}

//void I2S_PCM2_IrqHandler(void)
//{
//	const uint_fast32_t ista = I2S2->I2S_PCM_ISTA;
//	I2S2->I2S_PCM_ISTA = ista;
//	PRINTF("I2S_PCM2_IrqHandler: ista=%08" PRIXFAST32 "\n", ista);
//	ASSERT(0);
//}
#if 0
void I2S_PCMx_IrqHandler(I2S_PCM_TypeDef * const i2s)
{
	const uint_fast32_t ista = i2s->I2S_PCM_ISTA & i2s->I2S_PCM_INT;
	i2s->I2S_PCM_ISTA = ista;
	return;
	//PRINTF("I2S_PCM1_IrqHandler: ista=%08" PRIXFAST32 "\n", ista);
	if (ista & (UINT32_C(1) << 6))	// TXU_INT
		HARDWARE_DEBUG_PUTCHAR('t');
	if (ista & (UINT32_C(1) << 5))	// TXO_INT
		HARDWARE_DEBUG_PUTCHAR('o');
	if (ista & (UINT32_C(1) << 2))	// RXU_INT
		HARDWARE_DEBUG_PUTCHAR('z');
	if (ista & (UINT32_C(1) << 1))	// RXO_INT
		HARDWARE_DEBUG_PUTCHAR('r');
	if (ista)
		HARDWARE_DEBUG_PUTCHAR('S');
//	ASSERT(0);
//	for (;;)
//		;
}

#if defined I2S0
void I2S_PCM0_IrqHandler(void)
{
	I2S_PCMx_IrqHandler(I2S0);
	return;
	I2S_PCM_TypeDef * const i2s = I2S0;
	const uint_fast32_t ista = i2s->I2S_PCM_ISTA & i2s->I2S_PCM_INT;
	i2s->I2S_PCM_ISTA = ista;
	return;
	//PRINTF("I2S_PCM1_IrqHandler: ista=%08" PRIXFAST32 "\n", ista);
	if (ista & (UINT32_C(1) << 6))	// TXU_INT
		HARDWARE_DEBUG_PUTCHAR('t');
	if (ista & (UINT32_C(1) << 5))	// TXO_INT
		HARDWARE_DEBUG_PUTCHAR('o');
	if (ista & (UINT32_C(1) << 2))	// RXU_INT
		HARDWARE_DEBUG_PUTCHAR('z');
	if (ista & (UINT32_C(1) << 1))	// RXO_INT
		HARDWARE_DEBUG_PUTCHAR('r');
	if (ista)
		HARDWARE_DEBUG_PUTCHAR('S');
//	ASSERT(0);
//	for (;;)
//		;
}
#endif	/* defined I2S0 */

#if defined I2S1
void I2S_PCM1_IrqHandler(void)
{
	I2S_PCMx_IrqHandler(I2S1);
	return;
	I2S_PCM_TypeDef * const i2s = I2S1;
	const uint_fast32_t ista = i2s->I2S_PCM_ISTA & i2s->I2S_PCM_INT;
	i2s->I2S_PCM_ISTA = ista;
	return;
	//PRINTF("I2S_PCM1_IrqHandler: ista=%08" PRIXFAST32 "\n", ista);
	if (ista & (UINT32_C(1) << 6))	// TXU_INT
		HARDWARE_DEBUG_PUTCHAR('t');
	if (ista & (UINT32_C(1) << 5))	// TXO_INT
		HARDWARE_DEBUG_PUTCHAR('o');
	if (ista & (UINT32_C(1) << 2))	// RXU_INT
		HARDWARE_DEBUG_PUTCHAR('z');
	if (ista & (UINT32_C(1) << 1))	// RXO_INT
		HARDWARE_DEBUG_PUTCHAR('r');
	if (ista)
		HARDWARE_DEBUG_PUTCHAR('S');
//	ASSERT(0);
//	for (;;)
//		;
}
#endif	/* defined I2S1 */

#endif

#if defined (AHUB) && CPUSTYLE_T507

static void T507_AHUB_handler_RX(unsigned apbifrxix)
{
	if (! (AHUB->APBIF_RX [apbifrxix].APBIF_RXn_CTRL & (UINT32_C(1) << 4)))	// RXn_START
		return;
	const uint_fast32_t rxsts = AHUB->APBIF_RX [apbifrxix].APBIF_RXnIRQ_STS & AHUB->APBIF_RX [apbifrxix].APBIF_RXnIRQ_CTRL;
	AHUB->APBIF_RX [apbifrxix].APBIF_RXnIRQ_STS = rxsts;	// reset interrupts
	if (rxsts & (UINT32_C(1) << 2))	// RXnU_INT
	{
		dbg_putchar('r');
	}
	if (1)
	{
		// RX (from AHUB) stream
		volatile uint32_t * const fifo = & AHUB->APBIF_RX [apbifrxix].APBIF_RXnFIFO;
		unsigned cc = AHUB->APBIF_RX [apbifrxix].APBIF_RXnFIFO_STS & 0xFF;	// RXnA_CNT

		while (cc)	// RXnA
		{
			static unsigned n;
			static uintptr_t addr;

			if (addr == 0)
			{
				addr = allocate_dmabuffer32rx();
				n = 0;
			}

			const unsigned chunk = ulmin16(cc, ulmin16(DMABUFFSIZE32RX - n, 8));
			switch (chunk)
			{
			case 8:
				((IFADCvalue_t *) addr) [n + 0] = * fifo;
				((IFADCvalue_t *) addr) [n + 1] = * fifo;
				((IFADCvalue_t *) addr) [n + 2] = * fifo;
				((IFADCvalue_t *) addr) [n + 3] = * fifo;
				((IFADCvalue_t *) addr) [n + 4] = * fifo;
				((IFADCvalue_t *) addr) [n + 5] = * fifo;
				((IFADCvalue_t *) addr) [n + 6] = * fifo;
				((IFADCvalue_t *) addr) [n + 7] = * fifo;
				n += 8;
				break;
			case 7:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
			case 6:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
			case 5:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
			case 4:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
			case 3:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
			case 2:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
			case 1:
				((IFADCvalue_t *) addr) [n ++] = * fifo;
				break;
			}
			cc -= chunk;

			if (n >= DMABUFFSIZE32RX)
			{
				save_dmabuffer32rx(addr);
				addr = 0;
			}
		}
	}
}

static void T507_AHUB_handler_TX(unsigned apbiftxix)
{
	if (! (AHUB->APBIF_TX [apbiftxix].APBIF_TXn_CTRL & (UINT32_C(1) << 4)))	// TXn_START
		return;
	const uint_fast32_t txsts = AHUB->APBIF_TX [apbiftxix].APBIF_TXnIRQ_STS & AHUB->APBIF_TX [apbiftxix].APBIF_TXnIRQ_CTRL;
	AHUB->APBIF_TX [apbiftxix].APBIF_TXnIRQ_STS = txsts;	// reset interrupts
	if (txsts & (UINT32_C(1) << 1))	// TXnU_INT
	{
		dbg_putchar('t');
	}
	if (1)
	{
		// TX (to AHUB) stream
		volatile uint32_t * const fifo = & AHUB->APBIF_TX [apbiftxix].APBIF_TXnFIFO;
		unsigned cc = AHUB->APBIF_TX [apbiftxix].APBIF_TXnFIFO_STS & 0x7F;

		while (cc)	// TXnE
		{
			static unsigned n;
			static uintptr_t addr;

			if (addr == 0)
			{
				addr = getfilled_dmabuffer32tx();
				n = 0;
			}

			const unsigned chunk = ulmin16(cc, ulmin16(DMABUFFSIZE32TX - n, 8));
			switch (chunk)
			{
			case 8:
				* fifo = ((IFDACvalue_t *) addr) [n + 0];
				* fifo = ((IFDACvalue_t *) addr) [n + 1];
				* fifo = ((IFDACvalue_t *) addr) [n + 2];
				* fifo = ((IFDACvalue_t *) addr) [n + 3];
				* fifo = ((IFDACvalue_t *) addr) [n + 4];
				* fifo = ((IFDACvalue_t *) addr) [n + 5];
				* fifo = ((IFDACvalue_t *) addr) [n + 6];
				* fifo = ((IFDACvalue_t *) addr) [n + 7];
				n += 8;
				break;
			case 7:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
			case 6:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
			case 5:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
			case 4:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
			case 3:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
			case 2:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
			case 1:
				* fifo = ((IFDACvalue_t *) addr) [n ++];
				break;
			}

			cc -= chunk;
			if (n >= DMABUFFSIZE32TX)
			{
				release_dmabuffer32tx(addr);
				addr = 0;
			}
		}
	}
}

//	#define WITHAPBIFMAP_RX 0, 1, 1, 2	// Используемые каналы AHUB_APBIF_RX для I2S0, I2S1, I2S2, I2S3.
//	#define WITHAPBIFMAP_TX 0, 1, 1, 2	// Используемые каналы AHUB_APBIF_TX для I2S0, I2S1, I2S2, I2S3.

// Return 0..2
static unsigned getAPBIFrx(unsigned ix)
{
	static const uint8_t map [] = { WITHAPBIFMAP_RX };
	return map [ix];
}

// Return 0..2
static unsigned getAPBIFtx(unsigned ix)
{
	static const uint8_t map [] = { WITHAPBIFMAP_TX };
	return map [ix];
}
#if 0
void T507_AHUB_handler(void)
{
#if WITHI2S0HW
	unsigned ix = 0;	// 0: I2S0
#endif /* WITHI2S0HW */
#if WITHI2S1HW
	unsigned ix = 1;	// 0: I2S1
#endif /* WITHI2S1HW */
	const unsigned apbifrxix = getAPBIFrx(ix);	// APBIF_RXn index
	const unsigned apbiftxix = getAPBIFtx(ix);	// APBIF_TXn index

	T507_AHUB_handler_RX(apbifrxix);
	T507_AHUB_handler_TX(apbiftxix);
}
#endif

static void t507_audiopll_initialize(uint_fast32_t mclkf, unsigned X)
{
	unsigned M1 = 1;
	unsigned M0 = 2;
	unsigned PLL_POST_DIV_P = 2;
	enum { FRACBITS = 17, FRACMASK = (UINT32_C(1) << FRACBITS) - 1 };	// 17 bit fraction part
	// Далее будет использоваться allwnr_t507_get_pll_audio_4x_freq()
	//	PLL_AUDIO(hs) = 24 MHz*N/M1
	//	PLL_AUDIO(4X) = 24 MHz*N/M0/M1/P
	//	PLL_AUDIO(2X) = 24 MHz*N/M0/M1/P/2
	//	PLL_AUDIO(1X) = 24 MHz*N/M0/M1/P/4
	uint_fast32_t needfreq = mclkf * M0 * M1 * PLL_POST_DIV_P * X;
	//PRINTF("t507_audiopll_initialize: needfreq=%u\n", needfreq);
	uint_fast64_t t = ((uint_fast64_t) needfreq << FRACBITS) / allwnr_t507_get_hosc_freq();
	unsigned INTEGERN = t >> FRACBITS;
	unsigned FRACN = t & FRACMASK;
	ASSERT(INTEGERN <= 256);
	ASSERT(INTEGERN >= 12);	// See NEEDSCLE.  The working frequency range of 24 MHz/M*N is from 180 MHz to 3.5 GHz
    CCU->PLL_AUDIO_CTRL_REG =
		(PLL_POST_DIV_P - 1) * (UINT32_C(1) << 16) |	// M1
		(INTEGERN - 1) * (UINT32_C(1) << 8) |	// PLL_FACTOR_N
		(M1 - 1) * (UINT32_C(1) << 1) |	// M1
		(M0 - 1) * (UINT32_C(1) << 0) |	// M0
		0;
    //PRINTF("INTEGERN=%08X, FRACN=%08X, ~FRACN=%08X\n", INTEGERN, FRACN, ~ FRACN & FRACMASK);

	if (0)
	{

	}
	else if (0)
	{
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 24);	// PLL_SDM_EN
		CCU->PLL_AUDIO_PAT0_CTRL_REG &= ~ (UINT32_C(1) << 31);	// SIG_DELT_PAT_EN
		//CCU->PLL_AUDIO_PAT0_CTRL_REG |= (UINT32_C(1) << 31);	// SIG_DELT_PAT_EN
		CCU->PLL_AUDIO_PAT1_CTRL_REG =
				1 * (UINT32_C(1) << 24) |	// DITHER_EN
				1 * (UINT32_C(1) << 20) |	// FRAC_EN
				(FRACN & FRACMASK) * (UINT32_C(1) << 0) | // FRAC_IN
				0;
		allwnr_t507_module_pll_enable(& CCU->PLL_AUDIO_CTRL_REG, INTEGERN);
	}
	else if (1)
	{
	    // Whhen PLL_AUDIO(1X) is 24.576 MHz
	    // AUDIO_HUB_CLK_REG should use 01: PLL_AUDIO(2X)
	    //CCU->PLL_AUDIO_PAT0_CTRL_REG = 0xE000C49B; //SIG_DELT_PAT_EN=1, SPR_FREQ_MODE=3, WAVE_STEP=0, WAVE_BOT=0xC49B
	    //PRINTF("1 t507_audiopll_initialize: PLL_AUDIO_CTRL_REG=%08X PLL_AUDIO_PAT0_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO_CTRL_REG, (unsigned) CCU->PLL_AUDIO_PAT0_CTRL_REG);
	    // 384000
	    // 48000
	    // 49152
		uint_fast64_t mod = UINT64_C(1) << FRACBITS;
	    uint_fast32_t z = mod - ( (mod * 48000) / 49152);
	    //PRINTF("z 1 = %08X\n", (unsigned) z);
	    z = 0x8300;	// 0x8300 - нчинает выкиывать сэмплы, 0x8301 - добавлять
	    //z = (FRACN & FRACMASK);
	    //PRINTF("z 2 = %08X\n", (unsigned) z);
	    CCU->PLL_AUDIO_PAT0_CTRL_REG =
			1 * (UINT32_C(1) << 31) |	// SIG_DELT_PAT_EN
			0x03 * (UINT32_C(1) << 29) |	// SPR_FREQ_MODE 11: Triangular(n bit)
			0x00 * (UINT32_C(1) << 20) |	// WAVE_STEP (9 bit)
			//0x0C49B * (UINT32_C(1) << 0) |	// WAVE_BOT (17 bit)
			(z & FRACMASK) * (UINT32_C(1) << 0) |	// WAVE_BOT (17 bit)
			0;

		allwnr_t507_module_pll_enable(& CCU->PLL_AUDIO_CTRL_REG, INTEGERN);
	    //local_delay_ms(2);
	    //PRINTF("2 t507_audiopll_initialize: PLL_AUDIO_CTRL_REG=%08X PLL_AUDIO_PAT0_CTRL_REG=%08X PLL_AUDIO_PAT1_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO_CTRL_REG, (unsigned) CCU->PLL_AUDIO_PAT0_CTRL_REG, (unsigned) CCU->PLL_AUDIO_PAT1_CTRL_REG);

	    // Работает:
		//	1 t507_audiopll_initialize: PLL_AUDIO_CTRL_REG=B8010F01 PLL_AUDIO_PAT0_CTRL_REG=E000C49B
		//	2 t507_audiopll_initialize: PLL_AUDIO_CTRL_REG=B8010F01 PLL_AUDIO_PAT0_CTRL_REG=E0008300

	    //PRINTF("allwnr_t507_get_pll_audio_4x_freq()=%u\n", (unsigned) allwnr_t507_get_pll_audio_4x_freq());
	}
}
#elif CPUSTYLE_A64

// A64
static void allwnr_a64_module_pllaudio_enable(void)
{
	const unsigned p = 5;
	const unsigned n = 64;
	const unsigned m = 25;
	// 0x90035514
	//	CCU->PLL_AUDIO_CTRL_REG =
	//		(0x03 << 16) | // P
	//		(0x3fu << 8) | // N
	//		(0x14 << 0) | // M
	//		0;
	//	The PLL_AUDIO= (24MHz*N)/(M*P).
	//	The PLL_AUDIO(8X) = (24MHz*N*2)/M

	// Need same as PLL_AUDIO1_CTRL_REG in t1113-s3
	//	PLL_AUDIO1 = 24MHz*N/M
	//	PLL_AUDIO1(DIV2) = 24MHz*N/M/P0
	//	PLL_AUDIO1(DIV5) = 24MHz*N/M/P1

	// pll0: p=0x14, n=0x55, m1,m0=0
	// pll1: p1=4(5), p0=1(2), n=0x7F, m=0

	// (24MHz*N)/P must be in the range of 72MHz~504MHz.
	CCU->PLL_AUDIO_CTRL_REG &= ~ (UINT32_C(1) << 31);
	(void) CCU->PLL_AUDIO_CTRL_REG;
	// 307.2
	CCU->PLL_AUDIO_CTRL_REG =
		((p - 1) << 16) | // P The range is from 1 to 16.	- pre-divider
		((n - 1) << 8) | // N 1..128
		((m - 1) << 0) | // M 1..32
		0;
	(void) CCU->PLL_AUDIO_CTRL_REG;


	if(!(CCU->PLL_AUDIO_CTRL_REG & (UINT32_C(1) << 31)))
	{
		uint32_t val;
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 31) | (UINT32_C(1) << 30);
		(void) CCU->PLL_AUDIO_CTRL_REG;

		/* Lock enable */
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 29);
		(void) CCU->PLL_AUDIO_CTRL_REG;
		//local_delay_ms(10);

		/* Wait pll stable */
		while(!(CCU->PLL_AUDIO_CTRL_REG & (UINT32_C(1) << 28)))
			;
		//local_delay_ms(20);

		/* Lock disable */
//		val = CCU->PLL_AUDIO_CTRL_REG;
//		val &= ~(1 << 29);
//		CCU->PLL_AUDIO_CTRL_REG = val;
	}
}
#endif /* CPUSTYLE_T507 */


static void hardware_i2s_clock(unsigned ix, I2S_PCM_TypeDef * i2s, int master, unsigned NSLOTS, unsigned lrckf, unsigned framebits)
{
	const unsigned bclkf = lrckf * framebits;
	const unsigned mclkf = lrckf * 256;

#if CPUSTYLE_T507
	// CCU
	// AHUB требуется тактировать, даже если все каналы SLAVE
	//if (ix == 1)
	{
		// HDMI
		t507_audiopll_initialize(mclkf, 8);

		//	00: PLL_AUDIO(1X)
		//	01: PLL_AUDIO(2X)
		//	10: PLL_AUDIO(4X)
		//	11: PLL_AUDIO(hs)
		const uint_fast32_t clk = allwnr_t507_get_pll_audio_4x_freq();
		// 3072 6144 12288 24576
		unsigned value;	/* делитель */
		uint_fast8_t preirecommended = calcdivider(calcdivround2(clk, mclkf), ALLWNT113_AudioHUB_CLK_WIDTH, ALLWNT113_AudioHUB_CLK_TAPS, & value, 1);
		uint_fast8_t prei = 1;
		CCU->AUDIO_HUB_CLK_REG = (CCU->AUDIO_HUB_CLK_REG & ~ (UINT32_C(3) << 24) & ~ (UINT32_C(3) << 8)) |
			0x02 * (UINT32_C(1) << 24) | //	10: PLL_AUDIO(4X)
			prei * (UINT32_C(1) << 8) |	// (0..3) div2
			0;
		// i2s0: mclkf=12288000, bclkf=24576000, NSLOTS=16, ahub_freq=258000000
//		PRINTF("i2s%u: needdiv=%u, prei=%u, preirecommended=%u, mclkf=%u, bclkf=%u, NSLOTS=%u\n", ix, (unsigned) calcdivround2(clk, mclkf), prei, preirecommended, mclkf, bclkf, NSLOTS);
//		PRINTF("i2s%u: clk=%u\n", ix, (unsigned) clk);
//		PRINTF("i2s%u: ahub_freq=%u\n", ix, (unsigned) allwnr_t507_get_ahub_freq());
//		PRINTF("i2s%u: samplerate=%u\n", ix, (unsigned) (allwnr_t507_get_ahub_freq() / 1024));

	}
//	PRINTF("allwnr_t507_get_mbus_freq=%u\n", (unsigned) allwnr_t507_get_mbus_freq());
//	PRINTF("allwnr_t507_get_apb1_freq=%u\n", (unsigned) allwnr_t507_get_apb1_freq());
//	PRINTF("allwnr_t507_get_apb2_freq=%u\n", (unsigned) allwnr_t507_get_apb2_freq());

	CCU->MBUS_CFG_REG |= (UINT32_C(1) << 30);
	CCU->MBUS_MAT_CLK_GATING_REG |= (UINT32_C(1) << 0);	// DMA_MCLK_GATING
	CCU->AUDIO_HUB_CLK_REG |= UINT32_C(1) << 31; // SCLK_GATING

	CCU->AUDIO_HUB_BGR_REG |= UINT32_C(1) << 0;	// AUDIO_HUB_GATING
	CCU->AUDIO_HUB_BGR_REG |= UINT32_C(1) << 16;	// AUDIO_HUB_RST


#elif CPUSTYLE_A64
	// CCU
	//const unsigned irq = I2S_PCM0_IRQn + ix;
	//allwnr_a64_module_pllaudio_enable();
	allwnr_a64_module_pll_enable(& CCU->PLL_AUDIO_CTRL_REG);

	volatile uint32_t * const i2s_clk_reg = & CCU->I2S_PCM_0_CLK_REG + ix;

	//	CLK_SRC_SEL.
	//	00: PLL_AUDIO (8X) - 196571428
	//	01: PLL_AUDIO(8X)/2	- 98285714
	//	10: PLL_AUDIO(8X)/4 - 49142857
	//	11: PLL_AUDIO - 24571428
	const unsigned CLK_SRC_SEL = 0x03;

	* i2s_clk_reg =
		(UINT32_C(1) << 31) |	// SCLK_GATING.
		(CLK_SRC_SEL << 16) |	//
		0;

	uint_fast32_t clk;
	switch (CLK_SRC_SEL)
	{
	default:
	case 0:
		clk = allwnr_a64_get_audiopll8x_freq();
		break;
	case 1:
		clk = allwnr_a64_get_audiopll8x_freq() / 2;
		break;
	case 2:
		clk = allwnr_a64_get_audiopll8x_freq() / 4;
		break;
	case 3:
		clk = allwnr_a64_get_audiopll_freq();
		break;
	}
	(void) clk;
	PRINTF("i2s%u: preimclkf=%u, (clk from CCU=%u)\n", ix, mclkf, (unsigned) clk);

//	PRINTF("i2s%u: mclkf=%u, bclkf=%u, clk=%u\n", ix, mclkf, bclkf, (unsigned) clk);
//	PRINTF("CCU->PLL_AUDIO_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO_CTRL_REG);
//	PRINTF("CCU->MBUS_CLK_REG=%08X\n", (unsigned) CCU->MBUS_CLK_REG);

	CCU->BUS_CLK_GATING_REG2 |= UINT32_C(1) << (12 + ix);	// Gating Clock For I2S/PCM-2
	CCU->BUS_SOFT_RST_REG3 |= UINT32_C(1) << (12 + ix);	// I2S/PCM x Reset. 1: De-assert.

	//PRINTF("allwnr_t113_get_i2s1_freq = %" PRIuFAST32 "\n", ix == 1 ? allwnr_t113_get_i2s1_freq() : allwnr_t113_get_i2s2_freq());

#elif (CPUSTYLE_T113 || CPUSTYLE_F133)
	//const unsigned irq = I2S_PCM1_IRQn + ix - 1;

	// 0x00, 0x01, 0x03: 48000
	// 0x02: ~ 48350
	const unsigned long src = 0x03;
	// CLK_SRC_SEL:
	// 00: PLL_AUDIO0(1X)
	// 01: PLL_AUDIO0(4X)
	// 10: PLL_AUDIO1(DIV2)
	// 11: PLL_AUDIO1(DIV5)
	unsigned long clk;
	switch (src)
	{
	default:
	case 0x00:
		clk = allwnr_t113_get_audio0pll1x_freq();
		break;
	case 0x01:
		clk = allwnr_t113_get_audio0pll4x_freq();
		break;
	case 0x02:
		clk = allwnr_t113_get_audio1pll_div2_freq();
		break;
	case 0x03:
		clk = allwnr_t113_get_audio1pll_div5_freq();
		break;
	}
	//TP();
	unsigned value;	/* делитель */
	const uint_fast8_t prei = calcdivider(calcdivround2(clk, mclkf), ALLWNT113_I2Sx_CLK_WIDTH, ALLWNT113_I2Sx_CLK_TAPS, & value, 1);
	//PRINTF("i2s%u: prei=%u, value=%u, mclkf=%u, (clk=%lu)\n", ix, prei, value, mclkf, clk);

	// CLK_SRC_SEL:
	// 00: PLL_AUDIO0(1X)
	// 01: PLL_AUDIO0(4X)
	// 10: PLL_AUDIO1(DIV2)
	// 11: PLL_AUDIO1(DIV5)
	volatile uint32_t * const i2s_clk_reg = & CCU->I2S1_CLK_REG + ix - 1;

	* i2s_clk_reg =
		1 * (UINT32_C(1) << 31) |				// I2S/PCM1_CLK_GATING: 1: Clock is ON
		src * (UINT32_C(1) << 24) |	// CLK_SRC_SEL
		prei * (UINT32_C(1) << 8) |	// Factor N (0..3: /1 /2 /4 /8)
		value * (UINT32_C(1) << 0) |	// Factor M (0..31)
		0;

	CCU->I2S_BGR_REG |= (UINT32_C(1) << (0 + ix));	// Gating Clock for I2S/PCMx
	CCU->I2S_BGR_REG |= (UINT32_C(1) << (16 + ix));	// I2S/PCMx Reset
	//PRINTF("allwnr_t113_get_i2s1_freq = %" PRIuFAST32 "\n", ix == 1 ? allwnr_t113_get_i2s1_freq() : allwnr_t113_get_i2s2_freq());

#elif CPUSTYLE_A133
    #warning CPUSTYLE_A133 to be implemented

#elif CPUSTYLE_A733

	volatile uint32_t * clk_reg;
	volatile uint32_t * bgr_reg;
	switch (ix)
	{
	case 0:
		bgr_reg = & CCU->I2SPCM0_BGR_REG;
		clk_reg = & CCU->I2SPCM0_CLK_REG;
		break;
	case 1:
		bgr_reg = & CCU->I2SPCM1_BGR_REG;
		clk_reg = & CCU->I2SPCM1_CLK_REG;
		break;
	case 2:
		bgr_reg = & CCU->I2SPCM2_BGR_REG;
		clk_reg = & CCU->I2SPCM2_CLK_REG;
		break;
	case 3:
		bgr_reg = & CCU->I2SPCM3_BGR_REG;
		clk_reg = & CCU->I2SPCM3_CLK_REG;
		break;
	case 4:
		bgr_reg = & CCU->I2SPCM4_BGR_REG;
		clk_reg = & CCU->I2SPCM4_CLK_REG;
		break;
	}

	const unsigned long src = 0x03;
	//	CLK_SRC_SEL.
	//	Clock Source Select
	//	000: AUDIO0PLL4X
	//	001: AUDIO1PLL_DIV2
	//	010: AUDIO1PLL_DIV5
	//	011: PERI0_200M
	unsigned long clk;
	switch (src)
	{
	default:
	case 0x00:
		clk = allwnr_a733_get_audio0pll4x_freq();
		break;
	case 0x01:
		clk = allwnr_a733_get_audio1pll_div2_freq();
		break;
	case 0x02:
		clk = allwnr_a733_get_audio1pll_div5_freq();
		break;
	case 0x03:
		clk = allwnr_a733_get_pll_peri0_200M_freq();
		break;
	}
	//TP();
	const unsigned value = calcdivround2(clk, mclkf);
	PRINTF("i2s%u: value=%u, mclkf=%u, (clk=%lu)\n", ix, value, mclkf, clk);

	* clk_reg =
		1 * (UINT32_C(1) << 31) |				// I2S/PCM1_CLK_GATING: 1: Clock is ON
		src * (UINT32_C(1) << 24) |	// CLK_SRC_SEL
		(0x1F & (value - 1)) * (UINT32_C(1) << 0) |	// Factor M (0..31)
		0;

	* bgr_reg |= (UINT32_C(1) << 0);		// Gating Clock for I2S/PCMx
	* bgr_reg |= (UINT32_C(1) << 16);		// I2S/PCMx Reset

#else
	#error Unhandled CPUSTYLE_xxx

#endif
}

static void hardware_i2s_initialize(unsigned ix, I2S_PCM_TypeDef * i2s, int master, unsigned NSLOTS, unsigned lrckf, unsigned framebits, unsigned din, unsigned dout, int useDMA)
{
	const unsigned bclkf = lrckf * framebits;
	const unsigned mclkf = lrckf * 256;

#if defined (AHUB) && CPUSTYLE_T507
	const unsigned apbiftxix = getAPBIFtx(ix);	// APBIF_TXn index
	const unsigned apbifrxix = getAPBIFrx(ix);	// APBIF_RXn index
	const uint_fast32_t ws = width2fmt(framebits / NSLOTS);	// 7: 32 bit

	{
		// AHUB = top level
		/* Установка формата обмна */
		const unsigned damix = 0;
		const uint_fast32_t APBIF_TXDIFn_GAT = UINT32_C(1) << (31 - apbiftxix);	// bita 31..29
		const uint_fast32_t APBIF_RXDIFn_GAT = UINT32_C(1) << (27 - apbifrxix);	// bita 27..25
		const uint_fast32_t I2Sx_GAT = UINT32_C(1) << (23 - ix);	// bita 23..20
		const uint_fast32_t DAMx_GAT = 0*UINT32_C(1) << (15 - damix);	// bita 15..14

		const uint_fast32_t APBIF_TXDIFn_RST = UINT32_C(1) << (31 - apbiftxix);	// bita 31..29
		const uint_fast32_t APBIF_RXDIFn_RST = UINT32_C(1) << (27 - apbifrxix);	// bita 27..25
		const uint_fast32_t I2Sx_RST = UINT32_C(1) << (23 - ix);	// bita 23..20
		const uint_fast32_t DAMx_RST = 0*UINT32_C(1) << (15 - damix);	// bita 15..14

		AHUB->AHUB_GAT |= APBIF_TXDIFn_GAT | APBIF_RXDIFn_GAT | I2Sx_GAT | DAMx_GAT;
		(void) AHUB->AHUB_GAT;
		AHUB->AHUB_RST |= APBIF_TXDIFn_RST | APBIF_RXDIFn_RST | I2Sx_RST | DAMx_RST;
		(void) AHUB->AHUB_RST;
		//PRINTF("NSLOTS=%d, ix=%d, apbifrxix=%d, apbiftxix=%d\n", NSLOTS, ix, apbifrxix, apbiftxix);

		const unsigned txchannum = 0;	// TXn_CHAN_NUM
		const unsigned rxchannum = 0;	// RXn_CHAN_NUM

		AHUB->APBIF_RX [apbifrxix].APBIF_RXn_CTRL = (ws << 16) | (rxchannum << 8) | ((NSLOTS - 1) << 8);
		AHUB->APBIF_TX [apbiftxix].APBIF_TXn_CTRL = (ws << 16) | (txchannum << 8) | ((NSLOTS - 1) << 8);

//		PRINTF("APBIF_RX%uFIFO_CTRL=%08X\n", apbifrxix, (unsigned) AHUB->APBIF_RX [apbifrxix].APBIF_RXnFIFO_CTRL);	// APBIF_RXnFIFO_CTRL=00000400
//		PRINTF("APBIF_TX%uFIFO_CTRL=%08X\n", apbiftxix, (unsigned) AHUB->APBIF_TX [apbiftxix].APBIF_TXnFIFO_CTRL);	// APBIF_TXnFIFO_CTRL=00000200
//
//		AHUB->APBIF_RX [apbifrxix].APBIF_RXnFIFO_CTRL = 0x00000400;
//		AHUB->APBIF_TX [apbiftxix].APBIF_TXnFIFO_CTRL = 0x00000400;
//
//		PRINTF("APBIF_RX%uFIFO_CTRL=%08X\n", apbifrxix, (unsigned) AHUB->APBIF_RX [apbifrxix].APBIF_RXnFIFO_CTRL);	// APBIF_RXnFIFO_CTRL=00000400
//		PRINTF("APBIF_TX%uFIFO_CTRL=%08X\n", apbiftxix, (unsigned) AHUB->APBIF_TX [apbiftxix].APBIF_TXnFIFO_CTRL);	// APBIF_TXnFIFO_CTRL=00000200

		AHUB->APBIF_RX [apbifrxix].APBIF_RXnIRQ_CTRL =
			!! useDMA * (UINT32_C(1) << 3) |	// RXn_DRQ
			1 * (UINT32_C(1) << 2) |    // RXn_UI - Overrun ?
			! useDMA * (UINT32_C(1) << 0) |    // RXnAI_EN
			0;

		AHUB->APBIF_TX [apbiftxix].APBIF_TXnIRQ_CTRL =
			!! useDMA * (UINT32_C(1) << 3) |	// TXn_DRQ
			1 * (UINT32_C(1) << 1) |    // TXn_UI - underrun
			! useDMA * (UINT32_C(1) << 0) |	// TXnE_INT
			0;
		//arm_hardware_set_handler_realtime(AHUB_IRQn, T507_AHUB_handler);
	}

	{
		const unsigned txrx_offset = 1;	// Каналы I2S
		const unsigned dinmask = 1U << din;
		const unsigned doutmask = 1U << dout;
		/* I2S part */
		i2s->I2Sn_CTL =
			!! master * (UINT32_C(1) << 18) |	// BCLK/LRCK Direction 0:Input 1:Output
			(0x0F & dinmask) * (UINT32_C(1) << 12) |	// SDI3_EN..SDI0_EN
			(0x0F & doutmask) * (UINT32_C(1) << 8) |	// SDO3_EN..SDO0_EN
			1 * (UINT32_C(1) << 4) |	// MODE_SEL 01: Left mode(offset 0: L-J Mode; offset 1: I2S mode)
			0;
		i2s->I2Sn_FMT0 =
			0 * (UINT32_C(1) << 7) | 						// BCLK_POLARITY 1: Invert mode, DOUT drives data at positive edge
			0 * (UINT32_C(1) << 3) | 						// EDGE_TRANSFER 1: Invert mode, DOUT drives data at positive edge
			((framebits / 2) - 1) * (UINT32_C(1) << 8) |	// LRCK_PERIOD - for I2S - each channel width
			ws * (UINT32_C(1) << 4) |	// SR Sample Resolution . 0x03 - 16 bit, 0x07 - 32 bit
			ws * (UINT32_C(1) << 0) |	// SW Slot Width Select . 0x03 - 16 bit, 0x07 - 32 bit
			0;
		i2s->I2Sn_FMT1 = 0;

		if (master)
		{
			// Configure clock dividers if master mode

			// Need i2s1: mclkf=12288000, bclkf=3072000, lrckf=48000
			// (pin P2-5) bclk = 3.4 MHz, BCLKDIV=CLKD_Div64
			// (pin P2-6) lrck = 53 khz
			// (pin P2-7) mclk = 13.7 MHz, MCLKDIV=CLKD_Div16
			// BCLK = MCLK / BCLKDIV
			/* PI0 H_I2S0_MCLK pin 32	*/
			/* PI1 H_I2S0_BCLK pin 31 */
			const uint_fast32_t clk = allwnr_t507_get_ahub_freq();
			const unsigned mclkdiv = 2;//calcdivround2(clk, mclkf);	// 2
			const unsigned bclkdiv = 16;//calcdivround2(clk, bclkf);	// 16
//			PRINTF("i2s%u: mclkf=%u, bclkf=%u, NSLOTS=%u, ahub_freq=%u\n", ix, mclkf, bclkf, NSLOTS, (unsigned) allwnr_t507_get_ahub_freq());
//			PRINTF("i2s%u: need mclkdiv=%u, bclkdiv=%u\n", ix, mclkdiv, bclkdiv);
//			PRINTF("i2s%u: bclkout=%u\n", ix, (unsigned) (allwnr_t507_get_ahub_freq() / bclkdiv));

			i2s->I2Sn_CLKD =
				!! master * (UINT32_C(1) << 8) |	// 1: Enable MCLK Output
				ratio2div(mclkdiv) * (UINT32_C(1) << 0) |		/* MCLKDIV */
				ratio2div(bclkdiv) * (UINT32_C(1) << 4) |		/* BCLKDIV */
				0;
		}
		else
		{
			// Slave
			i2s->I2Sn_CLKD =
				!! master * (UINT32_C(1) << 8) |	// 1: Enable MCLK Output
				0x0F * (UINT32_C(1) << 0) |		/* MCLKDIV CLKD_Div192 */
				0x0F * (UINT32_C(1) << 4) |		/* BCLKDIV CLKD_Div192 */
				0;
		}

		i2s->I2Sn_CHCFG =
			(NSLOTS - 1) * (UINT32_C(1) << 4) |	// RX_CHAN_NUM
			(NSLOTS - 1) * (UINT32_C(1) << 0) |	// TX_CHAN_NUM
			0;


		ASSERT(din < 4);
		ASSERT(dout < 4);

		i2s->I2Sn_SDOUT [0].I2Sn_SDOUTm_SLOTCTR =
			(NSLOTS - 1) *  (UINT32_C(1) << 16) |	// SDOUTm_SLOT_NUM
			txrx_offset * (UINT32_C(1) << 20) |	// SDOUTm_OFFSET
			0xFFFF |	// SDOUTm_SLOT_EN
			0;
		i2s->I2Sn_SDOUT [1].I2Sn_SDOUTm_SLOTCTR =
			0;
		i2s->I2Sn_SDOUT [2].I2Sn_SDOUTm_SLOTCTR =
			0;
		i2s->I2Sn_SDOUT [3].I2Sn_SDOUTm_SLOTCTR =
			0;

		i2s->I2Sn_SDIN_SLOTCTR =
			txrx_offset * (UINT32_C(1) << 20) |		// RX_OFFSET (need 1 for I2S mode)
			(NSLOTS - 1) * (UINT32_C(1) << 16) |	// SDIN Slot number Select for each output
			0;

		I2S_fill_RXCHMAP(i2s, din, NSLOTS);

		i2s->I2Sn_CTL |=
			1 * (UINT32_C(1) << 2) |	// TXEN
			1 * (UINT32_C(1) << 1) |	// RXEN
			0;
		i2s->I2Sn_CTL |=
			1 * (UINT32_C(1) << 0) |	// GEN Globe Enable
			0;
	}

	const unsigned rxcontpos = (ix != 3) ? (27 - ix) : 23;	// From selected I2S: I2S0_TXDIF..:I2S3_TXDIF
	AHUB->APBIF_RX [apbifrxix].APBIF_RXn_CONT = (UINT32_C(1) << rxcontpos);
	i2s->I2Sn_RXDIF_CONT = (UINT32_C(1) << (31 - apbiftxix)); // RXn_CONTACT_RXDIF APBIF_TXDIF0..APBIF_TXDIF2

#elif CPUSTYLE_A64
	/* Установка формата обмна */
	#warning CPUSTYLE_A64 to be implemented
	/* Установка формата обмна */
	// Каналы I2S

	// Данные на выходе меняются по спадающему фронту (I2S complaint)
	//	BCLK_POLARITY = 0, EDGE_TRANSFER = 0, DIN sample data at positive edge;
	//	BCLK_POLARITY = 0, EDGE_TRANSFER = 1, DIN sample data at negative edge;
	//	BCLK_POLARITY = 1, EDGE_TRANSFER = 0, DIN sample data at negative edge;
	//	BCLK_POLARITY = 1, EDGE_TRANSFER = 1, DIN sample data at positive edge.
	const uint_fast32_t fmt0 =
		0 * (UINT32_C(1) << 19) | 						// BCLK_POLARITY 1: Invert mode, DOUT drives data at positive edge
		0 * (UINT32_C(1) << 3) | 						// EDGE_TRANSFER 1: Invert mode, DOUT drives data at positive edge
		((framebits / 2) - 1) * (UINT32_C(1) << 8) |	// LRCK_PERIOD - for I2S - each channel width
		width2fmt(framebits / NSLOTS) * (UINT32_C(1) << 4) |	// SR Sample Resolution . 0x03 - 16 bit, 0x07 - 32 bit
		width2fmt(framebits / NSLOTS) * (UINT32_C(1) << 0) |	// SW Slot Width Select . 0x03 - 16 bit, 0x07 - 32 bit
		0;
	i2s->I2S_PCM_FMT0 = fmt0;
	ASSERT(i2s->I2S_PCM_FMT0 == fmt0);
	i2s->I2S_PCM_FMT1 =
		0;

	if (framebits < 64)
	{
		// Данные берутся/появляются в младшей части регистра FIFO
		// I2S/PCM FIFO Control Register
		i2s->I2S_PCM_FCTL = (i2s->I2S_PCM_FCTL & ~ (UINT32_C(0x07))) |
			1 * (UINT32_C(1) << 2) |	// TXIM Mode 1: TXFIFO[31:0] = {APB_WDATA[19:0], 12’h0}
			3 * (UINT32_C(1) << 0) |	// RXOM Mode 3: APB_RDATA[31:0] = {16{RXFIFO[31], RXFIFO[31:16]}
			0;
	}
	//i2s->I2S_PCM_FCTL |= (UINT32_C(1) << 31);

	ASSERT(NSLOTS >= 1 && NSLOTS <= 8);
	// I2S/PCM Channel Configuration Register
	i2s->I2S_PCM_CHCFG =
		(NSLOTS - 1) * (UINT32_C(1) << 4) |	// RX_SLOT_NUM 0111: 7 channel or slot 0001: 2 channel or slot
		(NSLOTS - 1) * (UINT32_C(1) << 0) |	// TX_SLOT_NUM 0111: 7 channel or slot 0001: 2 channel or slot
		0;

	// Need i2s1: mclkf=12288000, bclkf=3072000, lrckf=48000
	// (pin P2-5) bclk = 3.4 MHz, BCLKDIV=CLKD_Div64
	// (pin P2-6) lrck = 53 khz
	// (pin P2-7) mclk = 13.7 MHz, MCLKDIV=CLKD_Div16
	// BCLK = MCLK / BCLKDIV
//	const unsigned mclkdiv = clk / mclkf;
//	const unsigned bclkdiv = clk / bclkf;


	if (master)
	{
		const unsigned mclkratio = 2; //1;
		const unsigned bclkratio = 8; //256 / framebits;
		i2s->I2S_PCM_CLKD =
			!! master * (UINT32_C(1) << 8) |		// MCLKO_EN
			ratio2div(mclkratio) * (UINT32_C(1) << 0) |		/* MCLKDIV */
			ratio2div(bclkratio) * (UINT32_C(1) << 4) |		/* BCLKDIV */
			0;

		PRINTF("I2S%u: MCLKDIV=%u, BCLKDIV=%u, framebits=%u\n", ix, mclkratio, bclkratio, framebits);
	}
	else
	{
		i2s->I2S_PCM_CLKD = 0xFF;
	}

	const unsigned txrx_offset = 1;		// I2S format

	ASSERT(din < 4);
	ASSERT(dout < 1);
	// I2S/PCM Control Register
	i2s->I2S_PCM_CTL = 0;
	i2s->I2S_PCM_CTL =
		(UINT32_C(1) << dout) * (UINT32_C(1) << 8) |	// mask: DOUT3_EN..DOUT0_EN
		master * (UINT32_C(1) << 18) | // BCLK_OUT
		master * (UINT32_C(1) << 17) | // LRCK_OUT
		1 * (UINT32_C(1) << 4) |	// left mode, need offset=1 for I2S
		0;

	i2s->I2S_PCM_RXCHSEL =
		txrx_offset * (UINT32_C(1) << 12) |	// RX_OFFSET (need for I2S mode)
		(NSLOTS - 1) * (UINT32_C(1) << 0) |	// RX Channel (Slot) Number Select for Input 0111: 8 channel or slot
		0;

	const portholder_t txchsel =
		txrx_offset * (UINT32_C(1) << 12) |	// TX3 Offset Tune (TX3 Data offset to LRCK)
		//0xFF * (UINT32_C(1) << 4) |		// TX3 Channel (Slot) Enable
		0x01 * (UINT32_C(1) << 4) |		// TX3 Channel (Slot) Enable
		(NSLOTS - 1) * (UINT32_C(1) << 0) |	// TX3 Channel (Slot) Number Select for Each Output
		0;

	i2s->I2S_PCM_TX0CHSEL = !! (doutmask & 0x01) * txchsel;
	i2s->I2S_PCM_TX1CHSEL = !! (doutmask & 0x02) * txchsel;
	i2s->I2S_PCM_TX2CHSEL = !! (doutmask & 0x04) * txchsel;
	i2s->I2S_PCM_TX3CHSEL = !! (doutmask & 0x08) * txchsel;

	/* Простое отображение каналов с последовательно увеличивающимся номером */
	I2S_fill_RXCHMAP(i2s, din, NSLOTS);
	I2S_fill_TXxCHMAP(i2s, 0, dout, NSLOTS);	// I2S_PCM_TX0CHMAPx
	I2S_fill_TXxCHMAP(i2s, 1, dout, NSLOTS);	// I2S_PCM_TX1CHMAPx
	I2S_fill_TXxCHMAP(i2s, 2, dout, NSLOTS);	// I2S_PCM_TX2CHMAPx
	I2S_fill_TXxCHMAP(i2s, 3, dout, NSLOTS);	// I2S_PCM_TX3CHMAPx

	i2s->I2S_PCM_ISTA = 0xFF;	// clear all nnterrupts

	i2s->I2S_PCM_INT = 0;
	i2s->I2S_PCM_INT |= (UINT32_C(1) << 7); // TX_DRQ
	i2s->I2S_PCM_INT |= (UINT32_C(1) << 3); // RX_DRQ

	i2s->I2S_PCM_INT |= (UINT32_C(1) << 6); // TXUI_EN TXFIFO Underrun Interrupt Enable
	i2s->I2S_PCM_INT |= (UINT32_C(1) << 2); // RXUI_EN RXFIFO Overrun Interrupt Enable

	//i2s->I2S_PCM_INT |= 0xFF;
//	arm_hardware_set_handler_system(I2S_PCMx_IRQn, I2S_PCMx_IrqHandler);

#elif (CPUSTYLE_T113 || CPUSTYLE_F133 || CPUSTYLE_A733)
	/* Установка формата обмна */
	// Каналы I2S

	// Данные на выходе меняются по спадающему фронту (I2S complaint)
	//	BCLK_POLARITY = 0, EDGE_TRANSFER = 0, DIN sample data at positive edge;
	//	BCLK_POLARITY = 0, EDGE_TRANSFER = 1, DIN sample data at negative edge;
	//	BCLK_POLARITY = 1, EDGE_TRANSFER = 0, DIN sample data at negative edge;
	//	BCLK_POLARITY = 1, EDGE_TRANSFER = 1, DIN sample data at positive edge.
	const uint_fast32_t fmt0 =
		0 * (UINT32_C(1) << 7) | 						// BCLK_POLARITY 1: Invert mode, DOUT drives data at positive edge
		0 * (UINT32_C(1) << 3) | 						// EDGE_TRANSFER 1: Invert mode, DOUT drives data at positive edge
		((framebits / 2) - 1) * (UINT32_C(1) << 8) |	// LRCK_PERIOD - for I2S - each channel width
		width2fmt(framebits / NSLOTS) * (UINT32_C(1) << 4) |	// SR Sample Resolution . 0x03 - 16 bit, 0x07 - 32 bit
		width2fmt(framebits / NSLOTS) * (UINT32_C(1) << 0) |	// SW Slot Width Select . 0x03 - 16 bit, 0x07 - 32 bit
		0;
	i2s->I2S_PCM_FMT0 = fmt0;
	ASSERT(i2s->I2S_PCM_FMT0 == fmt0);
	i2s->I2S_PCM_FMT1 =
		0;

	if (framebits < 64)
	{
		// Данные берутся/появляются в младшей части регистра FIFO
		// I2S/PCM FIFO Control Register
		i2s->I2S_PCM_FCTL = (i2s->I2S_PCM_FCTL & ~ (0x07uL)) |
			1 * (UINT32_C(1) << 2) |	// TXIM Mode 1: TXFIFO[31:0] = {APB_WDATA[19:0], 12’h0}
			3 * (UINT32_C(1) << 0) |	// RXOM Mode 3: APB_RDATA[31:0] = {16{RXFIFO[31], RXFIFO[31:16]}
			//(UINT32_C(1) << 31) |	// A733: hub?
			0;
	}

	// I2S/PCM Channel Configuration Register
	i2s->I2S_PCM_CHCFG =
		(NSLOTS - 1) * (UINT32_C(1) << 4) |	// RX_SLOT_NUM 0111: 7 channel or slot 0001: 2 channel or slot
		(NSLOTS - 1) * (UINT32_C(1) << 0) |	// TX_SLOT_NUM 0111: 7 channel or slot 0001: 2 channel or slot
		0;

	// Need i2s1: mclkf=12288000, bclkf=3072000, lrckf=48000
	// (pin P2-5) bclk = 3.4 MHz, BCLKDIV=CLKD_Div64
	// (pin P2-6) lrck = 53 khz
	// (pin P2-7) mclk = 13.7 MHz, MCLKDIV=CLKD_Div16
	// BCLK = MCLK / BCLKDIV
//	const unsigned mclkdiv = clk / mclkf;
//	const unsigned bclkdiv = clk / bclkf;


	if (master)
	{
		const unsigned mclkratio = 1;
		const unsigned bclkratio = 256 / framebits;
		i2s->I2S_PCM_CLKD =
			!! master * (UINT32_C(1) << 8) |		// MCLKO_EN
			ratio2div(mclkratio) * (UINT32_C(1) << 0) |		/* MCLKDIV */
			ratio2div(bclkratio) * (UINT32_C(1) << 4) |		/* BCLKDIV */
			0;

		//PRINTF("I2S%u: MCLKDIV=%u, BCLKDIV=%u, framebits=%u\n", ix, mclkratio, bclkratio, framebits);
	}
	else
	{
		i2s->I2S_PCM_CLKD =
		!! master * (UINT32_C(1) << 8) |		// MCLKO_EN (0)
		0x0F * (UINT32_C(1) << 0) |		/* MCLKDIV */
		0x0F * (UINT32_C(1) << 4) |		/* BCLKDIV */
		0;
	}

	const unsigned txrx_offset = 1;		// I2S format
	const unsigned dinmask = 1U << din;
	const unsigned doutmask = 1U << dout;

	ASSERT(din < 4);
	ASSERT(dout < 4);
	// I2S/PCM Control Register
	i2s->I2S_PCM_CTL = 0;
	i2s->I2S_PCM_CTL =
		doutmask * (UINT32_C(1) << 8) |	// mask: DOUT3_EN..DOUT0_EN
		!! master * (UINT32_C(1) << 18) | // BCLK_OUT
		!! master * (UINT32_C(1) << 17) | // LRCK_OUT
		1 * (UINT32_C(1) << 4) |	// left mode, need offset=1 for I2S
		0;

	if (! useDMA)
	{
		ASSERT(ix >= 1);
	    //arm_hardware_set_handler_realtime(I2S_PCM1_IRQn + ix - 1, t113_iq_fifo_handler);
	}

#if WITHFPGAIF_FRAMEBITS == 64 && WITHFPGAIF_USE_I2S_DIN12 == 1
	i2s->I2S_PCM_RXCHSEL =
		txrx_offset * (UINT32_C(1) << 20) |	// RX_OFFSET (need for I2S mode)
		((NSLOTS * 2) - 1) * (UINT32_C(1) << 16) |	// RX Channel (Slot) Number Select for Input 0011: 4 channel or slot, 2 x 64b on two(!) DINx
		0;
		/* 4x RX slots (32b/slot) for 2x DINx. The calculated NSLOT here is 2 (with 64b frame / DINx), x2 = 4, -1 = 3, bin 0011 - Ok */
#else
	i2s->I2S_PCM_RXCHSEL =
		txrx_offset * (UINT32_C(1) << 20) |	// RX_OFFSET (need for I2S mode)
		(NSLOTS  - 1) * (UINT32_C(1) << 16) |	// RX Channel (Slot) Number Select for Input 0111: 8 channel or slot
		0;
#endif

	const portholder_t txchsel =
		txrx_offset * (UINT32_C(1) << 20) |	// TX3 Offset Tune (TX3 Data offset to LRCK)
		(NSLOTS - 1) * (UINT32_C(1) << 16) |	// TX3 Channel (Slot) Number Select for Each Output
		0xFFFF * (UINT32_C(1) << 0) |		// TX3 Channel (Slot) Enable
		0;
		/* 2x TX slots (32b/slot) for 1x DOUTx. The calculated NSLOT here is 2 (with 64b frame / DINx), -1 = 1, bin 0001 - Ok */

	i2s->I2S_PCM_TX0CHSEL = !! (doutmask & 0x01) * txchsel;
	i2s->I2S_PCM_TX1CHSEL = !! (doutmask & 0x02) * txchsel;
	i2s->I2S_PCM_TX2CHSEL = !! (doutmask & 0x04) * txchsel;
	i2s->I2S_PCM_TX3CHSEL = !! (doutmask & 0x08) * txchsel;

	/* Простое отображение каналов с последовательно увеличивающимся номером */
	#if WITHFPGAIF_FRAMEBITS == 64 && WITHFPGAIF_USE_I2S_DIN12 == 1
	I2S_fill_RXCHMAP(i2s, 1, NSLOTS); // DIN1, 2 slot_32b for 64b i/q - only one DDC channel
	I2S_fill_RXCHMAP(i2s, 2, NSLOTS); // DIN2, 2 slot_32b for 64b i/q - only one DDC channel
	#else
	I2S_fill_RXCHMAP(i2s, din, NSLOTS);
	#endif

	I2S_fill_TXxCHMAP(i2s, 0, dout, NSLOTS);	// I2S_PCM_TX0CHMAPx
	I2S_fill_TXxCHMAP(i2s, 1, dout, NSLOTS);	// I2S_PCM_TX1CHMAPx
	I2S_fill_TXxCHMAP(i2s, 2, dout, NSLOTS);	// I2S_PCM_TX2CHMAPx
	I2S_fill_TXxCHMAP(i2s, 3, dout, NSLOTS);	// I2S_PCM_TX3CHMAPx

	i2s->I2S_PCM_INT = 0;
	i2s->I2S_PCM_INT |= (UINT32_C(1) << 7); // TX_DRQ
	i2s->I2S_PCM_INT |= (UINT32_C(1) << 3); // RX_DRQ

	i2s->I2S_PCM_INT |= (UINT32_C(1) << 6); // TXUI_EN TXFIFO Underrun Interrupt Enable
	i2s->I2S_PCM_INT |= (UINT32_C(1) << 2); // RXUI_EN RXFIFO Overrun Interrupt Enable

#if 0
	//arm_hardware_set_handler_system(I2S1_IRQn + ix - 1, I2S_PCMx_IrqHandler);
	arm_hardware_set_handler_system(I2S0_IRQn, I2S_PCM0_IrqHandler);
	arm_hardware_set_handler_system(I2S1_IRQn, I2S_PCM1_IrqHandler);
#endif

#elif CPUSTYLE_A133
    #warning CPUSTYLE_A133 to be implemented
//
//#elif CPUSTYLE_A733
//	#warning CPUSTYLE_A733 to be implemented

#else
	#error Unhandled CPUSTYLE_xxx
#endif
}

static void hardware_i2s_enable(unsigned ix, I2S_PCM_TypeDef * i2s, uint_fast8_t en)
{
#if defined (AHUB) && CPUSTYLE_T507
	/* Соответствующий i2S не работает напрямую с DMA */
	const unsigned apbiftxix = getAPBIFtx(ix);	// APBIF_TXn index
	const unsigned apbifrxix = getAPBIFrx(ix);	// APBIF_RXn index
	if (en)
	{
		AHUB->APBIF_RX [apbifrxix].APBIF_RXn_CTRL |= (UINT32_C(1) << 4);	// RXn_START
		AHUB->APBIF_TX [apbiftxix].APBIF_TXn_CTRL |= (UINT32_C(1) << 4);	// TXn_START
	}
	else
	{
		AHUB->APBIF_TX [apbiftxix].APBIF_TXn_CTRL &= ~ (UINT32_C(1) << 4);	// TXn_START
		AHUB->APBIF_RX [apbifrxix].APBIF_RXn_CTRL &= ~ (UINT32_C(1) << 4);	// RXn_START
	}
#else
	if (en)
	{
		i2s->I2S_PCM_CTL |=
			(UINT32_C(1) << 2) |	// TXEN
			(UINT32_C(1) << 1) |	// RXEN
			0;
		i2s->I2S_PCM_CTL |= (UINT32_C(1) << 0); // GEN Globe Enable
	}
	else
	{
		i2s->I2S_PCM_CTL &= ~ (UINT32_C(1) << 0); // GEN Globe Enable
		i2s->I2S_PCM_CTL &= ~ (UINT32_C(1) << 2); // TXEN
		i2s->I2S_PCM_CTL &= ~ (UINT32_C(1) << 1); // RXEN
	}
#endif
}

#define CODEC1_NCH 2	/* всегда стерео */

#if defined(I2S0) && WITHI2S0HW

static void hardware_i2s0_enable(uint_fast8_t state)
{
	hardware_i2s_enable(0, I2S0, state);
}

// Codec initialize
static void hardware_i2s0_master_duplex_initialize_codec1(void)
{
	const int master = 1;
	hardware_i2s_clock(0, I2S0, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS);
	hardware_i2s_initialize(0, I2S0, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS, HARDWARE_I2S0HW_DIN, HARDWARE_I2S0HW_DOUT, HARDWARE_I2S0HW_USEDMA);
	I2S0HW_INITIALIZE(master);
}

static void hardware_i2s0_slave_duplex_initialize_codec1(void)
{
	const int master = 0;
	hardware_i2s_clock(0, I2S0, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS);
	hardware_i2s_initialize(0, I2S0, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS, HARDWARE_I2S0HW_DIN, HARDWARE_I2S0HW_DOUT, HARDWARE_I2S0HW_USEDMA);
	I2S0HW_INITIALIZE(master);
}

// FPGA interface
static void hardware_i2s0_master_duplex_initialize_fpga(void)
{
	const int master = 1;
	hardware_i2s_clock(0, I2S0, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS);
	hardware_i2s_initialize(0, I2S0, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS, HARDWARE_I2S0HW_DIN, HARDWARE_I2S0HW_DOUT, HARDWARE_I2S0HW_USEDMA);
	I2S0HW_INITIALIZE(master);
}

static void hardware_i2s0_slave_duplex_initialize_fpga(void)
{
	const int master = 0;
	hardware_i2s_clock(0, I2S0, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS);
	hardware_i2s_initialize(0, I2S0, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS, HARDWARE_I2S0HW_DIN, HARDWARE_I2S0HW_DOUT, HARDWARE_I2S0HW_USEDMA);
	I2S0HW_INITIALIZE(master);
}

#endif /* defined(I2S0) && WITHI2S0HW */

#if defined(I2S1) && WITHI2S1HW

static void hardware_i2s1_enable(uint_fast8_t state)
{
	hardware_i2s_enable(1, I2S1, state);
}

// Codec initialize
static void hardware_i2s1_master_duplex_initialize_codec1(void)
{
	const int master = 1;
	hardware_i2s_clock(1, I2S1, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS);
	hardware_i2s_initialize(1, I2S1, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS, HARDWARE_I2S1HW_DIN, HARDWARE_I2S1HW_DOUT, HARDWARE_I2S1HW_USEDMA);
	I2S1HW_INITIALIZE(master);
}

// HDMI initialize
static void hardware_i2s1_master_duplex_initialize_hdmi48(void)
{
	const int master = 1;
	unsigned NSLOTS = 2;	// stereo
	unsigned framebits = (WITHADAPTERHDMIWIDTH + WITHADAPTERHDMISHIFT) * NSLOTS;
	hardware_i2s_clock(1, I2S1, master, NSLOTS, ARMI2SRATE, framebits);
	hardware_i2s_initialize(1, I2S1, master, NSLOTS, ARMI2SRATE, framebits, HARDWARE_I2S1HW_DIN, HARDWARE_I2S1HW_DOUT, HARDWARE_I2S1HW_USEDMA);
	//I2S1HW_INITIALIZE(master);
}

static void hardware_i2s1_slave_duplex_initialize_codec1(void)
{
	const int master = 0;
	hardware_i2s_clock(1, I2S1, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS);
	hardware_i2s_initialize(1, I2S1, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS, HARDWARE_I2S1HW_DIN, HARDWARE_I2S1HW_DOUT, HARDWARE_I2S1HW_USEDMA);
	I2S1HW_INITIALIZE(master);
}

static void hardware_i2s1_slave_duplex_initialize_fpga(void)
{
	const int master = 0;
	hardware_i2s_clock(1, I2S1, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS);
	hardware_i2s_initialize(1, I2S1, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS, HARDWARE_I2S1HW_DIN, HARDWARE_I2S1HW_DOUT, HARDWARE_I2S1HW_USEDMA);
	I2S1HW_INITIALIZE(master);
}

#endif /* defined(I2S1) && WITHI2S1HW */

#if defined(I2S2) && WITHI2S2HW

static void hardware_i2s2_enable(uint_fast8_t state)
{
	hardware_i2s_enable(2, I2S2, state);
}

static void hardware_i2s2_slave_duplex_initialize_codec1(void)
{
	const int master = 0;
	hardware_i2s_clock(2, I2S2, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS);
	hardware_i2s_initialize(2, I2S2, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS, HARDWARE_I2S2HW_DIN, HARDWARE_I2S1HW_DOUT, HARDWARE_I2S2HW_USEDMA);
	I2S2HW_INITIALIZE(master);
}

static void hardware_i2s2_master_duplex_initialize_codec1(void)
{
	const int master = 1;
	hardware_i2s_clock(2, I2S2, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS);
	hardware_i2s_initialize(2, I2S2, master, CODEC1_NCH, ARMI2SRATE, CODEC1_FRAMEBITS, HARDWARE_I2S2HW_DIN, HARDWARE_I2S2HW_DOUT, HARDWARE_I2S2HW_USEDMA);
	I2S2HW_INITIALIZE(master);
}

static void hardware_i2s2_slave_duplex_initialize_fpga(void)
{
	const int master = 0;
	hardware_i2s_clock(2, I2S2, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS);
	hardware_i2s_initialize(2, I2S2, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS, HARDWARE_I2S2HW_DIN, HARDWARE_I2S2HW_DOUT, HARDWARE_I2S2HW_USEDMA);
	I2S2HW_INITIALIZE(master);
}

// FPGA interface
static void hardware_i2s2_master_duplex_initialize_fpga(void)
{
	const int master = 1;
	hardware_i2s_clock(2, I2S2, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS);
	hardware_i2s_initialize(2, I2S2, master, WITHFPGAIF_FRAMEBITS / 32, ARMSAIRATE, WITHFPGAIF_FRAMEBITS, HARDWARE_I2S2HW_DIN, HARDWARE_I2S2HW_DOUT, HARDWARE_I2S2HW_USEDMA);
	I2S2HW_INITIALIZE(master);
}

#endif /* defined(I2S2) && WITHI2S2HW */

// DMA Source/Destination Data Width
// 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
static uint_fast32_t dmac_desc_datawidth(unsigned width)
{
	switch (width)
	{
	default:
	case 8: 	return 0x00;
	case 16: 	return 0x01;
	case 32: 	return 0x02;
	case 64: 	return 0x03;
	}
}

/* Приём от кодека */
/* от встроенного в процессор или подключенного по I2S */
static void DMA_I2Sx_AudioCodec_RX_Handler_codec1(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_invalidate16rx(allocate_dmabuffer16rx());
	const uintptr_t addr = DMAC_RX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что принятыми данными */
	save_dmabuffer16rx(addr);
}


/* Передача в кодек */
/* на встроенный в процессор или подключенный по I2S */
static void DMA_I2Sx_AudioCodec_TX_Handler_codec1(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flush16tx(getfilled_dmabuffer16tx());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabuffer16tx(addr);
}


/* Передача звука в HDMI */
static void DMA_I2Sx_AudioCodec_TX_Handler_hdmi48(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flushhdmi48tx(getfilled_dmabufferhdmi48tx());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabufferhdmi48tx(addr);
}

/* Приём от кодека на скорости 8000 */
/* от встроенного в процессор или подключенного по I2S */
static void DMA_I2Sx_AudioCodec_RX_Handler_codec1_8k(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_invalidate16rx8k(allocate_dmabuffer16rx8k());
	const uintptr_t addr = DMAC_RX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что принятыми данными */
	save_dmabuffer16rx8k(addr);
}


/* Передача в кодек на скорости 8000 */
/* на встроенный в процессор или подключенный по I2S */
static void DMA_I2Sx_AudioCodec_TX_Handler_codec1_8k(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flush16tx8k(getfilled_dmabuffer16tx8k());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabuffer16tx8k(addr);
}

/* Приём от FPGA */
static void DMA_I2Sx_RX_Handler_fpga(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	const uintptr_t addr = DMAC_RX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что принятыми данными */
	save_dmabuffer32rx(addr);
}

/* Передача в FPGA */
static void DMA_I2Sx_TX_Handler_fpga(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flush32tx(getfilled_dmabuffer32tx());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabuffer32tx(addr);
}

static uintptr_t I2Sx_RX_portaddr(I2S_PCM_TypeDef * i2s, unsigned ix)
{
#if defined (AHUB) && CPUSTYLE_T507
//	static uint32_t v = 0xDEADBEEF;
//	return (uintptr_t) & v;
	(void) i2s;
	return (uintptr_t) & AHUB->APBIF_RX [getAPBIFrx(ix)].APBIF_RXnFIFO;
#else
	(void) ix;
	return (uintptr_t) & i2s->I2S_PCM_RXFIFO;
#endif
}

static uintptr_t I2Sx_TX_portaddr(I2S_PCM_TypeDef * i2s, unsigned ix)
{
#if defined (AHUB) && CPUSTYLE_T507
	(void) i2s;
	return (uintptr_t) & AHUB->APBIF_TX [getAPBIFtx(ix)].APBIF_TXnFIFO;
#else
	(void) ix;
	return (uintptr_t) & i2s->I2S_PCM_TXFIFO;
#endif
}

static unsigned I2Sx_RX_DRQ(I2S_PCM_TypeDef * i2s, unsigned ix)
{
#if defined (AHUB) && CPUSTYLE_T507
	return DMAC_SrcReqAHUB_drqr0_RX + getAPBIFrx(ix);
#else
	return DMAC_SrcReqI2S1_RX + ix - 1;
#endif
}

static unsigned I2Sx_TX_DRQ(I2S_PCM_TypeDef * i2s, unsigned ix)
{
#if defined (AHUB) && CPUSTYLE_T507
	return DMAC_DstReqAHUB_drqt0_TX + getAPBIFtx(ix);
#elif CPUSTYLE_A64
	static const unsigned drq [] =
	{
		DMAC_DstReqI2S0_TX,
		DMAC_DstReqI2S1_TX,
		DMAC_DstReqI2S2_TX,
	};
	return drq [ix];
#else
	return DMAC_DstReqI2S1_TX + ix - 1;
#endif
}

/* Universal I2S RX DMAC initialization */
static void DMAC_I2Sx_RX_initialize(
	dmac_list_t * dl,
	volatile uint32_t descr0 [] [DMAC_DESC_SIZE],
	unsigned dmach,
	I2S_PCM_TypeDef * i2s,
	unsigned ix,
	size_t dw,
	const buf_vtable_t * vtbl
	)
{
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = vtbl->datasize();
	const uintptr_t portaddr = I2Sx_RX_portaddr(i2s, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(i2s, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0 * (UINT32_C(1) << 3) | 0 * (UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(dl, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < DMACRINGSTAGES; ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, DMACRINGSTAGES, i);
		// Six words of DMAC descriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Configuration
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);			// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate(vtbl, vtbl->allocate()));	// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);			// Link to next - also set parameter
	}

	const uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, DMACRINGSTAGES * sizeof descr0 [0]);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, dl, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

/* Universal I2S TX DMAC initialization */
static void DMAC_I2Sx_TX_initialize(
	dmac_list_t * dl,
	volatile uint32_t descr0 [] [DMAC_DESC_SIZE],
	unsigned dmach,
	I2S_PCM_TypeDef * i2s,
	unsigned ix,
	size_t dw,
	const buf_vtable_t * vtbl
	)
{
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = vtbl->datasize();
	const uintptr_t portaddr = I2Sx_TX_portaddr(i2s, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(i2s, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0 * (UINT32_C(1) << 3) | 0 * (UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(dl, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < DMACRINGSTAGES; ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, DMACRINGSTAGES, i);
		// Six words of DMAC descriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Configuration
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush(vtbl, vtbl->allocate()));	// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);			// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);			// Link to next - also set parameter
	}

	const uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, DMACRINGSTAGES * sizeof descr0 [0]);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, dl, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}



#if defined (I2S0) && WITHI2S0HW

static dmac_list_t DMAC_I2S0_RX_codec1;

static void DMAC_I2S0_RX_initialize_codec1(const buf_vtable_t * vtbl)
{
	const unsigned ix = 0;	// I2S0
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16RX * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S0, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S0, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S0_RX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate16rx(allocate_dmabuffer16rx()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S0_RX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S0_TX_codec1;

static void DMAC_I2S0_TX_initialize_codec1(const buf_vtable_t * vtbl)
{
	const unsigned ix = 0;	// I2S0
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S0, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S0, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S0_TX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush16tx(allocate_dmabuffer16tx()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S0_TX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* defined (I20) && WITHI2S0HW */

#if defined (I2S1) && WITHI2S1HW

static dmac_list_t DMAC_I2S1_RX_codec1;

static void DMAC_I2S1_RX_initialize_codec1(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16RX * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S1, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_RX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate16rx(allocate_dmabuffer16rx()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_RX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S1_TX_codec1;

static void DMAC_I2S1_TX_initialize_codec1(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S1, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_TX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush16tx(allocate_dmabuffer16tx()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_TX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S1_TX_hdmi48;

static void DMAC_I2S1_TX_initialize_hdmi48(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (hdmi48bufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_HDMI_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZEHDMI48TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S1, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_TX_hdmi48, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flushhdmi48tx(allocate_dmabufferhdmi48tx()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_TX_hdmi48, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S1_RX_codec1_8k;

static void DMAC_I2S1_RX_initialize_codec1_8k(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16RX8K * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S1, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_RX_codec1_8k, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate16rx8k(allocate_dmabuffer16rx8k()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_RX_codec1_8k, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S1_TX_codec1_8k;

static void DMAC_I2S1_TX_initialize_codec1_8k(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16TX8K * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S1, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_TX_codec1_8k, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush16tx8k(allocate_dmabuffer16tx8k()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_TX_codec1_8k, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* defined (I2S1) && WITHI2S1HW */

#if defined (I2S2) && WITHI2S2HW

static dmac_list_t DMAC_I2S2_TX_codec1;

static void DMAC_I2S2_TX_initialize_codec1(const buf_vtable_t * vtbl)
{
	const unsigned ix = 2;	// I2S2
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S2, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S2, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S2_TX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush16tx(allocate_dmabuffer16tx()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S2_TX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* defined (I2S2) && WITHI2S2HW */

#if defined (I2S1) && WITHI2S1HW

static dmac_list_t DMAC_I2S1_RX_fpga;

static void DMAC_I2S1_RX_initialize_fpga(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (IFADCvalue_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_FPGA_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE32RX * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S1, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_RX_fpga, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate32rx(allocate_dmabuffer32rx()));		// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_RX_fpga, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* defined (I2S1) && WITHI2S1HW */

#if defined (I2S2) && WITHI2S2HW

// Allwinner A64 not support RX on I2S2
#if ! defined (CPUSTYLE_A64) && ! defined (CPUSTYLE_T507)

static dmac_list_t DMAC_I2S2_RX_codec1;

static void DMAC_I2S2_RX_initialize_codec1(const buf_vtable_t * vtbl)
{
	const unsigned ix = 2;	// I2S2
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16RX * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S2, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S2, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S2_RX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate16rx(allocate_dmabuffer16rx()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S2_RX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S2_RX_fpga;

static void DMAC_I2S2_RX_initialize_fpga(const buf_vtable_t * vtbl)
{
	const unsigned ix = 2;	// I2S2
	const size_t dw = sizeof (IFADCvalue_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_FPGA_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE32RX * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S2, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S2, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S2_RX_fpga, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate32rx(allocate_dmabuffer32rx()));		// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S2_RX_fpga, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* ! defined (CPUSTYLE_A64) */

#endif /* defined (I2S2) */

#if WITHI2S1HW

static dmac_list_t DMAC_I2S1_TX_fpga;

static void DMAC_I2S1_TX_initialize_fpga(const buf_vtable_t * vtbl)
{
	const unsigned ix = 1;	// I2S1
	const size_t dw = sizeof (IFDACvalue_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_FPGA_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE32TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S1, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S1, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S1_TX_fpga, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush32tx(allocate_dmabuffer32tx()));				// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S1_TX_fpga, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}
#endif

#if WITHI2S2HW

static dmac_list_t DMAC_I2S2_TX_fpga;

static void DMAC_I2S2_TX_initialize_fpga(const buf_vtable_t * vtbl)
{
	const unsigned ix = 2;	// I2S2
	const size_t dw = sizeof (IFDACvalue_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_FPGA_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE32TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S2, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S2, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S2_TX_fpga, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush32tx(allocate_dmabuffer32tx()));				// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S2_TX_fpga, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}
#endif

#if defined(I2S0) && WITHI2S0HW
static const codechw_t audiocodechw_i2s0_duplex_master =
{
	hardware_i2s0_master_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_I2S0_RX_initialize_codec1,
	DMAC_I2S0_TX_initialize_codec1,
	hardware_i2s0_enable,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s0-duplex-master"
};
#endif /* defined(I2S0) && WITHI2S0HW */

#if defined(I2S1) && WITHI2S1HW && ! WITHCODEC2_HDMI_DUPLEX_MASTER
static const codechw_t audiocodechw_i2s1_duplex_master =
{
	hardware_i2s1_master_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_I2S1_RX_initialize_codec1,
	DMAC_I2S1_TX_initialize_codec1,
	hardware_i2s1_enable,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s1-duplex-master"
};
#endif /* defined(I2S1) && WITHI2S1HW */

#if defined(I2S1) && WITHI2S1HW && WITHCODEC2_HDMI_DUPLEX_MASTER
static const codechw_t hdmihw_i2s1_duplex_master =
{
	hardware_i2s1_master_duplex_initialize_hdmi48,
	hardware_dummy_initialize,
	hardware_dummy_dma_initialize,
	DMAC_I2S1_TX_initialize_hdmi48,
	hardware_i2s1_enable,
	hardware_dummy_enable,
	& dummy_vtable,
	& dmabufferhdmi48tx_vtable,
	"hdmihw-i2s1-duplex-master"
};
#endif /* defined(I2S1) && WITHI2S1HW */

/* получить 1, 2 или 4 - чему кратен размер буфера */
static unsigned awusbadj(unsigned nbytes)
{
	return (nbytes % 4) ? ((nbytes % 2) ? 1 : 2) : 4;
}

//#define   USB2DRAM_PARAMS    	0x0f000f0f
//#define   DRAM2USB_PARAMS    	0x0f0f0f00

#if WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE)

static uintptr_t dma_invalidateuacout48(uintptr_t addr)
{
	ASSERT((addr % DCACHEROWSIZE) == 0);
	ASSERT((cachesize_dmabufferuacout48() % DCACHEROWSIZE) == 0);
	dcache_invalidate(addr, cachesize_dmabufferuacout48());
	return addr;
}

/* Приём от USB */
static void DMAC_USB_RX_handler_UACOUT48(void * ctx, unsigned dmach, unsigned irqbits)
{
	const uintptr_t newaddr = dma_invalidateuacout48(allocate_dmabufferuacout48());
	const uintptr_t addr = DMAC_RX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что принятыми данными */
	save_dmabufferuacout48(addr);
}

static dmac_list_t DMAC_USB_RX_UACOUT48;

void DMAC_USB_RX_initialize_UACOUT48(uint_fast8_t ep, int start)
{
	const buf_vtable_t * const vtbl = & dmabufferuacout48_vtable;
	const unsigned dmach = DMAC_USBUAC48_RX_Ch;
	PRINTF("%s: start=%d\n", __func__, !! start);
	if (!start || DMAC->CH [dmach].DMAC_EN_REGN) return;
	const unsigned NBYTES = datasize_dmabufferuacout48();
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const size_t dw = awusbadj(NBYTES);
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const uintptr_t portaddr = (uintptr_t) & WITHUSBHW_DEVICE->USB_EPFIFO [ep];
	const unsigned srcDRQ = DMAC_SrcReqUSB0_EP1 + ep - 1;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = DMAC_MODE_REGN_VALUE_UACOUT;
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_USB_RX_UACOUT48, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidateuacout48(allocate_dmabufferuacout48()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_USB_RX_UACOUT48, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* WITHUSBHW && WITHUSBUACOUT && defined (WITHUSBHW_DEVICE) */

#if WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE)

static uintptr_t dma_flushuacin48(uintptr_t addr)
{
	dcache_clean(addr, cachesize_dmabufferuacin48());
	return addr;
}

/* Передача в host */
static void DMAC_USB_TX_handler_UACIN48(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flushuacin48(getfilled_dmabufferuacin48());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabufferuacin48(addr);
}

static dmac_list_t DMAC_USB_TX_UACIN48;

void DMAC_USB_TX_initialize_UACIN48(uint_fast8_t ep_no, int start)
{
	const buf_vtable_t * const vtbl = & dmabufferuacin48_vtable;
	const unsigned dmach = DMAC_USBUAC48_TX_Ch;
	PRINTF("%s: start=%d\n", __func__, !! start);
	if (!start || DMAC->CH [dmach].DMAC_EN_REGN) return;
	const unsigned NBYTES = datasize_dmabufferuacin48();
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const size_t dw = awusbadj(NBYTES);
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const uintptr_t portaddr = (uintptr_t) & WITHUSBHW_DEVICE->USB_EPFIFO [ep_no];
	const unsigned dstDRQ = DMAC_DstReqUSB0_EP1 + ep_no - 1;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = DMAC_MODE_REGN_VALUE_UACIN;
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_USB_TX_UACIN48, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flushuacin48(allocate_dmabufferuacin48()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_USB_TX_UACIN48, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}


static uintptr_t dma_flushuacinrts96(uintptr_t addr)
{
	dcache_clean(addr, cachesize_dmabufferuacinrts96());
	return addr;
}

/* Передача в host */
static void DMAC_USB_TX_handler_UACINRTS96(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flushuacinrts96(getfilled_dmabufferuacinrts96());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabufferuacinrts96(addr);
}

static dmac_list_t DMAC_USB_TX_UACINRTS96;

void DMAC_USB_TX_initialize_UACINRTS96(uint_fast8_t ep_no, int start)
{
	const buf_vtable_t * const vtbl = & dmabufferuacinrts96_vtable;
	const unsigned dmach = DMAC_USBUACRTS_TX_Ch;
	PRINTF("%s: start=%d\n", __func__, !! start);
	if (!start || DMAC->CH [dmach].DMAC_EN_REGN) return;
	const unsigned NBYTES = datasize_dmabufferuacinrts96();
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const size_t dw = awusbadj(NBYTES);
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const uintptr_t portaddr = (uintptr_t) & WITHUSBHW_DEVICE->USB_EPFIFO [ep_no];
	const unsigned dstDRQ = DMAC_DstReqUSB0_EP1 + ep_no - 1;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = DMAC_MODE_REGN_VALUE_UACIN;
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_USB_TX_UACINRTS96, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flushuacinrts96(allocate_dmabufferuacinrts96()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_USB_TX_UACINRTS96, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static uintptr_t dma_flushuacinrts192(uintptr_t addr)
{
	dcache_clean(addr, cachesize_dmabufferuacinrts192());
	return addr;
}

/* Передача в host */
static void DMAC_USB_TX_handler_UACINRTS192(void * ctx, unsigned dmach, unsigned irqbits)
{
	dmac_list_t * const tl = (dmac_list_t *) ctx;
	const buf_vtable_t * const vtbl = tl->vtbl;
	const uintptr_t newaddr = dma_flushuacinrts192(getfilled_dmabufferuacinrts192());
	const uintptr_t addr = DMAC_TX_swap(ctx, dmach, newaddr, irqbits);

	/* Работа с только что передаными данными */
	release_dmabufferuacinrts192(addr);
}

static dmac_list_t DMAC_USB_TX_UACINRTS192;

void DMAC_USB_TX_initialize_UACINRTS192(uint_fast8_t ep_no, int start)
{
	const buf_vtable_t * const vtbl = & dmabufferuacinrts192_vtable;
	const unsigned dmach = DMAC_USBUACRTS_TX_Ch;
	PRINTF("%s: start=%d\n", __func__, !! start);
	if (!start || DMAC->CH [dmach].DMAC_EN_REGN) return;
	const unsigned NBYTES = datasize_dmabufferuacinrts192();
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const size_t dw = awusbadj(NBYTES);
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const uintptr_t portaddr = (uintptr_t) & WITHUSBHW_DEVICE->USB_EPFIFO [ep_no];
	const unsigned dstDRQ = DMAC_DstReqUSB0_EP1 + ep_no - 1;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = DMAC_MODE_REGN_VALUE_UACIN;
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_USB_TX_UACINRTS192, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flushuacinrts192(allocate_dmabufferuacinrts192()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_USB_TX_UACINRTS192, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#endif /* WITHUSBHW && WITHUSBUACIN && defined (WITHUSBHW_DEVICE) */

#if WITHCODEC1_WHBLOCK_DUPLEX_MASTER

/* встороенный в процессор кодек */
static void hardware_AudioCodec_master_duplex_initialize_codec1(void)
{
	const unsigned framebits = CODEC1_FRAMEBITS;
	const unsigned lrckf = ARMI2SRATE;
	const unsigned mclkf = lrckf * 512;


#if CPUSTYLE_A64
	#warning Implement for CPUSTYLE_A64

	// Default CCU settings:
	//	AudioCodec: allwnr_t113_get_audio0pllhs_freq()=1032000 kHz
	//	AudioCodec: allwnr_t507_get_audio_codec_4x_freq()=1032000 kHz
	//	AudioCodec: allwnr_t507_get_audio_codec_1x_freq()=1032000 kHz

	if (1)
	{
		unsigned N = 43;	// Повторям нстройки по умолчанию... Точнее частоту не подобрать
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 30);	// PLL_LDO_EN
		local_delay_ms(20);
		CCU->PLL_AUDIO_CTRL_REG &= ~ (UINT32_C(1) << 31) & ~ (UINT32_C(1) << 29) & ~ (UINT32_C(1) << 27);
		CCU->PLL_AUDIO_CTRL_REG &= ~ (UINT32_C(1) << 1);	// M1 - already 0
		CCU->PLL_AUDIO_CTRL_REG &= ~ (UINT32_C(1) << 0);	// M0 - set to zero

		CCU->PLL_AUDIO_CTRL_REG = (CCU->PLL_AUDIO_CTRL_REG & ~ (UINT32_C(0xFF) << 8)) |
			(N - 1) * (UINT32_C(1) << 8) |
			//1 * (UINT32_C(1) << 1) |		// PLL_INPUT_DIV2
			0;
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 31);	// PLL_EN
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 29);	// LOCK_ENABLE
		while ((CCU->PLL_AUDIO_CTRL_REG & (UINT32_C(1) << 28)) == 0)
			;
		CCU->PLL_AUDIO_CTRL_REG |= (UINT32_C(1) << 27);	// PLL_OUTPUT_GATE
	}

//	const unsigned long src = 0x03;
//	//	Clock Source Select
//	//	00: PLL_AUDIO(1X)
//	//	01: PLL_AUDIO(2X)
//	//	10: PLL_AUDIO(4X)
//	//	11: PLL_AUDIO(hs)
//	unsigned long clk;
//	switch (src)
//	{
//	default:
//	case 0x00:
//		clk = allwnr_t507_get_pll_audio_1x_freq();
//		break;
//	case 0x01:
//		clk = allwnr_t507_get_pll_audio_2x_freq();
//		break;
//	case 0x02:
//		clk = allwnr_t507_get_pll_audio_4x_freq();
//		break;
//	case 0x03:
//		clk = allwnr_t507_get_pll_audio_hs_freq();
//		break;
//	}
////	//TP();
//	unsigned divider = calcdivround2(clk, mclkf);	/* делитель */
//	if (divider < 1)
//		divider = 1;
//	else if (divider > 15)
//		divider = 15;

///	PRCM->VDD_SYS_PWROFF_GATING_REG |= (UINT32_C(1) << 4); // ANA_VDDON_GATING
	local_delay_ms(10);

	unsigned divider = 1;
	PRINTF("AudioCodec: divider=%u, mclkf=%u, lrckf=%u\n", divider, (unsigned) mclkf, (unsigned) lrckf);

	// SCLK = Clock Source/M.
	//	Clock Source Select
	//	00: PLL_AUDIO(1X)
	//	01: PLL_AUDIO(2X)
	//	10: PLL_AUDIO(4X)
	//	11: PLL_AUDIO(hs)

	const unsigned long src_1x = 0x02;	// 10: PLL_AUDIO(4X)
	const unsigned long src_4x = 0x02;	// 10: PLL_AUDIO(4X)

	// AudioCodec тактируется от AUDIO_CODEC_1X_CLK_REG
	const portholder_t codec_clk_1x_reg =
		((uint_fast32_t) src_1x << 24) |	// CLK_SRC_SEL
		((uint_fast32_t) (divider - 1) << 0) |	// Factor M (1..16)
		0;
	const portholder_t codec_clk_4x_reg =
		((uint_fast32_t) src_4x << 24) |	// CLK_SRC_SEL
		((uint_fast32_t) (divider - 1) << 0) |	// Factor M (1..16)
		0;

///	CCU->AUDIO_CODEC_1X_CLK_REG = codec_clk_1x_reg;
///	CCU->AUDIO_CODEC_4X_CLK_REG = codec_clk_4x_reg;

///	CCU->AUDIO_CODEC_1X_CLK_REG |= (UINT32_C(1) << 31);	// Gating Special Clock
	//CCU->AUDIO_CODEC_4X_CLK_REG |= (UINT32_C(1) << 31);	// Gating Special Clock

	CCU->BUS_CLK_GATING_REG2 |= (UINT32_C(1) << 0);	// Gating Clock For AC Digital
	CCU->BUS_SOFT_RST_REG3 |= (UINT32_C(1) << 0);	// AC Reset


	CCU->AC_DIG_CLK_REG  |= (UINT32_C(1) << 31);	// SCLK_1X_GATING
	CCU->AC_DIG_CLK_REG  |= (UINT32_C(1) << 30);	// SCLK_4X_GATING
	//PRINTF("AC_DIG_CLK_REG=%08X\n", (unsigned) CCU->AC_DIG_CLK_REG);

//	PRINTF("AudioCodec: allwnr_t507_get_pll_audio_hs_freq()=%u kHz\n", (unsigned) (t507_get_pll_audio_hs_freq() / 1000));
//	PRINTF("AudioCodec: allwnr_t507_get_audio_codec_4x_freq()=%u kHz\n", (unsigned) (allwnr_t507_get_audio_codec_4x_freq() / 1000));
//	PRINTF("AudioCodec: allwnr_t507_get_audio_codec_1x_freq()=%u kHz\n", (unsigned) (allwnr_t507_get_audio_codec_1x_freq() / 1000));

#elif CPUSTYLE_T507

	t507_audiopll_initialize(mclkf, 8);
	// Default CCU settings:
	//	AudioCodec: allwnr_t113_get_audio0pllhs_freq()=1032000 kHz
	//	AudioCodec: allwnr_t507_get_audio_codec_4x_freq()=1032000 kHz
	//	AudioCodec: allwnr_t507_get_audio_codec_1x_freq()=1032000 kHz


//	const unsigned long src = 0x03;
//	//	Clock Source Select
//	//	00: PLL_AUDIO(1X)
//	//	01: PLL_AUDIO(2X)
//	//	10: PLL_AUDIO(4X)
//	//	11: PLL_AUDIO(hs)
//	unsigned long clk;
//	switch (src)
//	{
//	default:
//	case 0x00:
//		clk = allwnr_t507_get_pll_audio_1x_freq();
//		break;
//	case 0x01:
//		clk = allwnr_t507_get_pll_audio_2x_freq();
//		break;
//	case 0x02:
//		clk = allwnr_t507_get_pll_audio_4x_freq();
//		break;
//	case 0x03:
//		clk = allwnr_t507_get_pll_audio_hs_freq();
//		break;
//	}
////	//TP();
//	unsigned divider = calcdivround2(clk, mclkf);	/* делитель */
//	if (divider < 1)
//		divider = 1;
//	else if (divider > 15)
//		divider = 15;

	PRCM->VDD_SYS_PWROFF_GATING_REG |= (UINT32_C(1) << 4); // ANA_VDDON_GATING
	local_delay_ms(10);

	unsigned divider = 1;
	PRINTF("AudioCodec: divider=%u, mclkf=%u, lrckf=%u\n", divider, (unsigned) mclkf, (unsigned) lrckf);

	// SCLK = Clock Source/M.
	//	Clock Source Select
	//	00: PLL_AUDIO(1X)
	//	01: PLL_AUDIO(2X)
	//	10: PLL_AUDIO(4X)
	//	11: PLL_AUDIO(hs)

	const unsigned long src_1x = 0x02;	// 10: PLL_AUDIO(4X)
	const unsigned long src_4x = 0x02;	// 10: PLL_AUDIO(4X)

	// AudioCodec тактируется от AUDIO_CODEC_1X_CLK_REG
	const portholder_t codec_clk_1x_reg =
		((uint_fast32_t) src_1x << 24) |	// CLK_SRC_SEL
		((uint_fast32_t) (divider - 1) << 0) |	// Factor M (1..16)
		0;
	const portholder_t codec_clk_4x_reg =
		((uint_fast32_t) src_4x << 24) |	// CLK_SRC_SEL
		((uint_fast32_t) (divider - 1) << 0) |	// Factor M (1..16)
		0;

	CCU->AUDIO_CODEC_1X_CLK_REG = codec_clk_1x_reg;
	CCU->AUDIO_CODEC_4X_CLK_REG = codec_clk_4x_reg;

	CCU->AUDIO_CODEC_1X_CLK_REG |= (UINT32_C(1) << 31);	// Gating Special Clock
	//CCU->AUDIO_CODEC_4X_CLK_REG |= (UINT32_C(1) << 31);	// Gating Special Clock

	CCU->AUDIO_CODEC_BGR_REG |= (UINT32_C(1) << 0);	// Gating Clock For AUDIO_CODEC
	CCU->AUDIO_CODEC_BGR_REG |= (UINT32_C(1) << 16);	// AUDIO_CODEC Reset

//	PRINTF("AudioCodec: allwnr_t507_get_pll_audio_hs_freq()=%u kHz\n", (unsigned) (t507_get_pll_audio_hs_freq() / 1000));
//	PRINTF("AudioCodec: allwnr_t507_get_audio_codec_4x_freq()=%u kHz\n", (unsigned) (allwnr_t507_get_audio_codec_4x_freq() / 1000));
//	PRINTF("AudioCodec: allwnr_t507_get_audio_codec_1x_freq()=%u kHz\n", (unsigned) (allwnr_t507_get_audio_codec_1x_freq() / 1000));

#elif CPUSTYLE_T113 || CPUSTYLE_F133

	// Default CCU settings:
	//	AudioCodec: allwnr_t113_get_audio0pll1x_freq()=24571 kHz
	//	AudioCodec: allwnr_t113_get_audio1pll_div2_freq()=1536000 kHz
	//	AudioCodec: allwnr_t113_get_audio1pll_div5_freq()=614400 kHz

	if (1)
	{
		// PLL_AUDIO0 not supporting decimal mode
		// PLL_AUDIO1 supporting decimal mode
		// Похоже, одновременное использование spread spectrum и decimal mode не поддерживается
		enum { FRACBITS = 17, FRACMASK = (UINT32_C(1) << FRACBITS) - 1 };	// 17 bit fraction part
		const uint_fast32_t reg = CCU->PLL_AUDIO1_CTRL_REG;
//		const uint_fast32_t pat1 = CCU->PLL_AUDIO1_PAT1_CTRL_REG;
//		const uint_fast32_t N = UINT32_C(1) + ((reg >> 8) & 0xFF);
		const uint_fast32_t M = UINT32_C(1) + ((reg >> 1) & 0x01);
		const uint_fast32_t P0 = UINT32_C(1) + ((reg >> 16) & 0x07);
		const uint_fast32_t P1 = UINT32_C(1) + ((reg >> 20) & 0x07);
//		const uint_fast32_t FRACv = ((pat1 >> 0) & FRACMASK);	// 17 bit fraction part
//		const uint_fast64_t NFRACv = ((uint_fast64_t) N << FRACBITS) + FRACv;
		// PLL_AUDIO1(DIV2) = 24MHz*N/M/P0
		// Decimal mode:
		//	1/2x: 1.1179648 GHz
		//	1/5x: 471.8592 MHz
		const uint_fast64_t MAXPLLFREQ = 2235929600;
		const uint_fast64_t needPLLoFreq = (uint_fast64_t) mclkf * P0;
		unsigned NEEDSCLE = MAXPLLFREQ / needPLLoFreq;	// Для обеспечения минимального и максимального INTEGERN
		NEEDSCLE = NEEDSCLE / 2 * 2;	// Для обеспечения точного делителя в CCU->AUDIO_CODEC_ADC_CLK_REG т CCU->AUDIO_CODEC_DAC_CLK_REG
		const uint_fast64_t needPLLFreq = (uint_fast64_t) mclkf * NEEDSCLE * P0;
		const uint_fast64_t t = (needPLLFreq << FRACBITS) / (allwnr_t113_get_hosc_freq() / M);
		unsigned INTEGERN = t >> FRACBITS;
		unsigned FRACN = t & FRACMASK;

//		PRINTF("t=0x%016" PRIXFAST64 " " "\n", t);
//		PRINTF("d=%" PRIuFAST64 " " "\n", d);
//		PRINTF("MAXPLLFREQ=%" PRIuFAST64 " " "\n", MAXPLLFREQ);
//		PRINTF("needPLL0Freq=%" PRIuFAST64 " " "\n", needPLLFreq);
//		PRINTF("INTEGERN=%u, FRACN=%05X, NEEDSCLE=%u, FRACMASK=%05X, P0=%u, M=%u\n", (unsigned) INTEGERN, (unsigned) FRACN, (unsigned) NEEDSCLE, (unsigned) FRACMASK, (unsigned) P0, (unsigned) M);

		ASSERT(INTEGERN <= 256);
		ASSERT(INTEGERN >= 12);	// See NEEDSCLE.  The working frequency range of 24 MHz/M*N is from 180 MHz to 3.5 GHz

		CCU->PLL_AUDIO1_PAT0_CTRL_REG &= ~ (UINT32_C(1) << 31);	// SIG_DELT_PAT_EN
		CCU->PLL_AUDIO1_PAT1_CTRL_REG =
				0 * (UINT32_C(1) << 24) |	// DITHER_EN
				1 * (UINT32_C(1) << 20) |	// FRAC_EN
				(FRACN & FRACMASK) * (UINT32_C(1) << 0) | // FRAC_IN
				0;
		CCU->PLL_AUDIO1_CTRL_REG |= (UINT32_C(1) << 24);	// PLL_SDM_EN

//		PRINTF("PLL_AUDIO1_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO1_CTRL_REG);
//		PRINTF("PLL_AUDIO1_PAT0_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO1_PAT0_CTRL_REG);
//		PRINTF("PLL_AUDIO1_PAT1_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO1_PAT1_CTRL_REG);

		CCU->PLL_AUDIO1_CTRL_REG |= (UINT32_C(1) << 30);	// PLL_LDO_EN
		local_delay_ms(20);

		CCU->PLL_AUDIO1_CTRL_REG &= ~ (UINT32_C(1) << 31) & ~ (UINT32_C(1) << 29) & ~ (UINT32_C(1) << 27);
		CCU->PLL_AUDIO1_CTRL_REG = (CCU->PLL_AUDIO1_CTRL_REG & ~ (UINT32_C(0xFF) << 8)) |
			(INTEGERN - 1) * (UINT32_C(1) << 8) |
			0;
		CCU->PLL_AUDIO1_CTRL_REG |= (UINT32_C(1) << 31);	// PLL_EN
		CCU->PLL_AUDIO1_CTRL_REG |= (UINT32_C(1) << 27);	// PLL_OUTPUT_GATE
		CCU->PLL_AUDIO1_CTRL_REG &= ~ (UINT32_C(1) << 29);	// LOCK_ENABLE
		CCU->PLL_AUDIO1_CTRL_REG |= (UINT32_C(1) << 29);	// LOCK_ENABLE
		while ((CCU->PLL_AUDIO1_CTRL_REG & (UINT32_C(1) << 28)) == 0)
			;
		//ASSERT(CCU->PLL_AUDIO1_CTRL_REG & (UINT32_C(1) << 24));
		PRINTF("allwnr_t113_get_audio1pll_div2_freq()=%u Hz\n", (unsigned) allwnr_t113_get_audio1pll_div2_freq());
		PRINTF("need pllfreq=%u Hz\n", (unsigned) needPLLFreq);
	}

	const unsigned long src = 0x01;	// Use PLL_AUDIO1(DIV2)
	//	Clock Source Select
	//	00: PLL_AUDIO0(1X)
	//	01: PLL_AUDIO1(DIV2)
	//	10: PLL_AUDIO1(DIV5)
	uint_fast32_t clk;
	switch (src)
	{
	default:
	case 0x00:
		clk = allwnr_t113_get_audio0pll1x_freq();
		break;
	case 0x01:
		clk = allwnr_t113_get_audio1pll_div2_freq();
		break;
	case 0x02:
		clk = allwnr_t113_get_audio1pll_div5_freq();
		break;
	}
	//TP();
	unsigned value;	/* делитель */
	const uint_fast8_t prei = calcdivider(calcdivround2(clk, mclkf), ALLWNT113_AudioCodec_CLK_WIDTH, ALLWNT113_AudioCodec_CLK_TAPS, & value, 1);

	PRINTF("AudioCodec: needDiv=%u, prei=%u, value=%u, lrckf=%u, (clk=%u)\n", (unsigned) calcdivround2(clk, mclkf), prei, value, mclkf, (unsigned) clk);

	// audiocodec_dac_clk
	// audiocodec_adc_clk
	//	Clock Source Select
	//	00: PLL_AUDIO0(1X)
	//	01: PLL_AUDIO1(DIV2)
	//	10: PLL_AUDIO1(DIV5)

	const portholder_t codec_clk_reg =
		(UINT32_C(1) << 31) |				// AUDIO_CODEC_ADC_CLK_GATING
		((uint_fast32_t) src << 24) |	// CLK_SRC_SEL
		((uint_fast32_t) prei << 8) |	// Factor N (0..3: /1 /2 /4 /8)
		((uint_fast32_t) value << 0) |	// Factor M (0..31)
		0;

	CCU->AUDIO_CODEC_ADC_CLK_REG = codec_clk_reg;
	CCU->AUDIO_CODEC_DAC_CLK_REG = codec_clk_reg;

	CCU->AUDIO_CODEC_BGR_REG |= (UINT32_C(1) << 0);	// Gating Clock For AUDIO_CODEC
	CCU->AUDIO_CODEC_BGR_REG |= (UINT32_C(1) << 16);	// AUDIO_CODEC Reset

	PRINTF("AudioCodec: allwnr_t113_get_audio_codec_adc_freq()=%u kHz\n", (unsigned) (allwnr_t113_get_audio_codec_adc_freq() / 1000));
	PRINTF("AudioCodec: allwnr_t113_get_audio_codec_dac_freq()=%u kHz\n", (unsigned) (allwnr_t113_get_audio_codec_dac_freq() / 1000));

	PRINTF("AudioCodec: sample rate=%u Hz\n", (unsigned) allwnr_t113_get_audio_codec_dac_freq() / 512);
#else
	#warning Unexpected CPUSTYLE_xxx

#endif

	// Настройка аналогового тракта
#if CPUSTYLE_A64
	#warning CPUSTYLE_A64 to be implemented

	// 0x90032A14
	//PRINTF("PLL_AUDIO_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO_CTRL_REG);

	ASSERT(DMABUFFSTEP16TX == 2);

	// See WITHADAPTERCODEC1WIDTH and WITHADAPTERCODEC1SHIFT

	AUDIO_CODEC->SYSCLK_CTL =
			(UINT32_C(1) << 11) |	// AIF1CLK_ENA
			(UINT32_C(1) << 7) |	// AIF2CLK_ENA
			(UINT32_C(1) << 3) |	// SYSCLK_ENA
		0;
	AUDIO_CODEC->MOD_CLK_ENA = 0xFFFF;
	AUDIO_CODEC->MOD_RST_CTL = 0xFFFF;

	//	SYSCLK_CTL=00000888
	//	MOD_CLK_ENA=0000FFFF
	//	MOD_RST_CTL=0000FFFF
//	PRINTF("SYSCLK_CTL=%08X\n", (unsigned) AUDIO_CODEC->SYSCLK_CTL);
//	PRINTF("MOD_CLK_ENA=%08X\n", (unsigned) AUDIO_CODEC->MOD_CLK_ENA);
//	PRINTF("MOD_RST_CTL=%08X\n", (unsigned) AUDIO_CODEC->MOD_RST_CTL);

	//AUDIO_CODEC->DA_FCTL |= (UINT32_C(1) << 31);	// HUB_EN Audio Hub Enable
	AUDIO_CODEC->DA_CTL |= (UINT32_C(1) << 2);	// TXEN
	AUDIO_CODEC->DA_CTL |= (UINT32_C(1) << 1);	// RXEN


//	AUDIO_CODEC->DA_FCTL |= (UINT32_C(1) << 5);	// TX_SAMPLE_BITS 1: 20 bits 0: 16 bits
//	AUDIO_CODEC->DA_FCTL &= ~ (UINT32_C(0x07) << 29);	// DAC_FS 48 kHz Sample Rate of DAC
//	AUDIO_CODEC->DA_FCTL &= ~ (UINT32_C(0x04) << 24);	// FIFO_MODE 00/10: FIFO_I[19:0] = {TXDATA[31:12]

	AUDIO_CODEC->DA_INT |= (UINT32_C(1) << 7);	// TX_DRQ TX FIFO Empty DRQ Enable
	AUDIO_CODEC->DA_INT |= (UINT32_C(1) << 3);	// RX_DRQ RX FIFO Data Available DRQ Enable

	//AUDIO_CODEC->AC_DAC_DPC |= (UINT32_C(1) << 0);	// HUB_EN

	////AUDIO_CODEC->AC_DAC_DAP_CTRL = 0;	// DAP off, HPF off
	AUDIO_CODEC->ADC_DIG_CTRL |= (UINT32_C(1) << 15);	// ENAD ADC Digital part enable
	AUDIO_CODEC->DAC_DIG_CTRL |= (UINT32_C(1) << 15);	// ENDA DAC Digital Part Enable
    ///-----LDO-----
	//PRINTF("AUDIO_CODEC->POWER_REG=%08X\n", (unsigned) AUDIO_CODEC->POWER_REG);
//	AUDIO_CODEC->POWER_REG |= (UINT32_C(1) << 31);	// ALDO_EN
//	AUDIO_CODEC->POWER_REG |= (UINT32_C(1) << 30);	// HPLDO_EN
	//PRINTF("AUDIO_CODEC->POWER_REG=%08X\n", (unsigned) AUDIO_CODEC->POWER_REG);
    ///-------------

#if 0
	// moved to audiocodechw_setvolume
	uint_fast8_t level = (gain - BOARD_AFGAIN_MIN) * 0x1F / (BOARD_AFGAIN_MAX - BOARD_AFGAIN_MIN) + 0;
	// Offset 0x310 DAC Analog Control Register
	AUDIO_CODEC->DAC_REG =
		1 * (UINT32_C(1) << 9) | 	// RSWITCH - use 1: VRA1
		1 * (UINT32_C(1) << 20) |	// IOPVRS VRA2 Buffer OP Bias Current Select
		1 * (UINT32_C(1) << 18) |	// ILINEOUTAMPS LINEOUTL/R AMP Bias Current Select
		1 * (UINT32_C(1) << 16) |	// IOPDACS OPDAC Bias Current Select
		(UINT32_C(1) << 15) | (UINT32_C(1) << 14) |	// DACLEN, DACREN
		(UINT32_C(1) << 13) | (UINT32_C(1) << 11) |	// LINEOUTLEN, LINEOUTREN
		//(UINT32_C(1) << 12) | (UINT32_C(1) << 10) |	// LMUTE, RMUTE: 1 - not mute
		level * (UINT32_C(1) << 0) | // LINEOUT volume control
		0;

	// Offset 0x314 MIXER Analog Control Register
	AUDIO_CODEC->MIXER_REG =
		! mute * 0x02 * (UINT32_C(1) << 20) |	// LMIXMUTE - not mute  Left Channel DAC
		! mute * 0x02 * (UINT32_C(1) << 16) |	// RMIXMUTE - not mute  Right Channel DAC
		1 * (UINT32_C(1) << 11) |	// LMIXEN: 0 - на 6 dB меньше
		1 * (UINT32_C(1) << 10) |	// RMIXEN: 0 - на 6 dB меньше
		0;
#endif

	// not needed - switched by RSWITCH
//	AUDIO_CODEC->RAMP_REG =
////		0x00 * (UINT32_C(1) << 4) |	// RS Ramp Step
////		1 * (UINT32_C(1) << 0) |	// RDEN Ramp Digital Enable
//		0;

	//PRINTF("AUDIO_CODEC->DAC_REG=%08X\n", (unsigned) AUDIO_CODEC->DAC_REG);
	//0x0000000005096310: 0x00153d1f 0x00aa0d33 0x00000000 0x00000011
	//AUDIO_CODEC->DAC_REG = 0x00153D1F;
	//AUDIO_CODEC->MIXER_REG = 0x00AA0D33;
	//AUDIO_CODEC->RAMP_REG = 0x00000011;
	//PRINTF("AUDIO_CODEC->DAC_REG=%08X\n", (unsigned) AUDIO_CODEC->DAC_REG);


//	AUDIO_CODEC->PHOUT_CTRL;
//	AUDIO_CODEC->PHIN_CTRL;
//
//	AUDIO_CODEC->HP_CTRL;

#elif CPUSTYLE_T507

	PRINTF("PLL_AUDIO_CTRL_REG=%08X\n", (unsigned) CCU->PLL_AUDIO_CTRL_REG);

	ASSERT(DMABUFFSTEP16TX == 2);

	// See WITHADAPTERCODEC1WIDTH and WITHADAPTERCODEC1SHIFT

	AUDIO_CODEC->AC_DAC_FIFOC |= (UINT32_C(1) << 5);	// TX_SAMPLE_BITS 1: 20 bits 0: 16 bits
	AUDIO_CODEC->AC_DAC_FIFOC &= ~ (UINT32_C(0x07) << 29);	// DAC_FS 48 kHz Sample Rate of DAC
	AUDIO_CODEC->AC_DAC_FIFOC &= ~ (UINT32_C(0x04) << 24);	// FIFO_MODE 00/10: FIFO_I[19:0] = {TXDATA[31:12]

	AUDIO_CODEC->AC_DAC_FIFOC |= (UINT32_C(1) << 4);	// DAC_DRQ_EN

	//AUDIO_CODEC->AC_DAC_DPC |= (UINT32_C(1) << 0);	// HUB_EN

	AUDIO_CODEC->AC_DAC_DAP_CTRL = 0;	// DAP off, HPF off

    ///-----LDO-----
	//PRINTF("AUDIO_CODEC->POWER_REG=%08X\n", (unsigned) AUDIO_CODEC->POWER_REG);
//	AUDIO_CODEC->POWER_REG |= (UINT32_C(1) << 31);	// ALDO_EN
//	AUDIO_CODEC->POWER_REG |= (UINT32_C(1) << 30);	// HPLDO_EN
	//PRINTF("AUDIO_CODEC->POWER_REG=%08X\n", (unsigned) AUDIO_CODEC->POWER_REG);
    ///-------------

#if 0
	// moved to audiocodechw_setvolume
	uint_fast8_t level = (gain - BOARD_AFGAIN_MIN) * 0x1F / (BOARD_AFGAIN_MAX - BOARD_AFGAIN_MIN) + 0;
	// Offset 0x310 DAC Analog Control Register
	AUDIO_CODEC->DAC_REG =
		1 * (UINT32_C(1) << 9) | 	// RSWITCH - use 1: VRA1
		1 * (UINT32_C(1) << 20) |	// IOPVRS VRA2 Buffer OP Bias Current Select
		1 * (UINT32_C(1) << 18) |	// ILINEOUTAMPS LINEOUTL/R AMP Bias Current Select
		1 * (UINT32_C(1) << 16) |	// IOPDACS OPDAC Bias Current Select
		(UINT32_C(1) << 15) | (UINT32_C(1) << 14) |	// DACLEN, DACREN
		(UINT32_C(1) << 13) | (UINT32_C(1) << 11) |	// LINEOUTLEN, LINEOUTREN
		//(UINT32_C(1) << 12) | (UINT32_C(1) << 10) |	// LMUTE, RMUTE: 1 - not mute
		level * (UINT32_C(1) << 0) | // LINEOUT volume control
		0;

	// Offset 0x314 MIXER Analog Control Register
	AUDIO_CODEC->MIXER_REG =
		! mute * 0x02 * (UINT32_C(1) << 20) |	// LMIXMUTE - not mute  Left Channel DAC
		! mute * 0x02 * (UINT32_C(1) << 16) |	// RMIXMUTE - not mute  Right Channel DAC
		1 * (UINT32_C(1) << 11) |	// LMIXEN: 0 - на 6 dB меньше
		1 * (UINT32_C(1) << 10) |	// RMIXEN: 0 - на 6 dB меньше
		0;
#endif

	// not needed - switched by RSWITCH
	AUDIO_CODEC->RAMP_REG =
//		0x00 * (UINT32_C(1) << 4) |	// RS Ramp Step
//		1 * (UINT32_C(1) << 0) |	// RDEN Ramp Digital Enable
		0;

	//PRINTF("AUDIO_CODEC->DAC_REG=%08X\n", (unsigned) AUDIO_CODEC->DAC_REG);
	//0x0000000005096310: 0x00153d1f 0x00aa0d33 0x00000000 0x00000011
	//AUDIO_CODEC->DAC_REG = 0x00153D1F;
	//AUDIO_CODEC->MIXER_REG = 0x00AA0D33;
	//AUDIO_CODEC->RAMP_REG = 0x00000011;
	//PRINTF("AUDIO_CODEC->DAC_REG=%08X\n", (unsigned) AUDIO_CODEC->DAC_REG);

#elif CPUSTYLE_T113 || CPUSTYLE_F133
	// anatol

	ASSERT(DMABUFFSTEP16RX == 3);
	ASSERT(DMABUFFSTEP16TX == 2);

	///AUDIO_CODEC->ADC_DIG_CTRL = (AUDIO_CODEC->ADC_DIG_CTRL & ~ (0x07uL)) |(0x04 | 0x01) << (UINT32_C(1) << 0) |	0;// ADC_CHANNEL_EN Bit 2: ADC3 enabled Bit 1: ADC2 enabled Bit 0: ADC1 enabled
//	AUDIO_CODEC->ADC_DIG_CTRL & ~ (UINT32_C(1) << 17)|(UINT32_C(1) << 16)|(15 << 0);
//	AUDIO_CODEC->ADC_DIG_CTRL |= (UINT32_C(1) << 17)|(UINT32_C(1) << 16)|(1 << 0)|(1 << 1)/*|(1 << 2)*/;///LINL,LINR IN

	//AUDIO_CODEC->ADC_DIG_CTRL & ~ (UINT32_C(1) << 17)|(UINT32_C(1) << 16)|(15 << 0);
	AUDIO_CODEC->ADC_DIG_CTRL = (AUDIO_CODEC->ADC_DIG_CTRL & ~ UINT32_C(0x0F)) |
			(UINT32_C(1) << 17) |	// ADC3_VOL_EN ADC3 Volume Control Enable
			(UINT32_C(1) << 16) |	// ADC1_2_VOL_EN ADC1/2 Volume Control Enable
			((0x04 | 0x02 | 0x01) << 0) |	// ADC_CHANNEL_EN Bit 2: ADC3 enabled Bit 1: ADC2 enabled Bit 0: ADC1 enabled
			0;

	// See WITHADAPTERCODEC1WIDTH and WITHADAPTERCODEC1SHIFT
	AUDIO_CODEC->AC_ADC_FIFOC |= (UINT32_C(1) << 16);	// RX_SAMPLE_BITS 1: 20 bits 0: 16 bits
	AUDIO_CODEC->AC_ADC_FIFOC &= ~ (UINT32_C(1) << 24);	// RX_FIFO_MODE 0: Expanding ‘0’ at LSB of TX FIFO register
	AUDIO_CODEC->AC_ADC_FIFOC |= (UINT32_C(1) << 3);	// ADC_DRQ_EN

	AUDIO_CODEC->AC_DAC_FIFOC |= (UINT32_C(1) << 5);	// TX_SAMPLE_BITS 1: 20 bits 0: 16 bits
	AUDIO_CODEC->AC_DAC_FIFOC &= ~ (3u << 24);	// FIFO_MODE 00/10: FIFO_I[19:0] = {TXDATA[31:12]
	AUDIO_CODEC->AC_DAC_FIFOC |= (UINT32_C(1) << 4);	// DAC_DRQ_EN


//	AUDIO_CODEC->ADC1_REG |= (UINT32_C(1) << 23);  // LINEINL
//	AUDIO_CODEC->ADC2_REG |= (UINT32_C(1) << 23);  // LINEINR
//	AUDIO_CODEC->ADC3_REG |= (UINT32_C(1) << 30);	// MIC3_PGA_EN

    ///-----LDO-----
	//PRINTF("AUDIO_CODEC->POWER_REG=%08X\n", (unsigned) AUDIO_CODEC->POWER_REG);
//	AUDIO_CODEC->POWER_REG |= (UINT32_C(1) << 31);	// ALDO_EN
//	AUDIO_CODEC->POWER_REG |= (UINT32_C(1) << 30);	// HPLDO_EN
	//PRINTF("AUDIO_CODEC->POWER_REG=%08X\n", (unsigned) AUDIO_CODEC->POWER_REG);
    ///-------------


	// DAC Analog Control Register
	AUDIO_CODEC->DAC_REG |= (UINT32_C(1) << 15) | (UINT32_C(1) << 14);	// DACL_EN, DACR_EN


	AUDIO_CODEC->RAMP_REG |=
	   (UINT32_C(1) << 15) | // HP_PULL_OUT_EN Heanphone Pullout Enable
	   (UINT32_C(1) << 0) | // RD_EN Ramp Digital Enable
	   0;

#if WITHCODEC1_WHBLOCK_LINEIN
	/* LINEIN use */

	// ADCx Analog Control Register
	AUDIO_CODEC->ADC1_REG |= (UINT32_C(1) << 31);	// LEft ADC1 Channel Enable
	AUDIO_CODEC->ADC2_REG |= (UINT32_C(1) << 31);	// Right ADC1 Channel Enable
	// Left audio
	AUDIO_CODEC->ADC1_REG &= ~ (UINT32_C(1) << 27);	// FMINLEN FMINL Disable - R11 - fminL pin 94
	AUDIO_CODEC->ADC1_REG |= (UINT32_C(1) << 23);	// LINEINLEN LINEINL Enable
	// Mic audio
	AUDIO_CODEC->ADC3_REG &= ~ (UINT32_C(1) << 31);	// MIC3 ADC3 Channel Disable

	// ADCx Analog Control Register
	// Right audio
	AUDIO_CODEC->ADC2_REG &= ~ (UINT32_C(1) << 27);	// FMINREN FMINR Disable - R10 - fminR pin 93
	AUDIO_CODEC->ADC2_REG |= (UINT32_C(1) << 23);	// LINEINREN LINEINR Enable - R6 - lineinR - pin 95

#elif WITHCODEC1_WHBLOCK_FMIN
	/* FMIN use */

	// ADCx Analog Control Register
	AUDIO_CODEC->ADC1_REG |= (UINT32_C(1) << 31);	// LEft ADC1 Channel Enable
	AUDIO_CODEC->ADC2_REG |= (UINT32_C(1) << 31);	// Right ADC1 Channel Enable
	// Left audio
	AUDIO_CODEC->ADC1_REG |= (UINT32_C(1) << 27);	// FMINLEN FMINL Enable - R11 - fminL pin 94
	AUDIO_CODEC->ADC1_REG &= ~ (UINT32_C(1) << 23);	// LINEINLEN LINEINL Disable
	// Mic audio
	AUDIO_CODEC->ADC3_REG &= ~ (UINT32_C(1) << 31);	// MIC3 ADC3 Channel Disable

	// Right audio
	AUDIO_CODEC->ADC2_REG |= (UINT32_C(1) << 27);	// FMINREN FMINR Enable - R10 - fminR pin 93
	AUDIO_CODEC->ADC2_REG &= ~ (UINT32_C(1) << 23);	// LINEINREN LINEINR Disable - R6 - lineinR - pin 95

#else

	/* Do not use FM/LINE inputs */

	// ADCx Analog Control Register
	AUDIO_CODEC->ADC1_REG &= ~ (UINT32_C(1) << 31);	// LEft ADC1 Channel Disable
	AUDIO_CODEC->ADC2_REG &= ~ (UINT32_C(1) << 31);	// Right ADC1 Channel Disable

	// ADC3 Analog Control Register
	AUDIO_CODEC->ADC3_REG |= (UINT32_C(1) << 31);	// MIC3
	// MIC3
	AUDIO_CODEC->ADC3_REG |= (UINT32_C(1) << 30);	// MIC3_PGA_EN
	//AUDIO_CODEC->ADC3_REG |= (UINT32_C(1) << 28);	// MIC3_SIN_EN MIC3 Single Input Enable
	AUDIO_CODEC->ADC3_REG = (AUDIO_CODEC->ADC3_REG & ~ (UINT32_C(0x0F) << 8)) | (UINT32_C(0x0F) << 8);	// ADC3_PGA_GAIN_CTRL: 36 dB

#endif

	// Установка усиления
	AUDIO_CODEC->ADC_VOL_CTRL1 =
#if WITHCODEC1_WHBLOCK_LINEIN || WITHCODEC1_WHBLOCK_FMIN
		200 * (UINT32_C(1) << 8) |		// ADC2_VOL
		200 * (UINT32_C(1) << 0) |		// ADC1_VOL
#else
		180 * (UINT32_C(1) << 16) |	// ADC3_VOL (0xA0 - middle point)
#endif
		0;

#else
	#warning Unexpected CPUSTYLE_xxx

#endif
}

/* встороенный в процессор кодек */
static void hardware_AudioCodec_enable_codec1(uint_fast8_t state)
{
#if CPUSTYLE_A64
	if (state)
	{
		AUDIO_CODEC->DA_CTL |= (UINT32_C(1) << 0);		// GEN Globe Enable
	}
	else
	{
		AUDIO_CODEC->DA_CTL &= ~ (UINT32_C(1) << 0);	// GEN Globe Enable
	}
#elif CPUSTYLE_T507
	if (state)
	{
		AUDIO_CODEC->AC_DAC_DPC |= (UINT32_C(1) << 31);		// DAC Digital Part Enable
		//AUDIO_CODEC->AC_DAC_FIFOC |= (UINT32_C(1) << 4);	// DAC_DRQ_EN
	}
	else
	{
		AUDIO_CODEC->AC_DAC_DPC &= ~ (UINT32_C(1) << 31);	// DAC Digital Part Enable
		//AUDIO_CODEC->AC_DAC_FIFOC &= ~ (UINT32_C(1) << 4);	// DAC_DRQ_EN
	}
#elif CPUSTYLE_T113 || CPUSTYLE_F133
	if (state)
	{
		AUDIO_CODEC->AC_DAC_DPC |= (UINT32_C(1) << 31);		// DAC Digital Part Enable
		AUDIO_CODEC->AC_ADC_FIFOC |= (UINT32_C(1) << 28);	// ADC Digital Part Enable
	}
	else
	{
		AUDIO_CODEC->AC_ADC_FIFOC &= ~ (UINT32_C(1) << 28);	// ADC Digital Part Enable
		AUDIO_CODEC->AC_DAC_DPC &= ~ (UINT32_C(1) << 31);	// DAC Digital Part Enable
	}
#else
#endif
}

#if (CPUSTYLE_T113 || CPUSTYLE_F133)

static dmac_list_t DMAC_AudioCodec_RX_codec1;

static void DMAC_AudioCodec_RX_initialize_codec1(void)
{
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16RX * dw;
	const uintptr_t portaddr = (uintptr_t) & AUDIO_CODEC->AC_ADC_RXDATA;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqAudioCodec * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_AudioCodec_RX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate16rx(allocate_dmabuffer16rx()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_AudioCodec_RX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#elif (CPUSTYLE_T507)

static void DMAC_AudioCodec_RX_initialize_codec1(void)
{
}

#elif (CPUSTYLE_A64)

static void DMAC_AudioCodec_RX_initialize_codec1(void)
{
}

#else

#endif /* (CPUSTYLE_T113 || CPUSTYLE_F133) */

static dmac_list_t DMAC_AudioCodec_TX_codec1;

static void DMAC_AudioCodec_TX_initialize_codec1(void)
{
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_AudioCodec_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16TX * dw;
	const uintptr_t portaddr = (uintptr_t) & AUDIO_CODEC->AC_DAC_TXDATA;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqAudioCodec * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_AudioCodec_TX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush16tx(allocate_dmabuffer16tx()));			// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_AudioCodec_TX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static const codechw_t audiocodechw_AudioCodec_duplex_master =
{
	hardware_AudioCodec_master_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_AudioCodec_RX_initialize_codec1,
	DMAC_AudioCodec_TX_initialize_codec1,
	hardware_AudioCodec_enable_codec1,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-hwblock-duplex-master"
};

#endif /* WITHCODEC1_WHBLOCK_DUPLEX_MASTER */

#if WITHCODEC1_DMIC_DUPLEX_MASTER

/* встороенный в процессор кодек */
static void hardware_DMIC_master_rx_initialize_codec1(void)
{
	const unsigned framebits = CODEC1_FRAMEBITS;
	const unsigned lrckf = ARMI2SRATE;
	const unsigned mclkf = lrckf * 512;


#if CPUSTYLE_T113 || CPUSTYLE_F133

	// Default CCU settings:
	//	DMIC: allwnr_t113_get_audio0pll1x_freq()=24571 kHz
	//	DMIC: allwnr_t113_get_audio1pll_div2_freq()=1536000 kHz
	//	DMIC: allwnr_t113_get_audio1pll_div5_freq()=614400 kHz

	{
		unsigned N = 86;	// Повторям нстройки по умолчанию... Точнее частоту не подобрать
		CCU->PLL_AUDIO0_CTRL_REG |= (UINT32_C(1) << 30);	// PLL_LDO_EN
		local_delay_ms(20);
		CCU->PLL_AUDIO0_CTRL_REG &= ~ (UINT32_C(1) << 31) & ~ (UINT32_C(1) << 29) & ~ (UINT32_C(1) << 27);
		CCU->PLL_AUDIO0_CTRL_REG = (CCU->PLL_AUDIO0_CTRL_REG & ~ (UINT32_C(0xFF) << 8)) |
			(N - 1) * (UINT32_C(1) << 8) |
			//1 * (UINT32_C(1) << 1) |		// PLL_INPUT_DIV2
			0;
		CCU->PLL_AUDIO0_CTRL_REG |= (UINT32_C(1) << 31);	// PLL_EN
		CCU->PLL_AUDIO0_CTRL_REG |= (UINT32_C(1) << 29);	// LOCK_ENABLE
		while ((CCU->PLL_AUDIO0_CTRL_REG & (UINT32_C(1) << 28)) == 0)
			;
		CCU->PLL_AUDIO0_CTRL_REG |= (UINT32_C(1) << 27);	// PLL_OUTPUT_GATE
	}

	const unsigned long src = 0x00;
	//	Clock Source Select
	//	00: PLL_AUDIO0(1X)
	//	01: PLL_AUDIO1(DIV2)
	//	10: PLL_AUDIO1(DIV5)
	unsigned long clk;
	switch (src)
	{
	default:
	case 0x00:
		clk = allwnr_t113_get_audio0pll1x_freq();
		break;
	case 0x01:
		clk = allwnr_t113_get_audio1pll_div2_freq();
		break;
	case 0x02:
		clk = allwnr_t113_get_audio1pll_div5_freq();
		break;
	}
	//TP();
	unsigned value;	/* делитель */
	const uint_fast8_t prei = calcdivider(calcdivround2(clk, mclkf), ALLWNT113_DMIC_CLK_WIDTH, ALLWNT113_DMIC_CLK_TAPS, & value, 1);

	PRINTF("DMIC: prei=%u, value=%u, lrckf=%u, (clk=%lu)\n", prei, value, mclkf, clk);

	// dmic_clk
	//	Clock Source Select
	//	00: PLL_AUDIO0(1X)
	//	01: PLL_AUDIO1(DIV2)
	//	10: PLL_AUDIO1(DIV5)

	const portholder_t codec_clk_reg =
		(UINT32_C(1) << 31) |				// AUDIO_CODEC_ADC_CLK_GATING
		((uint_fast32_t) src << 24) |	// CLK_SRC_SEL
		((uint_fast32_t) prei << 8) |	// Factor N (0..3: /1 /2 /4 /8)
		((uint_fast32_t) value << 0) |	// Factor M (0..31)
		0;

	CCU->DMIC_CLK_REG = codec_clk_reg;

	CCU->DMIC_BGR_REG |= (UINT32_C(1) << 0);	// Gating Clock For DMIC
	CCU->DMIC_BGR_REG |= (UINT32_C(1) << 16);	// DMIC Reset

	PRINTF("DMIC: allwnr_t113_get_dmic_freq()=%u kHz\n", (unsigned) (allwnr_t113_get_dmic_freq() / 1000));

#else
	#warning Unexpected CPUSTYLE_xxx

#endif
}

/* встороенный в процессор кодек */
static void hardware_DMIC_enable_codec1(uint_fast8_t state)
{
#if CPUSTYLE_T113 || CPUSTYLE_F133
	if (state)
	{
//		DMIC->AC_DAC_DPC |= (UINT32_C(1) << 31);		// DAC Digital Part Enable
//		DMIC->AC_ADC_FIFOC |= (UINT32_C(1) << 28);	// ADC Digital Part Enable
	}
	else
	{
//		DMIC->AC_ADC_FIFOC &= ~ (UINT32_C(1) << 28);	// ADC Digital Part Enable
//		DMIC->AC_DAC_DPC &= ~ (UINT32_C(1) << 31);	// DAC Digital Part Enable
	}
#else
#endif
}

#if (CPUSTYLE_T113 || CPUSTYLE_F133)

static dmac_list_t DMAC_DMIC_RX_codec1;

static void DMAC_DMIC_RX_initialize_codec1(void)
{
	const size_t dw = sizeof (aubufv_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_DMIC_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE16RX * dw;
	const uintptr_t portaddr = (uintptr_t) & DMIC->DMIC_DATA;
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDMIC * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_DMIC_RX_codec1, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate16rx(allocate_dmabuffer16rx()));				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_DMIC_RX_codec1, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

#elif (CPUSTYLE_T507)

static void DMAC_DMIC_RX_initialize_codec1(void)
{
}

#elif (CPUSTYLE_A64)

static void DMAC_DMIC_RX_initialize_codec1(void)
{
}

#else

#endif /* (CPUSTYLE_T113 || CPUSTYLE_F133) */

static const codechw_t audiocodechw_DMIC_duplex_master =
{
	hardware_DMIC_master_rx_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_DMIC_RX_initialize_codec1,
	hardware_dummy_initialize,
	hardware_DMIC_enable_codec1,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"dmichw-rx-master"
};

#endif /* WITHCODEC1_DMIC_DUPLEX_MASTER */

#if defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_AWHWCODEC)
// Allwinner embedded audio codec

/* Установка громкости на наушники */
static void audiocodechw_setvolume(uint_fast16_t gainL, uint_fast16_t gainR, uint_fast8_t mute, uint_fast8_t mutespk)
{
#if WITHUSBHEADSET
	gainL = gainR = BOARD_AFGAIN_MAX;
#endif /* WITHUSBHEADSET */
	PRINTF("audiocodechw_setvolume: gain=%u/%u, mute=%u, mutespk=%u\n", (unsigned) gainL, (unsigned) gainR, (unsigned) mute, (unsigned) mutespk);
#if CPUSTYLE_T507
	uint_fast8_t levelL = (gainL - BOARD_AFGAIN_MIN) * 0x1F / (BOARD_AFGAIN_MAX - BOARD_AFGAIN_MIN) + 0;
	uint_fast8_t levelR = (gainR - BOARD_AFGAIN_MIN) * 0x1F / (BOARD_AFGAIN_MAX - BOARD_AFGAIN_MIN) + 0;
	// Offset 0x310 DAC Analog Control Register
	AUDIO_CODEC->DAC_REG =
		1 * (UINT32_C(1) << 9) | 	// RSWITCH - use 1: VRA1
		1 * (UINT32_C(1) << 20) |	// IOPVRS VRA2 Buffer OP Bias Current Select
		1 * (UINT32_C(1) << 18) |	// ILINEOUTAMPS LINEOUTL/R AMP Bias Current Select
		1 * (UINT32_C(1) << 16) |	// IOPDACS OPDAC Bias Current Select
		(UINT32_C(1) << 15) | (UINT32_C(1) << 14) |	// DACLEN, DACREN
		(UINT32_C(1) << 13) | (UINT32_C(1) << 11) |	// LINEOUTLEN, LINEOUTREN
		//(UINT32_C(1) << 12) | (UINT32_C(1) << 10) |	// LMUTE, RMUTE: 1 - not mute
		levelL * (UINT32_C(1) << 0) | // LINEOUT volume control
		0;

	// Offset 0x314 MIXER Analog Control Register
	AUDIO_CODEC->MIXER_REG =
		! mute * 0x02 * (UINT32_C(1) << 20) |	// LMIXMUTE - not mute  Left Channel DAC
		! mute * 0x02 * (UINT32_C(1) << 16) |	// RMIXMUTE - not mute  Right Channel DAC
		1 * (UINT32_C(1) << 11) |	// LMIXEN: 0 - на 6 dB меньше
		1 * (UINT32_C(1) << 10) |	// RMIXEN: 0 - на 6 dB меньше
		0;

#elif CPUSTYLE_T113 || CPUSTYLE_F133

#endif
}

/* Выбор LINE IN как источника для АЦП вместо микрофона */
static void audiocodechw_lineinput(uint_fast8_t linein, uint_fast8_t mikeboost20db, uint_fast16_t mikegain, uint_fast16_t linegain)
{
#if CPUSTYLE_T113 || CPUSTYLE_F133
	// Установка усиления
	if (0)
	{
		AUDIO_CODEC->ADC_VOL_CTRL1 =
	#if WITHCODEC1_WHBLOCK_LINEIN || WITHCODEC1_WHBLOCK_FMIN
			180 * (UINT32_C(1) << 8) |		// ADC2_VOL
			180 * (UINT32_C(1) << 0) |		// ADC1_VOL
	#else
			180 * (UINT32_C(1) << 16) |	// ADC3_VOL (0xA0 - middle point)
	#endif
			0;
	}
#endif /* CPUSTYLE_T113 || CPUSTYLE_F133 */
}

/* Параметры обработки звука с микрофона (эхо, эквалайзер, ...) */
static void audiocodechw_setprocparams(
	uint_fast8_t procenable,		/* включение обработки */
	const uint_fast8_t * gains		/* массив с параметрами */
	)
{

}

static void audiocodechw_initialize_fullduplex(void (* io_control)(uint_fast8_t on), uint_fast8_t master)
{
}

static void audiocodechw_stop(void)
{

}

/* требуется ли подача тактирования для инициадизации кодека */
static uint_fast8_t audiocodechw_clocksneed(void)
{
	return 1;
}

const codec1if_t *
board_getaudiocodecif(void)
{

	static const char codecname [] = "audiocodechw";

	/* Интерфейс управления кодеком */
	static const codec1if_t ifc =
	{
		audiocodechw_clocksneed,
		audiocodechw_stop,
		audiocodechw_initialize_fullduplex,
		audiocodechw_setvolume,		/* Установка громкости на наушники */
		audiocodechw_lineinput,		/* Выбор LINE IN как источника для АЦП вместо микрофона */
		audiocodechw_setprocparams,	/* Параметры обработки звука с микрофона (эхо, эквалайзер, ...) */
		codecname				/* Название кодека (всегда последний элемент в структуре) */
	};

	return & ifc;
}

#endif /* defined(CODEC1_TYPE) && (CODEC1_TYPE == CODEC_TYPE_AWHWCODEC) */

#if defined(I2S1) && WITHI2S1HW

static const codechw_t audiocodechw_i2s1_duplex_slave =
{
	hardware_i2s1_slave_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_I2S1_RX_initialize_codec1,
	DMAC_I2S1_TX_initialize_codec1,
	hardware_i2s1_enable,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s1-duplex-slave"
};

static const codechw_t audiocodechw_8k_i2s1_duplex_slave =
{
	hardware_i2s1_slave_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_I2S1_RX_initialize_codec1_8k,
	DMAC_I2S1_TX_initialize_codec1_8k,
	hardware_i2s1_enable,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw_8k-i2s1-duplex-slave"
};

#endif /* defined(I2S1) && WITHI2S1HW */

#if defined(I2S2) && WITHI2S2HW

#if ! defined (CPUSTYLE_A64) && ! defined (CPUSTYLE_T507)

static const codechw_t audiocodechw_i2s2_duplex_slave =
{
	hardware_i2s2_slave_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_I2S2_RX_initialize_codec1,
	DMAC_I2S2_TX_initialize_codec1,
	hardware_i2s2_enable,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s2-duplex-slave"
};

static const codechw_t fpgacodechw_i2s2_duplex_master =
{
	hardware_i2s2_master_duplex_initialize_fpga,
	hardware_dummy_initialize,
	DMAC_I2S2_RX_initialize_fpga,
	DMAC_I2S2_TX_initialize_fpga,
	hardware_i2s2_enable,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-i2s2-duplex-master"
};

static const codechw_t fpgacodechw_i2s2_duplex_slave =
{
	hardware_i2s2_slave_duplex_initialize_fpga,
	hardware_dummy_initialize,
	DMAC_I2S2_RX_initialize_fpga,
	DMAC_I2S2_TX_initialize_fpga,
	hardware_i2s2_enable,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-i2s2-duplex-slave"
};

static const codechw_t audiocodechw_i2s2_duplex_master =
{
	hardware_i2s2_master_duplex_initialize_codec1,
	hardware_dummy_initialize,
	DMAC_I2S2_RX_initialize_codec1,
	DMAC_I2S2_TX_initialize_codec1,
	hardware_i2s2_enable,
	hardware_dummy_enable,
	& dmabuffer16rx_vtable,
	& dmabuffer16tx_vtable,
	"audiocodechw-i2s2-duplex-master"
};

#endif /* ! defined (CPUSTYLE_A64) */

#endif /* defined(I2S2) && WITHI2S2HW */

#if defined(I2S1) && WITHI2S1HW
static const codechw_t fpgacodechw_i2s1_duplex_slave =
{
	hardware_i2s1_slave_duplex_initialize_fpga,
	hardware_dummy_initialize,
	DMAC_I2S1_RX_initialize_fpga,
	DMAC_I2S1_TX_initialize_fpga,
	hardware_i2s1_enable,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-i2s1-duplex-slave"
};

#endif /* defined(I2S1) && WITHI2S1HW */

#if defined(I2S0) && WITHI2S0HW

static dmac_list_t DMAC_I2S0_RX_fpga;

static void DMAC_I2S0_RX_initialize_fpga(const buf_vtable_t * vtbl)
{
	unsigned ix = 0;	// I2S0
	const size_t dw = sizeof (IFADCvalue_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_FPGA_RX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);		// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);	// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE32RX * dw;
	const uintptr_t portaddr = I2Sx_RX_portaddr(I2S0, ix);
	const unsigned srcDRQ = I2Sx_RX_DRQ(I2S0, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		DMAC_DstReqDRAM * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		srcDRQ * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S0_RX_fpga, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], portaddr);				// Source Address
		DMAC_desc_set_dst(descr0 [i], dma_invalidate32rx(allocate_dmabuffer32rx()));		// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S0_RX_fpga, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_RX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static dmac_list_t DMAC_I2S0_TX_fpga;

static void DMAC_I2S0_TX_initialize_fpga(const buf_vtable_t * vtbl)
{
	const unsigned ix = 0;	// I2S0
	const size_t dw = sizeof (IFDACvalue_t);
	static ALIGNX_BEGIN RAMNCDESC volatile uint32_t descr0 [DMACRINGSTAGES] [DMAC_DESC_SIZE] ALIGNX_END;
	const unsigned dmach = DMAC_FPGA_TX_Ch;
	const unsigned sdwt = dmac_desc_datawidth(dw * 8);	// DMA Source Data Width
	const unsigned ddwt = dmac_desc_datawidth(dw * 8);		// DMA Destination Data Width
	const unsigned NBYTES = DMABUFFSIZE32TX * dw;
	const uintptr_t portaddr = I2Sx_TX_portaddr(I2S0, ix);
	const unsigned dstDRQ = I2Sx_TX_DRQ(I2S0, ix);
	const unsigned dsbs = 2;	// DMA Source Block Size
	const unsigned ddbs = 2;	// DMA Destination Block Size

	const uint_fast32_t parameterDMAC = DMAC_delay | 0;
	const uint_fast32_t configDMAC =
		0 * (UINT32_C(1) << 30) |	// BMODE_SEL
		ddwt * (UINT32_C(1) << 25) |	// DMA Destination Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		1 * (UINT32_C(1) << DMAC_CONFIG_DEST_ADDR_MODE_Pos) |	// DMA Destination Address Mode 0: Linear Mode 1: IO Mode
		ddbs * (UINT32_C(1) << 22) |	// DMA Destination Block Size
		dstDRQ * (UINT32_C(1) << 16) |	// DMA Destination DRQ Type
		sdwt * (UINT32_C(1) << 9) |	// DMA Source Data Width 00: 8-bit 01: 16-bit 10: 32-bit 11: 64-bit
		0 * (UINT32_C(1) << DMAC_CONFIG_SRC_ADDR_MODE_Pos) |	// DMA Source Address Mode 0: Linear Mode 1: IO Mode
		dsbs * (UINT32_C(1) << 6) |	// DMA Source Block Size
		DMAC_SrcReqDRAM * (UINT32_C(1) << 0) |	// DMA Source DRQ Type
		0;

	DMAC_clock_initialize(DMAC);
	DMAC->CH [dmach].DMAC_EN_REGN = 0;	// 0: Disabled
	DMAC->CH [dmach].DMAC_MODE_REGN = 0*(UINT32_C(1) << 3) | 0*(UINT32_C(1) << 2);	// mode: DMA_DST_MODE, DMA_SRC_MODE
	DMAC->CH [dmach].DMAC_PAU_REGN = 0;	// 0: Resume Transferring
	dmac_list_initilaize(& DMAC_I2S0_TX_fpga, descr0, dmach, vtbl);

	unsigned i;
	for (i = 0; i < ARRAY_SIZE(descr0); ++ i)
	{
		const uintptr_t linkvalue = damc_list_next(descr0, ARRAY_SIZE(descr0), i);
		// Six words of DMAC sescriptor: (Link=0xFFFFF800 for last)
		descr0 [i] [DMAC_DESC_CFG] = configDMAC;			// Cofigurarion
		descr0 [i] [DMAC_DESC_PRM] = parameterDMAC;			// Parameter
		DMAC_desc_set_src(descr0 [i], dma_flush32tx(allocate_dmabuffer32tx()));				// Source Address
		DMAC_desc_set_dst(descr0 [i], portaddr);				// Destination Address
		descr0 [i] [DMAC_DESC_LEN] = NBYTES;				// Byte Counter
		DMAC_desc_set_link(descr0 [i], linkvalue);	// Link to next - also set parameter
	}

	uintptr_t descraddr = (uintptr_t) descr0;
	dcache_clean(descraddr, sizeof descr0);
	DMAC_SetLink(dmach, descraddr);

	// 0x04: Queue, 0x02: Pkq, 0x01: half
	DMAC_SetHandler(dmach, & DMAC_I2S0_TX_fpga, DMAC_IRQ_EN_FLAG_VALUE, DMAC_common_TX_Handler);

	DMAC->CH [dmach].DMAC_EN_REGN = 1;	// 1: Enabled
}

static const codechw_t fpgacodechw_i2s0_duplex_master =
{
	hardware_i2s0_master_duplex_initialize_fpga,
	hardware_dummy_initialize,
	DMAC_I2S0_RX_initialize_fpga,
	DMAC_I2S0_TX_initialize_fpga,
	hardware_i2s0_enable,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-i2s0-duplex-master"
};

static const codechw_t fpgacodechw_i2s0_duplex_slave =
{
	hardware_i2s0_slave_duplex_initialize_fpga,
	hardware_dummy_initialize,
	DMAC_I2S0_RX_initialize_fpga,
	DMAC_I2S0_TX_initialize_fpga,
	hardware_i2s0_enable,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-i2s0-duplex-slave"
};

#endif /* defined(I2S0) && WITHI2S0HW */

#elif CPUSTYLE_R7S721
	
enum
{
	R7S721_SSIF_CKDIV1 = 0, // CKDV	0000: AUDIOf/1: 12,288 -> 12,288 (48 kS, 128 bit, stereo)
	R7S721_SSIF_CKDIV2 = 1,
	R7S721_SSIF_CKDIV4 = 2,	// CKDV	0010: AUDIOf/4: 12,288 -> 3.072 (48 kS, 32 bit, stereo)
	R7S721_SSIF_CKDIV6 = 8,
	R7S721_SSIF_CKDIV8 = 3,
	R7S721_SSIF_CKDIV12 = 9,
	R7S721_SSIF_CKDIV16 = 4,
	R7S721_SSIF_CKDIV24 = 10,
	R7S721_SSIF_CKDIV32 = 5,
	R7S721_SSIF_CKDIV48 = 11,
	R7S721_SSIF_CKDIV64 = 6,
	R7S721_SSIF_CKDIV96 = 12,
	R7S721_SSIF_CKDIV128 = 7,
};

#if CODEC1_FRAMEBITS == 64
	#define R7S721_SSIF0_CKDIV_val (R7S721_SSIF_CKDIV4 * (UINT32_C(1) << 4))	// 0010: AUDIOц/4: 12,288 -> 3.072 (48 kS, 32 bit, stereo)
	#define R7S721_SSIF0_SWL_val (3 * (UINT32_C(1) << 16))	// SWL 3: 32 bit
	#define R7S721_SSIF0_DWL_val (6 * (UINT32_C(1) << 19))	// DWL 6: 32 bit

#else /* CODEC1_FRAMEBITS == 64 */
	#define R7S721_SSIF0_CKDIV_val (R7S721_SSIF_CKDIV8 * (UINT32_C(1) << 4))	// 0011: AUDIOц/8: 12,288 -> 1.536 (48 kS, 16 bit, stereo)
	#define R7S721_SSIF0_SWL_val (1 * (UINT32_C(1) << 16))	// SWL 1: 16 bit
	#define R7S721_SSIF0_DWL_val (1 * (UINT32_C(1) << 19))	// DWL 1: 16 bit

#endif /* CODEC1_FRAMEBITS == 64 */

//	System Word Length
//	These bits indicate the number of bits in a system word.
//	000: 8 bits
//	001: 16 bits
//	010: 24 bits
//	011: 32 bits
//	100: 48 bits
//	101: 64 bits
//	110: 128 bits
//	111: 256 bits

static unsigned get_ssif_swl(unsigned systemwordlength)
{
	switch (systemwordlength)
	{
	default:	return 3;
	case 8:		return 0;
	case 16:	return 1;
	case 24:	return 2;
	case 32:	return 3;
	case 48:	return 4;
	case 64:	return 5;
	case 128:	return 6;
	case 256:	return 7;
	}
}

//	Data Word Length
//	These bits indicate the number of bits in a data word
//	000: 8 bits
//	001: 16 bits
//	010: 18 bits
//	011: 20 bits
//	100: 22 bits
//	101: 24 bits
//	110: 32 bits
//	111: Setting prohibited

static unsigned get_ssif_dwl(unsigned datalength)
{
	switch (datalength)
	{
	default:	return 6;
	case 8:		return 0;
	case 16:	return 1;
	case 18:	return 2;
	case 20:	return 3;
	case 22:	return 4;
	case 24:	return 5;
	case 32:	return 6;
	}
}

#if WITHI2S2HW

// audio codec
// DMA по приему SSIF0 - обработчик прерывания

static RAMFUNC_NONILINE void r7s721_ssif0_rxdma_audiorx(void)
{

	// SR (bt 7)
	// Indicates the register set currently selected in register mode.
	// 0: Next0 Register Set
	// 1: Next1 Register Set
	const uint_fast8_t b = (DMAC0.CHSTAT_n & (UINT32_C(1) << DMAC0_CHSTAT_n_SR_SHIFT)) != 0;	// SR
	if (b != 0)
	{
		const uintptr_t addr = DMAC0.N0DA_n;
		DMAC0.N0DA_n = dma_invalidate16rx(allocate_dmabuffer16rx());
		DMAC0.CHCFG_n |= DMAC0_CHCFG_n_REN;	// REN bit
		save_dmabuffer16rx(addr);
	}
	else
	{
		const uintptr_t addr = DMAC0.N1DA_n;
		DMAC0.N1DA_n = dma_invalidate16rx(allocate_dmabuffer16rx());
		DMAC0.CHCFG_n |= DMAC0_CHCFG_n_REN;	// REN bit
		save_dmabuffer16rx(addr);
	}
}

// audio codec
// DMA по передаче SSIF0 - обработчик прерывания
// Use dcache_clean

static void r7s721_ssif0_txdma_audio(void)
{

	// SR (bt 7)
	// Indicates the register set currently selected in register mode.
	// 0: Next0 Register Set
	// 1: Next1 Register Set
	const uint_fast8_t b = (DMAC1.CHSTAT_n & DMAC1_CHSTAT_n_SR) != 0;	// SR
	if (b != 0)
	{
		const uintptr_t addr = DMAC1.N0SA_n;
		DMAC1.N0SA_n = dma_flush16tx(getfilled_dmabuffer16tx());
		DMAC1.CHCFG_n |= DMAC1_CHCFG_n_REN;	// REN bit
		release_dmabuffer16tx(addr);
	}
	else
	{
		const uintptr_t addr = DMAC1.N1SA_n;
		DMAC1.N1SA_n = dma_flush16tx(getfilled_dmabuffer16tx());
		DMAC1.CHCFG_n |= DMAC1_CHCFG_n_REN;	// REN bit
		release_dmabuffer16tx(addr);
	}
}


// audio codec
// DMA по приёму SSIF0

static void r7s721_ssif0_dmarx_initialize_codec1_rx(void)
{
	enum { id = 0 };		// 0: DMAC0
	// DMAC0
   /* Set Source Start Address */
    DMAC0.N0SA_n = (uintptr_t) & SSIF0.SSIFRDR;	// Fixed source address
    DMAC0.N1SA_n = (uintptr_t) & SSIF0.SSIFRDR;	// Fixed source address

    /* Set Destination Start Address */
	DMAC0.N0DA_n = dma_invalidate16rx(allocate_dmabuffer16rx());
	DMAC0.N1DA_n = dma_invalidate16rx(allocate_dmabuffer16rx());

    /* Set Transfer Size */
    DMAC0.N0TB_n = DMABUFFSIZE16RX * sizeof (aubufv_t);	// размер в байтах
    DMAC0.N1TB_n = DMABUFFSIZE16RX * sizeof (aubufv_t);	// размер в байтах

	// Values from Table 9.4 On-Chip Peripheral Module Requests
	// SSIRXI0 (receive data full)
	const uint_fast8_t mid = 0x38;	
	const uint_fast8_t rid = 2;		
	const uint_fast8_t tm = 0;		
	const uint_fast8_t am = 2;		
	const uint_fast8_t lvl = 1;		
	const uint_fast8_t reqd = 0;

	DMAC0.CHCFG_n =
		0 * (UINT32_C(1) << 31) |	// DMS	0: Register mode
		1 * (UINT32_C(1) << 30) |	// REN	1: Continues DMA transfers.
		1 * (UINT32_C(1) << 29) |	// RSW	1: Inverts RSEL automatically after a DMA transaction.
		0 * (UINT32_C(1) << 28) |	// RSEL	0: Executes the Next0 Register Set
		0 * (UINT32_C(1) << 27) |	// SBE	0: Stops the DMA transfer without sweeping the buffer (initial value).
		0 * (UINT32_C(1) << 24) |	// DEM	0: Does not mask the DMA transfer end interrupt - прерывания каждый раз после TC
		tm * (UINT32_C(1) << 22) |	// TM	0: Single transfer mode - берётся из Table 9.4
		0 * (UINT32_C(1) << 21) |	// DAD	0: Increment destination address
		1 * (UINT32_C(1) << 20) |	// SAD	1: Fixed source address
		2 * (UINT32_C(1) << 16) |	// DDS	2: 32 bits, 1: 16 bits (Destination Data Size)
		2 * (UINT32_C(1) << 12) |	// SDS	2: 32 bits, 1: 16 bits (Source Data Size)
		am * (UINT32_C(1) << 8) |	// AM	1: ACK mode: Level mode (active until the transfer request from an on-chip peripheral module
		lvl * (UINT32_C(1) << 6) |	// LVL	1: Detects based on the level.
		1 * (UINT32_C(1) << 5) |		// HIEN	1: When LVL = 1: Detects a request when the signal is at the High level.
		reqd * (UINT32_C(1) << 3) |	// REQD		Request Direction
		(id & 0x07) * (UINT32_C(1) << 0) |		// SEL	0: CH0/CH8
		0;

	enum { dmarsshift = (id & 0x01) * 16 };
	DMAC01.DMARS = (DMAC01.DMARS & ~ (0x1FFul << dmarsshift)) |
		mid * (UINT32_C(1) << (2 + dmarsshift)) |		// MID
		rid * (UINT32_C(1) << (0 + dmarsshift)) |		// RID
		0;

    DMAC07.DCTRL_0_7 = (DMAC07.DCTRL_0_7 & ~ (/*(UINT32_C(1) << 1) | */(UINT32_C(1) << 0))) |
		//1 * (UINT32_C(1) << 1) |		// LVINT	1: Level output
		1 * (UINT32_C(1) << 0) |		// PR		1: Round robin mode
		0;

	arm_hardware_set_handler_realtime(DMAINT0_IRQn, r7s721_ssif0_rxdma_audiorx);

	DMAC0.CHCTRL_n = 1 * (UINT32_C(1) << 3);		// SWRST
	DMAC0.CHCTRL_n = 1 * (UINT32_C(1) << 17);	// CLRINTMSK
	DMAC0.CHCTRL_n = 1 * (UINT32_C(1) << 0);		// SETEN
}

// audio codec
// DMA по передаче SSIF0
// Use dcache_clean

static void r7s721_ssif0_dmatx_initialize_codec1_tx(void)
{
	enum { id = 1 };	// 1: DMAC1
	// DMAC1
	/* Set Source Start Address */
	DMAC1.N0SA_n = dma_flush16tx(allocate_dmabuffer16tx());
	DMAC1.N1SA_n = dma_flush16tx(allocate_dmabuffer16tx());

    /* Set Destination Start Address */
    DMAC1.N0DA_n = (uintptr_t) & SSIF0.SSIFTDR;	// Fixed destination address
    DMAC1.N1DA_n = (uintptr_t) & SSIF0.SSIFTDR;	// Fixed destination address

    /* Set Transfer Size */
    DMAC1.N0TB_n = DMABUFFSIZE16TX * sizeof (aubufv_t);	// размер в байтах
    DMAC1.N1TB_n = DMABUFFSIZE16TX * sizeof (aubufv_t);	// размер в байтах

	// Values from Table 9.4 On-Chip Peripheral Module Requests
	// SSITXI0 (transmit data empty)
	const uint_fast8_t mid = 0x38;	
	const uint_fast8_t rid = 1;		
	const uint_fast8_t tm = 0;		
	const uint_fast8_t am = 2;		
	const uint_fast8_t lvl = 1;		
	const uint_fast8_t reqd = 1;	

	DMAC1.CHCFG_n =
		0 * (UINT32_C(1) << 31) |	// DMS	0: Register mode
		1 * (UINT32_C(1) << 30) |	// REN	1: Continues DMA transfers.
		1 * (UINT32_C(1) << 29) |	// RSW	1: Inverts RSEL automatically after a DMA transaction.
		0 * (UINT32_C(1) << 28) |	// RSEL	0: Executes the Next0 Register Set
		0 * (UINT32_C(1) << 27) |	// SBE	0: Stops the DMA transfer without sweeping the buffer (initial value).
		0 * (UINT32_C(1) << 24) |	// DEM	0: Does not mask the DMA transfer end interrupt - прерывания каждый раз после TC
		tm * (UINT32_C(1) << 22) |	// TM	0: Single transfer mode - берётся из Table 9.4
		1 * (UINT32_C(1) << 21) |	// DAD	1: Fixed destination address
		0 * (UINT32_C(1) << 20) |	// SAD	0: Increment source address
		2 * (UINT32_C(1) << 16) |	// DDS	2: 32 bits, 1: 16 bits (Destination Data Size)
		2 * (UINT32_C(1) << 12) |	// SDS	2: 32 bits, 1: 16 bits (Source Data Size)
		am * (UINT32_C(1) << 8) |	// AM	1: ACK mode: Level mode (active until the transfer request from an on-chip peripheral module
		lvl * (UINT32_C(1) << 6) |	// LVL	1: Detects based on the level.
		1 * (UINT32_C(1) << 5) |		// HIEN	1: When LVL = 1: Detects a request when the signal is at the High level.
		reqd * (UINT32_C(1) << 3) |	// REQD		Request Direction
		(id & 0x07) * (UINT32_C(1) << 0) |		// SEL	0: CH0/CH8
		0;

	enum { dmarsshift = (id & 0x01) * 16 };
	DMAC01.DMARS = (DMAC01.DMARS & ~ (0x1FFul << dmarsshift)) |
		mid * (UINT32_C(1) << (2 + dmarsshift)) |		// MID
		rid * (UINT32_C(1) << (0 + dmarsshift)) |		// RID
		0;

    DMAC07.DCTRL_0_7 = (DMAC07.DCTRL_0_7 & ~ (/*(UINT32_C(1) << 1) | */(UINT32_C(1) << 0))) |
		//1 * (UINT32_C(1) << 1) |		// LVINT	1: Level output
		1 * (UINT32_C(1) << 0) |		// PR		1: Round robin mode
		0;

	arm_hardware_set_handler_realtime(DMAINT1_IRQn, r7s721_ssif0_txdma_audio);

	DMAC1.CHCTRL_n = 1 * (UINT32_C(1) << 3);		// SWRST
	DMAC1.CHCTRL_n = 1 * (UINT32_C(1) << 17);	// CLRINTMSK
	DMAC1.CHCTRL_n = 1 * (UINT32_C(1) << 0);		// SETEN
}

// Возможно, удастся перейти на master - но надо решить проблему с очередями (FIFO) в FPGA
// Была попытка сделать так: AUDIO_X1 формируется только после появления i2s_ready - не работает
// Правда, и в SLAVE нельзя сказать что работает - около пяти секунд проходит до начала нормальной раболты.

// AUDIO CODEC I2S INTERFACE
static void r7s721_ssif0_duplex_initialize_codec1(unsigned ix, struct st_ssif * ssif, uint_fast8_t master, unsigned framebits)
{
    /* ---- Supply clock to the SSIF(channel 0) ---- */
	CPG.STBCR11 &= ~ (UINT32_C(1) << (5 - ix));	// Module Stop 115 0: Channel 0 of the serial sound interface runs.
	(void) CPG.STBCR11;			/* Dummy read */

	// I2S compatible
	// SCKP = 0, SWSP = 0, DEL = 0, CHNL = 00
	// System word length = data word length

	// Control Register (SSICR)
	ssif->SSICR =
		R7S721_USE_AUDIO_CLK * (UINT32_C(1) << 30) |		// CKS 1: AUDIO_CLK input 0: AUDIO_X1 input
		0 * (UINT32_C(1) << 22) |		// CHNL		00: Having one channel per system word (I2S complaint)
		R7S721_SSIF0_DWL_val |		// DWL
		get_ssif_swl(framebits / 2) * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
		//R7S721_SSIF0_SWL_val |		// SWL 3 or 1
		master * (UINT32_C(1) << 15) |		// SCKD		1: Serial bit clock is output, master mode.
		master * (UINT32_C(1) << 14) |		// SWSD		1: Serial word select is output, master mode.
		0 * (UINT32_C(1) << 13) |		// SCKP		0: Данные на выходе меняются по спадающему фронту (I2S complaint)
		0 * (UINT32_C(1) << 12) |		// SWSP		0: SSIWS is low for the 1st channel, high for the 2nd channel.  (I2S complaint)
		0 * (UINT32_C(1) << 11) |		// SPDP		0: Padding bits are low.
		0 * (UINT32_C(1) << 10) |		// SDTA
		0 * (UINT32_C(1) << 9) |		// PDTA		1: 16 бит правого канала - биты 31..16 при чтении/записи регистра данных
		0 * (UINT32_C(1) << 8) |		// DEL	0: 1 clock cycle delay between SSIWS and SSIDATA (I2S)
		master * R7S721_SSIF0_CKDIV_val |		// CKDV	0011: AUDIOц/8: 12,288 -> 1.536 (48 kS, 16 bit, stereo)
		0;

	// FIFO Control Register (SSIFCR)
	ssif->SSIFCR =
		2 * (UINT32_C(1) << 6) |	// TTRG Transmit Data Trigger Number
		2 * (UINT32_C(1) << 4) |	// RTRG Receive Data Trigger Number
		1 * (UINT32_C(1) << 3) |		// TIE	Transmit Interrupt Enable
		1 * (UINT32_C(1) << 2) |		// RIE	Receive Interrupt Enable
		//1 * (UINT32_C(1) << 1) |		// TFRST Transmit FIFO Data Register Reset
		//1 * (UINT32_C(1) << 0) |		// RFRST Receive FIFO Data Register Reset
		0;
}

static void r7s721_ssif0_duplex_initialize_codec1_master(void)
{
	r7s721_ssif0_duplex_initialize_codec1(0, & SSIF0, 1, CODEC1_FRAMEBITS);
	HARDWARE_SSIF0_INITIALIZE();	// Подключение синалалов периферийного блока к выводам процессора
}

static void r7s721_ssif0_duplex_initialize_codec1_slave(void)
{
	r7s721_ssif0_duplex_initialize_codec1(0, & SSIF0, 0, CODEC1_FRAMEBITS);
	HARDWARE_SSIF0_INITIALIZE();	// Подключение синалалов периферийного блока к выводам процессора
}

static void r7s721_ssif0_rx_enable_codec1(uint_fast8_t state)
{
	if (state != 0)
	{
		SSIF0.SSICR |= (UINT32_C(1) << 0); // REN
	}
	else
	{
		SSIF0.SSICR &= ~ (UINT32_C(1) << 0); // REN
	}
}

static void r7s721_ssif0_tx_enable_codec1(uint_fast8_t state)
{
	if (state != 0)
	{
		SSIF0.SSICR |= (UINT32_C(1) << 1); // TEN
	}
	else
	{
		SSIF0.SSICR &= ~ (UINT32_C(1) << 1); // TEN
	}
}

static const codechw_t audiocodec_ssif0_duplex_master =
{
	r7s721_ssif0_duplex_initialize_codec1_master,
	hardware_dummy_initialize,
	r7s721_ssif0_dmarx_initialize_codec1_rx,
	r7s721_ssif0_dmatx_initialize_codec1_tx,
	r7s721_ssif0_rx_enable_codec1,
	r7s721_ssif0_tx_enable_codec1,
	"audiocodechw-ssif0-duplex-master"
};

static const codechw_t audiocodec_ssif0_duplex_slave =
{
	r7s721_ssif0_duplex_initialize_codec1_slave,
	hardware_dummy_initialize,
	r7s721_ssif0_dmarx_initialize_codec1_rx,
	r7s721_ssif0_dmatx_initialize_codec1_tx,
	r7s721_ssif0_rx_enable_codec1,
	r7s721_ssif0_tx_enable_codec1,
	"audiocodechw-ssif0-duplex-slave"
};

#endif /* WITHI2S2HW */

#if WITHSAI1HW

// FPGA/IF codec
// DMA по передаче SSIF1 - обработчик прерывания
// Use dcache_clean

static void r7s721_ssif1_txdma_fpgatx(void)
{

	// SR (bt 7)
	// Indicates the register set currently selected in register mode.
	// 0: Next0 Register Set
	// 1: Next1 Register Set
	const uint_fast8_t b = (DMAC3.CHSTAT_n & (UINT32_C(1) << DMAC3_CHSTAT_n_SR_SHIFT)) != 0;	// SR
	if (b != 0)
	{
		const uintptr_t addr = DMAC3.N0SA_n;
		DMAC3.N0SA_n = dma_flush32tx(getfilled_dmabuffer32tx());
		DMAC3.CHCFG_n |= DMAC3_CHCFG_n_REN;	// REN bit
		release_dmabuffer32tx(addr);
	}
	else
	{
		const uintptr_t addr = DMAC3.N1SA_n;
		DMAC3.N1SA_n = dma_flush32tx(getfilled_dmabuffer32tx());
		DMAC3.CHCFG_n |= DMAC3_CHCFG_n_REN;	// REN bit
		release_dmabuffer32tx(addr);
	}
}

// FPGA/IF codec
// DMA по приему SSIF1 - обработчик прерывания
// Use dma_invalidate32rx

static RAMFUNC_NONILINE void r7s721_ssif1_rxdma_fpgarx(void)
{

	// SR (bt 7)
	// Indicates the register set currently selected in register mode.
	// 0: Next0 Register Set
	// 1: Next1 Register Set
	const uint_fast8_t b = (DMAC2.CHSTAT_n & (UINT32_C(1) << DMAC2_CHSTAT_n_SR_SHIFT)) != 0;	// SR
	if (b != 0)
	{
		const uintptr_t addr = DMAC2.N0DA_n;
		DMAC2.N0DA_n = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
		DMAC2.CHCFG_n |= DMAC2_CHCFG_n_REN;	// REN bit
		save_dmabuffer32rx(addr);
	}
	else
	{
		const uintptr_t addr = DMAC2.N1DA_n;
		DMAC2.N1DA_n = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
		DMAC2.CHCFG_n |= DMAC2_CHCFG_n_REN;	// REN bit
		save_dmabuffer32rx(addr);
	}
}

// FPGA/IF codec
// DMA по приёму SSIF1
// Use dma_invalidate32rx

static void r7s721_ssif1_dmarx_initialize_fpga_rx(void)
{
	enum { id = 2 };	// 2: DMAC2
	// DMAC2
	/* Set Source Start Address */
    DMAC2.N0SA_n = (uintptr_t) & SSIF1.SSIFRDR;	// Fixed source address
    DMAC2.N1SA_n = (uintptr_t) & SSIF1.SSIFRDR;	// Fixed source address

    /* Set Destination Start Address */
	DMAC2.N0DA_n = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address
	DMAC2.N1DA_n = dma_invalidate32rx(allocate_dmabuffer32rx());		// Destination Address

	/* Set Transfer Size */
	DMAC2.N0TB_n = DMABUFFSIZE32RX * sizeof (IFADCvalue_t);	// размер в байтах
	DMAC2.N1TB_n = DMABUFFSIZE32RX * sizeof (IFADCvalue_t);	// размер в байтах

	// Values from Table 9.4 On-Chip Peripheral Module Requests
	// SSIRXI1 (receive data full)
	const uint_fast8_t mid = 0x39;	
	const uint_fast8_t rid = 2;		
	const uint_fast8_t tm = 0;		
	const uint_fast8_t am = 2;		
	const uint_fast8_t lvl = 1;		
	const uint_fast8_t reqd = 0;

	DMAC2.CHCFG_n =
		0 * (UINT32_C(1) << 31) |	// DMS	0: Register mode
		1 * (UINT32_C(1) << 30) |	// REN	1: Continues DMA transfers.
		1 * (UINT32_C(1) << 29) |	// RSW	1: Inverts RSEL automatically after a DMA transaction.
		0 * (UINT32_C(1) << 28) |	// RSEL	0: Executes the Next0 Register Set
		0 * (UINT32_C(1) << 27) |	// SBE	0: Stops the DMA transfer without sweeping the buffer (initial value).
		0 * (UINT32_C(1) << 24) |	// DEM	0: Does not mask the DMA transfer end interrupt - прерывания каждый раз после TC
		tm * (UINT32_C(1) << 22) |	// TM	0: Single transfer mode - берётся из Table 9.4
		0 * (UINT32_C(1) << 21) |	// DAD	0: Increment destination address
		1 * (UINT32_C(1) << 20) |	// SAD	1: Fixed source address
		2 * (UINT32_C(1) << 16) |	// DDS	2: 32 bits (Destination Data Size)
		2 * (UINT32_C(1) << 12) |	// SDS	2: 32 bits (Source Data Size)
		am * (UINT32_C(1) << 8) |	// AM	1: ACK mode: Level mode (active until the transfer request from an on-chip peripheral module
		lvl * (UINT32_C(1) << 6) |	// LVL	1: Detects based on the level.
		1 * (UINT32_C(1) << 5) |		// HIEN	1: When LVL = 1: Detects a request when the signal is at the High level.
		reqd * (UINT32_C(1) << 3) |	// REQD		Request Direction
		(id & 0x07) * (UINT32_C(1) << 0) |		// SEL	0: CH0/CH8
		0;

	enum { dmarsshift = (id & 0x01) * 16 };
	DMAC23.DMARS = (DMAC23.DMARS & ~ (0x1FFul << dmarsshift)) |
		mid * (UINT32_C(1) << (2 + dmarsshift)) |		// MID
		rid * (UINT32_C(1) << (0 + dmarsshift)) |		// RID
		0;

    DMAC07.DCTRL_0_7 = (DMAC07.DCTRL_0_7 & ~ (/*(UINT32_C(1) << 1) | */(UINT32_C(1) << 0))) |
		//1 * (UINT32_C(1) << 1) |		// LVINT	1: Level output
		1 * (UINT32_C(1) << 0) |		// PR		1: Round robin mode
		0;

	arm_hardware_set_handler_realtime(DMAINT2_IRQn, r7s721_ssif1_rxdma_fpgarx);

	DMAC2.CHCTRL_n = 1 * (UINT32_C(1) << 3);		// SWRST
	DMAC2.CHCTRL_n = 1 * (UINT32_C(1) << 17);	// CLRINTMSK
	DMAC2.CHCTRL_n = 1 * (UINT32_C(1) << 0);		// SETEN
}

// FPGA/IF codec
// DMA по передаче SSIF1
// Use dcache_clean

static void r7s721_ssif1_dmatx_initialize_fpga_tx(void)
{
	enum { id = 3 };	// 3: DMAC3
	// DMAC3
   /* Set Source Start Address */
	DMAC3.N0SA_n = dma_flush32tx(allocate_dmabuffer32tx());
	DMAC3.N1SA_n = dma_flush32tx(allocate_dmabuffer32tx());

    /* Set Destination Start Address */
    DMAC3.N0DA_n = (uintptr_t) & SSIF1.SSIFTDR;	// Fixed destination address
    DMAC3.N1DA_n = (uintptr_t) & SSIF1.SSIFTDR;	// Fixed destination address

    /* Set Transfer Size */
    DMAC3.N0TB_n = DMABUFFSIZE32TX * sizeof (IFDACvalue_t);	// размер в байтах
    DMAC3.N1TB_n = DMABUFFSIZE32TX * sizeof (IFDACvalue_t);	// размер в байтах

	// Values from Table 9.4 On-Chip Peripheral Module Requests
	// SSITXI1 (transmit data empty)
	const uint_fast8_t mid = 0x39;	
	const uint_fast8_t rid = 1;		
	const uint_fast8_t tm = 0;		
	const uint_fast8_t am = 2;		
	const uint_fast8_t lvl = 1;		
	const uint_fast8_t reqd = 1;	

	DMAC3.CHCFG_n =
		0 * (UINT32_C(1) << 31) |	// DMS	0: Register mode
		1 * (UINT32_C(1) << 30) |	// REN	1: Continues DMA transfers.
		1 * (UINT32_C(1) << 29) |	// RSW	1: Inverts RSEL automatically after a DMA transaction.
		0 * (UINT32_C(1) << 28) |	// RSEL	0: Executes the Next0 Register Set
		0 * (UINT32_C(1) << 27) |	// SBE	0: Stops the DMA transfer without sweeping the buffer (initial value).
		0 * (UINT32_C(1) << 24) |	// DEM	0: Does not mask the DMA transfer end interrupt - прерывания каждый раз после TC
		tm * (UINT32_C(1) << 22) |	// TM	0: Single transfer mode - берётся из Table 9.4
		1 * (UINT32_C(1) << 21) |	// DAD	1: Fixed destination address
		0 * (UINT32_C(1) << 20) |	// SAD	0: Increment source address
		2 * (UINT32_C(1) << 16) |	// DDS	2: 32 bits (Destination Data Size)
		2 * (UINT32_C(1) << 12) |	// SDS	2: 32 bits (Source Data Size)
		am * (UINT32_C(1) << 8) |	// AM	1: ACK mode: Level mode (active until the transfer request from an on-chip peripheral module
		lvl * (UINT32_C(1) << 6) |	// LVL	1: Detects based on the level.
		1 * (UINT32_C(1) << 5) |		// HIEN	1: When LVL = 1: Detects a request when the signal is at the High level.
		reqd * (UINT32_C(1) << 3) |	// REQD		Request Direction
		(id & 0x07) * (UINT32_C(1) << 0) |		// SEL	0: CH0/CH8
		0;

	enum { dmarsshift = (id & 0x01) * 16 };
	DMAC23.DMARS = (DMAC23.DMARS & ~ (0x1FFul << dmarsshift)) |
		mid * (UINT32_C(1) << (2 + dmarsshift)) |		// MID
		rid * (UINT32_C(1) << (0 + dmarsshift)) |		// RID
		0;

    DMAC07.DCTRL_0_7 = (DMAC07.DCTRL_0_7 & ~ (/*(UINT32_C(1) << 1) | */(UINT32_C(1) << 0))) |
		//1 * (UINT32_C(1) << 1) |		// LVINT	1: Level output
		1 * (UINT32_C(1) << 0) |		// PR		1: Round robin mode
		0;

	arm_hardware_set_handler_realtime(DMAINT3_IRQn, r7s721_ssif1_txdma_fpgatx);

	DMAC3.CHCTRL_n = 1 * (UINT32_C(1) << 3);		// SWRST
	DMAC3.CHCTRL_n = 1 * (UINT32_C(1) << 17);	// CLRINTMSK
	DMAC3.CHCTRL_n = 1 * (UINT32_C(1) << 0);		// SETEN
}

// FGA I2S INTERFACE #1
static void r7s721_ssif1_duplex_initialize_fpga(unsigned ix, struct st_ssif * ssif, uint_fast8_t master, unsigned framebits)
{
    /* ---- Supply clock to the SSIF(channel 1) ---- */
	CPG.STBCR11 &= ~ (UINT32_C(1) << (5 - ix));	// Module Stop 115 0: Channel 0 of the serial sound interface runs.
	(void) CPG.STBCR11;			/* Dummy read */

	// I2S compatible
	// SCKP = 0, SWSP = 0, DEL = 0, CHNL = 00
	// System word length = data word length

	// Control Register (SSICR)
	ssif->SSICR =
		R7S721_USE_AUDIO_CLK * (UINT32_C(1) << 30) |		// CKS 1: AUDIO_CLK input 0: AUDIO_X1 input
		((WITHFPGAIF_FRAMEBITS / 64) - 1) * (UINT32_C(1) << 22) |		// CHNL		00: Having one channel per system word (I2S complaint)
		6 * (UINT32_C(1) << 19) |		// DWL 6: 32 bit
		get_ssif_swl(framebits / 2) * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
//#if WITHFPGAIF_FRAMEBITS == 64
//		3 * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
//#elif WITHFPGAIF_FRAMEBITS == 256
//		6 * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
//#endif /*  */
		master * (UINT32_C(1) << 15) |		// SCKD	1: Serial bit clock is output, master mode.
		master * (UINT32_C(1) << 14) |		// SWSD	1: Serial word select is output, master mode.
		0 * (UINT32_C(1) << 13) |		// SCKP	0: Данные на выходе меняются по спадающему фронту (I2S complaint)
		0 * (UINT32_C(1) << 12) |		// SWSP	0: SSIWS is low for the 1st channel, high for the 2nd channel.  (I2S complaint)
		0 * (UINT32_C(1) << 11) |		// SPDP 0: Padding bits are low.
		0 * (UINT32_C(1) << 10) |		// SDTA
		0 * (UINT32_C(1) << 9) |		// PDTA
		0 * (UINT32_C(1) << 8) |		// DEL	0: 1 clock cycle delay between SSIWS and SSIDATA - I2S
		master * R7S721_SSIF_CKDIV1 * (UINT32_C(1) << 4) |		// CKDV	0000: AUDIOц/4: 12,288 -> 12,288 (48 kS, 128 bit, stereo)
		0;

	// FIFO Control Register (SSIFCR)
	ssif->SSIFCR =
		2 * (UINT32_C(1) << 6) |	// TTRG Transmit Data Trigger Number
		2 * (UINT32_C(1) << 4) |	// RTRG Receive Data Trigger Number
		1 * (UINT32_C(1) << 3) |		// TIE	Transmit Interrupt Enable
		1 * (UINT32_C(1) << 2) |		// RIE	Receive Interrupt Enable
		//1 * (UINT32_C(1) << 1) |		// TFRST Transmit FIFO Data Register Reset
		//1 * (UINT32_C(1) << 0) |		// RFRST Receive FIFO Data Register Reset
		0;
}

static void r7s721_ssif1_duplex_initialize_fpga_master(void)
{
	r7s721_ssif1_duplex_initialize_fpga(1, & SSIF1, 1, WITHFPGAIF_FRAMEBITS);
	HARDWARE_SSIF1_INITIALIZE();	// Подключение синалалов периферийного блока к выводам процессора
}

static void r7s721_ssif1_duplex_initialize_fpga_slave(void)
{
	r7s721_ssif1_duplex_initialize_fpga(1, & SSIF1, 0, WITHFPGAIF_FRAMEBITS);
	HARDWARE_SSIF1_INITIALIZE();	// Подключение синалалов периферийного блока к выводам процессора
}

static void r7s721_ssif1_duplex_enable_fpga(uint_fast8_t state)
{
	if (state != 0)
	{
		SSIF1.SSICR |= ((UINT32_C(1) << 0) | (UINT32_C(1) << 1)); // REN TEN
	}
	else
	{
		SSIF1.SSICR &= ~ ((UINT32_C(1) << 0) | (UINT32_C(1) << 1)); // REN TEN
	}
}

static const codechw_t fpgacodechw_ssif1_duplex_master =
{
	r7s721_ssif1_duplex_initialize_fpga_master,
	hardware_dummy_initialize,
	r7s721_ssif1_dmarx_initialize_fpga_rx,
	r7s721_ssif1_dmatx_initialize_fpga_tx,
	r7s721_ssif1_duplex_enable_fpga,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-ssif1-duplex-master"
};

static const codechw_t fpgacodechw_ssif1_duplex_slave =
{
	r7s721_ssif1_duplex_initialize_fpga_slave,
	hardware_dummy_initialize,
	r7s721_ssif1_dmarx_initialize_fpga_rx,
	r7s721_ssif1_dmatx_initialize_fpga_tx,
	r7s721_ssif1_duplex_enable_fpga,
	hardware_dummy_enable,
	& dmabuffer32rx_vtable,
	& dmabuffer32tx_vtable,
	"fpgacodechw-ssif1-duplex-slave"
};

#endif /* WITHSAI1HW */

#if WITHSAI2HW

// FPGA/spectrum channel
// DMA по приему SSIF2 - обработчик прерывания

static RAMFUNC_NONILINE void r7s721_ssif2_rxdma_WFMrx(void)
{

	DMAC4.CHCFG_n |= DMAC4_CHCFG_n_REN;	// REN bit
	// SR (bt 7)
	// Indicates the register set currently selected in register mode.
	// 0: Next0 Register Set
	// 1: Next1 Register Set
	const uint_fast8_t b = (DMAC4.CHSTAT_n & (UINT32_C(1) << DMAC4_CHSTAT_n_SR_SHIFT)) != 0;	// SR
	if (b != 0)
	{
		const uintptr_t addr = DMAC4.N0DA_n;
		DMAC4.N0DA_n = dma_invalidate32rts192(allocate_dmabufferuacinrts192());
		save_dmabufferuacinrts192(addr);
	}
	else
	{
		const uintptr_t addr = DMAC4.N1DA_n;
		DMAC4.N1DA_n = dma_invalidate32rts192(allocate_dmabufferuacinrts192());
		save_dmabufferuacinrts192(addr);
	}
}

// FPGA/spectrum channel
// DMA по приёму SSIF2

static void r7s721_ssif2_dmarx_initialize_WFM(void)
{
	enum { id = 4 };	// 4: DMAC4
	// DMAC4
	/* Set Source Start Address */
    DMAC4.N0SA_n = (uintptr_t) & SSIF2.SSIFRDR;	// Fixed source address
    DMAC4.N1SA_n = (uintptr_t) & SSIF2.SSIFRDR;	// Fixed source address

    /* Set Destination Start Address */
	DMAC4.N0DA_n = dma_invalidate32rts192(allocate_dmabufferuacinrts192());
	DMAC4.N1DA_n = dma_invalidate32rts192(allocate_dmabufferuacinrts192());

    /* Set Transfer Size */
    DMAC4.N0TB_n = DMABUFFSIZE32RTS192 * sizeof (uint8_t);	// размер в байтах
    DMAC4.N1TB_n = DMABUFFSIZE32RTS192 * sizeof (uint8_t);	// размер в байтах

	// Values from Table 9.4 On-Chip Peripheral Module Requests
	// SSIRTI2 (receive data full)
	const uint_fast8_t mid = 0x3a;	
	const uint_fast8_t rid = 3;		
	const uint_fast8_t tm = 0;		
	const uint_fast8_t am = 2;		
	const uint_fast8_t lvl = 1;		
	const uint_fast8_t reqd = 0;

	DMAC4.CHCFG_n =
		0 * (UINT32_C(1) << 31) |	// DMS	0: Register mode
		1 * (UINT32_C(1) << 30) |	// REN	1: Continues DMA transfers.
		1 * (UINT32_C(1) << 29) |	// RSW	1: Inverts RSEL automatically after a DMA transaction.
		0 * (UINT32_C(1) << 28) |	// RSEL	0: Executes the Next0 Register Set
		0 * (UINT32_C(1) << 27) |	// SBE	0: Stops the DMA transfer without sweeping the buffer (initial value).
		0 * (UINT32_C(1) << 24) |	// DEM	0: Does not mask the DMA transfer end interrupt - прерывания каждый раз после TC
		tm * (UINT32_C(1) << 22) |	// TM	0: Single transfer mode - берётся из Table 9.4
		0 * (UINT32_C(1) << 21) |	// DAD	0: Increment destination address
		1 * (UINT32_C(1) << 20) |	// SAD	1: Fixed source address
		2 * (UINT32_C(1) << 16) |	// DDS	2: 32 bits (Destination Data Size)
		2 * (UINT32_C(1) << 12) |	// SDS	2: 32 bits (Source Data Size)
		am * (UINT32_C(1) << 8) |	// AM	1: ACK mode: Level mode (active until the transfer request from an on-chip peripheral module
		lvl * (UINT32_C(1) << 6) |	// LVL	1: Detects based on the level.
		1 * (UINT32_C(1) << 5) |		// HIEN	1: When LVL = 1: Detects a request when the signal is at the High level.
		reqd * (UINT32_C(1) << 3) |	// REQD		Request Direction
		(id & 0x07) * (UINT32_C(1) << 0) |		// SEL	0: CH0/CH8
		0;

	enum { dmarsshift = (id & 0x01) * 16 };
	DMAC45.DMARS = (DMAC45.DMARS & ~ (0x1FFul << dmarsshift)) |
		mid * (UINT32_C(1) << (2 + dmarsshift)) |		// MID
		rid * (UINT32_C(1) << (0 + dmarsshift)) |		// RID
		0;

    DMAC07.DCTRL_0_7 = (DMAC07.DCTRL_0_7 & ~ (/*(UINT32_C(1) << 1) | */(UINT32_C(1) << 0))) |
		//1 * (UINT32_C(1) << 1) |		// LVINT	1: Level output
		1 * (UINT32_C(1) << 0) |		// PR		1: Round robin mode
		0;

	arm_hardware_set_handler_realtime(DMAINT4_IRQn, r7s721_ssif2_rxdma_WFMrx);

	DMAC4.CHCTRL_n = 1 * (UINT32_C(1) << 3);		// SWRST
	DMAC4.CHCTRL_n = 1 * (UINT32_C(1) << 17);	// CLRINTMSK
	DMAC4.CHCTRL_n = 1 * (UINT32_C(1) << 0);		// SETEN
}

// FGA I2S INTERFACE #2
// FPGA/spectrum channel
static void r7s721_ssif2_rx_initialize_WFM(unsigned ix, struct st_ssif * ssif, uint_fast8_t master, unsigned framebits)
{
    /* ---- Supply clock to the SSIF(channel 1) ---- */
	CPG.STBCR11 &= ~ (UINT32_C(1) << (5 - ix));	// Module Stop 115 0: Channel 0 of the serial sound interface runs.
	(void) CPG.STBCR11;			/* Dummy read */

	// I2S compatible
	// SCKP = 0, SWSP = 0, DEL = 0, CHNL = 00
	// System word length = data word length

	// Control Register (SSICR)
	ssif->SSICR =
		R7S721_USE_AUDIO_CLK * (UINT32_C(1) << 30) |		// CKS 1: AUDIO_CLK input 0: AUDIO_X1 input
		((WITHFPGARTS_FRAMEBITS / 64) - 1) * (UINT32_C(1) << 22) |		// CHNL		00: Having one channel per system word (I2S complaint)
		6 * (UINT32_C(1) << 19) |		// DWL 6: 32 bit
		get_ssif_swl(framebits / 2) * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
//#if WITHFPGARTS_FRAMEBITS == 64
//		3 * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
//#elif WITHFPGARTS_FRAMEBITS == 256
//		6 * (UINT32_C(1) << 16) |		// SWL 3: 32 bit, 6: 128 bit, 7: 256 bit
//#endif /*  */
		master * (UINT32_C(1) << 15) |		// SCKD	1: Serial bit clock is output, master mode.
		master * (UINT32_C(1) << 14) |		// SWSD	1: Serial word select is output, master mode.
		0 * (UINT32_C(1) << 13) |		// SCKP	0: Данные на выходе меняются по спадающему фронту (I2S complaint)
		0 * (UINT32_C(1) << 12) |		// SWSP	0: SSIWS is low for the 1st channel, high for the 2nd channel.  (I2S complaint)
		0 * (UINT32_C(1) << 11) |		// SPDP 0: Padding bits are low.
		0 * (UINT32_C(1) << 10) |		// SDTA
		0 * (UINT32_C(1) << 9) |		// PDTA
		0 * (UINT32_C(1) << 8) |		// DEL	0: 1 clock cycle delay between SSIWS and SSIDATA - I2S
		master * R7S721_SSIF_CKDIV1 * (UINT32_C(1) << 4) |		// CKDV	0000: AUDIOц/4: 12,288 -> 12,288 (48 kS, 128 bit, stereo)
		0;

	// FIFO Control Register (SSIFCR)
	ssif->SSIFCR =
		//2 * (UINT32_C(1) << 6) |	// TTRG Transmit Data Trigger Number
		2 * (UINT32_C(1) << 4) |	// RTRG Receive Data Trigger Number
		//1 * (UINT32_C(1) << 3) |		// TIE	Transmit Interrupt Enable
		1 * (UINT32_C(1) << 2) |		// RIE	Receive Interrupt Enable
		//1 * (UINT32_C(1) << 1) |		// TFRST Transmit FIFO Data Register Reset
		//1 * (UINT32_C(1) << 0) |		// RFRST Receive FIFO Data Register Reset
		0;
}

static void r7s721_ssif2_rx_initialize_WFM_master(void)
{
	r7s721_ssif2_rx_initialize_WFM(2, & SSIF2, 1, WITHFPGARTS_FRAMEBITS);
	HARDWARE_SSIF2_INITIALIZE();	// Подключение синалалов периферийного блока к выводам процессора
}

static void r7s721_ssif2_rx_initialize_WFM_slave(void)
{
	r7s721_ssif2_rx_initialize_WFM(2, & SSIF2, 0, WITHFPGARTS_FRAMEBITS);
	HARDWARE_SSIF2_INITIALIZE();	// Подключение синалалов периферийного блока к выводам процессора
}

// FPGA/spectrum channel
static void r7s721_ssif2_rx_enable_WFM(uint_fast8_t state)
{
	if (state != 0)
	{
		SSIF2.SSICR |= (UINT32_C(1) << 0); // REN
	}
	else
	{
		SSIF2.SSICR &= ~ (UINT32_C(1) << 0); // REN
	}
}

static const codechw_t fpgaspectrumhw_ssif2_rx_master =
{
	r7s721_ssif2_rx_initialize_WFM_master,
	hardware_dummy_initialize,
	r7s721_ssif2_dmarx_initialize_WFM,
	hardware_dummy_initialize,
	r7s721_ssif2_rx_enable_WFM,
	hardware_dummy_enable,
	"spectrumhw-ssif2-rx-master"
};

static const codechw_t fpgaspectrumhw_ssif2_rx_slave =
{
	r7s721_ssif2_rx_initialize_WFM_slave,
	hardware_dummy_initialize,
	r7s721_ssif2_dmarx_initialize_WFM,
	hardware_dummy_initialize,
	r7s721_ssif2_rx_enable_WFM,
	hardware_dummy_enable,
	"spectrumhw-ssif2-rx-slave"
};

#endif /* WITHSAI2HW */

#elif CPUSTYLE_XC7Z && defined (XPAR_IQ_MODEM_MODEM_CONTROL_BASEADDR)

	static const codechw_t audiocodechw_xc7z =
	{
		xcz_ah_preinit,				// added...
		hardware_dummy_initialize,
		xcz_audio_rx_init,
		xcz_audio_tx_init,
		xcz_audio_rx_enable,
		xcz_audio_tx_enable,
		& dmabuffer16rx_vtable,
		& dmabuffer16tx_vtable,
		"ZYNQ audio codec"
	};

	static const codechw_t ifcodechw_xc7z =
	{
		hardware_dummy_initialize,	// added...
		hardware_dummy_initialize,
		xcz_if_rx_init,
		xcz_if_tx_init,
		xcz_if_rx_enable,
		xcz_if_tx_enable,
		"ZYNQ IF codec"
	};

#elif CPUSTYLE_STM32F || CPUSTYLE_STM32MP1
	// other CPUs
	static const codechw_t fpgaspectrumhw_rx_sai2 =
	{
		hardware_sai2_slave_duplex_initialize_WFM,	// added...
		hardware_dummy_initialize,
		DMA_SAI2_B_RX_initializeWFM,
		hardware_dummy_initialize,
		hardware_sai2_b_enable_WFM,
		hardware_dummy_enable,
		"sai2-fpga spectrum for WFM"
	};

#elif CPUSTYLE_T113 || CPUSTYLE_F133

	#warning Codecs not defined for CPUSTYLE_F133 || CPUSTYLE_F133

#else

	#warning Codecs not defined for this CPUSTYLE_XXX

#endif /* CPUSTYLE_STM32F */

#endif /* WITHINTEGRATEDDSP */

#if WITHCPUDACHW

void hardware_dac_initialize(void)		/* инициализация DAC на STM32F4xx */
{
	PRINTF(PSTR("hardware_dac_initialize start\n"));
#if CPUSTYLE_STM32H7XX

	RCC->APB1LENR |= RCC_APB1LENR_DAC12EN; //подать тактирование
	__DSB();

#elif CPUSTYLE_STM32F

	RCC->APB1ENR |= RCC_APB1ENR_DACEN; //подать тактирование
	__DSB();

#endif
	HARDWARE_DAC_INITIALIZE();	/* включить нужные каналы */
	PRINTF(PSTR("hardware_dac_initialize done\n"));
}
// вывод 12-битного значения на ЦАП - канал 1
void hardware_dac_ch1_setvalue(uint_fast16_t v)
{
	DAC1->DHR12R1 = v;
}

// вывод 12-битного значения на ЦАП - канал 2
void hardware_dac_ch2_setvalue(uint_fast16_t v)
{
	DAC1->DHR12R2 = v;
}

#else

void hardware_dac_initialize(void)		/* инициализация DAC на STM32F4xx */
{
}
// вывод 12-битного значения на ЦАП - канал 1
void hardware_dac_ch1_setvalue(uint_fast16_t v)
{
}
// вывод 12-битного значения на ЦАП - канал 2
void hardware_dac_ch2_setvalue(uint_fast16_t v)
{
}
#endif /* WITHCPUDACHW */

static const codechw_t audiocodechw_dummy =
{
	hardware_dummy_initialize,
	hardware_dummy_initialize,
	hardware_dummy_dma_initialize,
	hardware_dummy_dma_initialize,
	hardware_dummy_enable,
	hardware_dummy_enable,
	& dummy_vtable,
	& dummy_vtable,
	"dummy audio codec"
};

static const codechw_t fpgaiqhw_dummy =
{
	hardware_dummy_initialize,
	hardware_dummy_initialize,
	hardware_dummy_dma_initialize,
	hardware_dummy_dma_initialize,
	hardware_dummy_enable,
	hardware_dummy_enable,
	& dummy_vtable,
	& dummy_vtable,
	"dummy FPGA I/Q"
};

static const codechw_t fpgaspectrumhw_dummy =
{
	hardware_dummy_initialize,
	hardware_dummy_initialize,
	hardware_dummy_dma_initialize,
	hardware_dummy_dma_initialize,
	hardware_dummy_enable,
	hardware_dummy_enable,
	& dummy_vtable,
	& dummy_vtable,
	"dummy FPGA spectrum for WFM"
};

static const codechw_t * const channels [] =
{

#if WITHISBOOTLOADER || ! WITHINTEGRATEDDSP

		& audiocodechw_dummy,		// Интерфейс к НЧ кодеку
		& fpgaiqhw_dummy,			// Интерфейс к IF кодеку/FPGA
		& fpgaspectrumhw_dummy,		// Интерфейс к FPGA - широкополосный канал (WFM)

#elif CPUSTYLE_R7S721

	#if WITHCODEC1_SSIF0_DUPLEX_MASTER
		& audiocodec_ssif0_duplex_master,				// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_SSIF0_DUPLEX_MASTER */
	#if WITHCODEC1_SSIF0_DUPLEX_SLAVE
		& audiocodec_ssif0_duplex_slave,				// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_SSIF0_DUPLEX_SLAVE */
	#if WITHFPGAIF_SSIF1_DUPLEX_MASTER
		& fpgacodechw_ssif1_duplex_master,			// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SSIF1_DUPLEX_MASTER */
	#if WITHFPGAIF_SSIF1_DUPLEX_SLAVE
		& fpgacodechw_ssif1_duplex_slave,			// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SSIF1_DUPLEX_SLAVE */
	#if WITHFPGARTS_SSIF2_RX_MASTER
		& fpgaspectrumhw_ssif2_rx_master,			// Интерфейс к FPGA - широкополосный канал (WFM)
	#endif /* WITHFPGARTS_SSIF2_RX_MASTER */
	#if WITHFPGARTS_SSIF2_RX_SLAVE
		& fpgaspectrumhw_ssif2_rx_slave,			// Интерфейс к FPGA - широкополосный канал (WFM)
	#endif /* WITHFPGARTS_SSIF2_RX_SLAVE */

#elif CPUSTYLE_STM32F4XX
		& audiocodechw_i2s2_i2s2ext_duplex_master,		// Интерфейс к НЧ кодеку
	#if WITHFPGAIF_SAI1_A_TX_B_RX_SLAVE
		& fpgacodechw_sai1_a_tx_b_rx_slave,				// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SAI1_A_TX_B_RX_SLAVE */
	#if WITHFPGARTS_SAI2_B_RX_SLAVE
		& fpgaspectrumhw_rx_sai2,					// Интерфейс к FPGA - широкополосный канал (WFM)
	#endif /* WITHFPGARTS_SAI2_B_RX_SLAVE */

#elif WITHINTEGRATEDDSP

	#if CPUSTYLE_XC7Z && defined (XPAR_IQ_MODEM_MODEM_CONTROL_BASEADDR)
		& audiocodechw_xc7z,				// Интерфейс к НЧ кодеку
		& ifcodechw_xc7z,					// Интерфейс к IF кодеку/FPGA
		//& fpgaspectrumhw_dummy,				// Интерфейс к FPGA - широкополосный канал (WFM)
	#endif
	#if WITHFPGAIF_SAI1_A_TX_B_RX_SLAVE	// (stm32mp157 9a)
		& fpgacodechw_sai1_a_tx_b_rx_slave,				// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SAI1_A_TX_B_RX_SLAVE */
	#if WITHFPGAIF_SAI2_A_TX_B_RX_SLAVE
		& fpgacodechw_sai2_a_tx_b_rx_slave,				// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SAI2_A_TX_B_RX_SLAVE */
	#if WITHFPGAIF_SAI2_A_TX_B_RX_MASTER	// (stm32mp157 9c)
		& fpgacodechw_sai2_a_tx_b_rx_master,				// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SAI2_A_TX_B_RX_MASTER */
	#if WITHCODEC1_I2S2_TX_SLAVE
		& audiocodechw_i2s2_tx_slave,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S2_TX_SLAVE */
	#if WITHCODEC1_I2S3_RX_SLAVE
		& audiocodechw_i2s3_rx_slave,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S3_RX_SLAVE */
	#if WITHFPGAIF_I2S1_DUPLEX_SLAVE
		& fpgacodechw_i2s1_duplex_slave,	// Интерфейс к FPGA
	#endif /* WITHFPGAIF_I2S1_DUPLEX_SLAVE */
	#if WITHCODEC1_I2S2_DUPLEX_SLAVE
		& audiocodechw_i2s2_duplex_slave,	// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S2_DUPLEX_SLAVE */
	#if WITHCODEC1_I2S2_DUPLEX_MASTER
		& audiocodechw_i2s2_duplex_master,	// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S2_DUPLEX_MASTER */
	#if WITHCODEC1_SAI2_A_TX_B_RX_MASTER
		& audiocodechw_sai2_a_tx_b_rx_master,	// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_SAI2_A_TX_B_RX_MASTER */
	#if WITHFPGARTS_SAI2_B_RX_SLAVE
		& fpgaspectrumhw_rx_sai2,					// Интерфейс к FPGA - широкополосный канал (WFM)
	#endif /* WITHFPGARTS_SAI2_B_RX_SLAVE */
	#if WITHCODEC1_SAI1_A_TX_B_RX_MASTER 	/* Обмен с аудиокодеком через SAI1: SAI1_A - TX, SAI1_B - RX */
		& audiocodechw_sai1_a_tx_b_rx_master,	// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_SAI1_A_TX_B_RX_MASTER */
	#if WITHCODEC1_SAI2_A_TX_B_RX_MASTER
		& audiocodechw_sai2_a_tx_b_rx_master,	// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_SAI2_A_TX_B_RX_MASTER */
	#if WITHFPGAIF_SAI1_A_TX_B_RX_MASTER
		& fpgacodechw_sai1_a_tx_b_rx_master,				// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_SAI1_A_TX_B_RX_MASTER */
	#if WITHCODEC1_I2S2_TX_SLAVE
		& audiocodechw_i2s2_tx_slave,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S2_TX_SLAVE */
	#if WITHCODEC1_I2S3_RX_SLAVE
		& audiocodechw_i2s3_rx_slave,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S3_RX_SLAVE */
	#if WITHCODEC1_I2S1_DUPLEX_SLAVE	// allwinner t113-s3 or F133
		& audiocodechw_i2s1_duplex_slave,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S1_DUPLEX_SLAVE */
	#if WITHFPGAIF_I2S2_DUPLEX_SLAVE	// allwinner t113-s3 or F133
		& fpgacodechw_i2s2_duplex_slave,					// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_I2S2_DUPLEX_SLAVE */
	#if WITHCODEC1_I2S0_DUPLEX_MASTER	// allwinner t113-s3 or F133
		& audiocodechw_i2s0_duplex_master,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S0_DUPLEX_MASTER */
	#if WITHCODEC1_I2S1_DUPLEX_MASTER	// allwinner t113-s3 or F133
		& audiocodechw_i2s1_duplex_master,					// Интерфейс к НЧ кодеку
	#endif /* WITHCODEC1_I2S1_DUPLEX_MASTER */
	#if WITHFPGAIF_I2S2_DUPLEX_MASTER	// allwinner t113-s3 or F133
		& fpgacodechw_i2s2_duplex_master,					// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_I2S2_DUPLEX_MASTER */
	#if WITHFPGAIF_I2S0_DUPLEX_MASTER	// allwinner A64
		& fpgacodechw_i2s0_duplex_master,					// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_I2S0_DUPLEX_MASTER */
	#if WITHFPGAIF_I2S0_DUPLEX_SLAVE	// allwinner A64, T507, A733
		& fpgacodechw_i2s0_duplex_slave,					// Интерфейс к IF кодеку/FPGA
	#endif /* WITHFPGAIF_I2S0_DUPLEX_SLAVE */
	#if WITHCODEC1_WHBLOCK_DUPLEX_MASTER	// allwinner t113-s3 or F133
		& audiocodechw_AudioCodec_duplex_master,					// Интерфейс к НЧ кодеку (встроенный в процессор)
	#endif /* WITHCODEC1_WHBLOCK_DUPLEX_MASTER */
	#if WITHCODEC1_DMIC_DUPLEX_MASTER	// allwinner t113-s3 or F133
		& audiocodechw_DMIC_duplex_master,					// Интерфейс к НЧ кодеку (встроенный в процессор)
	#endif /* WITHCODEC1_DMIC_DUPLEX_MASTER */
	#if WITHCODEC2_HDMI_DUPLEX_MASTER	// allwinner A64, T507, H616
		& hdmihw_i2s1_duplex_master,					// Интерфейс к HDMI
	#endif /* WITHCODEC2_HDMI_DUPLEX_MASTER */
		//& fpgaspectrumhw_rx_sai2,			// Интерфейс к FPGA - широкополосный канал (WFM)

#else
		& fpgaiqhw_dummy,					// Интерфейс к IF кодеку/FPGA

#endif
};

void hardware_channels_initialize(void)
{
	uint_fast8_t i;
	for (i = 0; i < ARRAY_SIZE(channels); ++ i)
	{
		const codechw_t * const p = channels [i];
		//
		PRINTF(PSTR("hardware_channels_initialize: %s\n"), p->label);
		p->initialize_rx();
		p->initialize_tx();
	}
}

void hardware_channels_enable(void)
{
	uint_fast8_t i;
	for (i = 0; i < ARRAY_SIZE(channels); ++ i)
	{
		const codechw_t * const p = channels [i];
		//
		PRINTF(PSTR("hardware_channels_enable: %s\n"), p->label);
		p->initializedma_rx(p->vtbl_rx);
		p->initializedma_tx(p->vtbl_tx);
		p->enable_rx(1);
		p->enable_tx(1);
	}
}
