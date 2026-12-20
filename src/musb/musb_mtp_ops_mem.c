/*
 * musb_mtp_ops_mem.c
 * In-memory virtual filesystem backend implementing musb_mtp_ops_t
 */

#include "hardware.h"

#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP && 1

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "musb_mtp.h"

#define MTP_MEM_MAX_OBJECTS     16U
#define MTP_MEM_MAX_FILE_SIZE   (64U * 1024U)
#define MTP_MEM_READ_CHUNK      512U
#define MTP_MEM_NAME_MAX        64U

typedef struct {
    uint8_t  in_use;
    uint32_t handle;
    uint32_t parent_handle;
    uint16_t format;
    uint8_t  name_len; /* UTF-16LE code units including trailing 0x0000 */
    uint16_t name[MTP_MEM_NAME_MAX];
    uint32_t size;
    uint8_t  data[MTP_MEM_MAX_FILE_SIZE];
} mtp_mem_obj_t;

static mtp_mem_obj_t g_objs[MTP_MEM_MAX_OBJECTS];
static uint32_t g_next_handle = 1U;
static int32_t g_active_write_slot = -1;
static uint32_t g_last_created_handle = 0U;

static void ascii_to_utf16(const char *src, uint16_t *dst, uint8_t max_units, uint8_t *out_len)
{
    uint8_t idx = 0U;

    while (src[idx] != '\0' && (uint32_t)(idx + 1U) < (uint32_t)max_units)
    {
        dst[idx] = (uint16_t)(uint8_t)src[idx];
        idx++;
    }
    dst[idx] = 0U;
    *out_len = (uint8_t)(idx + 1U);
}

static int32_t find_slot_by_handle(uint32_t handle)
{
    uint32_t i;

    for (i = 0U; i < MTP_MEM_MAX_OBJECTS; i++)
    {
        if (g_objs[i].in_use != 0U && g_objs[i].handle == handle)
        {
            return (int32_t)i;
        }
    }
    return -1;
}

static int32_t find_free_slot(void)
{
    uint32_t i;

    for (i = 0U; i < MTP_MEM_MAX_OBJECTS; i++)
    {
        if (g_objs[i].in_use == 0U)
        {
            return (int32_t)i;
        }
    }
    return -1;
}

static void seed_default_files(void)
{
    static const char k_readme[] =
        "MTP virtual storage is active.\r\n"
        "Copy files here to test SendObjectInfo / SendObject.\r\n";
    int32_t slot = find_free_slot();

    if (slot >= 0)
    {
        mtp_mem_obj_t * const obj = &g_objs[slot];
        const uint32_t text_len = (uint32_t)(sizeof(k_readme) - 1U);

        memset(obj, 0, sizeof(*obj));
        obj->in_use = 1U;
        obj->handle = g_next_handle++;
        obj->parent_handle = 0U;
        obj->format = MTP_OBJ_FORMAT_TEXT;
        ascii_to_utf16("README.TXT", obj->name, MTP_MEM_NAME_MAX, &obj->name_len);
        obj->size = text_len;
        memcpy(obj->data, k_readme, text_len);
    }
}

static uint8_t mem_init(void)
{
    uint32_t i;
    uint8_t any_used = 0U;

    for (i = 0U; i < MTP_MEM_MAX_OBJECTS; i++)
    {
        if (g_objs[i].in_use != 0U)
        {
            any_used = 1U;
            break;
        }
    }
    if (any_used == 0U)
    {
        g_next_handle = 1U;
        seed_default_files();
    }
    g_active_write_slot = -1;
    return 0U;
}

static uint8_t mem_deinit(void)
{
    g_active_write_slot = -1;
    return 0U;
}

static uint32_t mem_read_data(uint32_t handle, uint8_t *buff, MTP_DataLengthTypeDef *data_length)
{
    const int32_t slot = find_slot_by_handle(handle);
    uint32_t remaining;
    uint32_t to_copy;

    if (slot < 0 || buff == NULL || data_length == NULL)
    {
        if (data_length != NULL)
        {
            data_length->readbytes = 0U;
        }
        return 0U;
    }

    if (data_length->temp_length >= g_objs[slot].size)
    {
        data_length->readbytes = 0U;
        return 0U;
    }

    remaining = g_objs[slot].size - data_length->temp_length;
    to_copy = (remaining > MTP_MEM_READ_CHUNK) ? MTP_MEM_READ_CHUNK : remaining;
    memcpy(buff, g_objs[slot].data + data_length->temp_length, to_copy);
    data_length->readbytes = to_copy;
    return to_copy;
}

static uint16_t mem_create_new_object(const MTP_ObjectInfoTypeDef *info, uint32_t parent_handle)
{
    int32_t slot;
    mtp_mem_obj_t *obj;
    uint8_t copy_units;

    if (info == NULL)
    {
        return MTP_RESPONSE_NO_VALID_OBJECT_INFO;
    }
    if (info->ObjectCompressedSize > MTP_MEM_MAX_FILE_SIZE)
    {
        return MTP_RESPONSE_STORE_FULL;
    }

    slot = find_free_slot();
    if (slot < 0)
    {
        return MTP_RESPONSE_STORE_FULL;
    }

    obj = &g_objs[slot];
    memset(obj, 0, sizeof(*obj));
    obj->in_use = 1U;
    obj->handle = g_next_handle++;
    obj->parent_handle = (parent_handle == 0xFFFFFFFFU) ? 0U : parent_handle;
    obj->format = info->ObjectFormat;

    copy_units = info->Filename_len;
    if (copy_units > MTP_MEM_NAME_MAX)
    {
        copy_units = MTP_MEM_NAME_MAX;
    }
    if (copy_units > 0U)
    {
        memcpy(obj->name, info->Filename, (uint32_t)copy_units * sizeof(uint16_t));
        obj->name[copy_units - 1U] = 0U;
        obj->name_len = copy_units;
    }
    else
    {
        ascii_to_utf16("OBJECT.BIN", obj->name, MTP_MEM_NAME_MAX, &obj->name_len);
    }

    obj->size = 0U;
    g_last_created_handle = obj->handle;
    g_active_write_slot = (info->ObjectFormat == MTP_OBJ_FORMAT_ASSOCIATION) ? -1 : slot;
    return MTP_RESPONSE_OK;
}

static uint32_t mem_get_idx(uint32_t parent_handle, uint32_t *obj_handles, uint32_t max_handles)
{
    uint32_t count = 0U;
    uint32_t i;

    for (i = 0U; i < MTP_MEM_MAX_OBJECTS; i++)
    {
        if (g_objs[i].in_use == 0U)
        {
            continue;
        }
        /* MTP uses 0x00000000 for all objects and 0xFFFFFFFF for root association */
        if (parent_handle == 0U ||
            (parent_handle == 0xFFFFFFFFU && g_objs[i].parent_handle == 0U) ||
            g_objs[i].parent_handle == parent_handle)
        {
            if (obj_handles != NULL && count < max_handles)
            {
                obj_handles[count] = g_objs[i].handle;
            }
            count++;
        }
    }
    return count;
}

static uint32_t mem_get_parent_object(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? g_objs[slot].parent_handle : 0U;
}

static uint16_t mem_get_object_format(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? g_objs[slot].format : MTP_OBJ_FORMAT_UNDEFINED;
}

static uint8_t mem_get_object_name_len(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? g_objs[slot].name_len : 0U;
}

static void mem_get_object_name(uint32_t handle, uint8_t obj_len, uint16_t *buf)
{
    const int32_t slot = find_slot_by_handle(handle);
    uint8_t n;

    if (slot < 0 || buf == NULL || obj_len == 0U)
    {
        return;
    }
    n = (obj_len < g_objs[slot].name_len) ? obj_len : g_objs[slot].name_len;
    memcpy(buf, g_objs[slot].name, (uint32_t)n * sizeof(uint16_t));
}

static uint64_t mem_get_object_size(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);

    return (slot >= 0) ? (uint64_t)g_objs[slot].size : 0ULL;
}

static uint64_t mem_get_max_capability(void)
{
    return (uint64_t)MTP_MEM_MAX_OBJECTS * (uint64_t)MTP_MEM_MAX_FILE_SIZE;
}

static uint64_t mem_get_free_space_in_bytes(void)
{
    uint64_t free_bytes = 0ULL;
    uint32_t i;

    for (i = 0U; i < MTP_MEM_MAX_OBJECTS; i++)
    {
        if (g_objs[i].in_use == 0U)
        {
            free_bytes += (uint64_t)MTP_MEM_MAX_FILE_SIZE;
        }
        else if (g_objs[i].size < MTP_MEM_MAX_FILE_SIZE)
        {
            free_bytes += (uint64_t)(MTP_MEM_MAX_FILE_SIZE - g_objs[i].size);
        }
    }
    return free_bytes;
}

static uint32_t mem_get_new_index(uint16_t objformat)
{
    (void)objformat;
    return g_last_created_handle;
}

static void mem_write_data(uint32_t len, const uint8_t *buff)
{
    mtp_mem_obj_t *obj;
    uint32_t space;
    uint32_t take;

    if (g_active_write_slot < 0 || g_active_write_slot >= (int32_t)MTP_MEM_MAX_OBJECTS)
    {
        return;
    }
    if (len == 0U || buff == NULL)
    {
        g_active_write_slot = -1;
        return;
    }

    obj = &g_objs[g_active_write_slot];
    if (obj->size >= MTP_MEM_MAX_FILE_SIZE)
    {
        return;
    }
    space = MTP_MEM_MAX_FILE_SIZE - obj->size;
    take = (len > space) ? space : len;
    memcpy(obj->data + obj->size, buff, take);
    obj->size += take;
}

static uint16_t mem_delete_object(uint32_t handle)
{
    const int32_t slot = find_slot_by_handle(handle);
    uint32_t i;

    if (slot < 0)
    {
        return MTP_RESPONSE_INVALID_OBJECT_HANDLE;
    }
    if (g_objs[slot].format == MTP_OBJ_FORMAT_ASSOCIATION)
    {
        for (i = 0U; i < MTP_MEM_MAX_OBJECTS; i++)
        {
            if (g_objs[i].in_use != 0U && g_objs[i].parent_handle == handle)
            {
                return MTP_RESPONSE_ACCESS_DENIED;
            }
        }
    }
    if (g_active_write_slot == slot)
    {
        g_active_write_slot = -1;
    }
    memset(&g_objs[slot], 0, sizeof(g_objs[slot]));
    return MTP_RESPONSE_OK;
}

static void mem_cancel(uint32_t phase)
{
    if (phase == 1U &&
        g_active_write_slot >= 0 &&
        g_active_write_slot < (int32_t)MTP_MEM_MAX_OBJECTS)
    {
        memset(&g_objs[g_active_write_slot], 0, sizeof(g_objs[g_active_write_slot]));
    }
    g_active_write_slot = -1;
}

const musb_mtp_ops_t g_mtp_mem_ops = {
    .Init                = mem_init,
    .DeInit              = mem_deinit,
    .ReadData            = mem_read_data,
    .Create_NewObject    = mem_create_new_object,
    .GetIdx              = mem_get_idx,
    .GetParentObject     = mem_get_parent_object,
    .GetObjectFormat     = mem_get_object_format,
    .GetObjectName_len   = mem_get_object_name_len,
    .GetObjectName       = mem_get_object_name,
    .GetObjectSize       = mem_get_object_size,
    .GetMaxCapability    = mem_get_max_capability,
    .GetFreeSpaceInBytes = mem_get_free_space_in_bytes,
    .GetNewIndex         = mem_get_new_index,
    .WriteData           = mem_write_data,
    .DeleteObject        = mem_delete_object,
    .Cancel              = mem_cancel
};

#endif /* (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP */
