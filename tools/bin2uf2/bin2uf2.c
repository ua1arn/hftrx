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
#define MAX_SEGMENTS        64           /* Maximum number of binary segments per UF2 file */

/* C89-compatible fixed-width integer types */
typedef unsigned long  u32_t;
typedef unsigned char  u8_t;

/* Compile-time assertion ensuring u32_t is at least 32 bits wide */
typedef char assert_u32_size[(sizeof(u32_t) >= 4) ? 1 : -1];

/* Descriptor for a single binary segment */
typedef struct {
    const char *path;
    u32_t       base_addr;
    u32_t       file_size;
    u32_t       num_blocks;
} Segment_t;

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
    fprintf(stderr, "Usage: %s <output.uf2> <family_id_hex> <file1.bin> <addr1_hex> [<file2.bin> <addr2_hex> ...]\n", prog_name);
    fprintf(stderr, "Note:  Use 0x0 for family_id_hex to disable Family ID tagging.\n");
    fprintf(stderr, "Example:\n");
    fprintf(stderr, "  %s image.uf2 0x414C4C57 boot.bin 0x00000000 app.bin 0x00010000 rootfs.bin 0x00200000\n", prog_name);
}

/* Query input file size and compute required 256-byte UF2 block count */
static int probe_segment(Segment_t *seg) {
    FILE *fp;
    long sz;

    fp = fopen(seg->path, "rb");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open input file '%s': %s\n", seg->path, strerror(errno));
        return -1;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fprintf(stderr, "Error: Failed to seek input file '%s'\n", seg->path);
        fclose(fp);
        return -1;
    }

    sz = ftell(fp);
    fclose(fp);

    if (sz <= 0) {
        fprintf(stderr, "Error: Input file '%s' is empty or unreadable\n", seg->path);
        return -1;
    }

    seg->file_size  = (u32_t)sz;
    seg->num_blocks = (seg->file_size + UF2_PAYLOAD_SIZE - 1UL) / UF2_PAYLOAD_SIZE;
    return 0;
}

int main(int argc, char *argv[]) {
    const char *out_path;
    u32_t family_id;
    Segment_t segments[MAX_SEGMENTS];
    int num_segments;
    u32_t total_blocks;
    int i;
    FILE *fout;
    u32_t flags;
    u32_t global_block_no;

    /* Requires at least: prog <out.uf2> <family_id> <file1> <addr1> (5 args) and pairs thereafter */
    if (argc < 5 || ((argc - 3) % 2) != 0) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    out_path     = argv[1];
    num_segments = (argc - 3) / 2;

    if (num_segments > MAX_SEGMENTS) {
        fprintf(stderr, "Error: Too many segments (%d). Maximum allowed is %d\n", num_segments, MAX_SEGMENTS);
        return EXIT_FAILURE;
    }

    /* Parse Family ID */
    {
        char *endptr = NULL;
        errno = 0;
        family_id = (u32_t)strtoul(argv[2], &endptr, 0);
        if (errno != 0 || *endptr != '\0') {
            fprintf(stderr, "Error: Invalid family ID '%s'\n", argv[2]);
            return EXIT_FAILURE;
        }
    }

    /* Pass 1: Parse segment arguments, probe file sizes, and sum total UF2 blocks */
    total_blocks = 0UL;
    for (i = 0; i < num_segments; i++) {
        int arg_idx = 3 + (i * 2);
        char *endptr = NULL;

        segments[i].path = argv[arg_idx];

        errno = 0;
        segments[i].base_addr = (u32_t)strtoul(argv[arg_idx + 1], &endptr, 0);
        if (errno != 0 || *endptr != '\0') {
            fprintf(stderr, "Error: Invalid address '%s' for file '%s'\n",
                    argv[arg_idx + 1], segments[i].path);
            return EXIT_FAILURE;
        }

        if (probe_segment(&segments[i]) != 0) {
            return EXIT_FAILURE;
        }

        total_blocks += segments[i].num_blocks;
    }

    /* Check for overlapping Flash address ranges between segments */
    for (i = 0; i < num_segments; i++) {
        int j;
        u32_t start_a = segments[i].base_addr;
        u32_t end_a   = start_a + (segments[i].num_blocks * UF2_PAYLOAD_SIZE);

        for (j = i + 1; j < num_segments; j++) {
            u32_t start_b = segments[j].base_addr;
            u32_t end_b   = start_b + (segments[j].num_blocks * UF2_PAYLOAD_SIZE);

            if (start_a < end_b && start_b < end_a) {
                fprintf(stderr, "Error: Address overlap between '%s' [0x%08lX..0x%08lX] and '%s' [0x%08lX..0x%08lX]\n",
                        segments[i].path, start_a, end_a - 1UL,
                        segments[j].path, start_b, end_b - 1UL);
                return EXIT_FAILURE;
            }
        }
    }

    /* Open output UF2 file */
    fout = fopen(out_path, "wb");
    if (!fout) {
        fprintf(stderr, "Error: Cannot open output file '%s': %s\n", out_path, strerror(errno));
        return EXIT_FAILURE;
    }

    flags = (family_id != 0UL) ? UF2_FLAG_FAMILY_ID : 0x00000000UL;
    global_block_no = 0UL;

    /* Pass 2: Read each segment and emit sequential UF2 blocks */
    for (i = 0; i < num_segments; i++) {
        FILE *fin;
        u32_t seg_blk;

        fin = fopen(segments[i].path, "rb");
        if (!fin) {
            fprintf(stderr, "Error: Cannot reopen input file '%s': %s\n",
                    segments[i].path, strerror(errno));
            fclose(fout);
            return EXIT_FAILURE;
        }

        for (seg_blk = 0UL; seg_blk < segments[i].num_blocks; seg_blk++) {
            UF2_Block_t block;
            u8_t raw_sector[512];
            size_t bytes_read;

            memset(&block, 0, sizeof(block));
            memset(block.data, FLASH_ERASED_BYTE, UF2_PAYLOAD_SIZE);

            bytes_read = fread(block.data, 1, UF2_PAYLOAD_SIZE, fin);
            if (bytes_read == 0 && ferror(fin)) {
                fprintf(stderr, "Error: Read failure in '%s' at block %lu\n",
                        segments[i].path, seg_blk);
                fclose(fin);
                fclose(fout);
                return EXIT_FAILURE;
            }

            block.magicStart0 = UF2_MAGIC_START0;
            block.magicStart1 = UF2_MAGIC_START1;
            block.flags       = flags;
            block.targetAddr  = segments[i].base_addr + (seg_blk * UF2_PAYLOAD_SIZE);
            block.payloadSize = UF2_PAYLOAD_SIZE;
            block.blockNo     = global_block_no;
            block.numBlocks   = total_blocks;
            block.fileSize    = family_id;
            block.magicEnd    = UF2_MAGIC_END;

            serialize_uf2_block(raw_sector, &block);

            if (fwrite(raw_sector, 1, sizeof(raw_sector), fout) != sizeof(raw_sector)) {
                fprintf(stderr, "Error: Write failure at global block %lu\n", global_block_no);
                fclose(fin);
                fclose(fout);
                return EXIT_FAILURE;
            }

            global_block_no++;
        }

        fclose(fin);
        printf("  [Segment %d] %-24s -> addr 0x%08lX, size %lu bytes (%lu blocks)\n",
               i + 1, segments[i].path, segments[i].base_addr,
               segments[i].file_size, segments[i].num_blocks);
    }

    fclose(fout);

    printf("Successfully created '%s': %d segment(s), %lu total UF2 blocks (%lu bytes)\n",
           out_path, num_segments, total_blocks, total_blocks * 512UL);

    return EXIT_SUCCESS;
}
