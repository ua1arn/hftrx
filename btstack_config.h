/**
 * @file btstack_config.h
 * @brief BlueKitchen BTstack configuration for ua1arn/hftrx (branch develop)
 *        - 100% static memory pools (no malloc/free required)
 *        - Non-volatile Link Key storage support (NVM / TLV / FRAM backend)
 *        - Zero-copy USBH SCO DMA handled directly in hci_transport_h2_usbh.c
 *        - A2DP Sink (44.1 kHz stereo SBC) + HFP Wideband (16 kHz mSBC / 8 kHz CVSD) + SPP
 */

#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

#define ENABLE_CLASSIC
#define ENABLE_L2CAP_ENHANCED_RETRANSMISSION_MODE

/* A2DP Sink / AVDTP / SBC Decoder */
#define ENABLE_AVDTP_ACCEPTOR
#define ENABLE_AVDTP_INITIATOR
#define ENABLE_A2DP_SINK
#define ENABLE_SBC_DECODER

/* HFP Wideband Speech (16 kHz mSBC) */
#define ENABLE_HFP_WIDE_BAND_SPEECH
#define ENABLE_SBC_ENCODER

#define ENABLE_LOG_INFO
#define ENABLE_LOG_ERROR
#define ENABLE_PRINTF_HEXDUMP

#define HCI_ACL_PAYLOAD_SIZE                        1016
#define HCI_SCO_PAYLOAD_SIZE                        255

#define HCI_OUTGOING_PRE_BUFFER_SIZE                4
#define HCI_ACL_CHUNK_SIZE_ALIGNMENT                4

#define MAX_NR_HCI_CONNECTIONS                      8

#define MAX_NR_L2CAP_SERVICES                       8
#define MAX_NR_L2CAP_CHANNELS                       24

#define MAX_NR_RFCOMM_MULTIPLEXERS                  4
#define MAX_NR_RFCOMM_SERVICES                      8
#define MAX_NR_RFCOMM_CHANNELS                      8

#define MAX_NR_HSP_HS_CONNECTIONS                   2
#define MAX_NR_HFP_CONNECTIONS                      2

#define MAX_NR_AVDTP_STREAM_ENDPOINTS               4
#define MAX_NR_AVDTP_CONNECTIONS                    2

#define MAX_NR_SERVICE_RECORD_ITEMS                 16

#define MAX_NR_BNEP_SERVICES                        0
#define MAX_NR_BNEP_CHANNELS                        0
#define MAX_NR_WHITELIST_ENTRIES                    8
#define MAX_NR_SM_LOOKUP_ENTRIES                    8

#define NVM_NUM_LINK_KEYS                           16
#define NVM_NUM_DEVICE_DB_ENTRIES                   16

#define MAX_NR_BTSTACK_LINK_KEY_DB_MEMORY_ENTRIES   0

#define ENABLE_SOFTWARE_AES128
#define ENABLE_MICRO_ECC_FOR_LE_SECURE_CONNECTIONS

#define HAVE_EMBEDDED_TIME_MS

#endif /* BTSTACK_CONFIG_H */
