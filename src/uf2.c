#include "uf2.h"
#include <string.h>

// Адресное пространство Flash (пример для QSPI в Memory-Mapped режиме на 0x90000000)
#define FLASH_BASE_ADDR     0x90000000UL
#define APP_START_ADDR      0x90000000UL
#define APP_END_ADDR        (FLASH_BASE_ADDR + FLASH_TOTAL_SIZE)
#define EXPECTED_FAMILY_ID  0x57755A57UL // Замените на ваш или 0 для отключения

extern bool flash_erase_sector_4k(uint32_t sector_addr);
extern bool flash_write(uint32_t addr, const uint8_t *data, uint32_t len);

// Утилиты для работы с битовыми масками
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

    // 1. Проверка сигнатур UF2
    if (block->magicStart0 != UF2_MAGIC_START0 ||
        block->magicStart1 != UF2_MAGIC_START1 ||
        block->magicEnd    != UF2_MAGIC_END) {
        return false;
    }

    // 2. Пропуск информационных блоков (не для Flash)
    if (block->flags & UF2_FLAG_NOFLASH) {
        return true;
    }

    // 3. Проверка Family ID
    if (EXPECTED_FAMILY_ID != 0 && (block->flags & UF2_FLAG_FAMILY_ID)) {
        if (block->fileSize != EXPECTED_FAMILY_ID) {
            return false;
        }
    }

    // 4. Защита границ массива writtenMask
    if (block->numBlocks == 0 ||
        block->numBlocks > MAX_UF2_BLOCKS ||
        block->blockNo >= block->numBlocks) {
        return false;
    }

    // 5. Автосброс при повторном копировании файла (если пришёл блок №0, но он ещё не был записан в текущей сессии,
    //    а другие блоки уже есть — значит, началась новая попытка копирования после обрыва)
    if (block->blockNo == 0 && state->blocksWritten > 0 && !bit_is_set(state->writtenMask, 0)) {
        uf2_init(state);
    }

    // 6. Если этот блок уже был успешно записан ранее (дубликат от ОС) — просто подтверждаем без повторной записи
    if (bit_is_set(state->writtenMask, block->blockNo)) {
        return true;
    }

    // 7. Проверка границ адресов Flash
    if (block->targetAddr < APP_START_ADDR ||
        (block->targetAddr + block->payloadSize) > APP_END_ADDR ||
        block->payloadSize > 476) {
        return false;
    }

    // 8. Стирание нужных 4КБ секторов Flash (только если ещё не стирались)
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

    // 9. Запись полезных данных во Flash
    if (!flash_write(block->targetAddr, block->data, block->payloadSize)) {
        return false;
    }

    // 10. Фиксация принятого блока в маске и обновление счётчика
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


// ghost_fat.c
#include <stdint.h>
#include <string.h>

#define SECTOR_SIZE         512
#define TOTAL_SECTORS       65536   // 65536 * 512 = 32 МБ
#define SECTORS_PER_CLUSTER 8       // Кластер = 4 КБ
#define RESERVED_SECTORS    1
#define NUM_FATS            2
#define SECTORS_PER_FAT     32      // Хватает на 8192 кластера (32 МБ)
#define ROOT_DIR_SECTORS    32      // 512 записей в корневом каталоге

#define FAT1_START          RESERVED_SECTORS                        // Сектор 1
#define FAT2_START          (FAT1_START + SECTORS_PER_FAT)          // Сектор 33
#define ROOT_DIR_START      (FAT2_START + SECTORS_PER_FAT)          // Сектор 65
#define DATA_START          (ROOT_DIR_START + ROOT_DIR_SECTORS)     // Сектор 97

// Содержимое виртуального файла INFO.TXT
static const char info_txt_content[] =
    "UF2 Bootloader v1.0\r\n"
    "Drop .uf2 firmware file here.\r\n";

// Загрузочный сектор (BPB) для FAT16 на 32 МБ
static const uint8_t boot_sector_header[62] = {
    0xEB, 0x3C, 0x90,                               // Jump instruction
    'M', 'S', 'D', 'O', 'S', '5', '.', '0',         // OEM Name
    0x00, 0x02,                                     // Bytes per sector: 512
    SECTORS_PER_CLUSTER,                            // Sectors per cluster: 8 (4 КБ)
    RESERVED_SECTORS, 0x00,                         // Reserved sectors: 1
    NUM_FATS,                                       // Number of FATs: 2
    0x00, 0x02,                                     // Root entries: 512
    0x00, 0x00,                                     // Total sectors 16-bit (0 -> используем 32-bit)
    0xF8,                                           // Media descriptor (Fixed disk)
    SECTORS_PER_FAT, 0x00,                          // Sectors per FAT: 32
    0x3F, 0x00,                                     // Sectors per track: 63
    0xFF, 0x00,                                     // Number of heads: 255
    0x00, 0x00, 0x00, 0x00,                         // Hidden sectors: 0
    0x00, 0x00, 0x01, 0x00,                         // Total sectors 32-bit: 65536 (32 МБ)
    0x80,                                           // Drive number
    0x00,                                           // Reserved
    0x29,                                           // Extended boot signature
    0x12, 0x34, 0x56, 0x78,                         // Volume Serial Number
    'U', 'F', '2', ' ', 'B', 'O', 'O', 'T', ' ', ' ', ' ', // Метка тома (11 байт)
    'F', 'A', 'T', '1', '6', ' ', ' ', ' '          // Тип ФС (8 байт)
};

// Запись в корневом каталоге (32 байта)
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

void ghost_fat_read_sector(uint64_t lba, uint8_t *buffer) {
    memset(buffer, 0, SECTOR_SIZE);

    // 1. Загрузочный сектор (LBA 0)
    if (lba == 0) {
        memcpy(buffer, boot_sector_header, sizeof(boot_sector_header));
        buffer[510] = 0x55;
        buffer[511] = 0xAA;
        return;
    }

    // 2. Таблицы FAT1 и FAT2 (LBA 1..64)
    if (lba >= FAT1_START && lba < ROOT_DIR_START) {
        uint32_t fat_sector_idx = (lba - FAT1_START) % SECTORS_PER_FAT;
        // В самом первом секторе таблицы FAT прописываем служебные маркеры и конец файла INFO.TXT
        if (fat_sector_idx == 0) {
            uint16_t *fat16 = (uint16_t *)buffer;
            fat16[0] = 0xFFF8; // Media type
            fat16[1] = 0xFFFF; // End of chain marker
            fat16[2] = 0xFFFF; // Кластер №2 занят файлом INFO.TXT (конец цепочки)
        }
        return;
    }

    // 3. Корневой каталог (LBA 65..96)
    if (lba >= ROOT_DIR_START && lba < DATA_START) {
        if (lba == ROOT_DIR_START) {
            DirEntry_t *dir = (DirEntry_t *)buffer;

            // Запись 0: Метка тома (Volume Label)
            memcpy(dir[0].name, "UF2 BOOT   ", 11);
            dir[0].attr = 0x08;

            // Запись 1: Виртуальный файл INFO.TXT
            memcpy(dir[1].name, "INFO    TXT", 11);
            dir[1].attr = 0x20; // Archive
            dir[1].fstClusLO = 2; // Начинается со 2-го кластера (LBA 97)
            dir[1].fileSize = sizeof(info_txt_content) - 1;
        }
        return;
    }

    // 4. Область данных: Кластер №2 (LBA 97) -> содержимое INFO.TXT
    if (lba == DATA_START) {
        memcpy(buffer, info_txt_content, sizeof(info_txt_content) - 1);
        return;
    }

    // Все остальные сектора (LBA 98..65535) остаются заполненными нулями
}
