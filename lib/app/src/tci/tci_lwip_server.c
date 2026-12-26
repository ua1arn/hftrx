/*
 * tci_lwip_server-v6.c - TCI (Transceiver Control Interface) v2.1 server
 * over WebSocket (RFC 6455) using LwIP Raw API, with built-in SHA-1 + Base64,
 * single-frame init burst with tcp_sent retry on ERR_MEM, streaming
 * pbuf-to-ring-buffer unmasking for binary TX audio frames, and runtime
 * diagnostic counters.
 */

#include "tci_lwip_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "lwip/tcp.h"

#define WS_GUID            "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
#define TCI_STREAM_HDR_SZ  64U
#define TCI_INIT_BUF_SIZE  1536U
#define TCI_TX_RING_MASK   (TCI_TX_RING_SIZE - 1U)

#if (TCI_TX_RING_SIZE & TCI_TX_RING_MASK) != 0U
#error "TCI_TX_RING_SIZE must be a power of two"
#endif

typedef enum {
    WS_STATE_HTTP = 0,
    WS_STATE_OPEN = 1
} ws_state_t;

typedef enum {
    WS_RX_HDR_BASE = 0,
    WS_RX_HDR_EXT16,
    WS_RX_HDR_EXT64,
    WS_RX_HDR_MASK,
    WS_RX_PAYLOAD
} ws_rx_stage_t;

/* Streaming WebSocket frame parser state (handles arbitrary pbuf splits) */
typedef struct {
    ws_rx_stage_t stage;
    uint8_t       opcode;
    bool          fin;
    bool          masked;
    uint8_t       hdr_tmp[8];
    size_t        hdr_pos;
    size_t        hdr_need;
    uint8_t       mask[4];
    uint64_t      payload_len;
    uint64_t      payload_pos;
    /* 64-byte TCI binary stream header accumulator for opcode 0x02 */
    uint8_t       tci_hdr[TCI_STREAM_HDR_SZ];
    uint32_t      tci_rx;
    /* Small staging buffer for control frames (Ping/Pong/Close) */
    uint8_t       ctrl_buf[125];
    size_t        ctrl_len;
} ws_stream_parser_t;

/* Single-producer (LwIP recv) / single-consumer (DSP or DMA ISR) ring buffer */
typedef struct {
    uint8_t           buf[TCI_TX_RING_SIZE];
    volatile uint32_t head;
    volatile uint32_t tail;
} tci_tx_ring_t;

typedef struct {
    bool               in_use;
    ws_state_t         state;
    struct tcp_pcb    *pcb;
    uint8_t            http_buf[TCI_RX_BUF_SIZE];
    size_t             http_len;
    /* Staged single-frame init burst retried from tcp_sent if ERR_MEM occurs */
    bool               init_pending;
    char               init_buf[TCI_INIT_BUF_SIZE];
    size_t             init_len;
    ws_stream_parser_t ws;
    char               cmd_buf[TCI_CMD_BUF_SIZE];
    size_t             cmd_len;
} tci_client_t;

typedef struct {
    uint64_t vfo_hz[2];
    char     mod[16];
    bool     rit_enable;
    int32_t  rit_offset_hz;
    bool     xit_enable;
    int32_t  xit_offset_hz;
    bool     split_enable;
    int32_t  filter_low_hz;
    int32_t  filter_high_hz;
    bool     tx_on;
    bool     tune_on;
    uint32_t drive_pct;
} tci_rx_state_t;

typedef struct {
    tci_rx_state_t rx[TCI_MAX_RX];
    uint32_t       stream_cnt;
} tci_radio_state_t;

static tci_client_t       g_clients[TCI_MAX_CLIENTS];
static tci_tx_ring_t      g_tx_rings[TCI_MAX_RX];
static tci_server_stats_t g_stats;
static tci_radio_state_t  g_radio = {
    .rx = {
        {
            .vfo_hz         = { 14074000ULL, 14074000ULL },
            .mod            = "DIGU",
            .rit_enable     = false,
            .rit_offset_hz  = 0,
            .xit_enable     = false,
            .xit_offset_hz  = 0,
            .split_enable   = false,
            .filter_low_hz  = 100,
            .filter_high_hz = 3100,
            .tx_on          = false,
            .tune_on        = false,
            .drive_pct      = 50U
        },
        {
            .vfo_hz         = { 7074000ULL, 7074000ULL },
            .mod            = "DIGU",
            .rit_enable     = false,
            .rit_offset_hz  = 0,
            .xit_enable     = false,
            .xit_offset_hz  = 0,
            .split_enable   = false,
            .filter_low_hz  = 100,
            .filter_high_hz = 3100,
            .tx_on          = false,
            .tune_on        = false,
            .drive_pct      = 50U
        }
    },
    .stream_cnt = 0U
};

static uint32_t count_open_clients(void)
{
    uint32_t count = 0U;
    for (size_t i = 0U; i < TCI_MAX_CLIENTS; ++i) {
        if (g_clients[i].in_use && g_clients[i].state == WS_STATE_OPEN) {
            ++count;
        }
    }
    return count;
}

void tci_server_get_stats(tci_server_stats_t *out)
{
    if (out == NULL) {
        return;
    }
    g_stats.active_clients = count_open_clients();
    *out = g_stats;
}

void tci_server_reset_stats(void)
{
    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.active_clients = count_open_clients();
}

static uint32_t read_le32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/* Push a single unmasked TX audio byte into the per-receiver ring buffer */
static inline bool tx_ring_push_byte(uint32_t rx, uint8_t byte)
{
    if (rx >= TCI_MAX_RX) {
        return false;
    }
    tci_tx_ring_t *r = &g_tx_rings[rx];
    uint32_t head = r->head;
    uint32_t next = (head + 1U) & TCI_TX_RING_MASK;
    if (next == r->tail) {
        /* Drop newest byte on ring overflow to preserve producer lock-freedom */
        g_stats.tx_ring_overflows[rx]++;
        g_stats.tx_bytes_dropped[rx]++;
        return false;
    }
    r->buf[head] = byte;
    r->head = next;
    g_stats.tx_bytes_received[rx]++;
    return true;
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
    uint32_t tail = r->tail;
    uint32_t head = r->head;
    size_t avail = (size_t)((head - tail) & TCI_TX_RING_MASK);
    size_t count = (max_len < avail) ? max_len : avail;

    for (size_t i = 0U; i < count; ++i) {
        dst[i] = r->buf[tail];
        tail = (tail + 1U) & TCI_TX_RING_MASK;
    }
    r->tail = tail;
    return count;
}

static uint32_t sha1_rotl32(uint32_t value, unsigned bits)
{
    return (value << bits) | (value >> (32U - bits));
}

/* Compute SHA-1 digest (RFC 3174) for WebSocket handshake */
static void sha1_compute(const uint8_t *data, size_t len, uint8_t digest[20])
{
    uint32_t h0 = 0x67452301U;
    uint32_t h1 = 0xEFCDAB89U;
    uint32_t h2 = 0x98BADCFEU;
    uint32_t h3 = 0x10325476U;
    uint32_t h4 = 0xC3D2E1F0U;

    const size_t total_len = ((len + 9U + 63U) / 64U) * 64U;
    uint8_t block[64];
    uint32_t w[80];
    const uint64_t bit_len = (uint64_t)len * 8ULL;

    for (size_t offset = 0U; offset < total_len; offset += 64U) {
        for (size_t i = 0U; i < 64U; ++i) {
            const size_t idx = offset + i;
            if (idx < len) {
                block[i] = data[idx];
            } else if (idx == len) {
                block[i] = 0x80U;
            } else if (idx >= total_len - 8U) {
                const unsigned shift = (unsigned)((total_len - 1U - idx) * 8U);
                block[i] = (uint8_t)((bit_len >> shift) & 0xFFULL);
            } else {
                block[i] = 0U;
            }
        }

        for (size_t i = 0U; i < 16U; ++i) {
            w[i] = ((uint32_t)block[i * 4U] << 24) |
                   ((uint32_t)block[i * 4U + 1U] << 16) |
                   ((uint32_t)block[i * 4U + 2U] << 8) |
                   (uint32_t)block[i * 4U + 3U];
        }
        for (size_t i = 16U; i < 80U; ++i) {
            w[i] = sha1_rotl32(w[i - 3U] ^ w[i - 8U] ^ w[i - 14U] ^ w[i - 16U], 1U);
        }

        uint32_t a = h0;
        uint32_t b = h1;
        uint32_t c = h2;
        uint32_t d = h3;
        uint32_t e = h4;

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

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    const uint32_t state[5] = { h0, h1, h2, h3, h4 };
    for (size_t i = 0U; i < 5U; ++i) {
        digest[i * 4U]      = (uint8_t)((state[i] >> 24) & 0xFFU);
        digest[i * 4U + 1U] = (uint8_t)((state[i] >> 16) & 0xFFU);
        digest[i * 4U + 2U] = (uint8_t)((state[i] >> 8) & 0xFFU);
        digest[i * 4U + 3U] = (uint8_t)(state[i] & 0xFFU);
    }
}

/* Encode binary input as null-terminated Base64 string */
static void base64_encode(const uint8_t *src, size_t len, char *dst, size_t dst_size)
{
    static const char tbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t out = 0U;

    for (size_t i = 0U; i < len && (out + 4U) < dst_size; i += 3U) {
        uint32_t v = ((uint32_t)src[i]) << 16;
        if (i + 1U < len) {
            v |= ((uint32_t)src[i + 1U]) << 8;
        }
        if (i + 2U < len) {
            v |= (uint32_t)src[i + 2U];
        }

        dst[out++] = tbl[(v >> 18) & 0x3FU];
        dst[out++] = tbl[(v >> 12) & 0x3FU];
        dst[out++] = (i + 1U < len) ? tbl[(v >> 6) & 0x3FU] : '=';
        dst[out++] = (i + 2U < len) ? tbl[v & 0x3FU] : '=';
    }

    if (dst_size > 0U) {
        dst[(out < dst_size) ? out : (dst_size - 1U)] = '\0';
    }
}

/* Compute Sec-WebSocket-Accept header value per RFC 6455 */
void ws_compute_accept(const char *client_key, char out_b64[32])
{
    char combined[128];
    uint8_t digest[20];
    int n = snprintf(combined, sizeof(combined), "%s%s",
                     (client_key != NULL) ? client_key : "", WS_GUID);
    if (n < 0) {
        out_b64[0] = '\0';
        return;
    }
    size_t msg_len = (size_t)n;
    if (msg_len >= sizeof(combined)) {
        msg_len = sizeof(combined) - 1U;
    }
    sha1_compute((const uint8_t *)combined, msg_len, digest);
    base64_encode(digest, sizeof(digest), out_b64, 32U);
}

static bool parse_tci_bool(const char *s, bool *out)
{
    if (s == NULL || out == NULL) {
        return false;
    }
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
    c->in_use = false;
    c->http_len = 0U;
    c->init_pending = false;
    c->init_len = 0U;
    c->cmd_len = 0U;
    memset(&c->ws, 0, sizeof(c->ws));
    g_stats.active_clients = count_open_clients();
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

    /* Single unfragmented frame (FIN = 1); server frames are never masked */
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

    /* Coalesce WebSocket header and small payload into one tcp_write call */
    if (body_len == 0U && (ws_hdr_len + hdr_len) <= 1600U) {
        uint8_t combined[1600];
        memcpy(combined, ws_hdr, ws_hdr_len);
        if (hdr_len > 0U) {
            memcpy(combined + ws_hdr_len, hdr, hdr_len);
        }
        err_t err = tcp_write(c->pcb, combined, (u16_t)(ws_hdr_len + hdr_len),
                              TCP_WRITE_FLAG_COPY);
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

/* Broadcast a 64-byte TCI stream header followed by raw sample bytes */
err_t tci_broadcast_stream(uint32_t rx, uint32_t sample_rate, uint32_t format,
                           uint32_t stream_type, uint32_t channels,
                           uint32_t sample_count, const void *samples,
                           size_t sample_bytes)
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
        if (g_clients[i].in_use && g_clients[i].state == WS_STATE_OPEN) {
            err_t e = ws_send_frame(&g_clients[i], 0x02U, hdr, sizeof(hdr), samples, sample_bytes);
            if (e != ERR_OK) {
                last = e;
            }
        }
    }
    return last;
}

/* Attempt to transmit the staged single-frame init burst; keep pending on ERR_MEM */
static void tci_flush_init_burst(tci_client_t *c)
{
    if (!c || !c->in_use || !c->init_pending || c->init_len == 0U) {
        return;
    }
    err_t err = ws_send_frame(c, 0x01U, c->init_buf, c->init_len, NULL, 0U);
    if (err == ERR_OK) {
        c->init_pending = false;
        c->init_len = 0U;
    }
}

/* Pack all init commands through READY; into one WebSocket text frame */
static void tci_send_init_burst(tci_client_t *c)
{
    size_t off = 0U;
    const size_t cap = sizeof(c->init_buf);

    int n = snprintf(
        c->init_buf + off, cap - off,
        "PROTOCOL:ExpertSDR3,2.1;"
        "DEVICE:HFTRX;"
        "RECEIVE_ONLY:false;"
        "TRX_COUNT:1;"
        "CHANNELS_COUNT:2;"
        "VFO_LIMITS:100000,60000000;"
        "IF_LIMITS:-96000,96000;"
        "MODULATIONS_LIST:AM,SAM,DSB,LSB,USB,CWL,CWU,NFM,DIGL,DIGU;"
        "IQ_SAMPLERATE:96000;"
        "AUDIO_SAMPLERATE:48000;"
    );
    if (n > 0 && (size_t)n < (cap - off)) {
        off += (size_t)n;
    }

    for (unsigned rx = 0U; rx < TCI_MAX_RX; ++rx) {
        const tci_rx_state_t *rs = &g_radio.rx[rx];
        n = snprintf(
            c->init_buf + off, cap - off,
            "VFO:%u,0,%llu;"
            "VFO:%u,1,%llu;"
            "MODULATION:%u,%s;"
            "RX_FILTER_BAND:%u,%ld,%ld;"
            "RIT_ENABLE:%u,%s;"
            "RIT_OFFSET:%u,%ld;"
            "XIT_ENABLE:%u,%s;"
            "XIT_OFFSET:%u,%ld;"
            "SPLIT_ENABLE:%u,%s;"
            "DRIVE:%u,%lu;"
            "TUNE:%u,%s;"
            "TRX:%u,%s;",
            rx, (unsigned long long)rs->vfo_hz[0],
            rx, (unsigned long long)rs->vfo_hz[1],
            rx, rs->mod,
            rx, (long)rs->filter_low_hz, (long)rs->filter_high_hz,
            rx, rs->rit_enable ? "true" : "false",
            rx, (long)rs->rit_offset_hz,
            rx, rs->xit_enable ? "true" : "false",
            rx, (long)rs->xit_offset_hz,
            rx, rs->split_enable ? "true" : "false",
            rx, (unsigned long)rs->drive_pct,
            rx, rs->tune_on ? "true" : "false",
            rx, rs->tx_on ? "true" : "false"
        );
        if (n > 0 && (size_t)n < (cap - off)) {
            off += (size_t)n;
        }
    }

    n = snprintf(c->init_buf + off, cap - off, "READY;");
    if (n > 0 && (size_t)n < (cap - off)) {
        off += (size_t)n;
    }

    c->init_len = off;
    c->init_pending = (off > 0U);
    tci_flush_init_burst(c);
}

static err_t tci_on_sent(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
    (void)tpcb;
    (void)len;
    tci_client_t *c = (tci_client_t *)arg;
    if (c != NULL && c->in_use && c->init_pending) {
        tci_flush_init_burst(c);
    }
    return ERR_OK;
}

static void tci_handle_command(char *cmd)
{
    g_stats.commands_received++;

    PRINTF("tci_handle_command: '%s'\n", cmd);

    char *colon = strchr(cmd, ':');
    char *args = NULL;
    if (colon != NULL) {
        *colon = '\0';
        args = colon + 1;
    }
    if (args == NULL) {
        g_stats.commands_unknown++;
        return;
    }

    char out[128];
    unsigned rx = 0U;
    bool handled = false;

    if (strcasecmp(cmd, "VFO") == 0) {
        unsigned vfo = 0U;
        unsigned long long hz = 0ULL;
        if (sscanf(args, "%u,%u,%llu", &rx, &vfo, &hz) == 3 && rx < TCI_MAX_RX && vfo < 2U) {
            g_radio.rx[rx].vfo_hz[vfo] = (uint64_t)hz;
            trx_hw_set_vfo(rx, vfo, (uint64_t)hz);
            snprintf(out, sizeof(out), "VFO:%u,%u,%llu;", rx, vfo, hz);
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "MODULATION") == 0) {
        char mod[16] = {0};
        if (sscanf(args, "%u,%15s", &rx, mod) == 2 && rx < TCI_MAX_RX) {
            /* Copy full 16-byte null-terminated buffer to avoid -Wstringop-truncation */
            memcpy(g_radio.rx[rx].mod, mod, sizeof(g_radio.rx[rx].mod));
            g_radio.rx[rx].mod[sizeof(g_radio.rx[rx].mod) - 1U] = '\0';
            trx_hw_set_mod(rx, g_radio.rx[rx].mod);
            snprintf(out, sizeof(out), "MODULATION:%u,%s;", rx, g_radio.rx[rx].mod);
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "TRX") == 0) {
        char flag[8] = {0};
        bool on = false;
        if (sscanf(args, "%u,%7s", &rx, flag) == 2 && rx < TCI_MAX_RX && parse_tci_bool(flag, &on)) {
            g_radio.rx[rx].tx_on = on;
            trx_hw_set_ptt(rx, on);
            snprintf(out, sizeof(out), "TRX:%u,%s;", rx, on ? "true" : "false");
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "RIT_ENABLE") == 0) {
        char flag[8] = {0};
        bool en = false;
        if (sscanf(args, "%u,%7s", &rx, flag) == 2 && rx < TCI_MAX_RX && parse_tci_bool(flag, &en)) {
            g_radio.rx[rx].rit_enable = en;
            trx_hw_set_rit_enable(rx, en);
            snprintf(out, sizeof(out), "RIT_ENABLE:%u,%s;", rx, en ? "true" : "false");
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "RIT_OFFSET") == 0) {
        long offset = 0L;
        if (sscanf(args, "%u,%ld", &rx, &offset) == 2 && rx < TCI_MAX_RX) {
            g_radio.rx[rx].rit_offset_hz = (int32_t)offset;
            trx_hw_set_rit_offset(rx, (int32_t)offset);
            snprintf(out, sizeof(out), "RIT_OFFSET:%u,%ld;", rx, offset);
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "XIT_ENABLE") == 0) {
        char flag[8] = {0};
        bool en = false;
        if (sscanf(args, "%u,%7s", &rx, flag) == 2 && rx < TCI_MAX_RX && parse_tci_bool(flag, &en)) {
            g_radio.rx[rx].xit_enable = en;
            trx_hw_set_xit_enable(rx, en);
            snprintf(out, sizeof(out), "XIT_ENABLE:%u,%s;", rx, en ? "true" : "false");
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "XIT_OFFSET") == 0) {
        long offset = 0L;
        if (sscanf(args, "%u,%ld", &rx, &offset) == 2 && rx < TCI_MAX_RX) {
            g_radio.rx[rx].xit_offset_hz = (int32_t)offset;
            trx_hw_set_xit_offset(rx, (int32_t)offset);
            snprintf(out, sizeof(out), "XIT_OFFSET:%u,%ld;", rx, offset);
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "SPLIT_ENABLE") == 0) {
        char flag[8] = {0};
        bool en = false;
        if (sscanf(args, "%u,%7s", &rx, flag) == 2 && rx < TCI_MAX_RX && parse_tci_bool(flag, &en)) {
            g_radio.rx[rx].split_enable = en;
            trx_hw_set_split_enable(rx, en);
            snprintf(out, sizeof(out), "SPLIT_ENABLE:%u,%s;", rx, en ? "true" : "false");
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "DRIVE") == 0) {
        unsigned long drive = 0UL;
        if (sscanf(args, "%u,%lu", &rx, &drive) == 2 && rx < TCI_MAX_RX) {
            if (drive > 100UL) {
                drive = 100UL;
            }
            g_radio.rx[rx].drive_pct = (uint32_t)drive;
            trx_hw_set_drive(rx, (uint32_t)drive);
            snprintf(out, sizeof(out), "DRIVE:%u,%lu;", rx, drive);
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "TUNE") == 0) {
        char flag[8] = {0};
        bool en = false;
        if (sscanf(args, "%u,%7s", &rx, flag) == 2 && rx < TCI_MAX_RX && parse_tci_bool(flag, &en)) {
            g_radio.rx[rx].tune_on = en;
            trx_hw_set_tune(rx, en);
            snprintf(out, sizeof(out), "TUNE:%u,%s;", rx, en ? "true" : "false");
            tci_broadcast_text(out);
            handled = true;
        }
    } else if (strcasecmp(cmd, "RX_FILTER_BAND") == 0) {
        long low_hz = 0L;
        long high_hz = 0L;
        if (sscanf(args, "%u,%ld,%ld", &rx, &low_hz, &high_hz) == 3 &&
            rx < TCI_MAX_RX && low_hz < high_hz) {
            g_radio.rx[rx].filter_low_hz = (int32_t)low_hz;
            g_radio.rx[rx].filter_high_hz = (int32_t)high_hz;
            trx_hw_set_rx_filter_band(rx, (int32_t)low_hz, (int32_t)high_hz);
            snprintf(out, sizeof(out), "RX_FILTER_BAND:%u,%ld,%ld;", rx, low_hz, high_hz);
            tci_broadcast_text(out);
            handled = true;
        }
    }

    if (handled) {
        g_stats.commands_handled++;
    } else {
        /* Ignore unknown commands per TCI specification */
        g_stats.commands_unknown++;
    }
}

static void tci_feed_text_byte(tci_client_t *c, uint8_t b)
{
    char ch = (char)b;
    if (ch == '\r' || ch == '\n') {
        return;
    }
    if (ch == ';') {
        c->cmd_buf[c->cmd_len] = '\0';
        if (c->cmd_len > 0U) {
            tci_handle_command(c->cmd_buf);
        }
        c->cmd_len = 0U;
    } else if (c->cmd_len + 1U < TCI_CMD_BUF_SIZE) {
        c->cmd_buf[c->cmd_len++] = ch;
    } else {
        /* Drop oversized command until the next semicolon delimiter */
        c->cmd_len = 0U;
    }
}

static void ws_reset_frame_parser(ws_stream_parser_t *ws)
{
    ws->stage = WS_RX_HDR_BASE;
    ws->hdr_pos = 0U;
    ws->hdr_need = 2U;
    ws->payload_len = 0ULL;
    ws->payload_pos = 0ULL;
    ws->tci_rx = 0U;
    ws->ctrl_len = 0U;
}

static void ws_finish_payload(tci_client_t *c)
{
    ws_stream_parser_t *ws = &c->ws;
    if (ws->opcode == 0x09U) {
        /* Reply to WebSocket Ping with Pong echoing the payload */
        (void)ws_send_frame(c, 0x0AU, ws->ctrl_buf, ws->ctrl_len, NULL, 0U);
    } else if (ws->opcode == 0x08U) {
        tci_client_close(c);
        return;
    }
    ws_reset_frame_parser(ws);
}

/*
 * Stream bytes directly out of an LwIP pbuf payload segment: unmask in place
 * on the fly using (payload_pos & 3) and write TX audio samples straight into
 * the per-receiver ring buffer without intermediate frame reassembly.
 */
static void ws_stream_feed(tci_client_t *c, const uint8_t *data, size_t len)
{
    ws_stream_parser_t *ws = &c->ws;
    size_t idx = 0U;

    while (c->in_use && idx < len) {
        if (ws->stage == WS_RX_HDR_BASE) {
            ws->hdr_tmp[ws->hdr_pos++] = data[idx++];
            if (ws->hdr_pos == 2U) {
                uint8_t b0 = ws->hdr_tmp[0];
                uint8_t b1 = ws->hdr_tmp[1];
                uint8_t op = b0 & 0x0FU;

                ws->fin = (b0 & 0x80U) != 0U;
                /* Preserve active opcode across continuation frames (opcode 0x0) */
                if (op != 0x00U) {
                    ws->opcode = op;
                }
                ws->masked = (b1 & 0x80U) != 0U;
                uint8_t plen7 = b1 & 0x7FU;
                ws->hdr_pos = 0U;

                if (plen7 == 126U) {
                    ws->stage = WS_RX_HDR_EXT16;
                    ws->hdr_need = 2U;
                } else if (plen7 == 127U) {
                    ws->stage = WS_RX_HDR_EXT64;
                    ws->hdr_need = 8U;
                } else {
                    ws->payload_len = (uint64_t)plen7;
                    if (ws->masked) {
                        ws->stage = WS_RX_HDR_MASK;
                        ws->hdr_need = 4U;
                    } else {
                        ws->stage = WS_RX_PAYLOAD;
                        ws->payload_pos = 0ULL;
                        if (ws->payload_len == 0ULL) {
                            ws_finish_payload(c);
                        }
                    }
                }
            }
        } else if (ws->stage == WS_RX_HDR_EXT16) {
            ws->hdr_tmp[ws->hdr_pos++] = data[idx++];
            if (ws->hdr_pos == 2U) {
                ws->payload_len = ((uint64_t)ws->hdr_tmp[0] << 8) | (uint64_t)ws->hdr_tmp[1];
                ws->hdr_pos = 0U;
                if (ws->masked) {
                    ws->stage = WS_RX_HDR_MASK;
                    ws->hdr_need = 4U;
                } else {
                    ws->stage = WS_RX_PAYLOAD;
                    ws->payload_pos = 0ULL;
                    if (ws->payload_len == 0ULL) {
                        ws_finish_payload(c);
                    }
                }
            }
        } else if (ws->stage == WS_RX_HDR_EXT64) {
            ws->hdr_tmp[ws->hdr_pos++] = data[idx++];
            if (ws->hdr_pos == 8U) {
                uint64_t plen = 0ULL;
                for (size_t i = 0U; i < 8U; ++i) {
                    plen = (plen << 8) | (uint64_t)ws->hdr_tmp[i];
                }
                ws->payload_len = plen;
                ws->hdr_pos = 0U;
                if (ws->masked) {
                    ws->stage = WS_RX_HDR_MASK;
                    ws->hdr_need = 4U;
                } else {
                    ws->stage = WS_RX_PAYLOAD;
                    ws->payload_pos = 0ULL;
                    if (ws->payload_len == 0ULL) {
                        ws_finish_payload(c);
                    }
                }
            }
        } else if (ws->stage == WS_RX_HDR_MASK) {
            ws->mask[ws->hdr_pos++] = data[idx++];
            if (ws->hdr_pos == 4U) {
                ws->hdr_pos = 0U;
                ws->stage = WS_RX_PAYLOAD;
                ws->payload_pos = 0ULL;
                if (ws->payload_len == 0ULL) {
                    ws_finish_payload(c);
                }
            }
        } else {
            /* WS_RX_PAYLOAD: process up to the end of this frame or pbuf chunk */
            uint64_t frame_rem = ws->payload_len - ws->payload_pos;
            size_t chunk = len - idx;
            if ((uint64_t)chunk > frame_rem) {
                chunk = (size_t)frame_rem;
            }

            if (ws->opcode == 0x02U) {
                size_t pushed = 0U;
                for (size_t i = 0U; i < chunk; ++i) {
                    uint8_t b = data[idx + i];
                    if (ws->masked) {
                        b ^= ws->mask[(ws->payload_pos + i) & 3ULL];
                    }
                    uint64_t pos = ws->payload_pos + i;
                    if (pos < TCI_STREAM_HDR_SZ) {
                        ws->tci_hdr[pos] = b;
                        if (pos == (TCI_STREAM_HDR_SZ - 1U)) {
                            uint32_t rx = read_le32(&ws->tci_hdr[0]);
                            ws->tci_rx = (rx < TCI_MAX_RX) ? rx : 0U;
                        }
                    } else if (tx_ring_push_byte(ws->tci_rx, b)) {
                        ++pushed;
                    }
                }
                if (pushed > 0U) {
                    /* Notify optional hook that new unmasked samples landed in ring */
                    trx_hw_push_tx_audio(ws->tci_rx, NULL, pushed);
                }
            } else if (ws->opcode == 0x01U) {
                for (size_t i = 0U; i < chunk; ++i) {
                    uint8_t b = data[idx + i];
                    if (ws->masked) {
                        b ^= ws->mask[(ws->payload_pos + i) & 3ULL];
                    }
                    tci_feed_text_byte(c, b);
                }
            } else {
                for (size_t i = 0U; i < chunk; ++i) {
                    uint8_t b = data[idx + i];
                    if (ws->masked) {
                        b ^= ws->mask[(ws->payload_pos + i) & 3ULL];
                    }
                    if (ws->ctrl_len < sizeof(ws->ctrl_buf)) {
                        ws->ctrl_buf[ws->ctrl_len++] = b;
                    }
                }
            }

            idx += chunk;
            ws->payload_pos += (uint64_t)chunk;
            if (ws->payload_pos == ws->payload_len) {
                ws_finish_payload(c);
            }
        }
    }
}

static size_t ws_try_http_upgrade(tci_client_t *c, const uint8_t *data, size_t len)
{
    size_t avail = (TCI_RX_BUF_SIZE - 1U) - c->http_len;
    size_t take = (len < avail) ? len : avail;
    if (take > 0U) {
        memcpy(c->http_buf + c->http_len, data, take);
        c->http_len += take;
    }
    c->http_buf[c->http_len] = '\0';

    char *hdr_end = strstr((char *)c->http_buf, "\r\n\r\n");
    if (hdr_end == NULL) {
        return take;
    }

    char *key_hdr = strstr((char *)c->http_buf, "Sec-WebSocket-Key:");
    if (key_hdr == NULL) {
        key_hdr = strstr((char *)c->http_buf, "sec-websocket-key:");
    }
    if (key_hdr == NULL) {
        tci_client_close(c);
        return len;
    }

    key_hdr += strlen("Sec-WebSocket-Key:");
    while (*key_hdr == ' ' || *key_hdr == '\t') {
        ++key_hdr;
    }
    char client_key[64] = {0};
    size_t k = 0U;
    while (*key_hdr != '\r' && *key_hdr != '\n' && *key_hdr != '\0' && k + 1U < sizeof(client_key)) {
        client_key[k++] = *key_hdr++;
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

    size_t prev_len = c->http_len - take;
    size_t hdr_total = (size_t)(hdr_end + 4 - (char *)c->http_buf);
    size_t consumed_from_chunk = (hdr_total > prev_len) ? (hdr_total - prev_len) : 0U;

    c->state = WS_STATE_OPEN;
    c->http_len = 0U;
    ws_reset_frame_parser(&c->ws);
    g_stats.active_clients = count_open_clients();

    tcp_write(c->pcb, resp, (u16_t)resp_len, TCP_WRITE_FLAG_COPY);
    tcp_output(c->pcb);
    tci_send_init_burst(c);

    return consumed_from_chunk;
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

    /* Walk chained pbuf segments directly with zero intermediate frame copy */
    for (struct pbuf *q = p; q != NULL && c->in_use; q = q->next) {
        const uint8_t *seg = (const uint8_t *)q->payload;
        size_t seg_len = (size_t)q->len;
        size_t offset = 0U;

        if (c->state == WS_STATE_HTTP) {
            offset = ws_try_http_upgrade(c, seg, seg_len);
        }
        if (c->in_use && c->state == WS_STATE_OPEN && offset < seg_len) {
            ws_stream_feed(c, seg + offset, seg_len - offset);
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
        /* LwIP has already freed the pcb before invoking the error callback */
        c->pcb = NULL;
        c->in_use = false;
        c->init_pending = false;
        g_stats.active_clients = count_open_clients();
    }
}

static err_t tci_on_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
	TP();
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
	TP();

    memset(slot, 0, sizeof(*slot));
    slot->in_use = true;
    slot->state = WS_STATE_HTTP;
    slot->pcb = newpcb;
    ws_reset_frame_parser(&slot->ws);

    /* Disable Nagle to avoid stalling small TCI control frames */
    tcp_nagle_disable(newpcb);
    tcp_arg(newpcb, slot);
    tcp_recv(newpcb, tci_on_recv);
    tcp_sent(newpcb, tci_on_sent);
    tcp_err(newpcb, tci_on_err);
    return ERR_OK;
}

err_t tci_server_init(void)
{
    memset(g_tx_rings, 0, sizeof(g_tx_rings));
    memset(&g_stats, 0, sizeof(g_stats));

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
