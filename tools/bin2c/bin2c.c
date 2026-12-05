#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Reverse bit order within a single byte (MSB <-> LSB) */
static unsigned char reverse_bits(unsigned char b) {
    unsigned char res = 0;
    int i;

    for (i = 0; i < 8; i++) {
        res = (unsigned char)((res << 1) | (b & 1));
        b >>= 1;
    }
    return res;
}

/* Extract filename from a path (handles both '/' and '\' separators) */
static const char *get_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    const char *base = path;

    if (slash != NULL && slash >= base) {
        base = slash + 1;
    }
    if (backslash != NULL && backslash >= base) {
        base = backslash + 1;
    }
    return base;
}

/* Build default output filename by replacing '.' in the filename part with '_' and appending ".h" */
static void make_default_out_filename(const char *filepath, char *dst) {
    const char *basename = get_basename(filepath);
    size_t dir_len = (size_t)(basename - filepath);
    size_t i;

    /* Copy directory prefix unchanged */
    if (dir_len > 0) {
        memcpy(dst, filepath, dir_len);
    }

    /* Copy filename while replacing dots with underscores */
    for (i = 0; basename[i] != '\0'; i++) {
        dst[dir_len + i] = (basename[i] == '.') ? '_' : basename[i];
    }

    /* Append ".h" extension */
    dst[dir_len + i] = '.';
    dst[dir_len + i + 1] = 'h';
    dst[dir_len + i + 2] = '\0';
}

/* Sanitize a string into a valid C identifier */
static void make_c_ident(const char *src, char *dst, size_t dst_size, int to_upper) {
    size_t i = 0;
    size_t j = 0;

    if (dst_size == 0) {
        return;
    }

    /* C identifiers cannot start with a digit; prepend an underscore */
    if (isdigit((unsigned char)src[0])) {
        if (j + 1 < dst_size) {
            dst[j++] = '_';
        }
    }

    while (src[i] != '\0' && j + 1 < dst_size) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '_') {
            dst[j++] = to_upper ? (char)toupper(c) : (char)c;
        } else {
            dst[j++] = '_';
        }
        i++;
    }

    /* Fallback to a single underscore if the resulting identifier is empty */
    if (j == 0 && dst_size > 1) {
        dst[j++] = '_';
    }

    dst[j] = '\0';
}

/* Convert a single binary file into a C header file */
static int process_file(const char *filepath, const char *custom_out, const char *custom_name, int reverse) {
    FILE *in = NULL;
    FILE *out = NULL;
    const char *basename = NULL;
    const char *ident_src = NULL;
    char *out_filename = NULL;
    char *var_name = NULL;
    char *guard_name = NULL;
    size_t out_len = 0;
    size_t ident_len = 0;
    int ch;
    unsigned long count = 0;
    int is_first = 1;

    basename = get_basename(filepath);
    ident_src = (custom_name != NULL) ? custom_name : basename;
    ident_len = strlen(ident_src);

    if (custom_out != NULL) {
        out_len = strlen(custom_out) + 1;
    } else {
        out_len = strlen(filepath) + 3; /* + ".h" + '\0' */
    }

    /* Allocate buffers (+2 for leading underscore and null terminator) */
    out_filename = (char *)malloc(out_len);
    var_name = (char *)malloc(ident_len + 2);
    guard_name = (char *)malloc(ident_len + 12); /* + "_INCLUDED" + '\0' */

    if (out_filename == NULL || var_name == NULL || guard_name == NULL) {
        fprintf(stderr, "Error: Out of memory\n");
        free(out_filename);
        free(var_name);
        free(guard_name);
        return 1;
    }

    if (custom_out != NULL) {
        strcpy(out_filename, custom_out);
    } else {
        make_default_out_filename(filepath, out_filename);
    }

    make_c_ident(ident_src, var_name, ident_len + 2, 0);
    make_c_ident(ident_src, guard_name, ident_len + 2, 1);
    strcat(guard_name, "_INCLUDED");

    in = fopen(filepath, "rb");
    if (in == NULL) {
        fprintf(stderr, "Error: Cannot open input file '%s'\n", filepath);
        free(out_filename);
        free(var_name);
        free(guard_name);
        return 1;
    }

    out = fopen(out_filename, "w");
    if (out == NULL) {
        fprintf(stderr, "Error: Cannot create output file '%s'\n", out_filename);
        fclose(in);
        free(out_filename);
        free(var_name);
        free(guard_name);
        return 1;
    }

    /* Emit file metadata header comment */
    fprintf(out, "/*\n");
    fprintf(out, " * Auto-generated C header file. Do not edit manually.\n");
    fprintf(out, " * Source file: %s\n", basename);
    fprintf(out, " * Flags: %s%s%s\n",
            reverse ? "--reverse" : "none",
            (custom_name != NULL) ? " --name" : "",
            (custom_out != NULL) ? " --output" : "");
    fprintf(out, " */\n\n");

    /* Emit header guard and array declaration */
    fprintf(out, "#ifndef %s\n", guard_name);
    fprintf(out, "#define %s\n\n", guard_name);
    fprintf(out, "#include <stddef.h>\n");
    fprintf(out, "#include <stdint.h>\n\n");
    fprintf(out, "static const uint8_t %s[] = {\n", var_name);

    /* Read input bytes and format up to 32 hex literals per line */
    while ((ch = fgetc(in)) != EOF) {
		enum { COLUMNS = 24 };
        unsigned char byte_val = (unsigned char)ch;

        if (reverse) {
            byte_val = reverse_bits(byte_val);
        }

        if (!is_first) {
            fprintf(out, ",");
            if (count % COLUMNS == 0) {
                fprintf(out, "\n");
            } else {
                fprintf(out, " ");
            }
        }

        if (count % COLUMNS == 0) {
            fprintf(out, "    ");
        }

        fprintf(out, "0x%02X", (unsigned int)byte_val);
        is_first = 0;
        count++;
    }

    /* Zero-length arrays are forbidden in ANSI C; emit a dummy byte if empty */
    if (count == 0) {
        fprintf(out, "    0x00 /* empty file placeholder */");
    }

    fprintf(out, "\n};\n\n");
    fprintf(out, "static const size_t %s_size = sizeof(%s);\n\n", var_name, var_name);
    fprintf(out, "#endif /* %s */\n", guard_name);

    fclose(in);
    fclose(out);

    printf("Generated: %s -> %s (%lu bytes%s)\n",
           out_filename, var_name, count, reverse ? ", bit-reversed" : "");

    free(out_filename);
    free(var_name);
    free(guard_name);
    return 0;
}

static void print_usage(const char *prog_name) {
    fprintf(stderr, "Usage: %s [options] <file1> [file2 ...]\n", prog_name);
    fprintf(stderr, "Options:\n");
    fprintf(stderr, "  --reverse           Reverse bit order in each byte (MSB <-> LSB)\n");
    fprintf(stderr, "  -o, --output <file> Set custom output filename (single input file only)\n");
    fprintf(stderr, "  -n, --name <ident>  Set custom C array and guard identifier\n");
}

int main(int argc, char *argv[]) {
    int i;
    int reverse = 0;
    const char *custom_out = NULL;
    const char *custom_name = NULL;
    int file_count = 0;
    int exit_code = 0;

    /* First pass: parse command-line flags and count input files */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--reverse") == 0) {
            reverse = 1;
        } else if (strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: Option '%s' requires an argument\n", argv[i]);
                return 1;
            }
            custom_out = argv[++i];
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--name") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: Option '%s' requires an argument\n", argv[i]);
                return 1;
            }
            custom_name = argv[++i];
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Error: Unknown option '%s'\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        } else {
            file_count++;
        }
    }

    if (file_count == 0) {
        print_usage(argv[0]);
        return 1;
    }

    /* Prevent overwriting the same output file or redefining identical symbols */
    if (file_count > 1 && (custom_out != NULL || custom_name != NULL)) {
        fprintf(stderr, "Error: Options -o/--output and -n/--name cannot be used with multiple input files\n");
        return 1;
    }

    /* Second pass: process input files */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--reverse") == 0) {
            continue;
        }
        if (strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0 ||
            strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--name") == 0) {
            i++; /* Skip option value */
            continue;
        }
        if (process_file(argv[i], custom_out, custom_name, reverse) != 0) {
            exit_code = 1;
        }
    }

    return exit_code;
}
