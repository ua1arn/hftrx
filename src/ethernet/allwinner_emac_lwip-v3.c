/* $Id$ */
//
// Проект HF Dream Receiver (КВ приёмник мечты)
// автор Гена Завидовский mgs2001@mail.ru
// UA1ARN
//

#include "hardware.h"

#if WITHLWIP && WITHETHHW && (CPUSTYLE_T507 || CPUSTYLE_T113 || CPUSTYLE_F133)

#include "gpio.h"
#include "clocks.h"
#include "formats.h"
#include "board.h"
#include "radio.h"
#include "lwip/opt.h"
#include "lwip/mem.h"
#include "lwip/memp.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"
#include "netif/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/ip.h"
#include "lwip/dhcp.h"

#include <string.h>

#ifndef LWIP_PBUF_CUSTOM_DATA
#error Check lwipopts.h for LWIP_PBUF_CUSTOM_DATA
#endif

/* Offsets for the 128-bit unique Chip ID inside Allwinner SID eFuse space */
#define SID_OFFSET_CHIPID_W0    0x00
#define SID_OFFSET_CHIPID_W1    0x04
#define SID_OFFSET_CHIPID_W2    0x08
#define SID_OFFSET_CHIPID_W3    0x0C

/* External hardware abstraction function provided by your codebase */
extern uint_fast32_t allwnr_sid_read(unsigned offs);

/**
 * @brief Generates a stable, unique MAC address for a specific EMAC port derived from the SID.
 * @param mac_out Pointer to a 6-byte array where the generated MAC address will be stored.
 * @param port_index Zero-based index of the EMAC port (0 for EMAC0, 1 for EMAC1).
 */
static void allwinner_get_mac_from_sid_dual(uint8_t *mac_out, uint8_t port_index) {
    /* Read the 128-bit unique hardware key word by word using the provided SID API */
    uint32_t w0 = (uint32_t)allwnr_sid_read(SID_OFFSET_CHIPID_W0);
    uint32_t w1 = (uint32_t)allwnr_sid_read(SID_OFFSET_CHIPID_W1);
    uint32_t w2 = (uint32_t)allwnr_sid_read(SID_OFFSET_CHIPID_W2);
    uint32_t w3 = (uint32_t)allwnr_sid_read(SID_OFFSET_CHIPID_W3);

    /* Compress 16 unique identity bytes into 4 hash bytes using bitwise XOR */
    uint32_t hash_low  = w0 ^ w2;
    uint32_t hash_high = w1 ^ w3;

    /* Build the base 6-byte Ethernet MAC address array */
    mac_out[0] = 0x02; /* Enforce 'Locally Administered' address bit, clear Multicast bit */
    mac_out[1] = 0x81; /* Custom static identifier token for the device family */
    mac_out[2] = (uint8_t)(hash_high >> 8);
    mac_out[3] = (uint8_t)(hash_high >> 0);
    mac_out[4] = (uint8_t)(hash_low >> 8);

    /* Modify the least significant byte based on the requested EMAC port index */
    mac_out[5] = (uint8_t)((hash_low & 0xFFU) + port_index);
}

/**
 * @brief Programs the derived unique hardware MAC address into the specific EMAC interface registers.
 * @param emac_peripheral Pointer to the CMSIS-style EMAC peripheral base (e.g., EMAC0 or EMAC1).
 * @param netif Pointer to the corresponding lwIP network interface structure.
 * @param port_index Zero-based index of the EMAC hardware interface.
 */
static void allwinner_emac_apply_mac_dual(EMAC_TypeDef *emac_peripheral, struct netif *netif, uint8_t port_index) {
    uint8_t computed_mac[6];

    /* Fetch the unique MAC address with port-specific byte shifting */
    allwinner_get_mac_from_sid_dual(computed_mac, port_index);

    /* Sync the generated address with the lwIP netif structure layer for ARP processing */
    netif->hwaddr_len = 6;
    for (uint8_t i = 0; i < 6; i++) {
        netif->hwaddr[i] = computed_mac[i];
    }

    /* Construct the 32-bit Low register payload (Bytes 0, 1, 2, 3) */
    uint32_t mac_low = ((uint32_t)computed_mac[0] << 0)  |
                       ((uint32_t)computed_mac[1] << 8)  |
                       ((uint32_t)computed_mac[2] << 16) |
                       ((uint32_t)computed_mac[3] << 24);

    /* Construct the 32-bit High register payload (Bytes 4, 5) */
    uint32_t mac_high = ((uint32_t)computed_mac[4] << 0) |
                        ((uint32_t)computed_mac[5] << 8);

    /* Write directly to the specified hardware MAC filter registers */
    emac_peripheral->EMAC_ADDR[0].LOW  = mac_low;               // lower 32 bits of the 6-byte first MAC address
    emac_peripheral->EMAC_ADDR[0].HIGH = mac_high & 0xFFFFU;    // upper 16 bits of the first 6-byte MAC address
    emac_peripheral->EMAC_ADDR[0].HIGH |= (UINT32_C(1) << 31);  // MAC_ADDR_CTL 1: Valid
}

/* Buffer stride is 2048 bytes (multiple of 64-byte Cortex-A53 D-Cache line).
 * Hardware descriptor BUF_SIZE field is 11 bits (max 2047).
 */
#define EMAC_BUF_STRIDE           2048U
#define EMAC_MAX_PACKET_SIZE      2040U

/* Allwinner EMAC DMA Ring Configurations (powers of 2) */
#define EMAC_RX_BUFFERS_COUNT     64U
#define EMAC_TX_BUFFERS_COUNT     64U

/* Bit definitions for RX/TX Descriptors */
#define DESC_OWN_BY_DMA           (UINT32_C(1) << 31)
#define DESC_RX_LAST              (UINT32_C(1) << 8)
#define DESC_RX_FIRST             (UINT32_C(1) << 9)
#define DESC_RX_FL_MASK           UINT32_C(0x3FFF0000)
#define DESC_RX_FL_SHIFT          16
#define DESC1_RX_BUF_SIZE_MASK    UINT32_C(0x7FF)
#define DESC1_TX_BUF_SIZE_MASK    UINT32_C(0x7FF)

/* Register Bits for EMAC Control Blocks */
#define EMAC_BASIC_CTL0_DUPLEX    (UINT32_C(1) << 0)   /* Full Duplex */
#define EMAC_BASIC_CTL0_SPEED_100 (UINT32_C(3) << 2)   /* 100M */
#define EMAC_TX_CTL0_TX_EN        (UINT32_C(1) << 31)  /* Enable Transmit MAC */
#define EMAC_TX_CTL1_TX_DMA_EN    (UINT32_C(1) << 30)  /* Enable Transmit DMA Engine */
#define EMAC_TX_CTL1_TX_DMA_START (UINT32_C(1) << 31)  /* Wake/Start Transmit DMA (auto-clear) */
#define EMAC_TX_CTL1_TX_MD_FORW   (UINT32_C(1) << 1)   /* Store-and-Forward mode for TX */
#define EMAC_RX_CTL0_RX_EN        (UINT32_C(1) << 31)  /* Enable Receive MAC */
#define EMAC_RX_CTL0_CHECK_CRC    (UINT32_C(1) << 27)  /* RX hardware CRC and IPv4/L4 checksum check */
#define EMAC_RX_CTL1_RX_DMA_EN    (UINT32_C(1) << 30)  /* Enable Receive DMA Engine */
#define EMAC_RX_CTL1_RX_DMA_START (UINT32_C(1) << 31)  /* Wake/Start Receive DMA (auto-clear) */
#define EMAC_RX_CTL1_RX_MD_FORW   (UINT32_C(1) << 1)   /* Store-and-Forward mode for RX */

/* Bit definitions for emac_dma_desc.control (TDES1) */
#define TDES1_TX_INT_CTL          (UINT32_C(1) << 31)  /* Trigger TX interrupt when frame completes */
#define TDES1_TX_LAST             (UINT32_C(1) << 30)  /* Last segment of the frame */
#define TDES1_TX_FIRST            (UINT32_C(1) << 29)  /* First segment of the frame */
/* 0x03: Insert IPv4 header checksum and TCP/UDP/ICMP payload checksum including pseudo-header */
#define TDES1_CHECKSUM_INSERT     (UINT32_C(0x03) << 27)

/* RX descriptor hardware error bits (excluding bits 7 and 0, which sun8i-emac sets on non-IP/ARP frames) */
#define RDES0_RX_OVERFLOW_ERR     (UINT32_C(1) << 11)
#define RDES0_RX_HW_ERR_MASK      UINT32_C(0x0000005A) /* Bits 6, 4, 3, 1: collision, watchdog, MII, CRC */

static uint8_t rxbuffs[EMAC_RX_BUFFERS_COUNT][EMAC_BUF_STRIDE] __ALIGNED(64);
static uint8_t txbuffs[EMAC_TX_BUFFERS_COUNT][EMAC_BUF_STRIDE] __ALIGNED(64);
static RAMNC __ALIGNED(64) struct emac_dma_desc emac_rxdesc[EMAC_RX_BUFFERS_COUNT];
static RAMNC __ALIGNED(64) struct emac_dma_desc emac_txdesc[EMAC_TX_BUFFERS_COUNT];

/* SMP spinlock protecting TX ring indices (tx_head, tx_tail, tx_in_flight) and DMA kick */
static volatile unsigned int emac_tx_lock = 0;

static void emac_tx_spin_lock(void)
{
	while (__atomic_test_and_set(& emac_tx_lock, __ATOMIC_ACQUIRE))
	{
		while (__atomic_load_n(& emac_tx_lock, __ATOMIC_RELAXED) != 0)
		{
			/* spin */
		}
	}
}

static void emac_tx_spin_unlock(void)
{
	__atomic_clear(& emac_tx_lock, __ATOMIC_RELEASE);
}

static uint32_t rx_head = 0;
static uint32_t tx_head = 0;
static uint32_t tx_tail = 0;
static volatile uint32_t tx_in_flight = 0;

/* Must be called with emac_tx_lock held */
static void emac_tx_reclaim_locked(void)
{
	while (tx_in_flight > 0)
	{
		struct emac_dma_desc * const txd = & emac_txdesc[tx_tail];
		dcache_invalidate((uintptr_t) txd, sizeof * txd);
		if (txd->status & DESC_OWN_BY_DMA)
			break;

		tx_tail = (tx_tail + 1U) & (EMAC_TX_BUFFERS_COUNT - 1U);
		tx_in_flight --;
	}
}

static void emac_txhandler(void * ctx)
{
	(void) ctx;

	emac_tx_spin_lock();
	emac_tx_reclaim_locked();
	emac_tx_spin_unlock();
}

/* Опрос принятых кадров */
static void emac_rxhandler(void * ctx)
{
	struct netif * const netif = (struct netif *) ctx;
	EMAC_TypeDef * const emac_peripheral = HARDWARE_EMAC_PTR;
	const uint_fast32_t RXERRMASK =
			RDES0_RX_OVERFLOW_ERR |	// RX_OVERFLOW_ERR - buffer overflow error
			RDES0_RX_HW_ERR_MASK |	// hardware errors (excluding bits 7 and 0 set on non-IP/ARP frames)
			0;
	const uint_fast32_t RXADDRERR =
			(UINT32_C(1) << 30) |	// RX_DAF_FAIL - destination address filter
			(UINT32_C(1) << 13) |	// RX_SAF_FAIL - source address filter
			0;
	const uint_fast32_t FIRSTANDLAST =
			DESC_RX_FIRST |
			DESC_RX_LAST |
			0;

	unsigned processed;
	for (processed = 0; processed < EMAC_RX_BUFFERS_COUNT; ++ processed)
	{
		struct emac_dma_desc * const rxd = & emac_rxdesc[rx_head];
		dcache_invalidate((uintptr_t) rxd, sizeof * rxd);
		const uint_fast32_t status = rxd->status;
		if (status & DESC_OWN_BY_DMA)
			break;

		if (status & RXADDRERR)
		{
			/* filtered out */
		}
		else if ((status & RXERRMASK) == 0 && (status & FIRSTANDLAST) == FIRSTANDLAST)
		{
			const uintptr_t dataptr = (uintptr_t) rxd->buf_addr;
			const unsigned size = (unsigned)((status & DESC_RX_FL_MASK) >> DESC_RX_FL_SHIFT);

			if (size > 0 && size <= EMAC_MAX_PACKET_SIZE)
			{
				dcache_invalidate(dataptr, EMAC_BUF_STRIDE);

				struct pbuf * const p = pbuf_alloc(PBUF_RAW, (u16_t)(size + ETH_PAD_SIZE), PBUF_POOL);
				if (p != NULL)
				{
					const err_t take_err = pbuf_take_at(p, (const void *) dataptr, (u16_t) size, ETH_PAD_SIZE);
					if (take_err == ERR_OK)
					{
						if (ethernet_input(p, netif) != ERR_OK)
						{
							pbuf_free(p);
							TP();
						}
					}
					else
					{
						pbuf_free(p);
						TP();
					}
				}
				else
				{
					TP();
				}
			}
		}
		else
		{
			PRINTF("RX errors: %08X (%08X)\n", (unsigned) status, (unsigned) (status & RXERRMASK));
		}

		/* Discard any speculative lines before giving the buffer back to DMA */
		dcache_invalidate((uintptr_t) rxd->buf_addr, EMAC_BUF_STRIDE);
		rxd->control = (EMAC_MAX_PACKET_SIZE & DESC1_RX_BUF_SIZE_MASK);
		rxd->status = DESC_OWN_BY_DMA;
		dcache_clean((uintptr_t) rxd, sizeof * rxd);

		rx_head = (rx_head + 1U) & (EMAC_RX_BUFFERS_COUNT - 1U);
	}

	/* Wake RX DMA in case it suspended when the ring temporarily filled up */
	emac_peripheral->EMAC_RX_CTL1 |= EMAC_RX_CTL1_RX_DMA_START;
}

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
	EMAC_TypeDef * const emac_peripheral = HARDWARE_EMAC_PTR;
	(void) netif;

	ASSERT(p != NULL);
	if (p->tot_len <= ETH_PAD_SIZE)
	{
		return ERR_VAL;
	}

	const unsigned frame_len = (unsigned)(p->tot_len - ETH_PAD_SIZE);
	if (frame_len > EMAC_MAX_PACKET_SIZE)
	{
		return ERR_VAL;
	}

	emac_tx_spin_lock();

	/* Reclaim any completed TX descriptors before checking free space */
	emac_tx_reclaim_locked();

	if (tx_in_flight >= EMAC_TX_BUFFERS_COUNT)
	{
		emac_tx_spin_unlock();
		return ERR_MEM;
	}

	struct emac_dma_desc * const txd = & emac_txdesc[tx_head];
	dcache_invalidate((uintptr_t) txd, sizeof * txd);
	if (txd->status & DESC_OWN_BY_DMA)
	{
		emac_tx_spin_unlock();
		return ERR_MEM;
	}

	uint8_t * const dst = txbuffs[tx_head];
	const unsigned copied = pbuf_copy_partial(p, dst, (u16_t) frame_len, ETH_PAD_SIZE);
	if (copied != frame_len)
	{
		emac_tx_spin_unlock();
		return ERR_BUF;
	}

	dcache_clean((uintptr_t) dst, EMAC_BUF_STRIDE);

	txd->buf_addr = (uintptr_t) dst;
	txd->control =
		TDES1_TX_INT_CTL |
		TDES1_TX_FIRST |
		TDES1_TX_LAST |
		TDES1_CHECKSUM_INSERT |
		(frame_len & DESC1_TX_BUF_SIZE_MASK);
	txd->status = DESC_OWN_BY_DMA;
	dcache_clean((uintptr_t) txd, sizeof * txd);

	tx_head = (tx_head + 1U) & (EMAC_TX_BUFFERS_COUNT - 1U);
	tx_in_flight ++;

	/* Resume TX DMA if it is currently suspended waiting for DESC_OWN_BY_DMA */
	emac_peripheral->EMAC_TX_CTL1 |= EMAC_TX_CTL1_TX_DMA_EN | EMAC_TX_CTL1_TX_DMA_START;

	emac_tx_spin_unlock();

	return ERR_OK;
}

static dpcobj_t dpcrxirq;
static dpcobj_t dpctxirq;

static void EMAC_Handler(void)
{
	EMAC_TypeDef * const emac_peripheral = HARDWARE_EMAC_PTR;
	const portholder_t sta0 = emac_peripheral->EMAC_INT_STA;
	const portholder_t stamask = emac_peripheral->EMAC_INT_EN;
	const portholder_t sta = sta0 & stamask;
	emac_peripheral->EMAC_INT_STA = sta0;

	if (sta & (UINT32_C(1) << 8))	// RX_INT
		board_dpc_call(& dpcrxirq, board_dpc_coreid());
	if (sta & ((UINT32_C(1) << 1) | (UINT32_C(1) << 0)))	// TX_DMA_STOPPED_INT_P, TX_INT_P
		board_dpc_call(& dpctxirq, board_dpc_coreid());
}

/* Realtek RTL8211F PHY Registers */
// Page 0xa42
#define RTL8211F_IER			0x12	// INER (Interrupt Enable Register, Page 0xa42, Address 0x12)

// Page 0xa43
#define RTL8211F_PHYSR          0x1A	// PHYSR (PHY Specific Status Register, Page 0xa43, Address 0x1A)
#define RTL8211F_INSR			0x1D	// INSR (Interrupt Status Register, Page 0xa43, Address 0x1D)
#define RTL8211F_PAGSR 			0x1F 	// PAGSR (Page Select Register, Page 0xa43, Address 0x1F)

/* RTL8211F PHYSR (Register 26) Bit Definitions */
#define PHYSR_LINK_STATUS       (1 << 2)
#define PHYSR_DUPLEX_STATUS     (1 << 3)
#define PHYSR_SPEED_MASK        (3 << 4)
#define PHYSR_SPEED_10          (0 << 4)
#define PHYSR_SPEED_100         (1 << 4)
#define PHYSR_SPEED_1000        (2 << 4)

/* Allwinner EMAC Bit Definitions */
#define EMAC_MII_BUSY           (1 << 0)
#define EMAC_MII_WRITE          (1 << 1)
#define EMAC_MII_CLK_DIV_64     (2 << 2)

#define EMAC_CTL_SPEED_1000     (0 << 2)
#define EMAC_CTL_SPEED_100      (3 << 2)
#define EMAC_CTL_SPEED_10       (2 << 2)
#define EMAC_CTL_SPEED_MASK     (0x03 << 2)
#define EMAC_CTL_DUPLEX_FULL    (1 << 0)

/**
 * @brief Reads a 16-bit register from the PHY via MDIO interface.
 */
static uint16_t emac_mdio_read(uint8_t phy_addr, uint8_t reg_addr) {
	EMAC_TypeDef * const emac_peripheral = HARDWARE_EMAC_PTR;
    /* Wait until MDIO interface is idle */
    if (local_wait32mask(& emac_peripheral->EMAC_MII_CMD, EMAC_MII_BUSY, 0 * EMAC_MII_BUSY, 100)) {
		TP();
		return 0;
    }

    /* Form read command with safe clock divider */
    uint32_t cmd = ((phy_addr & 0x1F) << 12) |
                   ((reg_addr & 0x1F) << 4)  |
                   EMAC_MII_CLK_DIV_64       |
                   EMAC_MII_BUSY;

    emac_peripheral->EMAC_MII_CMD = cmd;

    /* Wait for command execution completion */
    if (local_wait32mask(& emac_peripheral->EMAC_MII_CMD, EMAC_MII_BUSY, 0 * EMAC_MII_BUSY, 100)) {
		TP();
    }

    return (uint16_t)(emac_peripheral->EMAC_MII_DATA & 0xFFFF);
}

static void emac_mdio_write(uint8_t phy_addr, uint8_t reg_addr, uint16_t reg_value) {
	EMAC_TypeDef * const emac_peripheral = HARDWARE_EMAC_PTR;
    /* Wait until MDIO interface is idle */
    if (local_wait32mask(& emac_peripheral->EMAC_MII_CMD, EMAC_MII_BUSY, 0 * EMAC_MII_BUSY, 100)) {
		TP();
    	return;
	}

    /* Form write command with safe clock divider */
    uint32_t cmd = ((phy_addr & 0x1F) << 12) |
                   ((reg_addr & 0x1F) << 4)  |
                   EMAC_MII_CLK_DIV_64       |
				   EMAC_MII_WRITE |
                   EMAC_MII_BUSY;

    emac_peripheral->EMAC_MII_DATA = reg_value & 0xFFFF;
    emac_peripheral->EMAC_MII_CMD = cmd;

    /* Wait for command execution completion */
    if (local_wait32mask(& emac_peripheral->EMAC_MII_CMD, EMAC_MII_BUSY, 0 * EMAC_MII_BUSY, 100)) {
		TP();
    }
}

/**
 * @brief Updates Allwinner EMAC internal MAC controller speed and duplex settings.
 */
static void allwinner_emac_update_mac_speed(EMAC_TypeDef * const emac_peripheral, uint32_t speed, uint32_t is_full_duplex) {
	uint_fast32_t ctl_val = emac_peripheral->EMAC_BASIC_CTL0;
    PRINTF("allwinner_emac_update_mac_speed: speed=%u, is_full_duplex=%u\n", (unsigned) speed, (unsigned) is_full_duplex);

    /* Clear existing speed (bits 3:2) and duplex (bit 0) configurations */
    ctl_val &= ~ (EMAC_CTL_SPEED_MASK | EMAC_CTL_DUPLEX_FULL);

    /* Apply full or half duplex state */
    if (is_full_duplex) {
        ctl_val |= EMAC_CTL_DUPLEX_FULL;
    }

    /* Apply internal MAC speed bits (SYS_CTRL / CCU clocks are bypassed) */
    if (speed == 1000) {
        ctl_val |= EMAC_CTL_SPEED_1000;
    }
    else if (speed == 100) {
        ctl_val |= EMAC_CTL_SPEED_100;
    }
    else if (speed == 10) {
        ctl_val |= EMAC_CTL_SPEED_10;
    }

    /* Write updated values back to the EMAC configuration register */
    emac_peripheral->EMAC_BASIC_CTL0 = ctl_val;
}

// Non-zero if other than required
static int allwinner_emac_compare_mac_speed(EMAC_TypeDef * const emac_peripheral, uint32_t speed, uint32_t is_full_duplex) {
    const uint_fast32_t mask = EMAC_CTL_SPEED_MASK | EMAC_CTL_DUPLEX_FULL;
    uint_fast32_t ctl_val = 0;

    if (is_full_duplex) {
        ctl_val |= EMAC_CTL_DUPLEX_FULL;
    }

    if (speed == 1000) {
        ctl_val |= EMAC_CTL_SPEED_1000;
    }
    else if (speed == 100) {
        ctl_val |= EMAC_CTL_SPEED_100;
    }
    else if (speed == 10) {
        ctl_val |= EMAC_CTL_SPEED_10;
    }
    return (emac_peripheral->EMAC_BASIC_CTL0 & mask) != ctl_val;
}

static const uint_fast16_t insr_mask =
		(UINT16_C(1) << 10) |	// jabber
		(UINT16_C(1) << 9) |	// ALDPS state changed
		(UINT16_C(1) << 7) |	// WOL event occurred
		(UINT16_C(1) << 4) |	// Link status changed
		(UINT16_C(1) << 3) |	// Auto-Negotiation completed
		(UINT16_C(1) << 0) |	// Auto-Negotiation Error
		0;

/**
 * @brief Periodically checks RTL8211F link status and updates the lwIP network interface.
 */
static void check_ethernet_link_status(struct netif *netif) {
	EMAC_TypeDef * const emac_peripheral = HARDWARE_EMAC_PTR;
    const uint16_t physr = emac_mdio_read(RTL8211F_PHY_ADDR, RTL8211F_PHYSR);
    const uint16_t insr = 0;

    /* Get actual hardware status: 1 = connected, 0 = disconnected */
    const uint8_t hw_link_up = !! (physr & PHYSR_LINK_STATUS);
    const uint8_t hw_speed_bits = physr & PHYSR_SPEED_MASK;
    const uint8_t hw_duplex_bit = !! (physr & PHYSR_DUPLEX_STATUS);
    const int8_t hw_insr = !! (insr & insr_mask);

    uint32_t hw_speed = 100;
    switch (hw_speed_bits) {
    case PHYSR_SPEED_10:
    	hw_speed = 10; break;
    case PHYSR_SPEED_100:
    	hw_speed = 100; break;
    case PHYSR_SPEED_1000:
    	hw_speed = 1000; break;
    default:
    	TP();
    	break;
    }

    /* Get current lwIP software status: 1 = up, 0 = down */
    const uint8_t sw_link_up = !!netif_is_link_up(netif);

    /* Compare hardware reality with software stack state */
    if (hw_insr ||
    		hw_link_up != sw_link_up ||
    		allwinner_emac_compare_mac_speed(emac_peripheral, hw_speed, hw_duplex_bit)) {
        if (hw_link_up) {
            allwinner_emac_update_mac_speed(emac_peripheral, hw_speed, hw_duplex_bit);

            if (!sw_link_up) {
                netif_set_link_up(netif);
                if (board_get_eth_dhcp())
                {
                    err_t e = dhcp_start(netif);
                    ASSERT(ERR_OK == e);
                }
            }
        } else if (sw_link_up) {
    		dhcp_release_and_stop(netif);
            netif_set_ipaddr(netif, IP4_ADDR_ANY4);
            netif_set_netmask(netif, IP4_ADDR_ANY4);
            netif_set_gw(netif, IP4_ADDR_ANY4);
            netif_set_link_down(netif);
        }
    }
}

static void allwinner_emac_ccu_init(void)
{
	const unsigned ix = HARDWARE_EMAC_IX;	// 0: EMAC0, 1: EMAC1
	CCU->EMAC_BGR_REG |= (UINT32_C(1) << (0 + ix));		// Gating Clock for EMACx
	CCU->EMAC_BGR_REG &= ~ (UINT32_C(1) << (16 + ix));	// EMACx Reset
	CCU->EMAC_BGR_REG |= (UINT32_C(1) << (16 + ix));	// EMACx Reset

	HARDWARE_ETH_INITIALIZE();	// Должно быть тут - снять ресет с PHY до инициализации
}

static void allwinner_emac_phy_init(EMAC_TypeDef * const emac_peripheral)
{
#if (CPUSTYLE_T507)
	HARDWARE_EMAC_EPHY_CLK_REG =
		0x00051c06 |
		0;
#elif (CPUSTYLE_T113 || CPUSTYLE_F133)
	HARDWARE_EMAC_EPHY_CLK_REG =
		1 * (UINT32_C(1) << 13) |
		0;
#endif
	// Сигнал phyrstb тут уже должен быть неактивен
	emac_peripheral->EMAC_BASIC_CTL1 |= (UINT32_C(1) << 0);	// Soft reset
	if (local_wait32mask(& emac_peripheral->EMAC_BASIC_CTL1, (UINT32_C(1) << 0), 0 * (UINT32_C(1) << 0), 1000))
		TP();

	emac_peripheral->EMAC_BASIC_CTL0 = 0;
	emac_peripheral->EMAC_BASIC_CTL1 =
		0x08 * (UINT32_C(1) << 24) |	// BURST_LEN - The burst length of RX and TX DMA transfer.
		0;
}

static err_t allwinner_emac_init_port0(EMAC_TypeDef *emac_peripheral, struct netif *netif, uint8_t port_index)
{
    if (port_index > 1) {
        return ERR_ARG;
    }

	unsigned i;
	rx_head = 0;
	emac_tx_spin_lock();
	tx_head = 0;
	tx_tail = 0;
	tx_in_flight = 0;
	emac_tx_spin_unlock();

	/* RX fixed descriptor ring */
	for (i = 0; i < EMAC_RX_BUFFERS_COUNT; ++ i)
	{
		struct emac_dma_desc * const rxd = & emac_rxdesc[i];
		rxd->status = DESC_OWN_BY_DMA;
		rxd->control = (EMAC_MAX_PACKET_SIZE & DESC1_RX_BUF_SIZE_MASK);
		rxd->buf_addr = (uintptr_t) rxbuffs[i];
		rxd->next_desc = (uintptr_t) & emac_rxdesc[(i + 1U) & (EMAC_RX_BUFFERS_COUNT - 1U)];
	}

	/* TX fixed descriptor ring */
	for (i = 0; i < EMAC_TX_BUFFERS_COUNT; ++ i)
	{
		struct emac_dma_desc * const txd = & emac_txdesc[i];
		txd->status = 0;
		txd->control = 0;
		txd->buf_addr = (uintptr_t) txbuffs[i];
		txd->next_desc = (uintptr_t) & emac_txdesc[(i + 1U) & (EMAC_TX_BUFFERS_COUNT - 1U)];
	}

	dcache_clean_invalidate((uintptr_t) emac_rxdesc, sizeof emac_rxdesc);
	dcache_clean_invalidate((uintptr_t) emac_txdesc, sizeof emac_txdesc);
	dcache_clean_invalidate((uintptr_t) rxbuffs, sizeof rxbuffs);
	dcache_clean((uintptr_t) txbuffs, sizeof txbuffs);

	/* Hardware MAC filter (uses EMAC_ADDR programmed below) */
	emac_peripheral->EMAC_RX_FRM_FLT = 0;

	emac_peripheral->EMAC_RX_DMA_DESC_LIST = (uintptr_t) emac_rxdesc;
	emac_peripheral->EMAC_TX_DMA_DESC_LIST = (uintptr_t) emac_txdesc;

    /* Generate and program the unique port hardware MAC address derived from eFuses */
    allwinner_emac_apply_mac_dual(emac_peripheral, netif, port_index);

    {
    	// RX with hardware CRC and IPv4/TCP/UDP/ICMP checksum verification
		emac_peripheral->EMAC_RX_CTL0 =
			EMAC_RX_CTL0_RX_EN |
			EMAC_RX_CTL0_CHECK_CRC |
			0;
		emac_peripheral->EMAC_RX_CTL1 =
			EMAC_RX_CTL1_RX_MD_FORW |
			EMAC_RX_CTL1_RX_DMA_EN |
			0;

		emac_peripheral->EMAC_RX_CTL1 |= EMAC_RX_CTL1_RX_DMA_START;
		if (local_wait32mask(& emac_peripheral->EMAC_RX_CTL1, EMAC_RX_CTL1_RX_DMA_START, 0, 100))
			TP();
    }
    {
    	// TX
    	emac_peripheral->EMAC_TX_CTL1 =
    		EMAC_TX_CTL1_TX_MD_FORW |
    		EMAC_TX_CTL1_TX_DMA_EN |
    		0;

    	emac_peripheral->EMAC_TX_CTL0 =
    		EMAC_TX_CTL0_TX_EN |
    		0;
    }

	emac_peripheral->EMAC_INT_EN |= (UINT32_C(1) << 0); // TX_INT_EN
	emac_peripheral->EMAC_INT_EN |= (UINT32_C(1) << 1); // TX_DMA_STOPPED_INT_EN
	emac_peripheral->EMAC_INT_EN |= (UINT32_C(1) << 8); // RX_INT_EN

    return ERR_OK;
}

// 1 s periodic calls or by EMAC interrupt flag
void nic_linkspool(void * ctx)
{
	struct netif * const netif = (struct netif *) ctx;
	check_ethernet_link_status(netif);
}

void nic_initialize(struct netif *netif)
{
	static ticker_t ticker_tx;

	allwinner_emac_ccu_init();
	allwinner_emac_phy_init(HARDWARE_EMAC_PTR);

	allwinner_emac_init_port0(HARDWARE_EMAC_PTR, netif, HARDWARE_EMAC_IX);
	dpcobj_initialize(& dpcrxirq, emac_rxhandler, netif, "dpcrxirq");
	dpcobj_initialize(& dpctxirq, emac_txhandler, netif, "dpctxirq");

//	ticker_initialize_user(& ticker_tx, 250, & dpctxirq, "spool_nic_tx");	// требуется чтобы не прекращалась передаяа
//	ticker_add(& ticker_tx);

	arm_hardware_set_handler_system(HARDWARE_EMAC_IRQ, EMAC_Handler);

	netif->linkoutput = low_level_output; // используется внутри etharp_output
}

void nic_set_mac(void * ctx)
{
	struct netif * const netif = (struct netif *) ctx;
	allwinner_emac_apply_mac_dual(HARDWARE_EMAC_PTR, netif, HARDWARE_EMAC_IX);
}

/* Параметры интерфейса для отображения в меню */
size_t getvaltextethmacaddr(char * buff, size_t count, int_fast32_t value)
{
	(void) value;
    uint8_t b[6];

    /* Fetch the unique MAC address with port-specific byte shifting */
    allwinner_get_mac_from_sid_dual(b, HARDWARE_EMAC_IX);
	return local_snprintf_P(buff, count, "%02X:%02X:%02X:%02X:%02X:%02X", b[0], b[1], b[2], b[3], b[4], b[5]);
}

#endif /* WITHLWIP && WITHETHHW && (CPUSTYLE_T507 || CPUSTYLE_T113 || CPUSTYLE_F133) */
