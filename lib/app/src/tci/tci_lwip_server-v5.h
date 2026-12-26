#ifndef TCI_LWIP_SERVER_V5_H
#define TCI_LWIP_SERVER_V5_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "lwip/err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TCI_PORT                 50001U
#define TCI_MAX_CLIENTS          4U
#define TCI_MAX_RX               2U
#define TCI_RX_BUF_SIZE          2048U
#define TCI_CMD_BUF_SIZE         256U
#define TCI_INIT_BUF_SIZE        1536U

/* Ring buffer sizes must be powers of two */
#define TCI_TX_RING_SIZE         16384U
#define TCI_RX_AUDIO_RING_SIZE   16384U

/* Default RX audio stream format: 48 kHz, stereo float32, 512 stereo frames = 4096 bytes */
#define TCI_AUDIO_SAMPLE_RATE    48000U
#define TCI_AUDIO_CHANNELS       2U
#define TCI_AUDIO_FORMAT_FLOAT32 3U
#define TCI_AUDIO_FRAME_PAIRS    512U
#define TCI_AUDIO_BLOCK_FLOATS   (TCI_AUDIO_FRAME_PAIRS * TCI_AUDIO_CHANNELS)
#define TCI_AUDIO_BLOCK_BYTES    (TCI_AUDIO_BLOCK_FLOATS * sizeof(float))

/* TCI binary stream types */
#define TCI_STREAM_IQ            0U
#define TCI_STREAM_RX_AUDIO      1U
#define TCI_STREAM_TX_AUDIO      2U
#define TCI_STREAM_TX_CHRONO     3U

#define TCI_SAMPLE_FMT_FLOAT32  3U
#define TCI_IQ_BLOCK_PAIRS      1024U
#define TCI_IQ_BLOCK_BYTES      (TCI_IQ_BLOCK_PAIRS * 2U * sizeof(float)) /* 8192 bytes */
#define TCI_IQ_RING_SIZE        32768U /* Must be a power of two */

/* TCI binary stream header (64 bytes, little-endian) + sample payload */
typedef struct __attribute__((packed)) {
    uint32_t receiver;    /* receiver index (0, 1, ...) */
    uint32_t sample_rate; /* sample rate in Hz */
    uint32_t format;      /* sample format (SampleType enum) */
    uint32_t codec;       /* compression codec (unused, always 0) */
    uint32_t crc;         /* checksum (unused, always 0) */
    uint32_t length;      /* number of scalar samples in this block */
    uint32_t type;        /* stream type (IQ, RX audio, TX audio) */
    uint32_t channels;    /* channel count */
    uint32_t count;       /* packet sequence counter */
    uint32_t reserv[7];   /* reserved fields, must be zero */
    uint8_t  data[16384]; /* interleaved sample payload */
} tci_stream_block_t;

/* Runtime diagnostics counters */
typedef struct {
    uint32_t active_clients;
    uint32_t commands_received;
    uint32_t commands_handled;
    uint32_t commands_unknown;
    uint64_t tx_bytes_received[TCI_MAX_RX];
    uint32_t tx_ring_overflows[TCI_MAX_RX];
    uint64_t tx_bytes_dropped[TCI_MAX_RX];
    uint64_t rx_audio_bytes_pushed[TCI_MAX_RX];
    uint32_t rx_audio_ring_overflows[TCI_MAX_RX];
    uint64_t rx_audio_bytes_dropped[TCI_MAX_RX];
    uint32_t rx_audio_frames_sent[TCI_MAX_RX];
} tci_server_stats_t;

/* Public server API (LwIP execution context unless noted) */
err_t  tci_server_init(void);
void   tci_server_poll(void);
err_t  tci_broadcast_stream(uint32_t rx, uint32_t sample_rate, uint32_t format,
                            uint32_t stream_type, uint32_t channels,
                            uint32_t sample_count, const void *samples, size_t sample_bytes);
void   ws_compute_accept(const char *client_key, char out_b64[32]);

/* TX audio ring buffer consumer API (client -> radio) */
size_t tci_tx_audio_available(uint32_t rx);
size_t tci_tx_audio_read(uint32_t rx, uint8_t *dst, size_t max_len);

/* RX audio ring buffer producer API (radio DMA/DSP -> server, single-producer safe) */
size_t tci_rx_audio_push(uint32_t rx, const void *data, size_t len);
size_t tci_rx_audio_available(uint32_t rx);

/* Diagnostics API */
void   tci_server_get_stats(tci_server_stats_t *out_stats);
void   tci_server_reset_stats(void);

/* Transceiver hardware integration hooks */
void trx_hw_set_vfo(uint32_t rx, uint32_t vfo_idx, uint64_t freq_hz);
void trx_hw_set_mod(uint32_t rx, const char *mod);
void trx_hw_set_rx_filter(uint32_t rx, int32_t low_hz, int32_t high_hz);
void trx_hw_set_rit_enable(uint32_t rx, bool enable);
void trx_hw_set_rit_offset(uint32_t rx, int32_t offset_hz);
void trx_hw_set_xit_enable(uint32_t rx, bool enable);
void trx_hw_set_xit_offset(uint32_t rx, int32_t offset_hz);
void trx_hw_set_split_enable(uint32_t rx, bool enable);
void trx_hw_set_drive(uint32_t rx, uint32_t power_pct);
void trx_hw_set_tune(uint32_t rx, bool tune_on);
void trx_hw_set_ptt(uint32_t rx, bool tx_on);
void trx_hw_set_audio_stream(uint32_t rx, bool enable);

/* Optional stub test tone poll helpers (call before tci_server_poll()) */
void trx_hw_stubs_poll_audio(void);
void trx_hw_stubs_poll_iq(void);

/* Radio-initiated state notifications (call from the LwIP main loop context) */
void tci_notify_vfo(uint32_t rx, uint32_t vfo_idx, uint64_t freq_hz);
void tci_notify_mod(uint32_t rx, const char *mod);
void tci_notify_ptt(uint32_t rx, bool tx_on);
void tci_notify_split(uint32_t rx, bool enable);
/* Additional radio-initiated state notifications (call from the LwIP main loop context) */
void tci_notify_rit_enable(uint32_t rx, bool enable);
void tci_notify_rit_offset(uint32_t rx, int32_t offset_hz);
void tci_notify_xit_enable(uint32_t rx, bool enable);
void tci_notify_xit_offset(uint32_t rx, int32_t offset_hz);
void tci_notify_drive(uint32_t rx, uint32_t drive_pct);
void tci_notify_tune(uint32_t rx, bool tune_on);
void tci_notify_rx_filter(uint32_t rx, int32_t low_hz, int32_t high_hz);

/* IQ stream hardware hooks and producer API (radio DMA/DSP -> server, single-producer safe) */
void   trx_hw_set_iq_stream(uint32_t rx, bool enable);
void   trx_hw_set_iq_samplerate(uint32_t sample_rate_hz);
size_t tci_iq_push(uint32_t rx, const void *iq_bytes, size_t len);
size_t tci_iq_available(uint32_t rx);

#ifdef __cplusplus
}
#endif

#endif /* TCI_LWIP_SERVER_V5_H */
