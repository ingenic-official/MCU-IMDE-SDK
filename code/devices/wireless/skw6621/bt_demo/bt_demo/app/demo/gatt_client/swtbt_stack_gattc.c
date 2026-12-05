/*
 * BTstack GATT client demo — adapted from btstack/example/gatt_browser.c
 *
 * Shell:
 *   swtbt_stack_gattc start [aa:bb:cc:dd:ee:ff]   scan+connect (optional fixed addr)
 *   swtbt_stack_gattc stop                        stop scan / disconnect
 */

#define BTSTACK_FILE__ "swtbt_stack_gattc.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "btstack.h"
#include "shell_macro.h"
#include "gatt_browser.h"
#include "swtbt_stack_gattc.h"

typedef struct
{
    uint8_t   event_type;
    uint8_t   address_type;
    bd_addr_t address;
    int8_t    rssi;
    uint8_t   length;
    const uint8_t *data;
} advertising_report_t;

static bd_addr_t gattc_target_addr;
static int gattc_target_addr_set;

static hci_con_handle_t gattc_connection_handle = HCI_CON_HANDLE_INVALID;
static gatt_client_service_t gattc_services[40];
static int gattc_service_count;
static int gattc_service_index;

static int gattc_setup;
static volatile int gattc_active;
static volatile int gattc_stack_working;

static swtbt_stack_packet_callback_registration_t gattc_hci_reg;

static void handle_hci_event(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size);
static void handle_gatt_client_event(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size);

static void print_uuid(uint8_t *uuid128, uint16_t uuid16)
{
    if (uuid16)
    {
        bt_shell_printf("%04x", uuid16);
    }
    else
    {
        bt_shell_printf("%s", uuid128_to_str(uuid128));
    }
}

static void dump_service(gatt_client_service_t *service)
{
    bt_shell_printf("  service [%04x-%04x] uuid ",
                    service->start_group_handle, service->end_group_handle);
    print_uuid(service->uuid128, service->uuid16);
    bt_shell_printf("\n");
}

static void dump_characteristic(gatt_client_characteristic_t *characteristic)
{
    bt_shell_printf("    char [%04x-%04x] props 0x%02x uuid ",
                    characteristic->start_handle, characteristic->end_handle, characteristic->properties);
    print_uuid(characteristic->uuid128, characteristic->uuid16);
    bt_shell_printf("\n");
}

static void fill_advertising_report(advertising_report_t *report, uint8_t *packet)
{
    gap_event_advertising_report_get_address(packet, report->address);
    report->event_type = gap_event_advertising_report_get_advertising_event_type(packet);
    report->address_type = gap_event_advertising_report_get_address_type(packet);
    report->rssi = gap_event_advertising_report_get_rssi(packet);
    report->length = gap_event_advertising_report_get_data_length(packet);
    report->data = gap_event_advertising_report_get_data(packet);
}

static void swtbt_stack_gattc_setup_once(void)
{
    if (gattc_setup)
    {
        return;
    }
    gattc_setup = 1;

    gatt_client_init();
    att_server_init(profile_data, NULL, NULL);

    gattc_hci_reg.callback = &handle_hci_event;
    hci_add_event_handler(&gattc_hci_reg);
}

static void swtbt_stack_gattc_stop_internal(void)
{
    gattc_active = 0;
    gattc_service_count = 0;
    gattc_service_index = 0;
    if (gattc_stack_working)
    {
        gap_stop_scan();
        if (gattc_connection_handle != HCI_CON_HANDLE_INVALID)
        {
            gap_disconnect(gattc_connection_handle);
            gattc_connection_handle = HCI_CON_HANDLE_INVALID;
        }
    }
}

static void swtbt_stack_gattc_start_internal(const char *addr_str)
{
    gattc_target_addr_set = 0;
    if (addr_str != NULL && addr_str[0] != '\0')
    {
        gattc_target_addr_set = sscanf_bd_addr(addr_str, gattc_target_addr);
        if (!gattc_target_addr_set)
        {
            bt_shell_printf("[swtbt_stack_gattc] invalid address %s\n", addr_str);
            return;
        }
    }

    swtbt_stack_gattc_setup_once();
    swtbt_stack_gattc_stop_internal();
    gattc_active = 1;
    gattc_connection_handle = HCI_CON_HANDLE_INVALID;

    if (gattc_stack_working)
    {
        if (gattc_target_addr_set)
        {
            bt_shell_printf("[swtbt_stack_gattc] connecting to %s\n", bd_addr_to_str(gattc_target_addr));
            gap_connect(gattc_target_addr, 0);
        }
        else
        {
            bt_shell_printf("[swtbt_stack_gattc] scanning for advertiser...\n");
            gap_set_scan_parameters(0, 0x0030, 0x0030);
            gap_start_scan();
        }
    }
}

static void handle_hci_event(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    advertising_report_t report;

    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET)
    {
        return;
    }

    switch (hci_event_packet_get_type(packet))
    {
        case BTSTACK_EVENT_STATE:
            gattc_stack_working = (swtbt_stack_event_state_get_state(packet) == HCI_STATE_WORKING);
            if (gattc_stack_working && gattc_active)
            {
                if (gattc_target_addr_set)
                {
                    gap_connect(gattc_target_addr, 0);
                }
                else
                {
                    gap_set_scan_parameters(0, 0x0030, 0x0030);
                    gap_start_scan();
                }
            }
            break;
        case GAP_EVENT_ADVERTISING_REPORT:
            if (!gattc_active || gattc_target_addr_set)
            {
                break;
            }
            fill_advertising_report(&report, packet);
            bt_shell_printf("[swtbt_stack_gattc] adv %s rssi %d\n",
                            bd_addr_to_str(report.address), report.rssi);
            gap_stop_scan();
            gap_connect(report.address, report.address_type);
            break;
        case HCI_EVENT_META_GAP:
            if (hci_event_gap_meta_get_subevent_code(packet) != GAP_SUBEVENT_LE_CONNECTION_COMPLETE)
            {
                break;
            }
            gattc_connection_handle = gap_subevent_le_connection_complete_get_connection_handle(packet);
            bt_shell_printf("[swtbt_stack_gattc] connected, discovering services\n");
            gattc_service_count = 0;
            gattc_service_index = 0;
            gatt_client_discover_primary_services(handle_gatt_client_event, gattc_connection_handle);
            break;
        case HCI_EVENT_DISCONNECTION_COMPLETE:
            bt_shell_printf("[swtbt_stack_gattc] disconnected\n");
            gattc_connection_handle = HCI_CON_HANDLE_INVALID;
            break;
        default:
            break;
    }
}

static void handle_gatt_client_event(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    gatt_client_service_t service;
    gatt_client_characteristic_t characteristic;

    (void)packet_type;
    (void)channel;
    (void)size;

    switch (hci_event_packet_get_type(packet))
    {
        case GATT_EVENT_SERVICE_QUERY_RESULT:
            gatt_event_service_query_result_get_service(packet, &service);
            dump_service(&service);
            if (gattc_service_count < (int)(sizeof(gattc_services) / sizeof(gattc_services[0])))
            {
                gattc_services[gattc_service_count++] = service;
            }
            break;
        case GATT_EVENT_CHARACTERISTIC_QUERY_RESULT:
            gatt_event_characteristic_query_result_get_characteristic(packet, &characteristic);
            dump_characteristic(&characteristic);
            break;
        case GATT_EVENT_QUERY_COMPLETE:
            if (gattc_service_index < gattc_service_count)
            {
                service = gattc_services[gattc_service_index++];
                gatt_client_discover_characteristics_for_service(
                    handle_gatt_client_event, gattc_connection_handle, &service);
            }
            else
            {
                bt_shell_printf("[swtbt_stack_gattc] browse complete, disconnecting\n");
                gap_disconnect(gattc_connection_handle);
                gattc_active = 0;
            }
            break;
        default:
            break;
    }
}

static BT_CMD_SIG(cmd_swtbt_stack_gattc)
{
    if (argc >= 2 && strcmp(argv[1], "start") == 0)
    {
        const char *addr = (argc >= 3) ? argv[2] : NULL;
        swtbt_stack_gattc_start_internal(addr);
    }
    else if (argc >= 2 && strcmp(argv[1], "stop") == 0)
    {
        swtbt_stack_gattc_stop_internal();
        bt_shell_printf("[swtbt_stack_gattc] stopped\n");
    }
    else
    {
        bt_shell_printf("Usage: %s start [addr] | stop\n", argv[0]);
    }
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_gattc, swtbt_stack_gattc, "start [addr] | stop", "swtbt_stack GATT client browser");

void cmd_swtbt_stack_gattc_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_gattc, swtbt_stack_gattc, "start [addr] | stop", "swtbt_stack GATT client browser");
}
