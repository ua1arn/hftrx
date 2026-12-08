#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "hardware.h"

/* SMHC_CTRL register bit definitions */
#define SDXC_SOFT_RST               (1U << 0)
#define SDXC_FIFO_RST               (1U << 1)
#define SDXC_DMA_RST                (1U << 2)
#define SDXC_INT_EN                 (1U << 4)
#define SDXC_DMA_EN                 (1U << 5)
#define SDXC_FIFO_AC_MOD            (1U << 31) /* 1: AHB bus access (CPU PIO), 0: IDMAC */

/* SMHC_CLKDIV register bit definitions */
#define SDXC_CCLK_ENB               (1U << 16)
#define SDXC_CCLK_CTRL              (1U << 17)
#define SDXC_MASK_DATA0             (1U << 31)

/* SMHC_CMD register bit definitions */
#define SDXC_RESP_EXPIRE            (1U << 6)
#define SDXC_LONG_RESPONSE          (1U << 7)
#define SDXC_CHK_RESP_CRC           (1U << 8)
#define SDXC_DATA_EXPIRE            (1U << 9)
#define SDXC_WRITE                  (1U << 10)
#define SDXC_AUTO_STOP              (1U << 12)
#define SDXC_WAIT_PRE_OVER          (1U << 13)
#define SDXC_STOP_ABORT_CMD         (1U << 14)
#define SDXC_SEND_INIT_SEQ          (1U << 15)
#define SDXC_PRG_CLK                (1U << 21)
#define SDXC_START                  (1U << 31)

/* SMHC_RINTSTS register bit definitions */
#define SDXC_INT_RESP_ERR           (1U << 1)
#define SDXC_INT_CMD_DONE           (1U << 2)
#define SDXC_INT_DATA_OVER          (1U << 3)
#define SDXC_INT_TX_DATA_REQ        (1U << 4)
#define SDXC_INT_RX_DATA_REQ        (1U << 5)
#define SDXC_INT_RESP_CRC_ERR       (1U << 6)
#define SDXC_INT_DATA_CRC_ERR       (1U << 7)
#define SDXC_INT_RESP_TIMEOUT       (1U << 8)
#define SDXC_INT_DATA_TIMEOUT       (1U << 9)
#define SDXC_INT_FIFO_RUN_ERR       (1U << 11)
#define SDXC_INT_HARD_W_LOCK        (1U << 12)
#define SDXC_INT_START_BIT_ERR      (1U << 13)
#define SDXC_INT_AUTO_CMD_DONE      (1U << 14)
#define SDXC_INT_END_BIT_ERR        (1U << 15)

#define SDXC_INT_ERR_MASK (SDXC_INT_RESP_ERR | SDXC_INT_RESP_CRC_ERR | \
                           SDXC_INT_DATA_CRC_ERR | SDXC_INT_RESP_TIMEOUT | \
                           SDXC_INT_DATA_TIMEOUT | SDXC_INT_FIFO_RUN_ERR | \
                           SDXC_INT_HARD_W_LOCK | SDXC_INT_START_BIT_ERR | \
                           SDXC_INT_END_BIT_ERR)

/* SMHC_STATUS register bit definitions */
#define SDXC_STATUS_FIFO_EMPTY      (1U << 2)
#define SDXC_STATUS_FIFO_FULL       (1U << 3)
#define SDXC_STATUS_CARD_BUSY       (1U << 9)

/* Standard SD protocol commands */
#define SD_CMD0_GO_IDLE_STATE       0
#define SD_CMD2_ALL_SEND_CID        2
#define SD_CMD3_SEND_REL_ADDR       3
#define SD_CMD6_SWITCH_FUNC         6
#define SD_CMD7_SEL_DESEL_CARD      7
#define SD_CMD8_SEND_IF_COND        8
#define SD_CMD9_SEND_CSD            9
#define SD_CMD12_STOP_TRANS         12
#define SD_CMD13_SEND_STATUS        13
#define SD_CMD16_SET_BLOCKLEN       16
#define SD_CMD17_READ_SINGLE_BLOCK  17
#define SD_CMD18_READ_MULTI_BLOCK   18
#define SD_CMD24_WRITE_SINGLE_BLOCK 24
#define SD_CMD25_WRITE_MULTI_BLOCK  25
#define SD_CMD55_APP_CMD            55
#define SD_ACMD6_SET_BUS_WIDTH      6
#define SD_ACMD41_SD_SEND_OP_COND   41

typedef struct {
    SMHC_TypeDef *instance;
    uint32_t rca;
    bool is_sdhc;
    uint32_t mod_clk_hz;
    uint32_t bus_clk_hz;
    uint32_t tran_speed_hz;
    uint32_t cid[4];
    uint32_t csd[4];
    uint64_t capacity_bytes;
    uint64_t sector_count;
} sdhci_t;

bool sd_init(sdhci_t * const sdhci, SMHC_TypeDef * const instance, const uint32_t mod_clk_hz);
bool sd_read_blocks(const sdhci_t * const sdhci, const uint32_t sector, const uint32_t count, void * const buf);
bool sd_write_blocks(const sdhci_t * const sdhci, const uint32_t sector, const uint32_t count, const void * const buf);
