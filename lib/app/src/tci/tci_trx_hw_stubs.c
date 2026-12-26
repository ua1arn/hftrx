/*
 * tci_trx_hw_stubs.c - Weak default stubs for all trx_hw_* hooks to allow
 * quick test builds before wiring up real transceiver hardware drivers.
 */

#include "tci_lwip_server-v2.h"

__attribute__((weak)) void trx_hw_set_vfo(uint32_t rx, uint32_t vfo_idx, uint64_t freq_hz)
{
    (void)rx;
    (void)vfo_idx;
    (void)freq_hz;
}

__attribute__((weak)) void trx_hw_set_mod(uint32_t rx, const char *mod)
{
    (void)rx;
    (void)mod;
}

__attribute__((weak)) void trx_hw_set_ptt(uint32_t rx, bool tx_on)
{
    (void)rx;
    (void)tx_on;
}

__attribute__((weak)) void trx_hw_set_rit_enable(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__attribute__((weak)) void trx_hw_set_rit_offset(uint32_t rx, int32_t offset_hz)
{
    (void)rx;
    (void)offset_hz;
}

__attribute__((weak)) void trx_hw_set_xit_enable(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__attribute__((weak)) void trx_hw_set_xit_offset(uint32_t rx, int32_t offset_hz)
{
    (void)rx;
    (void)offset_hz;
}

__attribute__((weak)) void trx_hw_set_split_enable(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__attribute__((weak)) void trx_hw_set_drive(uint32_t rx, uint32_t drive_pct)
{
    (void)rx;
    (void)drive_pct;
}

__attribute__((weak)) void trx_hw_set_tune(uint32_t rx, bool enable)
{
    (void)rx;
    (void)enable;
}

__attribute__((weak)) void trx_hw_set_rx_filter_band(uint32_t rx, int32_t low_hz, int32_t high_hz)
{
    (void)rx;
    (void)low_hz;
    (void)high_hz;
}

/*
 * Optional notification hook invoked after unmasked TX audio bytes have been
 * streamed directly from LwIP pbuf chains into the per-receiver ring buffer.
 * Override this symbol to wake a DSP task or inspect incoming chunk sizes.
 */
__attribute__((weak)) void trx_hw_push_tx_audio(uint32_t rx, const uint8_t *payload, size_t len)
{
    (void)rx;
    (void)payload;
    (void)len;
}
