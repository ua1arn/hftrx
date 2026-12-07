/*
 * musb_uac2.h
 * Универсальный модуль USB Audio Class 2.0 (UAC2) для MUSB:
 * поддержка двунаправленных (Control + IN + OUT) и однонаправленных (Control + IN) функций,
 * а также нескольких независимых аудиофункций.
 */

#ifndef MUSB_UAC2_H_
#define MUSB_UAC2_H_

#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UAC2_MAX_PACKET_SIZE    512U
#define UAC2_EP0_BUF_SIZE       64U
#define UAC2_IFACE_NONE         0xFFU
#define UAC2_EP_NONE            0x00U

struct uac2_inst;

/* Коллбэки аудиопотока для конкретного экземпляра аудиофункции (Voice, RTS и т.д.) */
typedef struct {
    /* Заполнение очередного микрокадра Isochronous IN (устройство -> ПК); возвращает число байт */
    uint16_t (*on_tx_fill)(struct uac2_inst *uac, uint8_t *buf, uint16_t max_len);
    /* Приём очередного микрокадра Isochronous OUT (ПК -> устройство) */
    void     (*on_rx_samples)(struct uac2_inst *uac, const uint8_t *buf, uint16_t len);
    /* Уведомление об открытии/закрытии потока (SET_INTERFACE AltSetting > 0 / == 0) */
    void     (*on_stream_state)(struct uac2_inst *uac, bool is_in, bool active);
} uac2_callbacks_t;

/* Контекст одной аудиофункции UAC2 (например, Falcon Voice или Falcon RTS) */
typedef struct uac2_inst {
    /* Номера интерфейсов (UAC2_IFACE_NONE = интерфейс отсутствует) */
    uint8_t          ac_iface;      // Audio Control Interface
    uint8_t          as_in_iface;   // Audio Streaming IN Interface (или UAC2_IFACE_NONE)
    uint8_t          as_out_iface;  // Audio Streaming OUT Interface (или UAC2_IFACE_NONE)

    /* Параметры конечных точек (UAC2_EP_NONE / mps = 0 = точка отсутствует) */
    uint8_t          ep_in;         // Номер Isochronous IN EP (без бита 0x80)
    uint8_t          ep_out;        // Номер Isochronous OUT EP (без бита 0x80)
    uint16_t         ep_in_mps;     // wMaxPacketSize для IN
    uint16_t         ep_out_mps;    // wMaxPacketSize для OUT

    /* Состояние стриминга и буферы микрокадров */
    bool             in_streaming;
    bool             out_streaming;
    uint8_t          in_pkt_buf[UAC2_MAX_PACKET_SIZE];
    uint8_t          out_pkt_buf[UAC2_MAX_PACKET_SIZE];

    /* Контекст и буфер для обработки Class-запросов топологии на EP0 */
    usb_setup_t      pending_out_setup;
    uint8_t          ep0_buf[UAC2_EP0_BUF_SIZE];

    /* Прикладные обработчики и пользовательский контекст */
    uac2_callbacks_t cb;
    void            *user_ctx;
} uac2_inst_t;

/* Инициализация аудиофункции (для однонаправленной IN-функции передавать as_out_iface = UAC2_IFACE_NONE, ep_out = 0, ep_out_mps = 0) */
void uac2_init_instance(uac2_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps);

void uac2_configure_endpoints(uint16_t *addr, void *ctx);
void uac2_set_interface(uac2_inst_t *uac, uint8_t iface_num, uint8_t alt_setting);
void uac2_reset_state(uac2_inst_t *uac);
bool uac2_handle_class_request(const usb_setup_t *setup, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC2_H_ */
