#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define UF2_MAGIC_START0    0x0A324655UL /* "UF2\n" */
#define UF2_MAGIC_START1    0x9E5D5157UL
#define UF2_MAGIC_END       0x0AB16F30UL

#define UF2_FLAG_FAMILY_ID  0x00002000UL
#define UF2_PAYLOAD_SIZE    256U         /* Fixed 256-byte aligned payload per block */
#define UF2_DATA_AREA_SIZE  476U
#define FLASH_ERASED_BYTE   0xFFU        /* Padding value matching erased NOR Flash state */

/* C89-compatible fixed-width integer types */
typedef unsigned long  u32_t;
typedef unsigned char  u8_t;

/* Compile-time assertion ensuring u32_t is at least 32 bits wide */
typedef char assert_u32_size[(sizeof(u32_t) >= 4) ? 1 : -1];

/* Internal representation of a 512-byte UF2 block */
typedef struct {
    u32_t magicStart0;
    u32_t magicStart1;
    u32_t flags;
    u32_t targetAddr;
    u32_t payloadSize;
    u32_t blockNo;
    u32_t numBlocks;
    u32_t fileSize; /* Holds Family ID when UF2_FLAG_FAMILY_ID is set */
    u8_t  data[UF2_DATA_AREA_SIZE];
    u32_t magicEnd;
} UF2_Block_t;

/* Write a 32-bit unsigned integer in little-endian format */
static void write_le32(u8_t *dst, u32_t val) {
    dst[0] = (u8_t)(val & 0xFFUL);
    dst[1] = (u8_t)((val >> 8) & 0xFFUL);
    dst[2] = (u8_t)((val >> 16) & 0xFFUL);
    dst[3] = (u8_t)((val >> 24) & 0xFFUL);
}

/* Serialize UF2 block into a 512-byte little-endian buffer (host-endianness independent) */
static void serialize_uf2_block(u8_t *out_512b, const UF2_Block_t *blk) {
    memset(out_512b, 0, 512);
    write_le32(&out_512b[0],   blk->magicStart0);
    write_le32(&out_512b[4],   blk->magicStart1);
    write_le32(&out_512b[8],   blk->flags);
    write_le32(&out_512b[12],  blk->targetAddr);
    write_le32(&out_512b[16],  blk->payloadSize);
    write_le32(&out_512b[20],  blk->blockNo);
    write_le32(&out_512b[24],  blk->numBlocks);
    write_le32(&out_512b[28],  blk->fileSize);
    memcpy(&out_512b[32], blk->data, (size_t)blk->payloadSize);
    write_le32(&out_512b[508], blk->magicEnd);
}

static void print_usage(const char *prog_name) {
    fprintf(stderr, "Usage: %s <input.bin> <output.uf2> <base_addr_hex> [family_id_hex]\n", prog_name);
    fprintf(stderr, "Example:\n");
    fprintf(stderr, "  %s firmware.bin firmware.uf2 0x90000000 0x57755A57\n", prog_name);
}

int main(int argc, char *argv[]) {
    const char *in_path;
    const char *out_path;
    u32_t base_addr;
    u32_t family_id;
    FILE *fin;
    FILE *fout;
    long file_size;
    u32_t num_blocks;
    u32_t flags;
    u32_t block_no;

    if (argc < 4 || argc > 5) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    in_path   = argv[1];
    out_path  = argv[2];
    family_id = 0UL;

    /* Parse base target Flash address */
    {
        char *endptr = NULL;
        errno = 0;
        base_addr = (u32_t)strtoul(argv[3], &endptr, 0);
        if (errno != 0 || *endptr != '\0') {
            fprintf(stderr, "Error: Invalid base address '%s'\n", argv[3]);
            return EXIT_FAILURE;
        }
    }

    /* Parse optional 32-bit Family ID */
    if (argc == 5) {
        char *endptr = NULL;
        errno = 0;
        family_id = (u32_t)strtoul(argv[4], &endptr, 0);
        if (errno != 0 || *endptr != '\0') {
            fprintf(stderr, "Error: Invalid family ID '%s'\n", argv[4]);
            return EXIT_FAILURE;
        }
    }

    /* Open input binary file */
    fin = fopen(in_path, "rb");
    if (!fin) {
        fprintf(stderr, "Error: Cannot open input file '%s': %s\n", in_path, strerror(errno));
        return EXIT_FAILURE;
    }

    /* Determine input file size */
    if (fseek(fin, 0, SEEK_END) != 0) {
        fprintf(stderr, "Error: Failed to seek input file\n");
        fclose(fin);
        return EXIT_FAILURE;
    }

    file_size = ftell(fin);
    if (file_size <= 0) {
        fprintf(stderr, "Error: Input file is empty or unreadable\n");
        fclose(fin);
        return EXIT_FAILURE;
    }
    rewind(fin);

    /* Open output UF2 file */
    fout = fopen(out_path, "wb");
    if (!fout) {
        fprintf(stderr, "Error: Cannot open output file '%s': %s\n", out_path, strerror(errno));
        fclose(fin);
        return EXIT_FAILURE;
    }

    num_blocks = (u32_t)(((unsigned long)file_size + UF2_PAYLOAD_SIZE - 1UL) / UF2_PAYLOAD_SIZE);
    flags      = (family_id != 0UL) ? UF2_FLAG_FAMILY_ID : 0x00000000UL;

    /* Process and write UF2 blocks */
    for (block_no = 0UL; block_no < num_blocks; block_no++) {
        UF2_Block_t block;
        u8_t raw_sector[512];
        size_t bytes_read;

        memset(&block, 0, sizeof(block));

        /* Pre-fill payload area with 0xFF so partial last block is padded to 256 bytes */
        memset(block.data, FLASH_ERASED_BYTE, UF2_PAYLOAD_SIZE);

        bytes_read = fread(block.data, 1, UF2_PAYLOAD_SIZE, fin);
        if (bytes_read == 0 && ferror(fin)) {
            fprintf(stderr, "Error: Read failure at block %lu\n", block_no);
            fclose(fin);
            fclose(fout);
            return EXIT_FAILURE;
        }

        block.magicStart0 = UF2_MAGIC_START0;
        block.magicStart1 = UF2_MAGIC_START1;
        block.flags       = flags;
        block.targetAddr  = base_addr + (block_no * UF2_PAYLOAD_SIZE);
        block.payloadSize = UF2_PAYLOAD_SIZE; /* Always 256 bytes for Flash write alignment */
        block.blockNo     = block_no;
        block.numBlocks   = num_blocks;
        block.fileSize    = family_id;
        block.magicEnd    = UF2_MAGIC_END;

        serialize_uf2_block(raw_sector, &block);

        if (fwrite(raw_sector, 1, sizeof(raw_sector), fout) != sizeof(raw_sector)) {
            fprintf(stderr, "Error: Write failure at block %lu\n", block_no);
            fclose(fin);
            fclose(fout);
            return EXIT_FAILURE;
        }
    }

    fclose(fin);
    fclose(fout);

    printf("Successfully converted '%s' (%ld bytes, padded to %lu bytes) -> '%s' (%lu UF2 blocks, base 0x%08lX)\n",
           in_path, file_size, num_blocks * UF2_PAYLOAD_SIZE, out_path, num_blocks, base_addr);

    return EXIT_SUCCESS;
}
