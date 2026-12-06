#ifndef UF2_H
#define UF2_H

#include <stdint.h>
#include <stdbool.h>

#define UF2_MAGIC_START0    0x0A324655UL // "UF2\n"
#define UF2_MAGIC_START1    0x9E5D5157UL
#define UF2_MAGIC_END       0x0AB16F30UL

#define UF2_FLAG_NOFLASH    0x00000001UL // Блок не для записи во Flash (например, комментарий)
#define UF2_FLAG_FAMILY_ID  0x00002000UL // В поле fileSize передаётся Family ID

// Структура блока ровно 512 байт
typedef struct __attribute__((packed)) {
    uint32_t magicStart0;
    uint32_t magicStart1;
    uint32_t flags;
    uint32_t targetAddr;
    uint32_t payloadSize;
    uint32_t blockNo;
    uint32_t numBlocks;
    uint32_t fileSize; // или familyID, если установлен флаг UF2_FLAG_FAMILY_ID
    uint8_t  data[476];
    uint32_t magicEnd;
} UF2_Block_t;

// Состояние процесса прошивки
typedef struct {
    uint32_t numBlocks;
    uint32_t blocksWritten;
    uint32_t lastErasedPageAddr; // Для защиты от повторного стирания одной страницы
    bool     complete;
} UF2_State_t;

void uf2_init(UF2_State_t *state);
bool uf2_process_block(UF2_State_t *state, const uint8_t *sector_512b);

#endif // UF2_H
