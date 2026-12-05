/*
 * BTstack GATT server demo — adapted from btstack/example/gatt_counter.c
 *
 * Shell:
 *   swtbt_stack_gatts start    enable LE counter peripheral + notifications
 *   swtbt_stack_gatts stop     stop advertising
 */

#define BTSTACK_FILE__ "swtbt_stack_gatts.c"

#include <stdio.h>
#include <string.h>

#include "btstack.h"
#include "shell_macro.h"
#include "gatt_counter.h"
#include "swtbt_stack_gatts.h"

#define HEARTBEAT_PERIOD_MS 1000

static int gatts_setup;
static int gatts_active;
static int gatts_notify_enabled;
static hci_con_handle_t gatts_con_handle;

static swtbt_stack_timer_source_t gatts_heartbeat;
static swtbt_stack_packet_callback_registration_t gatts_hci_reg;
static swtbt_stack_packet_callback_registration_t gatts_sm_reg;

static char gatts_counter_string[30];
static int gatts_counter_string_len;
static int gatts_counter;

static void beat(void)
{
    gatts_counter++;
    gatts_counter_string_len = swtbt_stack_snprintf_assert_complete(
                                   gatts_counter_string, sizeof(gatts_counter_string), "BTstack counter %04u", gatts_counter);
    puts(gatts_counter_string);
}

static void heartbeat_handler(struct swtbt_stack_timer_source *ts)
{
    if (gatts_notify_enabled && gatts_active)
    {
        beat();
        att_server_request_can_send_now_event(gatts_con_handle);
    }
    swtbt_stack_run_loop_set_timer(ts, HEARTBEAT_PERIOD_MS);
    swtbt_stack_run_loop_add_timer(ts);
}

static void packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET)
    {
        return;
    }

    switch (hci_event_packet_get_type(packet))
    {
        case SM_EVENT_JUST_WORKS_REQUEST:
            sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
            break;
        case HCI_EVENT_DISCONNECTION_COMPLETE:
            gatts_notify_enabled = 0;
            break;
        case ATT_EVENT_CAN_SEND_NOW:
            att_server_notify(gatts_con_handle,
                              ATT_CHARACTERISTIC_0000FF11_0000_1000_8000_00805F9B34FB_01_VALUE_HANDLE,
                              (uint8_t *)gatts_counter_string,
                              (uint16_t)gatts_counter_string_len);
            break;
        default:
            break;
    }
}

static uint16_t att_read_callback(hci_con_handle_t connection_handle, uint16_t att_handle, uint16_t offset,
                                  uint8_t *buffer, uint16_t buffer_size)
{
    (void)connection_handle;

    if (att_handle == ATT_CHARACTERISTIC_0000FF11_0000_1000_8000_00805F9B34FB_01_VALUE_HANDLE)
    {
        return att_read_callback_handle_blob(
                   (const uint8_t *)gatts_counter_string, (uint16_t)gatts_counter_string_len, offset, buffer, buffer_size);
    }
    return 0;
}

static int att_write_callback(hci_con_handle_t connection_handle, uint16_t att_handle, uint16_t transaction_mode,
                              uint16_t offset, uint8_t *buffer, uint16_t buffer_size)
{
    (void)transaction_mode;
    (void)offset;

    switch (att_handle)
    {
        case ATT_CHARACTERISTIC_0000FF11_0000_1000_8000_00805F9B34FB_01_CLIENT_CONFIGURATION_HANDLE:
            gatts_notify_enabled =
                (little_endian_read_16(buffer, 0) == GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION);
            gatts_con_handle = connection_handle;
            break;
        case ATT_CHARACTERISTIC_0000FF11_0000_1000_8000_00805F9B34FB_01_VALUE_HANDLE:
            bt_shell_printf("[swtbt_stack_gatts] write %u bytes\n", buffer_size);
            printf_hexdump(buffer, buffer_size);
            break;
        default:
            break;
    }
    return 0;
}

static const uint8_t gatts_adv_data[] =
{
    0x02, BLUETOOTH_DATA_TYPE_FLAGS, 0x06,
    0x0b, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME, 'L', 'E', ' ', 'C', 'o', 'u', 'n', 't', 'e', 'r',
    0x03, BLUETOOTH_DATA_TYPE_INCOMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS, 0x10, 0xff,
};

static void swtbt_stack_gatts_setup_once(void)
{
    bd_addr_t null_addr;

    if (gatts_setup)
    {
        return;
    }
    gatts_setup = 1;

    att_server_init(profile_data, att_read_callback, att_write_callback);

    memset(null_addr, 0, 6);
    gap_advertisements_set_params(0x0030, 0x0030, 0, 0, null_addr, 0x07, 0x00);
    gap_advertisements_set_data(sizeof(gatts_adv_data), (uint8_t *)gatts_adv_data);

    gatts_hci_reg.callback = &packet_handler;
    hci_add_event_handler(&gatts_hci_reg);
    gatts_sm_reg.callback = &packet_handler;
    sm_add_event_handler(&gatts_sm_reg);
    att_server_register_packet_handler(packet_handler);

    gatts_heartbeat.process = &heartbeat_handler;
    beat();
}

static void swtbt_stack_gatts_stop_internal(void)
{
    if (!gatts_active)
    {
        return;
    }
    gatts_active = 0;
    gatts_notify_enabled = 0;
    swtbt_stack_run_loop_remove_timer(&gatts_heartbeat);
    gap_advertisements_enable(0);
    bt_shell_printf("[swtbt_stack_gatts] advertising stopped\n");
}

static void swtbt_stack_gatts_start_internal(void)
{
    swtbt_stack_gatts_setup_once();
    if (gatts_active)
    {
        return;
    }
    gatts_active = 1;
    gap_advertisements_enable(1);
    swtbt_stack_run_loop_set_timer(&gatts_heartbeat, HEARTBEAT_PERIOD_MS);
    swtbt_stack_run_loop_add_timer(&gatts_heartbeat);
    bt_shell_printf("[swtbt_stack_gatts] advertising as LE Counter\n");
}

static BT_CMD_SIG(cmd_swtbt_stack_gatts)
{
    if (argc >= 2 && strcmp(argv[1], "start") == 0)
    {
        swtbt_stack_gatts_start_internal();
    }
    else if (argc >= 2 && strcmp(argv[1], "stop") == 0)
    {
        swtbt_stack_gatts_stop_internal();
    }
    else
    {
        bt_shell_printf("Usage: %s start | stop\n", argv[0]);
    }
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_gatts, swtbt_stack_gatts, "start | stop", "swtbt_stack GATT server (LE Counter)");

void cmd_swtbt_stack_gatts_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_gatts, swtbt_stack_gatts, "start | stop", "swtbt_stack GATT server (LE Counter)");
}
