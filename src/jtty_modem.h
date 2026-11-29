/* JTTY (4-GFSK) TX/RX Modem Public Interface
 * Adapted for hftrx / CMSIS-DSP architecture
 */

#ifndef JTTY_MODEM_H_
#define JTTY_MODEM_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Physical layer constants */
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

/* TX / RX ASCII FIFO buffer capacities */
#define JTTY_TX_ASCII_FIFO_SIZE     128U
#define JTTY_RX_ASCII_FIFO_SIZE     128U

/* RX internal decimated rate (64 samples per 32 ms symbol -> bin spacing = 31.25 Hz) */
#define JTTY_RX_INT_FS              2000.0
#define JTTY_RX_FFT_SIZE            64U
#define JTTY_RX_OVERSAMPLE          4U      /* Step = 16 samples (8 ms = 1/4 symbol) */
#define JTTY_RX_STEP_SAMPLES        (JTTY_RX_FFT_SIZE / JTTY_RX_OVERSAMPLE)
#define JTTY_RX_HIST_LEN            (JTTY_FRAME_SYMBOLS * JTTY_RX_OVERSAMPLE)

/* Polyphase FIR decimator limits (supports up to 96 kHz -> 2 kHz, M <= 48, 8 taps/phase) */
#define JTTY_RX_MAX_DECIM_FACTOR    48U
#define JTTY_RX_DECIM_TAPS_PER_PH   8U
#define JTTY_RX_MAX_DECIM_TAPS      (JTTY_RX_MAX_DECIM_FACTOR * JTTY_RX_DECIM_TAPS_PER_PH)

/* AFC search range in full FFT bins around center frequency (+/- 4 bins = +/- 125 Hz) */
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

/* RX Demodulator Context (with Polyphase FIR Decimator, Half-Bin Interleaved FFT, AFC & Soft Viterbi) */
typedef struct
{
    FLOAT_t ext_sample_rate;
    FLOAT_t center_freq_hz;

    /* NCO for frequency translation to baseband */
    FLOAT_t nco_phase;
    FLOAT_t nco_step;

    /* Polyphase FIR Decimator (CMSIS-DSP arm_fir_decimate) from ext_sample_rate to 2000 Hz */
    uint32_t decim_factor;
    uint32_t decim_num_taps;
    uint32_t decim_in_count;
    FLOAT_t decim_in_i [JTTY_RX_MAX_DECIM_FACTOR];
    FLOAT_t decim_in_q [JTTY_RX_MAX_DECIM_FACTOR];
    FLOAT_t decim_coeffs [JTTY_RX_MAX_DECIM_TAPS];
    FLOAT_t decim_state_i [JTTY_RX_MAX_DECIM_TAPS + JTTY_RX_MAX_DECIM_FACTOR];
    FLOAT_t decim_state_q [JTTY_RX_MAX_DECIM_TAPS + JTTY_RX_MAX_DECIM_FACTOR];
    ARM_MORPH(arm_fir_decimate_instance) decim_inst_i;
    ARM_MORPH(arm_fir_decimate_instance) decim_inst_q;

    /* Sliding 64-sample complex buffer at 2000 Hz */
    COMPLEX_t ring_buf [JTTY_RX_FFT_SIZE];
    uint32_t ring_idx;
    uint32_t step_counter;

    /* CMSIS-DSP CFFT instance, scratch buffer and half-bin shift table */
    ARM_MORPH(arm_cfft_instance) cfft_inst;
    FLOAT_t fft_buf [JTTY_RX_FFT_SIZE * 2U];
    FLOAT_t win_table [JTTY_RX_FFT_SIZE];
    COMPLEX_t half_bin_rot [JTTY_RX_FFT_SIZE];

    /* Circular history of dual-bank 64-bin power spectra (bank 0: integer bins, bank 1: -0.5 bin shift) */
    FLOAT_t spec_hist [JTTY_RX_HIST_LEN][2U][JTTY_RX_FFT_SIZE];
    uint32_t hist_idx;
    uint32_t cooldown_steps;

    /* Last locked AFC frequency offset in Hz (resolution 15.625 Hz) */
    FLOAT_t afc_offset_hz;

    /* Output ASCII ring buffer */
    char ascii_fifo [JTTY_RX_ASCII_FIFO_SIZE];
    uint32_t fifo_head;
    uint32_t fifo_tail;
} jtty_rx_ctx_t;

/* TX Public API */
void jtty_tx_init(jtty_tx_ctx_t * const ctx, const FLOAT_t sample_rate, const FLOAT_t center_freq_hz);
int jtty_tx_put_char(jtty_tx_ctx_t * const ctx, const char ch);
uint32_t jtty_tx_put_string(jtty_tx_ctx_t * const ctx, const char * const str);
int jtty_tx_is_busy(const jtty_tx_ctx_t * const ctx);
COMPLEX_t jtty_tx_process_sample(jtty_tx_ctx_t * const ctx);

/* RX Public API */
void jtty_rx_init(jtty_rx_ctx_t * const ctx, const FLOAT_t ext_sample_rate, const FLOAT_t center_freq_hz);
int jtty_rx_get_char(jtty_rx_ctx_t * const ctx);
FLOAT_t jtty_rx_get_afc_hz(const jtty_rx_ctx_t * const ctx);
void jtty_rx_process_sample(jtty_rx_ctx_t * const ctx, const COMPLEX_t iq_in);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* JTTY_MODEM_H_ */
