/*
 * musb_mtp_ops_fatfs.c
 * FatFs (ff.h) filesystem backend implementing musb_mtp_ops_t
 */

#include "hardware.h"

#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP && 0

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "src/fatfs/ff.h"
#include "musb_mtp.h"

#ifndef MTP_FATFS_ROOT
#define MTP_FATFS_ROOT          "0:"
#endif

#ifndef MTP_FATFS_MAX_OBJECTS
#define MTP_FATFS_MAX_OBJECTS   100U
#endif

#ifndef MTP_FATFS_PATH_MAX
#define MTP_FATFS_PATH_MAX      256U
#endif

#ifndef MTP_FATFS_NAME_MAX
#define MTP_FATFS_NAME_MAX      128U
#endif

#define MTP_FATFS_READ_CHUNK    512U

typedef struct {
    uint8_t  in_use;
    uint8_t  scanned;
    uint32_t handle;
    uint32_t parent_handle;
    uint16_t format;
    uint64_t size;
    char     path[MTP_FATFS_PATH_MAX];
    char     name[MTP_FATFS_NAME_MAX];
} mtp_ff_entry_t;

static mtp_ff_entry_t g_entries[MTP_FATFS_MAX_OBJECTS];
static uint32_t g_next_handle = 1U;
static uint32_t g_last_created_handle = 0U;

static FIL g_rd_file;
static uint32_t g_rd_handle = 0U;
static uint8_t g_rd_open = 0U;

static FIL g_wr_file;
static int32_t g_wr_slot = -1;
static uint8_t g_wr_open = 0U;

static char ascii_lower(char c)
{
    if (c >= 'A' && c <= 'Z')
    {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

static uint8_t ext_eq_ci(const char *ext, const char *ref)
{
    uint32_t i = 0U;

    while (ext[i] != '\0' && ref[i] != '\0')
    {
        if (ascii_lower(ext[i]) != ascii_lower(ref[i]))
        {
            return 0U;
        }
        i++;
    }
    return (ext[i] == '\0' && ref[i] == '\0') ? 1U : 0U;
}

static uint16_t detect_format_by_name(const char *name, uint8_t is_dir)
{
    const char *dot;

    if (is_dir != 0U)
    {
        return MTP_OBJ_FORMAT_ASSOCIATION;
    }
    dot = strrchr(name, '.');
    if (dot == NULL || dot[1] == '\0')
    {
        return MTP_OBJ_FORMAT_UNDEFINED;
    }
    dot++;
    if (ext_eq_ci(dot, "txt") || ext_eq_ci(dot, "log") || ext_eq_ci(dot, "ini") || ext_eq_ci(dot, "cfg"))
    {
        return MTP_OBJ_FORMAT_TEXT;
    }
    if (ext_eq_ci(dot, "wav"))
    {
        return MTP_OBJ_FORMAT_WAV;
    }
    if (ext_eq_ci(dot, "mp3"))
    {
        return MTP_OBJ_FORMAT_MP3;
    }
    if (ext_eq_ci(dot, "jpg") || ext_eq_ci(dot, "jpeg"))
    {
        return MTP_OBJ_FORMAT_EXIF_JPEG;
    }
    if (ext_eq_ci(dot, "bmp"))
    {
        return MTP_OBJ_FORMAT_BMP;
    }
    if (ext_eq_ci(dot, "png"))
    {
        return MTP_OBJ_FORMAT_PNG;
    }
    return MTP_OBJ_FORMAT_UNDEFINED;
}

static uint32_t utf8_next_cp(const uint8_t *s, uint32_t *pos)
{
    const uint8_t b0 = s[*pos];

    if (b0 < 0x80U)
    {
        (*pos)++;
        return (uint32_t)b0;
    }
    if ((b0 & 0xE0U) == 0xC0U && (s[*pos + 1U] & 0xC0U) == 0x80U)
    {
        const uint32_t cp = (((uint32_t)(b0 & 0x1FU)) << 6) |
                            ((uint32_t)(s[*pos + 1U] & 0x3FU));
        *pos += 2U;
        return cp;
    }
    if ((b0 & 0xF0U) == 0xE0U &&
        (s[*pos + 1U] & 0xC0U) == 0x80U &&
        (s[*pos + 2U] & 0xC0U) == 0x80U)
    {
        const uint32_t cp = (((uint32_t)(b0 & 0x0FU)) << 12) |
                            (((uint32_t)(s[*pos + 1U] & 0x3FU)) << 6) |
                            ((uint32_t)(s[*pos + 2U] & 0x3FU));
        *pos += 3U;
        return cp;
    }
    (*pos)++;
    return (uint32_t)'_';
}

static uint8_t utf8_to_utf16_len(const char *src)
{
    uint32_t pos = 0U;
    uint32_t units = 0U;

    while (src[pos] != '\0' && units < 254U)
    {
        (void)utf8_next_cp((const uint8_t *)src, &pos);
        units++;
    }
    return (uint8_t)(units + 1U); /* include trailing 0x0000 */
}

static void utf8_to_utf16_buf(const char *src, uint8_t max_units, uint16_t *dst)
{
    uint32_t pos = 0U;
    uint8_t out = 0U;

    if (dst == NULL || max_units == 0U)
    {
        return;
    }
    while (src[pos] != '\0' && (uint32_t)(out + 1U) < (uint32_t)max_units)
    {
        const uint32_t cp = utf8_next_cp((const uint8_t *)src, &pos);
        dst[out++] = (cp <= 0xFFFFU) ? (uint16_t)cp : (uint16_t)'_';
    }
    dst[out] = 0U;
}

static void utf16_to_utf8(const uint16_t *src, uint8_t src_units, char *dst, uint32_t dst_cap)
{
    uint32_t out = 0U;
    uint8_t i;

    if (dst == NULL || dst_cap == 0U)
    {
        return;
    }
    for (i = 0U; i < src_units && src[i] != 0U; i++)
    {
        const uint16_t ch = src[i];

        if (ch < 0x80U)
        {
            if (out + 1U >= dst_cap)
            {
                break;
            }
            dst[out++] = (char)ch;
        }
        else if (ch < 0x800U)
        {
            if (out + 2U >= dst_cap)
            {
                break;
            }
            dst[out++] = (char)(0xC0U | (ch >> 6));
            dst[out++] = (char)(0x80U | (ch & 0x3FU));
        }
        else
        {
            if (out + 3U >= dst_cap)
            {
                break;
            }
            dst[out++] = (char)(0xE0U | (ch >> 12));
            dst[out++] = (char)(0x80U | ((ch >> 6) & 0x3FU));
            dst[out++] = (char)(0x80U | (ch & 0x3FU));
        }
    }
    dst[out] = '\0';
}

static uint8_t join_path(char *out, uint32_t cap, const char *parent, const char *name)
{
    const uint32_t plen = (uint32_t)strlen(parent);
    const uint32_t nlen = (uint32_t)strlen(name);
    const uint8_t need_slash = (plen > 0U && parent[plen - 1U] != '/' && parent[plen - 1U] != ':') ? 1U : 0U;

    if (plen + need_slash + nlen + 1U > cap)
    {
        return 0U;
    }
    memcpy(out, parent, plen);
    if (need_slash != 0U)
    {
        out[plen] = '/';
    }
    memcpy(out + plen + need_slash, name, nlen + 1U);
    return 1U;
}

static int32_t find_slot_by_handle(uint32_t handle)
{
    uint32_t i;

    for (i = 0U; i < MTP_FATFS_MAX_OBJECTS; i++)
    {
        if (g_entries[i].in_use != 0U && g_entries[i].handle == handle)
        {
            return (int32_t)i;
        }
    }
    return -1;
}

static int32_t find_slot_by_path(const char *path)
{
    uint32_t i;

    for (i = 0U; i < MTP_FATFS_MAX_OBJECTS; i++)
    {
        if (g_entries[i].in_use != 0U && strcmp(g_entries[i].path, path) == 0)
        {
            return (int32_t)i;
        }
    }
    return -1;
}

static int32_t find_free_slot(void)
{
    uint32_t i;

    for (i = 0U; i < MTP_FATFS_MAX_OBJECTS; i++)
    {
        if (g_entries[i].in_use == 0U)
        {
            return (int32_t)i;
        }
    }
    return -1;
}

static void close_read_file(void)
{
    if (g_rd_open != 0U)
    {
        (void)f_close(&g_rd_file);
        g_rd_open = 0U;
        g_rd_handle = 0U;
    }
}

static void close_write_file(void)
{
    if (g_wr_open != 0U)
    {
        (void)f_close(&g_wr_file);
        g_wr_open = 0U;
    }
    g_wr_slot = -1;
}

static void scan_directory(uint32_t parent_handle)
{
    DIR dir;
    FILINFO fno;
    const char *dir_path = MTP_FATFS_ROOT;
    int32_t parent_slot = -1;

    if (parent_handle != 0U && parent_handle != 0xFFFFFFFFU)
    {
        parent_slot = find_slot_by_handle(parent_handle);
        if (parent_slot < 0 || g_entries[parent_slot].format != MTP_OBJ_FORMAT_ASSOCIATION)
        {
            return;
        }
        if (g_entries[parent_slot].scanned != 0U)
        {
            return;
        }
        dir_path = g_entries[parent_slot].path;
    }

    if (f_opendir(&dir, dir_path) != FR_OK)
    {
        return;
    }

    for (;;)
    {
        char full_path[MTP_FATFS_PATH_MAX];
        int32_t slot;
        uint8_t is_dir;
        uint32_t nlen;

        if (f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == '\0')
        {
            break;
        }
        if (strcmp(fno.fname, ".") == 0 || strcmp(fno.fname, "..") == 0)
        {
            continue;
        }
        if (join_path(full_path, MTP_FATFS_PATH_MAX, dir_path, fno.fname) == 0U)
        {
            continue;
        }

        is_dir = ((fno.fattrib & AM_DIR) != 0U) ? 1U : 0U;
        slot = find_slot_by_path(full_path);
        if (slot < 0)
        {
            slot = find_free_slot();
            if (slot < 0)
            {
                break;
            }
            memset(&g_entries[slot], 0, sizeof(g_entries[slot]));
            g_entries[slot].in_use = 1U;
            g_entries[slot].handle = g_next_handle++;
            memcpy(g_entries[slot].path, full_path, strlen(full_path) + 1U);
        }

        g_entries[slot].parent_handle = (parent_handle == 0xFFFFFFFFU) ? 0U : parent_handle;
        g_entries[slot].format = detect_format_by_name(fno.fname, is_dir);
        g_entries[slot].size = (is_dir != 0U) ? 0ULL : (uint64_t)fno.fsize;

        nlen = (uint32_t)strlen(fno.fname);
        if (nlen >= MTP_FATFS_NAME_MAX)
        {
            nlen = MTP_FATFS_NAME_MAX - 1U;
        }
        memcpy(g_entries[slot].name, fno.fname, nlen);
        g_entries[slot].name[nlen] = '\0';
    }

    (void)f_closedir(&dir);
    if (parent_slot >= 0)
    {
        g_entries[parent_slot].scanned = 1U;
    }
}

static uint8_t ff_init(void)
{
    close_read_file();
    close_write_file();
    memset(g_entries, 0, sizeof(g_entries));
    g_next_handle = 1U;
    g_last_created_handle = 0U;
    scan_directory(0U);
    return 0U;
}

static uint8_t ff_deinit(void)
{
    close_read_file();
    close_write_file();
    return 0U;
}

static uint32_t ff_read_data(uint32_t handle, uint8_t *buff, MTP_DataLengthTypeDef *data_length)
{
    const int32_t slot = find_slot_by_handle(handle);
    UINT br = 0U;

    if (slot < 0 || buff == NULL || data_length == NULL ||
        g_entries[slot].format == MTP_OBJ_FORMAT_ASSOCIATION)
    {
        if (data_length != NULL)
        {
            data_length->readbytes = 0U;
        }
        return 0U;
    }

    if (g_rd_open == 0U || g_rd_handle != handle)
    {
        close_read_file();
        if (f_open(&g_rd_file, g_entries[slot].path, FA_READ) != FR_OK)
        {
            data_length->readbytes = 0U;
            return 0U;
        }
        g_rd_open = 1U;
        g_rd_handle = handle;
    }

    if (f_tell(&g_rd_file) != (FSIZE_t)data_length->temp_length)
    {
        if (f_lseek(&g_rd_file, (FSIZE_t)data_length->temp_length) != FR_OK)
        {
            close_read_file();
            data_length->readbytes = 0U;
            return 0U;
        }
    }

    if (f_read(&g_rd_file, buff, MTP_FATFS_READ_CHUNK, &br) != FR_OK)
    {
        close_read_file();
        data_length->readbytes = 0U;
        return 0U;
    }

    data_length->readbytes = (uint32_t)br;
    if (br == 0U || (uint64_t)data_length->temp_length + (uint64_t)br >= g_entries[slot].size)
    {
        close_read_file();
    }
    return (uint32_t)br;
}

static uint16_t ff_create_new_object(const MTP_ObjectInfoTypeDef *info, uint32_t parent_handle)
{
    const uint32_t norm_parent = (parent_handle == 0xFFFFFFFFU) ? 0U : parent_handle;
    const char *parent_path = MTP_FATFS_ROOT;
    char utf8_name[MTP_FATFS_NAME_MAX];
    char full_path[MTP_FATFS_PATH_MAX];
    int32_t slot;
    FRESULT fr;

    if (info == NULL)
    {
        return MTP_RESPONSE_NO_VALID_OBJECT_INFO;
    }

    if (norm_parent != 0U)
    {
        const int32_t pslot = find_slot_by_handle(norm_parent);
        if (pslot < 0 || g_entries[pslot].format != MTP_OBJ_FORMAT_ASSOCIATION)
        {
            return MTP_RESPONSE_INVALID_PARENT_OBJECT;
        }
        parent_path = g_entries[pslot].path;
    }

    utf16_to_utf8(info->Filename, info->Filename_len, utf8_name, sizeof(utf8_name));
    if (utf8_name[0] == '\0')
    {
        memcpy(utf8_name, "OBJECT.BIN", sizeof("OBJECT.BIN"));
    }
    if (join_path(full_path, sizeof(full_path), parent_path, utf8_name) == 0U)
    {
        return MTP_RESPONSE_INVALID_PARAMETER;
    }

    close_write_file();
    slot = find_slot_by_path(full_path);
    if (slot < 0)
    {
        slot = find_free_slot();
        if (slot < 0)
        {
            return MTP_RESPONSE_STORE_FULL;
        }
    }

    if (info->ObjectFormat == MTP_OBJ_FORMAT_ASSOCIATION)
    {
        fr = f_mkdir(full_path);
        if (fr != FR_OK && fr != FR_EXIST)
        {
            return MTP_RESPONSE_ACCESS_DENIED;
        }
    }
    else
    {
        fr = f_open(&g_wr_file, full_path, FA_WRITE | FA_CREATE_ALWAYS);
        if (fr != FR_OK)
        {
            return (fr == FR_DENIED) ? MTP_RESPONSE_STORE_FULL : MTP_RESPONSE_ACCESS_DENIED;
        }
        g_wr_open = 1U;
        g_wr_slot = slot;
    }

    memset(&g_entries[slot], 0, sizeof(g_entries[slot]));
    g_entries[slot].in_use = 1U;
    g_entries[slot].handle = g_next_handle++;
    g_entries[slot].parent_handle = norm_parent;
    g_entries[slot].format = info->ObjectFormat;
    g_entries[slot].size = 0ULL;
    memcpy(g_entries[slot].path, full_path, strlen(full_path) + 1U);
    memcpy(g_entries[slot].name, utf8_name, strlen(utf8_name) + 1U);

    g_last_created_handle = g_entries[slot].handle;
    return MTP_RESPONSE_OK;
}

static uint32_t ff_get_idx(uint32_t parent_handle, uint32_t *obj_handles, uint32_t max_handles)
{
    uint32_t count = 0U;
    uint32_t i;

    scan_directory(parent_handle);

    for (i = 0U; i < MTP_FATFS_MAX_OBJECTS; i++)
    {
        if (g_entries[i].in_use == 0U)
        {
            continue;
        }
        if (parent_handle == 0U ||
            (parent_handle == 0xFFFFFFFFU && g_entries[i].parent_handle == 0U) ||
            g_entries[i].parent_handle == parent_handle)
        {
            if (obj_handles != NULL && count < max_handles)
            {
                obj_handles[count] = g_entries[i].handle;
            }
            count++;
        }
    }
    return count;
}

static uint32_t ff_get_parent_object(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? g_entries[slot].parent_handle : 0U;
}

static uint16_t ff_get_object_format(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? g_entries[slot].format : MTP_OBJ_FORMAT_UNDEFINED;
}

static uint8_t ff_get_object_name_len(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? utf8_to_utf16_len(g_entries[slot].name) : 0U;
}

static void ff_get_object_name(uint32_t handle, uint8_t obj_len, uint16_t *buf)
{
    const int32_t slot = find_slot_by_handle(handle);

    if (slot < 0)
    {
        return;
    }
    utf8_to_utf16_buf(g_entries[slot].name, obj_len, buf);
}

static uint64_t ff_get_object_size(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? g_entries[slot].size : 0ULL;
}

static uint64_t ff_get_max_capability(void)
{
    FATFS *fs = NULL;
    DWORD free_clust = 0U;

    if (f_getfree(MTP_FATFS_ROOT, &free_clust, &fs) != FR_OK || fs == NULL)
    {
        return 0ULL;
    }
    if (fs->n_fatent <= 2U)
    {
        return 0ULL;
    }
    return (uint64_t)(fs->n_fatent - 2U) * (uint64_t)fs->csize * 512ULL;
}

static uint64_t ff_get_free_space_in_bytes(void)
{
    FATFS *fs = NULL;
    DWORD free_clust = 0U;

    if (f_getfree(MTP_FATFS_ROOT, &free_clust, &fs) != FR_OK || fs == NULL)
    {
        return 0ULL;
    }
    return (uint64_t)free_clust * (uint64_t)fs->csize * 512ULL;
}

static uint32_t ff_get_new_index(uint16_t objformat)
{
    (void)objformat;
    return g_last_created_handle;
}

static void ff_write_data(uint32_t len, const uint8_t *buff)
{
    UINT bw = 0U;

    if (g_wr_open == 0U || g_wr_slot < 0 || g_wr_slot >= (int32_t)MTP_FATFS_MAX_OBJECTS)
    {
        return;
    }
    if (len == 0U || buff == NULL)
    {
        g_entries[g_wr_slot].size = (uint64_t)f_size(&g_wr_file);
        close_write_file();
        return;
    }
    if (f_write(&g_wr_file, buff, (UINT)len, &bw) == FR_OK)
    {
        g_entries[g_wr_slot].size += (uint64_t)bw;
    }
}

static uint16_t ff_delete_object(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);
    FRESULT fr;

    if (slot < 0)
    {
        return MTP_RESPONSE_INVALID_OBJECT_HANDLE;
    }
    if (g_rd_open != 0U && g_rd_handle == handle)
    {
        close_read_file();
    }
    if (g_wr_open != 0U && g_wr_slot == slot)
    {
        close_write_file();
    }

    fr = f_unlink(g_entries[slot].path);
    if (fr != FR_OK)
    {
        return (fr == FR_DENIED) ? MTP_RESPONSE_ACCESS_DENIED : MTP_RESPONSE_GENERAL_ERROR;
    }
    memset(&g_entries[slot], 0, sizeof(g_entries[slot]));
    return MTP_RESPONSE_OK;
}

static void ff_cancel(uint32_t phase)
{
    close_read_file();
    if (phase == 1U && g_wr_slot >= 0 && g_wr_slot < (int32_t)MTP_FATFS_MAX_OBJECTS)
    {
        char remove_path[MTP_FATFS_PATH_MAX];
        const int32_t slot = g_wr_slot;

        memcpy(remove_path, g_entries[slot].path, sizeof(remove_path));
        close_write_file();
        (void)f_unlink(remove_path);
        memset(&g_entries[slot], 0, sizeof(g_entries[slot]));
        return;
    }
    close_write_file();
}

const musb_mtp_ops_t g_mtp_fatfs_ops = {
    .Init                = ff_init,
    .DeInit              = ff_deinit,
    .ReadData            = ff_read_data,
    .Create_NewObject    = ff_create_new_object,
    .GetIdx              = ff_get_idx,
    .GetParentObject     = ff_get_parent_object,
    .GetObjectFormat     = ff_get_object_format,
    .GetObjectName_len   = ff_get_object_name_len,
    .GetObjectName       = ff_get_object_name,
    .GetObjectSize       = ff_get_object_size,
    .GetMaxCapability    = ff_get_max_capability,
    .GetFreeSpaceInBytes = ff_get_free_space_in_bytes,
    .GetNewIndex         = ff_get_new_index,
    .WriteData           = ff_write_data,
    .DeleteObject        = ff_delete_object,
    .Cancel              = ff_cancel
};

#endif /* (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP */
