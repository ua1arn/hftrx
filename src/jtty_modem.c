/* JTTY (4-GFSK) TX/RX Modem Implementation
 * Polyphase FIR Decimation, Half-Bin Interleaved FFT, AFC & 64-State Soft Viterbi
 * Adapted for hftrx / CMSIS-DSP architecture
 */
#include "hardware.h"
#include "audio.h"
#if WITHIF4DSP
/* JTTY (4-GFSK) Modem Implementation for hftrx / CMSIS-DSP
 *
 * Features:
 * - Separate FLOAT_t I/Q parameters and pointers (no COMPLEX_t)
 * - Uses standard GCC <math.h> constants (M_PI, M_LN2, etc.) without raw literals
 * - Polyphase FIR decimation (ARM_MORPH(arm_fir_decimate))
 * - Dual half-bin interleaved 64-point CFFT (ARM_MORPH(arm_cfft)) with 15.625 Hz AFC resolution
 * - 64-state Soft-Decision Viterbi Decoder (K=7, rate 1/2) & CRC-12 validation
 * - Rich English comments preserved throughout all modules
 */

#include "dspdefines.h"
#include "jtty_modem-v3.h"

/* Convolutional code parameters (K=7, rate 1/2, G1=0171, G2=0133) */
#define JTTY_VITERBI_STATES     64U
#define JTTY_VITERBI_POLY1      0x79U
#define JTTY_VITERBI_POLY2      0x5BU

/* 4-FSK Sync vector (9 symbols, values 0..3) */
static const uint8_t jtty_sync_vec [JTTY_SYNC_SYMBOLS] = { 0U, 2U, 3U, 1U, 2U, 0U, 3U, 1U, 0U };

/* Clamp FLOAT_t value strictly within [min_val, max_val] using FMAXF and FMINF from dspdefines.h */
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
        return (uint8_t) (ch - 'a' + 10);     /* Fold lower-case to upper-case */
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
        default:  return 36U; /* Space fallback for unsupported characters */
    }
}

/* Map 6-bit JTTY alphabet code back to ASCII character */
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

/* Compute CRC-12 checksum over 38 payload bits */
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
            crc ^= 0x080FU; /* Standard CRC-12 generator polynomial */
        }
    }
    return crc;
}

/* Compute modulo-2 parity of a 7-bit shift register masked by generator polynomial */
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

/* Generate normalized Gaussian FIR impulse response coefficients */
static void jtty_tx_init_gaussian_fir(jtty_tx_ctx_t * const ctx)
{
    const uint32_t sps = (uint32_t) ROUNDF(ctx->sample_rate / JTTY_SYMBOL_RATE);
    uint32_t taps = sps * JTTY_GAUSS_SPAN_SYMS;

    /* Force odd tap count for linear-phase symmetry */
    if ((taps % 2U) == 0U)
    {
        taps += 1U;
    }
    if (taps > JTTY_MAX_FIR_TAPS)
    {
        taps = JTTY_MAX_FIR_TAPS;
    }
    ctx->fir_num_taps = taps;

    /* Alpha parameter for Gaussian filter: alpha = sqrt(ln(2) / 2) / BT */
    const FLOAT_t alpha = SQRTF(0.5 * M_LN2) / JTTY_GAUSS_BT;
    const FLOAT_t half_span = (FLOAT_t) (taps - 1U) * 0.5;
    FLOAT_t sum = 0.0;
    uint32_t i;

    for (i = 0U; i < taps; ++i)
    {
        const FLOAT_t t_norm = ((FLOAT_t) i - half_span) / (FLOAT_t) sps;
        const FLOAT_t x = (M_PI * t_norm) / alpha;
        const FLOAT_t coeff = EXPF(-2.0 * x * x);
        ctx->fir_coeffs [i] = coeff;
        sum += coeff;
    }

    /* Normalize tap weights so DC gain equals 1.0 (preserves exact frequency deviation) */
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

    /* Initialize CMSIS-DSP FIR instance (blockSize = 1 for sample-by-sample processing) */
    ARM_MORPH(arm_fir_init)(&ctx->gauss_fir, (uint16_t) taps, ctx->fir_coeffs, ctx->fir_state, 1U);
}

/* Pack up to 6 ASCII characters from TX FIFO into a 59-symbol JTTY 4-FSK frame */
static int jtty_tx_build_next_frame(jtty_tx_ctx_t * const ctx)
{
    if (ctx->fifo_head == ctx->fifo_tail)
    {
        return 0; /* TX ASCII FIFO is empty */
    }

    /* Pack 6 characters (6 * 6 = 36 bits) + 2 control bits = 38 bits */
    uint64_t payload38 = 0ULL;
    uint32_t chars_packed = 0U;
    uint32_t i;

    for (i = 0U; i < 6U; ++i)
    {
        uint8_t code6 = 36U; /* Default space padding */
        if (ctx->fifo_head != ctx->fifo_tail)
        {
            const char ch = ctx->ascii_fifo [ctx->fifo_tail];
            ctx->fifo_tail = (ctx->fifo_tail + 1U) % JTTY_TX_ASCII_FIFO_SIZE;
            code6 = jtty_ascii_to_6bit(ch);
            chars_packed += 1U;
        }
        payload38 = (payload38 << 6U) | (uint64_t) code6;
    }

    /* Bit 1: Free-text frame type (1), Bit 0: End-of-Message flag (1 if FIFO is now empty) */
    const uint64_t is_eom = (ctx->fifo_head == ctx->fifo_tail) ? 1ULL : 0ULL;
    payload38 = (payload38 << 2U) | 0x02ULL | is_eom;

    /* Append 12-bit CRC checksum -> 50 bits total */
    const uint16_t crc = jtty_crc12(payload38);
    const uint64_t frame50 = (payload38 << 12U) | (uint64_t) crc;

    /* Rate 1/2 Convolutional Encoder (K=7) -> 100 coded bits -> 50 Gray-mapped dibits */
    uint8_t conv_reg = 0U;
    uint8_t data_dibits [JTTY_DATA_SYMBOLS];

    for (i = 0U; i < JTTY_PAYLOAD_BITS; ++i)
    {
        const uint8_t in_bit = (uint8_t) ((frame50 >> (49U - i)) & 1ULL);
        conv_reg = (uint8_t) (((conv_reg << 1U) | in_bit) & 0x7FU);

        const uint8_t p1 = jtty_parity7(conv_reg & JTTY_VITERBI_POLY1);
        const uint8_t p2 = jtty_parity7(conv_reg & JTTY_VITERBI_POLY2);

        /* Binary-to-Gray dibit mapping (00->0, 01->1, 11->2, 10->3) */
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

/* Initialize JTTY TX modulator context */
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

    jtty_tx_init_gaussian_fir(ctx);
}

/* Push a single ASCII character into the TX ring buffer */
int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch)
{
    const uint32_t next_head = (ctx->fifo_head + 1U) % JTTY_TX_ASCII_FIFO_SIZE;
    if (next_head == ctx->fifo_tail)
    {
        return 0; /* Ring buffer full */
    }
    ctx->ascii_fifo [ctx->fifo_head] = ch;
    ctx->fifo_head = next_head;

    /* Automatically start transmission if modulator was idle */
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

/* Enqueue a null-terminated ASCII string and pad with spaces to a 6-char frame boundary */
uint32_t jtty_tx_put_string(jtty_tx_ctx_t * const ctx, const char * const str)
{
    if (str == (const char *) 0)
    {
        return 0U;
    }

    uint32_t count = 0U;
    while (str [count] != '\0')
    {
        if (jtty_tx_put_char(ctx, str [count]) == 0)
        {
            break;
        }
        count += 1U;
    }

    /* Pad trailing characters with spaces so the next message starts on a fresh frame */
    const uint32_t rem = count % 6U;
    if (rem != 0U)
    {
        const uint32_t pad = 6U - rem;
        uint32_t p;
        for (p = 0U; p < pad; ++p)
        {
            if (jtty_tx_put_char(ctx, ' ') == 0)
            {
                break;
            }
        }
    }

    return count;
}

/* Query whether TX modulator is actively generating symbols (for external envelope/PTT control) */
int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx)
{
    return ctx->is_active;
}

/* Generate one quadrature sample pair at sample_rate (constant envelope, no ramp shaping) */
void jtty_tx_process_sample(jtty_tx_ctx_t * const ctx, FLOAT_t * const i_out, FLOAT_t * const q_out)
{
    if ((i_out == (FLOAT_t *) 0) || (q_out == (FLOAT_t *) 0))
    {
        return;
    }

    if (ctx->is_active == 0)
    {
        *i_out = 0.0;
        *q_out = 0.0;
        return;
    }

    const uint8_t sym = ctx->frame_syms [ctx->sym_idx] & 0x03U;

    /* Advance fractional symbol timing accumulator */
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
                *i_out = 0.0;
                *q_out = 0.0;
                return;
            }
        }
    }

    /* Map symbol {0, 1, 2, 3} to symmetric tone offsets {-1.5, -0.5, +0.5, +1.5} * 31.25 Hz */
    const FLOAT_t sym_offset = ((FLOAT_t) sym - 1.5) * ctx->tone_spacing_hz;
    FLOAT_t shaped_freq = 0.0;

    /* Apply Gaussian pulse-shaping FIR filter via CMSIS-DSP */
    ARM_MORPH(arm_fir)(&ctx->gauss_fir, &sym_offset, &shaped_freq, 1U);

    /* Integrate instantaneous frequency into continuous phase */
    const FLOAT_t inst_freq = ctx->center_freq_hz + shaped_freq;
    const FLOAT_t two_pi = 2.0 * M_PI;

    ctx->phase_acc += (two_pi * inst_freq) / ctx->sample_rate;
    if (ctx->phase_acc > M_PI)
    {
        ctx->phase_acc -= two_pi;
    }
    else if (ctx->phase_acc < -M_PI)
    {
        ctx->phase_acc += two_pi;
    }

    /* Output unit-amplitude quadrature components clamped to [-1.0, 1.0] */
    *i_out = jtty_clamp(COSF(ctx->phase_acc), -1.0, 1.0);
    *q_out = jtty_clamp(SINF(ctx->phase_acc), -1.0, 1.0);
}

/* =========================================================================
 * RX DEMODULATOR IMPLEMENTATION (POLYPHASE DECIMATOR + HALF-BIN FFT + VITERBI)
 * ========================================================================= */

/* Initialize polyphase anti-aliasing FIR decimator from ext_sample_rate down to 2000 Hz */
static void jtty_rx_init_decimator(jtty_rx_ctx_t * const ctx)
{
    uint32_t m = (uint32_t) ROUNDF(ctx->ext_sample_rate / JTTY_RX_INT_FS);
    if (m < 1U)
    {
        m = 1U;
    }
    if (m > JTTY_DECIM_MAX_FACTOR)
    {
        m = JTTY_DECIM_MAX_FACTOR;
    }
    ctx->decim_factor = m;
    ctx->decim_idx = 0U;

    const uint32_t num_taps = m * JTTY_DECIM_TAPS_PER_PHASE;
    const FLOAT_t two_pi = 2.0 * M_PI;
    /* Low-pass cutoff at 800 Hz (< 1000 Hz Nyquist frequency of 2000 Hz decimated rate) */
    const FLOAT_t fc = 800.0 / ctx->ext_sample_rate;
    const FLOAT_t half_len = (FLOAT_t) (num_taps - 1U) * 0.5;
    FLOAT_t sum = 0.0;
    uint32_t i;

    for (i = 0U; i < num_taps; ++i)
    {
        const FLOAT_t n = (FLOAT_t) i - half_len;
        FLOAT_t sinc_val;
        if (FABSF(n) < 1.0e-6)
        {
            sinc_val = 2.0 * fc;
        }
        else
        {
            sinc_val = SINF(two_pi * fc * n) / (M_PI * n);
        }

        /* Blackman window provides >70 dB stopband attenuation against aliasing */
        const FLOAT_t w_arg = (two_pi * (FLOAT_t) i) / (FLOAT_t) (num_taps - 1U);
        const FLOAT_t win = 0.42 - (0.5 * COSF(w_arg)) + (0.08 * COSF(2.0 * w_arg));
        const FLOAT_t coeff = sinc_val * win;

        ctx->decim_coeffs [i] = coeff;
        sum += coeff;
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

    /* Initialize CMSIS-DSP FIR decimators for I and Q channels (blockSize = M samples) */
    ARM_MORPH(arm_fir_decimate_init)(&ctx->decim_fir_i, (uint16_t) num_taps, (uint16_t) m,
                                     ctx->decim_coeffs, ctx->decim_state_i, m);
    ARM_MORPH(arm_fir_decimate_init)(&ctx->decim_fir_q, (uint16_t) num_taps, (uint16_t) m,
                                     ctx->decim_coeffs, ctx->decim_state_q, m);
}

/* Push a decoded ASCII character into the RX output ring buffer */
static void jtty_rx_push_char(jtty_rx_ctx_t * const ctx, const char ch)
{
    const uint32_t next_head = (ctx->fifo_head + 1U) % JTTY_RX_ASCII_FIFO_SIZE;
    if (next_head != ctx->fifo_tail)
    {
        ctx->ascii_fifo [ctx->fifo_head] = ch;
        ctx->fifo_head = next_head;
    }
}

/* Read next decoded ASCII character from RX ring buffer (-1 if empty) */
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

/* Query last locked AFC frequency offset in Hz */
FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx)
{
    return ctx->afc_offset_hz;
}

/* Initialize JTTY RX demodulator context */
void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz)
{
    const FLOAT_t two_pi = 2.0 * M_PI;
    uint32_t i;
    uint32_t b;

    ctx->ext_sample_rate = ext_sample_rate;
    ctx->center_freq_hz = center_freq_hz;

    /* Shift center_freq_hz - 1.5 * 31.25 Hz to 0 Hz so tones {0,1,2,3} align with FFT bins {0,1,2,3} */
    const FLOAT_t base_shift_hz = center_freq_hz - (1.5 * JTTY_TONE_SPACING_HZ);
    ctx->nco_phase = 0.0;
    ctx->nco_step = (two_pi * base_shift_hz) / ext_sample_rate;

    ctx->ring_idx = 0U;
    ctx->step_counter = 0U;
    ctx->hist_idx = 0U;
    ctx->cooldown_steps = 0U;
    ctx->afc_offset_hz = 0.0;
    ctx->fifo_head = 0U;
    ctx->fifo_tail = 0U;

    jtty_rx_init_decimator(ctx);
    ARM_MORPH(arm_cfft_init)(&ctx->cfft_inst, JTTY_RX_FFT_SIZE);

    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        /* Hamming window reduces spectral leakage while preserving main-lobe SNR */
        const FLOAT_t w_arg = (two_pi * (FLOAT_t) i) / (FLOAT_t) (JTTY_RX_FFT_SIZE - 1U);
        ctx->win_table [i] = 0.54 - (0.46 * COSF(w_arg));

        /* -0.5 bin complex frequency shift phasor: exp(-j * pi * i / N) for interleaved FFT bank */
        const FLOAT_t hb_arg = (M_PI * (FLOAT_t) i) / (FLOAT_t) JTTY_RX_FFT_SIZE;
        ctx->half_bin_cos [i] = COSF(hb_arg);
        ctx->half_bin_sin [i] = -SINF(hb_arg);

        ctx->ring_i [i] = 0.0;
        ctx->ring_q [i] = 0.0;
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
 * llr_msb and llr_lsb: positive values favor bit '1', negative values favor bit '0'
 */
static uint64_t jtty_viterbi_decode(const FLOAT_t * const llr_msb, const FLOAT_t * const llr_lsb)
{
    FLOAT_t path_metric [JTTY_VITERBI_STATES];
    FLOAT_t next_metric [JTTY_VITERBI_STATES];
    uint64_t survivor_path [JTTY_VITERBI_STATES];
    uint64_t next_path [JTTY_VITERBI_STATES];
    uint32_t s;
    uint32_t step;

    /* Initialize state 0 with metric 0 and all other states with large negative penalty */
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

                /* Branch correlation metric */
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

    /* Select survivor path with maximum accumulated metric */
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

/* Search AFC frequency offset across both FFT banks, compute LLR metrics, decode Viterbi & check CRC-12 */
static void jtty_rx_search_and_decode(jtty_rx_ctx_t * const ctx)
{
    int best_bin_offset = 0;
    uint32_t best_bank = 0U;
    FLOAT_t best_snr = 0.0;
    uint32_t bank;
    int bin_off;

    /* 1. Search across both half-bin FFT banks (15.625 Hz resolution) and AFC bin offsets */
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

    /* Require sufficient sync correlation SNR before running Viterbi decoder */
    if (best_snr < 2.8)
    {
        return;
    }

    /* 2. Compute soft LLR metrics for the 50 data symbols on the winning FFT bank */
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
            /* Convert integrated power to amplitude-like metric using SQRTF from dspdefines.h */
            e_tone [t] = SQRTF(FMAXF(0.0, e_tone [t]));
        }

        /* Gray mapping: tone 0->00, tone 1->01, tone 2->11, tone 3->10 */
        const FLOAT_t p_msb1 = FMAXF(e_tone [2U], e_tone [3U]);
        const FLOAT_t p_msb0 = FMAXF(e_tone [0U], e_tone [1U]);
        const FLOAT_t p_lsb1 = FMAXF(e_tone [1U], e_tone [2U]);
        const FLOAT_t p_lsb0 = FMAXF(e_tone [0U], e_tone [3U]);

        llr_msb [d] = jtty_clamp(p_msb1 - p_msb0, -100.0, 100.0);
        llr_lsb [d] = jtty_clamp(p_lsb1 - p_lsb0, -100.0, 100.0);
    }

    /* 3. Run 64-state Soft-Decision Viterbi Decoder & verify CRC-12 */
    const uint64_t decoded50 = jtty_viterbi_decode(llr_msb, llr_lsb);
    const uint64_t payload38 = (decoded50 >> 12U) & 0x3FFFFFFFFFULL;
    const uint16_t rx_crc12 = (uint16_t) (decoded50 & 0x0FFFU);

    if (jtty_crc12(payload38) != rx_crc12)
    {
        return; /* CRC mismatch: discard candidate */
    }

    /* Valid frame decoded: update AFC readout (15.625 Hz resolution) and emit 6 ASCII chars */
    ctx->afc_offset_hz = ((FLOAT_t) best_bin_offset + (0.5 * (FLOAT_t) best_bank)) * JTTY_TONE_SPACING_HZ;

    const uint64_t chars36 = (payload38 >> 2U);
    uint32_t c;
    for (c = 0U; c < 6U; ++c)
    {
        const uint8_t code6 = (uint8_t) ((chars36 >> ((5U - c) * 6U)) & 0x3FU);
        jtty_rx_push_char(ctx, jtty_6bit_to_ascii(code6));
    }

    /* Suppress duplicate frame detections on adjacent quarter-symbol steps */
    ctx->cooldown_steps = (JTTY_FRAME_SYMBOLS - 2U) * JTTY_RX_OVERSAMPLE;
}

/* Compute dual half-bin interleaved 64-point complex FFTs and push power spectra into history */
static void jtty_rx_process_fft_step(jtty_rx_ctx_t * const ctx)
{
    uint32_t i;

    /* Bank 0: Standard 64-point CFFT */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const uint32_t r_idx = (ctx->ring_idx + i) % JTTY_RX_FFT_SIZE;
        const FLOAT_t w = ctx->win_table [i];
        ctx->fft_buf [2U * i]        = ctx->ring_i [r_idx] * w;
        ctx->fft_buf [(2U * i) + 1U] = ctx->ring_q [r_idx] * w;
    }
    ARM_MORPH(arm_cfft)(&ctx->cfft_inst, ctx->fft_buf, 0U, 1U);

    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const FLOAT_t re = ctx->fft_buf [2U * i];
        const FLOAT_t im = ctx->fft_buf [(2U * i) + 1U];
        ctx->spec_hist [ctx->hist_idx][0U][i] = (re * re) + (im * im);
    }

    /* Bank 1: Half-bin (+15.625 Hz) shifted 64-point CFFT */
    for (i = 0U; i < JTTY_RX_FFT_SIZE; ++i)
    {
        const uint32_t r_idx = (ctx->ring_idx + i) % JTTY_RX_FFT_SIZE;
        const FLOAT_t w = ctx->win_table [i];
        const FLOAT_t si = ctx->ring_i [r_idx] * w;
        const FLOAT_t sq = ctx->ring_q [r_idx] * w;
        const FLOAT_t hc = ctx->half_bin_cos [i];
        const FLOAT_t hs = ctx->half_bin_sin [i];

        ctx->fft_buf [2U * i]        = (si * hc) - (sq * hs);
        ctx->fft_buf [(2U * i) + 1U] = (si * hs) + (sq * hc);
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

/* Process one incoming RX quadrature sample pair at external sample_rate */
void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const FLOAT_t i_in, const FLOAT_t q_in)
{
    const FLOAT_t two_pi = 2.0 * M_PI;

    /* 1. Frequency shift to place lowest JTTY tone onto FFT bin 0 */
    const FLOAT_t lo_i = COSF(ctx->nco_phase);
    const FLOAT_t lo_q = -SINF(ctx->nco_phase);

    ctx->nco_phase += ctx->nco_step;
    if (ctx->nco_phase > M_PI)
    {
        ctx->nco_phase -= two_pi;
    }
    else if (ctx->nco_phase < -M_PI)
    {
        ctx->nco_phase += two_pi;
    }

    ctx->decim_in_i [ctx->decim_idx] = (i_in * lo_i) - (q_in * lo_q);
    ctx->decim_in_q [ctx->decim_idx] = (i_in * lo_q) + (q_in * lo_i);
    ctx->decim_idx += 1U;

    /* 2. Run polyphase FIR decimator once M samples are accumulated */
    if (ctx->decim_idx >= ctx->decim_factor)
    {
        FLOAT_t out_i = 0.0;
        FLOAT_t out_q = 0.0;

        ctx->decim_idx = 0U;
        ARM_MORPH(arm_fir_decimate)(&ctx->decim_fir_i, ctx->decim_in_i, &out_i, ctx->decim_factor);
        ARM_MORPH(arm_fir_decimate)(&ctx->decim_fir_q, ctx->decim_in_q, &out_q, ctx->decim_factor);

        ctx->ring_i [ctx->ring_idx] = out_i;
        ctx->ring_q [ctx->ring_idx] = out_q;
        ctx->ring_idx = (ctx->ring_idx + 1U) % JTTY_RX_FFT_SIZE;

        /* 3. Trigger dual half-bin 64-point FFT every 16 decimated samples (8 ms) */
        ctx->step_counter += 1U;
        if (ctx->step_counter >= JTTY_RX_STEP_SAMPLES)
        {
            ctx->step_counter = 0U;
            jtty_rx_process_fft_step(ctx);
        }
    }
}
#endif
