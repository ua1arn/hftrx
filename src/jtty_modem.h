/* JTTY (4-GFSK) Transceiver Modem Header
 * Adapted for hftrx / CMSIS-DSP architecture
 */

#ifndef JTTY_MODEM_H_
#define JTTY_MODEM_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* JTTY Physical Layer Constants */
#define JTTY_SYMBOL_RATE            31.25
#define JTTY_TONE_SPACING_HZ        31.25
#define JTTY_GAUSS_BT               0.5
#define JTTY_GAUSS_SPAN_SYMS        3U
#define JTTY_MAX_FIR_TAPS           512U

/* Frame structure: 9 sync symbols + 50 data symbols = 59 symbols (1.888 s) */
#define JTTY_FRAME_SYMBOLS          59U
#define JTTY_SYNC_SYMBOLS           9U
#define JTTY_DATA_SYMBOLS           50U
#define JTTY_PAYLOAD_BITS           50U

/* TX / RX ASCII FIFO capacities */
#define JTTY_TX_ASCII_FIFO_SIZE     128U
#define JTTY_RX_ASCII_FIFO_SIZE     128U

/* Internal decimated RX sample rate: 64 samples per 32 ms symbol -> bin spacing = 31.25 Hz */
#define JTTY_RX_INT_FS              2000.0
#define JTTY_RX_FFT_SIZE            64U
#define JTTY_RX_OVERSAMPLE          4U      /* Step = 16 samples (8 ms = 1/4 symbol) */
#define JTTY_RX_STEP_SAMPLES        (JTTY_RX_FFT_SIZE / JTTY_RX_OVERSAMPLE)
#define JTTY_RX_HIST_LEN            (JTTY_FRAME_SYMBOLS * JTTY_RX_OVERSAMPLE)

/* Half-bin interleaved FFT banks (0 = integer bins, 1 = +15.625 Hz half-bin shifted) */
#define JTTY_RX_FFT_BANKS           2U

/* AFC search range in integer FFT bins around center frequency (+/- 4 bins = +/- 125 Hz) */
#define JTTY_AFC_HALF_BINS          4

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

    /* Ring buffer for incoming ASCII characters */
    char ascii_fifo [JTTY_TX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;

    /* Current 59-symbol frame buffer */
    uint8_t frame_syms [JTTY_FRAME_SYMBOLS];
    uint32_t sym_idx;

    /* Gaussian pulse shaping FIR */
    ARM_MORPH(arm_fir_instance) gauss_fir;
    FLOAT_t fir_coeffs [JTTY_MAX_FIR_TAPS];
    FLOAT_t fir_state [JTTY_MAX_FIR_TAPS + 1U];
    uint32_t fir_num_taps;
} jtty_tx_ctx_t;

/* RX Demodulator Context (Dual Half-Bin Interleaved FFT + AFC + 64-State Soft Viterbi) */
typedef struct
{
    FLOAT_t ext_sample_rate;
    FLOAT_t center_freq_hz;

    /* NCO and Integrate & Dump decimator from ext_sample_rate to 2000 Hz */
    FLOAT_t nco_phase;
    FLOAT_t nco_step;
    FLOAT_t decim_ratio;
    FLOAT_t decim_phase;
    COMPLEX_t decim_acc;
    uint32_t decim_count;

    /* Sliding 64-sample complex buffer at 2000 Hz */
    COMPLEX_t ring_buf [JTTY_RX_FFT_SIZE];
    uint32_t ring_idx;
    uint32_t step_counter;

    /* CMSIS-DSP CFFT instance and scratch buffer (interleaved I/Q) */
    ARM_MORPH(arm_cfft_instance) cfft_inst;
    FLOAT_t fft_buf [JTTY_RX_FFT_SIZE * 2U];
    FLOAT_t win_table [JTTY_RX_FFT_SIZE];
    COMPLEX_t half_bin_rot [JTTY_RX_FFT_SIZE];

    /* Circular history of 64-bin power spectra for both integer (0) and half-bin (1) banks */
    FLOAT_t spec_hist [JTTY_RX_FFT_BANKS][JTTY_RX_HIST_LEN][JTTY_RX_FFT_SIZE];
    uint32_t hist_idx;
    uint32_t cooldown_steps;

    /* Last locked AFC frequency offset in Hz (resolution 15.625 Hz) */
    FLOAT_t afc_offset_hz;

    /* Output ASCII ring buffer */
    char ascii_fifo [JTTY_RX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;
} jtty_rx_ctx_t;

/* TX Public Interface */
void jtty_tx_init(jtty_tx_ctx_t * const ctx, const FLOAT_t sample_rate, const FLOAT_t center_freq_hz);
int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch);
int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx);
COMPLEX_t jtty_tx_process_sample(jtty_tx_ctx_t * const ctx);

/* RX Public Interface */
void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz);
void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const COMPLEX_t iq_in);
int jtty_rx_get_char(jtty_rx_ctx_t * const ctx);
FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* JTTY_MODEM_H_ */
