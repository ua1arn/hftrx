/**
 * @file btstack_hftrx_audio_spp.h
 * @brief Public API and weak callback hooks for Bluetooth Classic HSP & HFP (8 kHz 16-bit mono PCM
 *        over zero-copy USBH SCO DMA) + SPP (CAT/Serial) + Non-Volatile Link Key storage
 *        in ua1arn/hftrx.
 */

#ifndef BTSTACK_HFTRX_AUDIO_SPP_H
#define BTSTACK_HFTRX_AUDIO_SPP_H

#include <stdint.h>
#include "bluetooth.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

/**
 * @brief Initialize BTstack memory, embedded run loop, EHCI/OHCI USBH HCI transport,
 *        protocols (L2CAP, RFCOMM, SDP), HSP/HFP profiles, SPP Serial Port profile,
 *        non-volatile Link Key DB, and power on HCI.
 */
void btstack_baremetal_init(void);

/**
 * @brief Register HSP, HFP, SPP, GAP, and Link Key DB after hci_init() has been called.
 */
void btstack_hftrx_app_init(void);

/**
 * @brief Deinitialize BTstack, close HCI transport, remove run loop data sources,
 *        and reset application state upon USB Bluetooth dongle detachment.
 */
void btstack_baremetal_deinit(void);

/* ============================================================================
 * SCO AUDIO STATUS (DIRECT ZERO-COPY DMA VIA hci_transport_h2_usbh / usbh_bt)
 * ============================================================================ */

/**
 * @brief Check whether an 8 kHz 16-bit mono SCO audio channel is currently active.
 * @return 1 if SCO audio is connected and streaming via USBH DMA, 0 otherwise.
 */
uint8_t bt_audio_is_connected(void);

/* ============================================================================
 * SERIAL PORT (SPP / CAT) INTERFACE
 * ============================================================================ */

/**
 * @brief Check whether a remote peer has opened the SPP serial channel.
 * @return 1 if SPP RFCOMM channel is open, 0 otherwise.
 */
uint8_t hftrx_bt_spp_is_connected(void);

/**
 * @brief Queue a block of bytes for asynchronous transmission over Bluetooth SPP.
 *        Data is copied into an internal TX ring buffer before returning.
 * @param data Pointer to source buffer.
 * @param len  Number of bytes to transmit.
 * @return Number of bytes actually queued into the TX FIFO.
 */
uint16_t hftrx_bt_cat_tx_buffer(const uint8_t *data, uint16_t len);

/**
 * @brief Queue a single byte for asynchronous transmission over Bluetooth SPP.
 * @param ch Byte to transmit.
 * @return 1 if queued successfully, 0 if disconnected or TX FIFO is full.
 */
uint8_t hftrx_bt_cat_tx_char(uint8_t ch);

/**
 * @brief Weak callback invoked when a single byte arrives over Bluetooth SPP.
 *        Override in your CAT/serial dispatcher if byte-by-byte processing is preferred.
 * @param ch Received byte.
 */
void hftrx_bt_cat_rx_char(uint8_t ch);

/**
 * @brief Weak callback invoked when a packet arrives over Bluetooth SPP.
 *        Default implementation forwards bytes one-by-one to hftrx_bt_cat_rx_char().
 * @param data Pointer to received bytes.
 * @param len  Number of bytes received.
 */
void hftrx_bt_cat_rx_buffer(const uint8_t *data, uint16_t len);

/* ============================================================================
 * NON-VOLATILE LINK KEY STORAGE HOOKS (NVRAM / FRAM / FLASH)
 * ============================================================================ */
/* Размер одной записи: 1 (valid) + 6 (bd_addr) + 16 (link_key) + 1 (pad) + 4 (type) + 4 (seq) = 32 байта */
#define HFTRX_BT_NVM_ENTRY_SIZE     32u

/* Полный размер области FRAM: 12 (заголовок) + N * 32 (записи) + 4 (CRC32) = 528 байт при N = 16 */
#define HFTRX_BT_NVM_STORAGE_SIZE   (12u + (NVM_NUM_LINK_KEYS * HFTRX_BT_NVM_ENTRY_SIZE) + 4u)

/**
 * @brief Retrieve the Bluetooth address of the most recently paired/connected device.
 * @param out_addr Destination buffer for the 6-byte Bluetooth device address.
 * @return 1 if a valid paired device was found in NVM, 0 if the Link Key DB is empty.
 */
int hftrx_bt_get_last_paired_addr(bd_addr_t out_addr);

/**
 * @brief Weak hook called by the BTstack Link Key DB adapter to read the persisted
 *        link key table from non-volatile memory (NVRAM/FRAM/Flash) at startup.
 * @param dst      Destination buffer of `max_len` bytes.
 * @param max_len  Exact size in bytes of the serialized link key table.
 * @return Number of bytes read (must equal `max_len` to validate stored table), or 0 if empty.
 */
uint32_t hftrx_bt_nvm_read(void *dst, uint32_t max_len);

/**
 * @brief Weak hook called by the BTstack Link Key DB adapter whenever a link key is
 *        added, updated, or deleted so it can be persisted to NVRAM/FRAM/Flash.
 * @param src  Source buffer containing the serialized link key table.
 * @param len  Exact size in bytes of the serialized link key table.
 * @return 0 on success, non-zero on write error.
 */
int hftrx_bt_nvm_write(const void *src, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_HFTRX_AUDIO_SPP_H */
