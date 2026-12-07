/*
 * musb_uac1.h
 * Универсальный модуль USB Audio Class 1.0 (UAC1) для MUSB с контекстом uac1_inst_t:
 * поддержка двунаправленных (Control + IN + OUT) и однонаправленных (Control + IN) функций.
 */

#ifndef MUSB_UAC1_H_
#define MUSB_UAC1_H_

#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UAC1_MAX_PACKET_SIZE    512U
#define UAC1_EP0_BUF_SIZE       64U
#define UAC1_IFACE_NONE         0xFFU
#define UAC1_EP_NONE            0x00U

struct uac1_inst;

/* Коллбэки аудиопотока для конкретного экземпляра UAC1 */
typedef struct {
    /* Заполнение очередного кадра Isochronous IN (устройство -> ПК); возвращает число байт */
    uint16_t (*on_tx_fill)(struct uac1_inst *uac, uint8_t *buf, uint16_t max_len);
    /* Приём очередного кадра Isochronous OUT (ПК -> устройство) */
    void     (*on_rx_samples)(struct uac1_inst *uac, const uint8_t *buf, uint16_t len);
    /* Уведомление об открытии/закрытии потока (SET_INTERFACE AltSetting > 0 / == 0) */
    void     (*on_stream_state)(struct uac1_inst *uac, bool is_in, bool active);
} uac1_callbacks_t;

/* Контекст одной аудиофункции UAC1 */
typedef struct uac1_inst {
    /* Номера интерфейсов (UAC1_IFACE_NONE = интерфейс отсутствует) */
    uint8_t          ac_iface;      // Audio Control Interface
    uint8_t          as_in_iface;   // Audio Streaming IN Interface (или UAC1_IFACE_NONE)
    uint8_t          as_out_iface;  // Audio Streaming OUT Interface (или UAC1_IFACE_NONE)

    /* Параметры конечных точек (UAC1_EP_NONE / mps = 0 = точка отсутствует) */
    uint8_t          ep_in;         // Номер Isochronous IN EP (без бита 0x80)
    uint8_t          ep_out;        // Номер Isochronous OUT EP (без бита 0x80)
    uint16_t         ep_in_mps;     // wMaxPacketSize для IN
    uint16_t         ep_out_mps;    // wMaxPacketSize для OUT

    /* Состояние стриминга и буферы кадров */
    bool             in_streaming;
    bool             out_streaming;
    uint8_t          in_pkt_buf[UAC1_MAX_PACKET_SIZE];
    uint8_t          out_pkt_buf[UAC1_MAX_PACKET_SIZE];

    /* Контекст и буфер для обработки Class-запросов топологии и конечных точек на EP0 */
    usb_setup_t      pending_out_setup;
    uint8_t          ep0_buf[UAC1_EP0_BUF_SIZE];

    /* Прикладные обработчики и пользовательский контекст */
    uac1_callbacks_t cb;
    void            *user_ctx;
} uac1_inst_t;

void uac1_init_instance(uac1_inst_t *uac,
                        uint8_t ac_iface,
                        uint8_t as_in_iface,  uint8_t ep_in,  uint16_t ep_in_mps,
                        uint8_t as_out_iface, uint8_t ep_out, uint16_t ep_out_mps);

void uac1_configure_endpoints(uint16_t *addr, void *ctx);
void uac1_set_interface(uac1_inst_t *uac, uint8_t iface_num, uint8_t alt_setting);
void uac1_reset_state(uac1_inst_t *uac);
bool uac1_handle_class_request(const usb_setup_t *setup, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC1_H_ */
