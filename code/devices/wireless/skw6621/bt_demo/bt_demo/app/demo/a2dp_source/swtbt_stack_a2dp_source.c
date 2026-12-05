/* One-speaker A2DP Source test. Protocol callbacks, timers and the encoder run
 * exclusively on the BTstack Host. Classic retains ownership of the ACL. */
#include <stdio.h>
#include <string.h>

#include "btstack.h"
#include "demo/avrcp/swtbt_stack_avrcp.h"
#include "demo/classic/swtbt_stack_classic.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "im_bt_audio_source.h"
#include "im_bt_skw6621.h"
#include "swtbt_stack_a2dp_media.h"
#include "swtbt_stack_a2dp_source.h"

#define IM_BT_SETUP_TIMEOUT_MS 45000U
#define IM_BT_CONTROL_TIMEOUT_MS 10000U

typedef enum {
    AUDIO_IDLE,
    AUDIO_CONNECTING,
    AUDIO_OPEN,
    AUDIO_STARTING,
    AUDIO_STREAMING,
    AUDIO_SUSPENDING,
    AUDIO_DISCONNECTING,
    AUDIO_DRAINING,
    AUDIO_FAULT
} audio_state_t;

typedef enum {
    REQ_CONNECT,
    REQ_DISCONNECT,
    REQ_PLAY,
    REQ_PAUSE,
    REQ_STOP,
    REQ_STATUS
} request_type_t;

typedef struct {
    request_type_t type;
    bd_addr_t address;
    uint8_t have_address;
} audio_request_t;

typedef char
    audio_request_fits_queue[sizeof(audio_request_t) <= BTSTACK_DEMO_REQUEST_BYTES ? 1 : -1];

static struct {
    audio_state_t state;
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint16_t cid;
    uint32_t drain_deadline;
    uint16_t sample_rate;
    uint8_t channels;
    uint8_t seid, initialized, configured, stream_open, play_when_open, rewind;
    uint8_t pause_when_started;
    uint8_t last_status;
    uint8_t trace_muted;
} audio;

static swtbt_stack_timer_source_t operation_timer;
static swtbt_stack_packet_callback_registration_t hci_registration;
static uint8_t source_record[256];
static avdtp_stream_endpoint_t *source_endpoint;
static uint32_t source_record_handle;
static bool source_handler_added;
static uint8_t sbc_configuration[4];
static uint8_t sbc_capabilities[] = {
    ((AVDTP_SBC_44100 | AVDTP_SBC_48000) << 4) | AVDTP_SBC_STEREO | AVDTP_SBC_JOINT_STEREO,
    (AVDTP_SBC_BLOCK_LENGTH_16 << 4) | (AVDTP_SBC_SUBBANDS_8 << 2) |
        AVDTP_SBC_ALLOCATION_METHOD_LOUDNESS,
    2, 53};

static void disconnect_on_host(void);

static void restore_packet_trace(void)
{
    if (!audio.trace_muted) {
        return;
    }
    audio.trace_muted = 0;
    hci_dump_enable_packet_log(true);
}

static const char *state_name(void)
{
    static const char *names[] = {"idle",          "connecting", "open",
                                  "starting",      "streaming",  "suspending",
                                  "disconnecting", "draining",   "fault"};
    return names[audio.state];
}

static void arm_timer(uint32_t delay)
{
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    swtbt_stack_run_loop_set_timer(&operation_timer, delay);
    swtbt_stack_run_loop_add_timer(&operation_timer);
}

static bool secure_link(bd_addr_t peer, hci_con_handle_t *handle)
{
    return hci_get_state() == HCI_STATE_WORKING &&
           im_bt_skw6621_role_on_host() == IM_BT_ROLE_SOURCE && im_bt_skw6621_accept_on_host() &&
           swtbt_stack_classic_get_link_on_host(peer, handle) &&
           gap_security_level(*handle) >= LEVEL_2;
}

static bool selected_link(void)
{
    bd_addr_t peer;
    hci_con_handle_t handle;
    return secure_link(peer, &handle) && handle == audio.handle &&
           bd_addr_cmp(peer, audio.peer) == 0;
}

static void become_idle(uint8_t status)
{
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    swtbt_stack_a2dp_media_reset();
    restore_packet_trace();
    swtbt_stack_avrcp_set_playback_on_host(AVRCP_PLAYBACK_STATUS_STOPPED);
    audio.state = AUDIO_IDLE;
    audio.cid = 0;
    audio.handle = HCI_CON_HANDLE_INVALID;
    audio.configured = audio.stream_open = audio.play_when_open = audio.rewind = 0;
    audio.pause_when_started = 0U;
    audio.sample_rate = 0;
    audio.channels = 0;
    audio.last_status = status;
    printf("[swtbt_stack_a2dp] idle status=0x%02x; Classic ACL managed separately\n", status);
}

static void profile_finished(uint8_t status)
{
    /* avdtp_disconnect can free its object while an uncancellable SDP query is
     * still running. Defer reuse until that shared client really becomes idle.
     * Checking on a later timer also lets the current SDP callback unwind. */
    if (audio.state == AUDIO_DISCONNECTING && !sdp_client_ready()) {
        swtbt_stack_a2dp_media_reset();
        audio.configured = audio.stream_open = audio.play_when_open = audio.rewind = 0;
        audio.cid = 0;
        audio.last_status = status;
        audio.state = AUDIO_DRAINING;
        audio.drain_deadline = swtbt_stack_run_loop_get_time_ms() + IM_BT_CONTROL_TIMEOUT_MS;
        arm_timer(100);
        printf("[swtbt_stack_a2dp] draining pending SDP; waiting before profile reuse\n");
        return;
    }
    become_idle(status);
}

static void operation_timeout(swtbt_stack_timer_source_t *timer)
{
    (void)timer;
    if (audio.state == AUDIO_DRAINING) {
        if (sdp_client_ready()) {
            become_idle(audio.last_status);
            return;
        }
        if ((int32_t)(swtbt_stack_run_loop_get_time_ms() - audio.drain_deadline) < 0) {
            arm_timer(100);
            return;
        }
        audio.state = AUDIO_FAULT;
        audio.last_status = ERROR_CODE_CONNECTION_TIMEOUT;
        printf(
            "[swtbt_stack_a2dp] pending SDP did not drain; disconnect Classic ACL before retry\n");
        arm_timer(100);
        return;
    }
    audio.last_status = ERROR_CODE_CONNECTION_TIMEOUT;
    if (audio.state == AUDIO_DISCONNECTING || audio.state == AUDIO_FAULT) {
        swtbt_stack_a2dp_media_stop();
        if (sdp_client_ready() && *avdtp_get_connections() == NULL &&
            hci_connection_for_handle(audio.handle) == NULL) {
            become_idle(audio.last_status);
            return;
        }
        audio.state = AUDIO_FAULT;
        /* A late SDP completion after ACL release must still allow a safe,
         * explicit role-switch retry. Retain the handler and poll, not reuse. */
        arm_timer(100);
        printf("[swtbt_stack_a2dp] cleanup unconfirmed; disconnect Classic ACL before retry\n");
        return;
    }
    printf("[swtbt_stack_a2dp] operation timeout state=%s; closing profiles\n", state_name());
    disconnect_on_host();
}

static void disconnect_on_host(void)
{
    uint8_t status;
    swtbt_stack_a2dp_media_stop();
    restore_packet_trace();
    swtbt_stack_avrcp_set_playback_on_host(AVRCP_PLAYBACK_STATUS_STOPPED);
    swtbt_stack_avrcp_disconnect_on_host();
    audio.play_when_open = 0;
    if (audio.state == AUDIO_IDLE || audio.state == AUDIO_DRAINING) {
        return;
    }
    audio.state = AUDIO_DISCONNECTING;
    arm_timer(IM_BT_CONTROL_TIMEOUT_MS);
    status =
        audio.cid ? a2dp_source_disconnect(audio.cid) : ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER;
    /* An in-flight SDP connection can synchronously emit an open-failed event. */
    if (audio.state == AUDIO_IDLE || audio.state == AUDIO_DRAINING) {
        return;
    }
    if (status != ERROR_CODE_SUCCESS) {
        audio.state = AUDIO_FAULT;
        audio.last_status = status;
        printf("[swtbt_stack_a2dp] disconnect rejected status=0x%02x; close Classic ACL\n", status);
    } else {
        printf("[swtbt_stack_a2dp] disconnect requested; waiting for profile release\n");
    }
}

static void media_error(void)
{
    audio.last_status = ERROR_CODE_UNSPECIFIED_ERROR;
    printf("[swtbt_stack_a2dp] media failed; closing profiles\n");
    disconnect_on_host();
}

uint8_t swtbt_stack_a2dp_play_on_host(void)
{
    uint8_t status;
    im_bt_audio_source_status_t input;
    (void)im_bt_audio_source_status_get(&input);
    if (!input.active || (input.eos && input.buffered_frames == 0U)) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    if (audio.state == AUDIO_CONNECTING) {
        audio.play_when_open = 1;
        return ERROR_CODE_SUCCESS;
    }
    if (audio.state == AUDIO_STREAMING || audio.state == AUDIO_STARTING) {
        return ERROR_CODE_SUCCESS;
    }
    if (audio.state != AUDIO_OPEN || !audio.stream_open || !audio.configured || !selected_link()) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    audio.state = AUDIO_STARTING;
    arm_timer(IM_BT_CONTROL_TIMEOUT_MS);
    status = a2dp_source_start_stream(audio.cid, audio.seid);
    if (status && audio.state == AUDIO_STARTING) {
        audio.state = AUDIO_OPEN;
        swtbt_stack_run_loop_remove_timer(&operation_timer);
    }
    return status;
}

uint8_t swtbt_stack_a2dp_pause_on_host(void)
{
    uint8_t status;
    if (audio.state == AUDIO_STARTING) {
        audio.pause_when_started = 1U;
        return ERROR_CODE_SUCCESS;
    }
    if (audio.state == AUDIO_CONNECTING) {
        audio.play_when_open = 0;
        return ERROR_CODE_SUCCESS;
    }
    if (audio.state == AUDIO_OPEN || audio.state == AUDIO_SUSPENDING) {
        return ERROR_CODE_SUCCESS;
    }
    if (audio.state != AUDIO_STREAMING || !selected_link()) {
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    audio.state = AUDIO_SUSPENDING;
    arm_timer(IM_BT_CONTROL_TIMEOUT_MS);
    status = a2dp_source_pause_stream(audio.cid, audio.seid);
    if (status && audio.state == AUDIO_SUSPENDING) {
        audio.state = AUDIO_STREAMING;
        swtbt_stack_run_loop_remove_timer(&operation_timer);
    }
    return status;
}

uint8_t swtbt_stack_a2dp_stop_on_host(void)
{
    audio.pause_when_started = 0U;
    if (audio.state == AUDIO_STARTING) {
        /* A stop queued behind START is completed after STARTED arrives. */
        audio.rewind = 1U;
        return ERROR_CODE_SUCCESS;
    }
    uint8_t status = swtbt_stack_a2dp_pause_on_host();
    if (status) {
        return status;
    }
    audio.rewind = 1;
    if (audio.state == AUDIO_OPEN || audio.state == AUDIO_CONNECTING) {
        swtbt_stack_a2dp_media_rewind();
        audio.rewind = 0;
        swtbt_stack_avrcp_set_playback_on_host(AVRCP_PLAYBACK_STATUS_STOPPED);
    }
    return status;
}

bool swtbt_stack_a2dp_active_on_host(void)
{
    return audio.state != AUDIO_IDLE;
}

void swtbt_stack_a2dp_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot)
{
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->initialized = audio.initialized;
    bd_addr_copy(snapshot->peer, audio.peer);
    snapshot->handle = audio.handle;
    snapshot->last_status = audio.last_status;
    if (audio.state == AUDIO_IDLE) {
        snapshot->phase = BTSTACK_DEMO_LINK_IDLE;
    } else if (audio.state == AUDIO_FAULT) {
        snapshot->phase = BTSTACK_DEMO_LINK_FAULT;
    } else if (audio.state == AUDIO_DISCONNECTING || audio.state == AUDIO_DRAINING) {
        snapshot->phase = BTSTACK_DEMO_LINK_CLOSING;
    } else if (audio.state != AUDIO_CONNECTING && audio.configured && audio.stream_open) {
        snapshot->phase = BTSTACK_DEMO_LINK_READY;
    } else {
        snapshot->phase = BTSTACK_DEMO_LINK_PENDING;
    }
}

void swtbt_stack_a2dp_disconnect_on_host(void)
{
    if (audio.state != AUDIO_DISCONNECTING) {
        disconnect_on_host();
    }
}

void swtbt_stack_a2dp_status_get(swtbt_a2dp_source_status_t *status_out)
{
    if (status_out == NULL) {
        return;
    }
    memset(status_out, 0, sizeof(*status_out));
    status_out->initialized = audio.initialized;
    status_out->connected = (audio.state != AUDIO_IDLE && audio.state != AUDIO_FAULT);
    status_out->streaming = (audio.state == AUDIO_STREAMING);
    status_out->idle = audio.state == AUDIO_OPEN;
    status_out->peer_valid = status_out->connected;
    if (status_out->peer_valid) {
        memcpy(status_out->peer, audio.peer, sizeof(status_out->peer));
    }
    status_out->sample_rate = audio.sample_rate;
    status_out->channels = audio.channels;
}

static uint8_t connect_on_host(const audio_request_t *request)
{
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint8_t status;
    if (!audio.initialized || !secure_link(peer, &handle)) {
        printf("[swtbt_stack_a2dp] requires paired/encrypted ACL; run swtbt_stack_classic pair "
               "<addr> and wait for security=2\n");
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    if (request->have_address && bd_addr_cmp(peer, request->address) != 0) {
        printf("[swtbt_stack_a2dp] address must match the connected Classic peer\n");
        return ERROR_CODE_INVALID_HCI_COMMAND_PARAMETERS;
    }
    if (audio.state != AUDIO_IDLE) {
        printf("[swtbt_stack_a2dp] connect rejected state=%s\n", state_name());
        return ERROR_CODE_COMMAND_DISALLOWED;
    }
    bd_addr_copy(audio.peer, peer);
    audio.handle = handle;
    audio.state = AUDIO_CONNECTING;
    audio.cid = 0;
    audio.last_status = 0;
    arm_timer(IM_BT_SETUP_TIMEOUT_MS);
    status = a2dp_source_establish_stream(audio.peer, &audio.cid);
    if (status && audio.state == AUDIO_CONNECTING) {
        become_idle(status);
    } else if (!status) {
        printf("[swtbt_stack_a2dp] opening SBC stream peer=%s cid=0x%04x\n",
               bd_addr_to_str(audio.peer), audio.cid);
    }
    return status;
}

uint8_t swtbt_stack_a2dp_connect_on_host(const bd_addr_t address)
{
    audio_request_t request;
    memset(&request, 0, sizeof(request));
    if (address) {
        bd_addr_copy(request.address, address);
        request.have_address = 1;
    }
    return connect_on_host(&request);
}

static uint8_t validate_configuration(const avdtp_stream_endpoint_t *endpoint, const uint8_t *event,
                                      uint16_t size)
{
    uint16_t rate;
    uint8_t mode;
    (void)endpoint;
    if (size < 18 || event[2] != A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION ||
        audio.state == AUDIO_IDLE || audio.state == AUDIO_DISCONNECTING ||
        audio.state == AUDIO_DRAINING || audio.state == AUDIO_FAULT || !selected_link()) {
        return AVDTP_ERROR_CODE_SEP_IN_USE;
    }
    if (a2dp_subevent_signaling_media_codec_sbc_configuration_get_a2dp_cid(event) != audio.cid ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_local_seid(event) != audio.seid) {
        return AVDTP_ERROR_CODE_SEP_IN_USE;
    }
    if (audio.state == AUDIO_STREAMING || audio.state == AUDIO_STARTING ||
        audio.state == AUDIO_SUSPENDING) {
        return AVDTP_ERROR_CODE_SEP_IN_USE;
    }
    rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(event);
    mode = a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(event);
    if ((rate != 44100 && rate != 48000) ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_media_type(event) !=
            AVDTP_AUDIO ||
        (mode != AVDTP_CHANNEL_MODE_STEREO && mode != AVDTP_CHANNEL_MODE_JOINT_STEREO) ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(event) != 2 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_block_length(event) != 16 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_subbands(event) != 8 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_allocation_method(event) !=
            AVDTP_SBC_ALLOCATION_METHOD_LOUDNESS ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_min_bitpool_value(event) < 2 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(event) > 53 ||
        a2dp_subevent_signaling_media_codec_sbc_configuration_get_min_bitpool_value(event) >
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(event)) {
        return AVDTP_ERROR_CODE_UNSUPPORTED_CONFIGURATION;
    }
    return 0;
}

static void profile_handler(uint8_t type, uint16_t channel, uint8_t *event, uint16_t size)
{
    uint16_t cid;
    uint8_t status;
    bd_addr_t peer, current;
    hci_con_handle_t handle;
    (void)channel;
    if (type != HCI_EVENT_PACKET || size < 5 || size < (uint16_t)event[1] + 2U ||
        event[0] != HCI_EVENT_A2DP_META) {
        return;
    }
    if (!audio.initialized) {
        return;
    }
    cid = little_endian_read_16(event, 3);
    if (event[2] == A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED) {
        if (size < 14) {
            return;
        }
        a2dp_subevent_signaling_connection_established_get_bd_addr(event, peer);
        status = a2dp_subevent_signaling_connection_established_get_status(event);
        if (audio.state == AUDIO_DRAINING) {
            if (!status) {
                (void)a2dp_source_disconnect(cid);
            }
            return;
        }
        if (audio.state == AUDIO_IDLE && !status && secure_link(current, &handle) &&
            bd_addr_cmp(peer, current) == 0) {
            bd_addr_copy(audio.peer, peer);
            audio.handle = handle;
            audio.cid = cid;
            audio.state = AUDIO_CONNECTING;
            arm_timer(IM_BT_SETUP_TIMEOUT_MS);
            printf("[swtbt_stack_a2dp] adopting selected-peer incoming signaling cid=0x%04x\n",
                   cid);
        }
        if (audio.state == AUDIO_IDLE || bd_addr_cmp(peer, audio.peer) != 0 ||
            (audio.cid && audio.cid != cid)) {
            if (!status) {
                (void)a2dp_source_disconnect(cid);
            }
            return;
        }
        audio.cid = cid;
        if (status) {
            profile_finished(status);
            return;
        }
        if (audio.state == AUDIO_DISCONNECTING || audio.state == AUDIO_FAULT || !selected_link()) {
            disconnect_on_host();
            return;
        }
        printf("[swtbt_stack_a2dp] signaling connected cid=0x%04x; discovering Sink endpoints\n",
               cid);
        return;
    }
    if (!audio.cid || cid != audio.cid || audio.state == AUDIO_IDLE) {
        return;
    }
    switch (event[2]) {
    case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION:
        if (size < 18 || validate_configuration(NULL, event, size)) {
            return;
        }
        audio.configured = swtbt_stack_a2dp_media_configure(event);
        if (!audio.configured) {
            disconnect_on_host();
            break;
        }
        audio.sample_rate =
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(event);
        audio.channels =
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(event);
        break;
    case A2DP_SUBEVENT_STREAM_ESTABLISHED:
        if (size < 14) {
            return;
        }
        status = a2dp_subevent_stream_established_get_status(event);
        if (status) {
            audio.last_status = status;
            disconnect_on_host();
            return;
        }
        if (a2dp_subevent_stream_established_get_local_seid(event) != audio.seid) {
            return;
        }
        if (audio.state == AUDIO_DISCONNECTING || audio.state == AUDIO_FAULT || !selected_link()) {
            disconnect_on_host();
            return;
        }
        if (!audio.configured) {
            disconnect_on_host();
            return;
        }
        audio.stream_open = 1;
        audio.state = AUDIO_OPEN;
        swtbt_stack_run_loop_remove_timer(&operation_timer);
        printf("[swtbt_stack_a2dp] stream open cid=0x%04x seid=%u; use swtbt_stack_a2dp play\n",
               cid, audio.seid);
        /* AVDTP's SDP query has completed before this point. */
        if (!swtbt_stack_avrcp_active_on_host()) {
            status = swtbt_stack_avrcp_connect_on_host(audio.peer);
            if (status) {
                printf("[swtbt_stack_a2dp] AVRCP optional connect status=0x%02x; retry "
                       "swtbt_stack_avrcp connect\n",
                       status);
            }
        }
        if (audio.play_when_open) {
            audio.play_when_open = 0;
            (void)swtbt_stack_a2dp_play_on_host();
        }
        break;
    case A2DP_SUBEVENT_STREAM_STARTED:
        if (size < 6 || event[5] != audio.seid || !audio.configured || !audio.stream_open) {
            return;
        }
        if (audio.state == AUDIO_DISCONNECTING || audio.state == AUDIO_FAULT || !selected_link()) {
            disconnect_on_host();
            return;
        }
        if (audio.state == AUDIO_STREAMING || audio.state == AUDIO_SUSPENDING) {
            return;
        }
        swtbt_stack_run_loop_remove_timer(&operation_timer);
#if BTSTACK_A2DP_SUPPRESS_PACKET_LOG
        hci_dump_enable_packet_log(false);
        audio.trace_muted = 1;
        printf("[swtbt_stack_a2dp] HCI packet hex trace muted during playback\n");
#endif
        if (!swtbt_stack_a2dp_media_start(cid, audio.seid)) {
            disconnect_on_host();
            return;
        }
        audio.state = AUDIO_STREAMING;
        if (audio.rewind) {
            (void)swtbt_stack_a2dp_stop_on_host();
            return;
        }
        if (audio.pause_when_started) {
            audio.pause_when_started = 0U;
            (void)swtbt_stack_a2dp_pause_on_host();
            return;
        }
        swtbt_stack_avrcp_set_playback_on_host(AVRCP_PLAYBACK_STATUS_PLAYING);
        printf("[swtbt_stack_a2dp] streaming file PCM cid=0x%04x\n", cid);
        break;
    case A2DP_SUBEVENT_STREAMING_CAN_SEND_MEDIA_PACKET_NOW:
        if (size >= 6 && event[5] == audio.seid &&
            (audio.state == AUDIO_STREAMING || audio.state == AUDIO_SUSPENDING)) {
            swtbt_stack_a2dp_media_can_send_now(cid, audio.seid);
        }
        break;
    case A2DP_SUBEVENT_STREAM_SUSPENDED:
        if (size < 6 || event[5] != audio.seid || !audio.stream_open ||
            audio.state == AUDIO_DISCONNECTING || audio.state == AUDIO_FAULT) {
            return;
        }
        swtbt_stack_run_loop_remove_timer(&operation_timer);
        swtbt_stack_a2dp_media_stop();
        restore_packet_trace();
        audio.state = AUDIO_OPEN;
        if (audio.rewind) {
            swtbt_stack_a2dp_media_rewind();
        }
        swtbt_stack_avrcp_set_playback_on_host(audio.rewind ? AVRCP_PLAYBACK_STATUS_STOPPED
                                                            : AVRCP_PLAYBACK_STATUS_PAUSED);
        audio.rewind = 0;
        audio.pause_when_started = 0U;
        printf("[swtbt_stack_a2dp] suspended; profile retained\n");
        break;
    case A2DP_SUBEVENT_STREAM_RELEASED:
        if (size < 6 || event[5] != audio.seid) {
            return;
        }
        swtbt_stack_a2dp_media_reset();
        restore_packet_trace();
        swtbt_stack_avrcp_set_playback_on_host(AVRCP_PLAYBACK_STATUS_STOPPED);
        audio.configured = audio.stream_open = 0;
        if (audio.state != AUDIO_DISCONNECTING && audio.state != AUDIO_FAULT) {
            disconnect_on_host();
        }
        break;
    case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
        profile_finished(audio.last_status);
        break;
    case A2DP_SUBEVENT_COMMAND_REJECTED:
        if (size < 8) {
            return;
        }
        printf("[swtbt_stack_a2dp] command rejected signal=0x%02x initiator=%u\n", event[7],
               event[6]);
        if (!event[6]) {
            return;
        }
        if ((event[7] == AVDTP_SI_START && audio.state == AUDIO_STARTING) ||
            (event[7] == AVDTP_SI_SUSPEND && audio.state == AUDIO_SUSPENDING)) {
            /* This upstream version resets its A2DP config process after
             * Reject and cannot reliably report the next START/SUSPEND.
             * Recreate the profile rather than pretending it is reusable. */
            audio.rewind = 0;
            audio.last_status = ERROR_CODE_COMMAND_DISALLOWED;
            disconnect_on_host();
        }
        break;
    default:
        break;
    }
}

static void hci_handler(uint8_t type, uint16_t channel, uint8_t *event, uint16_t size)
{
    (void)channel;
    if (type != HCI_EVENT_PACKET || size < 2 || size < (uint16_t)event[1] + 2U) {
        return;
    }
    if (event[0] == HCI_EVENT_DISCONNECTION_COMPLETE && size >= 6 &&
        hci_event_disconnection_complete_get_connection_handle(event) == audio.handle &&
        !event[2]) {
        become_idle(0);
        swtbt_stack_avrcp_reset_on_host();
    } else if (event[0] == BTSTACK_EVENT_STATE && size >= 3 && event[2] == HCI_STATE_OFF) {
        become_idle(0);
        swtbt_stack_avrcp_reset_on_host();
    } else if (event[0] == GAP_EVENT_SECURITY_LEVEL && size >= 6 && audio.state != AUDIO_IDLE &&
               gap_event_security_level_get_handle(event) == audio.handle &&
               (gap_event_security_level_get_status(event) ||
                gap_event_security_level_get_security_level(event) < LEVEL_2)) {
        audio.last_status = ERROR_CODE_AUTHENTICATION_FAILURE;
        disconnect_on_host();
    } else if ((event[0] == HCI_EVENT_HARDWARE_ERROR ||
                (event[0] == BTSTACK_EVENT_STATE && size >= 3 && event[2] != HCI_STATE_WORKING)) &&
               audio.state != AUDIO_IDLE) {
        swtbt_stack_run_loop_remove_timer(&operation_timer);
        swtbt_stack_a2dp_media_stop();
        restore_packet_trace();
        audio.state = AUDIO_FAULT;
        printf("[swtbt_stack_a2dp] Host unavailable; media stopped\n");
    }
}

static void handle_request(const void *data, uint16_t size)
{
    audio_request_t request;
    uint8_t status = 0;
    if (size != sizeof(request)) {
        return;
    }
    memcpy(&request, data, sizeof(request));
    switch (request.type) {
    case REQ_CONNECT:
        connect_on_host(&request);
        break;
    case REQ_DISCONNECT:
        disconnect_on_host();
        break;
    case REQ_PLAY:
        status = swtbt_stack_a2dp_play_on_host();
        break;
    case REQ_PAUSE:
        status = swtbt_stack_a2dp_pause_on_host();
        break;
    case REQ_STOP:
        status = swtbt_stack_a2dp_stop_on_host();
        break;
    case REQ_STATUS:
        printf("[swtbt_stack_a2dp] state=%s peer=%s handle=0x%04x cid=0x%04x seid=%u configured=%u "
               "open=%u last_status=0x%02x\n",
               state_name(), audio.cid ? bd_addr_to_str(audio.peer) : "none", audio.handle,
               audio.cid, audio.seid, audio.configured, audio.stream_open, audio.last_status);
        swtbt_stack_a2dp_media_status();
        break;
    default:
        return;
    }
    if (status) {
        printf("[swtbt_stack_a2dp] control rejected status=0x%02x state=%s\n", status,
               state_name());
    }
}

static int post(request_type_t type, const bd_addr_t address)
{
    audio_request_t request;
    memset(&request, 0, sizeof(request));
    request.type = type;
    if (address) {
        bd_addr_copy(request.address, address);
        request.have_address = 1;
    }
    return swtbt_stack_demo_dispatch_post_classic(handle_request, &request, sizeof(request));
}

int swtbt_stack_a2dp_connect(const bd_addr_t address)
{
    return post(REQ_CONNECT, address);
}

int swtbt_stack_a2dp_disconnect(void)
{
    return post(REQ_DISCONNECT, NULL);
}

int swtbt_stack_a2dp_play(void)
{
    return post(REQ_PLAY, NULL);
}

int swtbt_stack_a2dp_pause(void)
{
    return post(REQ_PAUSE, NULL);
}

int swtbt_stack_a2dp_stop(void)
{
    return post(REQ_STOP, NULL);
}

int swtbt_stack_a2dp_status(void)
{
    return post(REQ_STATUS, NULL);
}

error_code_t swtbt_stack_a2dp_init(void)
{
    avdtp_stream_endpoint_t *endpoint;
    uint8_t status;
    if (audio.initialized) {
        return IM_OK;
    }
    audio.handle = HCI_CON_HANDLE_INVALID;
    swtbt_stack_run_loop_set_timer_handler(&operation_timer, operation_timeout);
    swtbt_stack_a2dp_media_set_error_handler(media_error);
    a2dp_source_init();
    a2dp_source_register_packet_handler(profile_handler);
    a2dp_source_register_media_config_validator(validate_configuration);
    endpoint = a2dp_source_create_stream_endpoint(AVDTP_AUDIO, AVDTP_CODEC_SBC, sbc_capabilities,
                                                  sizeof(sbc_capabilities), sbc_configuration,
                                                  sizeof(sbc_configuration));
    if (!endpoint) {
        (void)swtbt_stack_a2dp_deinit_on_host();
        return IM_ERR_NO_MEMORY;
    }
    source_endpoint = endpoint;
    /* No other SEP is live; avoid the library ID counter's reserved 0x3f. */
    endpoint->sep.seid = 1U;
    avdtp_set_preferred_sampling_frequency(endpoint, 44100);
    audio.seid = avdtp_local_seid(endpoint);
    memset(source_record, 0, sizeof(source_record));
    uint32_t record_handle = sdp_create_service_record_handle();
    a2dp_source_create_sdp_record(source_record, record_handle, AVDTP_SOURCE_FEATURE_MASK_PLAYER,
                                  NULL, NULL);
    swtbt_stack_assert(de_get_len(source_record) <= sizeof(source_record));
    status = sdp_register_service(source_record);
    if (status) {
        (void)swtbt_stack_a2dp_deinit_on_host();
        return IM_ERR_NO_MEMORY;
    }
    source_record_handle = record_handle;
    hci_registration.callback = hci_handler;
    hci_add_event_handler(&hci_registration);
    source_handler_added = true;
    audio.initialized = 1;
    printf("[swtbt_stack_a2dp] SDP Source ready; SBC 44.1/48 kHz stereo; file PCM input\n");
    return IM_OK;
}

error_code_t swtbt_stack_a2dp_deinit_on_host(void)
{
    if (audio.state != AUDIO_IDLE || !sdp_client_ready()) {
        return IM_ERR_BUSY;
    }
    swtbt_stack_run_loop_remove_timer(&operation_timer);
    swtbt_stack_a2dp_media_reset();
    swtbt_stack_a2dp_media_set_error_handler(NULL);
    if (source_handler_added) {
        hci_remove_event_handler(&hci_registration);
        source_handler_added = false;
    }
    a2dp_source_register_packet_handler(NULL);
    a2dp_source_register_media_config_validator(NULL);
    avdtp_register_source_packet_handler(NULL);
    if (source_record_handle != 0U) {
        sdp_unregister_service(source_record_handle);
        source_record_handle = 0U;
    }
    if (source_endpoint != NULL) {
        avdtp_finalize_stream_endpoint(source_endpoint);
        source_endpoint = NULL;
    }
    memset(&audio, 0, sizeof(audio));
    return IM_OK;
}
