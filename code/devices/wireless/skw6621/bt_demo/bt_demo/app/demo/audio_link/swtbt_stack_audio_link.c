/* Copyright (C) 2026 SeekwaveTech */
#include <stdio.h>
#include <string.h>

#include "btstack.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "demo/common/swtbt_stack_demo_gap.h"
#include "demo/classic/swtbt_stack_classic.h"
#include "demo/a2dp_source/swtbt_stack_a2dp_source.h"
#include "demo/avrcp/swtbt_stack_avrcp.h"
#include "swtbt_stack_audio_link.h"

#define POLL_MS 100U
#define PAIR_TIMEOUT_MS 75000U
#define PROFILE_TIMEOUT_MS 45000U
#define PROFILE_CLOSE_GRACE_MS 2000U
#define CLEANUP_TIMEOUT_MS 45000U

typedef enum { SESSION_IDLE, SESSION_PAIRING, SESSION_A2DP, SESSION_AVRCP,
               SESSION_READY, SESSION_STOPPING, SESSION_FAULT } session_state_t;
typedef enum { REQUEST_CONNECT, REQUEST_DISCONNECT, REQUEST_STATUS } request_type_t;
typedef struct { request_type_t type; bd_addr_t peer; } audio_request_t;
typedef char audio_request_fits_queue[sizeof(audio_request_t) <= BTSTACK_DEMO_REQUEST_BYTES ? 1 : -1];

static struct {
    session_state_t state;
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint32_t deadline, profile_close_deadline;
    uint8_t initialized, last_status, avrcp_requested, acl_close_requested;
} session;
static swtbt_stack_timer_source_t progress_timer;

static const char *state_name(void)
{
    static const char *names[] = {"idle", "pairing", "a2dp", "avrcp", "ready", "stopping", "fault"};
    return names[session.state];
}
static const char *phase_name(swtbt_stack_demo_link_phase_t phase)
{
    static const char *names[] = {"idle", "pending", "ready", "closing", "fault"};
    return names[phase];
}
static bool expired(uint32_t deadline)
{
    return (int32_t)(swtbt_stack_run_loop_get_time_ms() - deadline) >= 0;
}
static void schedule(void)
{
    swtbt_stack_run_loop_remove_timer(&progress_timer);
    if (session.state == SESSION_IDLE) return;
    swtbt_stack_run_loop_set_timer(&progress_timer, POLL_MS);
    swtbt_stack_run_loop_add_timer(&progress_timer);
}
static void set_stage(session_state_t state, uint32_t timeout)
{
    session.state = state;
    session.deadline = swtbt_stack_run_loop_get_time_ms() + timeout;
    printf("[swtbt_stack_audio] state=%s peer=%s\n", state_name(), bd_addr_to_str(session.peer));
}
static bool selected(const swtbt_stack_demo_link_snapshot_t *link)
{
    return link->phase != BTSTACK_DEMO_LINK_IDLE && bd_addr_cmp(link->peer, session.peer) == 0 &&
           (session.handle == HCI_CON_HANDLE_INVALID || link->handle == session.handle);
}
static uint8_t failure_status(const swtbt_stack_demo_link_snapshot_t *link)
{
    return link->last_status ? link->last_status : ERROR_CODE_UNSPECIFIED_ERROR;
}
static void finish_idle(void)
{
    session.state = SESSION_IDLE;
    session.handle = HCI_CON_HANDLE_INVALID;
    swtbt_stack_run_loop_remove_timer(&progress_timer);
    printf("[swtbt_stack_audio] idle: complete disconnect/cleanup last_status=0x%02x\n", session.last_status);
}

static void start_cleanup(const char *reason, uint8_t status)
{
    swtbt_stack_demo_link_snapshot_t audio, remote;
    if (!session.last_status) session.last_status = status;
    set_stage(SESSION_STOPPING, CLEANUP_TIMEOUT_MS);
    session.profile_close_deadline = swtbt_stack_run_loop_get_time_ms() + PROFILE_CLOSE_GRACE_MS;
    session.acl_close_requested = 0;
    /* Latch the state before APIs which can synchronously emit release events.
     * Each close is issued once; callbacks and snapshots confirm completion. */
    swtbt_stack_avrcp_get_snapshot_on_host(&remote);
    swtbt_stack_a2dp_get_snapshot_on_host(&audio);
    if (selected(&remote)) swtbt_stack_avrcp_disconnect_on_host();
    if (selected(&audio)) swtbt_stack_a2dp_disconnect_on_host();
    printf("[swtbt_stack_audio] closing: %s status=0x%02x\n", reason, session.last_status);
    schedule();
}

static void begin_stop(const char *reason, uint8_t status)
{
    if (session.state != SESSION_STOPPING && session.state != SESSION_FAULT)
        start_cleanup(reason, status);
}

static void drive(void)
{
    swtbt_stack_demo_link_snapshot_t classic, audio, remote;
    uint8_t status;
    bool classic_ready, audio_ready, remote_ready;
    if (session.state == SESSION_IDLE) return;
    swtbt_stack_classic_get_snapshot_on_host(&classic);
    swtbt_stack_a2dp_get_snapshot_on_host(&audio);
    swtbt_stack_avrcp_get_snapshot_on_host(&remote);
    if (session.state == SESSION_STOPPING || session.state == SESSION_FAULT)
    {
        bool profiles_closed = audio.phase == BTSTACK_DEMO_LINK_IDLE && remote.phase == BTSTACK_DEMO_LINK_IDLE;
        if (classic.phase == BTSTACK_DEMO_LINK_IDLE && profiles_closed &&
            (sdp_client_ready() || hci_get_state() == HCI_STATE_OFF))
        {
            finish_idle();
            return;
        }
        if (!session.acl_close_requested && selected(&classic) &&
            ((profiles_closed && sdp_client_ready()) || expired(session.profile_close_deadline)))
        {
            session.acl_close_requested = 1;
            swtbt_stack_classic_disconnect_on_host();
        }
        if (session.state == SESSION_STOPPING && expired(session.deadline))
        {
            if (!session.last_status) session.last_status = ERROR_CODE_CONNECTION_TIMEOUT;
            session.state = SESSION_FAULT;
            printf("[swtbt_stack_audio] fault: cleanup unconfirmed; waiting for late completion or Host OFF\n");
        }
        schedule();
        return;
    }
    if (hci_get_state() != HCI_STATE_WORKING)
    {
        begin_stop("Host unavailable", ERROR_CODE_COMMAND_DISALLOWED);
        return;
    }
    classic_ready = selected(&classic) && classic.phase == BTSTACK_DEMO_LINK_READY && classic.security >= LEVEL_2;
    audio_ready = selected(&audio) && audio.phase == BTSTACK_DEMO_LINK_READY;
    remote_ready = selected(&remote) && remote.phase == BTSTACK_DEMO_LINK_READY;
    if (session.state == SESSION_PAIRING)
    {
        if (classic_ready)
        {
            session.handle = classic.handle;
            set_stage(SESSION_A2DP, PROFILE_TIMEOUT_MS);
            if (audio.phase == BTSTACK_DEMO_LINK_IDLE)
            {
                status = swtbt_stack_a2dp_connect_on_host(session.peer);
                if (status) { begin_stop("A2DP request rejected", status); return; }
            }
            else if (!selected(&audio)) { begin_stop("A2DP peer changed", ERROR_CODE_COMMAND_DISALLOWED); return; }
        }
        else if (!selected(&classic) || classic.phase == BTSTACK_DEMO_LINK_FAULT ||
                 classic.phase == BTSTACK_DEMO_LINK_CLOSING ||
                 (classic.phase == BTSTACK_DEMO_LINK_READY && classic.last_status))
        {
            begin_stop("Classic pairing failed", failure_status(&classic));
            return;
        }
    }
    else if (!classic_ready)
    {
        begin_stop("Classic link/security lost", failure_status(&classic));
        return;
    }
    else if (session.state == SESSION_A2DP)
    {
        if (audio_ready)
        {
            set_stage(SESSION_AVRCP, PROFILE_TIMEOUT_MS);
            /* The A2DP module may already have started AVRCP automatically. */
            session.avrcp_requested = remote.phase != BTSTACK_DEMO_LINK_IDLE;
        }
        else if (!selected(&audio) || audio.phase != BTSTACK_DEMO_LINK_PENDING)
        {
            begin_stop("A2DP connection failed", failure_status(&audio));
            return;
        }
    }
    else if (session.state == SESSION_AVRCP)
    {
        if (!audio_ready) { begin_stop("A2DP link lost", failure_status(&audio)); return; }
        if (remote_ready)
        {
            session.state = SESSION_READY;
            printf("[swtbt_stack_audio] ready peer=%s handle=0x%04x; play manually: swtbt_stack_a2dp play\n",
                   bd_addr_to_str(session.peer), session.handle);
        }
        else if (remote.phase == BTSTACK_DEMO_LINK_IDLE && !session.avrcp_requested)
        {
            if (sdp_client_ready())
            {
                session.avrcp_requested = 1;
                status = swtbt_stack_avrcp_connect_on_host(session.peer);
                if (status) { begin_stop("AVRCP request rejected", status); return; }
            }
        }
        else if (!selected(&remote) || remote.phase != BTSTACK_DEMO_LINK_PENDING)
        {
            begin_stop("AVRCP connection failed", failure_status(&remote));
            return;
        }
        else session.avrcp_requested = 1;
    }
    else if (session.state == SESSION_READY && (!audio_ready || !remote_ready))
    {
        begin_stop("profile disconnected", !audio_ready ? failure_status(&audio) : failure_status(&remote));
        return;
    }
    if (session.state != SESSION_READY && expired(session.deadline))
    {
        begin_stop("connection stage timeout", ERROR_CODE_CONNECTION_TIMEOUT);
        return;
    }
    schedule();
}

static void progress_timeout(swtbt_stack_timer_source_t *timer) { (void)timer; drive(); }

static void connect_on_host(const bd_addr_t peer)
{
    swtbt_stack_demo_link_snapshot_t classic, audio, remote;
    uint8_t status;
    if (session.state != SESSION_IDLE)
    {
        drive();
        if (session.state != SESSION_IDLE)
        {
            printf("[swtbt_stack_audio] %s: state=%s peer=%s\n",
                   bd_addr_cmp(peer, session.peer) == 0 && session.state < SESSION_STOPPING ? "already selected" : "busy",
                   state_name(), bd_addr_to_str(session.peer));
            return;
        }
    }
    swtbt_stack_classic_get_snapshot_on_host(&classic);
    swtbt_stack_a2dp_get_snapshot_on_host(&audio);
    swtbt_stack_avrcp_get_snapshot_on_host(&remote);
    if (!session.initialized || hci_get_state() != HCI_STATE_WORKING || !hci_classic_supported() ||
        !classic.initialized || !audio.initialized || !remote.initialized)
    { printf("[swtbt_stack_audio] Host/profiles not ready; run swtbt_stack_app_start and wait for WORKING\n"); return; }
    /* Adopt established modules for this peer, never another test's operation. */
    if ((classic.phase != BTSTACK_DEMO_LINK_IDLE && (classic.phase != BTSTACK_DEMO_LINK_READY || bd_addr_cmp(peer, classic.peer))) ||
        (classic.phase == BTSTACK_DEMO_LINK_IDLE && swtbt_stack_demo_gap_owner() != BTSTACK_DEMO_GAP_OWNER_NONE) ||
        (audio.phase != BTSTACK_DEMO_LINK_IDLE && (audio.phase != BTSTACK_DEMO_LINK_READY || bd_addr_cmp(peer, audio.peer) || audio.handle != classic.handle)) ||
        (remote.phase != BTSTACK_DEMO_LINK_IDLE && (remote.phase != BTSTACK_DEMO_LINK_READY || bd_addr_cmp(peer, remote.peer) || remote.handle != classic.handle)) ||
        !sdp_client_ready())
    { printf("[swtbt_stack_audio] busy: stop scans/other operations and finish cleanup before connecting\n"); return; }
    bd_addr_copy(session.peer, peer);
    session.handle = classic.phase == BTSTACK_DEMO_LINK_READY ? classic.handle : HCI_CON_HANDLE_INVALID;
    session.last_status = session.avrcp_requested = session.acl_close_requested = 0;
    set_stage(SESSION_PAIRING, PAIR_TIMEOUT_MS);
    if (classic.phase != BTSTACK_DEMO_LINK_READY || classic.security < LEVEL_2)
    {
        status = swtbt_stack_classic_pair_on_host(peer);
        if (status) { begin_stop("Classic request rejected", status); return; }
    }
    drive();
}

static void disconnect_on_host(void)
{
    swtbt_stack_demo_link_snapshot_t classic, audio, remote;
    if (session.state == SESSION_IDLE)
    {
        swtbt_stack_classic_get_snapshot_on_host(&classic);
        swtbt_stack_a2dp_get_snapshot_on_host(&audio);
        swtbt_stack_avrcp_get_snapshot_on_host(&remote);
        if (classic.phase == BTSTACK_DEMO_LINK_IDLE && audio.phase == BTSTACK_DEMO_LINK_IDLE && remote.phase == BTSTACK_DEMO_LINK_IDLE)
        { printf("[swtbt_stack_audio] already idle\n"); return; }
        if (classic.phase == BTSTACK_DEMO_LINK_IDLE) classic = audio.phase != BTSTACK_DEMO_LINK_IDLE ? audio : remote;
        bd_addr_copy(session.peer, classic.peer);
        session.handle = classic.handle;
        session.last_status = 0;
    }
    if (session.state == SESSION_FAULT) start_cleanup("disconnect retry", 0);
    else begin_stop("disconnect requested", 0);
    drive();
}

static void request_on_host(const void *data, uint16_t size)
{
    audio_request_t request;
    swtbt_stack_demo_link_snapshot_t classic, audio, remote;
    if (size != sizeof(request)) return;
    memcpy(&request, data, size);
    switch (request.type)
    {
        case REQUEST_CONNECT: connect_on_host(request.peer); break;
        case REQUEST_DISCONNECT: disconnect_on_host(); break;
        case REQUEST_STATUS:
            drive();
            swtbt_stack_classic_get_snapshot_on_host(&classic);
            swtbt_stack_a2dp_get_snapshot_on_host(&audio);
            swtbt_stack_avrcp_get_snapshot_on_host(&remote);
            printf("[swtbt_stack_audio] state=%s peer=%s classic=%s security=%u a2dp=%s avrcp=%s last_status=0x%02x\n",
                   state_name(), bd_addr_to_str(session.peer), phase_name(classic.phase), classic.security,
                   phase_name(audio.phase), phase_name(remote.phase), session.last_status);
            break;
        default: break;
    }
}
static int post(request_type_t type, const bd_addr_t peer)
{
    audio_request_t request;
    memset(&request, 0, sizeof(request));
    request.type = type;
    if (peer) bd_addr_copy(request.peer, peer);
    return swtbt_stack_demo_dispatch_post_classic(request_on_host, &request, sizeof(request));
}
int swtbt_stack_audio_connect(const bd_addr_t peer)
{
    static const bd_addr_t zero = {0}, broadcast = {255,255,255,255,255,255};
    if (!peer || !bd_addr_cmp(peer, zero) || !bd_addr_cmp(peer, broadcast)) return BTSTACK_DEMO_POST_INVALID;
    return post(REQUEST_CONNECT, peer);
}
int swtbt_stack_audio_pair(const bd_addr_t peer) { return swtbt_stack_audio_connect(peer); }
int swtbt_stack_audio_disconnect(void) { return post(REQUEST_DISCONNECT, NULL); }
int swtbt_stack_audio_status(void) { return post(REQUEST_STATUS, NULL); }
void swtbt_stack_audio_init(void)
{
    if (session.initialized) return;
    session.initialized = 1;
    session.handle = HCI_CON_HANDLE_INVALID;
    swtbt_stack_run_loop_set_timer_handler(&progress_timer, progress_timeout);
}
