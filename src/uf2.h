#ifndef UF2_H
#define UF2_H

#include <stdint.h>
#include <stdbool.h>

#define UF2_MAGIC_START0    0x0A324655UL
#define UF2_MAGIC_START1    0x9E5D5157UL
#define UF2_MAGIC_END       0x0AB16F30UL

#define UF2_FLAG_NOFLASH    0x00000001UL
#define UF2_FLAG_FAMILY_ID  0x00002000UL

// Параметры Flash (32 МБ, сектора по 4 КБ)
#define FLASH_TOTAL_SIZE    (32UL * 1024UL * 1024UL) // 32 МБ
#define FLASH_SECTOR_SIZE   4096UL                   // 4 КБ
#define FLASH_NUM_SECTORS   (FLASH_TOTAL_SIZE / FLASH_SECTOR_SIZE) // 8192 сектора
#define ERASE_MASK_BYTES    (FLASH_NUM_SECTORS / 8)  // 1024 байта (1 КБ)

// Параметры битовой маски блоков UF2 (при стандартном payload = 256 байт)
#define UF2_MIN_PAYLOAD     256UL
#define MAX_UF2_BLOCKS      (FLASH_TOTAL_SIZE / UF2_MIN_PAYLOAD) // 131 072 блока
#define WRITTEN_MASK_BYTES  (MAX_UF2_BLOCKS / 8)     // 16 384 байта (16 КБ)

typedef struct __attribute__((packed)) {
    uint32_t magicStart0;
    uint32_t magicStart1;
    uint32_t flags;
    uint32_t targetAddr;
    uint32_t payloadSize;
    uint32_t blockNo;
    uint32_t numBlocks;
    uint32_t fileSize;
    uint8_t  data[476];
    uint32_t magicEnd;
} UF2_Block_t;

typedef struct {
    uint32_t numBlocks;
    uint32_t blocksWritten;
    uint8_t  erasedMask[ERASE_MASK_BYTES];     // 1 КБ: стёртые сектора Flash
    uint8_t  writtenMask[WRITTEN_MASK_BYTES];  // 16 КБ: принятые блоки UF2
    bool     complete;
} UF2_State_t;

void uf2_init(UF2_State_t *state);
bool uf2_process_block(UF2_State_t *state, const uint8_t *sector_512b);

#endif // UF2_H
