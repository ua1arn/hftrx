#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "hardware.h"

/* SMHC_CTRL register bit definitions */
#define EMMC_SOFT_RST               (1U << 0)
#define EMMC_FIFO_RST               (1U << 1)
#define EMMC_DMA_RST                (1U << 2)
#define EMMC_INT_EN                 (1U << 4)
#define EMMC_DMA_EN                 (1U << 5)
#define EMMC_FIFO_AC_MOD            (1U << 31) /* 1: AHB bus access (CPU PIO), 0: IDMAC */

/* SMHC_CLKDIV register bit definitions */
#define EMMC_CCLK_ENB               (1U << 16)
#define EMMC_CCLK_CTRL              (1U << 17)
#define EMMC_MASK_DATA0             (1U << 31)

/* SMHC_CMD register bit definitions */
#define EMMC_RESP_EXPIRE            (1U << 6)
#define EMMC_LONG_RESPONSE          (1U << 7)
#define EMMC_CHK_RESP_CRC           (1U << 8)
#define EMMC_DATA_EXPIRE            (1U << 9)
#define EMMC_WRITE                  (1U << 10)
#define EMMC_AUTO_STOP              (1U << 12)
#define EMMC_WAIT_PRE_OVER          (1U << 13)
#define EMMC_STOP_ABORT_CMD         (1U << 14)
#define EMMC_SEND_INIT_SEQ          (1U << 15)
#define EMMC_PRG_CLK                (1U << 21)
#define EMMC_START                  (1U << 31)

/* SMHC_RINTSTS register bit definitions */
#define EMMC_INT_RESP_ERR           (1U << 1)
#define EMMC_INT_CMD_DONE           (1U << 2)
#define EMMC_INT_DATA_OVER          (1U << 3)
#define EMMC_INT_TX_DATA_REQ        (1U << 4)
#define EMMC_INT_RX_DATA_REQ        (1U << 5)
#define EMMC_INT_RESP_CRC_ERR       (1U << 6)
#define EMMC_INT_DATA_CRC_ERR       (1U << 7)
#define EMMC_INT_RESP_TIMEOUT       (1U << 8)
#define EMMC_INT_DATA_TIMEOUT       (1U << 9)
#define EMMC_INT_FIFO_RUN_ERR       (1U << 11)
#define EMMC_INT_HARD_W_LOCK        (1U << 12)
#define EMMC_INT_START_BIT_ERR      (1U << 13)
#define EMMC_INT_AUTO_CMD_DONE      (1U << 14)
#define EMMC_INT_END_BIT_ERR        (1U << 15)

#define EMMC_INT_ERR_MASK (EMMC_INT_RESP_ERR | EMMC_INT_RESP_CRC_ERR | \
                           EMMC_INT_DATA_CRC_ERR | EMMC_INT_RESP_TIMEOUT | \
                           EMMC_INT_DATA_TIMEOUT | EMMC_INT_FIFO_RUN_ERR | \
                           EMMC_INT_HARD_W_LOCK | EMMC_INT_START_BIT_ERR | \
                           EMMC_INT_END_BIT_ERR)

/* SMHC_STATUS register bit definitions */
#define EMMC_STATUS_FIFO_EMPTY      (1U << 2)
#define EMMC_STATUS_FIFO_FULL       (1U << 3)
#define EMMC_STATUS_CARD_BUSY       (1U << 9)

/* Standard JEDEC eMMC protocol commands */
#define MMC_CMD0_GO_IDLE_STATE       0
#define MMC_CMD1_SEND_OP_COND        1
#define MMC_CMD2_ALL_SEND_CID        2
#define MMC_CMD3_SET_RELATIVE_ADDR   3
#define MMC_CMD6_SWITCH              6
#define MMC_CMD7_SELECT_CARD         7
#define MMC_CMD8_SEND_EXT_CSD        8
#define MMC_CMD9_SEND_CSD            9
#define MMC_CMD12_STOP_TRANSMISSION  12
#define MMC_CMD13_SEND_STATUS        13
#define MMC_CMD16_SET_BLOCKLEN       16
#define MMC_CMD17_READ_SINGLE_BLOCK  17
#define MMC_CMD18_READ_MULTI_BLOCK   18
#define MMC_CMD24_WRITE_SINGLE_BLOCK 24
#define MMC_CMD25_WRITE_MULTI_BLOCK  25

typedef struct {
    SMHC_TypeDef *instance;
    uint32_t rca;
    bool is_sector_mode;
    uint8_t ext_csd_rev;
    uint32_t mod_clk_hz;
    uint32_t bus_clk_hz;
    uint32_t tran_speed_hz;
    uint32_t cid[4];
    uint32_t csd[4];
    uint64_t capacity_bytes;
    uint64_t sector_count;
} emmc_t;

bool emmc_init(emmc_t * const emmc, SMHC_TypeDef * const instance, const uint32_t mod_clk_hz);
bool emmc_read_blocks(const emmc_t * const emmc, const uint32_t sector, const uint32_t count, void * const buf);
bool emmc_write_blocks(const emmc_t * const emmc, const uint32_t sector, const uint32_t count, const void * const buf);
