/* Classic Inquiry test: all protocol state belongs to the BTstack Host task. */
#define BTSTACK_FILE__ "swtbt_stack_classic_scan.c"

#include <stdio.h>
#include <string.h>

#include "btstack.h"
#include "swtbt_stack_classic_scan.h"

#define IM_BT_CLASSIC_SCAN_MAX_DEVICES 32
#define IM_BT_CLASSIC_SCAN_NAME_BYTES 64
#define IM_BT_CLASSIC_SCAN_ROUND_UNITS 4U
#define IM_BT_CLASSIC_SCAN_UNIT_MS 1280U
#define IM_BT_CLASSIC_SCAN_COMMAND_TIMEOUT_MS 10000U
#define IM_BT_CLASSIC_SCAN_ROUND_GRACE_MS 5000U

typedef enum {
    SCAN_IDLE,
    SCAN_STARTING,
    SCAN_ACTIVE,
    SCAN_BETWEEN_ROUNDS,
    SCAN_STOPPING,
    SCAN_FAULT
} classic_scan_state_t;

typedef struct {
    bd_addr_t address;
    uint32_t class_of_device;
    uint32_t reports;
    uint16_t clock_offset;
    uint8_t page_scan_repetition_mode;
    uint8_t rssi_available;
    int8_t rssi;
    uint8_t name_truncated;
    char name[IM_BT_CLASSIC_SCAN_NAME_BYTES + 1];
} classic_scan_device_t;

static struct {
    classic_scan_state_t state;
    uint32_t started_at;
    uint32_t elapsed_ms;
    uint32_t reports;
    uint32_t dropped;
    unsigned int device_count;
    unsigned int round;
    uint8_t round_units;
    uint8_t initialized;
    uint8_t started;
    uint8_t single_round;
    uint8_t stop_requested;
    uint8_t cancel_pending;
    uint8_t round_complete;
    uint8_t completion_status;
    const char *stop_reason;
    classic_scan_device_t devices[IM_BT_CLASSIC_SCAN_MAX_DEVICES];
} scan;

static swtbt_stack_packet_callback_registration_t hci_registration;
static swtbt_stack_context_callback_registration_t advance_registration;
static swtbt_stack_timer_source_t operation_timer;
static swtbt_stack_scan_backend_callback_t backend_callback;

static void start_round(void);
static void request_stop(const char *reason);

static const char *state_name(void)
{
    switch (scan.state) {
    case SCAN_IDLE:
        return "idle";
    case SCAN_STARTING:
        return "starting";
    case SCAN_ACTIVE:
        return "scanning";
    case SCAN_BETWEEN_ROUNDS:
        return "round-complete";
    case SCAN_STOPPING:
        return "stopping";
    case SCAN_FAULT:
        return "fault";
    default:
        return "unknown";
    }
}

static void arm_operation_timer(uint32_t milliseconds)
{
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    swtbt_stack_run_loop_set_timer(&operation_timer, milliseconds);
    swtbt_stack_run_loop_add_timer(&operation_timer);
}

static void finish_scan(const char *reason, uint8_t status, int fault)
{
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    if (scan.started) {
        scan.elapsed_ms = swtbt_stack_run_loop_get_time_ms() - scan.started_at;
    }
    scan.state = fault ? SCAN_FAULT : SCAN_IDLE;
    scan.round_complete = 0;
    scan.cancel_pending = 0;
    scan.stop_requested = 0;
    scan.stop_reason = reason;
    printf("[swtbt_stack_classic_scan] %s: %s status=0x%02x devices=%u "
           "reports=%lu dropped=%lu elapsed=%lums\n",
           fault || status != ERROR_CODE_SUCCESS ? "failed" : "finished", reason, status,
           scan.device_count, (unsigned long)scan.reports, (unsigned long)scan.dropped,
           (unsigned long)scan.elapsed_ms);
    if (fault) {
        printf("[swtbt_stack_classic_scan] controller state unknown; await confirmed cleanup\n");
    }
    if (backend_callback != NULL) {
        backend_callback(BTSTACK_SCAN_CLASSIC,
                         fault || status != ERROR_CODE_SUCCESS ? BTSTACK_SCAN_BACKEND_FAILED
                                                               : BTSTACK_SCAN_BACKEND_FINISHED,
                         status, fault);
    }
}

static void advance_on_host(void *context)
{
    (void)context;
    if (scan.state != SCAN_BETWEEN_ROUNDS || !scan.round_complete || scan.cancel_pending) {
        return;
    }
    scan.round_complete = 0;
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    if (scan.completion_status != ERROR_CODE_SUCCESS) {
        finish_scan("inquiry complete error", scan.completion_status, 0);
    } else if (scan.stop_requested) {
        finish_scan(scan.stop_reason, ERROR_CODE_SUCCESS, 0);
    } else if (scan.single_round) {
        finish_scan("round complete", ERROR_CODE_SUCCESS, 0);
    } else {
        start_round();
    }
}

static void operation_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    if (scan.state != SCAN_IDLE && scan.state != SCAN_FAULT) {
        /* An absent acknowledgement/complete event cannot prove radio idle. */
        finish_scan("inquiry operation timeout", ERROR_CODE_CONNECTION_TIMEOUT, 1);
    }
}

static void start_round(void)
{
    int result;

    scan.round_units = IM_BT_CLASSIC_SCAN_ROUND_UNITS;
    scan.completion_status = ERROR_CODE_SUCCESS;
    scan.round_complete = 0;
    scan.state = SCAN_STARTING;
    arm_operation_timer(IM_BT_CLASSIC_SCAN_COMMAND_TIMEOUT_MS);
    result = gap_inquiry_start(scan.round_units);
    if (result != ERROR_CODE_SUCCESS) {
        finish_scan("inquiry start rejected", (uint8_t)result, 0);
        return;
    }
    scan.round++;
    printf("[swtbt_stack_classic_scan] inquiry requested: round=%u units=%u (%lums)\n", scan.round,
           scan.round_units, (unsigned long)(scan.round_units * IM_BT_CLASSIC_SCAN_UNIT_MS));
}

static void request_stop(const char *reason)
{
    int result;

    if (scan.state == SCAN_IDLE) {
        printf("[swtbt_stack_classic_scan] already idle\n");
        return;
    }
    if (scan.state == SCAN_FAULT) {
        printf("[swtbt_stack_classic_scan] fault: restart Host/controller before retry\n");
        return;
    }
    if (!scan.stop_requested) {
        scan.stop_reason = reason;
    }
    scan.stop_requested = 1;
    if (scan.state == SCAN_STARTING) {
        /* gap_inquiry_stop cannot safely cancel every pending-start substate.
         * Wait for Command Status, then cancel the accepted Inquiry. */
        printf("[swtbt_stack_classic_scan] stop pending inquiry start confirmation\n");
        return;
    }
    if (scan.state == SCAN_BETWEEN_ROUNDS) {
        swtbt_stack_run_loop_execute_on_main_thread(&advance_registration);
        return;
    }
    if (scan.state == SCAN_STOPPING) {
        return;
    }
    scan.state = SCAN_STOPPING;
    scan.cancel_pending = 1;
    arm_operation_timer(IM_BT_CLASSIC_SCAN_COMMAND_TIMEOUT_MS);
    result = gap_inquiry_stop();
    if (result != ERROR_CODE_SUCCESS) {
        finish_scan("inquiry cancel rejected", (uint8_t)result, 1);
        return;
    }
    printf("[swtbt_stack_classic_scan] stopping (%s)\n", scan.stop_reason);
}

static void print_device(unsigned int index)
{
    const classic_scan_device_t *device = &scan.devices[index];
    printf("[swtbt_stack_classic_scan] #%u addr=%s cod=0x%06lx rssi=", index + 1U,
           bd_addr_to_str(device->address), (unsigned long)device->class_of_device);
    if (device->rssi_available) {
        printf("%d", device->rssi);
    } else {
        printf("n/a");
    }
    printf(" name=\"%s\"%s reports=%lu\n", device->name[0] ? device->name : "(not in EIR)",
           device->name_truncated ? " [truncated]" : "", (unsigned long)device->reports);
}

static void handle_result(const uint8_t *packet, uint16_t size)
{
    bd_addr_t address;
    classic_scan_device_t *device;
    unsigned int index;
    int changed = 0;

    if (scan.state != SCAN_ACTIVE || scan.stop_requested || size < 27) {
        return;
    }
    if (gap_event_inquiry_result_get_name_len(packet) > size - 27U) {
        return;
    }
    scan.reports++;
    gap_event_inquiry_result_get_bd_addr(packet, address);
    for (index = 0; index < scan.device_count; index++) {
        if (bd_addr_cmp(scan.devices[index].address, address) == 0) {
            break;
        }
    }
    if (index == scan.device_count) {
        if (scan.device_count == IM_BT_CLASSIC_SCAN_MAX_DEVICES) {
            if (scan.dropped++ == 0) {
                printf("[swtbt_stack_classic_scan] device cache full (%u); "
                       "new reports will be counted as dropped\n",
                       IM_BT_CLASSIC_SCAN_MAX_DEVICES);
            }
            return;
        }
        scan.device_count++;
        bd_addr_copy(scan.devices[index].address, address);
        changed = 1;
    }
    device = &scan.devices[index];
    device->reports++;
    device->class_of_device = gap_event_inquiry_result_get_class_of_device(packet);
    device->page_scan_repetition_mode =
        gap_event_inquiry_result_get_page_scan_repetition_mode(packet);
    device->clock_offset = gap_event_inquiry_result_get_clock_offset(packet);
    if (gap_event_inquiry_result_get_rssi_available(packet)) {
        device->rssi_available = 1;
        device->rssi = gap_event_inquiry_result_get_rssi(packet);
    }
    if (gap_event_inquiry_result_get_name_available(packet)) {
        char name[IM_BT_CLASSIC_SCAN_NAME_BYTES + 1];
        unsigned int length = gap_event_inquiry_result_get_name_len(packet);
        unsigned int i;
        const uint8_t *source = gap_event_inquiry_result_get_name(packet);
        device->name_truncated = length > IM_BT_CLASSIC_SCAN_NAME_BYTES;
        if (length > IM_BT_CLASSIC_SCAN_NAME_BYTES) {
            length = IM_BT_CLASSIC_SCAN_NAME_BYTES;
        }
        for (i = 0; i < length; i++) {
            name[i] = source[i] < 0x20 || source[i] == 0x7f ? '.' : (char)source[i];
        }
        name[length] = '\0';
        if (length != 0 && strcmp(name, device->name) != 0) {
            memcpy(device->name, name, length + 1U);
            changed = 1;
        }
    }
    if (changed) {
        print_device(index);
    }
}

static void handle_inquiry_status(uint8_t status)
{
    if (scan.state != SCAN_STARTING) {
        return;
    }
    if (status != ERROR_CODE_SUCCESS) {
        finish_scan("controller rejected inquiry", status, 0);
        return;
    }
    scan.state = SCAN_ACTIVE;
    if (!scan.started) {
        scan.started = 1;
        scan.started_at = swtbt_stack_run_loop_get_time_ms();
        printf("[swtbt_stack_classic_scan] scanning\n");
    }
    arm_operation_timer(scan.round_units * IM_BT_CLASSIC_SCAN_UNIT_MS +
                        IM_BT_CLASSIC_SCAN_ROUND_GRACE_MS);
    if (backend_callback != NULL) {
        backend_callback(BTSTACK_SCAN_CLASSIC, BTSTACK_SCAN_BACKEND_STARTED, 0, 0);
    }
    if (scan.stop_requested) {
        request_stop(scan.stop_reason);
    }
}

static void packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    if (packet_type != HCI_EVENT_PACKET || size < 2 || size < (uint16_t)packet[1] + 2U) {
        return;
    }
    switch (hci_event_packet_get_type(packet)) {
    case BTSTACK_EVENT_STATE:
        if (size < 3) {
            break;
        }
        if (swtbt_stack_event_state_get_state(packet) == HCI_STATE_WORKING) {
            printf("[swtbt_stack_classic_scan] stack ready: BR/EDR=%u LE=%u\n",
                   hci_classic_supported(), hci_le_supported());
        } else if (scan.state != SCAN_IDLE && scan.state != SCAN_FAULT) {
            finish_scan("stack left WORKING", ERROR_CODE_COMMAND_DISALLOWED,
                        swtbt_stack_event_state_get_state(packet) != HCI_STATE_OFF);
        } else if (scan.state == SCAN_FAULT &&
                   swtbt_stack_event_state_get_state(packet) == HCI_STATE_OFF) {
            scan.state = SCAN_IDLE;
            printf("[swtbt_stack_classic_scan] stack off; fault cleared\n");
        }
        break;
    case HCI_EVENT_COMMAND_STATUS:
        if (size >= 6 &&
            hci_event_command_status_get_command_opcode(packet) == HCI_OPCODE_HCI_INQUIRY) {
            uint8_t status = hci_event_command_status_get_status(packet);
            if (scan.state == SCAN_FAULT) {
                if (status != ERROR_CODE_SUCCESS) {
                    finish_scan("late inquiry start rejected", status, 0);
                } else {
                    scan.state = SCAN_ACTIVE;
                    request_stop("late inquiry start");
                }
            } else {
                handle_inquiry_status(status);
            }
        }
        break;
    case GAP_EVENT_INQUIRY_RESULT:
        handle_result(packet, size);
        break;
    case GAP_EVENT_INQUIRY_COMPLETE:
        if (size >= 3 && (scan.state == SCAN_ACTIVE || scan.state == SCAN_STOPPING)) {
            scan.round_complete = 1;
            scan.completion_status = gap_event_inquiry_complete_get_status(packet);
            scan.state = SCAN_BETWEEN_ROUNDS;
            /* BTstack emits this GAP event before the original HCI event.
             * Defer decisions until raw completion/cancel status is seen. */
            swtbt_stack_run_loop_execute_on_main_thread(&advance_registration);
        }
        break;
    case HCI_EVENT_INQUIRY_COMPLETE:
        if (size >= 3 && scan.state == SCAN_FAULT) {
            finish_scan("late inquiry completion", hci_event_inquiry_complete_get_status(packet),
                        0);
        } else if (size >= 3 && scan.round_complete) {
            scan.completion_status = hci_event_inquiry_complete_get_status(packet);
        }
        break;
    case HCI_EVENT_COMMAND_COMPLETE:
        if (size >= 6 && scan.state == SCAN_FAULT &&
            hci_event_command_complete_get_command_opcode(packet) ==
                HCI_OPCODE_HCI_INQUIRY_CANCEL &&
            hci_event_command_complete_get_return_parameters(packet)[0] == ERROR_CODE_SUCCESS) {
            finish_scan("late inquiry cancel", 0, 0);
            break;
        }
        if (size >= 6 && scan.cancel_pending &&
            hci_event_command_complete_get_command_opcode(packet) ==
                HCI_OPCODE_HCI_INQUIRY_CANCEL) {
            uint8_t status = hci_event_command_complete_get_return_parameters(packet)[0];
            if (status != ERROR_CODE_SUCCESS) {
                finish_scan("controller rejected cancel", status, 1);
            } else {
                scan.cancel_pending = 0;
                swtbt_stack_run_loop_execute_on_main_thread(&advance_registration);
            }
        }
        break;
    case HCI_EVENT_HARDWARE_ERROR:
        if (size >= 3) {
            finish_scan("controller hardware error", packet[2], 1);
        }
        break;
    default:
        break;
    }
}

uint8_t swtbt_stack_classic_scan_start_on_host(int single_round)
{
    if (scan.state != SCAN_IDLE || hci_get_state() != HCI_STATE_WORKING) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    if (!hci_classic_supported()) {
        return ERROR_CODE_UNSUPPORTED_FEATURE_OR_PARAMETER_VALUE;
    }
    scan.started = 0;
    scan.single_round = single_round != 0;
    scan.stop_requested = 0;
    scan.cancel_pending = 0;
    scan.round_complete = 0;
    scan.elapsed_ms = 0;
    scan.round = 0;
    scan.stop_reason = "none";
    start_round();
    return ERROR_CODE_SUCCESS;
}

void swtbt_stack_classic_scan_stop_on_host(void)
{
    request_stop("coordinator");
}

void swtbt_stack_classic_scan_reset_on_host(void)
{
    scan.reports = 0;
    scan.dropped = 0;
    scan.device_count = 0;
    memset(scan.devices, 0, sizeof(scan.devices));
}

void swtbt_stack_classic_scan_status_on_host(void)
{
    printf("[swtbt_stack_classic_scan] state=%s round=%u devices=%u reports=%lu dropped=%lu\n",
           state_name(), scan.round, scan.device_count, (unsigned long)scan.reports,
           (unsigned long)scan.dropped);
}

void swtbt_stack_classic_scan_list_on_host(void)
{
    unsigned int i;
    printf("[swtbt_stack_classic_scan] cached devices=%u\n", scan.device_count);
    for (i = 0; i < scan.device_count; i++) {
        print_device(i);
    }
}

void swtbt_stack_classic_scan_init(swtbt_stack_scan_backend_callback_t callback)
{
    backend_callback = callback;
    if (scan.initialized) {
        return;
    }
    scan.initialized = 1;
    scan.stop_reason = "none";
    advance_registration.callback = advance_on_host;
    operation_timer.process = operation_timeout;
    hci_registration.callback = packet_handler;
    hci_add_event_handler(&hci_registration);
    hci_set_inquiry_mode(INQUIRY_MODE_RSSI_AND_EIR);
}
