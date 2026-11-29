/* JTTY (4-GFSK) TX/RX Modem Implementation
 * Polyphase FIR Decimation, Half-Bin Interleaved FFT, AFC & 64-State Soft Viterbi
 * Adapted for hftrx / CMSIS-DSP architecture
 */
#include "hardware.h"
#include "audio.h"
#if WITHIF4DSP
#include "jtty_modem.h"

/* Convolutional code parameters (K=7, rate 1/2, G1=0171, G2=0133) */
#define JTTY_VITERBI_STATES         64U
#define JTTY_VITERBI_POLY1          0x79U
#define JTTY_VITERBI_POLY2          0x5BU

/* 4-FSK Sync sequence (9 symbols, values 0..3) */
static const uint8_t jtty_sync_vec [JTTY_SYNC_SYMBOLS] = { 0U, 2U, 3U, 1U, 2U, 0U, 3U, 1U, 0U };

/* Clamp helper using FMAXF and FMINF from dspdefines.h */
static FLOAT_t jtty_clamp(const FLOAT_t val, const FLOAT_t min_val, const FLOAT_t max_val)
{
    return FMINF(FMAXF(val, min_val), max_val);
}

/* Map ASCII character to 6-bit JTTY free-text alphabet (0..63) */
static uint8_t jtty_ascii_to_6bit(const char ch)
{
    if ((ch >= '0') && (ch <= '9'))
    {
        return (uint8_t) (ch - '0');          /* 0..9 */
    }
    if ((ch >= 'A') && (ch <= 'Z'))
    {
        return (uint8_t) (ch - 'A' + 10);     /* 10..35 */
    }
    if ((ch >= 'a') && (ch <= 'z'))
    {
        return (uint8_t) (ch - 'a' + 10);     /* Upper-case fold */
    }
    switch (ch)
    {
        case ' ': return 36U;
        case '+': return 37U;
        case '-': return 38U;
        case '.': return 39U;
        case '/': return 40U;
        case '?': return 41U;
        case ',': return 42U;
        case '!': return 43U;
        case '=': return 44U;
        case ':': return 45U;
        default:  return 36U; /* Space fallback */
    }
}

/* Map 6-bit JTTY code back to ASCII character */
static char jtty_6bit_to_ascii(const uint8_t code)
{
    const uint8_t c = code & 0x3FU;
    if (c <= 9U)
    {
        return (char) ('0' + c);
    }
    if (c <= 35U)
    {
        return (char) ('A' + (c - 10U));
    }
    switch (c)
    {
        case 36U: return ' ';
        case 37U: return '+';
        case 38U: return '-';
        case 39U: return '.';
        case 40U: return '/';
        case 41U: return '?';
        case 42U: return ',';
        case 43U: return '!';
        case 44U: return '=';
        case 45U: return ':';
        default:  return ' ';
    }
}

/* Compute CRC-12 over 38 payload bits */
static uint16_t jtty_crc12(const uint64_t data38)
{
    uint16_t crc = 0U;
    uint32_t i;
    for (i = 0U; i < 38U; ++i)
    {
        const uint16_t bit = (uint16_t) ((data38 >> (37U - i)) & 1ULL);
        const uint16_t msb = (crc >> 11U) & 1U;
        crc = (uint16_t) ((crc << 1U) & 0x0FFFU);
        if ((msb ^ bit) != 0U)
        {
            crc ^= 0x080FU; /* Standard CRC-12 polynomial */
        }
    }
    return crc;
}

/* Compute parity of 7-bit register masked by polynomial */
static uint8_t jtty_parity7(const uint8_t val)
{
    uint8_t v = val;
    v ^= (uint8_t) (v >> 4U);
    v ^= (uint8_t) (v >> 2U);
    v ^= (uint8_t) (v >> 1U);
    return (uint8_t) (v & 1U);
}

/* =========================================================================
 * TX MODULATOR IMPLEMENTATION
 * ========================================================================= */

static void jtty_init_gaussian_fir(jtty_tx_ctx_t * const ctx)
{
    const uint32_t sps = (uint32_t) ROUNDF(ctx->sample_rate / JTTY_SYMBOL_RATE);
    uint32_t taps = sps * JTTY_GAUSS_SPAN_SYMS;

    if ((taps % 2U) == 0U)
    {
        taps += 1U;
    }
    if (taps > JTTY_MAX_FIR_TAPS)
    {
        taps = JTTY_MAX_FIR_TAPS;
    }
    ctx->fir_num_taps = taps;

    /* Alpha parameter for Gaussian filter: alpha = sqrt(ln(2)/2) / BT */
    const FLOAT_t alpha = 0.5887050112577373 / JTTY_GAUSS_BT;
    const FLOAT_t half_span = (FLOAT_t) (taps - 1U) * 0.5;
    FLOAT_t sum = 0.0;
    uint32_t i;

    for (i = 0U; i < taps; ++i)
    {
        const FLOAT_t t_norm = ((FLOAT_t) i - half_span) / (FLOAT_t) sps;
        const FLOAT_t x = 3.14159265358979323846 * t_norm / alpha;
        const FLOAT_t coeff = EXPF(-2.0 * x * x);
        ctx->fir_coeffs [i] = coeff;
        sum += coeff;
    }

    if (sum > 0.0)
    {
        const FLOAT_t inv_sum = 1.0 / sum;
        for (i = 0U; i < taps; ++i)
        {
            ctx->fir_coeffs [i] *= inv_sum;
        }
    }

    for (i = 0U; i < (taps + 1U); ++i)
    {
        ctx->fir_state [i] = 0.0;
    }

    ARM_MORPH(arm_fir_init)(&ctx->gauss_fir, (uint16_t) taps, ctx->fir_coeffs, ctx->fir_state, 1U);
}

/* Pack up to 6 ASCII characters from FIFO into a 59-symbol JTTY frame (pads remainder with spaces) */
static int jtty_tx_build_next_frame(jtty_tx_ctx_t * const ctx)
{
    if (ctx->fifo_head == ctx->fifo_tail)
    {
        return 0; /* FIFO empty */
    }

    uint64_t payload38 = 0ULL;
    uint32_t chars_packed = 0U;
    uint32_t i;

    for (i = 0U; i < 6U; ++i)
    {
        uint8_t code6 = 36U; /* Space padding up to 6-char frame boundary */
        if (ctx->fifo_head != ctx->fifo_tail)
        {
            const char ch = ctx->ascii_fifo [ctx->fifo_tail];
            ctx->fifo_tail = (ctx->fifo_tail + 1U) % JTTY_TX_ASCII_FIFO_SIZE;
            code6 = jtty_ascii_to_6bit(ch);
            chars_packed += 1U;
        }
        payload38 = (payload38 << 6U) | (uint64_t) code6;
    }

    /* Bit 1: Free-text frame type (1), Bit 0: EOM flag (1 if FIFO is now empty) */
    const uint64_t is_eom = (ctx->fifo_head == ctx->fifo_tail) ? 1ULL : 0ULL;
    payload38 = (payload38 << 2U) | 0x02ULL | is_eom;

    /* Append 12-bit CRC -> 50 bits total */
    const uint16_t crc = jtty_crc12(payload38);
    const uint64_t frame50 = (payload38 << 12U) | (uint64_t) crc;

    /* Rate 1/2 Convolutional Encoder (K=7, G1=0171, G2=0133) -> 100 bits -> 50 Gray dibits */
    uint8_t conv_reg = 0U;
    uint8_t data_dibits [JTTY_DATA_SYMBOLS];

    for (i = 0U; i < JTTY_PAYLOAD_BITS; ++i)
    {
        const uint8_t in_bit = (uint8_t) ((frame50 >> (49U - i)) & 1ULL);
        conv_reg = (uint8_t) (((conv_reg << 1U) | in_bit) & 0x7FU);

        const uint8_t p1 = jtty_parity7(conv_reg & JTTY_VITERBI_POLY1);
        const uint8_t p2 = jtty_parity7(conv_reg & JTTY_VITERBI_POLY2);

        const uint8_t dibit = (uint8_t) ((p1 << 1U) | p2);
        data_dibits [i] = dibit ^ (dibit >> 1U);
    }

    /* Assemble 59-symbol frame: [9 sync symbols] + [50 data symbols] */
    for (i = 0U; i < JTTY_SYNC_SYMBOLS; ++i)
    {
        ctx->frame_syms [i] = jtty_sync_vec [i];
    }
    for (i = 0U; i < JTTY_DATA_SYMBOLS; ++i)
    {
        ctx->frame_syms [JTTY_SYNC_SYMBOLS + i] = data_dibits [i];
    }

    ctx->sym_idx = 0U;
    return (chars_packed > 0U) ? 1 : 0;
}

void jtty_tx_init(jtty_tx_ctx_t * const ctx, const FLOAT_t sample_rate, const FLOAT_t center_freq_hz)
{
    ctx->sample_rate = sample_rate;
    ctx->samples_per_symbol = sample_rate / JTTY_SYMBOL_RATE;
    ctx->sample_counter = 0.0;
    ctx->center_freq_hz = center_freq_hz;
    ctx->tone_spacing_hz = JTTY_TONE_SPACING_HZ;
    ctx->phase_acc = 0.0;
    ctx->is_active = 0;
    ctx->fifo_head = 0U;
    ctx->fifo_tail = 0U;
    ctx->sym_idx = JTTY_FRAME_SYMBOLS;

    jtty_init_gaussian_fir(ctx);
}

int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch)
{
    const uint32_t next_head = (ctx->fifo_head + 1U) % JTTY_TX_ASCII_FIFO_SIZE;
    if (next_head == ctx->fifo_tail)
    {
        return 0; /* Buffer full */
    }
    ctx->ascii_fifo [ctx->fifo_head] = ch;
    ctx->fifo_head = next_head;

    if (ctx->is_active == 0)
    {
        if (jtty_tx_build_next_frame(ctx) != 0)
        {
            ctx->sample_counter = 0.0;
            ctx->is_active = 1;
        }
    }
    return 1;
}

/* Queue a null-terminated string and pad with trailing spaces to a 6-character frame boundary */
uint32_t jtty_tx_put_string(jtty_tx_ctx_t * const ctx, const char * const str)
{
    if (str == (const char *) 0)
    {
        return 0U;
    }

    uint32_t pushed = 0U;
    const char * ptr = str;

    while (*ptr != '\0')
    {
        if (jtty_tx_put_char(ctx, *ptr) == 0)
        {
            return pushed; /* FIFO full */
        }
        pushed += 1U;
        ptr += 1;
    }

    /* Pad with explicit spaces up to the next 6-character frame boundary */
    const uint32_t rem = pushed % 6U;
    if (rem != 0U)
    {
        const uint32_t pad_count = 6U - rem;
        uint32_t p;
        for (p = 0U; p < pad_count; ++p)
        {
            if (jtty_tx_put_char(ctx, ' ') == 0)
            {
                break;
            }
        }
    }

    return pushed;
}

int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx)
{
    return ctx->is_active;
}

COMPLEX_t jtty_tx_process_sample(jtty_tx_ctx_t * const ctx)
{
    COMPLEX_t iq_out = { 0.0, 0.0 };

    if (ctx->is_active == 0)
    {
        return iq_out;
    }

    const uint8_t sym = ctx->frame_syms [ctx->sym_idx] & 0x03U;

    ctx->sample_counter += 1.0;
    if (ctx->sample_counter >= ctx->samples_per_symbol)
    {
        ctx->sample_counter -= ctx->samples_per_symbol;
        ctx->sym_idx += 1U;

        if (ctx->sym_idx >= JTTY_FRAME_SYMBOLS)
        {
            if (jtty_tx_build_next_frame(ctx) == 0)
            {
                ctx->is_active = 0;
                return iq_out;
            }
        }
    }

    const FLOAT_t sym_offset = ((FLOAT_t) sym - 1.5) * ctx->tone_spacing_hz;
    FLOAT_t shaped_freq = 0.0;
    ARM_MORPH(arm_fir)(&ctx->gauss_fir, &sym_offset, &shaped_freq, 1U);

    const FLOAT_t inst_freq = ctx->center_freq_hz + shaped_freq;
    const FLOAT_t two_pi = 6.28318530717958647692;
    const FLOAT_t pi = 3.14159265358979323846;

    ctx->phase_acc += (two_pi * inst_freq) / ctx->sample_rate;
    if (ctx->phase_acc > pi)
    {
        ctx->phase_acc -= two_pi;
    }
    else if (ctx->phase_acc < -pi)
    {
        ctx->phase_acc += two_pi;
    }

    iq_out.i = jtty_clamp(COSF(ctx->phase_acc), -1.0, 1.0);
    iq_out.q = jtty_clamp(SINF(ctx->phase_acc), -1.0, 1.0);

    return iq_out;
}

/* =========================================================================
 * RX DEMODULATOR IMPLEMENTATION (POLYPHASE FIR DECIMATOR + HALF-BIN FFT + VITERBI)
 * ========================================================================= */

/* Design windowed-sinc anti-aliasing low-pass FIR for polyphase decimator */
static void jtty_rx_init_decimator(jtty_rx_ctx_t * const ctx)
{
    uint32_t m = (uint32_t) ROUNDF(ctx->ext_sample_rate / JTTY_RX_INT_FS);
    if (m < 1U)
    {
        m = 1U;
    }
    if (m > JTTY_RX_MAX_DECIM_FACTOR)
    {
        m = JTTY_RX_MAX_DECIM_FACTOR;
    }

    const uint32_t num_taps = m * JTTY_RX_DECIM_TAPS_PER_PH;
    ctx->decim_factor = m;
    ctx->decim_num_taps = num_taps;
    ctx->decim_in_count = 0U;

    /* Cutoff frequency: 0.42 * (JTTY_RX_INT_FS / 2) = 420 Hz (passes +/- 125 Hz AFC + 125 Hz JTTY) */
    const FLOAT_t fc_norm = 0.42 / (FLOAT_t) m;
    const FLOAT_t half_len = (FLOAT_t) (num_taps - 1U) * 0.5;
    const FLOAT_t two_pi = 6.28318530717958647692;
    const FLOAT_t pi = 3.14159265358979323846;
    FLOAT_t sum = 0.0;
    uint32_t i;

    for (i = 0U; i < num_taps; ++i)
    {
        const FLOAT_t n = (FLOAT_t) i - half_len;
        FLOAT_t sinc_val;
        if (FABSF(n) < 1.0e-6)
        {
            sinc_val = 2.0 * fc_norm;
        }
        else
        {
            const FLOAT_t x = two_pi * fc_norm * n;
            sinc_val = SINF(x) / (pi * n);
        }

        /* Blackman window for > 70 dB out-of-band stopband attenuation */
        const FLOAT_t w_arg = (two_pi * (FLOAT_t) i) / (FLOAT_t) (num_taps - 1U);
        const FLOAT_t win = 0.42 - (0.50 * COSF(w_arg)) + (0.08 * COSF(2.0 * w_arg));

        /* Store time-reversed coefficients as required by CMSIS-DSP arm_fir_decimate_init */
        const FLOAT_t h = sinc_val * win;
        ctx->decim_coeffs [(num_taps - 1U) - i] = h;
        sum += h;
    }

    if (sum > 0.0)
    {
        const FLOAT_t inv_sum = 1.0 / sum;
        for (i = 0U; i < num_taps; ++i)
        {
            ctx->decim_coeffs [i] *= inv_sum;
        }
    }

    for (i = 0U; i < (num_taps + m); ++i)
    {
        ctx->decim_state_i [i] = 0.0;
        ctx->decim_state_q [i] = 0.0;
    }

    ARM_MORPH(arm_fir_decimate_init)(
        &ctx->decim_inst_i,
        (uint16_t) num_taps,
        (uint8_t) m,
        ctx->decim_coeffs,
        ctx->decim_state_i,
        m);

    ARM_MORPH(arm_fir_decimate_init)(
        &ctx->decim_inst_q,
        (uint16_t) num_taps,
        (uint8_t) m,
        ctx->decim_coeffs,
        ctx->decim_state_q,
        m);
}

static void jtty_rx_push_char(jtty_rx_ctx_t * const ctx, const char ch)
{
    const uint32_t next_head = (ctx->fifo_head + 1U) % JTTY_RX_ASCII_FIFO_SIZE;
    if (next_head != ctx->fifo_tail)
    {
        ctx->ascii_fifo [ctx->fifo_head] = ch;
        ctx->fifo_head = next_head;
    }
}

int jtty_rx_get_char(jtty_rx_ctx_t * const ctx)
{
    if (ctx->fifo_head == ctx->fifo_tail)
    {
        return -1;
    }
    const char ch = ctx->ascii_fifo [ctx->fifo_tail];
    ctx->fifo_tail = (ctx->fifo_tail + 1U) % JTTY_RX_ASCII_FIFO_SIZE;
    return (int) (uint8_t) ch;
}

FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx)
{
    return ctx->afc_offset_hz;
}

void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz)
{
    const FLOAT_t two_pi = 6.28318530717958647692;
    const FLOAT_t pi = 3.14159265358979323846;
    uint32_t i;
    uint32_t b;

    ctx->ext_sample_rate = ext_sample_rate;
    ctx->center_freq_hz = center_freq_hz;

    /* Shift center_freq_hz to +1.5 * 31.25 Hz so tones {0,1,2,3} fall on FFT bins {0,1,2,3} */
    const FLOAT_t base_shift_hz = center_freq_hz - (1.5 * JTTY_TONE_SPACING_HZ);
    ctx->nco_phase = 0.0;
    ctx->nco_step = (two_pi * base_shift_hz) / ext_sample_rate;

    jtty_rx_init_decimator(ctx);

    ctx->ring_idx = 0U;
    ctx->step_counter = 0U;
    ctx->hist_idx = 0U;
    ctx->cooldown_steps = 0U;
    ctx->afc_offset_hz = 0.0;
    ctx->fifo_head = 0U;
    ctx->fifo_tail = 0U;

    /* Initialize 64-point CFFT from CMSIS-DSP */
    ARM_MORPH(arm_cfft_init)(&ctx->cfft_inst, JTTY_RX_FFT_SIZE);

    /* Precompute Hamming window and -0.5 bin (-15.625 Hz) complex pre-rotation vector */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const FLOAT_t arg = (two_pi * (FLOAT_t) i) / (FLOAT_t) (JTTY_RX_FFT_SIZE - 1U);
        ctx->win_table [i] = 0.54 - (0.46 * COSF(arg));

        /* -0.5 bin shift: exp(-j * pi * i / N) */
        const FLOAT_t rot_ang = -(pi * (FLOAT_t) i) / (FLOAT_t) JTTY_RX_FFT_SIZE;
        ctx->half_bin_rot [i].i = COSF(rot_ang);
        ctx->half_bin_rot [i].q = SINF(rot_ang);

        ctx->ring_buf [i].i = 0.0;
        ctx->ring_buf [i].q = 0.0;
    }

    for (i = 0U; i < JTTY_RX_HIST_LEN; ++i)
    {
        for (b = 0U; b < JTTY_RX_FFT_SIZE; ++b)
        {
            ctx->spec_hist [i][0U][b] = 0.0;
            ctx->spec_hist [i][1U][b] = 0.0;
        }
    }
}

/* 64-state Soft-Decision Viterbi Decoder (K=7, rate 1/2)
 * llr_msb and llr_lsb: positive = bit '1' more likely, negative = bit '0' more likely
 */
static uint64_t jtty_viterbi_decode(const FLOAT_t * const llr_msb, const FLOAT_t * const llr_lsb)
{
    FLOAT_t path_metric [JTTY_VITERBI_STATES];
    FLOAT_t next_metric [JTTY_VITERBI_STATES];
    uint64_t survivor_path [JTTY_VITERBI_STATES];
    uint64_t next_path [JTTY_VITERBI_STATES];
    uint32_t s;
    uint32_t step;

    path_metric [0U] = 0.0;
    survivor_path [0U] = 0ULL;
    for (s = 1U; s < JTTY_VITERBI_STATES; ++s)
    {
        path_metric [s] = -1.0e12;
        survivor_path [s] = 0ULL;
    }

    for (step = 0U; step < JTTY_PAYLOAD_BITS; ++step)
    {
        const FLOAT_t m_msb = llr_msb [step];
        const FLOAT_t m_lsb = llr_lsb [step];

        for (s = 0U; s < JTTY_VITERBI_STATES; ++s)
        {
            next_metric [s] = -1.0e12;
            next_path [s] = 0ULL;
        }

        for (s = 0U; s < JTTY_VITERBI_STATES; ++s)
        {
            if (path_metric [s] <= -0.5e12)
            {
                continue;
            }

            uint32_t in_bit;
            for (in_bit = 0U; in_bit < 2U; ++in_bit)
            {
                const uint8_t reg7 = (uint8_t) ((s << 1U) | in_bit);
                const uint32_t next_state = (uint32_t) (reg7 & 0x3FU);

                const uint8_t c1 = jtty_parity7(reg7 & JTTY_VITERBI_POLY1);
                const uint8_t c2 = jtty_parity7(reg7 & JTTY_VITERBI_POLY2);

                const FLOAT_t bm1 = (c1 != 0U) ? m_msb : -m_msb;
                const FLOAT_t bm2 = (c2 != 0U) ? m_lsb : -m_lsb;
                const FLOAT_t cand_metric = path_metric [s] + bm1 + bm2;

                if (cand_metric > next_metric [next_state])
                {
                    next_metric [next_state] = cand_metric;
                    next_path [next_state] = (survivor_path [s] << 1U) | (uint64_t) in_bit;
                }
            }
        }

        for (s = 0U; s < JTTY_VITERBI_STATES; ++s)
        {
            path_metric [s] = next_metric [s];
            survivor_path [s] = next_path [s];
        }
    }

    uint32_t best_state = 0U;
    FLOAT_t best_metric = path_metric [0U];
    for (s = 1U; s < JTTY_VITERBI_STATES; ++s)
    {
        if (path_metric [s] > best_metric)
        {
            best_metric = path_metric [s];
            best_state = s;
        }
    }

    return survivor_path [best_state];
}

/* Search AFC offset across integer and half-bin FFT banks, compute LLR, decode Viterbi & check CRC-12 */
static void jtty_rx_search_and_decode(jtty_rx_ctx_t * const ctx)
{
    int best_bin_offset = 0;
    uint32_t best_bank = 0U;
    FLOAT_t best_snr = 0.0;
    uint32_t bank;
    int bin_off;

    /* 1. AFC Frequency Search across both FFT banks (step = 15.625 Hz) */
    for (bank = 0U; bank < 2U; ++bank)
    {
        for (bin_off = -JTTY_AFC_HALF_BINS; bin_off <= JTTY_AFC_HALF_BINS; ++bin_off)
        {
            FLOAT_t sig_sum = 0.0;
            FLOAT_t noise_sum = 0.0;
            uint32_t s;

            for (s = 0U; s < JTTY_SYNC_SYMBOLS; ++s)
            {
                const uint8_t expected_tone = jtty_sync_vec [s];
                uint32_t t;
                for (t = 0U; t < 4U; ++t)
                {
                    const uint32_t fft_bin = (uint32_t) ((int) t + bin_off + (int) JTTY_RX_FFT_SIZE) % JTTY_RX_FFT_SIZE;
                    FLOAT_t e_sym = 0.0;
                    uint32_t q;
                    for (q = 0U; q < JTTY_RX_OVERSAMPLE; ++q)
                    {
                        const uint32_t h_idx = (ctx->hist_idx + (s * JTTY_RX_OVERSAMPLE) + q) % JTTY_RX_HIST_LEN;
                        e_sym += ctx->spec_hist [h_idx][bank][fft_bin];
                    }

                    if (t == expected_tone)
                    {
                        sig_sum += e_sym;
                    }
                    else
                    {
                        noise_sum += e_sym;
                    }
                }
            }

            if (noise_sum > 0.0)
            {
                const FLOAT_t snr_est = sig_sum / (noise_sum * 0.3333333);
                if (snr_est > best_snr)
                {
                    best_snr = snr_est;
                    best_bin_offset = bin_off;
                    best_bank = bank;
                }
            }
        }
    }

    if (best_snr < 2.8)
    {
        return;
    }

    /* 2. Extract 50 data symbol energies at locked bank & bin offset and compute LLR */
    FLOAT_t llr_msb [JTTY_DATA_SYMBOLS];
    FLOAT_t llr_lsb [JTTY_DATA_SYMBOLS];
    uint32_t d;

    for (d = 0U; d < JTTY_DATA_SYMBOLS; ++d)
    {
        const uint32_t sym_pos = JTTY_SYNC_SYMBOLS + d;
        FLOAT_t e_tone [4U] = { 0.0, 0.0, 0.0, 0.0 };
        uint32_t t;

        for (t = 0U; t < 4U; ++t)
        {
            const uint32_t fft_bin = (uint32_t) ((int) t + best_bin_offset + (int) JTTY_RX_FFT_SIZE) % JTTY_RX_FFT_SIZE;
            uint32_t q;
            for (q = 0U; q < JTTY_RX_OVERSAMPLE; ++q)
            {
                const uint32_t h_idx = (ctx->hist_idx + (sym_pos * JTTY_RX_OVERSAMPLE) + q) % JTTY_RX_HIST_LEN;
                e_tone [t] += ctx->spec_hist [h_idx][best_bank][fft_bin];
            }
            e_tone [t] = SQRTF(FMAXF(0.0, e_tone [t]));
        }

        /* Gray code mapping:
         * tone 0 -> bits 00
         * tone 1 -> bits 01
         * tone 2 -> bits 11
         * tone 3 -> bits 10
         */
        const FLOAT_t p_msb1 = FMAXF(e_tone [2U], e_tone [3U]);
        const FLOAT_t p_msb0 = FMAXF(e_tone [0U], e_tone [1U]);
        const FLOAT_t p_lsb1 = FMAXF(e_tone [1U], e_tone [2U]);
        const FLOAT_t p_lsb0 = FMAXF(e_tone [0U], e_tone [3U]);

        llr_msb [d] = jtty_clamp(p_msb1 - p_msb0, -100.0, 100.0);
        llr_lsb [d] = jtty_clamp(p_lsb1 - p_lsb0, -100.0, 100.0);
    }

    /* 3. Run 64-state Soft-Decision Viterbi Decoder */
    const uint64_t decoded50 = jtty_viterbi_decode(llr_msb, llr_lsb);
    const uint64_t payload38 = (decoded50 >> 12U) & 0x3FFFFFFFFFULL;
    const uint16_t rx_crc12 = (uint16_t) (decoded50 & 0x0FFFU);

    /* 4. Validate CRC-12 to eliminate false decodes */
    if (jtty_crc12(payload38) != rx_crc12)
    {
        return;
    }

    /* Update AFC readout (integer bin offset + 0.5 bin offset if bank 1 matched) */
    const FLOAT_t bank_shift = (best_bank != 0U) ? 0.5 : 0.0;
    ctx->afc_offset_hz = ((FLOAT_t) best_bin_offset + bank_shift) * JTTY_TONE_SPACING_HZ;

    const uint64_t chars36 = (payload38 >> 2U);
    uint32_t c;
    for (c = 0U; c < 6U; ++c)
    {
        const uint8_t code6 = (uint8_t) ((chars36 >> ((5U - c) * 6U)) & 0x3FU);
        jtty_rx_push_char(ctx, jtty_6bit_to_ascii(code6));
    }

    ctx->cooldown_steps = (JTTY_FRAME_SYMBOLS - 2U) * JTTY_RX_OVERSAMPLE;
}

/* Compute dual-bank (integer & half-bin shifted) 64-point CFFTs via CMSIS-DSP */
static void jtty_rx_process_fft_step(jtty_rx_ctx_t * const ctx)
{
    uint32_t i;

    /* Bank 0: Standard integer-bin 64-point CFFT */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const uint32_t r_idx = (ctx->ring_idx + i) % JTTY_RX_FFT_SIZE;
        const FLOAT_t w = ctx->win_table [i];
        ctx->fft_buf [2U * i]        = ctx->ring_buf [r_idx].i * w;
        ctx->fft_buf [(2U * i) + 1U] = ctx->ring_buf [r_idx].q * w;
    }

    ARM_MORPH(arm_cfft)(&ctx->cfft_inst, ctx->fft_buf, 0U, 1U);

    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const FLOAT_t re = ctx->fft_buf [2U * i];
        const FLOAT_t im = ctx->fft_buf [(2U * i) + 1U];
        ctx->spec_hist [ctx->hist_idx][0U][i] = (re * re) + (im * im);
    }

    /* Bank 1: Half-bin shifted (-15.625 Hz) 64-point CFFT */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const uint32_t r_idx = (ctx->ring_idx + i) % JTTY_RX_FFT_SIZE;
        const FLOAT_t w = ctx->win_table [i];
        const FLOAT_t in_i = ctx->ring_buf [r_idx].i * w;
        const FLOAT_t in_q = ctx->ring_buf [r_idx].q * w;
        const FLOAT_t rot_i = ctx->half_bin_rot [i].i;
        const FLOAT_t rot_q = ctx->half_bin_rot [i].q;

        ctx->fft_buf [2U * i]        = (in_i * rot_i) - (in_q * rot_q);
        ctx->fft_buf [(2U * i) + 1U] = (in_i * rot_q) + (in_q * rot_i);
    }

    ARM_MORPH(arm_cfft)(&ctx->cfft_inst, ctx->fft_buf, 0U, 1U);

    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const FLOAT_t re = ctx->fft_buf [2U * i];
        const FLOAT_t im = ctx->fft_buf [(2U * i) + 1U];
        ctx->spec_hist [ctx->hist_idx][1U][i] = (re * re) + (im * im);
    }

    ctx->hist_idx = (ctx->hist_idx + 1U) % JTTY_RX_HIST_LEN;

    if (ctx->cooldown_steps > 0U)
    {
        ctx->cooldown_steps -= 1U;
    }
    else
    {
        jtty_rx_search_and_decode(ctx);
    }
}

void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const COMPLEX_t iq_in)
{
    const FLOAT_t two_pi = 6.28318530717958647692;
    const FLOAT_t pi = 3.14159265358979323846;

    /* 1. Frequency shift to place lowest JTTY tone at bin 0 */
    const FLOAT_t lo_i = COSF(ctx->nco_phase);
    const FLOAT_t lo_q = -SINF(ctx->nco_phase);

    ctx->nco_phase += ctx->nco_step;
    if (ctx->nco_phase > pi)
    {
        ctx->nco_phase -= two_pi;
    }
    else if (ctx->nco_phase < -pi)
    {
        ctx->nco_phase += two_pi;
    }

    ctx->decim_in_i [ctx->decim_in_count] = (iq_in.i * lo_i) - (iq_in.q * lo_q);
    ctx->decim_in_q [ctx->decim_in_count] = (iq_in.i * lo_q) + (iq_in.q * lo_i);
    ctx->decim_in_count += 1U;

    /* 2. Run polyphase FIR decimator block of M samples -> 1 decimated sample at 2000 Hz */
    if (ctx->decim_in_count >= ctx->decim_factor)
    {
        FLOAT_t out_i = 0.0;
        FLOAT_t out_q = 0.0;

        ARM_MORPH(arm_fir_decimate)(&ctx->decim_inst_i, ctx->decim_in_i, &out_i, ctx->decim_factor);
        ARM_MORPH(arm_fir_decimate)(&ctx->decim_inst_q, ctx->decim_in_q, &out_q, ctx->decim_factor);

        ctx->decim_in_count = 0U;

        ctx->ring_buf [ctx->ring_idx].i = out_i;
        ctx->ring_buf [ctx->ring_idx].q = out_q;
        ctx->ring_idx = (ctx->ring_idx + 1U) % JTTY_RX_FFT_SIZE;

        /* 3. Trigger dual-bank 64-point FFT every 16 decimated samples (8 ms = 1/4 symbol) */
        ctx->step_counter += 1U;
        if (ctx->step_counter >= JTTY_RX_STEP_SAMPLES)
        {
            ctx->step_counter = 0U;
            jtty_rx_process_fft_step(ctx);
        }
    }
}
#endif
