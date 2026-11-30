/* JTTY (4-GFSK) Modem Header for hftrx / CMSIS-DSP
 * Version 6:
 * - Separate FLOAT_t I/Q parameters (no COMPLEX_t)
 * - Direct quadrature phase accumulator using COSF/SINF (no interpolator)
 * - Decimated Gaussian FIR control update (every 16 samples -> ~3000 Hz at 48 kHz)
 * - Tail flush support to preserve trailing CRC-12 bits
 * - Polyphase FIR decimation + dual half-bin CFFT + 64-state Soft Viterbi RX
 */

#ifndef JTTY_MODEM_H_
#define JTTY_MODEM_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Physical & Frame Constants */
#define JTTY_SYMBOL_RATE            31.25
#define JTTY_TONE_SPACING_HZ        31.25
#define JTTY_GAUSS_BT               0.5
#define JTTY_GAUSS_SPAN_SYMS        3U

/* TX Gaussian FIR decimation factor (updates FIR once per 16 codec samples) */
#define JTTY_TX_FIR_DECIM           16U
#define JTTY_MAX_FIR_TAPS           17//305U    /* 3 symbols * (48000 / 16 / 31.25) = 288 -> 289 taps + margin */

#define JTTY_FRAME_SYMBOLS          59U
#define JTTY_SYNC_SYMBOLS           9U
#define JTTY_DATA_SYMBOLS           50U
#define JTTY_PAYLOAD_BITS           50U

/* RX Internal Decimated Rate & FFT Parameters */
#define JTTY_RX_INT_FS              2000.0
#define JTTY_RX_FFT_SIZE            64U
#define JTTY_RX_OVERSAMPLE          4U
#define JTTY_RX_STEP_SAMPLES        (JTTY_RX_FFT_SIZE / JTTY_RX_OVERSAMPLE)
#define JTTY_RX_HIST_LEN            (JTTY_FRAME_SYMBOLS * JTTY_RX_OVERSAMPLE)
#define JTTY_AFC_HALF_BINS          4

/* Polyphase Decimator Parameters (supports up to M = 48 -> 96 kHz input) */
#define JTTY_DECIM_MAX_FACTOR       48U
#define JTTY_DECIM_TAPS_PER_PHASE   8U
#define JTTY_DECIM_MAX_TAPS         (JTTY_DECIM_MAX_FACTOR * JTTY_DECIM_TAPS_PER_PHASE)

/* FIFO Sizes */
#define JTTY_TX_ASCII_FIFO_SIZE     128U
#define JTTY_RX_ASCII_FIFO_SIZE     128U

/* TX Modulator Context */
typedef struct
{
    FLOAT_t sample_rate;
    FLOAT_t samples_per_symbol;
    FLOAT_t sample_counter;

    FLOAT_t center_freq_hz;
    FLOAT_t tone_spacing_hz;
    FLOAT_t phase_acc;

    int is_active;
    uint32_t flush_samples;

    /* Decimated Gaussian FIR control state */
    uint32_t fir_decim_cnt;
    FLOAT_t shaped_freq_hold;

    char ascii_fifo [JTTY_TX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;

    uint8_t frame_syms [JTTY_FRAME_SYMBOLS];
    uint32_t sym_idx;

    ARM_MORPH(arm_fir_instance) gauss_fir;
    FLOAT_t fir_coeffs [JTTY_MAX_FIR_TAPS];
    FLOAT_t fir_state [JTTY_MAX_FIR_TAPS + 1U];
    uint32_t fir_num_taps;
} jtty_tx_ctx_t;

/* RX Demodulator Context */
typedef struct
{
    FLOAT_t ext_sample_rate;
    FLOAT_t center_freq_hz;

    FLOAT_t nco_phase;
    FLOAT_t nco_step;

    /* Polyphase FIR Decimator state (separate I and Q channels) */
    uint32_t decim_factor;
    uint32_t decim_idx;
    FLOAT_t decim_in_i [JTTY_DECIM_MAX_FACTOR];
    FLOAT_t decim_in_q [JTTY_DECIM_MAX_FACTOR];
    ARM_MORPH(arm_fir_decimate_instance) decim_fir_i;
    ARM_MORPH(arm_fir_decimate_instance) decim_fir_q;
    FLOAT_t decim_coeffs [JTTY_DECIM_MAX_TAPS];
    FLOAT_t decim_state_i [JTTY_DECIM_MAX_TAPS + JTTY_DECIM_MAX_FACTOR];
    FLOAT_t decim_state_q [JTTY_DECIM_MAX_TAPS + JTTY_DECIM_MAX_FACTOR];

    /* Sliding 64-sample buffer at 2000 Hz (separate I and Q arrays) */
    FLOAT_t ring_i [JTTY_RX_FFT_SIZE];
    FLOAT_t ring_q [JTTY_RX_FFT_SIZE];
    uint32_t ring_idx;
    uint32_t step_counter;

    /* CMSIS-DSP CFFT instance and dual half-bin interleaved buffers */
    ARM_MORPH(arm_cfft_instance) cfft_inst;
    FLOAT_t fft_buf [JTTY_RX_FFT_SIZE * 2U];
    FLOAT_t win_table [JTTY_RX_FFT_SIZE];
    FLOAT_t half_bin_cos [JTTY_RX_FFT_SIZE];
    FLOAT_t half_bin_sin [JTTY_RX_FFT_SIZE];

    /* Circular history of 2 half-bin interleaved 64-bin power spectra */
    FLOAT_t spec_hist [JTTY_RX_HIST_LEN][2U][JTTY_RX_FFT_SIZE];
    uint32_t hist_idx;
    uint32_t cooldown_steps;

    FLOAT_t afc_offset_hz;

    char ascii_fifo [JTTY_RX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;
} jtty_rx_ctx_t;

/* TX Interface */
void jtty_tx_init(jtty_tx_ctx_t * const ctx, const FLOAT_t sample_rate, const FLOAT_t center_freq_hz);
int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch);
uint32_t jtty_tx_put_string(jtty_tx_ctx_t * const ctx, const char * const str);
int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx);
void jtty_tx_process_sample(jtty_tx_ctx_t * const ctx, FLOAT_t * const i_out, FLOAT_t * const q_out);

/* RX Interface */
void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz);
void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const FLOAT_t i_in, const FLOAT_t q_in);
int jtty_rx_get_char(jtty_rx_ctx_t * const ctx);
FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* JTTY_MODEM_H_ */
