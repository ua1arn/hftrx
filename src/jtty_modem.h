/* JTTY (4-GFSK) Modem Header for hftrx / CMSIS-DSP
 *
 * Architectural notes:
 * - No standard C headers included; relies on project types (FLOAT_t, uint8_t, uint16_t, uint32_t, uint64_t).
 * - TX path outputs instantaneous frequency offset in Hz (FLOAT_t) for external integer NCO (FTWAF001 + get_float_aflotx_delta).
 * - RX path accepts separate FLOAT_t I and Q samples at external sample rate.
 * - Independent RX and TX context structures (no mutable global state).
 */

#ifndef JTTY_MODEM_H_
#define JTTY_MODEM_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Physical & Frame Constants */
#define JTTY_SYMBOL_RATE            31.25   /* Baud rate (32 ms per symbol) */
#define JTTY_TONE_SPACING_HZ        31.25   /* Orthogonal tone spacing in Hz */
#define JTTY_GAUSS_BT               0.5     /* Gaussian pulse-shaping filter bandwidth-time product */
#define JTTY_GAUSS_SPAN_SYMS        3U      /* Gaussian FIR filter span in symbols */
#define JTTY_MAX_FIR_TAPS           255//4615U   /* Supports up to 48 kHz TX sample rate (3 * 1536 + 1) */

/* Frame structure: 9 sync symbols + 50 data symbols = 59 symbols (1.888 s per frame) */
#define JTTY_FRAME_SYMBOLS          59U
#define JTTY_SYNC_SYMBOLS           9U
#define JTTY_DATA_SYMBOLS           50U
#define JTTY_PAYLOAD_BITS           50U

/* RX Internal Decimated Rate & Half-Bin Interleaved FFT Parameters */
#define JTTY_RX_INT_FS              2000.0  /* Decimated RX sample rate (64 samples per 32 ms symbol) */
#define JTTY_RX_FFT_SIZE            64U     /* 64-point FFT -> exact 31.25 Hz bin spacing */
#define JTTY_RX_OVERSAMPLE          4U      /* Symbol timing oversampling (step = 16 samples = 8 ms) */
#define JTTY_RX_STEP_SAMPLES        (JTTY_RX_FFT_SIZE / JTTY_RX_OVERSAMPLE)
#define JTTY_RX_HIST_LEN            (JTTY_FRAME_SYMBOLS * JTTY_RX_OVERSAMPLE)
#define JTTY_AFC_HALF_BINS          4       /* AFC search range: +/- 4 bins (+/- 125 Hz) */

/* Polyphase Decimator Parameters (supports up to M = 48 -> 96 kHz input) */
#define JTTY_DECIM_MAX_FACTOR       48U
#define JTTY_DECIM_TAPS_PER_PHASE   8U
#define JTTY_DECIM_MAX_TAPS         (JTTY_DECIM_MAX_FACTOR * JTTY_DECIM_TAPS_PER_PHASE)

/* ASCII Ring Buffer Sizes */
#define JTTY_TX_ASCII_FIFO_SIZE     128U
#define JTTY_RX_ASCII_FIFO_SIZE     128U

/* TX Modulator Context (outputs instantaneous frequency in Hz for external NCO) */
typedef struct
{
    FLOAT_t sample_rate;
    FLOAT_t samples_per_symbol;
    FLOAT_t sample_counter;

    FLOAT_t center_freq_hz;
    FLOAT_t tone_spacing_hz;

    int is_active;

    /* Ring buffer for outgoing ASCII characters */
    char ascii_fifo [JTTY_TX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;

    /* Current 59-symbol 4-FSK frame buffer */
    uint8_t frame_syms [JTTY_FRAME_SYMBOLS];
    uint32_t sym_idx;

    /* CMSIS-DSP Gaussian pulse-shaping FIR filter */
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

    /* Frequency-shift NCO to align lowest JTTY tone onto FFT bin 0 */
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

    /* Sliding 64-sample complex buffer at 2000 Hz (separate I and Q arrays) */
    FLOAT_t ring_i [JTTY_RX_FFT_SIZE];
    FLOAT_t ring_q [JTTY_RX_FFT_SIZE];
    uint32_t ring_idx;
    uint32_t step_counter;

    /* CMSIS-DSP CFFT instance and dual half-bin interleaved scratch buffers */
    ARM_MORPH(arm_cfft_instance) cfft_inst;
    FLOAT_t fft_buf [JTTY_RX_FFT_SIZE * 2U];
    FLOAT_t win_table [JTTY_RX_FFT_SIZE];
    FLOAT_t half_bin_cos [JTTY_RX_FFT_SIZE];
    FLOAT_t half_bin_sin [JTTY_RX_FFT_SIZE];

    /* Circular history of 2 half-bin interleaved 64-bin power spectra */
    FLOAT_t spec_hist [JTTY_RX_HIST_LEN][2U][JTTY_RX_FFT_SIZE];
    uint32_t hist_idx;
    uint32_t cooldown_steps;

    /* Last locked AFC frequency offset in Hz */
    FLOAT_t afc_offset_hz;

    /* Ring buffer for decoded ASCII characters */
    char ascii_fifo [JTTY_RX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;
} jtty_rx_ctx_t;

/* TX Modulator Interface */
void jtty_tx_init(jtty_tx_ctx_t * const ctx, const FLOAT_t sample_rate, const FLOAT_t center_freq_hz);
int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch);
uint32_t jtty_tx_put_string(jtty_tx_ctx_t * const ctx, const char * const str);
int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx);
FLOAT_t jtty_tx_process_sample(jtty_tx_ctx_t * const ctx);

/* RX Demodulator Interface */
void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz);
void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const FLOAT_t i_in, const FLOAT_t q_in);
int jtty_rx_get_char(jtty_rx_ctx_t * const ctx);
FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* JTTY_MODEM_H_ */
