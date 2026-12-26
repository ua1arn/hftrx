/*
 * tci_lwip_server.h - Public API, stream structures, TX ring buffer config,
 * runtime diagnostics counters, and hardware hooks for the TCI v2.1 WebSocket
 * server over LwIP Raw API.
 */

#ifndef TCI_LWIP_SERVER_H
#define TCI_LWIP_SERVER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "lwip/err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Server configuration defaults */
#define TCI_PORT             50001U
#define TCI_MAX_CLIENTS      4U
#define TCI_MAX_RX           2U
#define TCI_RX_BUF_SIZE      4096U
#define TCI_CMD_BUF_SIZE     256U

/* Per-receiver lock-free SPSC ring buffer size for streamed TX audio (power of 2) */
#define TCI_TX_RING_SIZE     16384U

/* TCI binary stream header (64 bytes, little-endian) + sample payload */
typedef struct __attribute__((packed)) {
    uint32_t receiver;    /* receiver index (0, 1, ...) */
    uint32_t sample_rate; /* sample rate in Hz */
    uint32_t format;      /* sample format (SampleType enum) */
    uint32_t codec;       /* compression codec (unused, always 0) */
    uint32_t crc;         /* checksum (unused, always 0) */
    uint32_t length;      /* number of samples in this block */
    uint32_t type;        /* stream type (IQ, RX audio, TX audio, line out) */
    uint32_t channels;    /* channel count */
    uint32_t count;       /* packet sequence counter */
    uint32_t reserv[7];   /* reserved fields, must be zero */
    uint8_t  data[16384]; /* interleaved sample payload */
} tci_stream_block_t;

/* Runtime diagnostic statistics snapshot */
typedef struct {
    uint32_t active_clients;               /* currently connected WebSocket clients */
    uint32_t commands_received;            /* total complete commands parsed (delimited by ';') */
    uint32_t commands_handled;             /* commands matched and applied */
    uint32_t commands_unknown;             /* unrecognized or invalid commands ignored */
    uint32_t tx_bytes_received[TCI_MAX_RX];/* unmasked TX audio bytes written to ring */
    uint32_t tx_ring_overflows[TCI_MAX_RX];/* overflow events (dropped bytes) per receiver */
    uint32_t tx_bytes_dropped[TCI_MAX_RX]; /* total TX audio bytes dropped on overflow */
} tci_server_stats_t;

/* Initialize TCP listener on TCI_PORT using LwIP Raw API */
err_t tci_server_init(void);

/* Broadcast a 64-byte TCI stream header followed by raw sample bytes */
err_t tci_broadcast_stream(uint32_t rx, uint32_t sample_rate, uint32_t format,
                           uint32_t stream_type, uint32_t channels,
                           uint32_t sample_count, const void *samples,
                           size_t sample_bytes);

/* Read unmasked TX audio bytes from the streaming SPSC ring buffer (ISR/DSP safe) */
size_t tci_tx_audio_read(uint32_t rx, uint8_t *dst, size_t max_len);

/* Return number of unread TX audio bytes currently queued in the ring buffer */
size_t tci_tx_audio_available(uint32_t rx);

/* Copy current runtime diagnostic counters into *out */
void tci_server_get_stats(tci_server_stats_t *out);

/* Reset cumulative counters while preserving current active_clients count */
void tci_server_reset_stats(void);

/* Compute Base64(SHA1("<client_key>258EAFA5-E914-47DA-95CA-C5AB0DC85B11")) */
void ws_compute_accept(const char *client_key, char out_b64[32]);

/* Transceiver hardware integration hooks (implemented by application or weak stubs) */
void trx_hw_set_vfo(uint32_t rx, uint32_t vfo_idx, uint64_t freq_hz);
void trx_hw_set_mod(uint32_t rx, const char *mod);
void trx_hw_set_ptt(uint32_t rx, bool tx_on);
void trx_hw_set_rit_enable(uint32_t rx, bool enable);
void trx_hw_set_rit_offset(uint32_t rx, int32_t offset_hz);
void trx_hw_set_xit_enable(uint32_t rx, bool enable);
void trx_hw_set_xit_offset(uint32_t rx, int32_t offset_hz);
void trx_hw_set_split_enable(uint32_t rx, bool enable);
void trx_hw_set_drive(uint32_t rx, uint32_t drive_pct);
void trx_hw_set_tune(uint32_t rx, bool enable);
void trx_hw_set_rx_filter_band(uint32_t rx, int32_t low_hz, int32_t high_hz);
void trx_hw_push_tx_audio(uint32_t rx, const uint8_t *payload, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* TCI_LWIP_SERVER_H */
