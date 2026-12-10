/*
 * musb_ncm.c
 * USB CDC-NCM implementation with ncm_inst_t context
 */

#include "hardware.h"
#if (CPUSTYLE_ALLWINNER) && WITHUSBHW && defined (WITHUSBHW_DEVICE) && ! (WITHTINYUSB && CFG_TUD_ENABLED)
#if WITHUSBCDCNCM
#include "buffers.h"
#include "formats.h"
#include "usbd_def.h"
#include "src/usb/usb200.h"
#include "src/usb/usbch9.h"
#include "musb_ncm.h"
#include <string.h>

/* Class-Specific Request Codes for Ethernet & NCM subclasses */
#define NCM_REQ_SET_ETHERNET_PM_FILTER      0x41U
#define NCM_REQ_GET_ETHERNET_PM_FILTER      0x42U
#define NCM_REQ_SET_ETHERNET_PACKET_FILTER  0x43U
#define NCM_REQ_GET_ETHERNET_STATISTIC      0x44U
#define NCM_REQ_GET_NTB_PARAMETERS          0x80U
#define NCM_REQ_GET_NET_ADDRESS             0x81U
#define NCM_REQ_SET_NET_ADDRESS             0x82U
#define NCM_REQ_GET_NTB_FORMAT              0x83U
#define NCM_REQ_SET_NTB_FORMAT              0x84U
#define NCM_REQ_GET_NTB_INPUT_SIZE          0x85U
#define NCM_REQ_SET_NTB_INPUT_SIZE          0x86U
#define NCM_REQ_GET_MAX_DATAGRAM_SIZE       0x87U
#define NCM_REQ_SET_MAX_DATAGRAM_SIZE       0x88U
#define NCM_REQ_GET_CRC_MODE                0x89U
#define NCM_REQ_SET_CRC_MODE                0x8AU

/* CDC Notification Codes */
#define NCM_NOTIF_NETWORK_CONNECTION        0x00U
#define NCM_NOTIF_RESPONSE_AVAILABLE        0x01U
#define NCM_NOTIF_CONNECTION_SPEED_CHANGE   0x2AU

#define NTB_DATAGRAM_ALIGNMENT              4U

typedef struct __attribute__((packed)) {
    uint32_t dwSignature;
    uint16_t wHeaderLength;
    uint16_t wSequence;
    uint16_t wBlockLength;
    uint16_t wNdpIndex;
} nth16_t;

typedef struct __attribute__((packed)) {
    uint16_t wDatagramIndex;
    uint16_t wDatagramLength;
} ndp16_datagram_t;

typedef struct __attribute__((packed)) {
    uint32_t dwSignature;
    uint16_t wLength;
    uint16_t wNextNdpIndex;
    ndp16_datagram_t datagram[];
} ndp16_t;

static LCLSPINLOCK_t ncmlock = IRQLSPINLOCK_INIT;
static ncm_inst_t g_ncm_inst_storage;
static ncm_inst_t * volatile g_ncm_inst = NULL;
static void ncm_ep_notify_cb(uint8_t ep_num, uint32_t sent_len, void *ctx);

static size_t alignup4(size_t v)
{
    return (v + NTB_DATAGRAM_ALIGNMENT - 1U) / NTB_DATAGRAM_ALIGNMENT * NTB_DATAGRAM_ALIGNMENT;
}

static void ncm_send_link_notifications(ncm_inst_t *ncm)
{
    if (!ncm->endpoints_ready || musb_get_current_config() == 0)
    {
        return;
    }

    if (ncm->notify_step == 0)
    {
        /* 1. NETWORK_CONNECTION (8 bytes, wValue = 1: Connected) */
        ncm->notify_buf[0] = 0xA1;
        ncm->notify_buf[1] = NCM_NOTIF_NETWORK_CONNECTION;
        USBD_poke_u16(&ncm->notify_buf[2], 1U);
        USBD_poke_u16(&ncm->notify_buf[4], ncm->ctrl_iface);
        USBD_poke_u16(&ncm->notify_buf[6], 0U);

        if (usb_bulk_transmit(ncm->ep_notify, ncm->notify_buf, 8, false, ncm_ep_notify_cb, ncm))
        {
            ncm->notify_step = 1;
        }
    }
    else if (ncm->notify_step == 1)
    {
        /* 2. CONNECTION_SPEED_CHANGE (8-byte header + 8-byte payload: DL/UL bitrates) */
        const uint32_t speed_bps = musb_is_high_speed() ? 480000000UL : 12000000UL;
        ncm->notify_buf[0] = 0xA1;
        ncm->notify_buf[1] = NCM_NOTIF_CONNECTION_SPEED_CHANGE;
        USBD_poke_u16(&ncm->notify_buf[2], 0U);
        USBD_poke_u16(&ncm->notify_buf[4], ncm->ctrl_iface);
        USBD_poke_u16(&ncm->notify_buf[6], 8U);
        USBD_poke_u32(&ncm->notify_buf[8],  speed_bps); /* DLBitRate */
        USBD_poke_u32(&ncm->notify_buf[12], speed_bps); /* ULBitRate */

        if (usb_bulk_transmit(ncm->ep_notify, ncm->notify_buf, 16, false, ncm_ep_notify_cb, ncm))
        {
            ncm->notify_step = 2;
        }
    }
}

static void ncm_parse(ncm_inst_t *ncm, const uint8_t *data, unsigned length)
{
    if (length < sizeof(nth16_t))
    {
        return;
    }

    unsigned index = 0;
    if (USBD_peek_u32_BE(data) == 0x4E434D48UL) /* "NCMH" */
    {
        index = USBD_peek_u16(data + offsetof(nth16_t, wNdpIndex));
    }
    else
    {
        return;
    }

    while (index != 0 && (index + sizeof(ndp16_t)) <= length)
    {
        const uint8_t * const h2 = data + index;
        const uint32_t sig = USBD_peek_u32_BE(h2);
        if (sig != 0x4E434D30UL && sig != 0x4E434D31UL) /* "NCM0" or "NCM1" */
        {
            break;
        }

        const uint16_t ndp_len = USBD_peek_u16(h2 + offsetof(ndp16_t, wLength));
        if (ndp_len < sizeof(ndp16_t) || (index + ndp_len) > length)
        {
            break;
        }

        const unsigned max_entries = (ndp_len - sizeof(ndp16_t)) / sizeof(ndp16_datagram_t);
        for (unsigned datagram = 0; datagram < max_entries; ++datagram)
        {
            const uint16_t dg_idx = USBD_peek_u16(h2 + offsetof(ndp16_t, datagram[datagram].wDatagramIndex));
            const uint16_t dg_len = USBD_peek_u16(h2 + offsetof(ndp16_t, datagram[datagram].wDatagramLength));
            if (dg_idx == 0 || dg_len == 0)
            {
                break;
            }
            if ((uint32_t)dg_idx + (uint32_t)dg_len <= length && ncm->rx_proc != NULL)
            {
                ncm->rx_proc(data + dg_idx, (int)dg_len);
            }
        }

        index = USBD_peek_u16(h2 + offsetof(ndp16_t, wNextNdpIndex));
    }
}

static void ncm_ep_in_cb(uint8_t ep_num, uint32_t sent_len, void *ctx)
{
    (void)ep_num;
    (void)sent_len;
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL)
    {
        return;
    }

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
    ncm->can_xmit = true;
    IRQLSPIN_UNLOCK(&ncmlock, oldIrql);
}

static void ncm_ep_notify_cb(uint8_t ep_num, uint32_t sent_len, void *ctx)
{
    (void)ep_num;
    (void)sent_len;
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL)
    {
        return;
    }

    if (ncm->notify_step == 1)
    {
        ncm_send_link_notifications(ncm);
    }
}

static void ncm_ep_out_cb(uint8_t ep_num, uint8_t *buf, uint32_t recv_len, void *ctx)
{
    (void)ep_num;
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL)
    {
        return;
    }

    if (recv_len > 0)
    {
        ncm_parse(ncm, buf, (unsigned)recv_len);
    }

    if (ncm->endpoints_ready && ncm->data_alt_setting == 1 && musb_get_current_config() != 0)
    {
        usb_bulk_receive(ncm->ep_out, ncm->rx_buffer, sizeof(ncm->rx_buffer), ncm_ep_out_cb, ncm);
    }
}

static void on_ncm_set_input_size_rx(uint8_t *buf, uint16_t len, void *ctx)
{
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL || len < 4)
    {
        return;
    }
    const uint32_t req_size = USBD_peek_u32(buf);
    if (req_size >= 2048U && req_size <= MUSB_NCM_IN_NTB_MAX_SIZE)
    {
        ncm->max_in_ntb_size = req_size;
    }
}

bool ncm_handle_class_request(const usb_setup_t *setup, void *ctx)
{
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL || setup == NULL)
    {
        return false;
    }

    const uint8_t ifc = (uint8_t)(setup->wIndex & 0xFF);
    if (ifc != ncm->ctrl_iface && ifc != ncm->data_iface)
    {
        return false;
    }

    switch (setup->bRequest)
    {
        case NCM_REQ_GET_NTB_PARAMETERS:
            return ep0_start_tx(setup, &ncm->ntb_params, sizeof(ncm->ntb_params));

        case NCM_REQ_GET_NTB_INPUT_SIZE:
            USBD_poke_u32(ncm->ep0_buf, ncm->max_in_ntb_size);
            return ep0_start_tx(setup, ncm->ep0_buf, 4);

        case NCM_REQ_SET_NTB_INPUT_SIZE:
            if (setup->wLength >= 4)
            {
                return ep0_start_rx(setup, ncm->ep0_buf, sizeof(ncm->ep0_buf), on_ncm_set_input_size_rx, ncm);
            }
            return true;

        case NCM_REQ_GET_NTB_FORMAT:
            USBD_poke_u16(ncm->ep0_buf, 0x0000U); /* 16-bit NTB format */
            return ep0_start_tx(setup, ncm->ep0_buf, 2);

        case NCM_REQ_SET_NTB_FORMAT:
            return (setup->wValue == 0x0000U); /* Support 16-bit NTB only */

        case NCM_REQ_GET_MAX_DATAGRAM_SIZE:
            USBD_poke_u16(ncm->ep0_buf, ncm->max_datagram_size);
            return ep0_start_tx(setup, ncm->ep0_buf, 2);

        case NCM_REQ_SET_MAX_DATAGRAM_SIZE:
            if (setup->wLength >= 2)
            {
                return ep0_start_rx(setup, ncm->ep0_buf, sizeof(ncm->ep0_buf), NULL, ncm);
            }
            return true;

        case NCM_REQ_GET_CRC_MODE:
            USBD_poke_u16(ncm->ep0_buf, 0x0000U); /* CRCs are not appended */
            return ep0_start_tx(setup, ncm->ep0_buf, 2);

        case NCM_REQ_SET_CRC_MODE:
            return (setup->wValue == 0x0000U);

        case NCM_REQ_SET_ETHERNET_PACKET_FILTER:
            ncm->packet_filter = setup->wValue;
            if (ncm->notify_step == 0)
            {
                ncm_send_link_notifications(ncm);
            }
            return true;

        case NCM_REQ_SET_ETHERNET_PM_FILTER:
        case NCM_REQ_GET_ETHERNET_PM_FILTER:
        case NCM_REQ_GET_ETHERNET_STATISTIC:
            return true;

        default:
            return false;
    }
}

void ncm_set_interface(ncm_inst_t *ncm, uint8_t iface_num, uint8_t alt_setting)
{
    if (ncm == NULL || iface_num != ncm->data_iface)
    {
        return;
    }

    ncm->data_alt_setting = alt_setting;

    if (alt_setting == 1)
    {
        IRQL_t oldIrql;
        IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
        ncm->can_xmit    = true;
        ncm->tx_seq_num  = 0;
        ncm->notify_step = 0;
        IRQLSPIN_UNLOCK(&ncmlock, oldIrql);

        if (!usb_bulk_rx_busy(ncm->ep_out))
        {
            usb_bulk_receive(ncm->ep_out, ncm->rx_buffer, sizeof(ncm->rx_buffer), ncm_ep_out_cb, ncm);
        }
        ncm_send_link_notifications(ncm);
    }
    else
    {
        IRQL_t oldIrql;
        IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
        ncm->can_xmit    = false;
        ncm->notify_step = 0;
        IRQLSPIN_UNLOCK(&ncmlock, oldIrql);
    }
}

void ncm_reset_state(void *ctx)
{
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL)
    {
        return;
    }

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
    ncm->can_xmit         = false;
    ncm->endpoints_ready  = false;
    ncm->data_alt_setting = 0;
    ncm->tx_seq_num       = 0;
    ncm->notify_step      = 0;
    IRQLSPIN_UNLOCK(&ncmlock, oldIrql);
}

void ncm_init_instance(ncm_inst_t *ncm, uint8_t ctrl_iface, uint8_t data_iface,
                       uint8_t ep_in, uint8_t ep_out, uint8_t ep_notify)
{
    memset(ncm, 0, sizeof(*ncm));
    ncm->ctrl_iface        = ctrl_iface;
    ncm->data_iface        = data_iface;
    ncm->ep_in             = ep_in     & 0x0F;
    ncm->ep_out            = ep_out    & 0x0F;
    ncm->ep_notify         = ep_notify & 0x0F;
    ncm->max_in_ntb_size   = MUSB_NCM_IN_NTB_MAX_SIZE;
    ncm->max_datagram_size = NIC_MTU + 14U;

    ncm->ntb_params.wLength                 = sizeof(ncm_ntb_params_t);
    ncm->ntb_params.bmNtbFormatsSupported   = 0x0001U; /* 16-bit NTB supported */
    ncm->ntb_params.dwNtbInMaxSize          = MUSB_NCM_IN_NTB_MAX_SIZE;
    ncm->ntb_params.wNdbInDivisor           = 4U;
    ncm->ntb_params.wNdbInPayloadRemainder  = 0U;
    ncm->ntb_params.wNdbInAlignment         = 4U;
    ncm->ntb_params.wReserved               = 0U;
    ncm->ntb_params.dwNtbOutMaxSize         = MUSB_NCM_OUT_NTB_MAX_SIZE;
    ncm->ntb_params.wNdbOutDivisor          = 4U;
    ncm->ntb_params.wNdbOutPayloadRemainder = 0U;
    ncm->ntb_params.wNdbOutAlignment        = 4U;
    ncm->ntb_params.wNtbOutMaxDatagrams     = 0U;

    g_ncm_inst = ncm;
}

void ncm_configure_endpoints(uint16_t *addr, void *ctx)
{
    ncm_inst_t * const ncm = (ncm_inst_t *)ctx;
    if (ncm == NULL)
    {
        return;
    }

    const uint16_t bulk_mps = musb_is_high_speed() ? 512U : 64U;
    const uint8_t  bulk_sz  = (bulk_mps == 512U) ? FIFO_SZ_512 : FIFO_SZ_64;

    usb_ep_in_open(ncm->ep_in, bulk_mps, *addr, bulk_sz, false);
    *addr = musb_fifo_alloc_next(*addr, bulk_mps, false);

    usb_ep_out_open(ncm->ep_out, bulk_mps, *addr, bulk_sz, false);
    *addr = musb_fifo_alloc_next(*addr, bulk_mps, false);

    usb_ep_in_open(ncm->ep_notify, USBD_CDCNCM_NOTIFY_SIZE, *addr, FIFO_SZ_32, false);
    *addr = musb_fifo_alloc_next(*addr, USBD_CDCNCM_NOTIFY_SIZE, false);

    ncm->endpoints_ready  = true;
    ncm->data_alt_setting = 0;
    ncm->can_xmit         = false;
    ncm->notify_step      = 0;
}

static void ncm_set_interface_cb(uint8_t iface_num, uint8_t alt_setting, void *ctx)
{
    ncm_set_interface((ncm_inst_t *)ctx, iface_num, alt_setting);
}

static const musb_func_vtable_t g_ncm_vtable = {
    .name                 = "CDC-NCM",
    .configure_endpoints  = ncm_configure_endpoints,
    .handle_class_request = ncm_handle_class_request,
    .set_interface        = ncm_set_interface_cb,
    .reset                = ncm_reset_state,
};

void ncm_register(musb_dev_t *dev, uint8_t ctrl_iface, uint8_t data_iface,
                  uint8_t ep_in, uint8_t ep_out, uint8_t ep_notify)
{
    ncm_inst_t * const ncm = &g_ncm_inst_storage;
    ncm_init_instance(ncm, ctrl_iface, data_iface, ep_in, ep_out, ep_notify);
    musb_register_function(dev, &ncm->node, &g_ncm_vtable, ncm);
}

/* ============================================================================
 * Network interface API (LwIP / NIC bridge)
 * ============================================================================ */

void nic_initialize(struct netif *netif)
{
    (void)netif;
    ncm_inst_t * const ncm = g_ncm_inst;
    if (ncm != NULL)
    {
        ncm->rx_proc = nic_on_packet;
    }
}

int nic_can_send(void)
{
    ncm_inst_t * const ncm = g_ncm_inst;
    if (ncm == NULL || !ncm->endpoints_ready || ncm->data_alt_setting != 1)
    {
        return 0;
    }

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
    const int outcome = (ncm->can_xmit && !usb_bulk_tx_busy(ncm->ep_in)) ? 1 : 0;
    IRQLSPIN_UNLOCK(&ncmlock, oldIrql);

    return outcome;
}

void nic_send(const uint8_t *data, int size)
{
    ncm_inst_t * const ncm = g_ncm_inst;
    if (ncm == NULL || data == NULL || size <= 0)
    {
        return;
    }

    const size_t header_size = sizeof(nth16_t) + offsetof(ndp16_t, datagram[2]);
    if ((size_t)size > (ncm->max_in_ntb_size - header_size))
    {
        return;
    }

    IRQL_t oldIrql;
    IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
    if (!ncm->endpoints_ready || ncm->data_alt_setting != 1 || !ncm->can_xmit || usb_bulk_tx_busy(ncm->ep_in))
    {
        IRQLSPIN_UNLOCK(&ncmlock, oldIrql);
        return;
    }
    ncm->can_xmit = false;
    const uint16_t seq = ncm->tx_seq_num++;
    IRQLSPIN_UNLOCK(&ncmlock, oldIrql);

    const uint16_t packet_size = (uint16_t)size;
    const uint16_t block_len   = (uint16_t)alignup4(header_size + packet_size);

    memset(ncm->tx_buffer, 0, block_len);
    memcpy(ncm->tx_buffer + header_size, data, packet_size);

    uint8_t *parser = ncm->tx_buffer;

    /* NTH16 header */
    USBD_poke_u32(parser + offsetof(nth16_t, dwSignature),   0x484D434EUL); /* "NCMH" */
    USBD_poke_u16(parser + offsetof(nth16_t, wHeaderLength), sizeof(nth16_t));
    USBD_poke_u16(parser + offsetof(nth16_t, wSequence),     seq);
    USBD_poke_u16(parser + offsetof(nth16_t, wBlockLength),  block_len);
    USBD_poke_u16(parser + offsetof(nth16_t, wNdpIndex),     sizeof(nth16_t));

    parser += sizeof(nth16_t);

    /* NDP16 header ("NCM0" without CRC32) */
    USBD_poke_u32_BE(parser + offsetof(ndp16_t, dwSignature),                 0x4E434D30UL);
    USBD_poke_u16(parser    + offsetof(ndp16_t, wLength),                     offsetof(ndp16_t, datagram[2]));
    USBD_poke_u16(parser    + offsetof(ndp16_t, wNextNdpIndex),               0x0000U);
    USBD_poke_u16(parser    + offsetof(ndp16_t, datagram[0].wDatagramIndex),  (uint16_t)header_size);
    USBD_poke_u16(parser    + offsetof(ndp16_t, datagram[0].wDatagramLength), packet_size);
    USBD_poke_u16(parser    + offsetof(ndp16_t, datagram[1].wDatagramIndex),  0x0000U);
    USBD_poke_u16(parser    + offsetof(ndp16_t, datagram[1].wDatagramLength), 0x0000U);

    if (!usb_bulk_transmit(ncm->ep_in, ncm->tx_buffer, block_len, true, ncm_ep_in_cb, ncm))
    {
        IRQLSPIN_LOCK_YIELD(&ncmlock, &oldIrql, USBSYS_IRQL);
        ncm->can_xmit = true;
        IRQLSPIN_UNLOCK(&ncmlock, oldIrql);
    }
}

#endif /* WITHUSBCDCNCM */
#endif

