#include "uf2.h"

// Настройки под ваш микроконтроллер
#define APP_START_ADDR      0x08004000UL // Начало основной прошивки (после Bootloader)
#define APP_END_ADDR        0x08080000UL // Конец доступной Flash-памяти
#define FLASH_PAGE_SIZE     2048UL       // Размер страницы/сектора стирания Flash (в байтах)
#define EXPECTED_FAMILY_ID  0x57755A57UL // Ваш Family ID (0 — отключить проверку)

// --- Функции-обёртки под HAL вашего МК (нужно реализовать) ---
extern bool flash_erase_page(uint32_t page_addr);
extern bool flash_write(uint32_t addr, const uint8_t *data, uint32_t len);
// --------------------------------------------------------------

void uf2_init(UF2_State_t *state) {
    state->numBlocks = 0;
    state->blocksWritten = 0;
    state->lastErasedPageAddr = 0xFFFFFFFFUL;
    state->complete = false;
}

bool uf2_process_block(UF2_State_t *state, const uint8_t *sector_512b) {
    const UF2_Block_t *block = (const UF2_Block_t *)sector_512b;

    // 1. Проверка магических чисел (отсеиваем системный мусор ОС: FAT, каталоги и т.д.)
    if (block->magicStart0 != UF2_MAGIC_START0 ||
        block->magicStart1 != UF2_MAGIC_START1 ||
        block->magicEnd    != UF2_MAGIC_END) {
        return false; // Не UF2-блок, просто игнорируем
    }

    // 2. Пропускаем информационные блоки, не предназначенные для Flash
    if (block->flags & UF2_FLAG_NOFLASH) {
        return true;
    }

    // 3. Проверка Family ID (если включена)
    if (EXPECTED_FAMILY_ID != 0 && (block->flags & UF2_FLAG_FAMILY_ID)) {
        if (block->fileSize != EXPECTED_FAMILY_ID) {
            return false; // Прошивка от другого микроконтроллера
        }
    }

    // 4. Защита границ памяти (не даём затереть сам Bootloader или выйти за пределы Flash)
    if (block->targetAddr < APP_START_ADDR ||
        (block->targetAddr + block->payloadSize) > APP_END_ADDR ||
        block->payloadSize > 476) {
        return false;
    }

    // 5. Вычисление адреса страницы Flash и её стирание (только один раз)
    uint32_t page_addr = block->targetAddr & ~(FLASH_PAGE_SIZE - 1);
    if (page_addr != state->lastErasedPageAddr) {
        if (!flash_erase_page(page_addr)) {
            return false; // Ошибка стирания Flash
        }
        state->lastErasedPageAddr = page_addr;
    }

    // 6. Запись полезных данных во Flash
    if (!flash_write(block->targetAddr, block->data, block->payloadSize)) {
        return false; // Ошибка записи Flash
    }

    // 7. Отслеживание прогресса
    if (state->numBlocks == 0) {
        state->numBlocks = block->numBlocks;
    }
    state->blocksWritten++;

    // Если приняты все блоки — сигнализируем о готовности к перезагрузке
    if (state->numBlocks > 0 && state->blocksWritten >= state->numBlocks) {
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
