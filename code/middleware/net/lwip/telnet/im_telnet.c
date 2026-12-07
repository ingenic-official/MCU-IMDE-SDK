/**
 * @file im_telnet.c
 * @brief Telnet server middleware over the lwIP raw TCP API.
 *
 * The whole server lives in this one translation unit: the telnet protocol
 * layer (RFC 854 / RFC 857 / RFC 858 option negotiation and the IAC state
 * machine), the per session TCP transport with its output ring, and the
 * middleware API declared in im_telnet.h. Nothing of it is left in the lwIP
 * application tree, so the service is owned and configured entirely by the
 * middleware.
 *
 * Layering:
 *  - im_telnet_session_emit() and the accept/close/poll paths are the only
 *    places where the consumer's im_telnet_session_ops_t is called;
 *  - the session table below serves both layers at once: the TCP callbacks use
 *    the pcb and protocol state, the middleware API uses handle, peer and the
 *    byte counters.
 *
 * Locking contract:
 *  - The TCP callbacks run in the tcpip thread with the core lock held, so every
 *    internal helper here assumes that lock.
 *  - The public entry points that can be called from a task or from a callback
 *    (im_telnet_write(), im_telnet_session_close(), im_telnet_session_count(),
 *    im_telnet_session_info(), im_telnet_session_kick()) take the core lock
 *    themselves. The recursive core lock of this port also makes them safe from
 *    inside a callback.
 */

#include "im_telnet.h"

#include <string.h>

#include "im_log.h"
#include "lwip/opt.h"

#if defined(CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART)
#include "im_net_common.h"
#endif

#if LWIP_TCP

#include "lwip/tcp.h"
#include "lwip/tcpip.h"
#include "lwip/sys.h"

/* ---------------------------------------------------------------- */
/* Protocol constants (RFC 854, RFC 857, RFC 858)                   */
/* ---------------------------------------------------------------- */

#define TELNET_CMD_SE     240   /* end of subnegotiation */
#define TELNET_CMD_NOP    241
#define TELNET_CMD_DM     242   /* data mark */
#define TELNET_CMD_BRK    243
#define TELNET_CMD_IP     244   /* interrupt process */
#define TELNET_CMD_AO     245
#define TELNET_CMD_AYT    246
#define TELNET_CMD_EC     247
#define TELNET_CMD_EL     248
#define TELNET_CMD_GA     249
#define TELNET_CMD_SB     250   /* subnegotiation begin */
#define TELNET_CMD_WILL   251
#define TELNET_CMD_WONT   252
#define TELNET_CMD_DO     253
#define TELNET_CMD_DONT   254
#define TELNET_CMD_IAC    255

#define TELNET_OPT_BINARY    0
#define TELNET_OPT_ECHO      1
#define TELNET_OPT_SGA       3
#define TELNET_OPT_LINEMODE 34

/** Option bit for the options this server negotiates itself. */
#define TELNET_OPT_BIT(opt) ((u8_t)(1U << (opt)))

#define TELNET_IAC_STATE_DATA    0
#define TELNET_IAC_STATE_IAC     1
#define TELNET_IAC_STATE_WILL    2
#define TELNET_IAC_STATE_WONT    3
#define TELNET_IAC_STATE_DO      4
#define TELNET_IAC_STATE_DONT    5
#define TELNET_IAC_STATE_SB      6
#define TELNET_IAC_STATE_SB_IAC  7

/** Payload bytes are handed to the consumer in chunks of this size. */
#define TELNET_RX_CHUNK_LEN      128

/** Session poll interval in lwIP coarse timer ticks (one tick is 500 ms). */
#define TELNET_POLL_INTERVAL_TICKS 2

#if (TELNET_RX_CHUNK_LEN < 1)
#error "TELNET_RX_CHUNK_LEN must be at least 1"
#endif

/* ---------------------------------------------------------------- */
/* Session state                                                    */
/* ---------------------------------------------------------------- */

typedef struct {
    struct tcp_pcb *pcb;
    void *handle;
    ip_addr_t peer;
    uint16_t peer_port;
    u8_t iac_state;
    u8_t will_mask;      /* options announced with WILL */
    u8_t do_mask;        /* peer options accepted with DO */
    u8_t echo_refused;   /* peer answered DONT ECHO */
    u32_t last_rx_ms;
    u32_t rx_bytes;
    u32_t tx_bytes;
    u32_t dropped_bytes;
    u16_t tx_head;
    u16_t tx_tail;
    u16_t tx_count;
    u8_t tx_buffer[TELNET_TX_BUFFER_LEN];
} im_telnet_session_t;

static const im_telnet_session_ops_t *s_telnet_ops;
static void *s_telnet_ops_arg;
static struct tcp_pcb *s_telnet_listen_pcb;
static im_telnet_session_t s_telnet_sessions[TELNET_MAX_SESSIONS];
static bool s_telnet_running;
static uint16_t s_telnet_port;

static err_t im_telnet_accept_cb(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t im_telnet_recv_cb(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err);
static err_t im_telnet_sent_cb(void *arg, struct tcp_pcb *pcb, u16_t len);
static void im_telnet_err_cb(void *arg, err_t err);
static err_t im_telnet_poll_cb(void *arg, struct tcp_pcb *pcb);

static const char *im_telnet_err_text(err_t err)
{
    switch (err) {
    case ERR_MEM:
        return "out of memory";
    case ERR_USE:
        return "port already in use";
    case ERR_ALREADY:
        return "already started";
    case ERR_VAL:
        return "invalid parameter";
    case ERR_ARG:
        return "invalid argument";
    case ERR_IF:
        return "network interface error";
    default:
        return "error";
    }
}

static error_code_t im_telnet_err_code(err_t err)
{
    switch (err) {
    case ERR_OK:
        return IM_OK;
    case ERR_MEM:
        return IM_ERR_NO_MEMORY;
    case ERR_USE:
        return IM_ERR_BUSY;
    case ERR_ALREADY:
        return IM_ERR_ALREADY_EXISTS;
    case ERR_VAL:
    case ERR_ARG:
        return IM_ERR_INVALID_PARAM;
    default:
        return IM_ERR_IO;
    }
}

static im_telnet_session_t *im_telnet_session_by_index(uint8_t index)
{
    im_telnet_session_t *session = &s_telnet_sessions[index];

    return (session->pcb != NULL) ? session : NULL;
}

static im_telnet_session_t *im_telnet_session_find(void *handle)
{
    size_t index;

    if (handle == NULL) {
        return NULL;
    }

    for (index = 0U; index < (size_t)TELNET_MAX_SESSIONS; index++) {
        if ((s_telnet_sessions[index].pcb != NULL) &&
            (s_telnet_sessions[index].handle == handle)) {
            return &s_telnet_sessions[index];
        }
    }

    return NULL;
}

static im_telnet_session_t *im_telnet_session_alloc(void *handle)
{
    size_t index;

    for (index = 0U; index < (size_t)TELNET_MAX_SESSIONS; index++) {
        im_telnet_session_t *session = &s_telnet_sessions[index];

        if (session->pcb == NULL) {
            (void)memset(session, 0, sizeof(*session));
            session->handle = handle;
            session->iac_state = TELNET_IAC_STATE_DATA;
            session->last_rx_ms = sys_now();
            return session;
        }
    }

    return NULL;
}

/* ---------------------------------------------------------------- */
/* Output buffer                                                    */
/* ---------------------------------------------------------------- */

/** Append one protocol/payload byte, dropping the oldest byte when full. */
static void im_telnet_session_tx_byte(im_telnet_session_t *session, u8_t byte)
{
    if (session->tx_count >= (u16_t)TELNET_TX_BUFFER_LEN) {
        session->tx_head++;
        if (session->tx_head >= (u16_t)TELNET_TX_BUFFER_LEN) {
            session->tx_head = 0U;
        }
        session->tx_count--;
        session->dropped_bytes++;
    }

    session->tx_buffer[session->tx_tail] = byte;
    session->tx_tail++;
    if (session->tx_tail >= (u16_t)TELNET_TX_BUFFER_LEN) {
        session->tx_tail = 0U;
    }
    session->tx_count++;
}

/** Push as much buffered output as the TCP send buffer accepts. */
static void im_telnet_session_tx_flush(im_telnet_session_t *session)
{
    if (session->pcb == NULL) {
        session->tx_head = 0U;
        session->tx_tail = 0U;
        session->tx_count = 0U;
        return;
    }

    while (session->tx_count > 0U) {
        u16_t contiguous = (u16_t)((u16_t)TELNET_TX_BUFFER_LEN - session->tx_head);
        u16_t space = tcp_sndbuf(session->pcb);
        err_t err;

        if (space == 0U) {
            break;
        }
        if (contiguous > session->tx_count) {
            contiguous = session->tx_count;
        }
        if (contiguous > space) {
            contiguous = space;
        }

        err = tcp_write(session->pcb, &session->tx_buffer[session->tx_head],
                        contiguous, TCP_WRITE_FLAG_COPY);
        if (err != ERR_OK) {
            break;
        }

        session->tx_head += contiguous;
        if (session->tx_head >= (u16_t)TELNET_TX_BUFFER_LEN) {
            session->tx_head = 0U;
        }
        session->tx_count -= contiguous;
    }

    (void)tcp_output(session->pcb);
}

/** Send one three byte option command (IAC <cmd> <opt>). */
static void im_telnet_session_tx_option(im_telnet_session_t *session,
                                        u8_t cmd,
                                        u8_t opt)
{
    im_telnet_session_tx_byte(session, (u8_t)TELNET_CMD_IAC);
    im_telnet_session_tx_byte(session, cmd);
    im_telnet_session_tx_byte(session, opt);
    im_telnet_session_tx_flush(session);
}

/* ---------------------------------------------------------------- */
/* Consumer callbacks                                               */
/* ---------------------------------------------------------------- */

/**
 * Hand one chunk of payload to the consumer.
 * @return 0 when the consumer wants the session closed.
 */
static u8_t im_telnet_session_emit(im_telnet_session_t *session,
                                   const u8_t *chunk,
                                   u16_t *chunk_len)
{
    u16_t len = *chunk_len;
    int ret;

    *chunk_len = 0U;
    if ((len == 0U) || (s_telnet_ops == NULL) || (s_telnet_ops->receive == NULL)) {
        return 1U;
    }

    session->rx_bytes += (u32_t)len;
    ret = s_telnet_ops->receive(session->handle, chunk, len);

    return (ret < 0) ? 0U : 1U;
}

static void im_telnet_session_notify_close(im_telnet_session_t *session)
{
    void *handle = session->handle;

    session->pcb = NULL;
    session->handle = NULL;
    session->iac_state = TELNET_IAC_STATE_DATA;
    session->will_mask = 0U;
    session->do_mask = 0U;
    session->echo_refused = 0U;
    session->tx_head = 0U;
    session->tx_tail = 0U;
    session->tx_count = 0U;
    session->dropped_bytes = 0U;
    session->rx_bytes = 0U;
    session->tx_bytes = 0U;

    if ((handle != NULL) && (s_telnet_ops != NULL) && (s_telnet_ops->close != NULL)) {
        s_telnet_ops->close(handle);
    }
}

/** Close the session and its pcb, then notify the consumer. */
static void im_telnet_session_close_internal(im_telnet_session_t *session)
{
    struct tcp_pcb *pcb = session->pcb;

    /* Clear the back pointer first: no callback may use this session again. */
    session->pcb = NULL;

    if (pcb != NULL) {
        tcp_arg(pcb, NULL);
        tcp_poll(pcb, NULL, 0);
        tcp_sent(pcb, NULL);
        tcp_recv(pcb, NULL);
        tcp_err(pcb, NULL);
        if (tcp_close(pcb) != ERR_OK) {
            /* Out of memory for the FIN: abort instead of leaking the pcb. */
            tcp_abort(pcb);
        }
    }

    im_telnet_session_notify_close(session);
}

/** A peer connected and became an active session. */
static void im_telnet_session_opened(im_telnet_session_t *session)
{
    /* RFC 854/857/858: the server echoes, suppresses go-ahead and does not use
       linemode, so the client sends line by line. */
    session->will_mask |= TELNET_OPT_BIT(TELNET_OPT_ECHO) | TELNET_OPT_BIT(TELNET_OPT_SGA);
    im_telnet_session_tx_option(session, (u8_t)TELNET_CMD_WILL, (u8_t)TELNET_OPT_ECHO);
    im_telnet_session_tx_option(session, (u8_t)TELNET_CMD_WILL, (u8_t)TELNET_OPT_SGA);
    im_telnet_session_tx_option(session, (u8_t)TELNET_CMD_WONT, (u8_t)TELNET_OPT_LINEMODE);
}

/* Hand the session to the TCP layer: from here on the pcb is the liveness
   marker of the session, because tcp_arg() points the callbacks at it. */
static void im_telnet_session_activate(im_telnet_session_t *session,
                                       struct tcp_pcb *pcb)
{
    session->pcb = pcb;

    tcp_arg(pcb, session);
    tcp_recv(pcb, im_telnet_recv_cb);
    tcp_sent(pcb, im_telnet_sent_cb);
    tcp_err(pcb, im_telnet_err_cb);
    tcp_poll(pcb, im_telnet_poll_cb, (u8_t)TELNET_POLL_INTERVAL_TICKS);
    tcp_nagle_disable(pcb);
}

/* ---------------------------------------------------------------- */
/* Input processing                                                 */
/* ---------------------------------------------------------------- */

/** Answer a WILL/WONT/DO/DONT request without creating negotiation loops. */
static void im_telnet_session_negotiate(im_telnet_session_t *session,
                                        u8_t cmd,
                                        u8_t opt)
{
    u8_t bit = (opt < 8U) ? TELNET_OPT_BIT(opt) : 0U;

    switch (cmd) {
    case TELNET_CMD_DO:
        /* The peer asks us to enable an option. We only ever offer ECHO and SGA. */
        if ((bit != 0U) && ((session->will_mask & bit) != 0U)) {
            /* Already announced: no answer, the peer's DO is the acknowledgement. */
            break;
        }
        im_telnet_session_tx_option(session, (u8_t)TELNET_CMD_WONT, opt);
        break;

    case TELNET_CMD_WILL:
        /* The peer announces an option. Only SGA is useful for a raw byte stream. */
        if ((opt == (u8_t)TELNET_OPT_SGA) &&
            ((session->do_mask & TELNET_OPT_BIT(TELNET_OPT_SGA)) == 0U)) {
            session->do_mask |= TELNET_OPT_BIT(TELNET_OPT_SGA);
            im_telnet_session_tx_option(session, (u8_t)TELNET_CMD_DO, opt);
        } else {
            im_telnet_session_tx_option(session, (u8_t)TELNET_CMD_DONT, opt);
        }
        break;

    case TELNET_CMD_DONT:
        /* Refusals are never answered, otherwise both sides ping pong forever. */
        if (opt == (u8_t)TELNET_OPT_ECHO) {
            /* The peer echoes locally, so the consumer may want to stop echoing. */
            session->echo_refused = 1U;
        } else if (opt == (u8_t)TELNET_OPT_SGA) {
            session->will_mask &= (u8_t)~TELNET_OPT_BIT(TELNET_OPT_SGA);
        }
        break;

    case TELNET_CMD_WONT:
        if (opt == (u8_t)TELNET_OPT_SGA) {
            session->do_mask &= (u8_t)~TELNET_OPT_BIT(TELNET_OPT_SGA);
        }
        break;

    default:
        break;
    }
}

/**
 * Feed one received byte through the IAC state machine.
 * Payload bytes are appended to the chunk buffer, which the caller flushes.
 * @return 0 when the session must be closed.
 */
static u8_t im_telnet_session_iac_byte(im_telnet_session_t *session,
                                       u8_t byte,
                                       u8_t *chunk,
                                       u16_t *chunk_len)
{
    switch (session->iac_state) {
    case TELNET_IAC_STATE_DATA:
        if (byte == (u8_t)TELNET_CMD_IAC) {
            session->iac_state = TELNET_IAC_STATE_IAC;
            break;
        }
        chunk[(*chunk_len)++] = byte;
        break;

    case TELNET_IAC_STATE_IAC:
        if (byte == (u8_t)TELNET_CMD_IAC) {
            /* Escaped 0xFF is payload. */
            session->iac_state = TELNET_IAC_STATE_DATA;
            chunk[(*chunk_len)++] = byte;
            break;
        }
        switch (byte) {
        case TELNET_CMD_WILL:
            session->iac_state = TELNET_IAC_STATE_WILL;
            break;
        case TELNET_CMD_WONT:
            session->iac_state = TELNET_IAC_STATE_WONT;
            break;
        case TELNET_CMD_DO:
            session->iac_state = TELNET_IAC_STATE_DO;
            break;
        case TELNET_CMD_DONT:
            session->iac_state = TELNET_IAC_STATE_DONT;
            break;
        case TELNET_CMD_SB:
            session->iac_state = TELNET_IAC_STATE_SB;
            break;
        case TELNET_CMD_IP:
            /* RFC 854 interrupt process: deliver it as the local Ctrl+C character
               so that the consumer can treat both the same way. */
            session->iac_state = TELNET_IAC_STATE_DATA;
            chunk[(*chunk_len)++] = 0x03U;
            break;
        default:
            /* NOP/DM/BRK/AO/AYT/EC/EL/GA/SE and unknown commands: ignore. */
            session->iac_state = TELNET_IAC_STATE_DATA;
            break;
        }
        break;

    case TELNET_IAC_STATE_WILL:
    case TELNET_IAC_STATE_WONT:
    case TELNET_IAC_STATE_DO:
    case TELNET_IAC_STATE_DONT: {
        u8_t cmd = (session->iac_state == TELNET_IAC_STATE_WILL) ? (u8_t)TELNET_CMD_WILL :
                   (session->iac_state == TELNET_IAC_STATE_WONT) ? (u8_t)TELNET_CMD_WONT :
                   (session->iac_state == TELNET_IAC_STATE_DO) ? (u8_t)TELNET_CMD_DO :
                                                                  (u8_t)TELNET_CMD_DONT;
        session->iac_state = TELNET_IAC_STATE_DATA;
        im_telnet_session_negotiate(session, cmd, byte);
        break;
    }

    case TELNET_IAC_STATE_SB:
        /* Subnegotiation payload is discarded (no option needing it is accepted). */
        if (byte == (u8_t)TELNET_CMD_IAC) {
            session->iac_state = TELNET_IAC_STATE_SB_IAC;
        }
        break;

    case TELNET_IAC_STATE_SB_IAC:
        if (byte == (u8_t)TELNET_CMD_SE) {
            session->iac_state = TELNET_IAC_STATE_DATA;
        } else if (byte != (u8_t)TELNET_CMD_IAC) {
            session->iac_state = TELNET_IAC_STATE_SB;
        }
        break;

    default:
        session->iac_state = TELNET_IAC_STATE_DATA;
        break;
    }

    return 1U;
}

/** Process a whole received pbuf chain. @return 0 to close the session. */
static u8_t im_telnet_session_input(im_telnet_session_t *session, struct pbuf *p)
{
    struct pbuf *q;
    u8_t chunk[TELNET_RX_CHUNK_LEN];
    u16_t chunk_len = 0U;
    u8_t keep = 1U;

    for (q = p; (q != NULL) && (keep != 0U); q = q->next) {
        const u8_t *data = (const u8_t *)q->payload;
        u16_t i;

        for (i = 0U; i < q->len; i++) {
            keep = im_telnet_session_iac_byte(session, data[i], chunk, &chunk_len);
            if (keep == 0U) {
                break;
            }
            if (chunk_len >= (u16_t)TELNET_RX_CHUNK_LEN) {
                keep = im_telnet_session_emit(session, chunk, &chunk_len);
                if (keep == 0U) {
                    break;
                }
            }
        }
    }

    if (keep != 0U) {
        keep = im_telnet_session_emit(session, chunk, &chunk_len);
    }

    return keep;
}

/* ---------------------------------------------------------------- */
/* TCP callbacks (tcpip thread, core lock held)                     */
/* ---------------------------------------------------------------- */

static err_t im_telnet_accept_cb(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    im_telnet_session_t *session;
    void *handle;
    size_t index;

    LWIP_UNUSED_ARG(arg);

    if ((err != ERR_OK) || (newpcb == NULL)) {
        /* Library error (for example a pcb could not be allocated). */
        return ERR_OK;
    }

    if ((!s_telnet_running) || (s_telnet_ops == NULL) || (s_telnet_ops->open == NULL)) {
        (void)tcp_close(newpcb);
        return ERR_OK;
    }

    handle = s_telnet_ops->open(s_telnet_ops_arg, &newpcb->remote_ip, newpcb->remote_port);
    if (handle == NULL) {
        /* The consumer rejected the connection. */
        IM_LOGW("telnet: peer rejected by the consumer");
        (void)tcp_close(newpcb);
        return ERR_OK;
    }

    session = im_telnet_session_alloc(handle);
    if (session == NULL) {
        /* Session table full: close with a clean FIN, no data is sent. */
        IM_LOGW("telnet: rejected peer, no session slot");
        if (s_telnet_ops->close != NULL) {
            s_telnet_ops->close(handle);
        }
        (void)tcp_close(newpcb);
        return ERR_OK;
    }

    session->peer_port = (uint16_t)newpcb->remote_port;
    session->peer = newpcb->remote_ip;

    im_telnet_session_activate(session, newpcb);
    im_telnet_session_opened(session);

    index = (size_t)(session - &s_telnet_sessions[0]);
    IM_LOGI("telnet: session %u opened", (unsigned)index);
    return ERR_OK;
}

static err_t im_telnet_recv_cb(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    im_telnet_session_t *session = (im_telnet_session_t *)arg;

    if (session == NULL) {
        if (p != NULL) {
            pbuf_free(p);
        }
        return ERR_OK;
    }

    if (err != ERR_OK) {
        if (p != NULL) {
            pbuf_free(p);
        }
        return err;
    }

    if (p == NULL) {
        /* Remote host closed the connection. */
        im_telnet_session_close_internal(session);
        return ERR_OK;
    }

    session->last_rx_ms = sys_now();
    tcp_recved(pcb, p->tot_len);

    if (im_telnet_session_input(session, p) == 0U) {
        pbuf_free(p);
        im_telnet_session_close_internal(session);
        return ERR_OK;
    }

    pbuf_free(p);
    return ERR_OK;
}

static err_t im_telnet_sent_cb(void *arg, struct tcp_pcb *pcb, u16_t len)
{
    im_telnet_session_t *session = (im_telnet_session_t *)arg;

    LWIP_UNUSED_ARG(pcb);
    LWIP_UNUSED_ARG(len);

    if (session == NULL) {
        return ERR_OK;
    }

    im_telnet_session_tx_flush(session);

    if ((s_telnet_ops != NULL) && (s_telnet_ops->poll != NULL)) {
        s_telnet_ops->poll(session->handle);
    }

    return ERR_OK;
}

static void im_telnet_err_cb(void *arg, err_t err)
{
    im_telnet_session_t *session = (im_telnet_session_t *)arg;

    LWIP_UNUSED_ARG(err);

    /* The pcb is already deallocated here: only release our own state. */
    if (session != NULL) {
        im_telnet_session_notify_close(session);
    }
}

static err_t im_telnet_poll_cb(void *arg, struct tcp_pcb *pcb)
{
    im_telnet_session_t *session = (im_telnet_session_t *)arg;

    LWIP_UNUSED_ARG(pcb);

    if (session == NULL) {
        return ERR_OK;
    }

#if TELNET_IDLE_TIMEOUT_MS > 0
    if ((u32_t)(sys_now() - session->last_rx_ms) >= (u32_t)TELNET_IDLE_TIMEOUT_MS) {
        IM_LOGI("telnet: session idle timeout");
        im_telnet_session_close_internal(session);
        return ERR_OK;
    }
#endif

    /* Safety net for output that could not be queued when it was written. */
    im_telnet_session_tx_flush(session);
    return ERR_OK;
}

/* ---------------------------------------------------------------- */
/* Middleware API                                                   */
/* ---------------------------------------------------------------- */

error_code_t im_telnet_init(const im_telnet_session_ops_t *ops, void *arg)
{
    if ((ops == NULL) || (ops->open == NULL) || (ops->close == NULL) ||
        (ops->receive == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (s_telnet_running) {
        /* Changing the consumer of a running server would split the sessions. */
        return IM_ERR_BUSY;
    }

    s_telnet_ops = ops;
    s_telnet_ops_arg = arg;

#if defined(CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART)
    /* The lwIP core may already be up (consumer registered late): start now. */
    if (im_net_lwip_is_initialized()) {
        im_telnet_core_ready();
    }
#endif

    return IM_OK;
}

error_code_t im_telnet_start(uint16_t port)
{
    struct tcp_pcb *pcb;
    struct tcp_pcb *lpcb;
    err_t err = ERR_OK;

    if (s_telnet_running) {
        return IM_OK;
    }

    if (s_telnet_ops == NULL) {
        IM_LOGE("telnet: im_telnet_init() was not called");
        return IM_ERR_NOT_READY;
    }

    LOCK_TCPIP_CORE();

    pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (pcb == NULL) {
        UNLOCK_TCPIP_CORE();
        IM_LOGE("telnet: cannot listen on port %u (out of pcb)",
                (unsigned)port);
        return IM_ERR_NO_MEMORY;
    }

    err = tcp_bind(pcb, IP_ANY_TYPE, port);
    if (err != ERR_OK) {
        /* tcp_close() frees a pcb that was never connected. */
        (void)tcp_close(pcb);
        UNLOCK_TCPIP_CORE();
        IM_LOGE("telnet: cannot bind port %u (%s)",
                (unsigned)port,
                im_telnet_err_text(err));
        return im_telnet_err_code(err);
    }

    lpcb = tcp_listen_with_backlog_and_err(pcb, TCP_DEFAULT_LISTEN_BACKLOG, &err);
    if (lpcb == NULL) {
        /* tcp_listen keeps the original pcb allocated when it fails. */
        (void)tcp_close(pcb);
        UNLOCK_TCPIP_CORE();
        IM_LOGE("telnet: cannot listen on port %u (%s)",
                (unsigned)port,
                im_telnet_err_text(err));
        return im_telnet_err_code(err);
    }

    (void)memset(s_telnet_sessions, 0, sizeof(s_telnet_sessions));

    tcp_arg(lpcb, NULL);
    tcp_accept(lpcb, im_telnet_accept_cb);

    s_telnet_listen_pcb = lpcb;
    s_telnet_running = true;
    s_telnet_port = port;
    UNLOCK_TCPIP_CORE();

    IM_LOGI("telnet: listening on port %u, %d clients maximum",
            (unsigned)port,
            (int)TELNET_MAX_SESSIONS);
    return IM_OK;
}

error_code_t im_telnet_stop(void)
{
    size_t index;

    if (!s_telnet_running) {
        return IM_OK;
    }

    LOCK_TCPIP_CORE();
    for (index = 0U; index < (size_t)TELNET_MAX_SESSIONS; index++) {
        if (s_telnet_sessions[index].pcb != NULL) {
            im_telnet_session_close_internal(&s_telnet_sessions[index]);
        }
    }

    if (s_telnet_listen_pcb != NULL) {
        (void)tcp_close(s_telnet_listen_pcb);
        s_telnet_listen_pcb = NULL;
    }

    s_telnet_running = false;
    s_telnet_port = 0U;
    UNLOCK_TCPIP_CORE();

    IM_LOGI("telnet: stopped");
    return IM_OK;
}

bool im_telnet_is_running(void)
{
    return s_telnet_running;
}

uint16_t im_telnet_port(void)
{
    return s_telnet_running ? s_telnet_port : 0U;
}

int im_telnet_write(void *handle, const void *data, size_t data_len)
{
    const u8_t *bytes = (const u8_t *)data;
    im_telnet_session_t *session;
    u16_t len;
    u16_t i;
    int result = -1;

    if ((data == NULL) || (data_len == 0U) || (data_len > 0xFFFFU)) {
        return -1;
    }

    len = (u16_t)data_len;

    LOCK_TCPIP_CORE();
    session = im_telnet_session_find(handle);
    if (session != NULL) {
        for (i = 0U; i < len; i++) {
            if (bytes[i] == (u8_t)TELNET_CMD_IAC) {
                /* RFC 854: 0xFF in the data stream is sent as IAC IAC. */
                im_telnet_session_tx_byte(session, (u8_t)TELNET_CMD_IAC);
            }
            im_telnet_session_tx_byte(session, bytes[i]);
        }
        im_telnet_session_tx_flush(session);
        session->tx_bytes += (u32_t)len;
        result = (int)len;
    }
    UNLOCK_TCPIP_CORE();

    return result;
}

void im_telnet_session_close(void *handle)
{
    im_telnet_session_t *session;

    LOCK_TCPIP_CORE();
    session = im_telnet_session_find(handle);
    if (session != NULL) {
        im_telnet_session_close_internal(session);
    }
    UNLOCK_TCPIP_CORE();
}

uint8_t im_telnet_session_count(void)
{
    uint8_t count = 0U;
    size_t index;

    LOCK_TCPIP_CORE();
    for (index = 0U; index < (size_t)TELNET_MAX_SESSIONS; index++) {
        if (s_telnet_sessions[index].pcb != NULL) {
            count++;
        }
    }
    UNLOCK_TCPIP_CORE();

    return count;
}

bool im_telnet_session_info(uint8_t index, im_telnet_session_info_t *info_out)
{
    const im_telnet_session_t *session;
    bool valid = false;

    if ((info_out == NULL) || (index >= (uint8_t)TELNET_MAX_SESSIONS)) {
        return false;
    }

    (void)memset(info_out, 0, sizeof(*info_out));

    LOCK_TCPIP_CORE();
    session = im_telnet_session_by_index(index);
    if (session != NULL) {
        info_out->peer = session->peer;
        info_out->peer_port = session->peer_port;
        info_out->rx_bytes = session->rx_bytes;
        info_out->tx_bytes = session->tx_bytes;
        info_out->tx_dropped = session->dropped_bytes;
        valid = true;
    }
    UNLOCK_TCPIP_CORE();

    return valid;
}

error_code_t im_telnet_session_kick(uint8_t index)
{
    error_code_t ret = IM_ERR_NOT_FOUND;

    if (index >= (uint8_t)TELNET_MAX_SESSIONS) {
        return IM_ERR_NOT_FOUND;
    }

    LOCK_TCPIP_CORE();
    if (im_telnet_session_by_index(index) != NULL) {
        IM_LOGI("telnet: closing session %u", (unsigned)index);
        im_telnet_session_close_internal(&s_telnet_sessions[index]);
        ret = IM_OK;
    }
    UNLOCK_TCPIP_CORE();

    return ret;
}

/* ---------------------------------------------------------------- */
/* Network driven autostart                                         */
/* ---------------------------------------------------------------- */

void im_telnet_core_ready(void)
{
#if defined(CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART)
    if (s_telnet_running) {
        return;
    }

    if (s_telnet_ops == NULL) {
        /* Built without a consumer: nothing to serve, so do not listen. */
        IM_LOGW("telnet: autostart skipped, no session consumer registered");
        return;
    }

    (void)im_telnet_start((uint16_t)TELNET_PORT);
#endif
}

#endif /* LWIP_TCP */
