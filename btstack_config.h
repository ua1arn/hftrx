/**
 * @file btstack_config.h
 * @brief BlueKitchen BTstack configuration for ua1arn/hftrx (branch develop)
 *        - 100% static memory pools (no malloc/free required)
 *        - Non-volatile Link Key storage support (NVM / TLV / FRAM backend)
 *        - Generous buffer & channel limits for simultaneous HSP SCO 8kHz audio + SPP
 */

#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

/* ============================================================================
 * CORE & TRANSPORT FEATURES
 * ============================================================================ */

#define ENABLE_CLASSIC
#define ENABLE_SCO_OVER_HCI
#define ENABLE_L2CAP_ENHANCED_RETRANSMISSION_MODE

/* Logging (map to hftrx debug print / printf; comment out INFO if too verbose) */
#define ENABLE_LOG_INFO
#define ENABLE_LOG_ERROR
#define ENABLE_PRINTF_HEXDUMP

/* ============================================================================
 * HCI PACKET & BUFFER SIZES (STATIC ALLOCATION, GENEROUS LIMITS)
 * ============================================================================ */

/* Maximum HCI ACL payload size (1021 bytes = 3-DH5 max baseband payload) */
#define HCI_ACL_PAYLOAD_SIZE                        1021

/* Maximum HCI SCO payload size (255 bytes max HCI SCO packet) */
#define HCI_SCO_PAYLOAD_SIZE                        255

/* Pre-buffer & alignment for zero-copy / H4 transport framing */
#define HCI_OUTGOING_PRE_BUFFER_SIZE                4
#define HCI_ACL_CHUNK_SIZE_ALIGNMENT                4

/* ============================================================================
 * STATIC PROTOCOL & PROFILE POOLS (NO MALLOC / FREE)
 * ============================================================================ */

/* Note: HAVE_MALLOC is intentionally omitted so BTstack allocates all objects
 * from fixed static pools sized by the MAX_NR_* macros below. */

/* Maximum simultaneous HCI connections (ACL + SCO) */
#define MAX_NR_HCI_CONNECTIONS                      8

/* L2CAP services & channels (SDP + RFCOMM + ERTM headroom) */
#define MAX_NR_L2CAP_SERVICES                       8
#define MAX_NR_L2CAP_CHANNELS                       16

/* RFCOMM multiplexers, services & channels (HSP + SPP + headroom) */
#define MAX_NR_RFCOMM_MULTIPLEXERS                  4
#define MAX_NR_RFCOMM_SERVICES                      8
#define MAX_NR_RFCOMM_CHANNELS                      8

/* HSP Headset & HFP / Audio stream instances */
#define MAX_NR_HSP_HS_CONNECTIONS                   2

/* Service Discovery Protocol (SDP) */
#define MAX_NR_SERVICE_RECORD_ITEMS                 8

/* Incoming/outgoing ACL packet buffers & reassembly pools */
#define MAX_NR_BNEP_SERVICES                        0
#define MAX_NR_BNEP_CHANNELS                        0
#define MAX_NR_HFP_CONNECTIONS                      0
#define MAX_NR_WHITELIST_ENTRIES                    8
#define MAX_NR_SM_LOOKUP_ENTRIES                    8

/* ============================================================================
 * NON-VOLATILE LINK KEY STORAGE (NVRAM / FRAM / TLV) & CRYPTOGRAPHY
 * ============================================================================ */

/* Number of paired devices & Classic Link Keys persisted in NVM */
#define NVM_NUM_LINK_KEYS                           16
#define NVM_NUM_DEVICE_DB_ENTRIES                   16

/* RAM cache entries when using btstack_link_key_db_tlv / custom NVM backend */
#define MAX_NR_BTSTACK_LINK_KEY_DB_MEMORY_ENTRIES   16

/* Software AES128 & micro-ecc fallback if controller lacks hardware ECDH P-256 */
#define ENABLE_SOFTWARE_AES128
#define ENABLE_MICRO_ECC_FOR_LE_SECURE_CONNECTIONS

/* ============================================================================
 * EMBEDDED RUN LOOP
 * ============================================================================ */

/* Provide hal_time_ms() in hftrx port */
#define HAVE_EMBEDDED_TIME_MS

#endif /* BTSTACK_CONFIG_H */
