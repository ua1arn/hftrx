#include "hardware.h"
#include "formats.h"

#include "uf2.h"
#include <string.h>

// Memory map boundaries (example for memory-mapped QSPI Flash at 0x90000000)
#define FLASH_BASE_ADDR     0x90000000UL
#define APP_START_ADDR      0x90000000UL
#define APP_END_ADDR        (FLASH_BASE_ADDR + FLASH_TOTAL_SIZE)
#define EXPECTED_FAMILY_ID  0x57755A57UL // Set to 0 to bypass Family ID check

// Hardware-specific Flash driver prototypes (must be implemented by user)
extern bool flash_erase_sector_4k(uint32_t sector_addr);
extern bool flash_write(uint32_t addr, const uint8_t *data, uint32_t len);

static inline bool bit_is_set(const uint8_t *mask, uint32_t idx) {
    return (mask[idx >> 3] & (1U << (idx & 7))) != 0;
}

static inline void bit_set(uint8_t *mask, uint32_t idx) {
    mask[idx >> 3] |= (1U << (idx & 7));
}

void uf2_init(UF2_State_t *state) {
    state->numBlocks = 0;
    state->blocksWritten = 0;
    state->complete = false;
    memset(state->erasedMask, 0, sizeof(state->erasedMask));
    memset(state->writtenMask, 0, sizeof(state->writtenMask));
}

bool uf2_process_block(UF2_State_t *state, const uint8_t *sector_512b) {
    const UF2_Block_t *block = (const UF2_Block_t *)sector_512b;

    // 1. Validate UF2 magic numbers (ignore non-UF2 sectors like FAT/directory entries)
    if (block->magicStart0 != UF2_MAGIC_START0 ||
        block->magicStart1 != UF2_MAGIC_START1 ||
        block->magicEnd    != UF2_MAGIC_END) {
        return false;
    }

    // 2. Skip blocks flagged as non-flashable metadata
    if (block->flags & UF2_FLAG_NOFLASH) {
        return true;
    }

    // 3. Verify target MCU Family ID if enabled
    if (EXPECTED_FAMILY_ID != 0 && (block->flags & UF2_FLAG_FAMILY_ID)) {
        if (block->fileSize != EXPECTED_FAMILY_ID) {
            return false;
        }
    }

    // 4. Bounds check to prevent bitmask buffer overflow
    if (block->numBlocks == 0 ||
        block->numBlocks > MAX_UF2_BLOCKS ||
        block->blockNo >= block->numBlocks) {
        return false;
    }

    // 5. Auto-reset state if a new transfer starts after an aborted or previous copy
    bool is_new_file_size = (state->numBlocks > 0 && block->numBlocks != state->numBlocks);
    bool is_restarted_transfer = (block->blockNo == 0 && state->blocksWritten > 0 && !bit_is_set(state->writtenMask, 0));

    if (is_new_file_size || is_restarted_transfer) {
        uf2_init(state);
    }

    // 6. Deduplicate: acknowledge already written blocks without re-flashing
    if (bit_is_set(state->writtenMask, block->blockNo)) {
        return true;
    }

    // 7. Enforce target Flash address boundaries
    if (block->targetAddr < APP_START_ADDR ||
        (block->targetAddr + block->payloadSize) > APP_END_ADDR ||
        block->payloadSize > 476) {
        return false;
    }

    // 8. Erase required 4 KB Flash sectors if not yet erased in this session
    uint32_t offset = block->targetAddr - FLASH_BASE_ADDR;
    uint32_t start_sector = offset / FLASH_SECTOR_SIZE;
    uint32_t end_sector = (offset + block->payloadSize - 1) / FLASH_SECTOR_SIZE;

    for (uint32_t sec = start_sector; sec <= end_sector; sec++) {
        if (!bit_is_set(state->erasedMask, sec)) {
            uint32_t sector_addr = FLASH_BASE_ADDR + (sec * FLASH_SECTOR_SIZE);
            if (!flash_erase_sector_4k(sector_addr)) {
                return false;
            }
            bit_set(state->erasedMask, sec);
        }
    }

    // 9. Program payload into Flash
    if (!flash_write(block->targetAddr, block->data, block->payloadSize)) {
        return false;
    }

    // 10. Mark block as written and update transfer progress
    bit_set(state->writtenMask, block->blockNo);

    if (state->numBlocks == 0) {
        state->numBlocks = block->numBlocks;
    }
    state->blocksWritten++;

    if (state->blocksWritten >= state->numBlocks) {
        state->complete = true;
    }

    return true;
}

#include <stdint.h>
#include <string.h>

#define SECTOR_SIZE         512
#define TOTAL_SECTORS       65536   // 65536 * 512 bytes = 32 MB
#define SECTORS_PER_CLUSTER 8       // 4 KB cluster size
#define RESERVED_SECTORS    1
#define NUM_FATS            2
#define SECTORS_PER_FAT     32      // Covers 8192 clusters (32 MB)
#define ROOT_DIR_SECTORS    32      // 512 root directory entries

#define FAT1_START          RESERVED_SECTORS                    // LBA 1
#define FAT2_START          (FAT1_START + SECTORS_PER_FAT)      // LBA 33
#define ROOT_DIR_START      (FAT2_START + SECTORS_PER_FAT)      // LBA 65
#define DATA_START          (ROOT_DIR_START + ROOT_DIR_SECTORS) // LBA 97

static const char info_txt_content[] =
	WITHBRANDSTR " UF2 Bootloader v1.0\r\n"
    "Drop .uf2 firmware file here.\r\n";

// FAT16 Boot Sector / BIOS Parameter Block (BPB) for a 32 MB volume
static const uint8_t boot_sector_header[62] = {
    0xEB, 0x3C, 0x90,                               // Boot jump instruction
    'M', 'S', 'D', 'O', 'S', '5', '.', '0',         // OEM name
    0x00, 0x02,                                     // Bytes per sector: 512
    SECTORS_PER_CLUSTER,                            // Sectors per cluster: 8 (4 KB)
    RESERVED_SECTORS, 0x00,                         // Reserved sectors: 1
    NUM_FATS,                                       // Number of FAT tables: 2
    0x00, 0x02,                                     // Max root directory entries: 512
    0x00, 0x00,                                     // Total sectors 16-bit (0 = use 32-bit field)
    0xF8,                                           // Media descriptor (fixed disk)
    SECTORS_PER_FAT, 0x00,                          // Sectors per FAT: 32
    0x3F, 0x00,                                     // Sectors per track: 63
    0xFF, 0x00,                                     // Number of heads: 255
    0x00, 0x00, 0x00, 0x00,                         // Hidden sectors: 0
    0x00, 0x00, 0x01, 0x00,                         // Total sectors 32-bit: 65536 (32 MB)
    0x80,                                           // Logical drive number
    0x00,                                           // Reserved
    0x29,                                           // Extended boot signature
    0x12, 0x34, 0x56, 0x78,                         // Volume serial number
    'U', 'F', '2', ' ', 'B', 'O', 'O', 'T', ' ', ' ', ' ', // Volume label (11 bytes)
    'F', 'A', 'T', '1', '6', ' ', ' ', ' '          // Filesystem type (8 bytes)
};

// Standard 32-byte FAT directory entry
typedef struct __attribute__((packed)) {
    char     name[11];
    uint8_t  attr;
    uint8_t  ntres;
    uint8_t  crtTimeTenth;
    uint16_t crtTime;
    uint16_t crtDate;
    uint16_t lstAccDate;
    uint16_t fstClusHI;
    uint16_t wrtTime;
    uint16_t wrtDate;
    uint16_t fstClusLO;
    uint32_t fileSize;
} DirEntry_t;

void ghost_fat_read_sector(uint32_t lba, uint8_t *buffer) {
    memset(buffer, 0, SECTOR_SIZE);
    // 1. Boot Sector (LBA 0)
    if (lba == 0) {
        memcpy(buffer, boot_sector_header, sizeof(boot_sector_header));
        buffer[510] = 0x55;
        buffer[511] = 0xAA;
        return;
    }

    // 2. FAT1 and FAT2 tables (LBA 1..64)
    if (lba >= FAT1_START && lba < ROOT_DIR_START) {
        uint32_t fat_sector_idx = (lba - FAT1_START) % SECTORS_PER_FAT;
        if (fat_sector_idx == 0) {
            uint16_t *fat16 = (uint16_t *)buffer;
            fat16[0] = 0xFFF8; // Media descriptor entry
            fat16[1] = 0xFFFF; // End-of-chain marker
            fat16[2] = 0xFFFF; // Cluster #2 allocated to INFO.TXT (EOF)
        }
        return;
    }

    // 3. Root Directory (LBA 65..96)
    if (lba >= ROOT_DIR_START && lba < DATA_START) {
        if (lba == ROOT_DIR_START) {
            DirEntry_t *dir = (DirEntry_t *)buffer;

            // Entry 0: Volume Label
            memcpy(dir[0].name, "UF2 BOOT   ", 11);
            dir[0].attr = 0x08;

            // Entry 1: Virtual INFO.TXT file
            memcpy(dir[1].name, "INFO    TXT", 11);
            dir[1].attr = 0x20; // Archive attribute
            dir[1].fstClusLO = 2; // Starts at Cluster #2 (LBA 97)
            dir[1].fileSize = sizeof(info_txt_content) - 1;
        }
        return;
    }

    // 4. Data Area: Cluster #2 (LBA 97) -> INFO.TXT payload
    if (lba == DATA_START) {
        memcpy(buffer, info_txt_content, sizeof(info_txt_content) - 1);
        return;
    }

    // Remaining sectors (LBA 98..65535) return zero-filled buffers
}
uint32_t uf2_disk_get_sector_count(void)
{
	return FLASH_NUM_SECTORS;
}
bool uf2_disk_read_sector(uint32_t lba, uint8_t *buf)
{
	ghost_fat_read_sector(lba, buf);
	return true;
}
bool uf2_disk_write_sector(uint32_t lba, const uint8_t *buf)
{
	uf2_process_block(& gUF2_State, buf);
	return true;
}
