#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "hardware.h"

/* REG_IS / REG_IE bits */
#define UFSHCI_IS_UTRCS                     (UINT32_C(1) << 0)
#define UFSHCI_IS_UDEPRI                    (UINT32_C(1) << 1)
#define UFSHCI_IS_UE                        (UINT32_C(1) << 2)
#define UFSHCI_IS_UTMS                      (UINT32_C(1) << 3)
#define UFSHCI_IS_UPMS                      (UINT32_C(1) << 4)
#define UFSHCI_IS_UHXS                      (UINT32_C(1) << 5)
#define UFSHCI_IS_UHES                      (UINT32_C(1) << 6)
#define UFSHCI_IS_ULLS                      (UINT32_C(1) << 7)
#define UFSHCI_IS_ULSS                      (UINT32_C(1) << 8)
#define UFSHCI_IS_UTMRCS                    (UINT32_C(1) << 9)
#define UFSHCI_IS_UCCS                      (UINT32_C(1) << 10)
#define UFSHCI_IS_DFES                      (UINT32_C(1) << 11)
#define UFSHCI_IS_UTPES                     (UINT32_C(1) << 12)
#define UFSHCI_IS_HCFES                     (UINT32_C(1) << 16)
#define UFSHCI_IS_SBFES                     (UINT32_C(1) << 17)
#define UFSHCI_IS_CEFES                     (UINT32_C(1) << 18)

#define UFSHCI_IS_FATAL_ERR_MASK            (UFSHCI_IS_DFES | UFSHCI_IS_UTPES | \
                                             UFSHCI_IS_HCFES | UFSHCI_IS_SBFES | \
                                             UFSHCI_IS_CEFES)

/* REG_HCS bits */
#define UFSHCI_HCS_DP                       (UINT32_C(1) << 0)
#define UFSHCI_HCS_UTRLRDY                  (UINT32_C(1) << 1)
#define UFSHCI_HCS_UTMRLRDY                 (UINT32_C(1) << 2)
#define UFSHCI_HCS_UCRDY                    (UINT32_C(1) << 3)

/* REG_HCE bits */
#define UFSHCI_HCE_ENABLE                   (UINT32_C(1) << 0)

/* REG_UTRLRSR / REG_UTMRLRSR bits */
#define UFSHCI_LIST_RUN                     (UINT32_C(1) << 0)

/* UIC DME opcodes */
#define UFSHCI_UIC_DME_GET                  0x01U
#define UFSHCI_UIC_DME_SET                  0x02U
#define UFSHCI_UIC_DME_PEER_GET             0x03U
#define UFSHCI_UIC_DME_PEER_SET             0x04U
#define UFSHCI_UIC_DME_LINKSTARTUP          0x16U

/* UTRD dword 0 fields */
#define UFSHCI_UTRD_CT_UFS_STORAGE          (UINT32_C(1) << 28)
#define UFSHCI_UTRD_DD_NONE                 (UINT32_C(0) << 25)
#define UFSHCI_UTRD_DD_SYS_TO_DEV           (UINT32_C(1) << 25)
#define UFSHCI_UTRD_DD_DEV_TO_SYS           (UINT32_C(2) << 25)
#define UFSHCI_UTRD_INTERRUPT               (UINT32_C(1) << 24)

/* UTRD dword 2 OCS (Overall Command Status) values */
#define UFSHCI_OCS_SUCCESS                  0x00U
#define UFSHCI_OCS_INVALID_CMD_TABLE_ATTR   0x01U
#define UFSHCI_OCS_INVALID_PRDT_ATTR        0x02U
#define UFSHCI_OCS_MISMATCH_DATA_BUF_SIZE   0x03U
#define UFSHCI_OCS_MISMATCH_RESP_UPIU_SIZE  0x04U
#define UFSHCI_OCS_PEER_COMM_FAILURE        0x05U
#define UFSHCI_OCS_ABORTED                  0x06U
#define UFSHCI_OCS_FATAL_ERROR              0x07U
#define UFSHCI_OCS_INVALID_VALUE            0x0FU

/* UFS UPIU transaction codes (host -> device) */
#define UFSHCI_UPIU_NOP_OUT                 0x00U
#define UFSHCI_UPIU_COMMAND                 0x01U
#define UFSHCI_UPIU_DATA_OUT                0x02U
#define UFSHCI_UPIU_TASK_REQ                0x04U
#define UFSHCI_UPIU_QUERY_REQ               0x16U

/* UFS UPIU transaction codes (device -> host) */
#define UFSHCI_UPIU_NOP_IN                  0x20U
#define UFSHCI_UPIU_RESPONSE                0x21U
#define UFSHCI_UPIU_DATA_IN                 0x22U
#define UFSHCI_UPIU_TASK_RSP                0x24U
#define UFSHCI_UPIU_QUERY_RSP               0x36U

/* Query Request functions and opcodes */
#define UFSHCI_QUERY_FUNC_STD_READ          0x01U
#define UFSHCI_QUERY_FUNC_STD_WRITE         0x81U
#define UFSHCI_QUERY_OPCODE_NOP             0x00U
#define UFSHCI_QUERY_OPCODE_READ_DESC       0x01U
#define UFSHCI_QUERY_OPCODE_READ_ATTR       0x03U
#define UFSHCI_QUERY_OPCODE_WRITE_ATTR      0x04U
#define UFSHCI_QUERY_OPCODE_READ_FLAG       0x05U
#define UFSHCI_QUERY_OPCODE_SET_FLAG        0x06U

/* Standard UFS flag IDNs */
#define UFSHCI_FLAG_IDN_FDEVICEINIT         0x01U

/* Queue sizing (minimal bring-up footprint in DDR IDMA_RAM) */
#define UFSHCI_UTRL_SLOTS                   4U
#define UFSHCI_UTMRL_SLOTS                  2U
#define UFSHCI_MAX_PRDT_ENTRIES             8U

/* Physical Region Description Table entry (16 bytes) */
typedef struct {
    uint32_t base_addr;
    uint32_t upper_addr;
    uint32_t reserved;
    uint32_t size;              /* Byte count minus 1 (bits [17:0], dword-aligned) */
} ufshci_prdt_entry_t;

/* UTP Transfer Request Descriptor (32 bytes; list base aligned to 1024 bytes) */
typedef struct {
    uint32_t header_dword0;     /* CT, DD, I */
    uint32_t header_dword1;     /* Reserved / crypto */
    uint32_t header_dword2;     /* OCS in bits [7:0] */
    uint32_t header_dword3;     /* Reserved */
    uint32_t cmd_desc_base_l;   /* 128-byte aligned physical address [31:0] */
    uint32_t cmd_desc_base_h;   /* Physical address [63:32] */
    uint32_t rsp_upiu_len_off;  /* [31:16] offset in dwords, [15:0] length in dwords */
    uint32_t prdt_len_off;      /* [31:16] offset in dwords, [15:0] entry count */
} ufshci_utrd_t;

/* UTP Task Management Request Descriptor (80 bytes; list base aligned to 1024 bytes) */
typedef struct {
    uint32_t header[4];
    uint32_t req_upiu[8];
    uint32_t rsp_upiu[8];
} ufshci_utmrd_t;

/* UTP Command Descriptor (128-byte aligned) */
typedef struct {
    uint8_t cmd_upiu[128];
    uint8_t rsp_upiu[128];
    ufshci_prdt_entry_t prdt[UFSHCI_MAX_PRDT_ENTRIES];
} ufshci_ucd_t;

typedef struct {
    UFSHCI_TypeDef *instance;
    uint32_t hci_version;
    uint32_t capabilities;
    uint8_t next_task_tag;
    bool link_up;
    bool device_ready;
} ufshci_t;

bool ufshci_init(ufshci_t * const ufs, UFSHCI_TypeDef * const instance);
bool ufshci_dme_linkstartup(ufshci_t * const ufs);
bool ufshci_nop_out(ufshci_t * const ufs, const uint32_t timeout_ms);
bool ufshci_device_init(ufshci_t * const ufs, const uint32_t timeout_ms);
