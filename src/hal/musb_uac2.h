/*
 * musb_uac2.h
 * Модуль USB Audio Class 2.0 (UAC2) для MUSB с контекстом uac2_inst_t
 */

#ifndef MUSB_UAC2_H_
#define MUSB_UAC2_H_

#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UAC2_MAX_PACKET_SIZE    512U

typedef struct {
    /* Конфигурация интерфейсов и конечных точек */
    uint8_t  ac_iface;          // Audio Control Interface (например, 2)
    uint8_t  as_in_iface;       // Audio Streaming IN Interface (RX Voice, например, 3)
    uint8_t  as_out_iface;      // Audio Streaming OUT Interface (TX Voice, например, 4)
    uint8_t  ep_in;             // Номер Isochronous IN EP (без 0x80)
    uint8_t  ep_out;            // Номер Isochronous OUT EP (без 0x80)
    uint16_t ep_in_mps;         // wMaxPacketSize для IN (например, 392)
    uint16_t ep_out_mps;        // wMaxPacketSize для OUT (например, 150)

    /* Состояние Audio Control */
    uint32_t sample_rate;       // Текущая частота дискретизации (48000 / 96000)
    uint8_t  clock_valid;       // 1 = тактовый генератор валиден
    uint8_t  mute_in;           // Mute для входа (микрофон/приёмник)
    uint8_t  mute_out;          // Mute для выхода (динамик/передатчик)
    int16_t  vol_in;            // Громкость IN (в единицах 1/256 дБ)
    int16_t  vol_out;           // Громкость OUT (в единицах 1/256 дБ)
    uint8_t  ctrl_rx_buf[16];   // Временный буфер для приёма параметров EP0 DATA OUT

    /* Состояние потоков и буферы микрокадров */
    bool     in_streaming;      // true, если as_in_iface переключён в AltSetting > 0
    bool     out_streaming;     // true, если as_out_iface переключён в AltSetting > 0
    uint8_t  in_pkt_buf[UAC2_MAX_PACKET_SIZE];
    uint8_t  out_pkt_buf[UAC2_MAX_PACKET_SIZE];
} uac2_inst_t;

void uac2_init_instance(uac2_inst_t *uac,
                        uint8_t ac_iface, uint8_t as_in_iface, uint8_t as_out_iface,
                        uint8_t ep_in, uint16_t ep_in_mps,
                        uint8_t ep_out, uint16_t ep_out_mps,
                        uint32_t default_sample_rate);

void uac2_configure_endpoints(uint16_t *addr, void *ctx);
void uac2_set_interface(uac2_inst_t *uac, uint8_t iface_num, uint8_t alt_setting);
bool uac2_handle_class_request(const usb_setup_t *setup, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MUSB_UAC2_H_ */
