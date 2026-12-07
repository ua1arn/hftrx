/*
 * musb.c
 *
 *  Created on: Dec 6, 2026
 *      Author: Gena
 */

#include "hardware.h"
#include "src/usb/usbch9.h"
#include "formats.h"
#include "buffers.h"
#include "clocks.h"
#include "usbd_def.h"
#include "musb_ll_if.h"

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#if 0
/* Побайтовый доступ к USB_GCS (0x040), чтобы не затереть соседние поля */
#define MUSB_POWER      (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 0)))
#define MUSB_DEVCTL     (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 1)))
#define MUSB_EPINDEX    (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 2)))
#define MUSB_VEND0      (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 3)))

/* Для EP0 (когда MUSB_EPINDEX == 0) регистр USB_TXCSRHI (0x082) является CSR0 */
#define MUSB_CSR0       (WITHUSBHW_DEVICE->USB_TXCSRHI)

/* Биты регистра CSR0 в режиме Peripheral (Device) */
#define CSR0_RXPKTRDY           (1U << 0)
#define CSR0_TXPKTRDY           (1U << 1)
#define CSR0_SENTSTALL          (1U << 2)
#define CSR0_DATAEND            (1U << 3)
#define CSR0_SETUPEND           (1U << 4)
#define CSR0_SENDSTALL          (1U << 5)
#define CSR0_SERVICED_RXPKTRDY  (1U << 6)
#define CSR0_SERVICED_SETUPEND  (1U << 7)

#
/* Биты POWER */
#define POWER_SUSPENDM      (1U << 0)
#define POWER_SUSPEND       (1U << 1)
#define POWER_RESUME        (1U << 2)
#define POWER_RESET         (1U << 3)
#define POWER_HSMODE        (1U << 4)
#define POWER_HSENAB        (1U << 5)
#define POWER_SOFTCONN      (1U << 6)
#define POWER_ISOUPDATE     (1U << 7)

/* Биты шинных прерываний USB_INTUSB / USB_INTUSBE (0x04C / 0x050) */
#define INTUSB_SUSPEND      (1U << 0)
#define INTUSB_RESUME       (1U << 1)
#define INTUSB_RESET        (1U << 2)
#define INTUSB_SOF          (1U << 3)
#define INTUSB_CONN         (1U << 4)
#define INTUSB_DISCON       (1U << 5)
#define INTUSB_SESSREQ      (1U << 6)
#define INTUSB_VBUSERROR    (1U << 7)

/* Биты TXCSR (USB_TXCSRHI при EPINDEX > 0) */
#define TXCSR_TXPKTRDY      (1U << 0)
#define TXCSR_FIFONOTEMPTY  (1U << 1)
#define TXCSR_UNDERRUN      (1U << 2)
#define TXCSR_FLUSHFIFO     (1U << 3)
#define TXCSR_SENDSTALL     (1U << 4)
#define TXCSR_SENTSTALL     (1U << 5)
#define TXCSR_CLRDATATOG    (1U << 6)
#define TXCSR_DMAREQENAB    (1U << 12)
#define TXCSR_MODE          (1U << 13)   // 1 = TX endpoint, 0 = RX endpoint (если общий FIFO)
#define TXCSR_ISO           (1U << 14)
#define TXCSR_AUTOSET       (1U << 15)

/* Биты RXCSR (USB_RXCSRHI при EPINDEX > 0) */
#define RXCSR_RXPKTRDY      (1U << 0)
#define RXCSR_FIFOFULL      (1U << 1)
#define RXCSR_OVERRUN       (1U << 2)
#define RXCSR_DATAERROR     (1U << 3)
#define RXCSR_FLUSHFIFO     (1U << 4)
#define RXCSR_SENDSTALL     (1U << 5)
#define RXCSR_SENTSTALL     (1U << 6)
#define RXCSR_CLRDATATOG    (1U << 7)
#define RXCSR_DMAREQENAB    (1U << 13)
#define RXCSR_DISNYET       (1U << 12)
#define RXCSR_ISO           (1U << 14)
#define RXCSR_AUTOCLEAR     (1U << 15)

/* Конфигурация FIFO (USB_TXFIFO / USB_RXFIFO, Offset 0x090 / 0x094) */
/* Формат: [28:16] = адрес в блоках по 8 байт; [4] = DPB (Double Packet Buffer); [3:0] = Size (2^(N+3)) */
#define FIFO_SZ_8           0U
#define FIFO_SZ_16          1U
#define FIFO_SZ_32          2U
#define FIFO_SZ_64          3U
#define FIFO_SZ_128         4U
#define FIFO_SZ_256         5U
#define FIFO_SZ_512         6U
#define FIFO_SZ_1024        7U

#define EP0_MAX_PACKET_SIZE     64U

/* Состояния конечного автомата EP0 */
typedef enum {
    EP0_STATE_IDLE = 0,     // Ожидание SETUP пакета
    EP0_STATE_TX,           // Передача данных хосту (DATA IN)
    EP0_STATE_RX,           // Прием данных от хоста (DATA OUT)
    EP0_STATE_STATUS        // Ожидание завершения фазы статуса (после SET_ADDRESS и т.п.)
} ep0_state_t;

typedef struct __attribute__((packed)) {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} usb_setup_t;

/* Коллбэк, вызываемый после приёма всех байт в стадии DATA OUT (до отправки IN ZLP) */
typedef void (*ep0_rx_done_cb_t)(uint8_t *buf, uint16_t len);

static inline bool ep0_start_tx(const usb_setup_t *setup, const void *data, uint16_t len);
static inline bool ep0_start_rx(const usb_setup_t *setup, void *buf, uint16_t max_len, ep0_rx_done_cb_t cb);

/* Буфер для коротких ответов (например, GET_STATUS = 2 байта) */
static uint8_t ep0_ctrl_buf[8];
static uint8_t current_config = 0;
static uint8_t alt_settings [INTERFACE_count]; // 0 = APPLICATION, 1 = BOOTLOADER

static void alt_settings_reset(void) {
	//TP();
	memset(alt_settings, 0, sizeof alt_settings);
}

static uint32_t make_fifo_cfg(uint32_t addr_bytes, uint32_t sz_code, uint32_t double_buf) {
	return  ((((uint32_t)(addr_bytes) >> 3) << 16) |
			((double_buf) ? (1U << 4) : 0U) |
			((sz_code) & 0x0FU));

}

static void usb_select_ep(uint8_t ep_num)
{
	MUSB_EPINDEX = ep_num;
	while (MUSB_EPINDEX != ep_num)
		;
	return;
	ASSERT(ep_num >= 0 && ep_num <= 15);
	WITHUSBHW_DEVICE->USB_GCS = (WITHUSBHW_DEVICE->USB_GCS & ~ (UINT32_C(0x0F) << 16)) |
			ep_num * (UINT32_C(1) << 16) | // EPIND
		0;
	local_wait32mask(& WITHUSBHW_DEVICE->USB_GCS, (UINT32_C(0x0F) << 16), ep_num * (UINT32_C(1) << 16), LOCAL_WAITINFINITY);
//	while ((((WITHUSBHW_DEVICE->USB_GCS >> 16)) & 0x0F) != ep_ind)
//		;
}

static uint8_t usb_get_ep(void)
{
	return MUSB_EPINDEX & 0x0F;
	return (WITHUSBHW_DEVICE->USB_GCS >> 16) & 0x0F;
}

/* Настройка одной TX (IN) конечной точки */
void usb_ep_in_open(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso) {
    usb_select_ep(ep_num);

    WITHUSBHW_DEVICE->USB_TXMAXP = max_pkt_size;
    WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code, false);

    /* Обязательно 8-битная запись в старший байт TXCSRH (offset 0x083) для установки бита MODE (0x20)! */
    volatile uint8_t *txcsrh = (volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_TXCSRHI + 1);
    *txcsrh = 0x20U | (is_iso ? 0x40U : 0x00U);

    uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO | (is_iso ? TXCSR_ISO : 0U);
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;

    WITHUSBHW_DEVICE->USB_EPINTE |= (1U << ep_num);
    WITHUSBHW_DEVICE->USB_EPINTF  = (1U << ep_num);
}

/* Настройка одной RX (OUT) конечной точки */
void usb_ep_out_open(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso) {
    usb_select_ep(ep_num);

    WITHUSBHW_DEVICE->USB_RXMAXP = max_pkt_size;
    WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(fifo_addr_bytes, fifo_sz_code, false);

    /* НЕ сбрасываем TXCSR_MODE! Если этот ep_num также открыт как TX (например, EP2 IN/OUT),
       сброс TXCSR_MODE переведёт общий контроллер точки в режим только приёма и заблокирует TX! */

    uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO;
    if (is_iso) {
        csr |= RXCSR_ISO;
    }
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

    /* Разрешаем RX прерывание для ep_num (старшие 16 бит USB_EPINTE) */
    WITHUSBHW_DEVICE->USB_EPINTE |= (1U << (ep_num + 16));
    WITHUSBHW_DEVICE->USB_EPINTF  = (1U << (ep_num + 16));
}

static uint32_t aw_log2(uint32_t x)
{
	uint32_t input;
	uint32_t val;

 	input = x;
 	val = 0;
 	while (input>1)
 	{
		input = input >> 1;
		val++;
 	}

 	return (x > (UINT32_C(1) << val)) + val;
}

static uint16_t fifobaseinc(uint16_t fifo_addr, uint16_t maxpktsz)
{
	const uint32_t GRANULATION = 8;	/* адреса и размеры при задании параметров FIFO кратны 8 байт */
	const uint32_t fifosize = GRANULATION << aw_log2((maxpktsz + (GRANULATION - 1)) / GRANULATION);
	enum { is_dpb = 0 };
	fifo_addr += (!! is_dpb + 1) * fifosize;	/* двойной размер после округления - double buffer уже учтено */
	return fifo_addr;
}

static ep0_state_t   ep0_state = EP0_STATE_IDLE;
static const uint8_t *ep0_tx_ptr = NULL;
static uint8_t       *ep0_rx_ptr = NULL;
static uint16_t      ep0_xfer_len = 0;
static uint8_t       pending_dev_addr = 0; // Адрес применяется ПОСЛЕ Status Stage!
static int 				connect_hs = 0;

static ep0_rx_done_cb_t ep0_rx_done_cb = NULL;
static uint16_t         ep0_rx_total   = 0;

/* Инициация приёма данных от хоста на EP0 (стадия DATA OUT) */
static inline bool ep0_start_rx(const usb_setup_t *setup, void *buf, uint16_t max_len, ep0_rx_done_cb_t cb) {
    if (setup->wLength > max_len) {
        return false; // Хост пытается прислать больше, чем вмещает наш буфер -> вернём STALL
    }
    ep0_rx_ptr     = (uint8_t *)buf;
    ep0_xfer_len   = setup->wLength;
    ep0_rx_total   = setup->wLength;
    ep0_rx_done_cb = cb;
    return true;
}

/* Инициация передачи ответа на EP0 (с учетом запрошенного хостом setup->wLength) */
static inline bool ep0_start_tx(const usb_setup_t *setup, const void *data, uint16_t len) {
//	if (data == NULL || len == 0)
//		return false;
    ep0_tx_ptr   = (const uint8_t *)data;
    ep0_xfer_len = ulmin16(setup->wLength, len);
    return true;
}

/* Универсальное чтение из FIFO конечной точки ep_num (поддержка невыровненного буфера) */
static void usb_fifo_read(uint8_t ep_num, void *buf, uint16_t len) {
    uint8_t *dst = (uint8_t *)buf;
    volatile uint32_t *const fifo  = &WITHUSBHW_DEVICE->USB_EPFIFO[ep_num];
    volatile uint8_t  *const fifo8 = (volatile uint8_t *)fifo;

    while (len >= 4) {
        uint32_t word = *fifo;
        dst[0] = (uint8_t)(word >> 0);
        dst[1] = (uint8_t)(word >> 8);
        dst[2] = (uint8_t)(word >> 16);
        dst[3] = (uint8_t)(word >> 24);
        dst += 4;
        len -= 4;
    }
    while (len > 0) {
        *dst++ = *fifo8;
        --len;
    }
}

/* Универсальная запись в FIFO конечной точки ep_num (поддержка невыровненного буфера) */
static void usb_fifo_write(uint8_t ep_num, const void *buf, uint16_t len) {
    const uint8_t *src = (const uint8_t *)buf;
    volatile uint32_t *const fifo  = &WITHUSBHW_DEVICE->USB_EPFIFO[ep_num];
    volatile uint8_t  *const fifo8 = (volatile uint8_t *)fifo;

    while (len >= 4) {
        *fifo = (uint32_t)src[0]
              | ((uint32_t)src[1] << 8)
              | ((uint32_t)src[2] << 16)
              | ((uint32_t)src[3] << 24);
        src += 4;
        len -= 4;
    }
    while (len > 0) {
        *fifo8 = *src++;
        --len;
    }
}

/* Отправка очередной порции данных в фазе DATA IN */
static void ep0_continue_tx(void) {
    uint16_t chunk = (ep0_xfer_len > EP0_MAX_PACKET_SIZE) ? EP0_MAX_PACKET_SIZE : ep0_xfer_len;

    if (chunk > 0) {
    	usb_fifo_write(0, ep0_tx_ptr, chunk);
        ep0_tx_ptr   += chunk;
        ep0_xfer_len -= chunk;
    }

    /* Если отправлен неполный пакет (< 64 байт) или данных больше не осталось — это конец DATA IN */
    if (chunk < EP0_MAX_PACKET_SIZE) {
        ep0_state = EP0_STATE_STATUS;
        MUSB_CSR0 = CSR0_TXPKTRDY | CSR0_DATAEND;
    } else {
        /* Ровно 64 байта, возможно потребуется ZLP на следующем шаге */
        MUSB_CSR0 = CSR0_TXPKTRDY;
    }
}

#define MUSB_MAX_EPS 8 // EP0 + EP1..EP5

typedef void (*usb_bulk_tx_cb_t)(uint8_t ep_num, uint32_t sent_len, void * ctx);
typedef void (*usb_bulk_rx_cb_t)(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void * ctx);

typedef struct {
    const uint8_t   *ptr;
    uint32_t         rem_len;
    uint32_t         total_len;
    uint16_t         mps;          // MaxPacketSize (512 для HS, 64 для FS)
    bool             need_zlp;     // Нужно ли отправить ZLP в конце
    volatile bool    busy;
    usb_bulk_tx_cb_t done_cb;
    void 			* done_ctx;
} bulk_tx_state_t;

typedef struct {
    uint8_t         *buf;
    uint32_t         max_len;
    uint32_t         received;
    uint16_t         mps;
    volatile bool    busy;
    usb_bulk_rx_cb_t done_cb;
    void 			* done_ctx;
} bulk_rx_state_t;

static bulk_tx_state_t bulk_tx[MUSB_MAX_EPS];
static bulk_rx_state_t bulk_rx[MUSB_MAX_EPS];

#define USBD_EP_TYPE_CTRL                               0x00U
#define USBD_EP_TYPE_ISOC                               0x01U
#define USBD_EP_TYPE_BULK                               0x02U
#define USBD_EP_TYPE_INTR                               0x03U

/* Храним тип каждой открытой конечной точки */
static uint8_t ep_tx_type[MUSB_MAX_EPS];
static uint8_t ep_rx_type[MUSB_MAX_EPS];

void on_usb_ep_in_complete(uint8_t ep_num) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS) return;
    bulk_tx_state_t *tx = &bulk_tx[ep_num];

    if (!tx->busy) return;

    usb_select_ep(ep_num);

    /* 1. Если ещё остались данные — грузим следующий пакет */
    if (tx->rem_len > 0) {
        uint16_t chunk = (tx->rem_len > tx->mps) ? tx->mps : (uint16_t)tx->rem_len;
        usb_fifo_write(ep_num, tx->ptr, chunk);
        tx->ptr     += chunk;
        tx->rem_len -= chunk;

        uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
        csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
        csr |= TXCSR_TXPKTRDY;
        WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
        return;
    }

    /* 2. Если все данные ушли, но длина была кратна MPS — отправляем ZLP */
    if (tx->need_zlp) {
        tx->need_zlp = false;
        uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
        csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
        csr |= TXCSR_TXPKTRDY;
        WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
        return;
    }

    /* 3. Передача полностью завершена */
    tx->busy = false;
    if (tx->done_cb != NULL) {
        tx->done_cb(ep_num, tx->total_len, tx->done_ctx);
    }
}

void on_usb_ep_out_ready(uint8_t ep_num) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS) return;
    bulk_rx_state_t *rx = &bulk_rx[ep_num];

    /* Если приложение ещё не предоставило приёмный буфер — НЕ сбрасываем RXPKTRDY!
       Аппаратура MUSB будет автоматически отвечать хосту NAK (Flow Control), пока буфер не освободится */
    if (!rx->busy || rx->buf == NULL) {
        return;
    }

    usb_select_ep(ep_num);
    uint16_t csr = WITHUSBHW_DEVICE->USB_RXCSRHI;
    if ((csr & RXCSR_RXPKTRDY) == 0) {
        return;
    }

    uint16_t count = (uint16_t)(WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
    uint32_t space = rx->max_len - rx->received;
    uint16_t to_read = (count > space) ? (uint16_t)space : count;

    if (to_read > 0) {
        usb_fifo_read(ep_num, rx->buf + rx->received, to_read);
        rx->received += to_read;
    }

    bool is_iso = (ep_rx_type[ep_num] == USBD_EP_TYPE_ISOC);

    /* Освобождаем FIFO для приёма следующего пакета */
    csr &= ~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

    /* Для Isochronous завершаем трансфер сразу после одного пакета (не ждём короткий пакет) */
    /* Завершаем трансфер, если принят короткий пакет (< MPS, включая ZLP) или буфер заполнен */
    if (is_iso || count < rx->mps || rx->received >= rx->max_len) {
        rx->busy = false;
        if (rx->done_cb != NULL) {
            rx->done_cb(ep_num, rx->buf, rx->received, rx->done_ctx);
        }
    }
}

/* Запуск неблокирующей отправки произвольного буфера по Bulk IN */
bool usb_bulk_transmit(uint8_t ep_num, const void *data, uint32_t len, bool auto_zlp, usb_bulk_tx_cb_t cb, void * ctx) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || bulk_tx[ep_num].busy) {
        return false;
    }

    usb_select_ep(ep_num);
    uint16_t mps = WITHUSBHW_DEVICE->USB_TXMAXP;
    if (mps == 0) {
        return false;
    }

    bulk_tx_state_t *tx = &bulk_tx[ep_num];
    uint16_t raw_mps = mps & 0x07FFU;

    tx->ptr       = (const uint8_t *)data;
    tx->rem_len   = len;
    tx->total_len = len;
    tx->mps       = raw_mps;
    /* ZLP отправляется ТОЛЬКО если явно запрошен (auto_zlp == true) и длина кратна MPS */
    tx->need_zlp  = auto_zlp && (len > 0) && ((len % raw_mps) == 0);
    tx->done_cb   = cb;
    tx->busy      = true;

    uint16_t chunk = (len > raw_mps) ? raw_mps : (uint16_t)len;
    if (chunk > 0) {
        usb_fifo_write(ep_num, tx->ptr, chunk);
        tx->ptr     += chunk;
        tx->rem_len -= chunk;
    }

    uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
    csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
    csr |= TXCSR_TXPKTRDY;
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;

    return true;
}

/* Подготовка буфера для приёма данных от хоста по Bulk OUT */
bool usb_bulk_receive(uint8_t ep_num, void *buf, uint32_t max_len, usb_bulk_rx_cb_t cb, void * ctx) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || bulk_rx[ep_num].busy) {
        return false;
    }

    usb_select_ep(ep_num);
    uint16_t mps = WITHUSBHW_DEVICE->USB_RXMAXP;
    if (mps == 0) {
        return false;
    }

    bulk_rx_state_t *rx = &bulk_rx[ep_num];
    rx->buf      = (uint8_t *)buf;
    rx->max_len  = max_len;
    rx->received = 0;
    rx->mps      = mps;
    rx->done_cb  = cb;
    rx->done_ctx = ctx;
    rx->busy     = true;

    /* Если к моменту вызова usb_bulk_receive в FIFO уже лежит пакет от хоста — вычитываем сразу */
    if (WITHUSBHW_DEVICE->USB_RXCSRHI & RXCSR_RXPKTRDY) {
        on_usb_ep_out_ready(ep_num);
    }

    return true;
}

/* Проверка занятости каналов */
bool usb_bulk_tx_busy(uint8_t ep_num) { return (ep_num < MUSB_MAX_EPS) ? bulk_tx[ep_num].busy : false; }
bool usb_bulk_rx_busy(uint8_t ep_num) { return (ep_num < MUSB_MAX_EPS) ? bulk_rx[ep_num].busy : false; }


/* Отправка одного пакета в хост (возвращает false, если FIFO занято предыдущим пакетом) */
bool usb_ep_send_packet(uint8_t ep_num, const void *data, uint16_t len) {
    usb_select_ep(ep_num);

    if (WITHUSBHW_DEVICE->USB_TXCSRHI & TXCSR_TXPKTRDY) {
        return false; // Предыдущий пакет еще не забран хостом
    }

    if (len > 0 && data != NULL) {
        usb_fifo_write(ep_num, data, len);
    }

    /* Устанавливаем TXPKTRDY (сохраняя бит MODE) */
    uint16_t csr = WITHUSBHW_DEVICE->USB_TXCSRHI;
    csr &= ~(TXCSR_UNDERRUN | TXCSR_SENTSTALL);
    csr |= TXCSR_TXPKTRDY;
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;

    return true;
}

/* Чтение принятого пакета (вызывается из RX прерывания ep_num) */
uint16_t usb_ep_recv_packet(uint8_t ep_num, void *buf, uint16_t max_len) {
    usb_select_ep(ep_num);

    uint16_t csr = WITHUSBHW_DEVICE->USB_RXCSRHI;
    if ((csr & RXCSR_RXPKTRDY) == 0) {
        return 0;
    }

    uint16_t count = (uint16_t)(WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
    uint16_t read_len = (count > max_len) ? max_len : count;

    if (read_len > 0 && buf != NULL) {
        usb_fifo_read(ep_num, buf, read_len);
    }

    /* Если в FIFO оставались лишние байты, сбрасываем остаток, иначе сбрасываем только RXPKTRDY */
    csr &= ~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

    return read_len;
}

/// DFU+++
#if WITHUSBDFU

#define DFU_IFACE_NUM       INTERFACE_DFU_CONTROL
#define DFU_TRANSFER_SIZE   256U // Должно совпадать с wTransferSize в DFU Functional Descriptor

/* Коды Class-запросов DFU 1.1 (bRequest) */
#define DFU_DETACH          0x00U
#define DFU_DNLOAD          0x01U
#define DFU_UPLOAD          0x02U
#define DFU_GETSTATUS       0x03U
#define DFU_CLRSTATUS       0x04U
#define DFU_GETSTATE        0x05U
#define DFU_ABORT           0x06U

/* Состояния автомата DFU (bState) */
typedef enum {
    STATE_APP_IDLE                = 0,
    STATE_APP_DETACH              = 1,
    STATE_DFU_IDLE                = 2,
    STATE_DFU_DNLOAD_SYNC         = 3,
    STATE_DFU_DNBUSY              = 4,
    STATE_DFU_DNLOAD_IDLE         = 5,
    STATE_DFU_MANIFEST_SYNC       = 6,
    STATE_DFU_MANIFEST            = 7,
    STATE_DFU_MANIFEST_WAIT_RESET = 8,
    STATE_DFU_UPLOAD_IDLE         = 9,
    STATE_DFU_ERROR               = 10
} dfu_state_t;

/* Коды ошибок DFU (bStatus) */
typedef enum {
    DFU_STATUS_OK               = 0x00,
    DFU_STATUS_ERR_TARGET       = 0x01,
    DFU_STATUS_ERR_FILE         = 0x02,
    DFU_STATUS_ERR_WRITE        = 0x03,
    DFU_STATUS_ERR_ERASE        = 0x04,
    DFU_STATUS_ERR_CHECK_ERASED = 0x05,
    DFU_STATUS_ERR_PROG         = 0x06,
    DFU_STATUS_ERR_VERIFY       = 0x07,
    DFU_STATUS_ERR_ADDRESS      = 0x08,
    DFU_STATUS_ERR_NOTDONE      = 0x09,
    DFU_STATUS_ERR_FIRMWARE     = 0x0A,
    DFU_STATUS_ERR_VENDOR       = 0x0B,
    DFU_STATUS_ERR_USBR         = 0x0C,
    DFU_STATUS_ERR_POR          = 0x0D,
    DFU_STATUS_ERR_UNKNOWN      = 0x0E,
    DFU_STATUS_ERR_STALLEDPKT   = 0x0F
} dfu_status_t;

/* Команды DfuSe (передаются при wBlockNum == 0 в первом байте пакета) */
#define DFUSE_CMD_GET_COMMANDS      0x00U
#define DFUSE_CMD_SET_ADDRESS       0x21U
#define DFUSE_CMD_ERASE             0x41U
#define DFUSE_CMD_READ_UNPROTECT    0x92U

typedef struct __attribute__((packed)) {
    uint8_t bStatus;
    uint8_t bwPollTimeout[3]; // 24-битное время ожидания в мс до следующего DFU_GETSTATUS
    uint8_t bState;
    uint8_t iString;
} dfu_status_resp_t;

static dfu_state_t  dfu_state      = STATE_DFU_IDLE;
static dfu_status_t dfu_status     = DFU_STATUS_OK;
static uint8_t      dfu_xfer_buf[DFU_TRANSFER_SIZE];
static dfu_status_resp_t dfu_status_resp;

/* Поля для отложенной записи во Flash из основного цикла (чтобы не тормозить USB IRQ!) */
static volatile bool     dfu_write_pending = false;
static volatile uint16_t dfu_pending_block = 0;
static volatile uint16_t dfu_pending_len   = 0;

/* Вызывается из main loop, когда dfu_write_pending == true */
extern bool target_dfu_write_block(uint8_t alt_setting, uint16_t block_num, const uint8_t *data, uint16_t len);
extern uint16_t target_dfu_read_block(uint8_t alt_setting, uint16_t block_num, uint8_t *data, uint16_t max_len);
extern bool target_dfu_manifest(uint8_t alt_setting);

/* Коллбэк завершения приёма пакета данных DFU_DNLOAD */
static volatile bool dfu_first_status_pending = false;

static void on_dfu_dnload_rx_done(uint8_t *buf, uint16_t len) {
    (void)buf;
    dfu_pending_len          = len;
    dfu_write_pending        = true;
    dfu_first_status_pending = true; // Гарантируем, что 1-й GETSTATUS вернёт DNBUSY!
    dfu_state                = STATE_DFU_DNLOAD_SYNC;
}

/* Вызывать из handle_setup_request() при (setup->bmRequestType & 0x60) == 0x20 и wIndex == 0 */
static bool dfu_handle_class_request(const usb_setup_t *setup, void * ctx) {
    if ((setup->wIndex & 0xFF) != DFU_IFACE_NUM) {
        return false;
    }

    switch (setup->bRequest) {
        case DFU_DNLOAD:
            if (dfu_state != STATE_DFU_IDLE && dfu_state != STATE_DFU_DNLOAD_IDLE) {
                dfu_state  = STATE_DFU_ERROR;
                dfu_status = DFU_STATUS_ERR_STALLEDPKT;
                return false;
            }
            if (setup->wLength == 0) {
                /* ZLP от хоста означает завершение передачи прошивки -> стадия Manifestation */
                dfu_state = STATE_DFU_MANIFEST_SYNC;
                return true;
            }
            dfu_pending_block = setup->wValue;
            return ep0_start_rx(setup, dfu_xfer_buf, DFU_TRANSFER_SIZE, on_dfu_dnload_rx_done);

        case DFU_UPLOAD:
        	if (dfu_state != STATE_DFU_IDLE && dfu_state != STATE_DFU_UPLOAD_IDLE) {
                dfu_state  = STATE_DFU_ERROR;
                dfu_status = DFU_STATUS_ERR_STALLEDPKT;
                return false;
            }
            {
            	// dfu_alt_setting: 0 = APPLICATION, 1 = BOOTLOADER
                uint16_t read_len = target_dfu_read_block(alt_settings [INTERFACE_DFU_CONTROL], setup->wValue, dfu_xfer_buf, setup->wLength);
                if (read_len < setup->wLength) {
                    /* Короткий пакет (или 0 байт) сигнализирует хосту о конце чтения Flash */
                    dfu_state = STATE_DFU_IDLE;
                } else {
                    dfu_state = STATE_DFU_UPLOAD_IDLE;
                }
                return ep0_start_tx(setup, dfu_xfer_buf, read_len);
            }

        case DFU_GETSTATUS:
        {
            uint32_t poll_timeout_ms = 0;

            switch (dfu_state) {
            case STATE_DFU_DNLOAD_SYNC:
                if (dfu_write_pending || dfu_first_status_pending) {
                    dfu_first_status_pending = false;
                    dfu_state                = STATE_DFU_DNBUSY;
                    /* Для стирания (wBlockNum == 0, cmd 0x41) ждём 20 мс, для записи 256 байт — 1 мс */
                    if (dfu_pending_block == 0 && dfu_pending_len >= 5 && dfu_xfer_buf[0] == DFUSE_CMD_ERASE) {
                        poll_timeout_ms = 20;
                    } else {
                        poll_timeout_ms = 1;
                    }
                } else {
                    dfu_state = STATE_DFU_DNLOAD_IDLE;
                }
                break;

                case STATE_DFU_DNBUSY:
                    if (dfu_write_pending) {
                        poll_timeout_ms = 10; // Всё ещё пишем Flash
                    } else {
                        dfu_state       = STATE_DFU_DNLOAD_IDLE;
                    }
                    break;

                case STATE_DFU_MANIFEST_SYNC:
                    /* Финализация прошивки (проверка CRC / сброс кэша) */
                	// dfu_alt_setting: 0 = APPLICATION, 1 = BOOTLOADER
                    if (target_dfu_manifest(alt_settings [INTERFACE_DFU_CONTROL])) {
                        dfu_state = STATE_DFU_IDLE; // bitManifestationTolerant = 1 -> возврат в IDLE
                    } else {
                        dfu_state  = STATE_DFU_ERROR;
                        dfu_status = DFU_STATUS_ERR_FIRMWARE;
                    }
                    break;

                default:
                    break;
            }

            dfu_status_resp.bStatus          = (uint8_t)dfu_status;
            dfu_status_resp.bwPollTimeout[0] = (uint8_t)(poll_timeout_ms & 0xFF);
            dfu_status_resp.bwPollTimeout[1] = (uint8_t)((poll_timeout_ms >> 8) & 0xFF);
            dfu_status_resp.bwPollTimeout[2] = (uint8_t)((poll_timeout_ms >> 16) & 0xFF);
            dfu_status_resp.bState           = (uint8_t)dfu_state;
            dfu_status_resp.iString          = 0;

            return ep0_start_tx(setup, &dfu_status_resp, sizeof(dfu_status_resp));
        }

        case DFU_CLRSTATUS:
            if (dfu_state == STATE_DFU_ERROR) {
                dfu_state  = STATE_DFU_IDLE;
                dfu_status = DFU_STATUS_OK;
                return true;
            }
            return false;

        case DFU_GETSTATE:
            ep0_ctrl_buf[0] = (uint8_t)dfu_state;
            return ep0_start_tx(setup, ep0_ctrl_buf, 1);

        case DFU_ABORT:
            dfu_write_pending = false;
            dfu_state         = STATE_DFU_IDLE;
            dfu_status        = DFU_STATUS_OK;
            return true;

        case DFU_DETACH:
            /* Устройство уже в DFU-режиме (композитный интерфейс) */
            return true;

        default:
            return false;
    }
}

/* Диапазоны адресов из ваших строковых дескрипторов:
   Alt 0: "@SPI Flash APPLICATION: W25Q128JV/0x30040000/960*004Kg" (3840 КБ)
   Alt 1: "@SPI Flash BOOTLOADER: W25Q128JV/0x30000000/64*004Kg"   (256 КБ) */
#define FLASH_APP_BASE_ADDR         0x30040000UL
#define FLASH_APP_SIZE              (960UL * 4096UL)

#define FLASH_BOOT_BASE_ADDR        0x30000000UL
#define FLASH_BOOT_SIZE             (64UL * 4096UL)

/* Текущий указатель адреса DfuSe (по умолчанию ставится на начало выбранного AltSetting) */
static uint32_t dfuse_address_ptr = FLASH_APP_BASE_ADDR;

/* Низкоуровневые функции работы с вашей W25Q128JV (реализуются в драйвере SPI Flash) */
extern bool spi_flash_erase_sector_4k(uint32_t addr);
extern bool spi_flash_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len);
extern bool spi_flash_read_bytes(uint32_t addr, uint8_t *data, uint32_t len);
static bool dfuse_check_range(uint8_t alt_setting, uint32_t addr, uint32_t len) {
    uint32_t base = (alt_setting == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
    uint32_t size = (alt_setting == 1) ? FLASH_BOOT_SIZE      : FLASH_APP_SIZE;

    if (addr < base) {
        return false;
    }
    if ((addr - base) + len > size) {
        return false;
    }
    return true;
}

/* Вспомогательная сборка 32-битного адреса (Little-Endian) */
static inline uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

bool target_dfu_write_block(uint8_t alt_setting, uint16_t block_num, const uint8_t *data, uint16_t len) {
    /* 1. Служебные команды DfuSe (wBlockNum == 0) */
    if (block_num == 0) {
        if (len == 0) {
            return false;
        }

        uint8_t cmd = data[0];
        switch (cmd) {
            case DFUSE_CMD_SET_ADDRESS:
                if (len < 5) {
                    return false;
                }
                {
                    uint32_t new_addr = read_u32_le(&data[1]);
                    if (!dfuse_check_range(alt_setting, new_addr, 0)) {
                        dfu_status = DFU_STATUS_ERR_ADDRESS;
                        return false;
                    }
                    dfuse_address_ptr = new_addr;
                    return true;
                }

            case DFUSE_CMD_ERASE:
                /* Mass Erase (len == 1) или стирание сектора 4 КБ по адресу (len == 5) */
                if (len == 5) {
                    uint32_t erase_addr = read_u32_le(&data[1]);
                    if (!dfuse_check_range(alt_setting, erase_addr, 4096)) {
                        dfu_status = DFU_STATUS_ERR_ADDRESS;
                        return false;
                    }
                    if (!spi_flash_erase_sector_4k(erase_addr)) {
                        dfu_status = DFU_STATUS_ERR_ERASE;
                        return false;
                    }
                    return true;
                }
                dfu_status = DFU_STATUS_ERR_TARGET;
                return false;

            case DFUSE_CMD_READ_UNPROTECT:
                return true;

            default:
                dfu_status = DFU_STATUS_ERR_UNKNOWN;
                return false;
        }
    }

    /* 2. Блок данных прошивки DfuSe (wBlockNum >= 2) */
    if (block_num >= 2) {
        uint32_t target_addr = dfuse_address_ptr + (uint32_t)(block_num - 2) * DFU_TRANSFER_SIZE;

        if (!dfuse_check_range(alt_setting, target_addr, len)) {
            dfu_status = DFU_STATUS_ERR_ADDRESS;
            return false;
        }

        if (!spi_flash_write_bytes(target_addr, data, len)) {
            dfu_status = DFU_STATUS_ERR_PROG;
            return false;
        }
        return true;
    }

    /* wBlockNum == 1 в стандарте DfuSe зарезервирован */
    dfu_status = DFU_STATUS_ERR_ADDRESS;
    return false;
}

uint16_t target_dfu_read_block(uint8_t alt_setting, uint16_t block_num, uint8_t *data, uint16_t max_len) {
    /* 1. Запрос списка поддерживаемых команд DfuSe (wBlockNum == 0) */
    if (block_num == 0) {
        static const uint8_t supported_cmds[] = {
            DFUSE_CMD_GET_COMMANDS,
            DFUSE_CMD_SET_ADDRESS,
            DFUSE_CMD_ERASE,
            DFUSE_CMD_READ_UNPROTECT
        };
        uint16_t n = (max_len < sizeof(supported_cmds)) ? max_len : sizeof(supported_cmds);
        memcpy(data, supported_cmds, n);
        return n;
    }

    /* 2. Чтение области памяти (wBlockNum >= 2) */
    if (block_num >= 2) {
        uint32_t base = (alt_setting == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
        uint32_t size = (alt_setting == 1) ? FLASH_BOOT_SIZE      : FLASH_APP_SIZE;

        /* Если dfuse_address_ptr не был задан явно через 0x21 перед чтением, читаем с начала раздела */
        uint32_t start_addr = dfuse_check_range(alt_setting, dfuse_address_ptr, 0) ? dfuse_address_ptr : base;
        uint32_t read_addr  = start_addr + (uint32_t)(block_num - 2) * DFU_TRANSFER_SIZE;

        if (read_addr >= base + size) {
            return 0; // Достигнут конец раздела -> возвращаем ZLP (сигнал конца файла для dfu-util)
        }

        uint32_t avail = (base + size) - read_addr;
        uint16_t to_read = (avail < max_len) ? (uint16_t)avail : max_len;

        if (!spi_flash_read_bytes(read_addr, data, to_read)) {
            return 0;
        }
        return to_read;
    }

    return 0;
}

bool target_dfu_manifest(uint8_t alt_setting) {
    (void)alt_setting;
    /* Сюда можно добавить проверку контрольной суммы записанного образа */
    return true;
}

void dfu_poll_task(void * ctx) {
    if (dfu_write_pending) {
    	// dfu_alt_setting: 0 = APPLICATION, 1 = BOOTLOADER
        if (!target_dfu_write_block(alt_settings [INTERFACE_DFU_CONTROL], dfu_pending_block, dfu_xfer_buf, dfu_pending_len)) {
            dfu_status = DFU_STATUS_ERR_WRITE;
            dfu_state  = STATE_DFU_ERROR;
        }
        dfu_write_pending = false;
    }
}

bool spi_flash_erase_sector_4k(uint32_t addr)
{
	return true;
}
bool spi_flash_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len)
{
	return true;
}
bool spi_flash_read_bytes(uint32_t addr, uint8_t *data, uint32_t len)
{
	return true;
}
#endif /* WITHUSBDFU */

/// DFU---

////////////// CDC++
#if WITHUSBCDCACM

/* Стандартные запросы класса CDC-ACM */
#define CDC_SET_LINE_CODING         0x20U
#define CDC_GET_LINE_CODING         0x21U
#define CDC_SET_CONTROL_LINE_STATE  0x22U
#define CDC_SEND_BREAK              0x23U

typedef struct __attribute__((packed)) {
    uint32_t dwDTERate;     // Скорость (например, 115200)
    uint8_t  bCharFormat;   // 0 = 1 Stop bit, 1 = 1.5 Stop bits, 2 = 2 Stop bits
    uint8_t  bParityType;   // 0 = None, 1 = Odd, 2 = Even, 3 = Mark, 4 = Space
    uint8_t  bDataBits;     // 5, 6, 7, 8 или 16
} cdc_line_coding_t;

static cdc_line_coding_t cdc_line_coding = {
    .dwDTERate   = 115200,
    .bCharFormat = 0,
    .bParityType = 0,
    .bDataBits   = 8
};

static uint8_t  cdc_ctrl_line_state = 0; // Бит 0: DTR, Бит 1: RTS
static bool     cdc_port_open       = false;
static uint8_t  cdc_rx_pkt_buf[64];      // Буфер приёма одного Bulk-пакета

/* Коллбэк завершения приёма SET_LINE_CODING */
static void on_cdc_line_coding_received(uint8_t *buf, uint16_t len) {
    if (len == sizeof(cdc_line_coding_t)) {
        memcpy(&cdc_line_coding, buf, sizeof(cdc_line_coding_t));
        /* Здесь можно обновить настройки аппаратного UART, если используется мост USB-UART */
    }
}

/* Вызывать из handle_setup_request() при (setup->bmRequestType & 0x60) == 0x20 */
static bool cdc_handle_class_request(const usb_setup_t *setup, void * ctx) {
    /* Проверяем, что запрос адресован CDC Control интерфейсу (wIndex == 1) */
//    if ((setup->wIndex & 0xFF) != CDC_CTRL_IFACE) {
//        return false;
//    }

    switch (setup->bRequest) {
        case CDC_SET_LINE_CODING:
            return ep0_start_rx(setup, &cdc_line_coding, sizeof(cdc_line_coding), on_cdc_line_coding_received);

        case CDC_GET_LINE_CODING:
            return ep0_start_tx(setup, &cdc_line_coding, sizeof(cdc_line_coding));

        case CDC_SET_CONTROL_LINE_STATE:
            cdc_ctrl_line_state = (uint8_t)(setup->wValue & 0xFF);
            cdc_port_open = (cdc_ctrl_line_state & 0x01) != 0; // DTR = 1 -> терминал открыл порт
            return true; // Отправит IN ZLP

        case CDC_SEND_BREAK:
            return true;

        default:
            return false;
    }
}

/* Пользовательский коллбэк: вызывается при приходе данных от ПК в COM-порт */
extern void on_cdc_data_received(const uint8_t *data, uint32_t len, void * ctx);

/* Внутренний коллбэк завершения приёма пакета по Bulk OUT */
static void cdc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void * ctx) {
    (void)ep_num;
    if (recv_len > 0) {
        on_cdc_data_received(buf, recv_len, ctx);
    }
    /* Перезапускаем приём следующего пакета от хоста */
    usb_bulk_receive(USBD_CDCACM_OUT_EP(USBD_EP_CDCACM_OUT, 0) & 0x0F, cdc_rx_pkt_buf, sizeof(cdc_rx_pkt_buf), cdc_ep_out_cb, ctx);
}

/* Открытие точек CDC (вызывать в SET_CONFIGURATION) */
void cdc_configure_endpoints(uint16_t * addr, unsigned offset, void * ctx) {
	const uint_fast8_t epin = USBD_CDCACM_IN_EP(USBD_EP_CDCACM_IN, offset) & 0x0F;
	const uint_fast8_t epout = USBD_CDCACM_OUT_EP(USBD_EP_CDCACM_OUT, offset) & 0x0F;
	const uint_fast8_t epint =  USBD_CDCACM_NOTIFY_EP(USBD_EP_CDCACM_NOTIFY, offset) & 0x0F;

    usb_ep_out_open(epout, VIRTUAL_COM_PORT_OUT_DATA_SIZE, * addr,  FIFO_SZ_64, false); * addr = fifobaseinc(* addr, VIRTUAL_COM_PORT_OUT_DATA_SIZE); // EP2 OUT: 64..127
    usb_ep_in_open(epin,   VIRTUAL_COM_PORT_IN_DATA_SIZE, * addr, FIFO_SZ_64, false); * addr = fifobaseinc(* addr, VIRTUAL_COM_PORT_IN_DATA_SIZE);  // EP3 IN:  128..191
    usb_ep_in_open(epint,  VIRTUAL_COM_PORT_NOTIFY_SIZE, * addr, FIFO_SZ_16, false); * addr = fifobaseinc(* addr, VIRTUAL_COM_PORT_NOTIFY_SIZE);  // EP4 IN:  192..207

    /* Запускаем приём первого пакета от хоста */
    usb_bulk_receive(epout, cdc_rx_pkt_buf, sizeof(cdc_rx_pkt_buf), cdc_ep_out_cb, ctx);
    //PRINTF("cdc_configure_endpoints: epout=%02X, epin=%02X, epint=%02X\n", epout, epin, epint);
}

/* Отправка данных в ПК (неблокирующая; коллбэк cb может быть NULL) */
bool cdc_send_data(const void *data, uint32_t len, usb_bulk_tx_cb_t cb, void * ctx) {
	enum { offset = 0 };
    if (current_config == 0) {
        return false;
    }
    return usb_bulk_transmit(USBD_CDCACM_IN_EP(USBD_EP_CDCACM_IN, offset) & 0x0F, data, len, true, cb, ctx);
}

bool cdc_send_serial_state(uint16_t serial_state_bitmap) {
	enum { offset = 0 };
    static uint8_t notif[10] = {
        0xA1,       // bmRequestType: Device-to-Host, Class, Interface
        0x20,       // bNotification: SERIAL_STATE
        0x00, 0x00, // wValue
		USBD_CDCACM_IFC(INTERFACE_CDC_CONTROL, offset), 0x00, // wIndex (Interface 1)
        0x02, 0x00, // wLength = 2
        0x00, 0x00  // Data: UART State bitmap (Bit 0: DCD, Bit 1: DSR)
    };
    notif[8] = (uint8_t)(serial_state_bitmap & 0xFF);
    notif[9] = (uint8_t)(serial_state_bitmap >> 8);

    return usb_ep_send_packet(USBD_CDCACM_NOTIFY_EP(USBD_EP_CDCACM_NOTIFY, offset) & 0x0F, notif, sizeof(notif));
}

void on_cdc_data_received(const uint8_t *data, uint32_t len, void * ctx) {
	enum { offset = 0 };
   /* Внимание: буфер cdc_rx_pkt_buf перезапишется сразу после возврата из on_cdc_data_received,
       поэтому для теста передаём его синхронно или копируем во временный tx-буфер */
    static uint8_t echo_buf[64];
    if (!usb_bulk_tx_busy(USBD_CDCACM_IN_EP(USBD_EP_CDCACM_IN, offset) & 0x0F) && len <= sizeof(echo_buf)) {
        memcpy(echo_buf, data, len);
        cdc_send_data(echo_buf, len, NULL, ctx);
    }
}

#endif /* WITHUSBCDCACM */

//////////// CDC--
///

/// MSC+++
///
///
#if WITHUSBDMSC

#include "src/uf2.h"

#define MSC_IFACE_NUM       INTERFACE_MSC_CONTROL      // Номер интерфейса MSC в вашем дескрипторе
#define MSC_EP_IN           (USBD_EP_MSC_IN & 0x0F)     // EP1 IN (0x81)
#define MSC_EP_OUT          (USBD_EP_MSC_OUT & 0x0F)      // EP1 OUT (0x01)
#define MSC_SECTOR_SIZE     512U

typedef struct __attribute__((packed)) {
    uint32_t dSignature;          // 0x43425355 ("USBC")
    uint32_t dTag;
    uint32_t dDataTransferLength;
    uint8_t  bmFlags;
    uint8_t  bLUN;
    uint8_t  bCBLength;
    uint8_t  CB[16];
} msc_cbw_t;

typedef struct __attribute__((packed)) {
    uint32_t dSignature;          // 0x53425355 ("USBS")
    uint32_t dTag;
    uint32_t dDataResidue;
    uint8_t  bStatus;             // 0 = Passed, 1 = Failed
} msc_csw_t;

typedef enum {
    BOT_STATE_IDLE = 0,
    BOT_STATE_DATA_IN,
    BOT_STATE_DATA_OUT,
    BOT_STATE_SEND_CSW
} bot_state_t;

static bot_state_t   bot_state = BOT_STATE_IDLE;
static msc_cbw_t     bot_cbw;
static msc_csw_t     bot_csw;
static uint8_t       bot_sector_buf[MSC_SECTOR_SIZE];
static uint32_t      scsi_lba     = 0;
static uint32_t      scsi_blk_cnt = 0;
static volatile bool msc_write_pending = false;

static void msc_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void * ctx);
static void msc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void * ctx);

static uint32_t bot_transferred = 0;

static void msc_send_csw(uint8_t status, void * ctx) {
    bot_csw.dSignature   = 0x53425355UL;
    bot_csw.dTag         = bot_cbw.dTag;
    bot_csw.dDataResidue = (bot_cbw.dDataTransferLength > bot_transferred)
                         ? (bot_cbw.dDataTransferLength - bot_transferred)
                         : 0;
    bot_csw.bStatus      = status;
    bot_state            = BOT_STATE_SEND_CSW;
    usb_bulk_transmit(MSC_EP_IN, &bot_csw, sizeof(bot_csw), false, msc_ep_in_cb, ctx);
}

static void msc_process_cbw(void * ctx) {
    bot_transferred = 0;

    switch (bot_cbw.CB[0]) {
        case 0x00: /* TEST UNIT READY */
        case 0x1E: /* PREVENT ALLOW MEDIUM REMOVAL */
        case 0x35: /* SYNCHRONIZE CACHE (10) */
            msc_send_csw(0, ctx);
            break;

        case 0x12: /* INQUIRY */
        {
            static const uint8_t inq[36] = {
                0x00, 0x80, 0x02, 0x02, 31, 0, 0, 0,
                'A','l','l','w','i','n','n','e',
                'F','a','l','c','o','n',' ','U','F','2',' ','D','i','s','k',' ',
                '1','.','0','0'
            };
            uint16_t len = (bot_cbw.dDataTransferLength < 36) ? (uint16_t)bot_cbw.dDataTransferLength : 36;
            memcpy(bot_sector_buf, inq, len);
            bot_transferred = len;
            bot_state       = BOT_STATE_DATA_IN;
            scsi_blk_cnt    = 0;
            usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, len, false, msc_ep_in_cb, ctx);
            break;
        }

        case 0x03: /* REQUEST SENSE */
        {
            uint16_t len = (bot_cbw.dDataTransferLength < 18) ? (uint16_t)bot_cbw.dDataTransferLength : 18;
            memset(bot_sector_buf, 0, 18);
            bot_sector_buf[0] = 0x70;
            bot_sector_buf[7] = 10;
            bot_transferred   = len;
            bot_state         = BOT_STATE_DATA_IN;
            scsi_blk_cnt      = 0;
            usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, len, false, msc_ep_in_cb, ctx);
            break;
        }

        case 0x23: /* READ FORMAT CAPACITIES */
        {
            uint64_t blk_cnt = handle_sectors_count();
            memset(bot_sector_buf, 0, 12);
            bot_sector_buf[3]  = 0x08;
            bot_sector_buf[4]  = (uint8_t)(blk_cnt >> 24);
            bot_sector_buf[5]  = (uint8_t)(blk_cnt >> 16);
            bot_sector_buf[6]  = (uint8_t)(blk_cnt >> 8);
            bot_sector_buf[7]  = (uint8_t)(blk_cnt);
            bot_sector_buf[8]  = 0x02;
            bot_sector_buf[9]  = 0x00;
            bot_sector_buf[10] = 0x02;
            bot_sector_buf[11] = 0x00;

            uint16_t len = (bot_cbw.dDataTransferLength < 12) ? (uint16_t)bot_cbw.dDataTransferLength : 12;
            bot_transferred = len;
            bot_state       = BOT_STATE_DATA_IN;
            scsi_blk_cnt    = 0;
            usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, len, false, msc_ep_in_cb, ctx);
            break;
        }

        case 0x25: /* READ CAPACITY (10) */
        {
            uint64_t last_lba = handle_sectors_count() - 1;
            bot_sector_buf[0] = (uint8_t)(last_lba >> 24);
            bot_sector_buf[1] = (uint8_t)(last_lba >> 16);
            bot_sector_buf[2] = (uint8_t)(last_lba >> 8);
            bot_sector_buf[3] = (uint8_t)(last_lba);
            bot_sector_buf[4] = 0; bot_sector_buf[5] = 0;
            bot_sector_buf[6] = 0x02; bot_sector_buf[7] = 0x00;

            uint16_t len = (bot_cbw.dDataTransferLength < 8) ? (uint16_t)bot_cbw.dDataTransferLength : 8;
            bot_transferred = len;
            bot_state       = BOT_STATE_DATA_IN;
            scsi_blk_cnt    = 0;
            usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, len, false, msc_ep_in_cb, ctx);
            break;
        }

        case 0x1A: /* MODE SENSE (6) */
        {
            uint16_t len = (bot_cbw.dDataTransferLength < 4) ? (uint16_t)bot_cbw.dDataTransferLength : 4;
            memset(bot_sector_buf, 0, 4);
            bot_sector_buf[0] = 3;
            bot_transferred   = len;
            bot_state         = BOT_STATE_DATA_IN;
            scsi_blk_cnt      = 0;
            usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, len, false, msc_ep_in_cb, ctx);
            break;
        }

        case 0x28: /* READ (10) */
            scsi_lba     = ((uint32_t)bot_cbw.CB[2] << 24) | ((uint32_t)bot_cbw.CB[3] << 16)

                         | ((uint32_t)bot_cbw.CB[4] << 8)  | (uint32_t)bot_cbw.CB[5];
            scsi_blk_cnt = ((uint32_t)bot_cbw.CB[7] << 8)  | (uint32_t)bot_cbw.CB[8];

            if (scsi_blk_cnt == 0) {
                msc_send_csw(0, ctx);
            } else {
            	handle_block_read(scsi_lba++, 1, bot_sector_buf);
                scsi_blk_cnt--;
                bot_transferred += MSC_SECTOR_SIZE;
                bot_state        = BOT_STATE_DATA_IN;
                usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, MSC_SECTOR_SIZE, false, msc_ep_in_cb, ctx);
            }
            break;

        case 0x2A: /* WRITE (10) */
            scsi_lba     = ((uint32_t)bot_cbw.CB[2] << 24) | ((uint32_t)bot_cbw.CB[3] << 16)

                         | ((uint32_t)bot_cbw.CB[4] << 8)  | (uint32_t)bot_cbw.CB[5];
            scsi_blk_cnt = ((uint32_t)bot_cbw.CB[7] << 8)  | (uint32_t)bot_cbw.CB[8];

            if (scsi_blk_cnt == 0) {
                msc_send_csw(0, ctx);
            } else {
                bot_state = BOT_STATE_DATA_OUT;
                usb_bulk_receive(MSC_EP_OUT, bot_sector_buf, MSC_SECTOR_SIZE, msc_ep_out_cb, ctx);
            }
            break;

        default:
            msc_send_csw(1, ctx);
            break;
    }
}

static void msc_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void * ctx) {
    (void)ep_num; (void)sent_len;
    if (bot_state == BOT_STATE_DATA_IN) {
        if (scsi_blk_cnt > 0) {
            handle_block_read(scsi_lba++, 1, bot_sector_buf);
            scsi_blk_cnt--;
            bot_transferred += MSC_SECTOR_SIZE;
            usb_bulk_transmit(MSC_EP_IN, bot_sector_buf, MSC_SECTOR_SIZE, false, msc_ep_in_cb, ctx);
        } else {
            msc_send_csw(0, ctx);
        }
    } else if (bot_state == BOT_STATE_SEND_CSW) {
        bot_state = BOT_STATE_IDLE;
        usb_bulk_receive(MSC_EP_OUT, &bot_cbw, sizeof(bot_cbw), msc_ep_out_cb, ctx);
    }
}

void msc_poll_task(void *ctx) {
    (void)ctx;
    if (!msc_write_pending) return;

    bool ok = handle_block_write(scsi_lba, 1, bot_sector_buf);
    msc_write_pending = false;
    scsi_lba++;
    scsi_blk_cnt--;
    bot_transferred += MSC_SECTOR_SIZE;

    if (!ok) {
        msc_send_csw(1, ctx);
    } else if (scsi_blk_cnt > 0) {
        usb_bulk_receive(MSC_EP_OUT, bot_sector_buf, MSC_SECTOR_SIZE, msc_ep_out_cb, ctx);
    } else {
        msc_send_csw(0, ctx);
    }
}

static void msc_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void * ctx) {
    (void)ep_num; (void)buf;
    if (bot_state == BOT_STATE_IDLE) {
        if (recv_len == sizeof(msc_cbw_t) && bot_cbw.dSignature == 0x43425355UL) {
            msc_process_cbw(ctx);
        } else {
            usb_bulk_receive(MSC_EP_OUT, &bot_cbw, sizeof(bot_cbw), msc_ep_out_cb, ctx);
        }
    } else if (bot_state == BOT_STATE_DATA_OUT) {
        /* Передаём сектор в DPC-задачу для записи во Flash без удержания USB IRQ */
        msc_write_pending = true;
    }
}

/* Class-запросы MSC BOT (вызывать из handle_setup_request при req_type == 0x20) */
static bool msc_handle_class_request(const usb_setup_t *setup, void * ctx) {
    if ((setup->wIndex & 0xFF) != MSC_IFACE_NUM) return false;
    if (setup->bRequest == 0xFE) { // GET_MAX_LUN
        ep0_ctrl_buf[0] = 0;
        return ep0_start_tx(setup, ep0_ctrl_buf, 1);
    }
    if (setup->bRequest == 0xFF) { // BOT_RESET
        bot_state = BOT_STATE_IDLE;
        return true;
    }
    return false;
}

/* Открытие точек MSC (вызывать в usb_configure_endpoints при SET_CONFIGURATION) */
void msc_configure_endpoints(uint16_t * addr, void * ctx) {
    const uint16_t mps = MSC_DATA_MAX_PACKET_SIZE_HS;
    const uint8_t  sz  = mps == 512 ? FIFO_SZ_512 : FIFO_SZ_64;

    usb_ep_in_open(MSC_EP_IN,   mps, * addr, sz, false); * addr = fifobaseinc(* addr, mps);
    usb_ep_out_open(MSC_EP_OUT, mps, * addr, sz, false); * addr = fifobaseinc(* addr, mps);

    bot_state         = BOT_STATE_IDLE;
    msc_write_pending = false;
    usb_bulk_receive(MSC_EP_OUT, &bot_cbw, sizeof(bot_cbw), msc_ep_out_cb, ctx);
    //PRINTF("msc_configure_endpoints: epout=%02X, epin=%02X\n", MSC_EP_OUT, MSC_EP_IN);
}

#endif /* WITHUSBDMSC */
/// MSC---
///

/* Внешняя функция из прошлого шаблона, открывающая EP1 IN / EP1 OUT */
extern void usb_configure_endpoints(void);

#if 0

static USBD_HandleTypeDef *g_pdev = NULL;
static uint32_t ep_last_rx_size[MUSB_MAX_EPS];
static uint16_t fifo_alloc_ptr = 64; // Динамический указатель распределения 8 КБ SRAM FIFO (после EP0)

/* Коллбэк завершения Bulk/Interrupt TX -> транслируем в pClass->DataIn */
static void musb_st_tx_done_bridge(uint8_t ep_num, uint32_t sent_len) {
    (void)sent_len;
//    if (g_pdev && g_pdev->pClass && g_pdev->pClass->DataIn) {
//        g_pdev->pClass->DataIn(g_pdev, ep_num);
//    }
}

/* Коллбэк завершения Bulk/Interrupt RX -> сохраняем длину и транслируем в pClass->DataOut */
static void musb_st_rx_done_bridge(uint8_t ep_num, uint8_t *buf, uint32_t recv_len) {
    (void)buf;
    ep_last_rx_size[ep_num] = recv_len;
//    if (g_pdev && g_pdev->pClass && g_pdev->pClass->DataOut) {
//        g_pdev->pClass->DataOut(g_pdev, ep_num);
//    }
}

/* Коллбэк завершения EP0 DATA OUT -> транслируем в pClass->EP0_RxReady */
static void musb_st_ep0_rx_bridge(uint8_t *buf, uint16_t len) {
    (void)buf;
    (void)len;
//    if (g_pdev && g_pdev->pClass && g_pdev->pClass->EP0_RxReady) {
//        g_pdev->pClass->EP0_RxReady(g_pdev);
//    }
}

void USBD_RegisterClass(USBD_HandleTypeDef *pdev, USBD_ClassTypeDef *pclass) {
    g_pdev = pdev;
    if (pdev) {
//        pdev->pClass = pclass;
    }
}

/* Вспомогательный подбор кода размера FIFO под wMaxPacketSize */
static uint8_t mps_to_fifo_sz(uint16_t mps) {
    if (mps <= 8)   return FIFO_SZ_8;
    if (mps <= 16)  return FIFO_SZ_16;
    if (mps <= 32)  return FIFO_SZ_32;
    if (mps <= 64)  return FIFO_SZ_64;
    if (mps <= 128) return FIFO_SZ_128;
    if (mps <= 256) return FIFO_SZ_256;
    if (mps <= 512) return FIFO_SZ_512;
    return FIFO_SZ_1024;
}

USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t ep_type, uint16_t ep_mps) {
    (void)pdev;
    uint8_t ep_num = ep_addr & 0x0F;
    bool    is_in  = (ep_addr & 0x80) != 0;
    bool    is_iso = (ep_type == USBD_EP_TYPE_ISOC);

    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS) {
        return USBD_FAIL;
    }

    /* Маскируем биты множителя транзакций [12:11] из wMaxPacketSize для расчёта размера FIFO */
    uint16_t raw_mps   = ep_mps & 0x07FFU;
    uint8_t  sz_code   = mps_to_fifo_sz(raw_mps);
    /* Для Isochronous включаем Double Buffering (2 банка по alloc_len), т.к. у T507-H есть 8192 байт SRAM */
    bool     use_dpb   = is_iso;
    uint16_t alloc_len = (uint16_t)(1U << (sz_code + 3)) * (use_dpb ? 2U : 1U);

    if (fifo_alloc_ptr + alloc_len > 8192U) {
        return USBD_FAIL; // Превышен объём 8 КБ FIFO SRAM
    }

    usb_select_ep(ep_num);
    if (is_in) {
        ep_tx_type[ep_num] = ep_type;
        WITHUSBHW_DEVICE->USB_TXMAXP = ep_mps; // В MUSB формат TXMAXP совпадает с wMaxPacketSize (включая биты 12:11)
        WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(fifo_alloc_ptr, sz_code, use_dpb);

        uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO | (is_iso ? TXCSR_ISO : 0U);
        WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
        WITHUSBHW_DEVICE->USB_TXCSRHI = csr; // Двойной сброс для Double Buffering

        WITHUSBHW_DEVICE->USB_EPINTE |= (1U << ep_num);
    } else {
        ep_rx_type[ep_num] = ep_type;
        WITHUSBHW_DEVICE->USB_RXMAXP = ep_mps;
        WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(fifo_alloc_ptr, sz_code, use_dpb);

        /* Если точка не используется как TX, сбрасываем MODE */
        if (ep_tx_type[ep_num] == 0) {
            WITHUSBHW_DEVICE->USB_TXCSRHI &= ~TXCSR_MODE;
        }

        uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO | (is_iso ? RXCSR_ISO : 0U);
        WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
        WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

        WITHUSBHW_DEVICE->USB_EPINTE |= (1U << (ep_num + 16));
    }

    fifo_alloc_ptr += alloc_len;
    usb_select_ep(0);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr) {
    (void)pdev;
    uint8_t ep_num = ep_addr & 0x0F;
    bool    is_in  = (ep_addr & 0x80) != 0;

    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS) return USBD_FAIL;

    usb_select_ep(ep_num);
    if (is_in) {
        WITHUSBHW_DEVICE->USB_EPINTE &= ~(1U << ep_num);
        WITHUSBHW_DEVICE->USB_TXCSRHI = TXCSR_FLUSHFIFO;
        bulk_tx[ep_num].busy = false;
    } else {
        WITHUSBHW_DEVICE->USB_EPINTE &= ~(1U << (ep_num + 16));
        WITHUSBHW_DEVICE->USB_RXCSRHI = RXCSR_FLUSHFIFO;
        bulk_rx[ep_num].busy = false;
    }
    usb_select_ep(0);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *pdev, uint8_t ep_addr, const uint8_t *pbuf, uint32_t size) {
    (void)pdev;
    uint8_t ep_num = ep_addr & 0x0F;
    return usb_bulk_transmit(ep_num, pbuf, size, musb_st_tx_done_bridge) ? USBD_OK : USBD_BUSY;
}

USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t *pbuf, uint32_t size) {
    (void)pdev;
    uint8_t ep_num = ep_addr & 0x0F;
    return usb_bulk_receive(ep_num, pbuf, size, musb_st_rx_done_bridge) ? USBD_OK : USBD_BUSY;
}

uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *pdev, uint8_t ep_addr) {
    (void)pdev;
    uint8_t ep_num = ep_addr & 0x0F;
    return (ep_num < MUSB_MAX_EPS) ? ep_last_rx_size[ep_num] : 0;
}

USBD_StatusTypeDef USBD_CtlSendData(USBD_HandleTypeDef *pdev, const uint8_t *pbuf, uint16_t len) {
    (void)pdev;
    ep0_tx_ptr   = pbuf;
    ep0_xfer_len = len;
    return USBD_OK;
}

USBD_StatusTypeDef USBD_CtlPrepareRx(USBD_HandleTypeDef *pdev, uint8_t *pbuf, uint16_t len) {
    (void)pdev;
    ep0_rx_ptr     = pbuf;
    ep0_xfer_len   = len;
    ep0_rx_total   = len;
    ep0_rx_done_cb = musb_st_ep0_rx_bridge;
    return USBD_OK;
}
#endif

static bool handle_setup_request(const usb_setup_t *setup) {
    uint8_t req_type = setup->bmRequestType & 0x60; // Тип запроса: Standard (0x00), Class (0x20), Vendor (0x40)
    uint8_t recipient = setup->bmRequestType & 0x1F; // Получатель: Device (0), Interface (1), Endpoint (2)

    /* 1. Стандартные USB-запросы (Standard Device Requests) */
    if (req_type == 0x00) {
        switch (setup->bRequest) {

            case 0x00: /* GET_STATUS */
                ep0_ctrl_buf[0] = 0x00; // Bus-powered, no remote wakeup
                ep0_ctrl_buf[1] = 0x00;
                return ep0_start_tx(setup, ep0_ctrl_buf, 2);

            case 0x01: /* CLEAR_FEATURE */
            case 0x03: /* SET_FEATURE */
                /* Например, сброс HALT на конечной точке (wValue == 0, recipient == Endpoint) */
                if (recipient == 2 && setup->wValue == 0) {
                    uint8_t ep_num = setup->wIndex & 0x0F;
                    bool is_in = (setup->wIndex & 0x80) != 0;
                    if (ep_num > 0 && ep_num <= 5) {
                        usb_select_ep(ep_num);
                        if (is_in) {
                            WITHUSBHW_DEVICE->USB_TXCSRHI &= ~TXCSR_SENDSTALL;
                            WITHUSBHW_DEVICE->USB_TXCSRHI |= TXCSR_CLRDATATOG;
                        } else {
                            WITHUSBHW_DEVICE->USB_RXCSRHI &= ~RXCSR_SENDSTALL;
                            WITHUSBHW_DEVICE->USB_RXCSRHI |= RXCSR_CLRDATATOG;
                        }
                        usb_select_ep(0); // Возвращаем индекс на EP0!
                    }
                }
                return true;

            case 0x05: /* SET_ADDRESS */
                /* Сохраняем адрес. Он запишется в FIFO[0].USB_TXFADDR в фазе EP0_STATE_STATUS! */
                pending_dev_addr = (uint8_t)(setup->wValue & 0x7F);
                return true;

            case 0x06: /* GET_DESCRIPTOR */
				{
					const uint8_t desc_type  = (uint8_t)(setup->wValue >> 8);
					const uint8_t desc_index = (uint8_t)(setup->wValue & 0xFF);

					switch (desc_type) {
						case 0x01: /* Device Descriptor */
							return ep0_start_tx(setup, DeviceDescrTbl [0].data, DeviceDescrTbl [0].size);

						case 0x02: /* Configuration Descriptor */
							if (desc_index < USBD_CONFIGCOUNT)
							{
								return ep0_start_tx(setup, ConfigDescrTbl [desc_index].data, ConfigDescrTbl [desc_index].size);
							}
							return false;

						case 0x03: /* String Descriptor */
							if (desc_index == 0xEE && MsftStringDescr [0].size != 0)
							{
								// WCID devices support
								// Microsoft OS String Descriptor, ReqLength=0x12
								// See OS_Desc_Intro.doc, Table 3 describes the OS string descriptor’s fields.
								return ep0_start_tx(setup, MsftStringDescr [0].data, MsftStringDescr [0].size);
							}
							else if (desc_index < usbd_get_stringsdesc_count())
							{
								return ep0_start_tx(setup, StringDescrTbl [desc_index].data, StringDescrTbl [desc_index].size);
							}
							return false; // Неизвестный индекс строки -> STALL

						case 0x06: /* Device Qualifier (запрашивается хостом в High-Speed) */
							return ep0_start_tx(setup, DeviceQualifierTbl [0].data, DeviceQualifierTbl [0].size);
						case 0x0F:	// BOS
							if (BinaryDeviceObjectStoreTbl [0].size != 0)
							{
								return ep0_start_tx(setup, BinaryDeviceObjectStoreTbl[0].data, BinaryDeviceObjectStoreTbl [0].size);
							}
							return false;

						default:
							return false;
					}
				}
				return false;

            case 0x08: /* GET_CONFIGURATION */
                ep0_ctrl_buf[0] = current_config;
            	return ep0_start_tx(setup, ep0_ctrl_buf, 1);

            case 0x09: /* SET_CONFIGURATION */
                current_config = (uint8_t)(setup->wValue & 0xFF);

                /* 1. Маскируем прерывания всех пользовательских EP (оставляем только EP0) */
                WITHUSBHW_DEVICE->USB_EPINTE = (1U << 0);

                /* 2. Сбрасываем программные автоматы и флаги занятости всех каналов */
                for (uint8_t i = 1; i < MUSB_MAX_EPS; i++) {
                    bulk_tx[i].busy = false;
                    bulk_rx[i].busy = false;
                }

                /* 3. Если выбрана конфигурация 1 — заново открываем точки и запускаем приём */
                if (current_config == 1) {
                    usb_configure_endpoints();
                }

                usb_select_ep(0); // Обязательно возвращаем EPINDEX = 0!
                alt_settings_reset();
                return true;

//                if (g_pdev && g_pdev->pClass) {
//                    if (g_pdev->dev_config != 0 && g_pdev->pClass->DeInit) {
//                        g_pdev->pClass->DeInit(g_pdev, g_pdev->dev_config);
//                    }
//                    g_pdev->dev_config = current_config;
//                    if (current_config != 0 && g_pdev->pClass->Init) {
//                        g_pdev->pClass->Init(g_pdev, current_config);
//                    }
//                }
                return true;

            case 0x0A: /* GET_INTERFACE */
				{
					const unsigned ifc = setup->wIndex & 0xFF;
	                ep0_ctrl_buf[0] = alt_settings [ifc];
	                return ep0_start_tx(setup, ep0_ctrl_buf, 1);
				}

            case 0x0B: /* SET_INTERFACE */
				{
					const unsigned ifc = setup->wIndex & 0xFF;
					alt_settings [ifc] = (uint8_t)(setup->wValue & 0xFF);
#if WITHUSBDFU
					if (ifc == INTERFACE_DFU_CONTROL) {
						dfuse_address_ptr = (alt_settings [INTERFACE_DFU_CONTROL] == 1) ? FLASH_BOOT_BASE_ADDR : FLASH_APP_BASE_ADDR;
						dfu_state         = STATE_DFU_IDLE;
						dfu_status        = DFU_STATUS_OK;
					}
#endif
				}
				return true;
        }
    }
    if (req_type == 0x20)
    {
    	switch (setup->wIndex & 0xFF)
    	{
#if WITHUSBDFU
    	case DFU_IFACE_NUM:	// INTERFACE_DFU_CONTROL
    		return dfu_handle_class_request(setup, NULL);
#endif /* WITHUSBDFU */
#if WITHUSBCDCACM
    	case USBD_CDCACM_IFC(INTERFACE_CDC_CONTROL, 0):
    	case USBD_CDCACM_IFC(INTERFACE_CDC_DATA, 0):
    		return cdc_handle_class_request(setup, NULL);
#endif /* WITHUSBCDCACM */
#if WITHUSBDMSC
    	case MSC_IFACE_NUM:
    		return msc_handle_class_request(setup, NULL);
#endif /* WITHUSBDMSC */
    	}
    	return false;
    }
    /* Vendor-запросы для ваших готовых таблиц Microsoft OS Descriptors */
    if (req_type == 0x40 && MsftStringDescr[0].size >= 18) {
        uint8_t vendor_code = MsftStringDescr[0].data[16];
        if (setup->bRequest == vendor_code) {
            if (setup->wIndex == 0x0004 && MsftCompFeatureDescr[0].size != 0) {
                return ep0_start_tx(setup, MsftCompFeatureDescr[0].data, MsftCompFeatureDescr[0].size);
            }
            if (setup->wIndex == 0x0005 && ExtOsPropDescTbl[0].size != 0) {
                return ep0_start_tx(setup, ExtOsPropDescTbl[0].data, ExtOsPropDescTbl[0].size);
            }
            /* Если используется MS OS 2.0 Descriptor Set (wIndex == 0x0007): */
//            if (setup->wIndex == 0x0007 && MsftOS20Descr[0].size != 0) {
//                return ep0_start_tx(setup, MsftOS20Descr[0].data, MsftOS20Descr[0].size);
//            }
        }
    }

    /* 3. Vendor-запросы (Microsoft OS Descriptors / WCID) */
    if (req_type == 0x40 && setup->bRequest == 0x20) {
        if (setup->wIndex == 0x0004) {
            /* Extended Compat ID (bmRequestType = 0xC0: Device-to-Host, Vendor, Device) */
            return ep0_start_tx(setup, MsftCompFeatureDescr [0].data, MsftCompFeatureDescr [0].size);
        }
        if (setup->wIndex == 0x0005) {
			const uint_fast8_t ifc = setup->wValue & 0xFF;
	           /* Extended Properties (bmRequestType = 0xC1 или 0xC0: Windows для композитного
	               устройства может прислать запрос как к Interface, так и к Device) */
			// Extended Properties OS Descriptor support
			if (ifc < ARRAY_SIZE(ExtOsPropDescTbl) && ExtOsPropDescTbl[ifc].size != 0)
			{
				return ep0_start_tx(setup, ExtOsPropDescTbl [ifc].data, ExtOsPropDescTbl [ifc].size);
			}
		    return false; // Любой неподдерживаемый запрос завершаем STALL
        }
    }

    return false; // Любой неподдерживаемый запрос завершаем STALL
}

/* Загружает очередную порцию (до 64 байт) в TX FIFO EP0
   и возвращает флаги для записи в MUSB_CSR0 */
static uint16_t ep0_prepare_tx_csr(void) {
    uint16_t chunk = (ep0_xfer_len > EP0_MAX_PACKET_SIZE) ? EP0_MAX_PACKET_SIZE : ep0_xfer_len;

    if (chunk > 0) {
    	usb_fifo_write(0, ep0_tx_ptr, chunk);
        ep0_tx_ptr   += chunk;
        ep0_xfer_len -= chunk;
    }

    if (chunk < EP0_MAX_PACKET_SIZE) {
        /* Последний (неполный или нулевой ZLP) пакет в DATA IN:
           аппаратура MUSB сама отработает Status Stage (OUT ZLP) после его отправки,
           поэтому сразу возвращаем программный автомат в IDLE */
        ep0_state = EP0_STATE_IDLE;
        return (CSR0_TXPKTRDY | CSR0_DATAEND);
    } else {
        /* Отправлено ровно 64 байта: остаёмся в состоянии TX, чтобы
           на следующем прерывании отправить остаток данных или ZLP */
        ep0_state = EP0_STATE_TX;
        return CSR0_TXPKTRDY;
    }
}

/* Главный обработчик прерывания EP0 (вызывается при бите 0 в USB_EPINTF) */
void usb_ep0_irq_handler(void) {
    usb_select_ep(0); // Обязательно выбираем EP0 перед чтением CSR0!
    uint16_t csr0 = MUSB_CSR0;

    /* 1. Обработка завершенного STALL */
    if (csr0 & CSR0_SENTSTALL) {
        MUSB_CSR0 = 0; // Сбрасываем SENTSTALL
        ep0_state = EP0_STATE_IDLE;
        return;
    }

    /* 2. Хост прервал текущую транзакцию новым SETUP-пакетом */
    if (csr0 & CSR0_SETUPEND) {
        MUSB_CSR0 = CSR0_SERVICED_SETUPEND;
        ep0_state = EP0_STATE_IDLE;
        csr0 = MUSB_CSR0; // Перечитываем статус после сброса SETUPEND
    }

    /* 3. Конечный автомат по текущему состоянию */
    switch (ep0_state) {
        case EP0_STATE_IDLE:
            if (csr0 & CSR0_RXPKTRDY) {
                uint16_t count = (uint16_t)(WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
                if (count != 8) {
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_SENDSTALL;
                    break;
                }

                usb_setup_t setup;
                usb_fifo_read(0, &setup, 8);

                if (!handle_setup_request(&setup)) {
                    /* Запрос не поддерживается — отправляем STALL */
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_SENDSTALL;
                    ep0_state = EP0_STATE_IDLE;
                    break;
                }

                if (setup.wLength == 0) {
                    /* Транзакция без фазы данных (например, SET_ADDRESS, SET_CONFIGURATION) */
                    ep0_state = EP0_STATE_STATUS;
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_DATAEND;
                } else if (setup.bmRequestType & 0x80) {
                    /* 1. Сначала освобождаем RX буфер EP0! */
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY;
                    __DSB();

                    /* 2. Теперь пишем ответ в освобождённый TX буфер EP0 */
                    uint16_t tx_flags = ep0_prepare_tx_csr();

                    /* 3. Запускаем передачу пакета в хост */
                    MUSB_CSR0 = tx_flags;
                } else {
                    /* Host-to-Device (DATA OUT): ep0_rx_ptr и ep0_xfer_len уже заданы в ep0_start_rx() */
                    ep0_state = EP0_STATE_RX;
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY;
                }
            }
            break;

        case EP0_STATE_TX:
            /* Прерывание пришло после ACK от хоста (TXPKTRDY сбросился аппаратно) */
            if ((csr0 & CSR0_TXPKTRDY) == 0) {
                MUSB_CSR0 = ep0_prepare_tx_csr();
            }
            break;

        case EP0_STATE_RX:
            if (csr0 & CSR0_RXPKTRDY) {
                uint16_t count = (uint16_t)(WITHUSBHW_DEVICE->USB_RXCOUNT & 0x1FFF);
                if (count > ep0_xfer_len) {
                    count = ep0_xfer_len;
                }

                if (ep0_rx_ptr != NULL && count > 0) {
                    usb_fifo_read(0, ep0_rx_ptr, count);
                    ep0_rx_ptr += count;
                }
                ep0_xfer_len -= count;

                if (ep0_xfer_len == 0 || count < EP0_MAX_PACKET_SIZE) {
                    /* Все данные приняты: вызываем обработчик полученных параметров */
                    if (ep0_rx_done_cb != NULL) {
                        ep0_rx_done_cb(ep0_rx_ptr - ep0_rx_total, ep0_rx_total);
                        ep0_rx_done_cb = NULL;
                    }
                    ep0_state = EP0_STATE_STATUS;
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY | CSR0_DATAEND;
                } else {
                    MUSB_CSR0 = CSR0_SERVICED_RXPKTRDY;
                }
            }
            break;

        case EP0_STATE_STATUS:
            if (pending_dev_addr != 0) {
                WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = pending_dev_addr & 0x7F;
                __DSB();
                pending_dev_addr = 0;
            }
            ep0_state = EP0_STATE_IDLE;

            /* Если за время Status Stage уже успел прийти новый SETUP — обрабатываем сразу */
            if (MUSB_CSR0 & CSR0_RXPKTRDY) {
                usb_ep0_irq_handler();
            }
            break;
    }
}

void musb_device_init(void) {
#if 0
    /* 1. Переключаем USB0 PHY на контроллер OTG (отключаем от EHCI/OHCI) */
    WITHUSBHW_DEVICE->PHY_OTGCTL |= (1U << 0); // Bit 0: Route PHY0 to OTG

    /* 2. Принудительно задаём режим Device в регистрах управления PHY (USB_ISCR, 0x400) */
    uint32_t iscr = WITHUSBHW_DEVICE->USB_ISCR;
    iscr &= ~(0x03U << 12);
    iscr |=  (0x03U << 14); // Force ID = 1 (B-Device / Peripheral)
    iscr |=  (0x03U << 12); // Force VBUS = 1 (Valid)
    iscr |=  (1U << 16);    // Force ID enable
    iscr |=  (1U << 17);    // Force VBUS enable
    WITHUSBHW_DEVICE->USB_ISCR = iscr;
#endif
    /* 3. Включаем PIO режим (отключаем внутренний DMA MUSB) */
    MUSB_VEND0 = 0x00;

    /* 4. Сбрасываем адрес устройства */
    WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = 0;

    usb_select_ep(0);
    WITHUSBHW_DEVICE->USB_TXMAXP = 64;
    WITHUSBHW_DEVICE->USB_RXMAXP = 64;
    WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта
    WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта

    /* 5. Включаем High-Speed и подтягиваем D+ (SoftConnect) */
    MUSB_POWER = POWER_HSENAB | POWER_SOFTCONN;

    /* 6. Очищаем и разрешаем прерывания шины (RESET, SUSPEND, RESUME) и EP0 */
    WITHUSBHW_DEVICE->USB_INTUSB  = 0xFF;
    WITHUSBHW_DEVICE->USB_INTUSBE = INTUSB_RESET | INTUSB_SUSPEND | INTUSB_RESUME;

    WITHUSBHW_DEVICE->USB_EPINTF  = 0xFFFFFFFF;
    WITHUSBHW_DEVICE->USB_EPINTE  = (1U << 0); // Разрешаем прерывание только для EP0 (остальные после SET_CONFIGURATION)
#if WITHUSBDFU
	{
		static dpcobj_t dpcobj;	// DFU write support

		dpcobj_initialize(& dpcobj, dfu_poll_task, NULL, "dfu_poll_task");
		board_dpc_addentry(& dpcobj, board_dpc_coreid());
	}
#endif /* WITHUSBDFU */
#if WITHUSBDMSC
	{
		static dpcobj_t dpcobj;	// DFU write support

		dpcobj_initialize(& dpcobj, msc_poll_task, NULL, "msc_uf2_poll_task");
		board_dpc_addentry(& dpcobj, board_dpc_coreid());
	}
#endif /* WITHUSBDMSC */
}

void usb_configure_endpoints(void) {
//    uint16_t mps = connect_hs ? 512 : 64;
//    uint8_t  sz  = connect_hs ? FIFO_SZ_512 : FIFO_SZ_64;
    /* EP0 занимает 0..63 (64 байта) */
    uint16_t addr = 64;

#if WITHUSBCDCACM
    for (unsigned offset = 0; offset < WITHUSBCDCACM_N; ++ offset) {
        cdc_configure_endpoints(& addr, offset, NULL);
    }
#endif /* WITHUSBCDCACM */
#if WITHUSBDMSC
    msc_configure_endpoints(& addr, NULL);
#endif /* WITHUSBDMSC */
    /* Дальше с текущего значения addr (например, с 1280 или с 208) можно открывать Isochronous точки UAC2 */
}



void MUSB_IRQHandler(void) {
    /* Сохраняем текущий EPINDEX, если прерывание сработало поверх кода в main loop */
    uint8_t saved_epindex = usb_get_ep();

    /* 1. Считываем и сбрасываем флаги прерываний (Write-1-to-Clear) */
    uint32_t int_usb = WITHUSBHW_DEVICE->USB_INTUSB;
    uint32_t ep_intf = WITHUSBHW_DEVICE->USB_EPINTF;

    WITHUSBHW_DEVICE->USB_INTUSB = int_usb;
    WITHUSBHW_DEVICE->USB_EPINTF = ep_intf;

//    if ((int_usb & INTUSB_SOF) && g_pdev && g_pdev->pClass && g_pdev->pClass->SOF) {
//        g_pdev->pClass->SOF(g_pdev);
//    }

    /* 2. Обработка шинных событий */
    if (int_usb & INTUSB_RESET) {
        /* Хост выполнил USB Reset */
        WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = 0;

        /* Отключаем прерывания EP1..EP5 до нового SET_CONFIGURATION */
        WITHUSBHW_DEVICE->USB_EPINTE = (1U << 0);
        WITHUSBHW_DEVICE->USB_EPINTF  = 0xFFFFFFFF;
        /* Сбрасываем конечный автомат EP0 в IDLE (переменная из предыдущего шаблона) */
        ep0_state = EP0_STATE_IDLE;
        pending_dev_addr = 0;

        usb_select_ep(0);
        WITHUSBHW_DEVICE->USB_TXMAXP = 64;
        WITHUSBHW_DEVICE->USB_RXMAXP = 64;
        WITHUSBHW_DEVICE->USB_TXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта
        WITHUSBHW_DEVICE->USB_RXFIFO = make_fifo_cfg(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта

        for (uint8_t i = 0; i < MUSB_MAX_EPS; i++) {
            bulk_tx[i].busy = false;
            bulk_rx[i].busy = false;
        }
        alt_settings_reset();
        /* Примечание: здесь можно проверить (MUSB_POWER & POWER_HSMODE),
           чтобы узнать, согласовалась ли скорость High-Speed (480 Мбит/с) или Full-Speed (12 Мбит/с) */
        connect_hs = (POWER_HSMODE & MUSB_POWER);
        //PRINTF("Connect: %s\n", connect_hs ? "HS" : "FS");

//        fifo_alloc_ptr = 64; // Сбрасываем указатель распределения FIFO SRAM
//        if (g_pdev) {
//            g_pdev->dev_speed  = connect_hs ? 0 : 1; // 0 = USBD_SPEED_HIGH, 1 = USBD_SPEED_FULL
//            g_pdev->dev_config [0] = 0;
//        }
    }

    if (int_usb & INTUSB_SUSPEND) {
        /* Переход шины в энергосберегающий режим (3 мс без SOF) */
    }

    if (int_usb & INTUSB_RESUME) {
        /* Выход из Suspend */
    }

    /* 3. Обработка EP0 (бит 0 в ep_intf) */
    if (ep_intf & (1U << 0)) {
        usb_ep0_irq_handler();
    }

    /* 4. Обработка TX (IN) конечных точек EP1..EP5 (биты 1..5) */
    for (uint8_t ep = 1; ep <= 7; ep++) {
        if (ep_intf & (1U << ep)) {
        	usb_select_ep(ep);
            uint16_t txcsr = WITHUSBHW_DEVICE->USB_TXCSRHI;
            if (txcsr & TXCSR_SENTSTALL) {
                WITHUSBHW_DEVICE->USB_TXCSRHI = txcsr & ~TXCSR_SENTSTALL;
            } else {
                on_usb_ep_in_complete(ep); // Пакет доставлен, можно грузить следующий
            }
        }
    }

    /* 5. Обработка RX (OUT) конечных точек EP1..EP5 (биты 17..21) */
    for (uint8_t ep = 1; ep <= 7; ep++) {
        if (ep_intf & (1U << (ep + 16))) {
        	usb_select_ep(ep);
            uint16_t rxcsr = WITHUSBHW_DEVICE->USB_RXCSRHI;
            if (rxcsr & RXCSR_SENTSTALL) {
                WITHUSBHW_DEVICE->USB_RXCSRHI = rxcsr & ~RXCSR_SENTSTALL;
            } else if (rxcsr & RXCSR_RXPKTRDY) {
                on_usb_ep_out_ready(ep); // В FIFO есть данные для чтения через usb_ep_recv_packet()
            }
        }
    }

    /* Восстанавливаем EPINDEX */
	usb_select_ep(saved_epindex);
}
#endif
