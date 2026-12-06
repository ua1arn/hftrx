/*
 * musb.c
 *
 *  Created on: Dec 6, 2026
 *      Author: Gena
 */

#include "hardware.h"
#include "formats.h"
#include "usbd_def.h"
#include <stdint.h>
#include <stdbool.h>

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

#include <stdint.h>
#include <stdbool.h>

/* Побайтовый доступ к USB_GCS (Offset 0x040) */
#define MUSB_POWER      (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 0)))
#define MUSB_DEVCTL     (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 1)))
#define MUSB_EPINDEX    (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 2)))
#define MUSB_VEND0      (*((volatile uint8_t *)((uintptr_t)&WITHUSBHW_DEVICE->USB_GCS + 3)))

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
#define MAKE_FIFO_CFG(addr_bytes, sz_code, double_buf) \
    ((((uint32_t)(addr_bytes) >> 3) << 16) | ((double_buf) ? (1U << 4) : 0U) | ((sz_code) & 0x0FU))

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

static ep0_state_t   ep0_state = EP0_STATE_IDLE;
static const uint8_t *ep0_tx_ptr = NULL;
static uint8_t       *ep0_rx_ptr = NULL;
static uint16_t      ep0_xfer_len = 0;
static uint8_t       pending_dev_addr = 0; // Адрес применяется ПОСЛЕ Status Stage!
static int 				connect_hs = 0;
/* Коллбэк, вызываемый после приёма всех байт в стадии DATA OUT (до отправки IN ZLP) */
typedef void (*ep0_rx_done_cb_t)(uint8_t *buf, uint16_t len);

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
    ep0_tx_ptr   = (const uint8_t *)data;
    ep0_xfer_len = MIN(setup->wLength, len);
    return true;
}

/* Универсальное чтение из FIFO конечной точки ep_num (поддержка невыровненного буфера) */
static void usb_fifo_read(uint8_t ep_num, void *buf, uint16_t len) {
    uint8_t *dst = (uint8_t *)buf;
    volatile uint32_t *fifo  = &WITHUSBHW_DEVICE->USB_EPFIFO[ep_num];
    volatile uint8_t  *fifo8 = (volatile uint8_t *)fifo;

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
    volatile uint32_t *fifo  = &WITHUSBHW_DEVICE->USB_EPFIFO[ep_num];
    volatile uint8_t  *fifo8 = (volatile uint8_t *)fifo;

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

#define MUSB_MAX_EPS 6 // EP0 + EP1..EP5

typedef void (*usb_bulk_tx_cb_t)(uint8_t ep_num, uint32_t sent_len);
typedef void (*usb_bulk_rx_cb_t)(uint8_t ep_num, uint8_t *buf, uint32_t recv_len);

typedef struct {
    const uint8_t   *ptr;
    uint32_t         rem_len;
    uint32_t         total_len;
    uint16_t         mps;          // MaxPacketSize (512 для HS, 64 для FS)
    bool             need_zlp;     // Нужно ли отправить ZLP в конце
    volatile bool    busy;
    usb_bulk_tx_cb_t done_cb;
} bulk_tx_state_t;

typedef struct {
    uint8_t         *buf;
    uint32_t         max_len;
    uint32_t         received;
    uint16_t         mps;
    volatile bool    busy;
    usb_bulk_rx_cb_t done_cb;
} bulk_rx_state_t;

static bulk_tx_state_t bulk_tx[MUSB_MAX_EPS];
static bulk_rx_state_t bulk_rx[MUSB_MAX_EPS];

void on_usb_ep_in_complete(uint8_t ep_num) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS) return;
    bulk_tx_state_t *tx = &bulk_tx[ep_num];

    if (!tx->busy) return;

    MUSB_EPINDEX = ep_num;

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
        tx->done_cb(ep_num, tx->total_len);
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

    MUSB_EPINDEX = ep_num;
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

    /* Освобождаем FIFO для приёма следующего пакета */
    csr &= ~(RXCSR_RXPKTRDY | RXCSR_OVERRUN | RXCSR_DATAERROR | RXCSR_SENTSTALL);
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

    /* Завершаем трансфер, если принят короткий пакет (< MPS, включая ZLP) или буфер заполнен */
    if (count < rx->mps || rx->received >= rx->max_len) {
        rx->busy = false;
        if (rx->done_cb != NULL) {
            rx->done_cb(ep_num, rx->buf, rx->received);
        }
    }
}

/* Запуск неблокирующей отправки произвольного буфера по Bulk IN */
bool usb_bulk_transmit(uint8_t ep_num, const void *data, uint32_t len, usb_bulk_tx_cb_t cb) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || bulk_tx[ep_num].busy) {
        return false;
    }

    MUSB_EPINDEX = ep_num;
    uint16_t mps = WITHUSBHW_DEVICE->USB_TXMAXP;
    if (mps == 0) {
        return false; // Конечная точка не открыта
    }

    bulk_tx_state_t *tx = &bulk_tx[ep_num];
    tx->ptr       = (const uint8_t *)data;
    tx->rem_len   = len;
    tx->total_len = len;
    tx->mps       = mps;
    /* По стандарту USB Bulk: если длина > 0 и кратна MPS, в конце нужен ZLP */
    tx->need_zlp  = (len > 0) && ((len % mps) == 0);
    tx->done_cb   = cb;
    tx->busy      = true;

    /* Отправляем первый пакет */
    uint16_t chunk = (len > mps) ? mps : (uint16_t)len;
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
bool usb_bulk_receive(uint8_t ep_num, void *buf, uint32_t max_len, usb_bulk_rx_cb_t cb) {
    if (ep_num == 0 || ep_num >= MUSB_MAX_EPS || bulk_rx[ep_num].busy) {
        return false;
    }

    MUSB_EPINDEX = ep_num;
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


/* Пользовательский обработчик SETUP-запросов (заглушка под ваши дескрипторы) */
#define MIN(a, b) (((a) < (b)) ? (a) : (b))

/* Внешняя функция из прошлого шаблона, открывающая EP1 IN / EP1 OUT */
extern void usb_configure_endpoints(void);

/* Device Descriptor (18 байт) */
static const uint8_t usb_device_desc[] = {
    0x12,       // bLength
    0x01,       // bDescriptorType (Device)
    0x00, 0x02, // bcdUSB 2.00
    0xFF,       // bDeviceClass (Vendor Specific)
    0x00,       // bDeviceSubClass
    0x00,       // bDeviceProtocol
    0x40,       // bMaxPacketSize0 (64 байта)
    0x83, 0x04, // idVendor  (0x0483 - для теста)
    0x40, 0x57, // idProduct (0x5740 - для теста)
    0x00, 0x01, // bcdDevice 1.00
    0x01,       // iManufacturer (индекс строки 1)
    0x02,       // iProduct      (индекс строки 2)
    0x00,       // iSerialNumber
    0x01        // bNumConfigurations
};

/* Configuration + Interface + 2 Endpoint Descriptors (32 байта) */
/* Внимание: wMaxPacketSize для Bulk ниже задан 512 (0x00, 0x02) для High-Speed.
   Если устройство работает на Full-Speed, замените на 64 (0x40, 0x00) */
static const uint8_t usb_config_desc[] = {
    /* Configuration Descriptor (9 байт) */
    0x09, 0x02, 0x20, 0x00, 0x01, 0x01, 0x00, 0x80, 0x32,
    /* Interface Descriptor (9 байт) */
    0x09, 0x04, 0x00, 0x00, 0x02, 0xFF, 0x00, 0x00, 0x00,
    /* Endpoint 1 IN Descriptor (7 байт) */
    0x07, 0x05, 0x81, 0x02, 0x00, 0x02, 0x00,
    /* Endpoint 1 OUT Descriptor (7 байт) */
    0x07, 0x05, 0x01, 0x02, 0x00, 0x02, 0x00
};

/* String Descriptors (UTF-16LE) */
static const uint8_t usb_str_lang[]    = { 0x04, 0x03, 0x09, 0x04 }; // English (US)
static const uint8_t usb_str_manuf[]   = { 0x12, 0x03, 'A',0,'l',0,'l',0,'w',0,'i',0,'n',0,'n',0,'e',0,'r',0 };
static const uint8_t usb_str_product[] = { 0x16, 0x03, 'B',0,'a',0,'r',0,'e',0,'M',0,'e',0,'t',0,'a',0,'l',0,'U',0,'S',0,'B',0 };

/* Буфер для коротких ответов (например, GET_STATUS = 2 байта) */
static uint8_t ep0_ctrl_buf[8];
static uint8_t current_config = 0;

#define MIN(a, b) (((a) < (b)) ? (a) : (b))

/* Внешняя функция из прошлого шаблона, открывающая EP1 IN / EP1 OUT */
extern void usb_configure_endpoints(void);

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
                        MUSB_EPINDEX = ep_num;
                        if (is_in) {
                            WITHUSBHW_DEVICE->USB_TXCSRHI &= ~TXCSR_SENDSTALL;
                            WITHUSBHW_DEVICE->USB_TXCSRHI |= TXCSR_CLRDATATOG;
                        } else {
                            WITHUSBHW_DEVICE->USB_RXCSRHI &= ~RXCSR_SENDSTALL;
                            WITHUSBHW_DEVICE->USB_RXCSRHI |= RXCSR_CLRDATATOG;
                        }
                        MUSB_EPINDEX = 0; // Возвращаем индекс на EP0!
                    }
                }
                return true;

            case 0x05: /* SET_ADDRESS */
                /* Сохраняем адрес. Он запишется в FIFO[0].USB_TXFADDR в фазе EP0_STATE_STATUS! */
                pending_dev_addr = (uint8_t)(setup->wValue & 0x7F);
                return true;

            case 0x06: /* GET_DESCRIPTOR */
            {
                uint8_t desc_type  = (uint8_t)(setup->wValue >> 8);
                uint8_t desc_index = (uint8_t)(setup->wValue & 0xFF);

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

            case 0x08: /* GET_CONFIGURATION */
                ep0_ctrl_buf[0] = current_config;
            	return ep0_start_tx(setup, ep0_ctrl_buf, 1);

            case 0x09: /* SET_CONFIGURATION */
                current_config = (uint8_t)(setup->wValue & 0xFF);
                if (current_config == 1) {
                    usb_configure_endpoints(); // Открываем EP1 IN и EP1 OUT
                    MUSB_EPINDEX = 0;          // Обязательно возвращаем EPINDEX = 0!
                }
                return true;

            case 0x0A: /* GET_INTERFACE */
                ep0_ctrl_buf[0] = 0;
            	return ep0_start_tx(setup, ep0_ctrl_buf, 1);

            case 0x0B: /* SET_INTERFACE */
                return true;
        }
    }

    /* 2. Здесь можно добавить обработку Class/Vendor запросов (например, CDC SET_LINE_CODING) */
    if (req_type == 0x20 || req_type == 0x40) {
        // Если запрос с DATA OUT (хост шлет параметры), задайте:
        // ep0_rx_ptr = my_ctrl_rx_buffer;
        // return true;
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
    MUSB_EPINDEX = 0; // Обязательно выбираем EP0 перед чтением CSR0!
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

    MUSB_EPINDEX = 0;
    WITHUSBHW_DEVICE->USB_TXMAXP = 64;
    WITHUSBHW_DEVICE->USB_RXMAXP = 64;
    WITHUSBHW_DEVICE->USB_TXFIFO = MAKE_FIFO_CFG(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта
    WITHUSBHW_DEVICE->USB_RXFIFO = MAKE_FIFO_CFG(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта

    /* 5. Включаем High-Speed и подтягиваем D+ (SoftConnect) */
    MUSB_POWER = POWER_HSENAB | POWER_SOFTCONN;

    /* 6. Очищаем и разрешаем прерывания шины (RESET, SUSPEND, RESUME) и EP0 */
    WITHUSBHW_DEVICE->USB_INTUSB  = 0xFF;
    WITHUSBHW_DEVICE->USB_INTUSBE = INTUSB_RESET | INTUSB_SUSPEND | INTUSB_RESUME;

    WITHUSBHW_DEVICE->USB_EPINTF  = 0xFFFFFFFF;
    WITHUSBHW_DEVICE->USB_EPINTE  = (1U << 0); // Разрешаем прерывание только для EP0 (остальные после SET_CONFIGURATION)
}

/* Настройка одной TX (IN) конечной точки */
void usb_ep_in_open(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso) {
    MUSB_EPINDEX = ep_num;

    WITHUSBHW_DEVICE->USB_TXMAXP = max_pkt_size;
    WITHUSBHW_DEVICE->USB_TXFIFO = MAKE_FIFO_CFG(fifo_addr_bytes, fifo_sz_code, false);

    uint16_t csr = TXCSR_MODE | TXCSR_CLRDATATOG | TXCSR_FLUSHFIFO;
    if (is_iso) {
        csr |= TXCSR_ISO;
    }
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr;
    WITHUSBHW_DEVICE->USB_TXCSRHI = csr; // Повторная запись нужна при Double Buffering для сброса обоих банков

    /* Разрешаем TX прерывание для ep_num (младшие 16 бит USB_EPINTE) */
    WITHUSBHW_DEVICE->USB_EPINTE |= (1U << ep_num);
}

/* Настройка одной RX (OUT) конечной точки */
void usb_ep_out_open(uint8_t ep_num, uint16_t max_pkt_size, uint16_t fifo_addr_bytes, uint8_t fifo_sz_code, bool is_iso) {
    MUSB_EPINDEX = ep_num;

    WITHUSBHW_DEVICE->USB_RXMAXP = max_pkt_size;
    WITHUSBHW_DEVICE->USB_RXFIFO = MAKE_FIFO_CFG(fifo_addr_bytes, fifo_sz_code, false);

    /* Если точка использует тот же номер, что и TX, сбрасываем бит TXCSR_MODE */
    WITHUSBHW_DEVICE->USB_TXCSRHI &= ~TXCSR_MODE;

    uint16_t csr = RXCSR_CLRDATATOG | RXCSR_FLUSHFIFO;
    if (is_iso) {
        csr |= RXCSR_ISO;
    }
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;
    WITHUSBHW_DEVICE->USB_RXCSRHI = csr;

    /* Разрешаем RX прерывание для ep_num (старшие 16 бит USB_EPINTE) */
    WITHUSBHW_DEVICE->USB_EPINTE |= (1U << (ep_num + 16));
}

void usb_configure_endpoints(void) {
    uint16_t mps = connect_hs ? 512 : 64;
    uint8_t  sz  = connect_hs ? FIFO_SZ_512 : FIFO_SZ_64;

    /* EP0 занимает 0..63 байт */
    usb_ep_in_open(1, mps, 64, sz, false);
    usb_ep_out_open(1, mps, 64 + mps, sz, false);
}


/* Отправка одного пакета в хост (возвращает false, если FIFO занято предыдущим пакетом) */
bool usb_ep_send_packet(uint8_t ep_num, const void *data, uint16_t len) {
    MUSB_EPINDEX = ep_num;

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
    MUSB_EPINDEX = ep_num;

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

void MUSB_IRQHandler(void) {
    /* Сохраняем текущий EPINDEX, если прерывание сработало поверх кода в main loop */
    uint8_t saved_epindex = MUSB_EPINDEX;

    /* 1. Считываем и сбрасываем флаги прерываний (Write-1-to-Clear) */
    uint32_t int_usb = WITHUSBHW_DEVICE->USB_INTUSB;
    uint32_t ep_intf = WITHUSBHW_DEVICE->USB_EPINTF;

    WITHUSBHW_DEVICE->USB_INTUSB = int_usb;
    WITHUSBHW_DEVICE->USB_EPINTF = ep_intf;

    /* 2. Обработка шинных событий */
    if (int_usb & INTUSB_RESET) {
        /* Хост выполнил USB Reset */
        WITHUSBHW_DEVICE->FIFO[0].USB_TXFADDR = 0;

        /* Отключаем прерывания EP1..EP5 до нового SET_CONFIGURATION */
        WITHUSBHW_DEVICE->USB_EPINTE = (1U << 0);

        /* Сбрасываем конечный автомат EP0 в IDLE (переменная из предыдущего шаблона) */
        ep0_state = EP0_STATE_IDLE;
        pending_dev_addr = 0;

        MUSB_EPINDEX = 0;
        WITHUSBHW_DEVICE->USB_TXMAXP = 64;
        WITHUSBHW_DEVICE->USB_RXMAXP = 64;
        WITHUSBHW_DEVICE->USB_TXFIFO = MAKE_FIFO_CFG(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта
        WITHUSBHW_DEVICE->USB_RXFIFO = MAKE_FIFO_CFG(0, FIFO_SZ_64, false); // Адрес 0, размер 64 байта

        for (uint8_t i = 0; i < MUSB_MAX_EPS; i++) {
            bulk_tx[i].busy = false;
            bulk_rx[i].busy = false;
        }

        /* Примечание: здесь можно проверить (MUSB_POWER & POWER_HSMODE),
           чтобы узнать, согласовалась ли скорость High-Speed (480 Мбит/с) или Full-Speed (12 Мбит/с) */
        connect_hs = (POWER_HSMODE & MUSB_POWER);
        PRINTF("Connect: %s\n", connect_hs ? "HS" : "FS");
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
    for (uint8_t ep = 1; ep <= 8; ep++) {
        if (ep_intf & (1U << ep)) {
            MUSB_EPINDEX = ep;
            uint16_t txcsr = WITHUSBHW_DEVICE->USB_TXCSRHI;
            if (txcsr & TXCSR_SENTSTALL) {
                WITHUSBHW_DEVICE->USB_TXCSRHI = txcsr & ~TXCSR_SENTSTALL;
            } else {
                on_usb_ep_in_complete(ep); // Пакет доставлен, можно грузить следующий
            }
        }
    }

    /* 5. Обработка RX (OUT) конечных точек EP1..EP5 (биты 17..21) */
    for (uint8_t ep = 1; ep <= 8; ep++) {
        if (ep_intf & (1U << (ep + 16))) {
            MUSB_EPINDEX = ep;
            uint16_t rxcsr = WITHUSBHW_DEVICE->USB_RXCSRHI;
            if (rxcsr & RXCSR_SENTSTALL) {
                WITHUSBHW_DEVICE->USB_RXCSRHI = rxcsr & ~RXCSR_SENTSTALL;
            } else if (rxcsr & RXCSR_RXPKTRDY) {
                on_usb_ep_out_ready(ep); // В FIFO есть данные для чтения через usb_ep_recv_packet()
            }
        }
    }

    /* Восстанавливаем EPINDEX */
    MUSB_EPINDEX = saved_epindex;
}
