/* One-speaker AVRCP Controller + Target test. All protocol state and APIs run
 * on the Host; the serial shell only posts copied requests to demo_dispatch. */
#include <stdio.h>
#include <string.h>

#include "btstack.h"
#include "demo/a2dp_sink/swtbt_stack_a2dp_sink.h"
#include "demo/a2dp_source/swtbt_stack_a2dp_source.h"
#include "demo/classic/swtbt_stack_classic.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "im_bt_skw6621.h"
#include "shell_macro.h"
#include "swtbt_stack_avrcp.h"

#define IM_BT_AVRCP_SETUP_TIMEOUT_MS 45000U
#define IM_BT_AVRCP_CLOSE_TIMEOUT_MS 10000U

typedef enum {
    REMOTE_IDLE,
    REMOTE_CONNECTING,
    REMOTE_CONNECTED,
    REMOTE_DISCONNECTING,
    REMOTE_FAULT
} remote_state_t;

typedef enum {
    REQ_CONNECT,
    REQ_DISCONNECT,
    REQ_STATUS,
    REQ_VOLUME,
    REQ_UP,
    REQ_DOWN
} request_type_t;

typedef struct {
    request_type_t type;
    uint8_t volume;
} remote_request_t;

typedef char
    remote_request_fits_queue[sizeof(remote_request_t) <= BTSTACK_DEMO_REQUEST_BYTES ? 1 : -1];

static struct {
    remote_state_t state;
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint16_t cid;
    uint8_t initialized, protocol_initialized, target_registered, controller_registered;
    uint8_t channel_open, disconnect_requested;
    uint8_t volume_valid, actual_volume, last_status;
    avrcp_playback_status_t playback;
} remote;

static swtbt_stack_timer_source_t operation_timer;
static uint8_t target_record[256];
static uint8_t controller_record[256];
/* File metadata/position are not exposed yet. Never advertise the removed
 * test melody as the selected track; strings must outlive the Host. */
static const avrcp_track_t file_track = {
    {0, 0, 0, 0, 0, 0, 0, 1}, 1, "Local audio file", "G32S10", "Bluetooth audio", "", 0, 0};

static const char *state_name(void)
{
    static const char *names[] = {"idle", "connecting", "connected", "disconnecting", "fault"};
    return names[remote.state];
}

static bool secure_link(bd_addr_t peer, hci_con_handle_t *handle)
{
    return hci_get_state() == HCI_STATE_WORKING && im_bt_skw6621_accept_on_host() &&
           swtbt_stack_classic_get_link_on_host(peer, handle) &&
           gap_security_level(*handle) >= LEVEL_2;
}

static bool selected_link(void)
{
    bd_addr_t peer;
    hci_con_handle_t handle;
    return secure_link(peer, &handle) && handle == remote.handle &&
           bd_addr_cmp(peer, remote.peer) == 0;
}

static void arm_timer(uint32_t timeout)
{
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    swtbt_stack_run_loop_set_timer(&operation_timer, timeout);
    swtbt_stack_run_loop_add_timer(&operation_timer);
}

static void become_idle(uint8_t status)
{
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    remote.state = REMOTE_IDLE;
    remote.cid = 0;
    remote.handle = HCI_CON_HANDLE_INVALID;
    memset(remote.peer, 0, sizeof(remote.peer));
    remote.channel_open = remote.disconnect_requested = remote.volume_valid = 0;
    remote.last_status = status;
}

void swtbt_stack_avrcp_reset_on_host(void)
{
    become_idle(ERROR_CODE_SUCCESS);
    remote.playback = AVRCP_PLAYBACK_STATUS_STOPPED;
}

bool swtbt_stack_avrcp_active_on_host(void)
{
    return remote.state != REMOTE_IDLE;
}

void swtbt_stack_avrcp_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot)
{
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->initialized = remote.initialized;
    bd_addr_copy(snapshot->peer, remote.peer);
    snapshot->handle = remote.handle;
    snapshot->last_status = remote.last_status;
    if (remote.state == REMOTE_IDLE) {
        snapshot->phase = BTSTACK_DEMO_LINK_IDLE;
    } else if (remote.state == REMOTE_FAULT) {
        snapshot->phase = BTSTACK_DEMO_LINK_FAULT;
    } else if (remote.state == REMOTE_DISCONNECTING) {
        snapshot->phase = BTSTACK_DEMO_LINK_CLOSING;
    } else if (remote.state == REMOTE_CONNECTED && remote.channel_open) {
        snapshot->phase = BTSTACK_DEMO_LINK_READY;
    } else {
        snapshot->phase = BTSTACK_DEMO_LINK_PENDING;
    }
}

static void operation_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    remote.last_status = ERROR_CODE_CONNECTION_TIMEOUT;
    remote.disconnect_requested = 1;
    remote.state = REMOTE_FAULT;
    /* avrcp_disconnect cannot cancel an SDP query: it only closes an existing
     * L2CAP channel. Retain the selection and close a late successful channel. */
    printf("[swtbt_stack_avrcp] timeout; awaiting late profile cleanup\n");
}

static uint8_t close_channel(void)
{
    uint8_t status;
    remote.state = REMOTE_DISCONNECTING;
    arm_timer(IM_BT_AVRCP_CLOSE_TIMEOUT_MS);
    status = avrcp_disconnect(remote.cid);
    /* Some transports may synchronously deliver the release callback. */
    if (remote.state == REMOTE_IDLE) {
        return status;
    }
    if (status != ERROR_CODE_SUCCESS) {
        remote.last_status = status;
        remote.state = REMOTE_FAULT;
        printf("[swtbt_stack_avrcp] disconnect rejected status=0x%02x; awaiting cleanup\n", status);
    }
    return status;
}

void swtbt_stack_avrcp_disconnect_on_host(void)
{
    if (remote.state == REMOTE_IDLE || remote.state == REMOTE_DISCONNECTING) {
        return;
    }
    remote.disconnect_requested = 1;
    if (remote.channel_open) {
        (void)close_channel();
        return;
    }
    if (remote.state != REMOTE_FAULT) {
        remote.state = REMOTE_DISCONNECTING;
        arm_timer(IM_BT_AVRCP_CLOSE_TIMEOUT_MS);
    }
    printf("[swtbt_stack_avrcp] cancellation queued; late connection will be closed\n");
}

uint8_t swtbt_stack_avrcp_connect_on_host(const bd_addr_t address)
{
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint16_t cid = 0;
    uint8_t status;
    if (!remote.initialized || address == NULL || !secure_link(peer, &handle) ||
        bd_addr_cmp(address, peer) != 0 || remote.state != REMOTE_IDLE) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    bd_addr_copy(remote.peer, peer);
    remote.handle = handle;
    remote.cid = 0;
    remote.channel_open = remote.disconnect_requested = remote.volume_valid = 0;
    remote.last_status = ERROR_CODE_SUCCESS;
    remote.state = REMOTE_CONNECTING;
    arm_timer(IM_BT_AVRCP_SETUP_TIMEOUT_MS);
    status = avrcp_connect(remote.peer, &cid);
    if (status != ERROR_CODE_SUCCESS) {
        if (remote.state == REMOTE_CONNECTING) {
            become_idle(status);
        }
        return status;
    }
    if (remote.state == REMOTE_CONNECTING && remote.cid == 0) {
        remote.cid = cid;
    }
    printf("[swtbt_stack_avrcp] connecting peer=%s cid=0x%04x\n", bd_addr_to_str(peer), remote.cid);
    return status;
}

uint8_t swtbt_stack_avrcp_volume_on_host(uint8_t volume)
{
    uint8_t status;
    if (volume > 127U) {
        return ERROR_CODE_INVALID_HCI_COMMAND_PARAMETERS;
    }
    if (remote.state != REMOTE_CONNECTED || !selected_link()) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    status = avrcp_controller_set_absolute_volume(remote.cid, volume);
    remote.last_status = status;
    /* Never claim the requested level is the actual level before the response. */
    return status;
}

uint8_t swtbt_stack_avrcp_volume_step_on_host(bool up)
{
    uint8_t status;
    if (remote.state != REMOTE_CONNECTED || !selected_link()) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    status = up ? avrcp_controller_volume_up(remote.cid) : avrcp_controller_volume_down(remote.cid);
    remote.last_status = status;
    return status;
}

void swtbt_stack_avrcp_set_playback_on_host(avrcp_playback_status_t status)
{
    if ((unsigned int)status > AVRCP_PLAYBACK_STATUS_REV_SEEK &&
        status != AVRCP_PLAYBACK_STATUS_ERROR) {
        return;
    }
    remote.playback = status;
    if (remote.state == REMOTE_CONNECTED && selected_link()) {
        (void)avrcp_target_set_playback_status(remote.cid, status);
    }
}

void swtbt_stack_avrcp_status_on_host(void)
{
    printf("[swtbt_stack_avrcp] state=%s peer=%s cid=0x%04x handle=0x%04x "
           "playback=%s last_status=0x%02x\n",
           state_name(), bd_addr_to_str(remote.peer), remote.cid, remote.handle,
           avrcp_play_status2str((uint8_t)remote.playback), remote.last_status);
    if (remote.volume_valid) {
        printf("[swtbt_stack_avrcp] actual_volume=%u/127 (last remote response)\n",
               remote.actual_volume);
    } else {
        printf("[swtbt_stack_avrcp] actual_volume=unknown\n");
    }
}

static bool valid_meta(uint8_t packet_type, const uint8_t *packet, uint16_t size)
{
    return packet_type == HCI_EVENT_PACKET && packet != NULL && size >= 3U &&
           packet[0] == HCI_EVENT_AVRCP_META && (uint16_t)(packet[1] + 2U) == size;
}

static void initialize_channel(void)
{
    uint8_t status;
    avrcp_target_support_event(remote.cid, AVRCP_NOTIFICATION_EVENT_PLAYBACK_STATUS_CHANGED);
    avrcp_target_support_event(remote.cid, AVRCP_NOTIFICATION_EVENT_TRACK_CHANGED);
    avrcp_target_support_event(remote.cid, AVRCP_NOTIFICATION_EVENT_NOW_PLAYING_CONTENT_CHANGED);
    avrcp_target_set_now_playing_info(remote.cid, &file_track, 1);
    avrcp_target_set_playback_status(remote.cid, remote.playback);
    if (im_bt_skw6621_role_on_host() == IM_BT_ROLE_SINK) {
        /* Advertise absolute-volume support so the phone delegates its volume
         * slider to the speaker gain instead of attenuating the source stream. */
        avrcp_target_support_event(remote.cid, AVRCP_NOTIFICATION_EVENT_VOLUME_CHANGED);
        /* Start at the maximum so phones that mirror the sink volume use the
         * phone's full output level. */
        status = avrcp_target_volume_changed(remote.cid, 127U);
        if (status != ERROR_CODE_SUCCESS) {
            printf("[swtbt_stack_avrcp] initial volume report status=0x%02x\n", status);
        }
    }
    status =
        avrcp_controller_enable_notification(remote.cid, AVRCP_NOTIFICATION_EVENT_VOLUME_CHANGED);
    if (status != ERROR_CODE_SUCCESS) {
        printf("[swtbt_stack_avrcp] volume notification request status=0x%02x\n", status);
    }
}

static void connection_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet,
                               uint16_t size)
{
    bd_addr_t peer, current_peer;
    hci_con_handle_t handle, current_handle;
    uint16_t cid;
    uint8_t status;
    (void)channel;
    if (!valid_meta(packet_type, packet, size)) {
        return;
    }
    switch (packet[2]) {
    case AVRCP_SUBEVENT_CONNECTION_ESTABLISHED:
        if (size < 14U) {
            return;
        }
        cid = avrcp_subevent_connection_established_get_avrcp_cid(packet);
        status = avrcp_subevent_connection_established_get_status(packet);
        if (cid == 0) {
            return;
        }
        avrcp_subevent_connection_established_get_bd_addr(packet, peer);
        handle = avrcp_subevent_connection_established_get_con_handle(packet);
        if (!remote.initialized) {
            if (status == ERROR_CODE_SUCCESS) {
                (void)avrcp_disconnect(cid);
            }
            return;
        }
        if (remote.state == REMOTE_IDLE) {
            /* A paired speaker may initiate AVRCP on the retained ACL. */
            if (status != ERROR_CODE_SUCCESS) {
                return;
            }
            if (!secure_link(current_peer, &current_handle) || handle != current_handle ||
                bd_addr_cmp(peer, current_peer) != 0) {
                printf("[swtbt_stack_avrcp] rejecting AVRCP outside the selected secure ACL\n");
                (void)avrcp_disconnect(cid);
                return;
            }
            bd_addr_copy(remote.peer, peer);
            remote.handle = handle;
            remote.cid = cid;
        } else if (bd_addr_cmp(peer, remote.peer) != 0 || (remote.cid != 0 && cid != remote.cid)) {
            printf("[swtbt_stack_avrcp] ignoring unrelated connection event cid=0x%04x\n", cid);
            if (status == ERROR_CODE_SUCCESS) {
                (void)avrcp_disconnect(cid);
            }
            return;
        }
        if (status != ERROR_CODE_SUCCESS) {
            if (!remote.channel_open) {
                become_idle(status);
                printf("[swtbt_stack_avrcp] connection failed status=0x%02x\n", status);
            }
            return;
        }
        if (remote.channel_open &&
            (remote.state == REMOTE_CONNECTED || remote.state == REMOTE_DISCONNECTING)) {
            return;
        }
        remote.cid = cid;
        remote.channel_open = 1;
        if (handle != remote.handle || !selected_link() || remote.disconnect_requested ||
            remote.state == REMOTE_FAULT || remote.state == REMOTE_DISCONNECTING) {
            remote.disconnect_requested = 1;
            (void)close_channel();
            return;
        }
        swtbt_stack_run_loop_remove_timer(&operation_timer);
        remote.state = REMOTE_CONNECTED;
        remote.last_status = ERROR_CODE_SUCCESS;
        remote.volume_valid = 0;
        initialize_channel();
        printf("[swtbt_stack_avrcp] connected peer=%s cid=0x%04x\n", bd_addr_to_str(remote.peer),
               cid);
        break;
    case AVRCP_SUBEVENT_CONNECTION_RELEASED:
        if (size < 5U || remote.state == REMOTE_IDLE) {
            return;
        }
        cid = avrcp_subevent_connection_released_get_avrcp_cid(packet);
        if (cid != remote.cid) {
            return;
        }
        become_idle(ERROR_CODE_SUCCESS);
        printf("[swtbt_stack_avrcp] released cid=0x%04x\n", cid);
        break;
    default:
        break;
    }
}

static void controller_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet,
                               uint16_t size)
{
    uint8_t command_type, volume, status;
    (void)channel;
    if (!valid_meta(packet_type, packet, size) || size < 5U || remote.state != REMOTE_CONNECTED ||
        !selected_link() || little_endian_read_16(packet, 3) != remote.cid) {
        return;
    }
    switch (packet[2]) {
    case AVRCP_SUBEVENT_NOTIFICATION_VOLUME_CHANGED:
        if (size < 7U) {
            return;
        }
        command_type = avrcp_subevent_notification_volume_changed_get_command_type(packet);
        volume = avrcp_subevent_notification_volume_changed_get_absolute_volume(packet);
        if ((command_type == AVRCP_CTYPE_RESPONSE_INTERIM ||
             command_type == AVRCP_CTYPE_RESPONSE_CHANGED_STABLE) &&
            volume <= 127U) {
            remote.actual_volume = volume;
            remote.volume_valid = 1;
            printf("[swtbt_stack_avrcp] remote volume=%u/127 notification=0x%02x\n", volume,
                   command_type);
        } else {
            printf("[swtbt_stack_avrcp] volume notification response=0x%02x\n", command_type);
        }
        break;
    case AVRCP_SUBEVENT_SET_ABSOLUTE_VOLUME_RESPONSE:
        if (size < 7U) {
            return;
        }
        command_type = avrcp_subevent_set_absolute_volume_response_get_command_type(packet);
        volume = avrcp_subevent_set_absolute_volume_response_get_absolute_volume(packet);
        if (command_type == AVRCP_CTYPE_RESPONSE_ACCEPTED && volume <= 127U) {
            remote.actual_volume = volume;
            remote.volume_valid = 1;
            printf("[swtbt_stack_avrcp] set-volume accepted actual=%u/127\n", volume);
        } else {
            printf("[swtbt_stack_avrcp] set-volume response=0x%02x payload=0x%02x\n", command_type,
                   volume);
        }
        break;
    case AVRCP_SUBEVENT_OPERATION_COMPLETE:
        if (size < 10U) {
            return;
        }
        status = avrcp_subevent_operation_complete_get_status(packet);
        remote.last_status = status;
        printf("[swtbt_stack_avrcp] remote operation=0x%02x response=0x%02x status=0x%02x\n",
               avrcp_subevent_operation_complete_get_operation_id(packet),
               avrcp_subevent_operation_complete_get_command_type(packet), status);
        break;
    default:
        break;
    }
}

static void target_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    uint8_t operation, status;
    uint8_t volume;
    (void)channel;
    if (packet_type != HCI_EVENT_PACKET || packet == NULL || size < 5U ||
        packet[0] != HCI_EVENT_AVRCP_META) {
        return;
    }
    /* Local avrcp_target.c:avrcp_target_emit_operation sets event[1] from its
     * maximum-sized array, but passes only 8 + operands_length to the callback.
     * For this event use the actual callback size and operand bounds below. */
    if ((packet[2] != AVRCP_SUBEVENT_OPERATION && !valid_meta(packet_type, packet, size)) ||
        remote.state != REMOTE_CONNECTED || !selected_link() ||
        little_endian_read_16(packet, 3) != remote.cid) {
        return;
    }
    switch (packet[2]) {
    case AVRCP_SUBEVENT_NOTIFICATION_VOLUME_CHANGED:
        if (im_bt_skw6621_role_on_host() != IM_BT_ROLE_SINK) {
            break;
        }
        volume = avrcp_subevent_notification_volume_changed_get_absolute_volume(packet);
        status = avrcp_target_adjust_absolute_volume(remote.cid, volume);
        if (status != ERROR_CODE_SUCCESS) {
            printf("[swtbt_stack_avrcp] adjust-volume response status=0x%02x\n", status);
        }
        swtbt_stack_a2dp_sink_set_volume(volume);
        break;
    case AVRCP_SUBEVENT_PLAY_STATUS_QUERY:
        status = avrcp_target_play_status(remote.cid, 0xFFFFFFFFU, 0xFFFFFFFFU, remote.playback);
        if (status != ERROR_CODE_SUCCESS) {
            printf("[swtbt_stack_avrcp] play-status response status=0x%02x\n", status);
        }
        break;
    case AVRCP_SUBEVENT_OPERATION:
        if (size < 8U ||
            avrcp_subevent_operation_get_operands_length(packet) >
                AVRCP_MAX_COMMAND_PARAMETER_LENGTH ||
            (uint16_t)(8U + avrcp_subevent_operation_get_operands_length(packet)) > size ||
            !avrcp_subevent_operation_get_button_pressed(packet)) {
            return;
        }
        if (im_bt_skw6621_role_on_host() != IM_BT_ROLE_SOURCE || !im_bt_skw6621_accept_on_host()) {
            return;
        }
        operation = avrcp_subevent_operation_get_operation_id(packet);
        /* The stack has already sent the AV/C pass-through response. */
        switch (operation) {
        case AVRCP_OPERATION_ID_PLAY:
            status = swtbt_stack_a2dp_play_on_host();
            break;
        case AVRCP_OPERATION_ID_PAUSE:
            status = swtbt_stack_a2dp_pause_on_host();
            break;
        case AVRCP_OPERATION_ID_STOP:
            status = swtbt_stack_a2dp_stop_on_host();
            break;
        default:
            return;
        }
        printf("[swtbt_stack_avrcp] speaker key=0x%02x A2DP status=0x%02x\n", operation, status);
        break;
    default:
        break;
    }
}

void swtbt_stack_avrcp_init(void)
{
    uint8_t status;
    if (remote.initialized) {
        return;
    }
    if (!remote.protocol_initialized) {
        swtbt_stack_run_loop_set_timer_handler(&operation_timer, operation_timeout);
        swtbt_stack_avrcp_reset_on_host();
        avrcp_init();
        avrcp_register_packet_handler(connection_handler);
        avrcp_target_init();
        avrcp_target_register_packet_handler(target_handler);
        avrcp_controller_init();
        avrcp_controller_register_packet_handler(controller_handler);
        avrcp_target_create_sdp_record(target_record, sdp_create_service_record_handle(),
                                       AVRCP_FEATURE_MASK_CATEGORY_PLAYER_OR_RECORDER, NULL, NULL);
        swtbt_stack_assert(de_get_len(target_record) <= sizeof(target_record));
        avrcp_controller_create_sdp_record(controller_record, sdp_create_service_record_handle(),
                                           AVRCP_FEATURE_MASK_CATEGORY_MONITOR_OR_AMPLIFIER, NULL,
                                           NULL);
        swtbt_stack_assert(de_get_len(controller_record) <= sizeof(controller_record));
        remote.protocol_initialized = 1;
    }
    if (!remote.target_registered) {
        status = sdp_register_service(target_record);
        if (status == ERROR_CODE_SUCCESS) {
            remote.target_registered = 1;
        } else {
            remote.last_status = status;
            printf("[swtbt_stack_avrcp] Target SDP registration failed status=0x%02x\n", status);
        }
    }
    if (!remote.controller_registered) {
        status = sdp_register_service(controller_record);
        if (status == ERROR_CODE_SUCCESS) {
            remote.controller_registered = 1;
        } else {
            remote.last_status = status;
            printf("[swtbt_stack_avrcp] Controller SDP registration failed status=0x%02x\n",
                   status);
        }
    }
    remote.initialized = remote.target_registered && remote.controller_registered;
}

static void request_on_host(const void *data, uint16_t size)
{
    const remote_request_t *request = (const remote_request_t *)data;
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint8_t status = ERROR_CODE_SUCCESS;
    if (data == NULL || size != sizeof(*request)) {
        return;
    }
    switch (request->type) {
    case REQ_CONNECT:
        if (!secure_link(peer, &handle)) {
            printf("[swtbt_stack_avrcp] requires paired/encrypted Classic ACL; pair and wait for "
                   "security=2\n");
            return;
        }
        status = swtbt_stack_avrcp_connect_on_host(peer);
        break;
    case REQ_DISCONNECT:
        swtbt_stack_avrcp_disconnect_on_host();
        break;
    case REQ_STATUS:
        swtbt_stack_avrcp_status_on_host();
        break;
    case REQ_VOLUME:
        status = swtbt_stack_avrcp_volume_on_host(request->volume);
        break;
    case REQ_UP:
        status = swtbt_stack_avrcp_volume_step_on_host(true);
        break;
    case REQ_DOWN:
        status = swtbt_stack_avrcp_volume_step_on_host(false);
        break;
    default:
        return;
    }
    if (status != ERROR_CODE_SUCCESS) {
        printf("[swtbt_stack_avrcp] command rejected status=0x%02x state=%s\n", status,
               state_name());
    }
}

static bool parse_volume(const char *text, uint8_t *volume)
{
    unsigned int value = 0, i;
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    for (i = 0; text[i] != '\0'; i++) {
        if (i >= 3U || text[i] < '0' || text[i] > '9') {
            return false;
        }
        value = value * 10U + (unsigned int)(text[i] - '0');
        if (value > 127U) {
            return false;
        }
    }
    *volume = (uint8_t)value;
    return true;
}

static BT_CMD_SIG(cmd_swtbt_stack_avrcp)
{
    remote_request_t request;
    int result;
#ifndef CONFIG_OS_RTT
    (void)arg;
#endif
    memset(&request, 0, sizeof(request));
    if (argc == 2 && strcmp(argv[1], "connect") == 0) {
        request.type = REQ_CONNECT;
    } else if (argc == 2 && strcmp(argv[1], "disconnect") == 0) {
        request.type = REQ_DISCONNECT;
    } else if (argc == 2 && strcmp(argv[1], "status") == 0) {
        request.type = REQ_STATUS;
    } else if (argc == 2 && strcmp(argv[1], "up") == 0) {
        request.type = REQ_UP;
    } else if (argc == 2 && strcmp(argv[1], "down") == 0) {
        request.type = REQ_DOWN;
    } else if (argc == 3 && strcmp(argv[1], "volume") == 0 &&
               parse_volume(argv[2], &request.volume)) {
        request.type = REQ_VOLUME;
    } else {
        bt_shell_printf("Usage: %s connect | disconnect | status | volume <0..127> | up | down\n",
                        argv[0]);
        BT_CMD_RETURN();
    }
    result = swtbt_stack_demo_dispatch_post_classic(request_on_host, &request, sizeof(request));
    if (result == BTSTACK_DEMO_POST_NOT_READY) {
        bt_shell_printf("[swtbt_stack_avrcp] Host not ready; run swtbt_stack_app_start first\n");
    } else if (result == BTSTACK_DEMO_POST_QUEUE_FULL) {
        bt_shell_printf("[swtbt_stack_avrcp] request queue full; retry later\n");
    } else if (result != BTSTACK_DEMO_POST_OK) {
        bt_shell_printf("[swtbt_stack_avrcp] queue rejected request (%d)\n", result);
    }
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_avrcp, swtbt_stack_avrcp,
              "connect|disconnect|status|volume <0..127>|up|down", "AVRCP speaker controls");

void cmd_swtbt_stack_avrcp_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_avrcp, swtbt_stack_avrcp,
                "connect|disconnect|status|volume <0..127>|up|down", "AVRCP speaker controls");
}
