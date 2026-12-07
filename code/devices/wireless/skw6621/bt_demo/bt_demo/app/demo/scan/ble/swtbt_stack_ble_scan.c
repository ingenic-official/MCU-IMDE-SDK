/* BLE scan backend. Fixed parameters and serialized commands permit explicit
 * configure/enable/disable acknowledgements before switching scan technology.
 */
#include <stdio.h>
#include <string.h>

#include "btstack.h"
#include "swtbt_stack_ble_scan.h"

#define BLE_SCAN_MAX_DEVICES 32
#define BLE_SCAN_NAME_BYTES 64
#define BLE_SCAN_COMMAND_TIMEOUT_MS 10000U

typedef enum
{
    BLE_SCAN_OFF,
    BLE_SCAN_CONFIGURING,
    BLE_SCAN_STARTING,
    BLE_SCAN_ACTIVE,
    BLE_SCAN_STOPPING,
    BLE_SCAN_FAULT
} ble_scan_state_t;

typedef struct
{
    bd_addr_t address;
    uint8_t address_type;
    uint8_t event_type;
    uint8_t complete_name;
    int8_t rssi;
    uint32_t reports;
    char name[BLE_SCAN_NAME_BYTES + 1];
} ble_scan_device_t;

static ble_scan_state_t state;
static uint8_t stop_requested;
static uint8_t failure_status;
static uint8_t initialized;
static unsigned int device_count;
static uint32_t reports;
static uint32_t dropped;
static ble_scan_device_t devices[BLE_SCAN_MAX_DEVICES];
static swtbt_stack_scan_backend_callback_t backend_callback;
static swtbt_stack_packet_callback_registration_t hci_registration;
static swtbt_stack_timer_source_t command_timer;

static void arm_command_timer(void)
{
    swtbt_stack_run_loop_remove_timer(&command_timer);
    swtbt_stack_run_loop_set_timer(&command_timer, BLE_SCAN_COMMAND_TIMEOUT_MS);
    swtbt_stack_run_loop_add_timer(&command_timer);
}

static void finish(uint8_t status, int fault)
{
    swtbt_stack_run_loop_remove_timer(&command_timer);
    state = fault ? BLE_SCAN_FAULT : BLE_SCAN_OFF;
    stop_requested = 0;
    failure_status = 0;
    printf("[swtbt_stack_ble_scan] %s status=0x%02x devices=%u reports=%lu dropped=%lu\n",
           fault || status ? "failed" : "stopped", status, device_count,
           (unsigned long)reports, (unsigned long)dropped);
    if (backend_callback != NULL)
    {
        backend_callback(BTSTACK_SCAN_BLE, fault || status ?
                BTSTACK_SCAN_BACKEND_FAILED : BTSTACK_SCAN_BACKEND_FINISHED, status, fault);
    }
}

static void command_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    printf("[swtbt_stack_ble_scan] command timeout; controller state unknown\n");
    finish(ERROR_CODE_CONNECTION_TIMEOUT, 1);
}

void swtbt_stack_ble_scan_stop_on_host(void)
{
    stop_requested = 1;
    if (state == BLE_SCAN_CONFIGURING || state == BLE_SCAN_STARTING || state == BLE_SCAN_STOPPING)
    {
        return;
    }
    if (state == BLE_SCAN_OFF)
    {
        finish(0, 0);
        return;
    }
    if (state == BLE_SCAN_FAULT)
    {
        finish(ERROR_CODE_COMMAND_DISALLOWED, 1);
        return;
    }
    state = BLE_SCAN_STOPPING;
    arm_command_timer();
    gap_stop_scan();
}

static void print_device(unsigned int index)
{
    const ble_scan_device_t *device = &devices[index];
    printf("[swtbt_stack_ble_scan] #%u addr=%s type=%u evt=%u rssi=%d name=\"%s\" reports=%lu\n",
           index + 1U, bd_addr_to_str(device->address), device->address_type,
           device->event_type, device->rssi, device->name[0] ? device->name : "(not in AD)",
           (unsigned long)device->reports);
}

static void handle_report(const uint8_t *packet, uint16_t size)
{
    bd_addr_t address;
    unsigned int index;
    unsigned int length;
    unsigned int offset = 0;
    const uint8_t *data;
    ble_scan_device_t *device;
    int changed = 0;

    if (state != BLE_SCAN_ACTIVE || stop_requested || size < 12) return;
    length = gap_event_advertising_report_get_data_length(packet);
    data = gap_event_advertising_report_get_data(packet);
    if (length > size - (unsigned int)(data - packet)) return;
    reports++;
    gap_event_advertising_report_get_address(packet, address);
    for (index = 0; index < device_count; index++)
    {
        if (devices[index].address_type == gap_event_advertising_report_get_address_type(packet) &&
                bd_addr_cmp(devices[index].address, address) == 0) break;
    }
    if (index == device_count)
    {
        if (device_count == BLE_SCAN_MAX_DEVICES)
        {
            if (dropped++ == 0) printf("[swtbt_stack_ble_scan] device cache full (%u)\n", BLE_SCAN_MAX_DEVICES);
            return;
        }
        device_count++;
        bd_addr_copy(devices[index].address, address);
        devices[index].address_type = gap_event_advertising_report_get_address_type(packet);
        changed = 1;
    }
    device = &devices[index];
    device->event_type = gap_event_advertising_report_get_advertising_event_type(packet);
    device->rssi = gap_event_advertising_report_get_rssi(packet);
    device->reports++;
    while (offset < length && data[offset] != 0)
    {
        unsigned int field_length = data[offset];
        uint8_t type;
        if (field_length > length - offset - 1U) break;
        type = data[offset + 1U];
        if (type == BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME ||
                (type == BLUETOOTH_DATA_TYPE_SHORTENED_LOCAL_NAME && !device->complete_name))
        {
            char name[BLE_SCAN_NAME_BYTES + 1];
            unsigned int name_length = field_length - 1U;
            unsigned int i;
            if (name_length > BLE_SCAN_NAME_BYTES) name_length = BLE_SCAN_NAME_BYTES;
            for (i = 0; i < name_length; i++)
            {
                uint8_t c = data[offset + 2U + i];
                name[i] = c < 0x20 || c == 0x7f ? '.' : (char)c;
            }
            name[name_length] = '\0';
            if (name_length && strcmp(name, device->name) != 0)
            {
                memcpy(device->name, name, name_length + 1U);
                changed = 1;
            }
            if (name_length && type == BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME) device->complete_name = 1;
        }
        offset += field_length + 1U;
    }
    if (changed) print_device(index);
}

static void packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    if (packet_type != HCI_EVENT_PACKET || size < 2 || size < (uint16_t)packet[1] + 2U) return;
    switch (hci_event_packet_get_type(packet))
    {
        case GAP_EVENT_ADVERTISING_REPORT:
            handle_report(packet, size);
            break;
        case HCI_EVENT_COMMAND_COMPLETE:
            if (size >= 6)
            {
                uint16_t opcode = hci_event_command_complete_get_command_opcode(packet);
                uint8_t status = hci_event_command_complete_get_return_parameters(packet)[0];
                if (opcode == HCI_OPCODE_HCI_LE_SET_SCAN_PARAMETERS && state == BLE_SCAN_CONFIGURING)
                {
                    if (status || stop_requested)
                    {
                        finish(status, 0);
                    }
                    else
                    {
                        state = BLE_SCAN_STARTING;
                        arm_command_timer();
                        gap_start_scan();
                    }
                }
                else if (opcode == HCI_OPCODE_HCI_LE_SET_SCAN_ENABLE && state == BLE_SCAN_STARTING)
                {
                    state = BLE_SCAN_ACTIVE;
                    swtbt_stack_run_loop_remove_timer(&command_timer);
                    if (status)
                    {
                        /* BTstack updates its active flag before the response.
                         * Disable to reconcile that state before reporting failure. */
                        failure_status = status;
                        swtbt_stack_ble_scan_stop_on_host();
                    }
                    else if (stop_requested)
                    {
                        swtbt_stack_ble_scan_stop_on_host();
                    }
                    else if (backend_callback != NULL)
                    {
                        backend_callback(BTSTACK_SCAN_BLE, BTSTACK_SCAN_BACKEND_STARTED, 0, 0);
                    }
                }
                else if (opcode == HCI_OPCODE_HCI_LE_SET_SCAN_ENABLE && state == BLE_SCAN_STOPPING)
                {
                    finish(status ? status : failure_status, status != 0);
                }
            }
            break;
        case BTSTACK_EVENT_STATE:
            if (size >= 3 && swtbt_stack_event_state_get_state(packet) != HCI_STATE_WORKING)
            {
                if (state != BLE_SCAN_OFF && state != BLE_SCAN_FAULT)
                {
                    finish(ERROR_CODE_COMMAND_DISALLOWED,
                           swtbt_stack_event_state_get_state(packet) != HCI_STATE_OFF);
                }
                else if (swtbt_stack_event_state_get_state(packet) == HCI_STATE_OFF)
                {
                    state = BLE_SCAN_OFF;
                }
            }
            break;
        case HCI_EVENT_HARDWARE_ERROR:
            if (size >= 3) finish(packet[2], 1);
            break;
        default:
            break;
    }
}

uint8_t swtbt_stack_ble_scan_start_on_host(void)
{
    uint8_t status;
    if (state != BLE_SCAN_OFF || hci_get_state() != HCI_STATE_WORKING) return ERROR_CODE_COMMAND_DISALLOWED;
    if (!hci_le_supported()) return ERROR_CODE_UNSUPPORTED_FEATURE_OR_PARAMETER_VALUE;
    stop_requested = 0;
    failure_status = 0;
    state = BLE_SCAN_CONFIGURING;
    arm_command_timer();
    gap_set_scan_duplicate_filter(false);
    status = gap_set_scan_params(1, 48, 48, 0);
    if (status)
    {
        swtbt_stack_run_loop_remove_timer(&command_timer);
        state = BLE_SCAN_OFF;
    }
    return status;
}

void swtbt_stack_ble_scan_reset_on_host(void)
{
    device_count = 0;
    reports = 0;
    dropped = 0;
    memset(devices, 0, sizeof(devices));
}

void swtbt_stack_ble_scan_status_on_host(void)
{
    static const char *names[] = {"off", "configuring", "starting", "scanning", "stopping", "fault"};
    printf("[swtbt_stack_ble_scan] state=%s devices=%u reports=%lu dropped=%lu\n",
           names[state], device_count, (unsigned long)reports, (unsigned long)dropped);
}

void swtbt_stack_ble_scan_list_on_host(void)
{
    unsigned int i;
    printf("[swtbt_stack_ble_scan] cached devices=%u\n", device_count);
    for (i = 0; i < device_count; i++) print_device(i);
}

void swtbt_stack_ble_scan_init(swtbt_stack_scan_backend_callback_t callback)
{
    backend_callback = callback;
    if (initialized) return;
    initialized = 1;
    command_timer.process = command_timeout;
    hci_registration.callback = packet_handler;
    hci_add_event_handler(&hci_registration);
}
