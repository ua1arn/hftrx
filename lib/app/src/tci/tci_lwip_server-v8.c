#include "tci_lwip_server-v5.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "lwip/tcp.h"

#define TCI_TX_RING_MASK       (TCI_TX_RING_SIZE - 1U)
#define TCI_RX_AUDIO_RING_MASK (TCI_RX_AUDIO_RING_SIZE - 1U)
#define WS_GUID                "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

/* ============================================================================
 * Standalone SHA-1 and Base64 for RFC 6455 Sec-WebSocket-Accept
 * ============================================================================ */

static uint32_t sha1_rotl32(uint32_t x, uint32_t n)
{
    return (x << n) | (x >> (32U - n));
}

static void sha1_transform(uint32_t state[5], const uint8_t block[64])
{
    uint32_t w[80];
    for (size_t i = 0U; i < 16U; ++i) {
        w[i] = ((uint32_t)block[i * 4U] << 24) |
               ((uint32_t)block[i * 4U + 1U] << 16) |
               ((uint32_t)block[i * 4U + 2U] << 8) |
               ((uint32_t)block[i * 4U + 3U]);
    }
    for (size_t i = 16U; i < 80U; ++i) {
        w[i] = sha1_rotl32(w[i - 3U] ^ w[i - 8U] ^ w[i - 14U] ^ w[i - 16U], 1U);
    }

    uint32_t a = state[0];
    uint32_t b = state[1];
    uint32_t c = state[2];
    uint32_t d = state[3];
    uint32_t e = state[4];

    for (size_t i = 0U; i < 80U; ++i) {
        uint32_t f = 0U;
        uint32_t k = 0U;
        if (i < 20U) {
            f = (b & c) | ((~b) & d);
            k = 0x5A827999U;
        } else if (i < 40U) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1U;
        } else if (i < 60U) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCU;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6U;
        }
        uint32_t temp = sha1_rotl32(a, 5U) + f + e + k + w[i];
        e = d;
        d = c;
        c = sha1_rotl32(b, 30U);
        b = a;
        a = temp;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

static void sha1_compute(const uint8_t *data, size_t len, uint8_t digest[20])
{
    uint32_t state[5] = {
        0x67452301U,
        0xEFCDAB89U,
        0x98BADCFEU,
        0x10325476U,
        0xC3D2E1F0U
    };

    size_t offset = 0U;
    while (len - offset >= 64U) {
        sha1_transform(state, data + offset);
        offset += 64U;
    }

    uint8_t tail[128];
    memset(tail, 0, sizeof(tail));
    size_t rem = len - offset;
    if (rem > 0U) {
        memcpy(tail, data + offset, rem);
    }
    tail[rem] = 0x80U;

    size_t padded_len = (rem < 56U) ? 64U : 128U;
    uint64_t bit_len = (uint64_t)len * 8ULL;
    for (size_t i = 0U; i < 8U; ++i) {
        tail[padded_len - 1U - i] = (uint8_t)((bit_len >> (i * 8U)) & 0xFFULL);
    }

    sha1_transform(state, tail);
    if (padded_len == 128U) {
        sha1_transform(state, tail + 64U);
    }

    for (size_t i = 0U; i < 5U; ++i) {
        digest[i * 4U]      = (uint8_t)((state[i] >> 24) & 0xFFU);
        digest[i * 4U + 1U] = (uint8_t)((state[i] >> 16) & 0xFFU);
        digest[i * 4U + 2U] = (uint8_t)((state[i] >> 8) & 0xFFU);
        digest[i * 4U + 3U] = (uint8_t)(state[i] & 0xFFU);
    }
}

static void base64_encode(const uint8_t *in, size_t in_len, char *out, size_t out_size)
{
    static const char tbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0U;
    size_t i = 0U;

    while (i < in_len && o + 4U < out_size) {
        size_t rem = in_len - i;
        uint32_t oct_a = in[i];
        uint32_t oct_b = (rem > 1U) ? in[i + 1U] : 0U;
        uint32_t oct_c = (rem > 2U) ? in[i + 2U] : 0U;
        uint32_t triple = (oct_a << 16) | (oct_b << 8) | oct_c;

        out[o++] = tbl[(triple >> 18) & 0x3FU];
        out[o++] = tbl[(triple >> 12) & 0x3FU];
        out[o++] = (rem > 1U) ? tbl[(triple >> 6) & 0x3FU] : '=';
        out[o++] = (rem > 2U) ? tbl[triple & 0x3FU] : '=';
        i += (rem >= 3U) ? 3U : rem;
    }
    if (out_size > 0U) {
        out[o] = '\0';
    }
}

void ws_compute_accept(const char *client_key, char out_b64[32])
{
    char combined[128];
    int n = snprintf(combined, sizeof(combined), "%s%s",
                     (client_key != NULL) ? client_key : "", WS_GUID);
    if (n < 0) {
        out_b64[0] = '\0';
        return;
    }
    size_t msg_len = ((size_t)n < sizeof(combined)) ? (size_t)n : (sizeof(combined) - 1U);
    uint8_t digest[20];
    sha1_compute((const uint8_t *)combined, msg_len, digest);
    base64_encode(digest, sizeof(digest), out_b64, 32U);
}

/* ============================================================================
 * SPSC ring buffers for TX audio (client -> radio) and RX audio (radio -> client)
 * ============================================================================ */

typedef struct {
    uint8_t           buf[TCI_TX_RING_SIZE];
    volatile uint32_t head;
    volatile uint32_t tail;
} tci_tx_ring_t;

typedef struct {
    uint8_t           buf[TCI_RX_AUDIO_RING_SIZE];
    volatile uint32_t head;
    volatile uint32_t tail;
} tci_rx_audio_ring_t;

static tci_tx_ring_t       g_tx_rings[TCI_MAX_RX];
static tci_rx_audio_ring_t g_rx_audio_rings[TCI_MAX_RX];
static tci_server_stats_t  g_stats;

static void tci_tx_ring_write_byte(uint32_t rx, uint8_t value)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    tci_tx_ring_t *r = &g_tx_rings[rx];
    uint32_t head = r->head;
    uint32_t next = (head + 1U) & TCI_TX_RING_MASK;
    g_stats.tx_bytes_received[rx]++;
    if (next == r->tail) {
        g_stats.tx_ring_overflows[rx]++;
        g_stats.tx_bytes_dropped[rx]++;
        return;
    }
    r->buf[head] = value;
    r->head = next;
}

size_t tci_tx_audio_available(uint32_t rx)
{
    if (rx >= TCI_MAX_RX) {
        return 0U;
    }
    const tci_tx_ring_t *r = &g_tx_rings[rx];
    return (size_t)((r->head - r->tail) & TCI_TX_RING_MASK);
}

size_t tci_tx_audio_read(uint32_t rx, uint8_t *dst, size_t max_len)
{
    if (rx >= TCI_MAX_RX || dst == NULL || max_len == 0U) {
        return 0U;
    }
    tci_tx_ring_t *r = &g_tx_rings[rx];
    size_t count = 0U;
    while (count < max_len && r->tail != r->head) {
        dst[count++] = r->buf[r->tail];
        r->tail = (r->tail + 1U) & TCI_TX_RING_MASK;
    }
    return count;
}

/* Push interleaved RX audio bytes from DMA/DSP context into the ring buffer */
size_t tci_rx_audio_push(uint32_t rx, const void *data, size_t len)
{
    if (rx >= TCI_MAX_RX || data == NULL || len == 0U) {
        return 0U;
    }
    const uint8_t *src = (const uint8_t *)data;
    tci_rx_audio_ring_t *r = &g_rx_audio_rings[rx];
    uint32_t head = r->head;
    uint32_t tail = r->tail;
    size_t free_bytes = (size_t)((tail - head - 1U) & TCI_RX_AUDIO_RING_MASK);
    size_t to_write = (len <= free_bytes) ? len : free_bytes;

    for (size_t i = 0U; i < to_write; ++i) {
        r->buf[head] = src[i];
        head = (head + 1U) & TCI_RX_AUDIO_RING_MASK;
    }
    r->head = head;

    g_stats.rx_audio_bytes_pushed[rx] += (uint64_t)to_write;
    if (to_write < len) {
        g_stats.rx_audio_ring_overflows[rx]++;
        g_stats.rx_audio_bytes_dropped[rx] += (uint64_t)(len - to_write);
    }
    return to_write;
}

size_t tci_rx_audio_available(uint32_t rx)
{
    if (rx >= TCI_MAX_RX) {
        return 0U;
    }
    const tci_rx_audio_ring_t *r = &g_rx_audio_rings[rx];
    return (size_t)((r->head - r->tail) & TCI_RX_AUDIO_RING_MASK);
}

static size_t tci_rx_audio_pop_block(uint32_t rx, uint8_t *dst, size_t len)
{
    if (rx >= TCI_MAX_RX || dst == NULL || len == 0U) {
        return 0U;
    }
    tci_rx_audio_ring_t *r = &g_rx_audio_rings[rx];
    uint32_t tail = r->tail;
    for (size_t i = 0U; i < len; ++i) {
        dst[i] = r->buf[tail];
        tail = (tail + 1U) & TCI_RX_AUDIO_RING_MASK;
    }
    r->tail = tail;
    return len;
}

/* ============================================================================
 * WebSocket & TCI protocol state
 * ============================================================================ */

typedef enum {
    WS_STATE_HTTP = 0,
    WS_STATE_OPEN = 1
} ws_state_t;

typedef enum {
    WS_RX_HDR_BASE = 0,
    WS_RX_HDR_LEN16,
    WS_RX_HDR_LEN64,
    WS_RX_HDR_MASK,
    WS_RX_PAYLOAD
} ws_rx_stage_t;

typedef struct {
    bool            in_use;
    ws_state_t      state;
    struct tcp_pcb *pcb;

    /* HTTP upgrade accumulation buffer */
    uint8_t         http_buf[TCI_RX_BUF_SIZE];
    size_t          http_len;

    /* Aggregated initial READY burst buffer with tcp_sent retry */
    char            init_buf[TCI_INIT_BUF_SIZE];
    size_t          init_len;
    bool            init_pending;

    /* Streaming WebSocket frame parser state */
    ws_rx_stage_t   rx_stage;
    uint8_t         stage_buf[8];
    size_t          stage_pos;
    size_t          stage_need;
    uint8_t         frame_opcode;
    uint8_t         active_opcode;
    bool            frame_fin;
    bool            frame_masked;
    uint64_t        frame_len;
    uint64_t        payload_pos;
    uint8_t         mask_key[4];

    /* Binary TCI stream header accumulation (first 64 bytes of opcode 0x2) */
    uint8_t         bin_hdr[64];
    uint32_t        bin_rx;

    /* Text command and control payload buffers */
    char            cmd_buf[TCI_CMD_BUF_SIZE];
    size_t          cmd_len;
    uint8_t         ctrl_buf[128];
    size_t          ctrl_len;

    /* Per-client RX audio stream subscriptions controlled by AUDIO_START / AUDIO_STOP */
    bool            audio_enabled[TCI_MAX_RX];
    bool			iq_enabled[TCI_MAX_RX];
} tci_client_t;

typedef struct {
    uint64_t vfo_hz[2];
    char     mod[16];
    int32_t  filter_low_hz;
    int32_t  filter_high_hz;
    bool     rit_enable;
    int32_t  rit_offset_hz;
    bool     xit_enable;
    int32_t  xit_offset_hz;
    bool     split_enable;
    uint32_t drive_pct;
    bool     tune_on;
    bool     tx_on;
} tci_rx_state_t;

typedef struct {
    tci_rx_state_t rx[TCI_MAX_RX];
    uint32_t       stream_cnt;
} tci_radio_state_t;

static tci_client_t      g_clients[TCI_MAX_CLIENTS];
static tci_radio_state_t g_radio = {
    .rx = {
        {
            .vfo_hz         = { 14074000ULL, 14074000ULL },
            .mod            = "DIGU",
            .filter_low_hz  = 100,
            .filter_high_hz = 3100,
            .rit_enable     = false,
            .rit_offset_hz  = 0,
            .xit_enable     = false,
            .xit_offset_hz  = 0,
            .split_enable   = false,
            .drive_pct      = 50U,
            .tune_on        = false,
            .tx_on          = false
        },
        {
            .vfo_hz         = { 7074000ULL, 7074000ULL },
            .mod            = "DIGU",
            .filter_low_hz  = 100,
            .filter_high_hz = 3100,
            .rit_enable     = false,
            .rit_offset_hz  = 0,
            .xit_enable     = false,
            .xit_offset_hz  = 0,
            .split_enable   = false,
            .drive_pct      = 50U,
            .tune_on        = false,
            .tx_on          = false
        }
    },
    .stream_cnt = 0U
};

static uint32_t tci_count_active_clients(void)
{
    uint32_t active = 0U;
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        if (g_clients[i].in_use && g_clients[i].state == WS_STATE_OPEN) {
            active++;
        }
    }
    return active;
}

static bool tci_any_client_wants_audio(uint32_t rx)
{
    if (rx >= TCI_MAX_RX) {
        return false;
    }
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        if (g_clients[i].in_use &&
            g_clients[i].state == WS_STATE_OPEN &&
            g_clients[i].audio_enabled[rx]) {
            return true;
        }
    }
    return false;
}

static void tci_client_close(tci_client_t *c)
{
    if (!c || !c->in_use) {
        return;
    }
    if (c->pcb != NULL) {
        tcp_arg(c->pcb, NULL);
        tcp_recv(c->pcb, NULL);
        tcp_sent(c->pcb, NULL);
        tcp_err(c->pcb, NULL);
        tcp_poll(c->pcb, NULL, 0);
        if (tcp_close(c->pcb) != ERR_OK) {
            tcp_abort(c->pcb);
        }
        c->pcb = NULL;
    }
    memset(c, 0, sizeof(*c));
    g_stats.active_clients = tci_count_active_clients();
}

static err_t ws_send_frame(tci_client_t *c, uint8_t opcode,
                           const void *hdr, size_t hdr_len,
                           const void *body, size_t body_len)
{
    if (!c || !c->in_use || c->pcb == NULL || c->state != WS_STATE_OPEN) {
        return ERR_CONN;
    }

    const size_t total = hdr_len + body_len;
    uint8_t ws_hdr[10];
    size_t ws_hdr_len = 0U;

    /* Single unfragmented frame (FIN = 1), server frames are never masked */
    ws_hdr[0] = (uint8_t)(0x80U | (opcode & 0x0FU));
    if (total <= 125U) {
        ws_hdr[1] = (uint8_t)total;
        ws_hdr_len = 2U;
    } else if (total <= 65535U) {
        ws_hdr[1] = 126U;
        ws_hdr[2] = (uint8_t)((total >> 8) & 0xFFU);
        ws_hdr[3] = (uint8_t)(total & 0xFFU);
        ws_hdr_len = 4U;
    } else {
        ws_hdr[1] = 127U;
        for (int i = 0; i < 8; ++i) {
            ws_hdr[2 + i] = (uint8_t)(((uint64_t)total >> (56 - 8 * i)) & 0xFFULL);
        }
        ws_hdr_len = 10U;
    }

    if (tcp_sndbuf(c->pcb) < (tcpwnd_size_t)(ws_hdr_len + total)) {
        return ERR_MEM;
    }

    /* Coalesce small single-part frames into one tcp_write call to save TCP_SND_QUEUELEN */
    if (body_len == 0U && (ws_hdr_len + hdr_len) <= 1600U) {
        uint8_t merged[1600];
        memcpy(merged, ws_hdr, ws_hdr_len);
        if (hdr_len > 0U) {
            memcpy(merged + ws_hdr_len, hdr, hdr_len);
        }
        err_t err = tcp_write(c->pcb, merged, (u16_t)(ws_hdr_len + hdr_len), TCP_WRITE_FLAG_COPY);
        if (err == ERR_OK) {
            tcp_output(c->pcb);
        }
        return err;
    }

    err_t err = tcp_write(c->pcb, ws_hdr, (u16_t)ws_hdr_len,
                          (u16_t)(TCP_WRITE_FLAG_COPY | ((hdr_len || body_len) ? TCP_WRITE_FLAG_MORE : 0)));
    if (err == ERR_OK && hdr_len > 0U) {
        err = tcp_write(c->pcb, hdr, (u16_t)hdr_len,
                        (u16_t)(TCP_WRITE_FLAG_COPY | (body_len ? TCP_WRITE_FLAG_MORE : 0)));
    }
    if (err == ERR_OK && body_len > 0U) {
        err = tcp_write(c->pcb, body, (u16_t)body_len, TCP_WRITE_FLAG_COPY);
    }
    if (err == ERR_OK) {
        tcp_output(c->pcb);
    }
    return err;
}

static void tci_send_text(tci_client_t *c, const char *msg)
{
    (void)ws_send_frame(c, 0x01U, msg, strlen(msg), NULL, 0U);
}

static void tci_broadcast_text(const char *msg)
{
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        if (g_clients[i].in_use && g_clients[i].state == WS_STATE_OPEN) {
            tci_send_text(&g_clients[i], msg);
        }
    }
}

err_t tci_broadcast_stream(uint32_t rx, uint32_t sample_rate, uint32_t format,
                           uint32_t stream_type, uint32_t channels,
                           uint32_t sample_count, const void *samples, size_t sample_bytes)
{
    uint32_t hdr[16];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = rx;
    hdr[1] = sample_rate;
    hdr[2] = format;
    hdr[3] = 0U; /* codec */
    hdr[4] = 0U; /* crc */
    hdr[5] = sample_count;
    hdr[6] = stream_type;
    hdr[7] = channels;
    hdr[8] = g_radio.stream_cnt++;

    err_t last = ERR_OK;
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        tci_client_t *c = &g_clients[i];
        if (!c->in_use || c->state != WS_STATE_OPEN) {
            continue;
        }
        if (stream_type == TCI_STREAM_RX_AUDIO &&
            (rx >= TCI_MAX_RX || !c->audio_enabled[rx])) {
            continue;
        }
        err_t e = ws_send_frame(c, 0x02U, hdr, sizeof(hdr), samples, sample_bytes);
        if (e != ERR_OK) {
            last = e;
        }
    }
    return last;
}

/* Flush pending RX audio blocks to subscribed clients (call from LwIP main loop) */
void tci_server_poll(void)
{
    uint8_t block[TCI_AUDIO_BLOCK_BYTES];

    for (uint32_t rx = 0U; rx < TCI_MAX_RX; ++rx) {
        while (tci_rx_audio_available(rx) >= TCI_AUDIO_BLOCK_BYTES) {
            (void)tci_rx_audio_pop_block(rx, block, TCI_AUDIO_BLOCK_BYTES);
            if (!tci_any_client_wants_audio(rx)) {
                /* Drain ring buffer cleanly when no client is subscribed */
                continue;
            }
            if (tci_broadcast_stream(rx,
                                     TCI_AUDIO_SAMPLE_RATE,
                                     TCI_AUDIO_FORMAT_FLOAT32,
                                     TCI_STREAM_RX_AUDIO,
                                     TCI_AUDIO_CHANNELS,
                                     TCI_AUDIO_BLOCK_FLOATS,
                                     block,
                                     TCI_AUDIO_BLOCK_BYTES) == ERR_OK) {
                g_stats.rx_audio_frames_sent[rx]++;
            }
        }
    }
}

static void init_buf_append(tci_client_t *c, const char *fmt, ...)
{
    if (c->init_len + 1U >= TCI_INIT_BUF_SIZE) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(c->init_buf + c->init_len,
                      TCI_INIT_BUF_SIZE - c->init_len,
                      fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t avail = (TCI_INIT_BUF_SIZE - 1U) - c->init_len;
        c->init_len += ((size_t)n < avail) ? (size_t)n : avail;
    }
}

static void tci_flush_init_burst(tci_client_t *c)
{
    if (!c->init_pending || c->init_len == 0U) {
        return;
    }
    err_t err = ws_send_frame(c, 0x01U, c->init_buf, c->init_len, NULL, 0U);
    if (err == ERR_OK) {
        c->init_pending = false;
        c->init_len = 0U;
    }
}

static void tci_send_init_burst(tci_client_t *c)
{
    c->init_len = 0U;
    init_buf_append(c, "PROTOCOL:ExpertSDR3,2.1;");
    init_buf_append(c, "DEVICE:HFTRX;");
    init_buf_append(c, "RECEIVE_ONLY:false;");
    init_buf_append(c, "TRX_COUNT:1;");
    init_buf_append(c, "CHANNELS_COUNT:2;");
    init_buf_append(c, "VFO_LIMITS:100000,60000000;");
    init_buf_append(c, "IF_LIMITS:-96000,96000;");
    init_buf_append(c, "MODULATIONS_LIST:AM,SAM,DSB,LSB,USB,CWL,CWU,NFM,DIGL,DIGU;");
    init_buf_append(c, "IQ_SAMPLERATE:96000;");
    init_buf_append(c, "AUDIO_SAMPLERATE:%u;", TCI_AUDIO_SAMPLE_RATE);

    for (unsigned rx = 0U; rx < TCI_MAX_RX; ++rx) {
        const tci_rx_state_t *r = &g_radio.rx[rx];
        init_buf_append(c, "VFO:%u,0,%llu;", rx, (unsigned long long)r->vfo_hz[0]);
        init_buf_append(c, "VFO:%u,1,%llu;", rx, (unsigned long long)r->vfo_hz[1]);
        init_buf_append(c, "MODULATION:%u,%s;", rx, r->mod);
        init_buf_append(c, "RX_FILTER_BAND:%u,%ld,%ld;", rx, (long)r->filter_low_hz, (long)r->filter_high_hz);
        init_buf_append(c, "RIT_ENABLE:%u,%s;", rx, r->rit_enable ? "true" : "false");
        init_buf_append(c, "RIT_OFFSET:%u,%ld;", rx, (long)r->rit_offset_hz);
        init_buf_append(c, "XIT_ENABLE:%u,%s;", rx, r->xit_enable ? "true" : "false");
        init_buf_append(c, "XIT_OFFSET:%u,%ld;", rx, (long)r->xit_offset_hz);
        init_buf_append(c, "SPLIT_ENABLE:%u,%s;", rx, r->split_enable ? "true" : "false");
        init_buf_append(c, "DRIVE:%u,%u;", rx, r->drive_pct);
        init_buf_append(c, "TUNE:%u,%s;", rx, r->tune_on ? "true" : "false");
        init_buf_append(c, "TRX:%u,%s;", rx, r->tx_on ? "true" : "false");
    }

    init_buf_append(c, "READY;");
    c->init_pending = true;
    tci_flush_init_burst(c);
}

static bool parse_bool_token(const char *s, bool *out)
{
    if (strcasecmp(s, "true") == 0 || strcmp(s, "1") == 0) {
        *out = true;
        return true;
    }
    if (strcasecmp(s, "false") == 0 || strcmp(s, "0") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool parse_signed_i32_arg(const char *args, unsigned *out_rx, int32_t *out_val, int *out_count)
{
    char *end = NULL;
    unsigned long rx = strtoul(args, &end, 10);
    if (end == args) {
        *out_count = 0;
        return false;
    }
    *out_rx = (unsigned)rx;

    while (*end == ' ' || *end == '\t') {
        ++end;
    }
    if (*end == '\0') {
        *out_count = 1;
        return true;
    }
    if (*end != ',') {
        *out_count = 0;
        return false;
    }

    const char *val_str = end + 1;
    char *val_end = NULL;
    long val = strtol(val_str, &val_end, 10);
    if (val_end == val_str) {
        *out_count = 0;
        return false;
    }
    *out_val = (int32_t)val;
    *out_count = 2;
    return true;
}
#define TCI_STREAM_IQ           0U
#define TCI_SAMPLE_FMT_FLOAT32  3U
#define TCI_IQ_BLOCK_PAIRS      1024U
#define TCI_IQ_BLOCK_BYTES      (TCI_IQ_BLOCK_PAIRS * 2U * sizeof(float)) /* 8192 bytes */
#define TCI_IQ_RING_SIZE        32768U /* Must be a power of two */

typedef struct {
    uint8_t           buf[TCI_IQ_RING_SIZE];
    volatile uint32_t head; /* Written by DMA/DSP producer */
    volatile uint32_t tail; /* Read by LwIP main-loop consumer */
} tci_iq_ring_t;

static tci_iq_ring_t g_iq_rings[TCI_MAX_RX];
static uint32_t      g_iq_samplerate = 96000U;

static uint32_t iq_ring_available(const tci_iq_ring_t *r)
{
    return (uint32_t)(r->head - r->tail);
}

static bool tci_any_client_wants_iq(uint32_t rx)
{
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        if (g_clients[i].in_use &&
            g_clients[i].state == WS_STATE_OPEN &&
            g_clients[i].iq_enabled[rx]) {
            return true;
        }
    }
    return false;
}

/* Producer API called from DSP task or DMA half/full transfer handler */
size_t tci_iq_push(uint32_t rx, const void *iq_bytes, size_t len)
{
    if (rx >= TCI_MAX_RX || iq_bytes == NULL || len == 0U) {
        return 0U;
    }

    tci_iq_ring_t *r = &g_iq_rings[rx];
    uint32_t free_space = TCI_IQ_RING_SIZE - iq_ring_available(r);
    size_t to_write = (len < free_space) ? len : (size_t)free_space;
    const uint8_t *src = (const uint8_t *)iq_bytes;

    for (size_t i = 0U; i < to_write; ++i) {
        r->buf[(r->head + (uint32_t)i) & (TCI_IQ_RING_SIZE - 1U)] = src[i];
    }
    r->head += (uint32_t)to_write;
    return to_write;
}

/* Call from tci_server_poll() in the LwIP main loop context */
static void tci_poll_iq_streams(void)
{
    static uint8_t block[TCI_IQ_BLOCK_BYTES];

    for (uint32_t rx = 0U; rx < TCI_MAX_RX; ++rx) {
        tci_iq_ring_t *r = &g_iq_rings[rx];

        if (!tci_any_client_wants_iq(rx)) {
            /* Drop buffered IQ when nobody subscribes so latency stays zero */
            r->tail = r->head;
            continue;
        }

        while (iq_ring_available(r) >= TCI_IQ_BLOCK_BYTES) {
            for (uint32_t i = 0U; i < TCI_IQ_BLOCK_BYTES; ++i) {
                block[i] = r->buf[(r->tail + i) & (TCI_IQ_RING_SIZE - 1U)];
            }
            r->tail += TCI_IQ_BLOCK_BYTES;

            uint32_t hdr[16];
            memset(hdr, 0, sizeof(hdr));
            hdr[0] = rx;
            hdr[1] = g_iq_samplerate;
            hdr[2] = TCI_SAMPLE_FMT_FLOAT32;
            hdr[3] = 0U; /* codec */
            hdr[4] = 0U; /* crc */
            hdr[5] = TCI_IQ_BLOCK_PAIRS * 2U; /* total float values */
            hdr[6] = TCI_STREAM_IQ;
            hdr[7] = 2U; /* I and Q channels */
            hdr[8] = g_radio.stream_cnt++;

            for (size_t c_idx = 0U; c_idx < TCI_MAX_CLIENTS; ++c_idx) {
                tci_client_t *c = &g_clients[c_idx];
                if (c->in_use && c->state == WS_STATE_OPEN && c->iq_enabled[rx]) {
                    /* Skip frame on ERR_MEM rather than stalling real-time spectrum */
                    (void)ws_send_frame(c, 0x02U, hdr, sizeof(hdr), block, sizeof(block));
                }
            }
        }
    }
}

static void tci_handle_command(tci_client_t *c, char *cmd)
{
	g_stats.commands_received++;

	char *colon = strchr(cmd, ':');
	char *args = NULL;
	if (colon != NULL)
	{
		*colon = '\0';
		args = colon + 1;
	}

	char out[128];
	bool handled = false;

	if (strcasecmp(cmd, "AUDIO_START") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		if (sscanf(args, "%u", &rx) == 1 && rx < TCI_MAX_RX)
		{
			c->audio_enabled[rx] = true;
			trx_hw_set_audio_stream(rx, true);
			snprintf(out, sizeof(out), "AUDIO_START:%u;", rx);
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "AUDIO_STOP") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		if (sscanf(args, "%u", &rx) == 1 && rx < TCI_MAX_RX)
		{
			c->audio_enabled[rx] = false;
			if (!tci_any_client_wants_audio(rx))
			{
				trx_hw_set_audio_stream(rx, false);
			}
			snprintf(out, sizeof(out), "AUDIO_STOP:%u;", rx);
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "VFO") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		unsigned vfo = 0U;
		unsigned long long hz = 0ULL;
		int n = sscanf(args, "%u,%u,%llu", &rx, &vfo, &hz);
		if (n == 3 && rx < TCI_MAX_RX && vfo < 2U)
		{
			g_radio.rx[rx].vfo_hz[vfo] = (uint64_t) hz;
			trx_hw_set_vfo(rx, vfo, (uint64_t) hz);
			snprintf(out, sizeof(out), "VFO:%u,%u,%llu;", rx, vfo, hz);
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 2 && rx < TCI_MAX_RX && vfo < 2U)
		{
			snprintf(out, sizeof(out), "VFO:%u,%u,%llu;", rx, vfo,
					(unsigned long long) g_radio.rx[rx].vfo_hz[vfo]);
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "MODULATION") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		char mod[16] =
		{ 0 };
		int n = sscanf(args, "%u,%15s", &rx, mod);
		if (n == 2 && rx < TCI_MAX_RX)
		{
			memcpy(g_radio.rx[rx].mod, mod, sizeof(g_radio.rx[rx].mod));
			g_radio.rx[rx].mod[sizeof(g_radio.rx[rx].mod) - 1U] = '\0';
			trx_hw_set_mod(rx, g_radio.rx[rx].mod);
			snprintf(out, sizeof(out), "MODULATION:%u,%s;", rx,
					g_radio.rx[rx].mod);
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "MODULATION:%u,%s;", rx,
					g_radio.rx[rx].mod);
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "RX_FILTER_BAND") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		long low_hz = 0L;
		long high_hz = 0L;
		int n = sscanf(args, "%u,%ld,%ld", &rx, &low_hz, &high_hz);
		if (n == 3 && rx < TCI_MAX_RX)
		{
			g_radio.rx[rx].filter_low_hz = (int32_t) low_hz;
			g_radio.rx[rx].filter_high_hz = (int32_t) high_hz;
			trx_hw_set_rx_filter(rx, (int32_t) low_hz, (int32_t) high_hz);
			snprintf(out, sizeof(out), "RX_FILTER_BAND:%u,%ld,%ld;", rx, low_hz,
					high_hz);
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "RX_FILTER_BAND:%u,%ld,%ld;", rx,
					(long) g_radio.rx[rx].filter_low_hz,
					(long) g_radio.rx[rx].filter_high_hz);
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "RIT_ENABLE") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		char flag[8] =
		{ 0 };
		bool enable = false;
		int n = sscanf(args, "%u,%7s", &rx, flag);
		if (n == 2 && rx < TCI_MAX_RX && parse_bool_token(flag, &enable))
		{
			g_radio.rx[rx].rit_enable = enable;
			trx_hw_set_rit_enable(rx, enable);
			snprintf(out, sizeof(out), "RIT_ENABLE:%u,%s;", rx,
					enable ? "true" : "false");
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "RIT_ENABLE:%u,%s;", rx,
					g_radio.rx[rx].rit_enable ? "true" : "false");
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "RIT_OFFSET") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		int32_t offset_hz = 0;
		int n = 0;
		if (parse_signed_i32_arg(args, &rx, &offset_hz, &n) && rx < TCI_MAX_RX)
		{
			if (n == 2)
			{
				g_radio.rx[rx].rit_offset_hz = offset_hz;
				trx_hw_set_rit_offset(rx, offset_hz);
				snprintf(out, sizeof(out), "RIT_OFFSET:%u,%ld;", rx,
						(long) offset_hz);
				tci_broadcast_text(out);
				handled = true;
			}
			else if (n == 1)
			{
				snprintf(out, sizeof(out), "RIT_OFFSET:%u,%ld;", rx,
						(long) g_radio.rx[rx].rit_offset_hz);
				tci_send_text(c, out);
				handled = true;
			}
		}
	}
	else if (strcasecmp(cmd, "XIT_ENABLE") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		char flag[8] =
		{ 0 };
		bool enable = false;
		int n = sscanf(args, "%u,%7s", &rx, flag);
		if (n == 2 && rx < TCI_MAX_RX && parse_bool_token(flag, &enable))
		{
			g_radio.rx[rx].xit_enable = enable;
			trx_hw_set_xit_enable(rx, enable);
			snprintf(out, sizeof(out), "XIT_ENABLE:%u,%s;", rx,
					enable ? "true" : "false");
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "XIT_ENABLE:%u,%s;", rx,
					g_radio.rx[rx].xit_enable ? "true" : "false");
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "XIT_OFFSET") == 0 && args != NULL) {
		unsigned rx = 0U;
		int32_t offset_hz = 0;
		int n = 0;
		if (parse_signed_i32_arg(args, &rx, &offset_hz, &n) && rx < TCI_MAX_RX)
		{
			if (n == 2)
			{
				g_radio.rx[rx].xit_offset_hz = offset_hz;
				trx_hw_set_xit_offset(rx, offset_hz);
				snprintf(out, sizeof(out), "XIT_OFFSET:%u,%ld;", rx,
						(long) offset_hz);
				tci_broadcast_text(out);
				handled = true;
			}
			else if (n == 1)
			{
				snprintf(out, sizeof(out), "XIT_OFFSET:%u,%ld;", rx,
						(long) g_radio.rx[rx].xit_offset_hz);
				tci_send_text(c, out);
				handled = true;
			}
		}
	}
	else if (strcasecmp(cmd, "SPLIT_ENABLE") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		char flag[8] =
		{ 0 };
		bool enable = false;
		int n = sscanf(args, "%u,%7s", &rx, flag);
		if (n == 2 && rx < TCI_MAX_RX && parse_bool_token(flag, &enable))
		{
			g_radio.rx[rx].split_enable = enable;
			trx_hw_set_split_enable(rx, enable);
			snprintf(out, sizeof(out), "SPLIT_ENABLE:%u,%s;", rx,
					enable ? "true" : "false");
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "SPLIT_ENABLE:%u,%s;", rx,
					g_radio.rx[rx].split_enable ? "true" : "false");
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "DRIVE") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		unsigned pct = 0U;
		int n = sscanf(args, "%u,%u", &rx, &pct);
		if (n == 2 && rx < TCI_MAX_RX)
		{
			if (pct > 100U)
			{
				pct = 100U;
			}
			g_radio.rx[rx].drive_pct = pct;
			trx_hw_set_drive(rx, pct);
			snprintf(out, sizeof(out), "DRIVE:%u,%u;", rx, pct);
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "DRIVE:%u,%u;", rx,
					g_radio.rx[rx].drive_pct);
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "TUNE") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		char flag[8] =
		{ 0 };
		bool on = false;
		int n = sscanf(args, "%u,%7s", &rx, flag);
		if (n == 2 && rx < TCI_MAX_RX && parse_bool_token(flag, &on))
		{
			g_radio.rx[rx].tune_on = on;
			trx_hw_set_tune(rx, on);
			snprintf(out, sizeof(out), "TUNE:%u,%s;", rx,
					on ? "true" : "false");
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "TUNE:%u,%s;", rx,
					g_radio.rx[rx].tune_on ? "true" : "false");
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "TRX") == 0 && args != NULL)
	{
		unsigned rx = 0U;
		char flag[8] =
		{ 0 };
		bool on = false;
		int n = sscanf(args, "%u,%7s", &rx, flag);
		if (n == 2 && rx < TCI_MAX_RX && parse_bool_token(flag, &on))
		{
			g_radio.rx[rx].tx_on = on;
			trx_hw_set_ptt(rx, on);
			snprintf(out, sizeof(out), "TRX:%u,%s;", rx, on ? "true" : "false");
			tci_broadcast_text(out);
			handled = true;
		}
		else if (n == 1 && rx < TCI_MAX_RX)
		{
			snprintf(out, sizeof(out), "TRX:%u,%s;", rx,
					g_radio.rx[rx].tx_on ? "true" : "false");
			tci_send_text(c, out);
			handled = true;
		}
	}
	else if (strcasecmp(cmd, "IQ_START") == 0 && args != NULL) {
		unsigned rx = 0U;
		if (sscanf(args, "%u", &rx) == 1 && rx < TCI_MAX_RX) {
			c->iq_enabled[rx] = true;
			trx_hw_set_iq_stream(rx, true);
			snprintf(out, sizeof(out), "IQ_START:%u;", rx);
			tci_send_text(c, out);
			handled = true;
		} else if (strcasecmp(cmd, "IQ_STOP") == 0 && args != NULL) {
		unsigned rx = 0U;
		if (sscanf(args, "%u", &rx) == 1 && rx < TCI_MAX_RX) {
			c->iq_enabled[rx] = false;
			if (!tci_any_client_wants_iq(rx)) {
				trx_hw_set_iq_stream(rx, false);
			}
			snprintf(out, sizeof(out), "IQ_STOP:%u;", rx);
			tci_send_text(c, out);
			handled = true;
		}
	} else if (strcasecmp(cmd, "IQ_SAMPLERATE") == 0) {
		if (args != NULL) {
			unsigned rate = 0U;
			if (sscanf(args, "%u", &rate) == 1 &&
				(rate == 48000U || rate == 96000U || rate == 192000U || rate == 384000U)) {
				g_iq_samplerate = rate;
				trx_hw_set_iq_samplerate(rate);
				snprintf(out, sizeof(out), "IQ_SAMPLERATE:%u;", rate);
				tci_broadcast_text(out);
				handled = true;
			}
		} else {
			snprintf(out, sizeof(out), "IQ_SAMPLERATE:%u;", (unsigned)g_iq_samplerate);
			tci_send_text(c, out);
			handled = true;
		}
		}
	}
	if (handled)
	{
		g_stats.commands_handled++;
	}
	else
	{
		g_stats.commands_unknown++;
		PRINTF("tci_handle_command: unknown '%s' args='%s'\n", cmd,
				(args != NULL) ? args : "");
	}
}

static void tci_feed_text_byte(tci_client_t *c, uint8_t byte)
{
    char ch = (char)byte;
    if (ch == '\r' || ch == '\n') {
        return;
    }
    if (ch == ';') {
        c->cmd_buf[c->cmd_len] = '\0';
        if (c->cmd_len > 0U) {
            tci_handle_command(c, c->cmd_buf);
        }
        c->cmd_len = 0U;
    } else if (c->cmd_len + 1U < TCI_CMD_BUF_SIZE) {
        c->cmd_buf[c->cmd_len++] = ch;
    } else {
        c->cmd_len = 0U;
    }
}

static void tci_feed_binary_byte(tci_client_t *c, uint8_t byte)
{
    if (c->payload_pos < 64ULL) {
        c->bin_hdr[c->payload_pos] = byte;
        if (c->payload_pos == 63ULL) {
            uint32_t rx = (uint32_t)c->bin_hdr[0] |
                          ((uint32_t)c->bin_hdr[1] << 8) |
                          ((uint32_t)c->bin_hdr[2] << 16) |
                          ((uint32_t)c->bin_hdr[3] << 24);
            c->bin_rx = (rx < TCI_MAX_RX) ? rx : 0U;
        }
        return;
    }
    tci_tx_ring_write_byte(c->bin_rx, byte);
}

static void ws_finish_frame(tci_client_t *c)
{
    if (c->frame_opcode == 0x09U) {
        (void)ws_send_frame(c, 0x0AU, c->ctrl_buf, c->ctrl_len, NULL, 0U);
    } else if (c->frame_opcode == 0x08U) {
        tci_client_close(c);
        return;
    }
    c->rx_stage = WS_RX_HDR_BASE;
    c->stage_pos = 0U;
    c->stage_need = 2U;
}

static void ws_feed_stream(tci_client_t *c, const uint8_t *data, size_t len)
{
    size_t i = 0U;
    while (i < len && c->in_use) {
        if (c->rx_stage != WS_RX_PAYLOAD) {
            c->stage_buf[c->stage_pos++] = data[i++];
            if (c->stage_pos < c->stage_need) {
                continue;
            }
            c->stage_pos = 0U;

            if (c->rx_stage == WS_RX_HDR_BASE) {
                c->frame_fin = (c->stage_buf[0] & 0x80U) != 0U;
                c->frame_opcode = c->stage_buf[0] & 0x0FU;
                if (c->frame_opcode != 0x00U && (c->frame_opcode & 0x08U) == 0U) {
                    c->active_opcode = c->frame_opcode;
                }
                c->frame_masked = (c->stage_buf[1] & 0x80U) != 0U;
                uint8_t plen7 = c->stage_buf[1] & 0x7FU;
                c->payload_pos = 0ULL;
                c->ctrl_len = 0U;

                if (plen7 < 126U) {
                    c->frame_len = (uint64_t)plen7;
                    if (c->frame_masked) {
                        c->rx_stage = WS_RX_HDR_MASK;
                        c->stage_need = 4U;
                    } else if (c->frame_len == 0ULL) {
                        ws_finish_frame(c);
                    } else {
                        c->rx_stage = WS_RX_PAYLOAD;
                    }
                } else if (plen7 == 126U) {
                    c->rx_stage = WS_RX_HDR_LEN16;
                    c->stage_need = 2U;
                } else {
                    c->rx_stage = WS_RX_HDR_LEN64;
                    c->stage_need = 8U;
                }
            } else if (c->rx_stage == WS_RX_HDR_LEN16) {
                c->frame_len = ((uint64_t)c->stage_buf[0] << 8) | c->stage_buf[1];
                if (c->frame_masked) {
                    c->rx_stage = WS_RX_HDR_MASK;
                    c->stage_need = 4U;
                } else if (c->frame_len == 0ULL) {
                    ws_finish_frame(c);
                } else {
                    c->rx_stage = WS_RX_PAYLOAD;
                }
            } else if (c->rx_stage == WS_RX_HDR_LEN64) {
                c->frame_len = 0ULL;
                for (size_t b = 0U; b < 8U; ++b) {
                    c->frame_len = (c->frame_len << 8) | c->stage_buf[b];
                }
                if (c->frame_masked) {
                    c->rx_stage = WS_RX_HDR_MASK;
                    c->stage_need = 4U;
                } else if (c->frame_len == 0ULL) {
                    ws_finish_frame(c);
                } else {
                    c->rx_stage = WS_RX_PAYLOAD;
                }
            } else if (c->rx_stage == WS_RX_HDR_MASK) {
                memcpy(c->mask_key, c->stage_buf, 4U);
                if (c->frame_len == 0ULL) {
                    ws_finish_frame(c);
                } else {
                    c->rx_stage = WS_RX_PAYLOAD;
                }
            }
        } else {
            uint8_t b = data[i++];
            if (c->frame_masked) {
                b ^= c->mask_key[c->payload_pos & 3ULL];
            }
            if ((c->frame_opcode & 0x08U) != 0U) {
                if (c->ctrl_len < sizeof(c->ctrl_buf)) {
                    c->ctrl_buf[c->ctrl_len++] = b;
                }
            } else if (c->active_opcode == 0x01U) {
                tci_feed_text_byte(c, b);
            } else if (c->active_opcode == 0x02U) {
                tci_feed_binary_byte(c, b);
            }
            c->payload_pos++;
            if (c->payload_pos >= c->frame_len) {
                ws_finish_frame(c);
            }
        }
    }
}

static bool ws_try_http_upgrade(tci_client_t *c, const uint8_t **leftover, size_t *leftover_len)
{
    c->http_buf[c->http_len] = '\0';
    char *hdr_end = strstr((char *)c->http_buf, "\r\n\r\n");
    if (hdr_end == NULL) {
        return false;
    }

    char *key_hdr = strstr((char *)c->http_buf, "Sec-WebSocket-Key:");
    if (key_hdr == NULL) {
        key_hdr = strstr((char *)c->http_buf, "sec-websocket-key:");
    }
    if (key_hdr == NULL) {
        tci_client_close(c);
        return false;
    }

    key_hdr += strlen("Sec-WebSocket-Key:");
    while (*key_hdr == ' ' || *key_hdr == '\t') {
        ++key_hdr;
    }
    char client_key[64] = {0};
    size_t k = 0U;
    while (*key_hdr != '\r' && *key_hdr != '\n' && *key_hdr != '\0' &&
           k + 1U < sizeof(client_key)) {
        client_key[k++] = *key_hdr++;
    }
    while (k > 0U && (client_key[k - 1U] == ' ' || client_key[k - 1U] == '\t')) {
        client_key[--k] = '\0';
    }

    char accept_b64[32] = {0};
    ws_compute_accept(client_key, accept_b64);

    char resp[256];
    int resp_len = snprintf(resp, sizeof(resp),
                            "HTTP/1.1 101 Switching Protocols\r\n"
                            "Upgrade: websocket\r\n"
                            "Connection: Upgrade\r\n"
                            "Sec-WebSocket-Accept: %s\r\n\r\n",
                            accept_b64);

    size_t consumed = (size_t)(hdr_end + 4 - (char *)c->http_buf);
    *leftover = c->http_buf + consumed;
    *leftover_len = (consumed < c->http_len) ? (c->http_len - consumed) : 0U;

    c->state = WS_STATE_OPEN;
    c->rx_stage = WS_RX_HDR_BASE;
    c->stage_pos = 0U;
    c->stage_need = 2U;
    g_stats.active_clients = tci_count_active_clients();

    (void)tcp_write(c->pcb, resp, (u16_t)resp_len, TCP_WRITE_FLAG_COPY);
    tcp_output(c->pcb);

    tci_send_init_burst(c);
    return true;
}

static err_t tci_on_sent(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
    (void)tpcb;
    (void)len;
    tci_client_t *c = (tci_client_t *)arg;
    if (c != NULL && c->in_use && c->state == WS_STATE_OPEN) {
        tci_flush_init_burst(c);
    }
    return ERR_OK;
}

static err_t tci_on_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    tci_client_t *c = (tci_client_t *)arg;
    if (p == NULL || err != ERR_OK) {
        if (p != NULL) {
            pbuf_free(p);
        }
        tci_client_close(c);
        return ERR_OK;
    }

    /* Stream directly across the pbuf chain without assembling full frames */
    for (struct pbuf *q = p; q != NULL && c->in_use; q = q->next) {
        const uint8_t *seg = (const uint8_t *)q->payload;
        size_t seg_len = (size_t)q->len;

        if (c->state == WS_STATE_HTTP) {
            size_t avail = (TCI_RX_BUF_SIZE - 1U) - c->http_len;
            size_t copy_len = (seg_len < avail) ? seg_len : avail;
            if (copy_len > 0U) {
                memcpy(c->http_buf + c->http_len, seg, copy_len);
                c->http_len += copy_len;
            }
            const uint8_t *leftover = NULL;
            size_t leftover_len = 0U;
            if (ws_try_http_upgrade(c, &leftover, &leftover_len) && c->in_use) {
                if (leftover_len > 0U) {
                    ws_feed_stream(c, leftover, leftover_len);
                }
                if (copy_len < seg_len && c->in_use) {
                    ws_feed_stream(c, seg + copy_len, seg_len - copy_len);
                }
            }
        } else {
            ws_feed_stream(c, seg, seg_len);
        }
    }

    tcp_recved(tpcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}

static void tci_on_err(void *arg, err_t err)
{
    (void)err;
    tci_client_t *c = (tci_client_t *)arg;
    if (c != NULL) {
        memset(c, 0, sizeof(*c));
        g_stats.active_clients = tci_count_active_clients();
    }
}

static err_t tci_on_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;
    if (err != ERR_OK || newpcb == NULL) {
        return ERR_VAL;
    }

    tci_client_t *slot = NULL;
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        if (!g_clients[i].in_use) {
            slot = &g_clients[i];
            break;
        }
    }
    if (slot == NULL) {
        tcp_abort(newpcb);
        return ERR_ABRT;
    }

    memset(slot, 0, sizeof(*slot));
    slot->in_use = true;
    slot->state = WS_STATE_HTTP;
    slot->pcb = newpcb;

    tcp_nagle_disable(newpcb);
    tcp_arg(newpcb, slot);
    tcp_recv(newpcb, tci_on_recv);
    tcp_sent(newpcb, tci_on_sent);
    tcp_err(newpcb, tci_on_err);
    return ERR_OK;
}

void tci_server_get_stats(tci_server_stats_t *out_stats)
{
    if (out_stats == NULL) {
        return;
    }
    g_stats.active_clients = tci_count_active_clients();
    *out_stats = g_stats;
}

void tci_server_reset_stats(void)
{
    uint32_t active = tci_count_active_clients();
    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.active_clients = active;
}

err_t tci_server_init(void)
{
    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (pcb == NULL) {
        return ERR_MEM;
    }
    err_t err = tcp_bind(pcb, IP_ANY_TYPE, TCI_PORT);
    if (err != ERR_OK) {
        tcp_close(pcb);
        return err;
    }
    struct tcp_pcb *listen_pcb = tcp_listen_with_backlog(pcb, TCI_MAX_CLIENTS);
    if (listen_pcb == NULL) {
        tcp_close(pcb);
        return ERR_MEM;
    }
    tcp_accept(listen_pcb, tci_on_accept);
    return ERR_OK;
}
void tci_notify_vfo(uint32_t rx, uint32_t vfo_idx, uint64_t freq_hz)
{
    if (rx >= TCI_MAX_RX || vfo_idx >= 2U) {
        return;
    }
    if (g_radio.rx[rx].vfo_hz[vfo_idx] == freq_hz) {
        return;
    }

    g_radio.rx[rx].vfo_hz[vfo_idx] = freq_hz;

    char out[128];
    snprintf(out, sizeof(out), "VFO:%u,%u,%llu;",
             (unsigned)rx,
             (unsigned)vfo_idx,
             (unsigned long long)freq_hz);
    tci_broadcast_text(out);
}

void tci_notify_mod(uint32_t rx, const char *mod)
{
    if (rx >= TCI_MAX_RX || mod == NULL || mod[0] == '\0') {
        return;
    }

    char clean_mod[sizeof(g_radio.rx[rx].mod)];
    memset(clean_mod, 0, sizeof(clean_mod));
    size_t len = strnlen(mod, sizeof(clean_mod) - 1U);
    memcpy(clean_mod, mod, len);

    if (strcasecmp(g_radio.rx[rx].mod, clean_mod) == 0) {
        return;
    }

    memcpy(g_radio.rx[rx].mod, clean_mod, sizeof(g_radio.rx[rx].mod));
    g_radio.rx[rx].mod[sizeof(g_radio.rx[rx].mod) - 1U] = '\0';

    char out[128];
    snprintf(out, sizeof(out), "MODULATION:%u,%s;",
             (unsigned)rx,
             g_radio.rx[rx].mod);
    tci_broadcast_text(out);
}

void tci_notify_ptt(uint32_t rx, bool tx_on)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].tx_on == tx_on) {
        return;
    }

    g_radio.rx[rx].tx_on = tx_on;

    char out[64];
    snprintf(out, sizeof(out), "TRX:%u,%s;",
             (unsigned)rx,
             tx_on ? "true" : "false");
    tci_broadcast_text(out);
}

void tci_notify_split(uint32_t rx, bool enable)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].split_enable == enable) {
        return;
    }

    g_radio.rx[rx].split_enable = enable;

    char out[64];
    snprintf(out, sizeof(out), "SPLIT_ENABLE:%u,%s;",
             (unsigned)rx,
             enable ? "true" : "false");
    tci_broadcast_text(out);
}
void tci_notify_rit_enable(uint32_t rx, bool enable)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].rit_enable == enable) {
        return;
    }

    g_radio.rx[rx].rit_enable = enable;

    char out[64];
    snprintf(out, sizeof(out), "RIT_ENABLE:%u,%s;",
             (unsigned)rx,
             enable ? "true" : "false");
    tci_broadcast_text(out);
}

void tci_notify_rit_offset(uint32_t rx, int32_t offset_hz)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].rit_offset_hz == offset_hz) {
        return;
    }

    g_radio.rx[rx].rit_offset_hz = offset_hz;

    char out[64];
    snprintf(out, sizeof(out), "RIT_OFFSET:%u,%ld;",
             (unsigned)rx,
             (long)offset_hz);
    tci_broadcast_text(out);
}

void tci_notify_xit_enable(uint32_t rx, bool enable)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].xit_enable == enable) {
        return;
    }

    g_radio.rx[rx].xit_enable = enable;

    char out[64];
    snprintf(out, sizeof(out), "XIT_ENABLE:%u,%s;",
             (unsigned)rx,
             enable ? "true" : "false");
    tci_broadcast_text(out);
}

void tci_notify_xit_offset(uint32_t rx, int32_t offset_hz)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].xit_offset_hz == offset_hz) {
        return;
    }

    g_radio.rx[rx].xit_offset_hz = offset_hz;

    char out[64];
    snprintf(out, sizeof(out), "XIT_OFFSET:%u,%ld;",
             (unsigned)rx,
             (long)offset_hz);
    tci_broadcast_text(out);
}

void tci_notify_drive(uint32_t rx, uint32_t drive_pct)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (drive_pct > 100U) {
        drive_pct = 100U;
    }
    if (g_radio.rx[rx].drive_pct == drive_pct) {
        return;
    }

    g_radio.rx[rx].drive_pct = drive_pct;

    char out[64];
    snprintf(out, sizeof(out), "DRIVE:%u,%u;",
             (unsigned)rx,
             (unsigned)drive_pct);
    tci_broadcast_text(out);
}

void tci_notify_tune(uint32_t rx, bool tune_on)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (g_radio.rx[rx].tune_on == tune_on) {
        return;
    }

    g_radio.rx[rx].tune_on = tune_on;

    char out[64];
    snprintf(out, sizeof(out), "TUNE:%u,%s;",
             (unsigned)rx,
             tune_on ? "true" : "false");
    tci_broadcast_text(out);
}

void tci_notify_rx_filter(uint32_t rx, int32_t low_hz, int32_t high_hz)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    if (low_hz > high_hz) {
        int32_t tmp = low_hz;
        low_hz = high_hz;
        high_hz = tmp;
    }
    if (g_radio.rx[rx].filter_low_hz == low_hz &&
        g_radio.rx[rx].filter_high_hz == high_hz) {
        return;
    }

    g_radio.rx[rx].filter_low_hz = low_hz;
    g_radio.rx[rx].filter_high_hz = high_hz;

    char out[96];
    snprintf(out, sizeof(out), "RX_FILTER_BAND:%u,%ld,%ld;",
             (unsigned)rx,
             (long)low_hz,
             (long)high_hz);
    tci_broadcast_text(out);
}

void   trx_hw_set_iq_stream(uint32_t rx, bool enable)
{

}
void   trx_hw_set_iq_samplerate(uint32_t sample_rate_hz)
{

}
