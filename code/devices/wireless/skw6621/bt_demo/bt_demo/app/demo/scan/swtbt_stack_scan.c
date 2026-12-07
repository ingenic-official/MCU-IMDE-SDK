/* Single scan owner and session clock. DUAL alternates BLE and one Inquiry
 * round, waiting for confirmed shutdown before starting the other backend.
 */
#include <stdio.h>
#include <string.h>

#include "ble/swtbt_stack_ble_scan.h"
#include "btstack.h"
#include "classic/swtbt_stack_classic_scan.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "demo/common/swtbt_stack_demo_gap.h"
#include "swtbt_stack_scan.h"

#define IM_BT_SCAN_READY_TIMEOUT_MS 15000U
#define IM_BT_SCAN_DUAL_BLE_PHASE_MS 3000U

typedef enum {
    SESSION_IDLE,
    SESSION_WAIT_READY,
    SESSION_STARTING,
    SESSION_RUNNING,
    SESSION_SWITCHING,
    SESSION_STOPPING,
    SESSION_FAULT
} scan_session_state_t;

typedef enum { REQUEST_START, REQUEST_STOP, REQUEST_STATUS, REQUEST_LIST } request_type_t;

typedef struct {
    request_type_t type;
    swtbt_stack_scan_mode_t mode;
    uint32_t seconds;
} scan_request_t;

static struct {
    scan_session_state_t state;
    swtbt_stack_scan_mode_t mode;
    swtbt_stack_scan_mode_t phase;
    uint32_t id;
    uint32_t seconds;
    uint32_t started_at;
    uint32_t deadline;
    uint32_t elapsed;
    uint8_t initialized;
    uint8_t started;
    uint8_t phase_live;
    uint8_t phase_complete;
    uint8_t phase_status;
    uint8_t phase_fault;
    uint8_t stop_requested;
    uint8_t ble_covered;
    uint8_t classic_covered;
    const char *reason;
} session;

static swtbt_stack_timer_source_t session_timer;
static swtbt_stack_timer_source_t phase_timer;
static swtbt_stack_timer_source_t ready_timer;
static swtbt_stack_packet_callback_registration_t hci_registration;
static swtbt_stack_context_callback_registration_t advance_registration;

static void start_phase(void);
static void stop_session(const char *reason);

static const char *mode_name(swtbt_stack_scan_mode_t mode)
{
    switch (mode) {
    case BTSTACK_SCAN_BLE:
        return "ble";
    case BTSTACK_SCAN_CLASSIC:
        return "classic";
    case BTSTACK_SCAN_DUAL:
        return "dual";
    default:
        return "unknown";
    }
}

static const char *state_name(void)
{
    static const char *names[] = {"idle",      "wait-ready", "starting", "running",
                                  "switching", "stopping",   "fault"};
    return names[session.state];
}

static void finish_session(const char *reason, uint8_t status, int fault)
{
    swtbt_stack_run_loop_remove_timer(&session_timer);
    swtbt_stack_run_loop_remove_timer(&phase_timer);
    swtbt_stack_run_loop_remove_timer(&ready_timer);
    if (session.started) {
        session.elapsed = swtbt_stack_run_loop_get_time_ms() - session.started_at;
    }
    session.state = fault ? SESSION_FAULT : SESSION_IDLE;
    session.phase_live = 0;
    session.phase_complete = 0;
    session.stop_requested = 0;
    session.reason = reason;
    if (!fault) {
        swtbt_stack_demo_gap_release(BTSTACK_DEMO_GAP_OWNER_SCAN);
    }
    printf("[swtbt_stack_scan] session=%lu %s mode=%s reason=%s status=0x%02x "
           "elapsed=%lums coverage: ble=%u classic=%u\n",
           (unsigned long)session.id, fault || status ? "failed" : "finished",
           mode_name(session.mode), reason, status, (unsigned long)session.elapsed,
           session.ble_covered, session.classic_covered);
    if (session.mode == BTSTACK_SCAN_DUAL && (!session.ble_covered || !session.classic_covered)) {
        printf("[swtbt_stack_scan] dual coverage incomplete\n");
    }
    if (fault) {
        printf("[swtbt_stack_scan] await confirmed scan cleanup before retry\n");
    }
}

static void stop_backend(void)
{
    if (session.phase == BTSTACK_SCAN_BLE) {
        swtbt_stack_ble_scan_stop_on_host();
    } else {
        swtbt_stack_classic_scan_stop_on_host();
    }
}

static void advance_on_host(void *context)
{
    (void)context;
    if (session.state == SESSION_WAIT_READY) {
        if (hci_get_state() == HCI_STATE_WORKING) {
            start_phase();
        }
        return;
    }
    if (!session.phase_complete || session.phase_live) {
        return;
    }
    session.phase_complete = 0;
    if (session.phase_fault || session.phase_status) {
        finish_session("backend error", session.phase_status, session.phase_fault);
    } else if (session.stop_requested) {
        finish_session(session.reason, 0, 0);
    } else if (session.seconds != 0 && session.started &&
               (int32_t)(session.deadline - swtbt_stack_run_loop_get_time_ms()) <= 0) {
        finish_session("timeout", 0, 0);
    } else if (session.mode == BTSTACK_SCAN_DUAL) {
        session.phase = session.phase == BTSTACK_SCAN_BLE ? BTSTACK_SCAN_CLASSIC : BTSTACK_SCAN_BLE;
        start_phase();
    } else if (session.mode == BTSTACK_SCAN_CLASSIC) {
        /* Keep even single-mode Inquiry rounds under the session deadline. */
        start_phase();
    } else {
        finish_session("backend finished", 0, 0);
    }
}

static void session_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    stop_session("timeout");
}

static void phase_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    if (session.mode == BTSTACK_SCAN_DUAL && session.phase == BTSTACK_SCAN_BLE &&
        session.state == SESSION_RUNNING && session.phase_live) {
        session.state = SESSION_SWITCHING;
        printf("[swtbt_stack_scan] BLE phase done; waiting for scan disable\n");
        stop_backend();
    }
}

static void ready_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    if (session.state == SESSION_WAIT_READY) {
        finish_session("stack not ready", ERROR_CODE_CONNECTION_TIMEOUT, 0);
    }
}

static void backend_event(swtbt_stack_scan_mode_t mode, swtbt_stack_scan_backend_event_t event,
                          uint8_t status, int fault)
{
    if (session.state == SESSION_FAULT && mode == session.phase &&
        event != BTSTACK_SCAN_BACKEND_STARTED && !fault) {
        finish_session("late backend cleanup", status, 0);
        return;
    }
    if (!session.phase_live || mode != session.phase) {
        return;
    }
    if (event == BTSTACK_SCAN_BACKEND_STARTED) {
        if (mode == BTSTACK_SCAN_BLE) {
            session.ble_covered = 1;
        } else {
            session.classic_covered = 1;
        }
        if (session.stop_requested) {
            return;
        }
        session.state = SESSION_RUNNING;
        if (!session.started) {
            session.started = 1;
            session.started_at = swtbt_stack_run_loop_get_time_ms();
            if (session.seconds != 0) {
                session.deadline = session.started_at + session.seconds * 1000U;
                swtbt_stack_run_loop_set_timer(&session_timer, session.seconds * 1000U);
                swtbt_stack_run_loop_add_timer(&session_timer);
            }
        }
        printf("[swtbt_stack_scan] session=%lu mode=%s phase=%s started duration=%lus "
               "(0=until stop)\n",
               (unsigned long)session.id, mode_name(session.mode), mode_name(mode),
               (unsigned long)session.seconds);
        if (session.mode == BTSTACK_SCAN_DUAL && mode == BTSTACK_SCAN_BLE) {
            swtbt_stack_run_loop_set_timer(&phase_timer, IM_BT_SCAN_DUAL_BLE_PHASE_MS);
            swtbt_stack_run_loop_add_timer(&phase_timer);
        }
        return;
    }
    session.phase_live = 0;
    session.phase_complete = 1;
    session.phase_status = status;
    session.phase_fault = fault != 0;
    swtbt_stack_run_loop_remove_timer(&phase_timer);
    swtbt_stack_run_loop_execute_on_main_thread(&advance_registration);
}

static void start_phase(void)
{
    uint8_t result;
    swtbt_stack_run_loop_remove_timer(&ready_timer);
    if (hci_get_state() != HCI_STATE_WORKING) {
        finish_session("stack not working", ERROR_CODE_COMMAND_DISALLOWED, 0);
        return;
    }
    if ((session.mode != BTSTACK_SCAN_CLASSIC && !hci_le_supported()) ||
        (session.mode != BTSTACK_SCAN_BLE && !hci_classic_supported())) {
        finish_session("requested technology unsupported",
                       ERROR_CODE_UNSUPPORTED_FEATURE_OR_PARAMETER_VALUE, 0);
        return;
    }
    session.state = SESSION_STARTING;
    session.phase_complete = 0;
    session.phase_status = 0;
    session.phase_fault = 0;
    session.phase_live = 1;
    printf("[swtbt_stack_scan] session=%lu starting phase=%s\n", (unsigned long)session.id,
           mode_name(session.phase));
    result = session.phase == BTSTACK_SCAN_BLE ? swtbt_stack_ble_scan_start_on_host()
                                               : swtbt_stack_classic_scan_start_on_host(1);
    if (result != ERROR_CODE_SUCCESS && session.phase_live) {
        backend_event(session.phase, BTSTACK_SCAN_BACKEND_FAILED, result, 0);
    }
}

static void stop_session(const char *reason)
{
    if (session.state == SESSION_IDLE) {
        printf("[swtbt_stack_scan] already idle\n");
        return;
    }
    if (session.state == SESSION_FAULT) {
        printf("[swtbt_stack_scan] fault: restart Host/controller before retry\n");
        return;
    }
    if (!session.stop_requested) {
        session.reason = reason;
    }
    session.stop_requested = 1;
    swtbt_stack_run_loop_remove_timer(&session_timer);
    swtbt_stack_run_loop_remove_timer(&phase_timer);
    swtbt_stack_run_loop_remove_timer(&ready_timer);
    if (session.state == SESSION_WAIT_READY) {
        finish_session("cancelled before ready", 0, 0);
        return;
    }
    session.state = SESSION_STOPPING;
    if (session.phase_live) {
        stop_backend();
    } else {
        swtbt_stack_run_loop_execute_on_main_thread(&advance_registration);
    }
}

void swtbt_stack_scan_stop_on_host(void)
{
    stop_session("role switch");
}

bool swtbt_stack_scan_idle_on_host(void)
{
    return session.state == SESSION_IDLE;
}

static void packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    if (packet_type != HCI_EVENT_PACKET || size < 3 || size < (uint16_t)packet[1] + 2U) {
        return;
    }
    if (hci_event_packet_get_type(packet) == BTSTACK_EVENT_STATE) {
        uint8_t new_state = swtbt_stack_event_state_get_state(packet);
        if (new_state == HCI_STATE_WORKING && session.state == SESSION_WAIT_READY) {
            swtbt_stack_run_loop_execute_on_main_thread(&advance_registration);
        } else if (new_state == HCI_STATE_OFF && session.state == SESSION_FAULT) {
            session.state = SESSION_IDLE;
            swtbt_stack_demo_gap_release(BTSTACK_DEMO_GAP_OWNER_SCAN);
            printf("[swtbt_stack_scan] stack off; fault cleared\n");
        } else if (new_state != HCI_STATE_WORKING && session.state != SESSION_IDLE &&
                   session.state != SESSION_WAIT_READY && session.state != SESSION_FAULT) {
            session.stop_requested = 1;
            session.reason = "stack left WORKING";
        }
    } else if (hci_event_packet_get_type(packet) == HCI_EVENT_HARDWARE_ERROR &&
               !session.phase_live) {
        finish_session("controller hardware error", packet[2], 1);
    }
}

static void handle_request(const void *data, uint16_t size)
{
    scan_request_t request;
    uint32_t elapsed;
    if (size != sizeof(request)) {
        return;
    }
    memcpy(&request, data, sizeof(request));
    switch (request.type) {
    case REQUEST_START:
        if (session.state != SESSION_IDLE) {
            printf("[swtbt_stack_scan] start rejected: state=%s; wait for finish\n", state_name());
            return;
        }
        if (!swtbt_stack_demo_gap_acquire(BTSTACK_DEMO_GAP_OWNER_SCAN)) {
            printf("[swtbt_stack_scan] start rejected: GAP owned by %s\n",
                   swtbt_stack_demo_gap_owner_name());
            return;
        }
        session.id++;
        session.mode = request.mode;
        session.phase =
            request.mode == BTSTACK_SCAN_CLASSIC ? BTSTACK_SCAN_CLASSIC : BTSTACK_SCAN_BLE;
        session.seconds = request.seconds;
        session.started = 0;
        session.stop_requested = 0;
        session.phase_complete = 0;
        session.phase_live = 0;
        session.ble_covered = 0;
        session.classic_covered = 0;
        session.elapsed = 0;
        session.reason = "none";
        swtbt_stack_ble_scan_reset_on_host();
        swtbt_stack_classic_scan_reset_on_host();
        if (hci_get_state() == HCI_STATE_WORKING) {
            start_phase();
        } else {
            session.state = SESSION_WAIT_READY;
            swtbt_stack_run_loop_set_timer(&ready_timer, IM_BT_SCAN_READY_TIMEOUT_MS);
            swtbt_stack_run_loop_add_timer(&ready_timer);
            printf("[swtbt_stack_scan] session=%lu waiting for stack ready\n",
                   (unsigned long)session.id);
        }
        break;
    case REQUEST_STOP:
        stop_session("user");
        break;
    case REQUEST_STATUS:
        elapsed = session.started && session.state != SESSION_IDLE && session.state != SESSION_FAULT
                      ? swtbt_stack_run_loop_get_time_ms() - session.started_at
                      : session.elapsed;
        printf("[swtbt_stack_scan] session=%lu state=%s mode=%s phase=%s strategy=interleaved "
               "duration=%lus elapsed=%lums coverage: ble=%u classic=%u\n",
               (unsigned long)session.id, state_name(), mode_name(session.mode),
               mode_name(session.phase), (unsigned long)session.seconds, (unsigned long)elapsed,
               session.ble_covered, session.classic_covered);
        swtbt_stack_ble_scan_status_on_host();
        swtbt_stack_classic_scan_status_on_host();
        break;
    case REQUEST_LIST:
        swtbt_stack_ble_scan_list_on_host();
        swtbt_stack_classic_scan_list_on_host();
        break;
    default:
        break;
    }
}

static int post_request(request_type_t type, swtbt_stack_scan_mode_t mode, uint32_t seconds)
{
    scan_request_t request;
    request.type = type;
    request.mode = mode;
    request.seconds = seconds;
    return swtbt_stack_demo_dispatch_post_classic(handle_request, &request, sizeof(request));
}

int swtbt_stack_scan_start(swtbt_stack_scan_mode_t mode, uint32_t seconds)
{
    if ((int)mode < 0 || mode > BTSTACK_SCAN_DUAL || seconds > BTSTACK_SCAN_MAX_SECONDS ||
        (mode == BTSTACK_SCAN_DUAL && seconds != 0 && seconds < 10U)) {
        return BTSTACK_DEMO_POST_INVALID;
    }
    return post_request(REQUEST_START, mode, seconds);
}

int swtbt_stack_scan_stop(void)
{
    return post_request(REQUEST_STOP, BTSTACK_SCAN_BLE, 0);
}

int swtbt_stack_scan_status(void)
{
    return post_request(REQUEST_STATUS, BTSTACK_SCAN_BLE, 0);
}

int swtbt_stack_scan_list(void)
{
    return post_request(REQUEST_LIST, BTSTACK_SCAN_BLE, 0);
}

void swtbt_stack_scan_init(void)
{
    if (session.initialized) {
        return;
    }
    session.initialized = 1;
    session.reason = "none";
    session_timer.process = session_timeout;
    phase_timer.process = phase_timeout;
    ready_timer.process = ready_timeout;
    advance_registration.callback = advance_on_host;
    swtbt_stack_ble_scan_init(backend_event);
    swtbt_stack_classic_scan_init(backend_event);
    hci_registration.callback = packet_handler;
    hci_add_event_handler(&hci_registration);
}
