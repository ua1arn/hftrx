#ifndef UF2_H
#define UF2_H

#include <stdint.h>
#include <stdbool.h>

#define UF2_MAGIC_START0    0x0A324655UL // "UF2\n"
#define UF2_MAGIC_START1    0x9E5D5157UL
#define UF2_MAGIC_END       0x0AB16F30UL

#define UF2_FLAG_NOFLASH    0x00000001UL // Informational block, do not write to Flash
#define UF2_FLAG_FAMILY_ID  0x00002000UL // fileSize field holds the Family ID

// Target Flash configuration (32 MB total, 4 KB erase sectors)
#define FLASH_TOTAL_SIZE    (32UL * 1024UL * 1024UL) // 32 MB
#define FLASH_SECTOR_SIZE   4096UL                   // 4 KB
#define FLASH_NUM_SECTORS   (FLASH_TOTAL_SIZE / FLASH_SECTOR_SIZE) // 8192 sectors
#define ERASE_MASK_BYTES    (FLASH_NUM_SECTORS / 8)  // 1024 bytes (1 KB)

// UF2 block tracking configuration (assuming 256-byte standard payload)
#define UF2_MIN_PAYLOAD     256UL
#define MAX_UF2_BLOCKS      (FLASH_TOTAL_SIZE / UF2_MIN_PAYLOAD) // 131072 blocks
#define WRITTEN_MASK_BYTES  (MAX_UF2_BLOCKS / 8)     // 16384 bytes (16 KB)

// Standard 512-byte UF2 block layout
typedef struct __attribute__((packed)) {
    uint32_t magicStart0;
    uint32_t magicStart1;
    uint32_t flags;
    uint32_t targetAddr;
    uint32_t payloadSize;
    uint32_t blockNo;
    uint32_t numBlocks;
    uint32_t fileSize; // Holds Family ID if UF2_FLAG_FAMILY_ID is set
    uint8_t  data[476];
    uint32_t magicEnd;
} UF2_Block_t;

// Bootloader flashing session state (~17 KB RAM footprint)
typedef struct {
    uint32_t numBlocks;
    uint32_t blocksWritten;
    uint8_t  erasedMask[ERASE_MASK_BYTES];    // Bitmask of erased 4 KB Flash sectors
    uint8_t  writtenMask[WRITTEN_MASK_BYTES]; // Bitmask of received UF2 block indices
    bool     complete;
} UF2_State_t;

void uf2_init(UF2_State_t *state);
bool uf2_process_block(UF2_State_t *state, const uint8_t *sector_512b);
void ghost_fat_read_sector(uint32_t lba, uint8_t *buffer);
void ghost_fat_write_sector(uint32_t lba, const uint8_t *buffer);

#endif // UF2_H
