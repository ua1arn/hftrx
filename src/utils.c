/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"
#include "utils.h"
#include "clocks.h"
#include <machine/endian.h>

// битовые маски, соответствующие биту в байте по его номеру.
const uint_fast8_t rbvalues [8] =
{
	0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80,
};


/*
	See: http://graphics.stanford.edu/~seander/bithacks.html#ReverseByteWith32Bits

	uint_fast8_t b = v & 0xff;
	b = ((b * 0x0802LU & 0x22110LU) | (b * 0x8020LU & 0x88440LU)) * 0x10101LU >> 16;
	spi_progval8_pX(target, b);

*/

// Функция разворота младших восьми бит
uint_fast8_t revbits8(uint_fast8_t v)
{
	uint_fast8_t b = v & 0xFF;
	b = ((b * UINT32_C(0x0802) & UINT32_C(0x22110)) | (b * UINT32_C(0x8020) & UINT32_C(0x88440))) * UINT32_C(0x10101) >> 16;
	return b & 0xFF;
}

#if 0
/* Выдача байта МЛАДШИМ битом вперёд */
const unsigned char revbittable [256] =
{
	0x00, 0x80, 0x40, 0xC0, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90, 0x50, 0xD0, 0x30, 0xB0, 0x70, 0xF0,
	0x08, 0x88, 0x48, 0xC8, 0x28, 0xA8, 0x68, 0xE8, 0x18, 0x98, 0x58, 0xD8, 0x38, 0xB8, 0x78, 0xF8,
	0x04, 0x84, 0x44, 0xC4, 0x24, 0xA4, 0x64, 0xE4, 0x14, 0x94, 0x54, 0xD4, 0x34, 0xB4, 0x74, 0xF4,
	0x0C, 0x8C, 0x4C, 0xCC, 0x2C, 0xAC, 0x6C, 0xEC, 0x1C, 0x9C, 0x5C, 0xDC, 0x3C, 0xBC, 0x7C, 0xFC,
	0x02, 0x82, 0x42, 0xC2, 0x22, 0xA2, 0x62, 0xE2, 0x12, 0x92, 0x52, 0xD2, 0x32, 0xB2, 0x72, 0xF2,
	0x0A, 0x8A, 0x4A, 0xCA, 0x2A, 0xAA, 0x6A, 0xEA, 0x1A, 0x9A, 0x5A, 0xDA, 0x3A, 0xBA, 0x7A, 0xFA,
	0x06, 0x86, 0x46, 0xC6, 0x26, 0xA6, 0x66, 0xE6, 0x16, 0x96, 0x56, 0xD6, 0x36, 0xB6, 0x76, 0xF6,
	0x0E, 0x8E, 0x4E, 0xCE, 0x2E, 0xAE, 0x6E, 0xEE, 0x1E, 0x9E, 0x5E, 0xDE, 0x3E, 0xBE, 0x7E, 0xFE,
	0x01, 0x81, 0x41, 0xC1, 0x21, 0xA1, 0x61, 0xE1, 0x11, 0x91, 0x51, 0xD1, 0x31, 0xB1, 0x71, 0xF1,
	0x09, 0x89, 0x49, 0xC9, 0x29, 0xA9, 0x69, 0xE9, 0x19, 0x99, 0x59, 0xD9, 0x39, 0xB9, 0x79, 0xF9,
	0x05, 0x85, 0x45, 0xC5, 0x25, 0xA5, 0x65, 0xE5, 0x15, 0x95, 0x55, 0xD5, 0x35, 0xB5, 0x75, 0xF5,
	0x0D, 0x8D, 0x4D, 0xCD, 0x2D, 0xAD, 0x6D, 0xED, 0x1D, 0x9D, 0x5D, 0xDD, 0x3D, 0xBD, 0x7D, 0xFD,
	0x03, 0x83, 0x43, 0xC3, 0x23, 0xA3, 0x63, 0xE3, 0x13, 0x93, 0x53, 0xD3, 0x33, 0xB3, 0x73, 0xF3,
	0x0B, 0x8B, 0x4B, 0xCB, 0x2B, 0xAB, 0x6B, 0xEB, 0x1B, 0x9B, 0x5B, 0xDB, 0x3B, 0xBB, 0x7B, 0xFB,
	0x07, 0x87, 0x47, 0xC7, 0x27, 0xA7, 0x67, 0xE7, 0x17, 0x97, 0x57, 0xD7, 0x37, 0xB7, 0x77, 0xF7,
	0x0F, 0x8F, 0x4F, 0xCF, 0x2F, 0xAF, 0x6F, 0xEF, 0x1F, 0x9F, 0x5F, 0xDF, 0x3F, 0xBF, 0x7F, 0xFF,
};
#endif

unsigned long ulmin(
	unsigned long a,
	unsigned long b)
{
	return a < b ? a : b;
}

unsigned long ulmax(
	unsigned long a,
	unsigned long b)
{
	return a > b ? a : b;
}

signed long slmin(
	signed long a,
	signed long b)
{
	return a < b ? a : b;
}

signed long slmax(
	signed long a,
	signed long b)
{
	return a > b ? a : b;
}

uint_fast32_t ulmin32(uint_fast32_t a, uint_fast32_t b)
{
	return a < b ? a : b;
}

uint_fast32_t ulmax32(uint_fast32_t a, uint_fast32_t b)
{
	return a > b ? a : b;
}

uint_fast16_t ulmin16(uint_fast16_t a, uint_fast16_t b)
{
	return a < b ? a : b;
}

int_fast32_t slmin32(int_fast32_t a, int_fast32_t b)
{
	return a < b ? a : b;
}

int_fast32_t slmax32(int_fast32_t a, int_fast32_t b)
{
	return a > b ? a : b;
}

int_fast16_t slmin16(int_fast16_t a, int_fast16_t b)
{
	return a < b ? a : b;
}

int_fast16_t slmax16(int_fast16_t a, int_fast16_t b)
{
	return a > b ? a : b;
}

int_fast32_t slabs32(int_fast32_t a)
{
	return a > 0 ? a : - a;
}

uint_fast16_t ulmax16(uint_fast16_t a, uint_fast16_t b)
{
	return a > b ? a : b;
}

#ifndef   __UNALIGNED_UINT64_WRITE
  #pragma GCC diagnostic push
  #pragma GCC diagnostic ignored "-Wpacked"
  #pragma GCC diagnostic ignored "-Wattributes"
  __PACKED_STRUCT T_UINT64_WRITE { uint64_t v; };
  #pragma GCC diagnostic pop
  #define __UNALIGNED_UINT64_WRITE(addr, val)    (void)((((struct T_UINT64_WRITE *)(void *)(addr))->v) = (val))
#endif
#ifndef   __UNALIGNED_UINT64_READ
  #pragma GCC diagnostic push
  #pragma GCC diagnostic ignored "-Wpacked"
  #pragma GCC diagnostic ignored "-Wattributes"
  __PACKED_STRUCT T_UINT64_READ { uint64_t v; };
  #pragma GCC diagnostic pop
  #define __UNALIGNED_UINT64_READ(addr)          (((const struct T_UINT64_READ *)(const void *)(addr))->v)
#endif

/* получить 16-бит значение */
/* Little endian memory layout */
uint_fast16_t
USBD_peek_u16(
	const uint8_t * __RESTRICT buff
	)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	return __UNALIGNED_UINT16_READ(buff);
#else
	return
		((uint_fast16_t) buff [1] << 8) +
		((uint_fast16_t) buff [0] << 0);
#endif
}

/* получить 24-бит значение */
/* Little endian memory layout */
uint_fast32_t
USBD_peek_u24(
	const uint8_t * __RESTRICT buff
	)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	return
		((uint_fast32_t) buff [2] << 16) +
		__UNALIGNED_UINT16_READ(buff);
#else
	return
		((uint_fast32_t) buff [2] << 16) +
		((uint_fast32_t) buff [1] << 8) +
		((uint_fast32_t) buff [0] << 0);
#endif
}

/* получить 32-бит значение */
/* Little endian memory layout */
uint_fast32_t
USBD_peek_u32(
	const uint8_t * __RESTRICT buff
	)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	return __UNALIGNED_UINT32_READ(buff);
#else
	return
		((uint_fast32_t) buff [3] << 24) +
		((uint_fast32_t) buff [2] << 16) +
		((uint_fast32_t) buff [1] << 8) +
		((uint_fast32_t) buff [0] << 0);
#endif
}

/* записать в буфер для ответа 32-бит значение */
/* Little endian memory layout */
unsigned USBD_poke_u32(uint8_t * __RESTRICT buff, uint_fast32_t v)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT32_WRITE(buff, v);
#else
	buff [0] = LO_BYTE(v);
	buff [1] = HI_BYTE(v);
	buff [2] = HI_24BY(v);
	buff [3] = HI_32BY(v);
#endif

	return 4;
}

/* Little endian memory layout */
unsigned USBD_poke_u64(uint8_t * __RESTRICT buff, uint_fast64_t v)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT64_WRITE(buff, v);
#else
	buff [0] = (uint8_t) (v >> 0);
	buff [1] = (uint8_t) (v >> 8);
	buff [2] = (uint8_t) (v >> 16);
	buff [3] = (uint8_t) (v >> 24);
	buff [4] = (uint8_t) (v >> 32);
	buff [5] = (uint8_t) (v >> 40);
	buff [6] = (uint8_t) (v >> 48);
	buff [7] = (uint8_t) (v >> 56);
#endif

	return 8;
}

/* получить 64-бит значение */
/* Little endian memory layout */
uint_fast64_t
USBD_peek_u64(
	const uint8_t * __RESTRICT buff
	)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	return __UNALIGNED_UINT64_READ(buff);
#else
	return
		((uint_fast64_t) buff [3] << 56) +
		((uint_fast64_t) buff [3] << 48) +
		((uint_fast64_t) buff [3] << 40) +
		((uint_fast64_t) buff [3] << 32) +
		((uint_fast64_t) buff [3] << 24) +
		((uint_fast64_t) buff [2] << 16) +
		((uint_fast64_t) buff [1] << 8) +
		((uint_fast64_t) buff [0] << 0);
#endif
}

/* получить 32-бит значение */
/* Little endian memory layout */
float
USBD_peek_IEEE_FLOAT(
	const uint8_t * __RESTRICT buff
	)
{
	union
	{
		float f;
		int8_t b [sizeof (float)];
		int32_t i;
	} v;

#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	v.i = __UNALIGNED_UINT32_READ(buff);
#else
//#error Write code
	v.b [0] = buff [0];
	v.b [1] = buff [1];
	v.b [2] = buff [2];
	v.b [3] = buff [3];
#endif

	return v.f;
}

/* записать в буфер для ответа 32-бит значение */
/* Little endian memory layout */
unsigned USBD_poke_IEEE_FLOAT(uint8_t * __RESTRICT buff, float f)
{
	union
	{
		float f;
		int8_t b [sizeof (float)];
		int32_t i;
	} v;

	v.f = f;
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT32_WRITE(buff, v.i);
#else
//#error Write code
	buff [0] = v.b [0];
	buff [1] = v.b [1];
	buff [2] = v.b [2];
	buff [3] = v.b [3];
#endif

	return 4;
}

/* получить 16-бит значение */
/* Big endian memory layout */
uint_fast16_t
USBD_peek_u16_BE(
	const uint8_t * __RESTRICT buff
	)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	return 0xFFFF & (__REV16(__UNALIGNED_UINT16_READ(buff)));
#else
	return
		((uint_fast32_t) buff [0] << 8) +
		((uint_fast32_t) buff [1] << 0);
#endif
}

/* получить 32-бит значение */
/* Big endian memory layout */
uint_fast32_t
USBD_peek_u32_BE(
	const uint8_t * __RESTRICT buff
	)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	return __REV(__UNALIGNED_UINT32_READ(buff));
#else
	return
		((uint_fast32_t) buff [0] << 24) +
		((uint_fast32_t) buff [1] << 16) +
		((uint_fast32_t) buff [2] << 8) +
		((uint_fast32_t) buff [3] << 0);
#endif
}

/* получить 64-бит значение */
/* Big endian memory layout */
uint_fast64_t
USBD_peek_u64_BE(
	const uint8_t * __RESTRICT buff
	)
{
	return
		((uint_fast64_t) buff [0] << 56) +
		((uint_fast64_t) buff [1] << 48) +
		((uint_fast64_t) buff [2] << 40) +
		((uint_fast64_t) buff [3] << 32) +
		((uint_fast64_t) buff [4] << 24) +
		((uint_fast64_t) buff [5] << 16) +
		((uint_fast64_t) buff [6] << 8) +
		((uint_fast64_t) buff [7] << 0);
}

/* записать в буфер для ответа 32-бит значение */
/* Big endian memory layout */
unsigned USBD_poke_u32_BE(uint8_t * __RESTRICT buff, uint_fast32_t v)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT32_WRITE(buff, __REV(v));
#else
	buff [3] = LO_BYTE(v);
	buff [2] = HI_BYTE(v);
	buff [1] = HI_24BY(v);
	buff [0] = HI_32BY(v);
#endif

	return 4;
}

/* записать в буфер для ответа 64-бит значение */
/* Big endian memory layout */
unsigned USBD_poke_u64_BE(uint8_t * __RESTRICT buff, uint_fast64_t v)
{
	buff [0] = (v >> 56) & 0xFF;
	buff [1] = (v >> 48) & 0xFF;
	buff [2] = (v >> 40) & 0xFF;
	buff [3] = (v >> 32) & 0xFF;
	buff [4] = (v >> 24) & 0xFF;
	buff [5] = (v >> 16) & 0xFF;
	buff [6] = (v >> 8) & 0xFF;
	buff [7] = (v >> 0) & 0xFF;

	return 8;
}

/* записать в буфер для ответа 24-бит значение */
/* Little endian memory layout */
unsigned USBD_poke_u24(uint8_t * __RESTRICT buff, uint_fast32_t v)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT16_WRITE(buff, v);
	buff [2] = HI_24BY(v);
#else
	buff [0] = LO_BYTE(v);
	buff [1] = HI_BYTE(v);
	buff [2] = HI_24BY(v);
#endif

	return 3;
}

/* записать в буфер для ответа 16-бит значение */
/* Little endian memory layout */
unsigned USBD_poke_u16(uint8_t * __RESTRICT buff, uint_fast16_t v)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT16_WRITE(buff, v);
#else
	buff [0] = LO_BYTE(v);
	buff [1] = HI_BYTE(v);
#endif

	return 2;
}

/* записать в буфер для ответа 16-бит значение */
/* Big endian memory layout */
unsigned USBD_poke_u16_BE(uint8_t * __RESTRICT buff, uint_fast16_t v)
{
#if (_BYTE_ORDER == _LITTLE_ENDIAN)
	__UNALIGNED_UINT16_WRITE(buff, __REV16(v));
#else
	buff [1] = LO_BYTE(v);
	buff [0] = HI_BYTE(v);
#endif

	return 2;
}

/* записать в буфер для ответа 8-бит значение */
unsigned USBD_poke_u8(uint8_t * __RESTRICT buff, uint_fast8_t v)
{
	buff [0] = v;

	return 1;
}

//////////////////////////////////////
/// uint8_t Queue support
///

#include <string.h>
#include <stdint.h>

/*
 * Записывает до len байт из src в очередь.
 * Возвращает количество реально записанных байт (0, если очередь полна).
 */
unsigned uint8_queue_put_burst(u8queue_t * __RESTRICT q, const uint8_t * __RESTRICT src, unsigned len)
{
    const unsigned sz = q->size;
    const unsigned qpt = __atomic_load_n(&q->qp, __ATOMIC_RELAXED);
    const unsigned qgt = __atomic_load_n(&q->qg, __ATOMIC_ACQUIRE);
    unsigned free_space;
    unsigned to_write;
    unsigned first_chunk;
    unsigned next_qp;

    if (len == 0u || sz <= 1u)
    {
        return 0u;
    }

    /* Вычисляем количество свободных ячеек (одна ячейка всегда остается пустой) */
    if (qpt >= qgt)
    {
        free_space = (sz - 1u) - (qpt - qgt);
    }
    else
    {
        free_space = (qgt - qpt) - 1u;
    }

    if (free_space == 0u)
    {
        return 0u;
    }

    to_write = (len < free_space) ? len : free_space;

    /* Проверяем, умещается ли блок до физического конца массива */
    first_chunk = sz - qpt;
    if (to_write <= first_chunk)
    {
        memcpy(&q->buffer[qpt], src, to_write);
        next_qp = qpt + to_write;
        if (next_qp == sz)
        {
            next_qp = 0u;
        }
    }
    else
    {
        /* Блок делится на две части: до конца буфера и с начала буфера */
        memcpy(&q->buffer[qpt], src, first_chunk);
        memcpy(&q->buffer[0], src + first_chunk, to_write - first_chunk);
        next_qp = to_write - first_chunk;
    }

    /* Один барьер release на весь скопированный блок */
    __atomic_store_n(&q->qp, next_qp, __ATOMIC_RELEASE);

    return to_write;
}

/*
 * Читает до len байт из очереди в dst.
 * Возвращает количество реально прочитанных байт (0, если очередь пуста).
 */
unsigned uint8_queue_get_burst(u8queue_t * __RESTRICT q, uint8_t * __RESTRICT dst, unsigned len)
{
    const unsigned sz = q->size;
    const unsigned qgt = __atomic_load_n(&q->qg, __ATOMIC_RELAXED);
    const unsigned qpt = __atomic_load_n(&q->qp, __ATOMIC_ACQUIRE);
    unsigned avail;
    unsigned to_read;
    unsigned first_chunk;
    unsigned next_qg;

    if (len == 0u || sz <= 1u)
    {
        return 0u;
    }

    /* Вычисляем количество доступных для чтения байт */
    if (qpt >= qgt)
    {
        avail = qpt - qgt;
    }
    else
    {
        avail = (sz - qgt) + qpt;
    }

    if (avail == 0u)
    {
        return 0u;
    }

    to_read = (len < avail) ? len : avail;

    /* Проверяем, переходит ли чтение через конец буфера */
    first_chunk = sz - qgt;
    if (to_read <= first_chunk)
    {
        memcpy(dst, &q->buffer[qgt], to_read);
        next_qg = qgt + to_read;
        if (next_qg == sz)
        {
            next_qg = 0u;
        }
    }
    else
    {
        /* Чтение в два приема: хвост буфера и начало буфера */
        memcpy(dst, &q->buffer[qgt], first_chunk);
        memcpy(dst + first_chunk, &q->buffer[0], to_read - first_chunk);
        next_qg = to_read - first_chunk;
    }

    /* Один барьер release после завершения копирования всего блока */
    __atomic_store_n(&q->qg, next_qg, __ATOMIC_RELEASE);

    return to_read;
}
void uint8_queue_init(u8queue_t * __RESTRICT q, uint8_t * buff, unsigned sz)
{
    q->size = sz;
    q->buffer = buff;
    __atomic_store_n(&q->qp, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&q->qg, 0, __ATOMIC_RELEASE);
}

uint_fast8_t uint8_queue_put(u8queue_t * __RESTRICT q, uint_fast8_t c)
{
    const unsigned qpt = __atomic_load_n(&q->qp, __ATOMIC_RELAXED);
    const unsigned next = (qpt + 1u) % q->size;

    /* Acquire гарантирует, что чтение чужого qg упорядочено перед записью новых данных */
    if (next != __atomic_load_n(&q->qg, __ATOMIC_ACQUIRE))
    {
        q->buffer[qpt] = (uint8_t) c;

        /* Release гарантирует, что запись байта в кэш завершится ДО публикации нового qp */
        __atomic_store_n(&q->qp, next, __ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}

uint_fast8_t uint8_queue_get(u8queue_t * __RESTRICT q, uint_fast8_t * pc)
{
    const unsigned qgt = __atomic_load_n(&q->qg, __ATOMIC_RELAXED);

    /* Acquire гарантирует, что чтение из buffer произойдет ПОСЛЕ получения нового qp */
    if (__atomic_load_n(&q->qp, __ATOMIC_ACQUIRE) != qgt)
    {
        *pc = q->buffer[qgt];

        /* Release гарантирует, что чтение из buffer завершится ДО освобождения ячейки через qg */
        __atomic_store_n(&q->qg, (qgt + 1u) % q->size, __ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}

uint_fast8_t uint8_queue_empty(const u8queue_t * q)
{
    return __atomic_load_n(&q->qp, __ATOMIC_ACQUIRE) ==
           __atomic_load_n(&q->qg, __ATOMIC_ACQUIRE);
}

//////////////////////////////////////
/// uint16_t Queue support
///

void uint16_queue_init(u16queue_t * __RESTRICT q, uint16_t * buff, unsigned sz)
{
    q->size = sz;
    q->buffer = buff;
    __atomic_store_n(&q->qp, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&q->qg, 0u, __ATOMIC_RELEASE);
}

uint_fast8_t uint16_queue_put(u16queue_t * __RESTRICT q, uint_fast16_t c)
{
    const unsigned qpt = __atomic_load_n(&q->qp, __ATOMIC_RELAXED);
    const unsigned next = (qpt + 1u) % q->size;

    if (next != __atomic_load_n(&q->qg, __ATOMIC_ACQUIRE))
    {
        q->buffer[qpt] = (uint16_t) c;
        __atomic_store_n(&q->qp, next, __ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}

uint_fast8_t uint16_queue_get(u16queue_t * __RESTRICT q, uint_fast16_t * pc)
{
    const unsigned qgt = __atomic_load_n(&q->qg, __ATOMIC_RELAXED);

    if (__atomic_load_n(&q->qp, __ATOMIC_ACQUIRE) != qgt)
    {
        *pc = q->buffer[qgt];
        __atomic_store_n(&q->qg, (qgt + 1u) % q->size, __ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}

/*
 * Записывает до count элементов uint16_t из src в очередь.
 * Возвращает количество реально записанных элементов (0, если очередь полна).
 */
unsigned uint16_queue_put_burst(u16queue_t * __RESTRICT q, const uint16_t * __RESTRICT src, unsigned count)
{
    const unsigned sz = q->size;
    const unsigned qpt = __atomic_load_n(&q->qp, __ATOMIC_RELAXED);
    const unsigned qgt = __atomic_load_n(&q->qg, __ATOMIC_ACQUIRE);
    unsigned free_space;
    unsigned to_write;
    unsigned first_chunk;
    unsigned next_qp;

    if (count == 0u || sz <= 1u)
    {
        return 0u;
    }

    if (qpt >= qgt)
    {
        free_space = (sz - 1u) - (qpt - qgt);
    }
    else
    {
        free_space = (qgt - qpt) - 1u;
    }

    if (free_space == 0u)
    {
        return 0u;
    }

    to_write = (count < free_space) ? count : free_space;
    first_chunk = sz - qpt;

    if (to_write <= first_chunk)
    {
        memcpy(&q->buffer[qpt], src, to_write * sizeof(uint16_t));
        next_qp = qpt + to_write;
        if (next_qp == sz)
        {
            next_qp = 0u;
        }
    }
    else
    {
        memcpy(&q->buffer[qpt], src, first_chunk * sizeof(uint16_t));
        memcpy(&q->buffer[0], src + first_chunk, (to_write - first_chunk) * sizeof(uint16_t));
        next_qp = to_write - first_chunk;
    }

    __atomic_store_n(&q->qp, next_qp, __ATOMIC_RELEASE);

    return to_write;
}

/*
 * Читает до count элементов uint16_t из очереди в dst.
 * Возвращает количество реально прочитанных элементов (0, если очередь пуста).
 */
unsigned uint16_queue_get_burst(u16queue_t * __RESTRICT q, uint16_t * __RESTRICT dst, unsigned count)
{
    const unsigned sz = q->size;
    const unsigned qgt = __atomic_load_n(&q->qg, __ATOMIC_RELAXED);
    const unsigned qpt = __atomic_load_n(&q->qp, __ATOMIC_ACQUIRE);
    unsigned avail;
    unsigned to_read;
    unsigned first_chunk;
    unsigned next_qg;

    if (count == 0u || sz <= 1u)
    {
        return 0u;
    }

    if (qpt >= qgt)
    {
        avail = qpt - qgt;
    }
    else
    {
        avail = (sz - qgt) + qpt;
    }

    if (avail == 0u)
    {
        return 0u;
    }

    to_read = (count < avail) ? count : avail;
    first_chunk = sz - qgt;

    if (to_read <= first_chunk)
    {
        memcpy(dst, &q->buffer[qgt], to_read * sizeof(uint16_t));
        next_qg = qgt + to_read;
        if (next_qg == sz)
        {
            next_qg = 0u;
        }
    }
    else
    {
        memcpy(dst, &q->buffer[qgt], first_chunk * sizeof(uint16_t));
        memcpy(dst + first_chunk, &q->buffer[0], (to_read - first_chunk) * sizeof(uint16_t));
        next_qg = to_read - first_chunk;
    }

    __atomic_store_n(&q->qg, next_qg, __ATOMIC_RELEASE);

    return to_read;
}

uint_fast8_t uint16_queue_empty(const u16queue_t * q)
{
    return __atomic_load_n(&q->qp, __ATOMIC_ACQUIRE) ==
           __atomic_load_n(&q->qg, __ATOMIC_ACQUIRE);
}



#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshift-count-overflow"

uint_fast32_t ptr_hi32(uintptr_t v)
{
	if (sizeof v == sizeof (uint32_t))
		return 0;
	return (uint32_t) (v >> 32);
}

uint_fast32_t ptr_lo32(uintptr_t v)
{
	return (uint32_t) v;
}

#pragma GCC diagnostic pop

/* Для обнуления регистров периферии не очень
 * подходит системный memset - иногда может группировать обращения к соседним ячейкам
*/
void memset32(volatile void * d, uint32_t v, unsigned sz)
{
	uint32_t volatile * dst = (uint32_t volatile *) d;
	while (sz > 4)
	{
		* dst ++ = v;
		sz -= 4;
	}
}

void memcpy32(volatile void * d, const void * s, unsigned sz)
{
	uint32_t volatile * dst = (uint32_t volatile *) d;
	uint32_t * src = (uint32_t *) s;
	while (sz > 4)
	{
		* dst ++ = * src ++;
		sz -= 4;
	}
}

int_fast32_t iabs32(int_fast32_t v)
{
	return v > 0 ? v : - v;
}

int iabs(int v)
{
	return v > 0 ? v : - v;
}

void fill32(uintptr_t addr, const uint32_t * data, unsigned count)
{
	while (count --)
	{
		if (* data != * (volatile uint32_t *) addr)
		{
			* (volatile uint32_t *) addr = * data;
		}
		++ data;
		addr += 4;
	}
}

void fill32delay(uintptr_t addr, const uint32_t * data, unsigned count)
{
	while (count --)
	{
		if (* data != * (volatile uint32_t *) addr)
		{
			* (volatile uint32_t *) addr = * data;
			local_delay_us(20 * 1000);
		}
		++ data;
		addr += 4;
	}
}



uint_fast16_t normalize(
	uint_fast16_t raw,
	uint_fast16_t rawmin,	// включает интервал входного raw
	uint_fast16_t rawmax,	// включает интервал входного raw
	uint_fast16_t range		// включает максимальное выходное значение
	)
{
	if (rawmin < rawmax)
	{
		// Normal direction
		const uint_fast16_t distance = rawmax - rawmin + 1;
		if (raw < rawmin)
			return 0;
		const uint_fast16_t rawoffset = raw - rawmin;
		if (rawoffset > distance)
			return range;
		return (uint_fast32_t) rawoffset * range / distance;
	}
	else
	{
		// reverse direction
		const uint_fast16_t distance = rawmin - rawmax + 1;	//
		if (raw >= rawmin)
			return 0;
		const uint_fast16_t rawoffset = rawmin - raw;
		if (rawoffset > distance)
			return range;
		return (uint_fast32_t) rawoffset * range / distance;
	}
}

uint_fast16_t normalize3(
	uint_fast16_t raw,
	uint_fast16_t rawmin,
	uint_fast16_t rawmid,
	uint_fast16_t rawmax,
	uint_fast16_t range1,
	uint_fast16_t range2
	)
{
	if (raw < rawmid)
		return normalize(raw, rawmin, rawmid, range1);
	else
		return normalize(raw - rawmid, 0, rawmax - rawmid, range2 - range1) + range1;
}


int_fast32_t approximate(
	const int32_t * points,		// массив позиций входных значений
	const int32_t * angles,		// массив позицый выходных значений
	unsigned n,					// размерность массивов
	int_fast16_t v				// значение для анализа
	)
{
	unsigned i;
	if (n < 2)
		return 0;
	for (i = 0; i < (n - 1); ++ i)
	{
		const int_fast32_t left = points [i];
		const int_fast32_t right = points [i + 1];
		const int_fast32_t minimal = angles [i];
		const int_fast32_t maximal = angles [i + 1];
		ASSERT(left < right);
		ASSERT(minimal < maximal);
		if (v < left)
			return minimal;
		if (v > right)
			continue;
		const int_fast32_t offset = v - left;
		const int_fast32_t range = right - left + 1;	// диапазон входных значение на данном участке
		const int_fast32_t delta = maximal - minimal + 1;	// диапазон выходных значение на данном участке
		return (int_fast64_t) offset * delta / range + minimal;
	}
	return angles [n - 1];	// при выходе за максимальное значение - уприраемся в правое значение
}
