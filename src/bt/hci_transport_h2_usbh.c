/*
 * hci_transport_h2_usbh.c
 * HCI Transport API implementation for EHCI/OHCI USB Host Stack
 */

#include "hardware.h"

#if WITHUSEUSBBT

#define BTSTACK_FILE__ "hci_transport_h2_usbh.c"

#include <stddef.h>
#include <string.h>
#include "formats.h"
#include "src/ehci/usbh_bt.h"
#include "hci_transport_h2_usbh.h"
#include "bluetooth.h"
#include "btstack_debug.h"
#include "btstack_run_loop.h"
#include "btstack_run_loop_embedded.h"

#define USBH_BT_RX_QUEUE_DEPTH      8U
#define USBH_BT_RX_MAX_PACKET_SIZE  1024U

typedef struct {
    uint8_t  packet_type;
    uint16_t size;
    uint8_t  data[USBH_BT_RX_MAX_PACKET_SIZE];
} usbh_bt_rx_slot_t;

static void (*packet_handler)(uint8_t packet_type, uint8_t *packet, uint16_t size) = NULL;
static btstack_data_source_t transport_data_source;

/* Lock-free SPSC ring queue (Producer: EHCI IRQ, Consumer: BTstack RunLoop) */
static usbh_bt_rx_slot_t g_rx_queue[USBH_BT_RX_QUEUE_DEPTH];
static volatile uint8_t  g_rx_head = 0U;
static volatile uint8_t  g_rx_tail = 0U;
static volatile uint8_t  g_tx_done_pending = 0U;
static uint32_t          g_sco_sample_rate = 8000U;
static uint16_t          g_sco_conn_handle = 0U;

static void usbh_bt_enqueue_rx(uint8_t packet_type, const uint8_t *buf, uint32_t len)
{
    if (buf == NULL || len == 0 || len > USBH_BT_RX_MAX_PACKET_SIZE)
    {
        return;
    }

    const uint8_t head = g_rx_head;
    const uint8_t next = (uint8_t)((head + 1U) % USBH_BT_RX_QUEUE_DEPTH);
    if (next == g_rx_tail)
    {
        /* Queue full */
        return;
    }

    g_rx_queue[head].packet_type = packet_type;
    g_rx_queue[head].size        = (uint16_t)len;
    memcpy(g_rx_queue[head].data, buf, len);
    __DMB();
    g_rx_head = next;

    /* Wake up btstack_run_loop_embedded_execute_once() to poll DATA_SOURCE_CALLBACK_POLL */
    btstack_run_loop_poll_data_sources_from_irq();
}

void usbh_bt_on_cmd_sent(void)
{
    g_tx_done_pending = 1U;
    __DMB();
    btstack_run_loop_poll_data_sources_from_irq();
}

void usbh_bt_on_acl_sent(void)
{
    g_tx_done_pending = 1U;
    __DMB();
    btstack_run_loop_poll_data_sources_from_irq();
}

void usbh_bt_on_hci_event(const uint8_t *evt, uint32_t len)
{
    usbh_bt_enqueue_rx(HCI_EVENT_PACKET, evt, len);
}

void usbh_bt_on_acl_rx(const uint8_t *acl, uint32_t len)
{
    usbh_bt_enqueue_rx(HCI_ACL_DATA_PACKET, acl, len);
}

/* BTstack RunLoop poll handler (User-mode context) */
static void hci_transport_usbh_process(btstack_data_source_t *ds, btstack_data_source_callback_type_t callback_type)
{
    (void)ds;
    if (callback_type != DATA_SOURCE_CALLBACK_POLL || packet_handler == NULL)
    {
        return;
    }

    if (g_tx_done_pending)
    {
        g_tx_done_pending = 0U;
        __DMB();
        static const uint8_t packet_sent_event[] = { HCI_EVENT_TRANSPORT_PACKET_SENT, 0 };
        packet_handler(HCI_EVENT_PACKET, (uint8_t *)packet_sent_event, sizeof(packet_sent_event));
    }

    while (g_rx_tail != g_rx_head)
    {
        const uint8_t tail = g_rx_tail;
        usbh_bt_rx_slot_t * const slot = &g_rx_queue[tail];

        /* Intercept Synchronous Connection events to activate/stop Zero-Copy SCO DMA */
        if (slot->packet_type == HCI_EVENT_PACKET && slot->size >= 5U)
        {
            if (slot->data[0] == HCI_EVENT_SYNCHRONOUS_CONNECTION_COMPLETE && slot->data[2] == 0x00U)
            {
                g_sco_conn_handle = ((uint16_t)slot->data[3] | ((uint16_t)slot->data[4] << 8)) & 0x0FFFU;
                usbh_bt_configure_sco(g_sco_conn_handle, g_sco_sample_rate, true, 1U);
            }
            else if (slot->data[0] == HCI_EVENT_DISCONNECTION_COMPLETE && slot->data[2] == 0x00U)
            {
                const uint16_t disc_handle = ((uint16_t)slot->data[3] | ((uint16_t)slot->data[4] << 8)) & 0x0FFFU;
                if (disc_handle == g_sco_conn_handle)
                {
                    g_sco_conn_handle = 0U;
                }
                usbh_bt_on_handle_disconnected(disc_handle);
            }
        }

        packet_handler(slot->packet_type, slot->data, slot->size);
        __DMB();
        g_rx_tail = (uint8_t)((tail + 1U) % USBH_BT_RX_QUEUE_DEPTH);
    }
}

static void hci_transport_usbh_init(const void *transport_config)
{
    (void)transport_config;
    g_rx_head         = 0U;
    g_rx_tail         = 0U;
    g_tx_done_pending = 0U;
    g_sco_sample_rate = 8000U;
    g_sco_conn_handle = 0U;
    log_info("hci_transport_h2_usbh_init");
}

static int hci_transport_usbh_open(void)
{
    btstack_run_loop_set_data_source_handler(&transport_data_source, &hci_transport_usbh_process);
    btstack_run_loop_enable_data_source_callbacks(&transport_data_source, DATA_SOURCE_CALLBACK_POLL);
    btstack_run_loop_add_data_source(&transport_data_source);
    return 0;
}

static int hci_transport_usbh_close(void)
{
    btstack_run_loop_disable_data_source_callbacks(&transport_data_source, DATA_SOURCE_CALLBACK_POLL);
    btstack_run_loop_remove_data_source(&transport_data_source);
    return 0;
}

static void hci_transport_usbh_register_packet_handler(void (*handler)(uint8_t packet_type, uint8_t *packet, uint16_t size))
{
    packet_handler = handler;
}

static int hci_transport_usbh_can_send_now(uint8_t packet_type)
{
    switch (packet_type)
    {
        case HCI_COMMAND_DATA_PACKET:
            return usbh_bt_can_send_cmd() ? 1 : 0;
        case HCI_ACL_DATA_PACKET:
            return usbh_bt_can_send_acl() ? 1 : 0;
        default:
            return 0;
    }
}

static int hci_transport_usbh_send_packet(uint8_t packet_type, uint8_t *packet, int size)
{
    if (packet == NULL || size <= 0)
    {
        return -1;
    }

    switch (packet_type)
    {
        case HCI_COMMAND_DATA_PACKET:
            return usbh_bt_send_cmd(packet, (uint16_t)size) ? 0 : -1;
        case HCI_ACL_DATA_PACKET:
            return usbh_bt_send_acl(packet, (uint16_t)size) ? 0 : -1;
        case HCI_SCO_DATA_PACKET:
            /* SCO audio is streamed directly via zero-copy DMA ring */
            g_tx_done_pending = 1U;
            return 0;
        default:
            break;
    }
    return -1;
}

static void hci_transport_usbh_set_sco_config(uint16_t voice_setting, int num_connections)
{
    /* Detect 16 kHz transparent/mSBC (Air coding 0x03) vs 8 kHz CVSD (0x00) */
    g_sco_sample_rate = ((voice_setting & 0x0003U) == 0x0003U) ? 16000U : 8000U;
    PRINTF("hci_transport_usbh_set_sco_config: voice=0x%04X sr=%lu num_conn=%d\n",
           (unsigned)voice_setting, (unsigned long)g_sco_sample_rate, num_connections);

    if (num_connections == 0 || g_sco_conn_handle != 0U)
    {
        usbh_bt_configure_sco(g_sco_conn_handle, g_sco_sample_rate, true, (uint8_t)num_connections);
    }
}

const hci_transport_t * hci_transport_h2_usbh_instance(void)
{
    static const hci_transport_t instance = {
        /* const char * name; */                                        "H2_USBH",
        /* void   (*init) (const void *transport_config); */            &hci_transport_usbh_init,
        /* int    (*open)(void); */                                     &hci_transport_usbh_open,
        /* int    (*close)(void); */                                    &hci_transport_usbh_close,
        /* void   (*register_packet_handler)(void (*handler)(...); */   &hci_transport_usbh_register_packet_handler,
        /* int    (*can_send_packet_now)(uint8_t packet_type); */       &hci_transport_usbh_can_send_now,
        /* int    (*send_packet)(...); */                               &hci_transport_usbh_send_packet,
        /* int    (*set_baudrate)(uint32_t baudrate); */                NULL,
        /* void   (*reset_link)(void); */                               NULL,
        /* void   (*set_sco_config)(uint16_t voice_setting, int num_connections); */ &hci_transport_usbh_set_sco_config,
    };
    return &instance;
}

#endif /* WITHUSEUSBBT */
