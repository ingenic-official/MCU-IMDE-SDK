/**
 * @file im_ble_skw6621.c
 * @brief SKW6621 BLE backend on the SeekWave dual-mode BTstack host.
 *
 * The SKW6621 has no separate BLE-only stack any more: libbtstack_swt.a
 * carries a dual-mode (BR/EDR + BLE) BTstack host, so classic Bluetooth and
 * BLE share one controller, one HCI transport and one host task.
 *
 * Threading rules come from btstack_port.h: everything after power-on must run
 * on the BTstack host task.  The application-facing im_ble_ops_t therefore
 * only latches state and posts a wake-up through
 * swtbt_stack_demo_dispatch_post(); GAP/GATT/ATT calls stay on the host task.
 * The notification payload is kept in a locked ring in this file because the
 * vendor dispatch message is limited to 32 bytes.
 *
 * im_ble_skw6621_stack_init() is called from swtbt_stack_demos_init() on the
 * host task before HCI power-on.  It installs the ATT database (only one can
 * exist, so the vendor GATT demos are excluded when this file is built) and
 * the advertising data.
 */

#include "im_ble.h"
#include "im_ble_skw6621.h"

#include <stdio.h>
#include <string.h>

#include <os/mutex.h>
#include <os/thread.h>

#include "im_log.h"

#include "btstack.h"
#include "btstack_config.h"
#include "hci_cmd.h"

#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "skw6621_bt_id.h"
#include "swtbt_stack_host.h"

#define SKW_BLE_NOTIFY_MAX 512U
/* One slot is always kept free to distinguish empty from full. */
#define SKW_BLE_NOTIFY_DEPTH 3U
#define SKW_BLE_ADV_INTERVAL 0x0030U
#define SKW_BLE_INIT_TIMEOUT_MS 2000U
#define SKW_BLE_INIT_RETRY_MS 10U

/* --------------------------------------------------------------------------
 *  ATT database
 * -------------------------------------------------------------------------- */

/*
 * The SeekWave BTstack SDK does not ship att_db_util.h or compile_gatt.py:
 * the only database format it consumes is the generated binary array used by
 * the vendor gatt_counter demo
 * (bt_demo/bt_demo/app/demo/gatt_server/gatt_counter.h).  This file is the
 * hand-maintained equivalent, so every length field must be kept in sync with
 * the attribute bytes.
 *
 * Binary attribute record:
 *
 *     u16 total_size   (including these two size bytes)
 *     u16 flags        (ATT_PROPERTY_* + ATT_PROPERTY_UUID128)
 *     u16 handle
 *     u16 uuid         (attribute type, 0x2800/0x2803/0x2902 or a 16-bit UUID)
 *     ... value        (16-bit UUID or the 16-byte little-endian UUID128)
 *
 * The database starts with a version byte and ends with 0x00 0x00.
 *
 * Equivalent GATT definition:
 *
 *     service 0x1800 (GAP) {
 *         characteristic 0x2A00 (Device Name, read) { advertising name }
 *     }
 *     service 4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E {
 *         characteristic 4A5A0002-B5A3-F393-E0A9-E50E24DCCA9E
 *             (write, write-without-response)
 *         characteristic 4A5A0003-B5A3-F393-E0A9-E50E24DCCA9E
 *             (read, notify)
 *     }
 */

/* ATT handles used by the read, write and notification callbacks. */
#define ATT_CHARACTERISTIC_GAP_DEVICE_NAME_01_VALUE_HANDLE 0x0003
#define ATT_CHARACTERISTIC_PROV_RX_01_VALUE_HANDLE         0x0006
#define ATT_CHARACTERISTIC_PROV_TX_01_VALUE_HANDLE         0x0008
#define ATT_CHARACTERISTIC_PROV_TX_01_CLIENT_CONFIGURATION_HANDLE 0x0009

static const uint8_t skw_ble_profile_data[] = {
    /* ATT DB version */
    1,

    /* 0x0001 PRIMARY_SERVICE-GAP_SERVICE (0x1800) */
    0x0a, 0x00, 0x02, 0x00, 0x01, 0x00, 0x00, 0x28, 0x00, 0x18,
    /* 0x0002 CHARACTERISTIC-GAP_DEVICE_NAME - READ */
    0x0d, 0x00, 0x02, 0x00, 0x02, 0x00, 0x03, 0x28, 0x02, 0x03, 0x00,
    0x00, 0x2a,
    /* 0x0003 VALUE CHARACTERISTIC-GAP_DEVICE_NAME - DYNAMIC, supplied by
     * att_read_callback() with the same name as the advertising data */
    0x08, 0x00, 0x02, 0x01, 0x03, 0x00, 0x00, 0x2a,

    /* 0x0004 PRIMARY_SERVICE-4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E */
    0x18, 0x00, 0x02, 0x00, 0x04, 0x00, 0x00, 0x28,
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x5a, 0x4a,
    /* 0x0005 CHARACTERISTIC-PROV_RX - WRITE | WRITE_WITHOUT_RESPONSE */
    0x1b, 0x00, 0x02, 0x00, 0x05, 0x00, 0x03, 0x28, 0x0c, 0x06, 0x00,
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x5a, 0x4a,
    /* 0x0006 VALUE CHARACTERISTIC-PROV_RX - WRITE | WRITE_WITHOUT_RESPONSE
     * DYNAMIC, supplied by att_write_callback() */
    0x16, 0x00, 0x0c, 0x03, 0x06, 0x00,
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x5a, 0x4a,
    /* 0x0007 CHARACTERISTIC-PROV_TX - READ | NOTIFY */
    0x1b, 0x00, 0x02, 0x00, 0x07, 0x00, 0x03, 0x28, 0x12, 0x08, 0x00,
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x5a, 0x4a,
    /* 0x0008 VALUE CHARACTERISTIC-PROV_TX - READ
     * DYNAMIC, last notification is replayed by att_read_callback() */
    0x16, 0x00, 0x02, 0x03, 0x08, 0x00,
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x5a, 0x4a,
    /* 0x0009 CLIENT_CHARACTERISTIC_CONFIGURATION */
    0x0a, 0x00, 0x0a, 0x01, 0x09, 0x00, 0x02, 0x29, 0x00, 0x00,

    /* END */
    0x00, 0x00,
};

_Static_assert(sizeof(skw_ble_profile_data) <= MAX_ATT_DB_SIZE,
               "BLE provisioning ATT DB exceeds MAX_ATT_DB_SIZE");

/* --------------------------------------------------------------------------
 *  State
 *
 *  s_stack_ready / s_initialized / s_enabled may be touched from application
 *  tasks.  Everything else is host-task only, except s_last_notify and the
 *  notification ring, which are guarded by s_notify_lock.
 * -------------------------------------------------------------------------- */

static volatile int s_stack_ready;
static volatile int s_initialized;
static volatile int s_enabled;

static int s_hci_working;   /* Host task only. */
static int s_adv_on;        /* Host task only. */
static int s_notify_enabled; /* Host task only. */
static hci_con_handle_t s_con_handle = HCI_CON_HANDLE_INVALID;
/* Classic ACL link, reported outside the LE meta events. While it exists the
 * single HCI connection slot is taken, so advertising would only show a device
 * that cannot be connected. Kept host-task only. */
static hci_con_handle_t s_classic_handle = HCI_CON_HANDLE_INVALID;

static swtbt_stack_packet_callback_registration_t s_hci_registration;
static swtbt_stack_packet_callback_registration_t s_sm_registration;

/* --------------------------------------------------------------------------
 *  Advertising data
 *
 *  gap_advertisements_set_data()/gap_scan_response_set_data() do not copy, so
 *  these arrays must stay valid for the lifetime of the program.  The local
 *  name carries the controller MAC so boards in range can be told apart.
 * -------------------------------------------------------------------------- */

#define SKW_BLE_ADV_NAME_MAX 24U /* "IM-BLE-AA:BB:CC:DD:EE:FF" */

static char s_adv_name[SKW_BLE_ADV_NAME_MAX + 1U] = IM_BLE_DEVICE_NAME;
static uint8_t s_adv_data[3U + 2U + SKW_BLE_ADV_NAME_MAX];
static uint8_t s_adv_data_len;

_Static_assert(sizeof(s_adv_data) <= 31U,
               "BLE advertising data exceeds the 31-byte limit");

static void skw_ble_adv_data_build(void)
{
    const uint8_t *random_addr;
    size_t name_len;

    /* Match the advertised name suffix to the actual LE over-the-air address,
     * rather than exposing the Classic/public address. */
    random_addr = skw6621_bt_id_get_le_random_addr();
    if (random_addr != NULL) {
        (void)snprintf(s_adv_name, sizeof(s_adv_name),
                       IM_BLE_DEVICE_NAME "-%02X:%02X:%02X:%02X:%02X:%02X",
                       (unsigned int)random_addr[0], (unsigned int)random_addr[1],
                       (unsigned int)random_addr[2], (unsigned int)random_addr[3],
                       (unsigned int)random_addr[4], (unsigned int)random_addr[5]);
    } else {
        (void)snprintf(s_adv_name, sizeof(s_adv_name), "%s", IM_BLE_DEVICE_NAME);
    }

    name_len = strlen(s_adv_name);
    s_adv_data[0] = 0x02U;
    s_adv_data[1] = BLUETOOTH_DATA_TYPE_FLAGS;
    s_adv_data[2] = 0x06U;
    s_adv_data[3] = (uint8_t)(name_len + 1U);
    s_adv_data[4] = BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(&s_adv_data[5], s_adv_name, name_len);
    s_adv_data_len = (uint8_t)(5U + name_len);
}

static uint8_t s_scan_response[] = {
    0x11, BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_128_BIT_SERVICE_CLASS_UUIDS,
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x5a, 0x4a,
};

/* Set once the LE random address and the name suffix come from a real
 * identity (EFUSE at init, or the controller address after power-on). */
static int s_adv_identity_ready;

/* Own address type follows the random address mode, so the random address is
 * written before the advertising parameters.  Re-run after HCI power-on when
 * EFUSE was blank and the controller address only becomes known then. */
static void skw_ble_adv_configure(void)
{
    const uint8_t *le_addr;
    bd_addr_t random_addr;
    bd_addr_t null_addr;

    le_addr = skw6621_bt_id_get_le_random_addr();
    if (le_addr != NULL) {
        memcpy(random_addr, le_addr, sizeof(random_addr));
        gap_random_address_set(random_addr);
        s_adv_identity_ready = 1;
        IM_LOGI("[skw-ble] LE random address %s", bd_addr_to_str(random_addr));
    } else {
        IM_LOGW("[skw-ble] no LE random address, advertising keeps the public address");
    }

    skw_ble_adv_data_build();

    memset(null_addr, 0, sizeof(null_addr));
    gap_advertisements_set_params(SKW_BLE_ADV_INTERVAL, SKW_BLE_ADV_INTERVAL,
                                  0U, 0U, null_addr, 0x07U, 0U);
    gap_advertisements_set_data(s_adv_data_len, s_adv_data);
    gap_scan_response_set_data((uint8_t)sizeof(s_scan_response), s_scan_response);
}

/* --------------------------------------------------------------------------
 *  Notification queue
 * -------------------------------------------------------------------------- */

typedef struct {
    uint16_t len;
    uint8_t data[SKW_BLE_NOTIFY_MAX];
} skw_ble_notify_slot_t;

static skw_ble_notify_slot_t s_notify_q[SKW_BLE_NOTIFY_DEPTH];
static unsigned int s_notify_head;
static unsigned int s_notify_tail;
static struct mutex s_notify_lock;

/* Last value notified on TX, replayed by the GATT read callback. */
static uint8_t s_last_notify[SKW_BLE_NOTIFY_MAX] = "invalid";
static uint16_t s_last_notify_len = sizeof("invalid") - 1U;

/* Host-task scratch buffers. */
static uint8_t s_tx_frame[SKW_BLE_NOTIFY_MAX];
static uint8_t s_read_frame[SKW_BLE_NOTIFY_MAX];
static uint8_t s_write_frame[SKW_BLE_NOTIFY_MAX];
static uint16_t s_write_len;

static error_code_t skw_ble_post_result(int result)
{
    switch (result) {
    case BTSTACK_DEMO_POST_OK:
        return IM_OK;
    case BTSTACK_DEMO_POST_NOT_READY:
        return IM_ERR_NOT_READY;
    case BTSTACK_DEMO_POST_QUEUE_FULL:
        return IM_ERR_BUSY;
    case BTSTACK_DEMO_POST_INVALID:
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static int skw_ble_notify_available(void)
{
    int available;

    os_mutex_lock(&s_notify_lock);
    available = (s_notify_head != s_notify_tail);
    os_mutex_unlock(&s_notify_lock);
    return available;
}

static int skw_ble_notify_peek(uint8_t *dst, uint16_t *len)
{
    int available = 0;

    os_mutex_lock(&s_notify_lock);
    if (s_notify_head != s_notify_tail) {
        *len = s_notify_q[s_notify_head].len;
        memcpy(dst, s_notify_q[s_notify_head].data, *len);
        available = 1;
    }
    os_mutex_unlock(&s_notify_lock);
    return available;
}

static void skw_ble_notify_pop(void)
{
    os_mutex_lock(&s_notify_lock);
    if (s_notify_head != s_notify_tail) {
        s_notify_head = (s_notify_head + 1U) % SKW_BLE_NOTIFY_DEPTH;
    }
    os_mutex_unlock(&s_notify_lock);
}

static void skw_ble_notify_reset(void)
{
    os_mutex_lock(&s_notify_lock);
    s_notify_head = s_notify_tail;
    os_mutex_unlock(&s_notify_lock);
}

/* --------------------------------------------------------------------------
 *  Host-task helpers
 * -------------------------------------------------------------------------- */

static void skw_ble_adv_start(void)
{
    if (!s_enabled || !s_hci_working || s_adv_on ||
        (s_con_handle != HCI_CON_HANDLE_INVALID) ||
        (s_classic_handle != HCI_CON_HANDLE_INVALID)) {
        return;
    }

    gap_advertisements_enable(1);
    s_adv_on = 1;
    {
        bd_addr_t adv_addr;
        uint8_t adv_addr_type = 0U;

        gap_le_get_own_advertisements_address(&adv_addr_type, adv_addr);
        IM_LOGI("[skw-ble] advertising as %s type=%u addr=%s", s_adv_name,
                (unsigned int)adv_addr_type, bd_addr_to_str(adv_addr));
    }
}

static void skw_ble_adv_stop(void)
{
    if (!s_adv_on) {
        return;
    }

    gap_advertisements_enable(0);
    s_adv_on = 0;
}

static void skw_ble_disconnect(void)
{
    if (s_con_handle == HCI_CON_HANDLE_INVALID) {
        return;
    }

    (void)gap_disconnect(s_con_handle);
    s_con_handle = HCI_CON_HANDLE_INVALID;
}

static void skw_ble_tx_pump(void)
{
    uint16_t len = 0U;
    uint16_t mtu;
    int have_frame = 0;

    if ((s_con_handle == HCI_CON_HANDLE_INVALID) || !s_notify_enabled) {
        skw_ble_notify_reset();
        return;
    }

    /* A notification cannot be fragmented by ATT.  Drop frames that do not
     * fit the negotiated MTU instead of wedging the queue. */
    while (skw_ble_notify_peek(s_tx_frame, &len)) {
        mtu = att_server_get_mtu(s_con_handle);
        if ((mtu <= 3U) || ((uint32_t)len + 3U > mtu)) {
            IM_LOGE("[skw-ble] notify %u bytes exceeds MTU %u, dropped",
                    (unsigned int)len, (unsigned int)mtu);
            skw_ble_notify_pop();
            continue;
        }
        have_frame = 1;
        break;
    }

    if (!have_frame) {
        return;
    }

    if (!att_server_can_send_packet_now(s_con_handle)) {
        att_server_request_can_send_now_event(s_con_handle);
        return;
    }

    if (att_server_notify(s_con_handle, ATT_CHARACTERISTIC_PROV_TX_01_VALUE_HANDLE,
                          s_tx_frame, len) != 0) {
        att_server_request_can_send_now_event(s_con_handle);
        return;
    }

    skw_ble_notify_pop();

    if (skw_ble_notify_available()) {
        att_server_request_can_send_now_event(s_con_handle);
    }
}

/** Host task: apply the desired on/off state. */
static void skw_ble_reconcile(const void *data, uint16_t size)
{
    (void)data;
    (void)size;

    if (s_enabled) {
        skw_ble_adv_start();
        return;
    }

    skw_ble_adv_stop();
    skw_ble_disconnect();
    s_notify_enabled = 0;
    skw_ble_notify_reset();
}

/** Host task: a notification was queued by an application task. */
static void skw_ble_notify_kick(const void *data, uint16_t size)
{
    (void)data;
    (void)size;

    if ((s_con_handle == HCI_CON_HANDLE_INVALID) || !s_notify_enabled) {
        skw_ble_notify_reset();
        return;
    }

    skw_ble_tx_pump();
}

/* --------------------------------------------------------------------------
 *  HCI / ATT events (host task)
 * -------------------------------------------------------------------------- */

static void skw_ble_packet_handler(uint8_t packet_type, uint16_t channel,
                                   uint8_t *packet, uint16_t size)
{
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    switch (hci_event_packet_get_type(packet)) {
    case BTSTACK_EVENT_STATE:
        switch (swtbt_stack_event_state_get_state(packet)) {
        case HCI_STATE_WORKING:
            s_hci_working = 1;
            if (!s_adv_identity_ready) {
                /* EFUSE was blank: only now is the controller address known.
                 * Derive the LE random address and the name from it so BLE
                 * does not share the Classic public address. */
                bd_addr_t local_addr;

                gap_local_bd_addr(local_addr);
                skw6621_bt_id_use_controller_addr(local_addr);
                skw_ble_adv_configure();
            }
            skw_ble_adv_start();
            break;
        case HCI_STATE_OFF:
            s_hci_working = 0;
            s_adv_on = 0;
            s_con_handle = HCI_CON_HANDLE_INVALID;
            s_classic_handle = HCI_CON_HANDLE_INVALID;
            s_notify_enabled = 0;
            skw_ble_notify_reset();
            break;
        default:
            break;
        }
        break;

    case HCI_EVENT_LE_META:
        if (hci_event_le_meta_get_subevent_code(packet) !=
            HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
            break;
        }
        if (hci_subevent_le_connection_complete_get_status(packet) ==
            ERROR_CODE_SUCCESS) {
            s_con_handle = hci_subevent_le_connection_complete_get_connection_handle(packet);
            s_adv_on = 0;
            s_notify_enabled = 0;
            IM_LOGI("[skw-ble] connected, handle=0x%04x", (unsigned int)s_con_handle);
        } else if (s_enabled) {
            /* Failed connection attempts (for example because the single HCI
             * connection slot is already used by a classic link) return here;
             * keep advertising. */
            skw_ble_adv_start();
        }
        break;

    case HCI_EVENT_CONNECTION_COMPLETE:
        /* Classic ACL link (LE connections arrive as LE meta subevents). Stop
         * advertising for its lifetime so the device looks like a phone that
         * is connected to something, instead of offering a link that the
         * single HCI slot would reject. */
        if (hci_event_connection_complete_get_status(packet) !=
            ERROR_CODE_SUCCESS) {
            break;
        }
        if (hci_event_connection_complete_get_link_type(packet) !=
            HCI_LINK_TYPE_ACL) {
            break;
        }
        s_classic_handle =
            hci_event_connection_complete_get_connection_handle(packet);
        skw_ble_adv_stop();
        break;

    case HCI_EVENT_DISCONNECTION_COMPLETE:
        if (hci_event_disconnection_complete_get_connection_handle(packet) ==
            s_classic_handle) {
            s_classic_handle = HCI_CON_HANDLE_INVALID;
            skw_ble_adv_start();
            break;
        }
        if (hci_event_disconnection_complete_get_connection_handle(packet) !=
            s_con_handle) {
            break;
        }
        IM_LOGI("[skw-ble] disconnected");
        s_con_handle = HCI_CON_HANDLE_INVALID;
        s_notify_enabled = 0;
        skw_ble_notify_reset();
        skw_ble_adv_start();
        break;

    case HCI_EVENT_COMMAND_COMPLETE:
        /* The advertising parameters are applied asynchronously, so this is
         * the first point where the own advertising address is final. */
        if (hci_event_command_complete_get_command_opcode(packet) ==
            HCI_OPCODE_HCI_LE_SET_ADVERTISING_PARAMETERS) {
            bd_addr_t adv_addr;
            uint8_t adv_addr_type = 0U;

            gap_le_get_own_advertisements_address(&adv_addr_type, adv_addr);
            IM_LOGI("[skw-ble] adv params applied type=%u addr=%s",
                    (unsigned int)adv_addr_type, bd_addr_to_str(adv_addr));
        }
        break;

    case ATT_EVENT_CAN_SEND_NOW:
        skw_ble_tx_pump();
        break;

    default:
        break;
    }
}

/* --------------------------------------------------------------------------
 *  Security Manager events (host task)
 *
 *  No display and no keypad, so Just Works is the only method this product can
 *  satisfy.  A phone-initiated pairing waits for the application confirmation;
 *  without it the phone reports "PIN or passkey incorrect".
 * -------------------------------------------------------------------------- */

static void skw_ble_sm_packet_handler(uint8_t packet_type, uint16_t channel,
                                      uint8_t *packet, uint16_t size)
{
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    switch (hci_event_packet_get_type(packet)) {
    case SM_EVENT_JUST_WORKS_REQUEST:
        sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
        IM_LOGI("[skw-ble] LE Just Works confirmed");
        break;

    case SM_EVENT_PAIRING_COMPLETE:
        IM_LOGI("[skw-ble] LE pairing complete status=%u reason=%u",
                (unsigned int)sm_event_pairing_complete_get_status(packet),
                (unsigned int)sm_event_pairing_complete_get_reason(packet));
        break;

    default:
        break;
    }
}

/* --------------------------------------------------------------------------
 *  GATT access (host task)
 * -------------------------------------------------------------------------- */

static uint16_t skw_ble_att_read(hci_con_handle_t con_handle,
                                 uint16_t attribute_handle, uint16_t offset,
                                 uint8_t *buffer, uint16_t buffer_size)
{
    uint16_t len;

    (void)con_handle;

    if (attribute_handle == ATT_CHARACTERISTIC_GAP_DEVICE_NAME_01_VALUE_HANDLE) {
        return att_read_callback_handle_blob((uint8_t *)s_adv_name,
                                             (uint16_t)strlen(s_adv_name),
                                             offset, buffer, buffer_size);
    }

    if (attribute_handle != ATT_CHARACTERISTIC_PROV_TX_01_VALUE_HANDLE) {
        return 0;
    }

    os_mutex_lock(&s_notify_lock);
    len = s_last_notify_len;
    memcpy(s_read_frame, s_last_notify, len);
    os_mutex_unlock(&s_notify_lock);

    return att_read_callback_handle_blob(s_read_frame, len, offset, buffer, buffer_size);
}

static int skw_ble_att_write(hci_con_handle_t con_handle, uint16_t attribute_handle,
                             uint16_t transaction_mode, uint16_t offset,
                             uint8_t *buffer, uint16_t buffer_size)
{
    uint16_t configuration;

    switch (attribute_handle) {
    case ATT_CHARACTERISTIC_PROV_RX_01_VALUE_HANDLE:
        if ((uint32_t)offset + buffer_size > sizeof(s_write_frame)) {
            return ATT_ERROR_INVALID_OFFSET;
        }

        switch (transaction_mode) {
        case ATT_TRANSACTION_MODE_NONE:
            if (offset != 0U) {
                return ATT_ERROR_INVALID_OFFSET;
            }
            memcpy(s_write_frame, buffer, buffer_size);
            im_ble_prov_write_received(s_write_frame, buffer_size);
            break;

        case ATT_TRANSACTION_MODE_ACTIVE:
            /* Prepared write: accumulate; the phone may split a frame. */
            memcpy(&s_write_frame[offset], buffer, buffer_size);
            if (((uint32_t)offset + buffer_size) > s_write_len) {
                s_write_len = (uint16_t)((uint32_t)offset + buffer_size);
            }
            break;

        case ATT_TRANSACTION_MODE_EXECUTE:
            if (s_write_len > 0U) {
                im_ble_prov_write_received(s_write_frame, s_write_len);
            }
            s_write_len = 0;
            break;

        case ATT_TRANSACTION_MODE_CANCEL:
        case ATT_TRANSACTION_MODE_VALIDATE:
        default:
            if (transaction_mode == ATT_TRANSACTION_MODE_CANCEL) {
                s_write_len = 0;
            }
            break;
        }
        return 0;

    case ATT_CHARACTERISTIC_PROV_TX_01_CLIENT_CONFIGURATION_HANDLE:
        if (buffer_size < 2U) {
            return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
        }
        configuration = little_endian_read_16(buffer, 0);
        s_notify_enabled = (configuration ==
                            GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION);
        if (s_notify_enabled) {
            s_con_handle = con_handle;
            att_server_request_can_send_now_event(s_con_handle);
        }
        return 0;

    default:
        return 0;
    }
}

/* --------------------------------------------------------------------------
 *  Host-side initialisation
 * -------------------------------------------------------------------------- */

void im_ble_skw6621_stack_init(void)
{
    if (s_stack_ready) {
        return;
    }

    os_mutex_init(&s_notify_lock);
    s_notify_head = 0U;
    s_notify_tail = 0U;
    s_write_len = 0U;

    /* The ATT server owns the only local database.  The vendor GATT demo
     * sources are excluded from the build when BLE is enabled. */
    att_server_init(skw_ble_profile_data, skw_ble_att_read, skw_ble_att_write);

    s_hci_registration.callback = &skw_ble_packet_handler;
    hci_add_event_handler(&s_hci_registration);
    att_server_register_packet_handler(skw_ble_packet_handler);

    /* Provisioning needs no bonding and there is no pairing UI: accept Just
     * Works on Secure Connections so a phone-initiated pairing completes.
     * Keys stay in the SDK RAM database (not persisted). */
    sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
    sm_set_authentication_requirements(SM_AUTHREQ_SECURE_CONNECTION);
    s_sm_registration.callback = &skw_ble_sm_packet_handler;
    sm_add_event_handler(&s_sm_registration);

    /* HCI_ACL_PAYLOAD_SIZE is the largest ACL payload the host can send;
     * ATT MTU has to leave room for the L2CAP header. */
    l2cap_set_max_le_mtu(HCI_ACL_PAYLOAD_SIZE - 4U);

    skw_ble_adv_configure();

    s_stack_ready = 1;
    IM_LOGI("[skw-ble] provisioning ATT database installed");
}

/* --------------------------------------------------------------------------
 *  Driver ops
 * -------------------------------------------------------------------------- */

static error_code_t skw_ble_init(void)
{
    uint32_t waited = 0U;

    if (s_initialized) {
        return IM_OK;
    }

    /* Idempotent: the classic backend may already have started the host. */
    swtbt_stack_app_start();

    while ((s_stack_ready == 0) && (waited < SKW_BLE_INIT_TIMEOUT_MS)) {
        os_msleep(SKW_BLE_INIT_RETRY_MS);
        waited += SKW_BLE_INIT_RETRY_MS;
    }

    if (s_stack_ready == 0) {
        IM_LOGE("[skw-ble] BTstack host did not initialise");
        return IM_ERR_NOT_READY;
    }

    s_initialized = 1;
    return IM_OK;
}

static im_ble_state_t skw_ble_state_get(void)
{
    return s_enabled ? IM_BLE_STATE_ENABLED : IM_BLE_STATE_DISABLED;
}

static error_code_t skw_ble_peripheral_start(void)
{
    error_code_t ret;

    ret = skw_ble_init();
    if (ret != IM_OK) {
        return ret;
    }

    s_enabled = 1;

    return skw_ble_post_result(
        swtbt_stack_demo_dispatch_post(skw_ble_reconcile, NULL, 0));
}

static error_code_t skw_ble_peripheral_stop(void)
{
    if (!s_initialized) {
        return IM_OK;
    }

    s_enabled = 0;

    return skw_ble_post_result(
        swtbt_stack_demo_dispatch_post(skw_ble_reconcile, NULL, 0));
}

/* The BTstack run loop never returns, so the host task stays resident until
 * the device powers off; stop everything the application can see. */
static error_code_t skw_ble_deinit(void)
{
    if (!s_initialized) {
        return IM_OK;
    }

    return skw_ble_peripheral_stop();
}

static error_code_t skw_ble_prov_notify(const uint8_t *data, uint16_t len)
{
    unsigned int next;

    if ((data == NULL) || (len == 0U) || (len > SKW_BLE_NOTIFY_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Without a host there is no GATT service, so nothing could have been
     * read and there is no reader to race with. */
    if (!s_initialized) {
        return IM_OK;
    }

    os_mutex_lock(&s_notify_lock);
    memcpy(s_last_notify, data, len);
    s_last_notify_len = len;

    next = (s_notify_tail + 1U) % SKW_BLE_NOTIFY_DEPTH;
    if (next == s_notify_head) {
        os_mutex_unlock(&s_notify_lock);
        return IM_ERR_BUSY;
    }

    s_notify_q[s_notify_tail].len = len;
    memcpy(s_notify_q[s_notify_tail].data, data, len);
    s_notify_tail = next;
    os_mutex_unlock(&s_notify_lock);

    return skw_ble_post_result(
        swtbt_stack_demo_dispatch_post(skw_ble_notify_kick, NULL, 0));
}

static const im_ble_ops_t s_skw6621_ble_ops = {
    .init = skw_ble_init,
    .deinit = skw_ble_deinit,
    .state_get = skw_ble_state_get,
    .peripheral_start = skw_ble_peripheral_start,
    .peripheral_stop = skw_ble_peripheral_stop,
    .prov_notify = skw_ble_prov_notify,
};

error_code_t im_ble_skw6621_register(void)
{
    skw6621_bt_id_init();
    return im_ble_register_ops(&s_skw6621_ble_ops);
}
