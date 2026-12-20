/*
 * musb_mtp.c
 * MTP (Media Transfer Protocol) USB Device function for Allwinner MUSB (musb_dev_t)
 */

#include "hardware.h"

#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP && 0

#include <stddef.h>
#include <string.h>
#include "musb_mtp.h"

/* Operations */
#define MTP_OP_GET_DEVICE_INFO              0x1001U
#define MTP_OP_OPEN_SESSION                 0x1002U
#define MTP_OP_CLOSE_SESSION                0x1003U
#define MTP_OP_GET_STORAGE_IDS              0x1004U
#define MTP_OP_GET_STORAGE_INFO             0x1005U
#define MTP_OP_GET_NUM_OBJECTS              0x1006U
#define MTP_OP_GET_OBJECT_HANDLES           0x1007U
#define MTP_OP_GET_OBJECT_INFO              0x1008U
#define MTP_OP_GET_OBJECT                   0x1009U
#define MTP_OP_DELETE_OBJECT                0x100BU
#define MTP_OP_SEND_OBJECT_INFO             0x100CU
#define MTP_OP_SEND_OBJECT                  0x100DU
#define MTP_OP_GET_DEVICE_PROP_DESC         0x1014U
#define MTP_OP_GET_DEVICE_PROP_VALUE        0x1015U
#define MTP_OP_GET_OBJECT_PROPS_SUPPORTED   0x9801U
#define MTP_OP_GET_OBJECT_PROP_DESC         0x9802U
#define MTP_OP_GET_OBJECT_PROP_VALUE        0x9803U
#define MTP_OP_SET_OBJECT_PROP_VALUE        0x9804U
#define MTP_OP_GET_OBJECT_PROPLIST          0x9805U
#define MTP_OP_GET_OBJECT_PROP_REFERENCES   0x9810U

/* Object properties */
#define MTP_OB_PROP_STORAGE_ID              0xDC01U
#define MTP_OB_PROP_OBJECT_FORMAT           0xDC02U
#define MTP_OB_PROP_PROTECTION_STATUS       0xDC03U
#define MTP_OB_PROP_OBJECT_SIZE             0xDC04U
#define MTP_OB_PROP_OBJ_FILE_NAME           0xDC07U
#define MTP_OB_PROP_PARENT_OBJECT           0xDC0BU
#define MTP_OB_PROP_PERS_UNIQ_OBJ_IDEN      0xDC41U
#define MTP_OB_PROP_NAME                    0xDC44U

/* Device properties */
#define MTP_DEV_PROP_BATTERY_LEVEL          0x5001U
#define MTP_DEV_PROP_DEVICE_FRIENDLY_NAME   0xD402U

/* Data types */
#define MTP_DATATYPE_UINT8                  0x0002U
#define MTP_DATATYPE_UINT16                 0x0004U
#define MTP_DATATYPE_UINT32                 0x0006U
#define MTP_DATATYPE_UINT64                 0x0008U
#define MTP_DATATYPE_UINT128                0x000AU
#define MTP_DATATYPE_STR                    0xFFFFU

#define MTP_STORAGE_REMOVABLE_RAM           0x0004U
#define MTP_FILESYSTEM_GENERIC_FLAT         0x0001U
#define MTP_ACCESS_CAP_RW                   0x0000U
#define MTP_PROP_GET                        0x00U
#define MTP_PROP_GET_SET                    0x01U

static const uint16_t k_manuf[] = { 'S', 'T', 'M', 0 };
static const uint16_t k_model[] = { 'S', 'T', 'M', '3', '2', 0 };
static const uint16_t k_vend_ext[] = {
    'm', 'i', 'c', 'r', 'o', 's', 'o', 'f', 't', '.',
    'c', 'o', 'm', ':', ' ', '1', '.', '0', ';', ' ', 0
};
static const uint16_t k_serial[] = {
    '0', '0', '0', '0', '1', '0', '0', '0', '0', '1', '0', '0', '0', '0',
    '1', '0', '0', '0', '0', '1', '0', '0', '0', '0', '1', '0', '0', '0',
    '0', '1', '0', '0', 0
};
static const uint16_t k_dev_ver[] = { 'V', '1', '.', '0', '0', 0 };
static const uint16_t k_def_fname[] = { 'N', 'e', 'w', ' ', 'F', 'o', 'l', 'd', 'e', 'r', 0 };
static const uint16_t k_prop_def[] = { 'S', 'T', 'M', '3', '2', 0 };
static const uint16_t k_prop_cur[] = { 'F', 'a', 'l', 'c', 'o', 'n', 0 };

static const uint16_t k_supp_op[] = {
    MTP_OP_GET_DEVICE_INFO, MTP_OP_OPEN_SESSION, MTP_OP_CLOSE_SESSION,
    MTP_OP_GET_STORAGE_IDS, MTP_OP_GET_STORAGE_INFO, MTP_OP_GET_NUM_OBJECTS,
    MTP_OP_GET_OBJECT_HANDLES, MTP_OP_GET_OBJECT_INFO, MTP_OP_GET_OBJECT,
    MTP_OP_DELETE_OBJECT, MTP_OP_SEND_OBJECT_INFO, MTP_OP_SEND_OBJECT,
    MTP_OP_GET_DEVICE_PROP_DESC, MTP_OP_GET_DEVICE_PROP_VALUE,
    MTP_OP_SET_OBJECT_PROP_VALUE, MTP_OP_GET_OBJECT_PROP_VALUE,
    MTP_OP_GET_OBJECT_PROPS_SUPPORTED, MTP_OP_GET_OBJECT_PROPLIST,
    MTP_OP_GET_OBJECT_PROP_DESC, MTP_OP_GET_OBJECT_PROP_REFERENCES
};

static const uint16_t k_supp_events[] = {
    MTP_EVENT_OBJECTADDED, MTP_EVENT_OBJECTREMOVED
};

static const uint16_t k_supp_img_fmt[] = {
    MTP_OBJ_FORMAT_UNDEFINED, MTP_OBJ_FORMAT_TEXT, MTP_OBJ_FORMAT_ASSOCIATION,
    MTP_OBJ_FORMAT_EXECUTABLE, MTP_OBJ_FORMAT_WAV, MTP_OBJ_FORMAT_MP3,
    MTP_OBJ_FORMAT_EXIF_JPEG, MTP_OBJ_FORMAT_BMP, MTP_OBJ_FORMAT_PNG
};

static const uint16_t k_supp_capt_fmt[] = {
    MTP_OBJ_FORMAT_UNDEFINED, MTP_OBJ_FORMAT_ASSOCIATION, MTP_OBJ_FORMAT_TEXT
};

static const uint16_t k_supp_obj_props[] = {
    MTP_OB_PROP_STORAGE_ID, MTP_OB_PROP_OBJECT_FORMAT, MTP_OB_PROP_OBJECT_SIZE,
    MTP_OB_PROP_OBJ_FILE_NAME, MTP_OB_PROP_PARENT_OBJECT, MTP_OB_PROP_NAME,
    MTP_OB_PROP_PERS_UNIQ_OBJ_IDEN, MTP_OB_PROP_PROTECTION_STATUS
};

static const uint16_t k_supp_dev_props[] = {
    MTP_DEV_PROP_DEVICE_FRIENDLY_NAME, MTP_DEV_PROP_BATTERY_LEVEL
};

#define ARRAY_U16_CNT(a) ((uint32_t)(sizeof(a) / sizeof(uint16_t)))

typedef enum {
    MTP_STATE_IDLE = 0,
    MTP_STATE_WAIT_DATA_OUT,
    MTP_STATE_STREAM_IN
} mtp_fsm_state_t;

typedef struct __attribute__((packed)) {
    uint32_t length;
    uint16_t type;
    uint16_t code;
    uint32_t trans_id;
    uint32_t param[5];
} mtp_cmd_t;

typedef struct {
    musb_dev_t           *dev;
    musb_func_node_t      node;
    uint8_t               iface_num;
    uint8_t               ep_in;
    uint8_t               ep_out;
    uint8_t               ep_notify;
    uint16_t              mps;
    bool                  session_open;
    bool                  cancelled;
    mtp_fsm_state_t       state;

    mtp_cmd_t             cmd;
    uint16_t              pending_op;
    uint32_t              data_total;
    uint32_t              data_done;
    uint32_t              send_parent_handle;
    uint16_t              send_obj_format;
    uint8_t               objinfo_buf[512];
    uint32_t              objinfo_len;

    uint8_t               rx_buf[MTP_RX_BUF_SIZE] __attribute__((aligned(4)));
    uint8_t               tx_buf[MTP_TX_BUF_SIZE] __attribute__((aligned(4)));
    uint8_t               ep0_buf[8] __attribute__((aligned(4)));
    uint8_t               event_buf[MTP_NOTIFY_PACKET_SIZE] __attribute__((aligned(4)));

    const musb_mtp_ops_t *ops;
} musb_mtp_ctx_t;

static musb_mtp_ctx_t g_mtp;

static void arm_rx(musb_mtp_ctx_t *ctx);
static void on_bulk_rx(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *arg);
static void on_bulk_tx_done(uint8_t ep_num, uint32_t sent_len, void *arg);

static uint32_t wr_u8(uint8_t *dst, uint32_t off, uint8_t v)
{
    dst[off] = v;
    return off + 1U;
}

static uint32_t wr_u16(uint8_t *dst, uint32_t off, uint16_t v)
{
    dst[off + 0U] = (uint8_t)(v & 0xFFU);
    dst[off + 1U] = (uint8_t)((v >> 8) & 0xFFU);
    return off + 2U;
}

static uint32_t wr_u32(uint8_t *dst, uint32_t off, uint32_t v)
{
    dst[off + 0U] = (uint8_t)(v & 0xFFU);
    dst[off + 1U] = (uint8_t)((v >> 8) & 0xFFU);
    dst[off + 2U] = (uint8_t)((v >> 16) & 0xFFU);
    dst[off + 3U] = (uint8_t)((v >> 24) & 0xFFU);
    return off + 4U;
}

static uint32_t wr_u64(uint8_t *dst, uint32_t off, uint64_t v)
{
    off = wr_u32(dst, off, (uint32_t)(v & 0xFFFFFFFFULL));
    return wr_u32(dst, off, (uint32_t)(v >> 32));
}

static uint32_t wr_u16_arr(uint8_t *dst, uint32_t off, const uint16_t *arr, uint32_t cnt)
{
    uint32_t i;

    off = wr_u32(dst, off, cnt);
    for (i = 0U; i < cnt; i++)
    {
        off = wr_u16(dst, off, arr[i]);
    }
    return off;
}

static uint32_t wr_mtp_str(uint8_t *dst, uint32_t off, const uint16_t *chars, uint8_t nchars)
{
    uint8_t i;

    off = wr_u8(dst, off, nchars);
    for (i = 0U; i < nchars; i++)
    {
        off = wr_u16(dst, off, chars[i]);
    }
    return off;
}

static void write_container_hdr(uint8_t *buf, uint32_t total_len, uint16_t type,
                                uint16_t code, uint32_t trans_id)
{
    (void)wr_u32(buf, 0U, total_len);
    (void)wr_u16(buf, 4U, type);
    (void)wr_u16(buf, 6U, code);
    (void)wr_u32(buf, 8U, trans_id);
}

static void send_response(musb_mtp_ctx_t *ctx, uint16_t resp_code,
                          const uint32_t *params, uint8_t nparams)
{
    const uint32_t len = MTP_CONT_HEADER_SIZE + ((uint32_t)nparams * 4U);
    uint8_t i;

    write_container_hdr(ctx->tx_buf, len, MTP_CONT_TYPE_RESPONSE, resp_code, ctx->cmd.trans_id);
    for (i = 0U; i < nparams; i++)
    {
        (void)wr_u32(ctx->tx_buf, MTP_CONT_HEADER_SIZE + ((uint32_t)i * 4U), params[i]);
    }
    ctx->pending_op = 0U;
    (void)usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, len, true, on_bulk_tx_done, ctx);
}

static void send_data_then_response(musb_mtp_ctx_t *ctx, uint16_t op_code,
                                    uint32_t payload_len, uint16_t resp_code)
{
    const uint32_t total = MTP_CONT_HEADER_SIZE + payload_len;

    write_container_hdr(ctx->tx_buf, total, MTP_CONT_TYPE_DATA, op_code, ctx->cmd.trans_id);
    ctx->pending_op = resp_code;
    (void)usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, total, true, on_bulk_tx_done, ctx);
}

static uint32_t build_device_info(uint8_t *out)
{
    uint32_t off = 0U;

    off = wr_u16(out, off, 100U);                   /* StandardVersion */
    off = wr_u32(out, off, 0x00000006U);            /* VendorExtensionID (MTP) */
    off = wr_u16(out, off, 100U);                   /* VendorExtensionVersion */
    off = wr_mtp_str(out, off, k_vend_ext, (uint8_t)ARRAY_U16_CNT(k_vend_ext));
    off = wr_u16(out, off, 0U);                     /* FunctionalMode */
    off = wr_u16_arr(out, off, k_supp_op, ARRAY_U16_CNT(k_supp_op));
    off = wr_u16_arr(out, off, k_supp_events, ARRAY_U16_CNT(k_supp_events));
    off = wr_u16_arr(out, off, k_supp_dev_props, ARRAY_U16_CNT(k_supp_dev_props));
    off = wr_u16_arr(out, off, k_supp_capt_fmt, ARRAY_U16_CNT(k_supp_capt_fmt));
    off = wr_u16_arr(out, off, k_supp_img_fmt, ARRAY_U16_CNT(k_supp_img_fmt));
    off = wr_mtp_str(out, off, k_manuf, (uint8_t)ARRAY_U16_CNT(k_manuf));
    off = wr_mtp_str(out, off, k_model, (uint8_t)ARRAY_U16_CNT(k_model));
    off = wr_mtp_str(out, off, k_dev_ver, (uint8_t)ARRAY_U16_CNT(k_dev_ver));
    off = wr_mtp_str(out, off, k_serial, (uint8_t)ARRAY_U16_CNT(k_serial));
    return off;
}

static uint32_t build_storage_info(const musb_mtp_ctx_t *ctx, uint8_t *out)
{
    const uint64_t cap = (ctx->ops && ctx->ops->GetMaxCapability)
        ? ctx->ops->GetMaxCapability()
        : 0ULL;
    const uint64_t free_bytes = (ctx->ops && ctx->ops->GetFreeSpaceInBytes)
        ? ctx->ops->GetFreeSpaceInBytes()
        : 0ULL;
    uint32_t off = 0U;

    off = wr_u16(out, off, MTP_STORAGE_REMOVABLE_RAM);
    off = wr_u16(out, off, MTP_FILESYSTEM_GENERIC_FLAT);
    off = wr_u16(out, off, MTP_ACCESS_CAP_RW);
    off = wr_u64(out, off, cap);
    off = wr_u64(out, off, free_bytes);
    off = wr_u32(out, off, 0xFFFFFFFFU);            /* FreeSpaceInObjects */
    off = wr_u8(out, off, 0U);                      /* StorageDescription (empty string) */
    off = wr_u8(out, off, 0U);                      /* VolumeLabel (empty string) */
    return off;
}

static uint32_t build_object_info(const musb_mtp_ctx_t *ctx, uint32_t handle, uint8_t *out)
{
    const uint16_t fmt = (ctx->ops && ctx->ops->GetObjectFormat)
        ? ctx->ops->GetObjectFormat(handle)
        : MTP_OBJ_FORMAT_UNDEFINED;
    const uint64_t sz64 = (ctx->ops && ctx->ops->GetObjectSize)
        ? ctx->ops->GetObjectSize(handle)
        : 0ULL;
    const uint32_t sz32 = (sz64 > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)sz64;
    const uint32_t parent = (ctx->ops && ctx->ops->GetParentObject)
        ? ctx->ops->GetParentObject(handle)
        : 0U;
    uint16_t fname[MTP_MAX_FILE_NAME];
    uint8_t flen = (ctx->ops && ctx->ops->GetObjectName_len)
        ? ctx->ops->GetObjectName_len(handle)
        : 0U;
    uint32_t off = 0U;

    if (flen > 0U && ctx->ops && ctx->ops->GetObjectName)
    {
        ctx->ops->GetObjectName(handle, flen, fname);
    }

    off = wr_u32(out, off, MTP_STORAGE_ID);
    off = wr_u16(out, off, fmt);
    off = wr_u16(out, off, 0U);                     /* ProtectionStatus */
    off = wr_u32(out, off, sz32);
    off = wr_u16(out, off, 0U);                     /* ThumbFormat */
    off = wr_u32(out, off, 0U);                     /* ThumbCompressedSize */
    off = wr_u32(out, off, 0U);                     /* ThumbPixWidth */
    off = wr_u32(out, off, 0U);                     /* ThumbPixHeight */
    off = wr_u32(out, off, 0U);                     /* ImagePixWidth */
    off = wr_u32(out, off, 0U);                     /* ImagePixHeight */
    off = wr_u32(out, off, 0U);                     /* ImageBitDepth */
    off = wr_u32(out, off, parent);
    off = wr_u16(out, off, (fmt == MTP_OBJ_FORMAT_ASSOCIATION) ? 1U : 0U);
    off = wr_u32(out, off, 0U);                     /* AssociationDesc */
    off = wr_u32(out, off, 0U);                     /* SequenceNumber */
    off = wr_mtp_str(out, off, fname, flen);
    off = wr_u8(out, off, 0U);                      /* CaptureDate */
    off = wr_u8(out, off, 0U);                      /* ModificationDate */
    off = wr_u8(out, off, 0U);                      /* Keywords */
    return off;
}

static uint32_t build_obj_prop_desc(uint16_t prop, uint8_t *out)
{
    uint32_t off = 0U;

    off = wr_u16(out, off, prop);
    switch (prop)
    {
    case MTP_OB_PROP_OBJECT_FORMAT:
        off = wr_u16(out, off, MTP_DATATYPE_UINT16);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_u16(out, off, MTP_OBJ_FORMAT_UNDEFINED);
        break;

    case MTP_OB_PROP_PROTECTION_STATUS:
        off = wr_u16(out, off, MTP_DATATYPE_UINT16);
        off = wr_u8(out, off, MTP_PROP_GET_SET);
        off = wr_u16(out, off, 0U);
        break;

    case MTP_OB_PROP_STORAGE_ID:
        off = wr_u16(out, off, MTP_DATATYPE_UINT32);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_u32(out, off, MTP_STORAGE_ID);
        break;

    case MTP_OB_PROP_PARENT_OBJECT:
        off = wr_u16(out, off, MTP_DATATYPE_UINT32);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_u32(out, off, 0U);
        break;

    case MTP_OB_PROP_OBJECT_SIZE:
        off = wr_u16(out, off, MTP_DATATYPE_UINT64);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_u64(out, off, 0ULL);
        break;

    case MTP_OB_PROP_PERS_UNIQ_OBJ_IDEN:
        off = wr_u16(out, off, MTP_DATATYPE_UINT128);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_u64(out, off, 0ULL);
        off = wr_u64(out, off, 0ULL);
        break;

    case MTP_OB_PROP_OBJ_FILE_NAME:
    case MTP_OB_PROP_NAME:
        off = wr_u16(out, off, MTP_DATATYPE_STR);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_mtp_str(out, off, k_def_fname, (uint8_t)ARRAY_U16_CNT(k_def_fname));
        break;

    default:
        return 0U;
    }

    off = wr_u32(out, off, 0U);                     /* GroupCode */
    off = wr_u8(out, off, 0U);                      /* FormFlag */
    return off;
}

static uint32_t build_obj_prop_value(const musb_mtp_ctx_t *ctx, uint32_t handle,
                                     uint16_t prop, uint8_t *out)
{
    uint16_t fname[MTP_MAX_FILE_NAME];
    uint8_t flen;

    switch (prop)
    {
    case MTP_OB_PROP_STORAGE_ID:
        return wr_u32(out, 0U, MTP_STORAGE_ID);

    case MTP_OB_PROP_OBJECT_FORMAT:
        return wr_u16(out, 0U,
            (ctx->ops && ctx->ops->GetObjectFormat)
                ? ctx->ops->GetObjectFormat(handle)
                : MTP_OBJ_FORMAT_UNDEFINED);

    case MTP_OB_PROP_PROTECTION_STATUS:
        return wr_u16(out, 0U, 0U);

    case MTP_OB_PROP_PARENT_OBJECT:
        return wr_u32(out, 0U,
            (ctx->ops && ctx->ops->GetParentObject)
                ? ctx->ops->GetParentObject(handle)
                : 0U);

    case MTP_OB_PROP_OBJECT_SIZE:
        return wr_u64(out, 0U,
            (ctx->ops && ctx->ops->GetObjectSize)
                ? ctx->ops->GetObjectSize(handle)
                : 0ULL);

    case MTP_OB_PROP_PERS_UNIQ_OBJ_IDEN:
    {
        uint32_t off = wr_u64(out, 0U, (uint64_t)handle);
        return wr_u64(out, off, 0ULL);
    }

    case MTP_OB_PROP_OBJ_FILE_NAME:
    case MTP_OB_PROP_NAME:
        flen = (ctx->ops && ctx->ops->GetObjectName_len)
            ? ctx->ops->GetObjectName_len(handle)
            : 0U;
        if (flen > 0U && ctx->ops && ctx->ops->GetObjectName)
        {
            ctx->ops->GetObjectName(handle, flen, fname);
        }
        return wr_mtp_str(out, 0U, fname, flen);

    default:
        return 0U;
    }
}

static uint32_t build_obj_prop_list(const musb_mtp_ctx_t *ctx, uint32_t handle, uint8_t *out)
{
    const uint32_t cnt = ARRAY_U16_CNT(k_supp_obj_props);
    uint32_t off = wr_u32(out, 0U, cnt);
    uint32_t i;

    for (i = 0U; i < cnt; i++)
    {
        const uint16_t prop = k_supp_obj_props[i];
        uint16_t dtype = MTP_DATATYPE_UINT32;

        if (prop == MTP_OB_PROP_OBJECT_FORMAT || prop == MTP_OB_PROP_PROTECTION_STATUS)
        {
            dtype = MTP_DATATYPE_UINT16;
        }
        else if (prop == MTP_OB_PROP_OBJECT_SIZE)
        {
            dtype = MTP_DATATYPE_UINT64;
        }
        else if (prop == MTP_OB_PROP_PERS_UNIQ_OBJ_IDEN)
        {
            dtype = MTP_DATATYPE_UINT128;
        }
        else if (prop == MTP_OB_PROP_OBJ_FILE_NAME || prop == MTP_OB_PROP_NAME)
        {
            dtype = MTP_DATATYPE_STR;
        }

        off = wr_u32(out, off, handle);
        off = wr_u16(out, off, prop);
        off = wr_u16(out, off, dtype);
        off += build_obj_prop_value(ctx, handle, prop, out + off);
    }
    return off;
}

static uint32_t build_device_prop_desc(uint16_t prop, uint8_t *out)
{
    uint32_t off = wr_u16(out, 0U, prop);

    if (prop == MTP_DEV_PROP_DEVICE_FRIENDLY_NAME)
    {
        off = wr_u16(out, off, MTP_DATATYPE_STR);
        off = wr_u8(out, off, MTP_PROP_GET_SET);
        off = wr_mtp_str(out, off, k_prop_def, (uint8_t)ARRAY_U16_CNT(k_prop_def));
        off = wr_mtp_str(out, off, k_prop_cur, (uint8_t)ARRAY_U16_CNT(k_prop_cur));
        off = wr_u8(out, off, 0U);
        return off;
    }
    if (prop == MTP_DEV_PROP_BATTERY_LEVEL)
    {
        off = wr_u16(out, off, MTP_DATATYPE_UINT8);
        off = wr_u8(out, off, MTP_PROP_GET);
        off = wr_u8(out, off, 100U);
        off = wr_u8(out, off, 100U);
        off = wr_u8(out, off, 0U);
        return off;
    }
    return 0U;
}

static void stream_next_object_chunk(musb_mtp_ctx_t *ctx, bool first)
{
    uint32_t hdr;
    MTP_DataLengthTypeDef dlen;
    uint32_t chunk;
    bool is_last;
    bool zlp;

    if (ctx->cancelled)
    {
        ctx->state = MTP_STATE_IDLE;
        send_response(ctx, MTP_RESPONSE_TRANSACTION_CANCELLED, NULL, 0U);
        return;
    }

    hdr = first ? MTP_CONT_HEADER_SIZE : 0U;
    memset(&dlen, 0, sizeof(dlen));
    dlen.totallen = ctx->data_total;
    dlen.temp_length = ctx->data_done;
    dlen.readbytes = 0U;

    if (ctx->ops && ctx->ops->ReadData)
    {
        (void)ctx->ops->ReadData(ctx->cmd.param[0], ctx->tx_buf + hdr, &dlen);
    }

    chunk = dlen.readbytes;
    ctx->data_done += chunk;

    if (first)
    {
        write_container_hdr(ctx->tx_buf, MTP_CONT_HEADER_SIZE + ctx->data_total,
                            MTP_CONT_TYPE_DATA, MTP_OP_GET_OBJECT, ctx->cmd.trans_id);
    }

    is_last = (ctx->data_done >= ctx->data_total) || (chunk == 0U);
    if (is_last)
    {
        ctx->state = MTP_STATE_IDLE;
        ctx->pending_op = MTP_RESPONSE_OK;
    }
    zlp = is_last && (((hdr + chunk) % ctx->mps) == 0U);
    (void)usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, hdr + chunk, zlp, on_bulk_tx_done, ctx);
}

static void on_bulk_tx_done(uint8_t ep_num, uint32_t sent_len, void *arg)
{
    musb_mtp_ctx_t * const ctx = (musb_mtp_ctx_t *)arg;

    (void)ep_num;
    (void)sent_len;

    if (ctx->state == MTP_STATE_STREAM_IN)
    {
        stream_next_object_chunk(ctx, false);
        return;
    }

    if (ctx->pending_op != 0U)
    {
        const uint16_t rc = ctx->pending_op;
        ctx->pending_op = 0U;
        send_response(ctx, rc, NULL, 0U);
        return;
    }

    arm_rx(ctx);
}

static void handle_command(musb_mtp_ctx_t *ctx)
{
    uint8_t * const payload = ctx->tx_buf + MTP_CONT_HEADER_SIZE;

    ctx->cancelled = false;

    switch (ctx->cmd.code)
    {
    case MTP_OP_GET_DEVICE_INFO:
    {
        const uint32_t n = build_device_info(payload);
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_OPEN_SESSION:
        if (ctx->cmd.param[0] == 0U)
        {
            send_response(ctx, MTP_RESPONSE_INVALID_PARAMETER, NULL, 0U);
        }
        else if (ctx->session_open)
        {
            send_response(ctx, MTP_RESPONSE_SESSION_ALREADY_OPEN, NULL, 0U);
        }
        else
        {
            ctx->session_open = true;
            send_response(ctx, MTP_RESPONSE_OK, NULL, 0U);
        }
        break;

    case MTP_OP_CLOSE_SESSION:
        ctx->session_open = false;
        send_response(ctx, MTP_RESPONSE_OK, NULL, 0U);
        break;

    case MTP_OP_GET_STORAGE_IDS:
    {
        uint32_t off = wr_u32(payload, 0U, 1U);
        off = wr_u32(payload, off, MTP_STORAGE_ID);
        send_data_then_response(ctx, ctx->cmd.code, off, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_STORAGE_INFO:
    {
        const uint32_t n = build_storage_info(ctx, payload);
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_NUM_OBJECTS:
    {
        uint32_t handles[MTP_MAX_OBJECT_HANDLES];
        const uint32_t cnt = (ctx->ops && ctx->ops->GetIdx)
            ? ctx->ops->GetIdx(ctx->cmd.param[2], handles, MTP_MAX_OBJECT_HANDLES)
            : 0U;
        send_response(ctx, MTP_RESPONSE_OK, &cnt, 1U);
        break;
    }

    case MTP_OP_GET_OBJECT_HANDLES:
    {
        uint32_t handles[MTP_MAX_OBJECT_HANDLES];
        const uint32_t cnt = (ctx->ops && ctx->ops->GetIdx)
            ? ctx->ops->GetIdx(ctx->cmd.param[2], handles, MTP_MAX_OBJECT_HANDLES)
            : 0U;
        uint32_t off = wr_u32(payload, 0U, cnt);
        uint32_t i;

        for (i = 0U; i < cnt; i++)
        {
            off = wr_u32(payload, off, handles[i]);
        }
        send_data_then_response(ctx, ctx->cmd.code, off, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_OBJECT_INFO:
    {
        const uint32_t n = build_object_info(ctx, ctx->cmd.param[0], payload);
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_OBJECT:
    {
        const uint64_t sz = (ctx->ops && ctx->ops->GetObjectSize)
            ? ctx->ops->GetObjectSize(ctx->cmd.param[0])
            : 0ULL;
        ctx->data_total = (uint32_t)sz;
        ctx->data_done = 0U;
        ctx->state = MTP_STATE_STREAM_IN;
        stream_next_object_chunk(ctx, true);
        break;
    }

    case MTP_OP_DELETE_OBJECT:
    {
        const uint16_t rc = (ctx->ops && ctx->ops->DeleteObject)
            ? ctx->ops->DeleteObject(ctx->cmd.param[0])
            : MTP_RESPONSE_OPERATION_NOT_SUPPORTED;
        send_response(ctx, rc, NULL, 0U);
        break;
    }

    case MTP_OP_SEND_OBJECT_INFO:
        ctx->send_parent_handle = (ctx->cmd.param[1] == 0xFFFFFFFFU) ? 0U : ctx->cmd.param[1];
        ctx->objinfo_len = 0U;
        ctx->data_total = 0U;
        ctx->data_done = 0U;
        ctx->state = MTP_STATE_WAIT_DATA_OUT;
        arm_rx(ctx);
        break;

    case MTP_OP_SEND_OBJECT:
        ctx->data_total = 0U;
        ctx->data_done = 0U;
        ctx->state = MTP_STATE_WAIT_DATA_OUT;
        arm_rx(ctx);
        break;

    case MTP_OP_GET_OBJECT_PROPS_SUPPORTED:
    {
        const uint32_t n = wr_u16_arr(payload, 0U, k_supp_obj_props, ARRAY_U16_CNT(k_supp_obj_props));
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_OBJECT_PROP_DESC:
    {
        const uint32_t n = build_obj_prop_desc((uint16_t)ctx->cmd.param[0], payload);
        if (n == 0U)
        {
            send_response(ctx, MTP_RESPONSE_OBJECT_PROP_NOT_SUPPORTED, NULL, 0U);
        }
        else
        {
            send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        }
        break;
    }

    case MTP_OP_GET_OBJECT_PROP_VALUE:
    {
        const uint32_t n = build_obj_prop_value(ctx, ctx->cmd.param[0],
                                                (uint16_t)ctx->cmd.param[1], payload);
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_SET_OBJECT_PROP_VALUE:
        ctx->data_total = 0U;
        ctx->data_done = 0U;
        ctx->state = MTP_STATE_WAIT_DATA_OUT;
        arm_rx(ctx);
        break;

    case MTP_OP_GET_OBJECT_PROPLIST:
    {
        const uint32_t n = build_obj_prop_list(ctx, ctx->cmd.param[0], payload);
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_OBJECT_PROP_REFERENCES:
    {
        const uint32_t n = wr_u32(payload, 0U, 0U);
        send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        break;
    }

    case MTP_OP_GET_DEVICE_PROP_DESC:
    {
        const uint32_t n = build_device_prop_desc((uint16_t)ctx->cmd.param[0], payload);
        if (n == 0U)
        {
            send_response(ctx, MTP_RESPONSE_DEVICEPROP_NOT_SUPPORTED, NULL, 0U);
        }
        else
        {
            send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        }
        break;
    }

    case MTP_OP_GET_DEVICE_PROP_VALUE:
        if (ctx->cmd.param[0] == MTP_DEV_PROP_BATTERY_LEVEL)
        {
            const uint32_t n = wr_u8(payload, 0U, 100U);
            send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        }
        else if (ctx->cmd.param[0] == MTP_DEV_PROP_DEVICE_FRIENDLY_NAME)
        {
            const uint32_t n = wr_mtp_str(payload, 0U, k_prop_cur, (uint8_t)ARRAY_U16_CNT(k_prop_cur));
            send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
        }
        else
        {
            send_response(ctx, MTP_RESPONSE_DEVICEPROP_NOT_SUPPORTED, NULL, 0U);
        }
        break;

    default:
        send_response(ctx, MTP_RESPONSE_OPERATION_NOT_SUPPORTED, NULL, 0U);
        break;
    }
}

static void finish_send_object_info(musb_mtp_ctx_t *ctx)
{
    MTP_ObjectInfoTypeDef info;
    const uint32_t fixed_sz = (uint32_t)offsetof(MTP_ObjectInfoTypeDef, Filename);
    uint16_t rc;
    uint32_t new_handle;
    uint32_t resp_params[3];

    memset(&info, 0, sizeof(info));
    if (ctx->objinfo_len >= fixed_sz)
    {
        uint32_t str_bytes;

        memcpy(&info, ctx->objinfo_buf, fixed_sz);
        str_bytes = (uint32_t)info.Filename_len * 2U;
        if ((fixed_sz + str_bytes) <= ctx->objinfo_len && str_bytes <= sizeof(info.Filename))
        {
            memcpy(info.Filename, ctx->objinfo_buf + fixed_sz, str_bytes);
        }
    }
    ctx->send_obj_format = info.ObjectFormat;

    rc = (ctx->ops && ctx->ops->Create_NewObject)
        ? ctx->ops->Create_NewObject(&info, ctx->send_parent_handle)
        : MTP_RESPONSE_OK;
    new_handle = (ctx->ops && ctx->ops->GetNewIndex)
        ? ctx->ops->GetNewIndex(ctx->send_obj_format)
        : 1U;

    resp_params[0] = MTP_STORAGE_ID;
    resp_params[1] = ctx->send_parent_handle;
    resp_params[2] = new_handle;
    send_response(ctx, rc, resp_params, 3U);
}

static void on_bulk_rx(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *arg)
{
    musb_mtp_ctx_t * const ctx = (musb_mtp_ctx_t *)arg;

    (void)ep_num;

    if (ctx->state == MTP_STATE_IDLE)
    {
        uint32_t copy_len;

        if (recv_len < MTP_CONT_HEADER_SIZE)
        {
            arm_rx(ctx);
            return;
        }
        memset(&ctx->cmd, 0, sizeof(ctx->cmd));
        copy_len = (recv_len > sizeof(ctx->cmd)) ? (uint32_t)sizeof(ctx->cmd) : recv_len;
        memcpy(&ctx->cmd, buf, copy_len);
        if (ctx->cmd.type == MTP_CONT_TYPE_COMMAND)
        {
            handle_command(ctx);
        }
        else
        {
            arm_rx(ctx);
        }
        return;
    }

    if (ctx->state == MTP_STATE_WAIT_DATA_OUT)
    {
        const uint8_t *data_ptr = buf;
        uint32_t data_len = recv_len;

        if (ctx->data_done == 0U && recv_len >= MTP_CONT_HEADER_SIZE)
        {
            memcpy(&ctx->data_total, buf, 4U);
            data_ptr = buf + MTP_CONT_HEADER_SIZE;
            data_len = recv_len - MTP_CONT_HEADER_SIZE;
        }
        ctx->data_done += recv_len;

        if (ctx->cmd.code == MTP_OP_SEND_OBJECT_INFO)
        {
            const uint32_t space = (uint32_t)sizeof(ctx->objinfo_buf) - ctx->objinfo_len;
            const uint32_t take = (data_len > space) ? space : data_len;

            if (take > 0U)
            {
                memcpy(ctx->objinfo_buf + ctx->objinfo_len, data_ptr, take);
                ctx->objinfo_len += take;
            }
            if (ctx->data_done >= ctx->data_total)
            {
                ctx->state = MTP_STATE_IDLE;
                finish_send_object_info(ctx);
            }
            else
            {
                arm_rx(ctx);
            }
            return;
        }

        if (ctx->cmd.code == MTP_OP_SEND_OBJECT)
        {
            if (data_len > 0U && ctx->ops && ctx->ops->WriteData)
            {
                ctx->ops->WriteData(data_len, data_ptr);
            }
            if (ctx->data_done >= ctx->data_total)
            {
                if (ctx->ops && ctx->ops->WriteData)
                {
                    ctx->ops->WriteData(0U, NULL);
                }
                ctx->state = MTP_STATE_IDLE;
                send_response(ctx,
                              ctx->cancelled ? MTP_RESPONSE_TRANSACTION_CANCELLED : MTP_RESPONSE_OK,
                              NULL, 0U);
            }
            else
            {
                arm_rx(ctx);
            }
            return;
        }

        if (ctx->data_done >= ctx->data_total)
        {
            ctx->state = MTP_STATE_IDLE;
            send_response(ctx, MTP_RESPONSE_OK, NULL, 0U);
        }
        else
        {
            arm_rx(ctx);
        }
    }
}

static void arm_rx(musb_mtp_ctx_t *ctx)
{
    (void)usb_bulk_receive(ctx->ep_out & 0x0FU, ctx->rx_buf, ctx->mps, on_bulk_rx, ctx);
}

static void on_ep0_cancel_rx(uint8_t *buf, uint16_t len, void *arg)
{
    musb_mtp_ctx_t * const ctx = (musb_mtp_ctx_t *)arg;

    (void)buf;
    (void)len;

    ctx->cancelled = true;
    if (ctx->ops && ctx->ops->Cancel)
    {
        ctx->ops->Cancel((ctx->state == MTP_STATE_WAIT_DATA_OUT) ? 1U : 0U);
    }
}

static void mtp_configure_endpoints(uint16_t *fifo_addr, void *arg)
{
    musb_mtp_ctx_t * const ctx = (musb_mtp_ctx_t *)arg;
    const bool hs = musb_is_high_speed();
    const uint8_t sz_code = hs ? FIFO_SZ_512 : FIFO_SZ_64;

    ctx->mps = hs ? 512U : 64U;

    usb_ep_in_open(ctx->ep_in & 0x0FU, ctx->mps, *fifo_addr, sz_code, false);
    *fifo_addr = musb_fifo_alloc_next(*fifo_addr, ctx->mps, false);

    usb_ep_out_open(ctx->ep_out & 0x0FU, ctx->mps, *fifo_addr, sz_code, false);
    *fifo_addr = musb_fifo_alloc_next(*fifo_addr, ctx->mps, false);

    usb_ep_in_open(ctx->ep_notify & 0x0FU, 64U, *fifo_addr, FIFO_SZ_64, false);
    *fifo_addr = musb_fifo_alloc_next(*fifo_addr, 64U, false);

    if (ctx->ops && ctx->ops->Init)
    {
        (void)ctx->ops->Init();
    }
    arm_rx(ctx);
}

static bool mtp_handle_class_request(const usb_setup_t *setup, void *arg)
{
    musb_mtp_ctx_t * const ctx = (musb_mtp_ctx_t *)arg;
    const uint8_t recipient = setup->bmRequestType & 0x1FU;

    if (recipient == 0x01U && (uint8_t)(setup->wIndex & 0xFFU) != ctx->iface_num)
    {
        return false;
    }

    switch (setup->bRequest)
    {
    case MTP_REQ_CANCEL:
        return ep0_start_rx(setup, ctx->ep0_buf, (uint16_t)sizeof(ctx->ep0_buf),
                            on_ep0_cancel_rx, ctx);

    case MTP_REQ_RESET:
        ctx->session_open = false;
        ctx->cancelled = false;
        ctx->state = MTP_STATE_IDLE;
        ctx->pending_op = 0U;
        if (ctx->ops && ctx->ops->Cancel)
        {
            ctx->ops->Cancel(0U);
        }
        arm_rx(ctx);
        return true;

    case MTP_REQ_GET_DEVICE_STATUS:
    {
        uint16_t status = MTP_RESPONSE_OK;

        if (ctx->cancelled)
        {
            status = MTP_RESPONSE_TRANSACTION_CANCELLED;
        }
        else if (ctx->state != MTP_STATE_IDLE)
        {
            status = MTP_RESPONSE_DEVICE_BUSY;
        }
        (void)wr_u16(ctx->ep0_buf, 0U, 4U);
        (void)wr_u16(ctx->ep0_buf, 2U, status);
        return ep0_start_tx(setup, ctx->ep0_buf, 4U);
    }

    case MTP_REQ_GET_EXT_EVENT_DATA:
        (void)wr_u16(ctx->ep0_buf, 0U, 0U);
        return ep0_start_tx(setup, ctx->ep0_buf, 2U);

    default:
        return false;
    }
}

static void mtp_reset(void *arg)
{
    musb_mtp_ctx_t * const ctx = (musb_mtp_ctx_t *)arg;

    ctx->session_open = false;
    ctx->cancelled = false;
    ctx->state = MTP_STATE_IDLE;
    ctx->pending_op = 0U;
    if (ctx->ops && ctx->ops->DeInit)
    {
        (void)ctx->ops->DeInit();
    }
}

static const musb_func_vtable_t k_mtp_vtable = {
    .name                 = "mtp",
    .configure_endpoints  = mtp_configure_endpoints,
    .handle_class_request = mtp_handle_class_request,
    .set_interface        = NULL,
    .reset                = mtp_reset
};

void mtp_register(musb_dev_t *dev,
                  uint8_t iface_num,
                  uint8_t ep_in,
                  uint8_t ep_out,
                  uint8_t ep_notify,
                  const musb_mtp_ops_t *ops)
{
    memset(&g_mtp, 0, sizeof(g_mtp));
    g_mtp.dev = dev;
    g_mtp.iface_num = iface_num;
    g_mtp.ep_in = ep_in;
    g_mtp.ep_out = ep_out;
    g_mtp.ep_notify = ep_notify;
    g_mtp.mps = 512U;
    g_mtp.ops = ops;
    musb_register_function(dev, &g_mtp.node, &k_mtp_vtable, &g_mtp);
}

bool mtp_send_event(uint16_t event_code, uint32_t param1)
{
    const uint32_t len = MTP_CONT_HEADER_SIZE + 4U;

    if (!g_mtp.session_open || g_mtp.ep_notify == 0U)
    {
        return false;
    }
    write_container_hdr(g_mtp.event_buf, len, MTP_CONT_TYPE_EVENT, event_code, g_mtp.cmd.trans_id);
    (void)wr_u32(g_mtp.event_buf, MTP_CONT_HEADER_SIZE, param1);
    return usb_ep_send_packet(g_mtp.ep_notify & 0x0FU, g_mtp.event_buf, (uint16_t)len);
}

#endif /* (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP */
