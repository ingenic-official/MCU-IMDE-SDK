/**
 * @file im_shell_io_mux.c
 * @brief Shell IO multiplexer: console plus N byte-stream sessions.
 *
 * The multiplexer lets one shell instance serve several terminals at once (for
 * example the serial console and telnet sessions). It is the single shell IO
 * adapter; sessions are attached and detached at runtime by their transport.
 *
 * Output: write() forwards to the console and queues a copy for every open
 * session, so all terminals see the same session state (one shell, one line
 * being edited). Queued output is pushed to the transports from read_byte()
 * and from im_shell_io_mux_session_flush().
 *
 * Lock order (never inverted):
 *   shell output lock -> mux lock
 *   lwIP core lock    -> mux lock
 * The mux lock is therefore never held while calling a session write callback
 * or while taking the lwIP core lock: flush copies bytes out first.
 *
 * Queues are bounded and never block: 
 *   - input that does not fit is dropped (newest first) and counted;
 *   - output that does not fit drops the oldest unsent byte and is counted.
 *
 * Both queues are lib/ring_mem FIFOs; the drop policies above stay here because
 * im_ring_mem_write() refuses bytes it cannot store instead of overwriting, and
 * a refused byte is what has to be counted.
 */

#include "im_shell_internal.h"

#include <string.h>

#include "im_shell_io_mux.h"

#include "im_log.h"
#include "lib/im_ring_mem.h"
#include "os/os.h"

#define IM_SHELL_IO_MUX_SESSIONS      4U
#define IM_SHELL_IO_MUX_RX_RING       256U
#define IM_SHELL_IO_MUX_TX_RING       2048U
#define IM_SHELL_IO_MUX_FLUSH_CHUNK   128U
#define IM_SHELL_IO_MUX_FLUSH_PASSES  4U
/*
 * A command can write far more than one ring holds (the `help` text is about
 * 2.5 KB). Output is therefore not enqueued "fire and forget": when a session
 * ring runs full, im_shell_io_mux_write() drains it towards the transport and
 * retries, so a burst only loses bytes when this budget expires because the peer
 * really stopped reading.
 */
#define IM_SHELL_IO_MUX_TX_WAIT_MS    100U
#define IM_SHELL_IO_MUX_TX_STEP_MS    2U

/*
 * Output is queued towards the transport, input is queued towards the shell, so
 * each direction has its own ring. Both are plain im_ring_mem objects over a
 * private backing array: the ring stores a pointer to the array, not the array
 * itself, so the two members do not overlap.
 */
typedef struct {
    bool used;
    const im_shell_io_mux_session_ops_t *ops;
    uint32_t rx_bytes;
    uint32_t tx_bytes;
    uint32_t rx_dropped;
    uint32_t tx_dropped;
    uint8_t rx_ring_buffer[IM_SHELL_IO_MUX_RX_RING];
    uint8_t tx_ring_buffer[IM_SHELL_IO_MUX_TX_RING];
    struct ring_mem rx_ring;
    struct ring_mem tx_ring;
} im_shell_io_mux_session_t;

/*
 * The rings are configured from im_shell_io_mux_session_open(), because the
 * rings have to point at the array of the session they belong to.
 * DEFINE_RING_MEM() and a static initializer cannot express that: its expansion
 * is a declaration, and a declaration is not an expression inside an
 * initializer list, so a session slot starts out with zeroed (unusable) rings.
 */
static im_shell_io_mux_session_t s_mux_sessions[IM_SHELL_IO_MUX_SESSIONS];
static uint8_t s_mux_next;
static DEFINE_MUTEX(s_mux_lock);

static im_shell_io_mux_session_t *im_shell_io_mux_lookup(void *handle)
{
    im_shell_io_mux_session_t *session = (im_shell_io_mux_session_t *)handle;

    if ((session < &s_mux_sessions[0]) ||
        (session >= &s_mux_sessions[IM_SHELL_IO_MUX_SESSIONS]) ||
        (!session->used)) {
        return NULL;
    }

    return session;
}

static void im_shell_io_mux_session_drain(im_shell_io_mux_session_t *session)
{
    uint8_t chunk[IM_SHELL_IO_MUX_FLUSH_CHUNK];
    uint8_t pass;

    if (session == NULL) {
        return;
    }

    for (pass = 0U; pass < (uint8_t)IM_SHELL_IO_MUX_FLUSH_PASSES; pass++) {
        const im_shell_io_mux_session_ops_t *ops;
        size_t count;

        os_mutex_lock(&s_mux_lock);
        if ((!session->used) || (session->ops == NULL) ||
            (session->ops->write == NULL)) {
            os_mutex_unlock(&s_mux_lock);
            return;
        }

        count = im_ring_mem_read(&session->tx_ring, chunk, sizeof(chunk));
        ops = session->ops;
        os_mutex_unlock(&s_mux_lock);

        if (count == 0U) {
            return;
        }

        if (ops->write(session, chunk, count) < 0) {
            return;
        }
    }
}

static void im_shell_io_mux_flush_all(void)
{
    im_shell_io_mux_session_t *snapshot[IM_SHELL_IO_MUX_SESSIONS];
    uint8_t count = 0U;
    uint8_t index;

    os_mutex_lock(&s_mux_lock);
    for (index = 0U; index < (uint8_t)IM_SHELL_IO_MUX_SESSIONS; index++) {
        if (s_mux_sessions[index].used) {
            snapshot[count] = &s_mux_sessions[index];
            count++;
        }
    }
    os_mutex_unlock(&s_mux_lock);

    for (index = 0U; index < count; index++) {
        im_shell_io_mux_session_drain(snapshot[index]);
    }
}

static error_code_t im_shell_io_mux_read_byte(uint8_t *data_out, void *user_ctx)
{
    (void)user_ctx;

    if (data_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    im_shell_io_mux_flush_all();

#if defined(CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO)
    {
        const im_shell_io_t *console = im_shell_console_io_get();

        if ((console != NULL) && (console->read_byte != NULL)) {
            error_code_t ret = console->read_byte(data_out, console->user_ctx);

            if (ret == IM_OK) {
                return IM_OK;
            }
        }
    }
#endif

    os_mutex_lock(&s_mux_lock);
    {
        uint8_t offset;

        for (offset = 0U; offset < (uint8_t)IM_SHELL_IO_MUX_SESSIONS; offset++) {
            uint8_t index = (uint8_t)((s_mux_next + offset) % IM_SHELL_IO_MUX_SESSIONS);
            im_shell_io_mux_session_t *session = &s_mux_sessions[index];

            if (!session->used) {
                continue;
            }
            if (im_ring_mem_read(&session->rx_ring, data_out, 1U) != 1U) {
                continue;
            }

            s_mux_next = (uint8_t)((index + 1U) % IM_SHELL_IO_MUX_SESSIONS);

            os_mutex_unlock(&s_mux_lock);
            return IM_OK;
        }
    }
    os_mutex_unlock(&s_mux_lock);

    return IM_ERR_NOT_READY;
}

static error_code_t im_shell_io_mux_write(const uint8_t *data,
                                          size_t data_len,
                                          void *user_ctx)
{
    error_code_t ret = IM_OK;
    uint8_t index;

    (void)user_ctx;

    if ((data == NULL) && (data_len != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (data_len == 0U) {
        return IM_OK;
    }

#if defined(CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO)
    {
        const im_shell_io_t *console = im_shell_console_io_get();

        if ((console != NULL) && (console->write != NULL)) {
            ret = console->write(data, data_len, console->user_ctx);
        }
    }
#endif

    for (index = 0U; index < (uint8_t)IM_SHELL_IO_MUX_SESSIONS; index++) {
        im_shell_io_mux_session_t *session = &s_mux_sessions[index];
        uint32_t waited = 0U;
        size_t offset = 0U;
        bool used;

        os_mutex_lock(&s_mux_lock);
        used = session->used;
        if (used) {
            session->tx_bytes += (uint32_t)data_len;
        }
        os_mutex_unlock(&s_mux_lock);

        if (!used) {
            continue;
        }

        while (offset < data_len) {
            size_t count;
            size_t written;

            os_mutex_lock(&s_mux_lock);
            count = data_len - offset;
            written = im_ring_mem_write(&session->tx_ring, &data[offset], count);
            os_mutex_unlock(&s_mux_lock);

            offset += written;

            if (offset >= data_len) {
                break;
            }

            if (waited < (uint32_t)IM_SHELL_IO_MUX_TX_WAIT_MS) {
                im_shell_io_mux_session_drain(session);
                os_msleep(IM_SHELL_IO_MUX_TX_STEP_MS);
                waited += (uint32_t)IM_SHELL_IO_MUX_TX_STEP_MS;
                continue;
            }

            os_mutex_lock(&s_mux_lock);
            if (im_ring_mem_read(&session->tx_ring, NULL, 1U) == 1U) {
                session->tx_dropped++;
                if (session->tx_dropped == 1U) {
                    IM_LOGW("shell: session %u output dropped, the peer is not reading",
                            (unsigned)index);
                }
            }
            os_mutex_unlock(&s_mux_lock);
        }
    }

    return ret;
}

static const im_shell_io_t s_mux_io = {
    .read_byte = im_shell_io_mux_read_byte,
    .write = im_shell_io_mux_write,
    .user_ctx = NULL,
};

const im_shell_io_t *im_shell_io_mux_get(void)
{
    return &s_mux_io;
}

uint32_t im_shell_io_mux_session_max_get(void)
{
    return (uint32_t)IM_SHELL_IO_MUX_SESSIONS;
}

void *im_shell_io_mux_session_open(const im_shell_io_mux_session_ops_t *ops)
{
    im_shell_io_mux_session_t *session = NULL;
    uint8_t index;

    if ((ops == NULL) || (ops->write == NULL)) {
        return NULL;
    }

    os_mutex_lock(&s_mux_lock);
    for (index = 0U; index < (uint8_t)IM_SHELL_IO_MUX_SESSIONS; index++) {
        if (!s_mux_sessions[index].used) {
            session = &s_mux_sessions[index];
            (void)memset(session, 0, sizeof(*session));
            /* Point both rings at this slot's own buffers. Zeroing the slot
               above leaves the rings unusable (no storage), so the two calls
               are what makes the session writable and readable. */
            (void)im_ring_mem_init(&session->rx_ring, session->rx_ring_buffer,
                                   sizeof(session->rx_ring_buffer));
            (void)im_ring_mem_init(&session->tx_ring, session->tx_ring_buffer,
                                   sizeof(session->tx_ring_buffer));
            session->used = true;
            session->ops = ops;
            break;
        }
    }
    os_mutex_unlock(&s_mux_lock);

    return session;
}

void im_shell_io_mux_session_close(void *handle)
{
    os_mutex_lock(&s_mux_lock);
    {
        im_shell_io_mux_session_t *session = im_shell_io_mux_lookup(handle);

        if (session != NULL) {
            (void)memset(session, 0, sizeof(*session));
        }
    }
    os_mutex_unlock(&s_mux_lock);
}

error_code_t im_shell_io_mux_session_rx(void *handle, const void *data, size_t data_len)
{
    const uint8_t *bytes = (const uint8_t *)data;
    im_shell_io_mux_session_t *session;

    if ((data == NULL) || (data_len == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&s_mux_lock);
    session = im_shell_io_mux_lookup(handle);
    if (session == NULL) {
        os_mutex_unlock(&s_mux_lock);
        return IM_ERR_NOT_FOUND;
    }

    session->rx_bytes += (uint32_t)data_len;
    session->rx_dropped += (uint32_t)(data_len -
                                      im_ring_mem_write(&session->rx_ring, bytes,
                                                        data_len));
    os_mutex_unlock(&s_mux_lock);

    return IM_OK;
}

void im_shell_io_mux_session_flush(void *handle)
{
    im_shell_io_mux_session_t *session;

    os_mutex_lock(&s_mux_lock);
    session = im_shell_io_mux_lookup(handle);
    os_mutex_unlock(&s_mux_lock);

    im_shell_io_mux_session_drain(session);
}

uint32_t im_shell_io_mux_session_count_get(void)
{
    uint32_t count = 0U;
    uint8_t index;

    os_mutex_lock(&s_mux_lock);
    for (index = 0U; index < (uint8_t)IM_SHELL_IO_MUX_SESSIONS; index++) {
        if (s_mux_sessions[index].used) {
            count++;
        }
    }
    os_mutex_unlock(&s_mux_lock);

    return count;
}

bool im_shell_io_mux_session_stats_get(void *handle,
                                       im_shell_io_mux_session_stats_t *stats_out)
{
    im_shell_io_mux_session_t *session;

    if (stats_out == NULL) {
        return false;
    }

    os_mutex_lock(&s_mux_lock);
    session = im_shell_io_mux_lookup(handle);
    if (session != NULL) {
        stats_out->rx_bytes = session->rx_bytes;
        stats_out->tx_bytes = session->tx_bytes;
        stats_out->rx_dropped = session->rx_dropped;
        stats_out->tx_dropped = session->tx_dropped;
    }
    os_mutex_unlock(&s_mux_lock);

    return (session != NULL);
}
