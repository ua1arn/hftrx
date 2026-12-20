/*
 * musb_mtp_async.c
 * Deferred worker-task execution for MTP operations (safe for blocking FatFs / SD / Flash)
 *
 * How it works:
 *   USB IRQ callbacks (on_bulk_rx, on_bulk_tx_done, mtp_configure_endpoints,
 *   MTP_REQ_RESET, mtp_reset) only snapshot the event into a single-slot mailbox
 *   and invoke the optional wake callback. All musb_mtp_ops_t (FatFs) calls run
 *   in task context inside mtp_task_poll().
 *
 *   Because MTP is strictly half-duplex (one active transaction at a time),
 *   a single pending-job slot with atomic state transitions avoids dynamic
 *   allocation and preserves exact packet order.
 */

#include "hardware.h"
#include "formats.h"

#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && WITHUSBDMTP

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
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

typedef void (*mtp_wake_cb_t)(void *wake_ctx);

static const uint16_t k_manuf[] = { 'S', 'T', 'M', 0 };
static const uint16_t k_model[] = { 'S', 'T', 'M', '3', '2', 0 };
static const uint16_t k_vend_ext[] = {
    'm', 'i', 'c', 'r', 'o', 's', 'o', 'f', 't', '.',
    'c', 'o', 'm', ':', ' ', '1', '.', '0', ';', 0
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

/* Bitmask of deferred events posted from USB IRQ to task context */
#define MTP_EVT_NONE            0U
#define MTP_EVT_INIT            (1U << 0)
#define MTP_EVT_DEINIT          (1U << 1)
#define MTP_EVT_RESET           (1U << 2)
#define MTP_EVT_CANCEL          (1U << 3)
#define MTP_EVT_RX_DONE         (1U << 4)
#define MTP_EVT_TX_DONE         (1U << 5)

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
    volatile bool         session_open;
    volatile bool         cancelled;
    volatile mtp_fsm_state_t state;

    /* Deferred IRQ -> Task mailbox */
    LCLSPINLOCK_t         lock;
    volatile uint32_t     pending_events;
    volatile uint32_t     pending_rx_len;
    volatile uint32_t     pending_cancel_phase;
    mtp_wake_cb_t         wake_cb;
    void                 *wake_ctx;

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
    dpcobj_t dpc_mainloop;
} musb_mtp_async_ctx_t;

static musb_mtp_async_ctx_t g_mtp = {
    .lock = IRQLSPINLOCK_INIT
};

static void post_event(musb_mtp_async_ctx_t *ctx, uint32_t evt_bit)
{
    IRQL_t old_irql;
    mtp_wake_cb_t cb;
    void *cb_ctx;

    IRQLSPIN_LOCK_YIELD(&ctx->lock, &old_irql, USBSYS_IRQL);
    ctx->pending_events |= evt_bit;
    cb = ctx->wake_cb;
    cb_ctx = ctx->wake_ctx;
    IRQLSPIN_UNLOCK(&ctx->lock, old_irql);

    if (cb != NULL)
    {
        cb(cb_ctx);
    }
}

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

/* ISR callbacks: only record event and wake background task */
static void on_bulk_rx_isr(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *arg)
{
    musb_mtp_async_ctx_t * const ctx = (musb_mtp_async_ctx_t *)arg;
    IRQL_t old_irql;
    mtp_wake_cb_t cb;
    void *cb_ctx;

    (void)ep_num;
    (void)buf;

    IRQLSPIN_LOCK_YIELD(&ctx->lock, &old_irql, USBSYS_IRQL);
    ctx->pending_rx_len = recv_len;
    ctx->pending_events |= MTP_EVT_RX_DONE;
    cb = ctx->wake_cb;
    cb_ctx = ctx->wake_ctx;
    IRQLSPIN_UNLOCK(&ctx->lock, old_irql);

    if (cb != NULL)
    {
        cb(cb_ctx);
    }
}

static void on_bulk_tx_done_isr(uint8_t ep_num, uint32_t sent_len, void *arg)
{
    musb_mtp_async_ctx_t * const ctx = (musb_mtp_async_ctx_t *)arg;

    (void)ep_num;
    (void)sent_len;
    post_event(ctx, MTP_EVT_TX_DONE);
}

static void arm_rx(musb_mtp_async_ctx_t *ctx)
{
    (void)usb_bulk_receive(ctx->ep_out & 0x0FU, ctx->rx_buf, ctx->mps, on_bulk_rx_isr, ctx);
}

static void send_response(musb_mtp_async_ctx_t *ctx, uint16_t resp_code,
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
    (void)usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, len, true, on_bulk_tx_done_isr, ctx);
}

static void send_data_then_response(musb_mtp_async_ctx_t *ctx, uint16_t op_code,
                                    uint32_t payload_len, uint16_t resp_code)
{
    const uint32_t total = MTP_CONT_HEADER_SIZE + payload_len;
    bool ok;

    write_container_hdr(ctx->tx_buf, total, MTP_CONT_TYPE_DATA, op_code, ctx->cmd.trans_id);
    ctx->pending_op = resp_code;
    const uint32_t aligned = (total + 3U) & ~3U;
    ok = usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, aligned, true, on_bulk_tx_done_isr, ctx);
    //ok = usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, total, true, on_bulk_tx_done_isr, ctx);
    PRINTF("MTP tx data: ep=%u len=%lu mps=%u ok=%u busy=%u\n",
           (unsigned)(ctx->ep_in & 0x0FU),
           (unsigned long)total,
           (unsigned)ctx->mps,
           (unsigned)ok,
           (unsigned)usb_bulk_tx_busy(ctx->ep_in));
}

static uint32_t build_device_info(uint8_t *out)
{
    uint32_t off = 0U;

    off = wr_u16(out, off, 100U);
    off = wr_u32(out, off, 0x00000006U);
    off = wr_u16(out, off, 100U);
    off = wr_mtp_str(out, off, k_vend_ext, (uint8_t)ARRAY_U16_CNT(k_vend_ext));
    off = wr_u16(out, off, 0U);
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

static uint32_t build_storage_info(const musb_mtp_async_ctx_t *ctx, uint8_t *out)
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
    off = wr_u32(out, off, 0xFFFFFFFFU);
    off = wr_u8(out, off, 0U);
    off = wr_u8(out, off, 0U);
    return off;
}

static uint32_t build_object_info(const musb_mtp_async_ctx_t *ctx, uint32_t handle, uint8_t *out)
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
    off = wr_u16(out, off, 0U);
    off = wr_u32(out, off, sz32);
    off = wr_u16(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, parent);
    off = wr_u16(out, off, (fmt == MTP_OBJ_FORMAT_ASSOCIATION) ? 1U : 0U);
    off = wr_u32(out, off, 0U);
    off = wr_u32(out, off, 0U);
    off = wr_mtp_str(out, off, fname, flen);
    off = wr_u8(out, off, 0U);
    off = wr_u8(out, off, 0U);
    off = wr_u8(out, off, 0U);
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

    off = wr_u32(out, off, 0U);
    off = wr_u8(out, off, 0U);
    return off;
}

static uint32_t build_obj_prop_value(const musb_mtp_async_ctx_t *ctx, uint32_t handle,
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

static uint32_t build_obj_prop_list(const musb_mtp_async_ctx_t *ctx, uint32_t handle, uint8_t *out)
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

static void stream_next_object_chunk(musb_mtp_async_ctx_t *ctx, bool first)
{
    uint32_t hdr;
    MTP_DataLengthTypeDef dlen;
    uint32_t chunk;
    bool is_last;
    bool zlp;

    if (ctx->cancelled)
    {
        if (ctx->ops && ctx->ops->Cancel)
        {
            ctx->ops->Cancel(0U);
        }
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
    (void)usb_bulk_transmit(ctx->ep_in & 0x0FU, ctx->tx_buf, hdr + chunk, zlp, on_bulk_tx_done_isr, ctx);
}

static void process_tx_done_task(musb_mtp_async_ctx_t *ctx)
{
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
    PRINTF("process_tx_done_task: tx->state=%d\n", (int) ctx->state);
    arm_rx(ctx);
}

static uint32_t append_single_obj_props(const musb_mtp_async_ctx_t *ctx,
                                        uint32_t handle,
                                        uint32_t req_prop,
                                        uint8_t *out,
                                        uint32_t off,
                                        uint32_t max_off,
                                        uint32_t *elem_cnt)
{
    const uint32_t cnt = ARRAY_U16_CNT(k_supp_obj_props);
    uint32_t i;

    for (i = 0U; i < cnt; i++)
    {
        const uint16_t prop = k_supp_obj_props[i];
        uint16_t dtype = MTP_DATATYPE_UINT32;
        uint8_t tmp[520];
        uint32_t val_len;

        if (req_prop != 0xFFFFFFFFU && req_prop != 0U && req_prop != (uint32_t)prop)
        {
            continue;
        }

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

        val_len = build_obj_prop_value(ctx, handle, prop, tmp);
        if ((off + 8U + val_len) > max_off)
        {
            break;
        }

        off = wr_u32(out, off, handle);
        off = wr_u16(out, off, prop);
        off = wr_u16(out, off, dtype);
        memcpy(out + off, tmp, val_len);
        off += val_len;
        (*elem_cnt)++;
    }

    return off;
}

static void handle_command_task(musb_mtp_async_ctx_t *ctx)
{
	uint8_t *const payload = ctx->tx_buf + MTP_CONT_HEADER_SIZE;
	const uint32_t max_payload = (uint32_t) MTP_TX_BUF_SIZE
			- MTP_CONT_HEADER_SIZE;

	PRINTF(
			"MTP cmd=0x%04X tid=%lu p0=0x%08lX p1=0x%08lX p2=0x%08lX p3=0x%08lX p4=0x%08lX\n",
			(unsigned) ctx->cmd.code, (unsigned long) ctx->cmd.trans_id,
			(unsigned long) ctx->cmd.param[0],
			(unsigned long) ctx->cmd.param[1],
			(unsigned long) ctx->cmd.param[2],
			(unsigned long) ctx->cmd.param[3],
			(unsigned long) ctx->cmd.param[4]);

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
		if (ctx->cmd.param[0] != MTP_STORAGE_ID)
		{
			send_response(ctx, MTP_RESPONSE_INVALID_STORAGE_ID, NULL, 0U);
			break;
		}
		const uint32_t n = build_storage_info(ctx, payload);
		send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
		break;
	}

	case MTP_OP_GET_NUM_OBJECTS:
	{
		uint32_t handles[MTP_MAX_OBJECT_HANDLES];
		const uint32_t cnt =
				(ctx->ops && ctx->ops->GetIdx) ?
						ctx->ops->GetIdx(ctx->cmd.param[2], handles,
								MTP_MAX_OBJECT_HANDLES) :
						0U;
		send_response(ctx, MTP_RESPONSE_OK, &cnt, 1U);
		break;
	}

	case MTP_OP_GET_OBJECT_HANDLES:
	{
		uint32_t handles[MTP_MAX_OBJECT_HANDLES];
		const uint32_t cnt =
				(ctx->ops && ctx->ops->GetIdx) ?
						ctx->ops->GetIdx(ctx->cmd.param[2], handles,
								MTP_MAX_OBJECT_HANDLES) :
						0U;
		uint32_t off = wr_u32(payload, 0U, cnt);
		uint32_t i;

		for (i = 0U; i < cnt && (off + 4U) <= max_payload; i++)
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
		const uint64_t sz =
				(ctx->ops && ctx->ops->GetObjectSize) ?
						ctx->ops->GetObjectSize(ctx->cmd.param[0]) : 0ULL;
		ctx->data_total = (uint32_t) sz;
		ctx->data_done = 0U;
		ctx->state = MTP_STATE_STREAM_IN;
		stream_next_object_chunk(ctx, true);
		break;
	}

	case MTP_OP_DELETE_OBJECT:
	{
		const uint16_t rc =
				(ctx->ops && ctx->ops->DeleteObject) ?
						ctx->ops->DeleteObject(ctx->cmd.param[0]) :
						MTP_RESPONSE_OPERATION_NOT_SUPPORTED;
		send_response(ctx, rc, NULL, 0U);
		break;
	}

	case MTP_OP_SEND_OBJECT_INFO:
		ctx->send_parent_handle =
				(ctx->cmd.param[1] == 0xFFFFFFFFU) ? 0U : ctx->cmd.param[1];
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
		const uint32_t n = wr_u16_arr(payload, 0U, k_supp_obj_props,
				ARRAY_U16_CNT(k_supp_obj_props));
		send_data_then_response(ctx, ctx->cmd.code, n, MTP_RESPONSE_OK);
		break;
	}

	case MTP_OP_GET_OBJECT_PROP_DESC:
	{
		const uint32_t n = build_obj_prop_desc((uint16_t) ctx->cmd.param[0],
				payload);
		if (n == 0U)
		{
			send_response(ctx, MTP_RESPONSE_OBJECT_PROP_NOT_SUPPORTED, NULL,
					0U);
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
				(uint16_t) ctx->cmd.param[1], payload);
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
		/*
		 * param[0]: ObjectHandle (0x00000000 = all objects, 0xFFFFFFFF = root)
		 * param[1]: ObjectFormatCode (0 = all)
		 * param[2]: ObjectPropCode (0xFFFFFFFF = all, 0 = use group code)
		 * param[3]: ObjectPropGroupCode
		 * param[4]: Depth (0 = object only, 1 = direct children, 0xFFFFFFFF = subtree)
		 */
		const uint32_t req_handle = ctx->cmd.param[0];
		const uint32_t req_prop = ctx->cmd.param[2];
		const uint32_t group_code = ctx->cmd.param[3];
		uint32_t handles[MTP_MAX_OBJECT_HANDLES];
		uint32_t h_cnt = 0U;
		uint32_t elem_cnt = 0U;
		uint32_t off = 4U;
		uint32_t i;

		if (req_prop == 0U && group_code != 0U)
		{
			/* Specification_By_Group_Unsupported (0xA807) */
			send_response(ctx, 0xA807U, NULL, 0U);
			break;
		}

		if (req_handle == 0x00000000U || req_handle == 0xFFFFFFFFU)
		{
			if (ctx->ops && ctx->ops->GetIdx)
			{
				h_cnt = ctx->ops->GetIdx(req_handle, handles,
						MTP_MAX_OBJECT_HANDLES);
			}
		}
		else
		{
			handles[0] = req_handle;
			h_cnt = 1U;
		}

		for (i = 0U; i < h_cnt; i++)
		{
			off = append_single_obj_props(ctx, handles[i], req_prop, payload,
					off, max_payload, &elem_cnt);
		}

		(void) wr_u32(payload, 0U, elem_cnt);
		send_data_then_response(ctx, ctx->cmd.code, off, MTP_RESPONSE_OK);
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
		const uint32_t n = build_device_prop_desc((uint16_t) ctx->cmd.param[0],
				payload);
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
			const uint32_t n = wr_mtp_str(payload, 0U, k_prop_cur,
					(uint8_t) ARRAY_U16_CNT(k_prop_cur));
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

static void finish_send_object_info_task(musb_mtp_async_ctx_t *ctx)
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

static void process_rx_done_task(musb_mtp_async_ctx_t *ctx, uint32_t recv_len)
{
    uint8_t * const buf = ctx->rx_buf;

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
            handle_command_task(ctx);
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
                finish_send_object_info_task(ctx);
            }
            else
            {
                arm_rx(ctx);
            }
            return;
        }

        if (ctx->cmd.code == MTP_OP_SEND_OBJECT)
        {
            if (data_len > 0U && !ctx->cancelled && ctx->ops && ctx->ops->WriteData)
            {
                ctx->ops->WriteData(data_len, data_ptr);
            }
            if (ctx->data_done >= ctx->data_total)
            {
                if (ctx->cancelled)
                {
                    if (ctx->ops && ctx->ops->Cancel)
                    {
                        ctx->ops->Cancel(1U);
                    }
                    ctx->state = MTP_STATE_IDLE;
                    send_response(ctx, MTP_RESPONSE_TRANSACTION_CANCELLED, NULL, 0U);
                }
                else
                {
                    if (ctx->ops && ctx->ops->WriteData)
                    {
                        ctx->ops->WriteData(0U, NULL);
                    }
                    ctx->state = MTP_STATE_IDLE;
                    send_response(ctx, MTP_RESPONSE_OK, NULL, 0U);
                }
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

static void on_ep0_cancel_rx_isr(uint8_t *buf, uint16_t len, void *arg)
{
    musb_mtp_async_ctx_t * const ctx = (musb_mtp_async_ctx_t *)arg;
    IRQL_t old_irql;
    mtp_wake_cb_t cb;
    void *cb_ctx;

    (void)buf;
    (void)len;

    IRQLSPIN_LOCK_YIELD(&ctx->lock, &old_irql, USBSYS_IRQL);
    ctx->cancelled = true;
    ctx->pending_cancel_phase = (ctx->state == MTP_STATE_WAIT_DATA_OUT) ? 1U : 0U;
    ctx->pending_events |= MTP_EVT_CANCEL;
    cb = ctx->wake_cb;
    cb_ctx = ctx->wake_ctx;
    IRQLSPIN_UNLOCK(&ctx->lock, old_irql);

    if (cb != NULL)
    {
        cb(cb_ctx);
    }
}

static void mtp_configure_endpoints(uint16_t *fifo_addr, void *arg)
{
    musb_mtp_async_ctx_t * const ctx = (musb_mtp_async_ctx_t *)arg;
    const bool hs = musb_is_high_speed();
    const uint8_t sz_code = hs ? FIFO_SZ_512 : FIFO_SZ_64;

    ctx->mps = hs ? 512U : 64U;

    usb_ep_in_open(ctx->ep_in & 0x0FU, ctx->mps, *fifo_addr, sz_code, false);
    *fifo_addr = musb_fifo_alloc_next(*fifo_addr, ctx->mps, false);

    usb_ep_out_open(ctx->ep_out & 0x0FU, ctx->mps, *fifo_addr, sz_code, false);
    *fifo_addr = musb_fifo_alloc_next(*fifo_addr, ctx->mps, false);

    usb_ep_in_open(ctx->ep_notify & 0x0FU, 64U, *fifo_addr, FIFO_SZ_64, false);
    *fifo_addr = musb_fifo_alloc_next(*fifo_addr, 64U, false);

    /* Defer ops->Init() and first arm_rx() into task context */
    post_event(ctx, MTP_EVT_INIT);

    PRINTF("MTP EP cfg: in=0x%02X out=0x%02X notify=0x%02X mps=%u fifo_start=%u\n",
           (unsigned)ctx->ep_in, (unsigned)ctx->ep_out,
           (unsigned)ctx->ep_notify, (unsigned)ctx->mps, (unsigned)(*fifo_addr));
}

static bool mtp_handle_class_request(const usb_setup_t *setup, void *arg)
{
    musb_mtp_async_ctx_t * const ctx = (musb_mtp_async_ctx_t *)arg;
    const uint8_t recipient = setup->bmRequestType & 0x1FU;

    if (recipient == 0x01U && (uint8_t)(setup->wIndex & 0xFFU) != ctx->iface_num)
    {
        return false;
    }

    switch (setup->bRequest)
    {
    case MTP_REQ_CANCEL:
        return ep0_start_rx(setup, ctx->ep0_buf, (uint16_t)sizeof(ctx->ep0_buf),
                            on_ep0_cancel_rx_isr, ctx);

    case MTP_REQ_RESET:
        ctx->session_open = false;
        ctx->cancelled = false;
        ctx->state = MTP_STATE_IDLE;
        ctx->pending_op = 0U;
        post_event(ctx, MTP_EVT_RESET);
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

static void mtp_reset_isr(void *arg)
{
    musb_mtp_async_ctx_t * const ctx = (musb_mtp_async_ctx_t *)arg;

    ctx->session_open = false;
    ctx->cancelled = false;
    ctx->state = MTP_STATE_IDLE;
    ctx->pending_op = 0U;
    post_event(ctx, MTP_EVT_DEINIT);
}

static const musb_func_vtable_t k_mtp_async_vtable = {
    .name                 = "mtp",
    .configure_endpoints  = mtp_configure_endpoints,
    .handle_class_request = mtp_handle_class_request,
    .set_interface        = NULL,
    .reset                = mtp_reset_isr
};

void mtp_set_wake_callback(mtp_wake_cb_t cb, void *wake_ctx)
{
    IRQL_t old_irql;

    IRQLSPIN_LOCK_YIELD(&g_mtp.lock, &old_irql, USBSYS_IRQL);
    g_mtp.wake_cb = cb;
    g_mtp.wake_ctx = wake_ctx;
    IRQLSPIN_UNLOCK(&g_mtp.lock, old_irql);
}

void mtp_debug_dump_tx_ep(uint8_t ep_num);

static void mtp_task_poll(void * ctx)
{
	musb_mtp_async_ctx_t * const mtp = (musb_mtp_async_ctx_t *) ctx;
    IRQL_t old_irql;
    uint32_t evts;
    uint32_t rx_len;
    uint32_t cancel_phase;

    IRQLSPIN_LOCK_YIELD(&mtp->lock, &old_irql, USBSYS_IRQL);
    //mtp_debug_dump_tx_ep(mtp->ep_in);
    evts = mtp->pending_events;
    mtp->pending_events = MTP_EVT_NONE;
    rx_len = mtp->pending_rx_len;
    cancel_phase = mtp->pending_cancel_phase;
    IRQLSPIN_UNLOCK(&mtp->lock, old_irql);

    if (evts == MTP_EVT_NONE)
    {
        return;
    }

    if ((evts & MTP_EVT_DEINIT) != 0U)
    {
        if (mtp->ops && mtp->ops->DeInit)
        {
            (void)mtp->ops->DeInit();
        }
    }

    if ((evts & MTP_EVT_RESET) != 0U)
    {
        if (mtp->ops && mtp->ops->Cancel)
        {
            mtp->ops->Cancel(0U);
        }
        arm_rx(mtp);
    }

    if ((evts & MTP_EVT_INIT) != 0U)
    {
        if (mtp->ops && mtp->ops->Init)
        {
            (void)mtp->ops->Init();
        }
        arm_rx(mtp);
    }

    if ((evts & MTP_EVT_CANCEL) != 0U)
    {
        if (mtp->ops && mtp->ops->Cancel)
        {
            mtp->ops->Cancel(cancel_phase);
        }
    }

    if ((evts & MTP_EVT_RX_DONE) != 0U)
    {
        process_rx_done_task(mtp, rx_len);
    }

    if ((evts & MTP_EVT_TX_DONE) != 0U)
    {
        process_tx_done_task(mtp);
    }
}

void mtp_register(musb_dev_t *dev,
                  uint8_t iface_num,
                  uint8_t ep_in,
                  uint8_t ep_out,
                  uint8_t ep_notify,
                  const musb_mtp_ops_t *ops)
{
    mtp_wake_cb_t saved_cb = g_mtp.wake_cb;
    void *saved_ctx = g_mtp.wake_ctx;

    memset(&g_mtp, 0, sizeof(g_mtp));
    g_mtp.lock = (LCLSPINLOCK_t)IRQLSPINLOCK_INIT;
    g_mtp.wake_cb = saved_cb;
    g_mtp.wake_ctx = saved_ctx;
    g_mtp.dev = dev;
    g_mtp.iface_num = iface_num;
    g_mtp.ep_in = ep_in;
    g_mtp.ep_out = ep_out;
    g_mtp.ep_notify = ep_notify;
    g_mtp.mps = 512U;
    g_mtp.ops = ops;
    musb_register_function(dev, &g_mtp.node, &k_mtp_async_vtable, &g_mtp);
	dpcobj_initialize(& g_mtp.dpc_mainloop, mtp_task_poll, & g_mtp, "mtp_mainloop");
	board_dpc_addentry(& g_mtp.dpc_mainloop, board_dpc_coreid());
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
