#include "hardware.h"	/* зависящие от процессора функции работы с портами */
#include "formats.h"	/* зависящие от процессора функции работы с портами */

#if WITHLWIP
#include "tci_lwip_server-v5.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define TCI_STUB_TONE_FREQ_HZ    1000.0f
#define TCI_STUB_TONE_AMPLITUDE  0.25f
#define TCI_STUB_IQ_TONE_FREQ_HZ 12000.0f
#define TCI_STUB_IQ_AMPLITUDE    0.25f

/* Per-receiver state for the optional 1 kHz RX audio test tone generator */
static bool     g_stub_audio_en[TCI_MAX_RX];
static uint32_t g_stub_sample_idx[TCI_MAX_RX];

/* Per-receiver state for the optional complex IQ test tone generator */
static bool     g_stub_iq_en[TCI_MAX_RX];
static uint32_t g_stub_iq_rate = 96000U;
static uint32_t g_stub_iq_idx[TCI_MAX_RX];

/* Weak default stubs for transceiver hardware hooks.
 * Override any symbol with a strong definition in application code.
 */

__WEAK void trx_hw_set_vfo(uint32_t rx, uint32_t vfo_idx, uint64_t freq_hz)
{
    (void)rx;
    (void)vfo_idx;
    (void)freq_hz;
}

__WEAK void trx_hw_set_mod(uint32_t rx, const char *mod)
{
    (void)rx;
    (void)mod;
}

__WEAK void trx_hw_set_rx_filter(uint32_t rx, int32_t low_hz, int32_t high_hz)
{
    (void)rx;
    (void)low_hz;
    (void)high_hz;
}

__WEAK void trx_hw_set_rit_enable(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__WEAK void trx_hw_set_rit_offset(uint32_t rx, int32_t offset_hz)
{
    (void)rx;
    (void)offset_hz;
}

__WEAK void trx_hw_set_xit_enable(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__WEAK void trx_hw_set_xit_offset(uint32_t rx, int32_t offset_hz)
{
    (void)rx;
    (void)offset_hz;
}

__WEAK void trx_hw_set_split_enable(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__WEAK void trx_hw_set_drive(uint32_t rx, uint32_t power_pct)
{
    (void)rx;
    (void)power_pct;
}

__WEAK void trx_hw_set_tune(uint32_t rx, bool tune_on)
{
    (void)rx;
    (void)tune_on;
}

__WEAK void trx_hw_set_ptt(uint32_t rx, bool tx_on)
{
    (void)rx;
    (void)tx_on;
}

__WEAK void trx_hw_set_audio_stream(uint32_t rx, bool enable)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    g_stub_audio_en[rx] = enable;
    if (!enable) {
        g_stub_sample_idx[rx] = 0U;
    }
}

/* Call from the main loop right before tci_server_poll() when testing without DMA/DSP.
 * Feeds stereo float32 1 kHz sine blocks into tci_rx_audio_push() for enabled receivers.
 */
__WEAK void trx_hw_stubs_poll_audio(void)
{
    float pcm[TCI_AUDIO_BLOCK_FLOATS];
    const float phase_step =
        (float)(2.0 * M_PI * (double)TCI_STUB_TONE_FREQ_HZ / (double)TCI_AUDIO_SAMPLE_RATE);

    for (uint32_t rx = 0U; rx < TCI_MAX_RX; ++rx) {
        if (!g_stub_audio_en[rx]) {
            continue;
        }
        if (tci_rx_audio_available(rx) >= TCI_AUDIO_BLOCK_BYTES) {
            continue;
        }

        uint32_t idx = g_stub_sample_idx[rx];
        for (uint32_t i = 0U; i < TCI_AUDIO_FRAME_PAIRS; ++i) {
            float sample = TCI_STUB_TONE_AMPLITUDE * sinf(phase_step * (float)idx);
            pcm[i * TCI_AUDIO_CHANNELS]      = sample;
            pcm[i * TCI_AUDIO_CHANNELS + 1U] = sample;
            idx++;
            if (idx >= TCI_AUDIO_SAMPLE_RATE) {
                idx -= TCI_AUDIO_SAMPLE_RATE;
            }
        }
        g_stub_sample_idx[rx] = idx;

        (void)tci_rx_audio_push(rx, pcm, sizeof(pcm));
    }
}

__WEAK void trx_hw_set_iq_stream(uint32_t rx, bool enable)
{
    if (rx >= TCI_MAX_RX) {
        return;
    }
    g_stub_iq_en[rx] = enable;
    if (!enable) {
        g_stub_iq_idx[rx] = 0U;
    }
}

__WEAK void trx_hw_set_iq_samplerate(uint32_t sample_rate_hz)
{
    if (sample_rate_hz == 0U) {
        return;
    }
    g_stub_iq_rate = sample_rate_hz;
    for (uint32_t rx = 0U; rx < TCI_MAX_RX; ++rx) {
        g_stub_iq_idx[rx] = 0U;
    }
}

/* Call from the main loop right before tci_server_poll() when testing IQ without DMA/DSP.
 * Feeds interleaved float32 complex tone blocks (I = cos, Q = sin) into tci_iq_push().
 */
__WEAK void trx_hw_stubs_poll_iq(void)
{
    static float iq[TCI_IQ_BLOCK_PAIRS * 2U];
    const uint32_t rate = (g_stub_iq_rate != 0U) ? g_stub_iq_rate : 96000U;
    const float phase_step =
        (float)(2.0 * M_PI * (double)TCI_STUB_IQ_TONE_FREQ_HZ / (double)rate);

    for (uint32_t rx = 0U; rx < TCI_MAX_RX; ++rx) {
        if (!g_stub_iq_en[rx]) {
            continue;
        }
        if (tci_iq_available(rx) >= TCI_IQ_BLOCK_BYTES) {
            continue;
        }

        uint32_t idx = g_stub_iq_idx[rx];
        for (uint32_t i = 0U; i < TCI_IQ_BLOCK_PAIRS; ++i) {
            float phase = phase_step * (float)idx;
            iq[i * 2U]      = TCI_STUB_IQ_AMPLITUDE * cosf(phase);
            iq[i * 2U + 1U] = TCI_STUB_IQ_AMPLITUDE * sinf(phase);
            idx++;
            if (idx >= rate) {
                idx -= rate;
            }
        }
        g_stub_iq_idx[rx] = idx;

        (void)tci_iq_push(rx, iq, sizeof(iq));
    }
}

#endif /* WITHLWIP */
