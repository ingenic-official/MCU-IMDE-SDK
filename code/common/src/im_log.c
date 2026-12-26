/**
 * @file im_log.c
 * @brief Logging core: prefix formatting, the formatted queue and the sink
 *        dispatch.
 *
 * The destination of every line is fixed at build time by the independent
 * SDK_LOG_OUTPUT_SERIAL and SDK_LOG_OUTPUT_STORAGE options. The serial sink
 * goes out through im_log_port_output(); the storage sink - selected by
 * SDK_LOG_STORAGE_BACKEND - is the text file over DFS or the raw partition
 * ring, both at the bottom of this file.
 *
 * Logging is meant for task or super-loop context: IM_LOG*() is not interrupt
 * safe and must not be called from interrupt context, see im_log.h.
 */

#include "im_log.h"

#include <stdio.h>
#include <string.h>

#include "im_config.h"

#if defined(CONFIG_DRIVER_CONSOLE)
#include "driver_console.h"
#endif

#if defined(CONFIG_OS)
#include "os/os.h"
#endif

/*
 * When defined, redirected printf includes only a timestamp prefix.
 * When undefined (default), redirected printf outputs only the message body.
 */
//#define IM_LOG_PRINTF_INCLUDE_PREFIX

/* SDK_LOG_STORAGE_BACKEND selects the storage sink implementation; the sink
 * bodies are further down in this file. */
#if !defined(CONFIG_SDK_LOG_OUTPUT_STORAGE)
#define IM_LOG_STORAGE_FILE_ENABLED 0
#define IM_LOG_STORAGE_RAW_ENABLED  0
#elif defined(CONFIG_SDK_LOG_STORAGE_BACKEND_RAW)
#define IM_LOG_STORAGE_FILE_ENABLED 0
#define IM_LOG_STORAGE_RAW_ENABLED  1
#else
#define IM_LOG_STORAGE_FILE_ENABLED 1
#define IM_LOG_STORAGE_RAW_ENABLED  0
#endif

#if defined(CONFIG_SDK_LOG_OUTPUT_SERIAL) && \
    defined(CONFIG_SDK_LOG_OUTPUT_STORAGE)
#define IM_LOG_DUAL_SELECTED 1
#else
#define IM_LOG_DUAL_SELECTED 0
#endif

#if IM_LOG_STORAGE_FILE_ENABLED
/* Append one line to the log file; creates the parent directories first. */
static error_code_t im_log_fs_sink_write(const char *data, size_t data_len);

/* Push what the sink buffered (fsync) out to the medium. */
static error_code_t im_log_fs_sink_flush(void);

/* Drop the open handle so the next write resolves the path again. */
static void im_log_fs_close(void);

/* Set once file_system_init() has made the DFS mount table usable. */
static bool s_storage_fs_notified;
#endif

#if IM_LOG_STORAGE_RAW_ENABLED
/* Append one line to the raw ring. */
static error_code_t im_log_raw_sink_write(const char *data, size_t data_len);

/* Push the pending batch out to the medium. */
static error_code_t im_log_raw_sink_flush(void);

/* Re-open the not-ready state after the board reports the medium is up. */
static void im_log_raw_notify_ready(void);
#endif

#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
static bool s_storage_ready_pending;
#endif


typedef struct {
    char *data;
    size_t capacity;
    size_t length;
    bool truncated;
} im_log_buffer_t;

typedef struct {
    char data[IM_LOG_LINE_BUFFER_SIZE];
    uint16_t length;
    uint8_t state;
    uint8_t serial_error;
    uint8_t storage_error;
} im_log_queue_entry_t;

/* Per-path completion flags of a queued line. A line is consumed only when
 * both selected paths reached a final state. */
#define IM_LOG_ENTRY_SERIAL_DONE       0x01U
#define IM_LOG_ENTRY_SERIAL_FAILED     0x02U
#define IM_LOG_ENTRY_STORAGE_DONE      0x04U
#define IM_LOG_ENTRY_STORAGE_FAILED    0x08U

#define IM_LOG_ENTRY_SERIAL_FINAL \
    (IM_LOG_ENTRY_SERIAL_DONE | IM_LOG_ENTRY_SERIAL_FAILED)
#define IM_LOG_ENTRY_STORAGE_FINAL \
    (IM_LOG_ENTRY_STORAGE_DONE | IM_LOG_ENTRY_STORAGE_FAILED)

typedef enum {
    IM_LOG_QUEUE_PUSH_OK = 0,
    IM_LOG_QUEUE_PUSH_FULL,
    IM_LOG_QUEUE_PUSH_INVALID,
} im_log_queue_push_result_t;

typedef struct {
    im_log_backend_t backend;
    im_log_level_t runtime_level;
    bool is_enabled;
    bool is_draining;
    uint32_t queue_head;
    uint32_t queue_tail;
    uint32_t queue_count;
    uint32_t dropped_count;
    bool queue_full_reported;
    uint8_t reported_serial_error;
    uint8_t reported_storage_error;
    im_log_queue_entry_t queue[IM_LOG_QUEUE_DEPTH];
} im_log_state_t;

typedef struct {
    im_log_backend_t backend;
    im_log_level_t level;
} im_log_snapshot_t;

#if defined(CONFIG_OS)
static DEFINE_MUTEX(s_im_log_state_mutex);
#endif

uint64_t im_log_port_get_timestamp_us(void *user_ctx) __attribute__((weak));
error_code_t im_log_port_output(const char *data,
                                size_t data_len,
                                void *user_ctx) __attribute__((weak));
bool im_log_port_can_drain(void) __attribute__((weak));
void im_log_port_lock(void *user_ctx) __attribute__((weak));
void im_log_port_unlock(void *user_ctx) __attribute__((weak));

static error_code_t im_log_output_write(const char *data,
                                        size_t data_len,
                                        void *user_ctx);

static uint64_t im_log_default_get_timestamp(void *user_ctx);
static error_code_t im_log_default_output(const char *data,
                                          size_t data_len,
                                          void *user_ctx);
static void im_log_default_lock(void *user_ctx);
static void im_log_default_unlock(void *user_ctx);
static void im_log_state_lock(void);
static void im_log_state_unlock(void);
static void im_log_set_backend_defaults(im_log_backend_t *backend);
static void im_log_reset_backend_locked(void);
static bool im_log_capture_snapshot(im_log_level_t level,
                                    im_log_snapshot_t *snapshot);
static bool im_log_capture_output_backend(im_log_backend_t *backend);
static im_log_level_t im_log_normalize_level(im_log_level_t level);
static im_log_level_t im_log_clamp_runtime_level(im_log_level_t level);
static void im_log_buffer_init(im_log_buffer_t *buffer,
                               char *storage,
                               size_t storage_size);
static void im_log_buffer_append_bytes(im_log_buffer_t *buffer,
                                       const char *data,
                                       size_t data_len);
static void im_log_buffer_append_cstring(im_log_buffer_t *buffer,
                                         const char *string);
static void im_log_buffer_append_vformat(im_log_buffer_t *buffer,
                                         const char *format,
                                         va_list args);
static void im_log_buffer_append_format(im_log_buffer_t *buffer,
                                        const char *format,
                                        ...) IM_LOG_PRINTF_ATTRIBUTE(2, 3);
static void im_log_buffer_force_suffix(im_log_buffer_t *buffer,
                                       const char *suffix);
static void im_log_buffer_finalize(im_log_buffer_t *buffer);
static void im_log_buffer_append_timestamp(im_log_buffer_t *buffer,
                                           uint64_t timestamp_us);
static void im_log_format_prefix(im_log_buffer_t *buffer,
                                 im_log_level_t level,
                                 const char *file,
                                 uint32_t line,
                                 const char *function,
                                 uint64_t timestamp_us);
static im_log_queue_push_result_t im_log_queue_push(const char *data,
                                                    size_t data_len);
static bool im_log_queue_peek(uint32_t offset_from_head,
                              uint32_t *index_out,
                              im_log_queue_entry_t *entry);
#if IM_LOG_DUAL_SELECTED
static bool im_log_queue_serial_pending(uint32_t start_offset,
                                        im_log_queue_entry_t *entry_out,
                                        uint32_t *index_out,
                                        uint32_t *next_offset);
static void im_log_queue_finish(uint32_t index, bool serial,
                                error_code_t ret);
static uint32_t im_log_queue_count(void);
#endif
static void im_log_queue_discard_front(void);
static void im_log_add_dropped_count_locked(uint32_t count);
static void im_log_increment_dropped_count(void);
static error_code_t im_log_output_entry(const im_log_backend_t *backend,
                                        const char *data, size_t data_len);
#if IM_LOG_DUAL_SELECTED
static error_code_t im_log_serial_write(const char *data, size_t data_len,
                                        void *user_ctx);
static error_code_t im_log_storage_write(const char *data, size_t data_len);
static error_code_t im_log_serial_write_locked(
    const im_log_backend_t *backend, const char *data, size_t data_len);
static error_code_t im_log_storage_write_locked(
    const im_log_backend_t *backend, const char *data, size_t data_len);
static bool im_log_error_is_retryable(error_code_t ret);
static bool im_log_drain_dual(const im_log_backend_t *backend);
#endif
#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
static error_code_t im_log_storage_flush_locked(
    const im_log_backend_t *backend);
static void im_log_storage_apply_ready_locked(void);
#endif
static void im_log_handle_queue_full(const char *data, size_t data_len,
                                     const im_log_backend_t *backend);
static bool im_log_begin_drain(void);
static bool im_log_finish_drain(void);
static void im_log_abort_drain(void);
static void im_log_drain_pending(void);

static im_log_state_t s_sdk_log_state = {
    .backend = {
        .output = im_log_default_output,
        .get_timestamp = im_log_default_get_timestamp,
        .lock = im_log_default_lock,
        .unlock = im_log_default_unlock,
        .user_ctx = NULL,
    },
    .runtime_level = (im_log_level_t)IM_LOG_COMPILETIME_LEVEL,
    .is_enabled = true,
};

error_code_t im_log_set_backend(const im_log_backend_t *backend)
{
    if ((backend == NULL) || (backend->output == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    im_log_state_lock();

    s_sdk_log_state.backend = *backend;
    im_log_set_backend_defaults(&s_sdk_log_state.backend);

    im_log_state_unlock();

    return IM_OK;
}

void im_log_reset_backend(void)
{
    im_log_state_lock();

    im_log_reset_backend_locked();

    im_log_state_unlock();
}

void im_log_set_level(im_log_level_t level)
{
    im_log_state_lock();

    s_sdk_log_state.runtime_level = im_log_clamp_runtime_level(level);

    im_log_state_unlock();
}

im_log_level_t im_log_get_level(void)
{
    im_log_level_t level;

    im_log_state_lock();

    level = s_sdk_log_state.runtime_level;

    im_log_state_unlock();

    return level;
}

void im_log_set_enabled(bool is_enabled)
{
    im_log_state_lock();

    s_sdk_log_state.is_enabled = is_enabled;

    im_log_state_unlock();
}

bool im_log_is_enabled(void)
{
    bool is_enabled;

    im_log_state_lock();

    is_enabled = s_sdk_log_state.is_enabled;

    im_log_state_unlock();

    return is_enabled;
}

uint32_t im_log_get_dropped_count(void)
{
    uint32_t dropped_count;

    im_log_state_lock();

    dropped_count = s_sdk_log_state.dropped_count;

    im_log_state_unlock();

    return dropped_count;
}

bool im_log_should_output(im_log_level_t level)
{
    im_log_level_t normalized_level;
    bool should_output;

    normalized_level = im_log_normalize_level(level);
    if ((normalized_level != IM_LOG_LEVEL_RAW) &&
        ((uint32_t)normalized_level > (uint32_t)IM_LOG_COMPILETIME_LEVEL)) {
        return false;
    }

    im_log_state_lock();

    should_output = s_sdk_log_state.is_enabled &&
                    (s_sdk_log_state.backend.output != NULL) &&
                    ((normalized_level == IM_LOG_LEVEL_RAW) ||
                     ((uint32_t)normalized_level <=
                      (uint32_t)s_sdk_log_state.runtime_level));

    im_log_state_unlock();

    return should_output;
}

static void im_log_handle_queue_full(const char *data, size_t data_len,
                                     const im_log_backend_t *backend)
{
#if IM_LOG_DUAL_SELECTED
    static const char report[] =
        "im_log: storage queue full; the line was sent to the console only\r\n";
    bool report_needed = false;
    error_code_t ret;

    if ((backend == NULL) || (backend->output != im_log_default_output) ||
        (data == NULL) || !im_log_port_can_drain()) {
        return;
    }

    /* Keep console order intact: if an older line is still waiting for the
     * console, this line must not jump ahead of it. */
    if (im_log_queue_serial_pending(0U, NULL, NULL, NULL)) {
        return;
    }

    ret = im_log_serial_write_locked(backend, data, data_len);
    if (ret != IM_OK) {
        return;
    }

    im_log_state_lock();
    if (!s_sdk_log_state.queue_full_reported) {
        s_sdk_log_state.queue_full_reported = true;
        report_needed = true;
    }
    im_log_state_unlock();
    if (!report_needed) {
        return;
    }

    (void)im_log_serial_write_locked(backend, report, sizeof(report) - 1U);
#else
    (void)data;
    (void)data_len;
    (void)backend;
#endif
}

void im_log_write(im_log_level_t level,
                  const char *file,
                  uint32_t line,
                  const char *function,
                  const char *format,
                  ...)
{
    va_list args;

    va_start(args, format);
    im_log_vwrite(level, file, line, function, format, args);
    va_end(args);
}

void im_log_vwrite(im_log_level_t level,
                   const char *file,
                   uint32_t line,
                   const char *function,
                   const char *format,
                   va_list args)
{
    char line_buffer[IM_LOG_LINE_BUFFER_SIZE];
    im_log_buffer_t buffer;
    im_log_snapshot_t snapshot;
    im_log_queue_push_result_t push_result;
    uint64_t timestamp_us;

    if (format == NULL) {
        return;
    }

    if (!im_log_capture_snapshot(level, &snapshot)) {
        return;
    }

    timestamp_us = 0U;
    if (snapshot.backend.get_timestamp != NULL) {
        timestamp_us = snapshot.backend.get_timestamp(snapshot.backend.user_ctx);
    }

    im_log_buffer_init(&buffer, line_buffer, sizeof(line_buffer));
    im_log_format_prefix(&buffer,
                         snapshot.level,
                         file,
                         line,
                         function,
                         timestamp_us);
    im_log_buffer_append_vformat(&buffer, format, args);
    im_log_buffer_finalize(&buffer);

    if (buffer.length == 0U) {
        return;
    }

    push_result = im_log_queue_push(line_buffer, buffer.length);
    if (push_result == IM_LOG_QUEUE_PUSH_FULL) {
        im_log_drain_pending();
        push_result = im_log_queue_push(line_buffer, buffer.length);
    }

    if (push_result != IM_LOG_QUEUE_PUSH_OK) {
        if (push_result == IM_LOG_QUEUE_PUSH_FULL) {
            im_log_increment_dropped_count();
            im_log_handle_queue_full(line_buffer, buffer.length,
                                     &snapshot.backend);
        }
        return;
    }

    im_log_drain_pending();
}

#if defined(CONFIG_OS) && defined(CONFIG_SDK_LOG_OUTPUT_SERIAL) && \
    !defined(CONFIG_SDK_LOG_OUTPUT_STORAGE)
int __attribute__((weak, format(printf, 1, 2))) printf(const char *format, ...)
{
    va_list args;

    va_start(args, format);
    im_log_vwrite(IM_LOG_LEVEL_RAW, NULL, 0U, NULL, format, args);
    va_end(args);

    /* The logger does not report a character count or delivery status. */
    return 0;
}
#endif

void im_log_notify_backend_ready(void)
{
#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
    im_log_state_lock();
    s_storage_ready_pending = true;
    im_log_state_unlock();
#endif
    im_log_drain_pending();
}

const char *im_log_level_name(im_log_level_t level)
{
    switch (im_log_normalize_level(level)) {
    case IM_LOG_LEVEL_ASSERT:
        return "ASSERT";
    case IM_LOG_LEVEL_ERROR:
        return "ERROR";
    case IM_LOG_LEVEL_WARN:
        return "WARN";
    case IM_LOG_LEVEL_INFO:
        return "INFO";
    case IM_LOG_LEVEL_DEBUG:
        return "DEBUG";
    case IM_LOG_LEVEL_RAW:
        return "RAW";
    case IM_LOG_LEVEL_VERBOSE:
    default:
        return "VERBOSE";
    }
}

const char *im_log_file_name(const char *path)
{
    const char *cursor;
    const char *file_name;

    if ((path == NULL) || (path[0] == '\0')) {
        return "unknown";
    }

    file_name = path;
    cursor = path;

    while (*cursor != '\0') {
        if ((*cursor == '/') || (*cursor == '\\')) {
            file_name = cursor + 1;
        }
        cursor++;
    }

    return file_name;
}

uint64_t im_log_port_get_timestamp_us(void *user_ctx)
{
    (void)user_ctx;
    return 0ULL;
}

error_code_t im_log_port_output(const char *data, size_t data_len, void *user_ctx)
{
#if defined(CONFIG_DRIVER_CONSOLE)
    (void)user_ctx;

    return driver_console_write_buffer((const uint8_t *)data, data_len);
#else
    (void)data;
    (void)data_len;
    (void)user_ctx;
    return IM_ERR_UNSUPPORTED;
#endif
}

bool im_log_port_can_drain(void)
{
    return true;
}

void im_log_port_lock(void *user_ctx)
{
    (void)user_ctx;
#if defined(CONFIG_OS)
    if (os_is_normal_task_context() != 0) {
        os_mutex_lock(&s_im_log_state_mutex);
    }
#endif
}

void im_log_port_unlock(void *user_ctx)
{
    (void)user_ctx;
#if defined(CONFIG_OS)
    /* State lock scopes do not change the caller's OS context. */
    if (os_is_normal_task_context() != 0) {
        os_mutex_unlock(&s_im_log_state_mutex);
    }
#endif
}

static uint64_t im_log_default_get_timestamp(void *user_ctx)
{
    return im_log_port_get_timestamp_us(user_ctx);
}

static error_code_t im_log_default_output(const char *data,
                                          size_t data_len,
                                          void *user_ctx)
{
    return im_log_output_write(data, data_len, user_ctx);
}

static void im_log_default_lock(void *user_ctx)
{
    (void)user_ctx;
}

static void im_log_default_unlock(void *user_ctx)
{
    (void)user_ctx;
}

static void im_log_state_lock(void)
{
    im_log_port_lock(NULL);
}

static void im_log_state_unlock(void)
{
    im_log_port_unlock(NULL);
}

static void im_log_set_backend_defaults(im_log_backend_t *backend)
{
    if (backend == NULL) {
        return;
    }

    if (backend->get_timestamp == NULL) {
        backend->get_timestamp = im_log_default_get_timestamp;
    }

    if (backend->lock == NULL) {
        backend->lock = im_log_default_lock;
    }

    if (backend->unlock == NULL) {
        backend->unlock = im_log_default_unlock;
    }
}

static void im_log_reset_backend_locked(void)
{
    s_sdk_log_state.backend.output = im_log_default_output;
    s_sdk_log_state.backend.get_timestamp = im_log_default_get_timestamp;
    s_sdk_log_state.backend.lock = im_log_default_lock;
    s_sdk_log_state.backend.unlock = im_log_default_unlock;
    s_sdk_log_state.backend.user_ctx = NULL;
}

static bool im_log_capture_snapshot(im_log_level_t level,
                                    im_log_snapshot_t *snapshot)
{
    im_log_level_t normalized_level;

    if (snapshot == NULL) {
        return false;
    }

    normalized_level = im_log_normalize_level(level);
    if ((normalized_level != IM_LOG_LEVEL_RAW) &&
        ((uint32_t)normalized_level > (uint32_t)IM_LOG_COMPILETIME_LEVEL)) {
        return false;
    }

    im_log_state_lock();

    if (!s_sdk_log_state.is_enabled ||
        (s_sdk_log_state.backend.output == NULL) ||
        ((normalized_level != IM_LOG_LEVEL_RAW) &&
         ((uint32_t)normalized_level >
          (uint32_t)s_sdk_log_state.runtime_level))) {
        im_log_state_unlock();

        return false;
    }

    snapshot->backend = s_sdk_log_state.backend;
    snapshot->level = normalized_level;

    im_log_state_unlock();

    return true;
}

static bool im_log_capture_output_backend(im_log_backend_t *backend)
{
    if (backend == NULL) {
        return false;
    }

    im_log_state_lock();

    *backend = s_sdk_log_state.backend;

    im_log_state_unlock();

    return backend->output != NULL;
}

static im_log_level_t im_log_normalize_level(im_log_level_t level)
{
    if ((uint32_t)level > (uint32_t)IM_LOG_LEVEL_RAW) {
        return IM_LOG_LEVEL_VERBOSE;
    }

    return level;
}

static im_log_level_t im_log_clamp_runtime_level(im_log_level_t level)
{
    im_log_level_t normalized_level;

    normalized_level = im_log_normalize_level(level);
    if ((uint32_t)normalized_level > (uint32_t)IM_LOG_COMPILETIME_LEVEL) {
        return (im_log_level_t)IM_LOG_COMPILETIME_LEVEL;
    }

    return normalized_level;
}

static void im_log_buffer_init(im_log_buffer_t *buffer,
                               char *storage,
                               size_t storage_size)
{
    buffer->data = storage;
    buffer->capacity = storage_size;
    buffer->length = 0U;
    buffer->truncated = false;

    if (storage_size > 0U) {
        buffer->data[0] = '\0';
    }
}

static void im_log_buffer_append_bytes(im_log_buffer_t *buffer,
                                       const char *data,
                                       size_t data_len)
{
    size_t max_length;
    size_t writable_len;

    if ((buffer == NULL) || (data == NULL) || (data_len == 0U) ||
        (buffer->capacity == 0U)) {
        return;
    }

    max_length = buffer->capacity - 1U;
    if (buffer->length >= max_length) {
        buffer->truncated = true;
        buffer->length = max_length;
        buffer->data[buffer->length] = '\0';
        return;
    }

    writable_len = max_length - buffer->length;
    if (data_len > writable_len) {
        data_len = writable_len;
        buffer->truncated = true;
    }

    memcpy(buffer->data + buffer->length, data, data_len);
    buffer->length += data_len;
    buffer->data[buffer->length] = '\0';
}

static void im_log_buffer_append_cstring(im_log_buffer_t *buffer,
                                         const char *string)
{
    if (string == NULL) {
        return;
    }

    im_log_buffer_append_bytes(buffer, string, strlen(string));
}

static void im_log_buffer_append_vformat(im_log_buffer_t *buffer,
                                         const char *format,
                                         va_list args)
{
    va_list args_copy;
    int written;
    size_t remaining;
    size_t required_len;

    if ((buffer == NULL) || (format == NULL) || (buffer->capacity == 0U)) {
        return;
    }

    if (buffer->length + 1U >= buffer->capacity) {
        buffer->truncated = true;
        return;
    }

    remaining = buffer->capacity - buffer->length;
    va_copy(args_copy, args);
    written = vsnprintf(buffer->data + buffer->length,
                        remaining,
                        format,
                        args_copy);
    va_end(args_copy);

    if (written < 0) {
        buffer->truncated = true;
        if (buffer->length < buffer->capacity) {
            buffer->data[buffer->length] = '\0';
        }
        return;
    }

    required_len = (size_t)written;
    if (required_len >= remaining) {
        buffer->length = buffer->capacity - 1U;
        buffer->data[buffer->length] = '\0';
        buffer->truncated = true;
        return;
    }

    buffer->length += required_len;
}

static void im_log_buffer_append_format(im_log_buffer_t *buffer,
                                        const char *format,
                                        ...)
{
    va_list args;

    va_start(args, format);
    im_log_buffer_append_vformat(buffer, format, args);
    va_end(args);
}

static void im_log_buffer_force_suffix(im_log_buffer_t *buffer,
                                       const char *suffix)
{
    size_t max_length;
    size_t suffix_len;

    if ((buffer == NULL) || (suffix == NULL) || (buffer->capacity <= 1U)) {
        return;
    }

    max_length = buffer->capacity - 1U;
    suffix_len = strlen(suffix);

    if (suffix_len > max_length) {
        suffix += (suffix_len - max_length);
        suffix_len = max_length;
    }

    if (buffer->length > (max_length - suffix_len)) {
        buffer->length = max_length - suffix_len;
    }

    memcpy(buffer->data + buffer->length, suffix, suffix_len);
    buffer->length += suffix_len;
    buffer->data[buffer->length] = '\0';
}

static void im_log_buffer_finalize(im_log_buffer_t *buffer)
{
    if ((buffer == NULL) || (buffer->capacity == 0U)) {
        return;
    }

    if (!buffer->truncated) {
        im_log_buffer_append_cstring(buffer, IM_LOG_LINE_ENDING);
    }

    if (buffer->truncated) {
        im_log_buffer_force_suffix(buffer, IM_LOG_TRUNCATED_SUFFIX);
    }
}

static void im_log_buffer_append_timestamp(im_log_buffer_t *buffer,
                                           uint64_t timestamp_us)
{
    /*
     * Timestamp_us is a 64-bit microsecond count, but every field printed by
     * the layouts below fits in 32 bits: the seconds base counts up to 2^32 s
     * before wrapping (~136 years) and the microsecond fraction is always
     * below 1000000. Converting to unsigned long and formatting with %lu keeps
     * full precision for both layouts.
     */
#if CONFIG_SDK_LOG_TIMESTAMP_HHMMSS_US
    unsigned long total_s = (unsigned long)(timestamp_us / 1000000ULL);
    unsigned long micros = (unsigned long)(timestamp_us % 1000000ULL);

    im_log_buffer_append_format(buffer, "[%02lu:%02lu:%02lu.%06lu]",
                                total_s / 3600UL,
                                (total_s / 60UL) % 60UL,
                                total_s % 60UL,
                                micros);
#else
    im_log_buffer_append_format(buffer, "[%lu.%06lu]",
                                (unsigned long)(timestamp_us / 1000000ULL),
                                (unsigned long)(timestamp_us % 1000000ULL));
#endif
}

static void im_log_format_prefix(im_log_buffer_t *buffer,
                                 im_log_level_t level,
                                 const char *file,
                                 uint32_t line,
                                 const char *function,
                                 uint64_t timestamp_us)
{
#ifndef IM_LOG_PRINTF_INCLUDE_PREFIX
    if (level == IM_LOG_LEVEL_RAW) {
        return;
    }
#endif

    im_log_buffer_append_timestamp(buffer, timestamp_us);
    if (level != IM_LOG_LEVEL_RAW) {
        im_log_buffer_append_format(buffer,
                                    "[%s][%s:%lu]",
                                    im_log_level_name(level),
                                    im_log_file_name(file),
                                    (unsigned long)line);
    }
#if IM_LOG_INCLUDE_FUNCTION != 0
    if ((function != NULL) && (function[0] != '\0')) {
        im_log_buffer_append_format(buffer, "[%s]", function);
    }
#else
    (void)function;
#endif

    im_log_buffer_append_cstring(buffer, " ");
}

static im_log_queue_push_result_t im_log_queue_push(const char *data,
                                                    size_t data_len)
{
    im_log_queue_entry_t *entry;

    if ((data == NULL) || (data_len == 0U) ||
        (data_len > IM_LOG_LINE_BUFFER_SIZE)) {
        return IM_LOG_QUEUE_PUSH_INVALID;
    }

    im_log_state_lock();

    if (s_sdk_log_state.queue_count >= IM_LOG_QUEUE_DEPTH) {
        im_log_state_unlock();

        return IM_LOG_QUEUE_PUSH_FULL;
    }

    entry = &s_sdk_log_state.queue[s_sdk_log_state.queue_tail];
    memcpy(entry->data, data, data_len);
    entry->length = (uint16_t)data_len;
    entry->state = 0U;
    entry->serial_error = 0U;
    entry->storage_error = 0U;

    s_sdk_log_state.queue_tail =
        (s_sdk_log_state.queue_tail + 1U) % IM_LOG_QUEUE_DEPTH;
    s_sdk_log_state.queue_count++;
    s_sdk_log_state.queue_full_reported = false;

    im_log_state_unlock();

    return IM_LOG_QUEUE_PUSH_OK;
}

static bool im_log_queue_peek(uint32_t offset_from_head,
                              uint32_t *index_out,
                              im_log_queue_entry_t *entry)
{
    bool found = false;

    im_log_state_lock();

    if ((entry != NULL) &&
        (offset_from_head < s_sdk_log_state.queue_count)) {
        uint32_t absolute = (s_sdk_log_state.queue_head + offset_from_head) %
                            IM_LOG_QUEUE_DEPTH;

        *entry = s_sdk_log_state.queue[absolute];
        if (index_out != NULL) {
            *index_out = absolute;
        }
        found = true;
    }

    im_log_state_unlock();

    return found;
}

#if IM_LOG_DUAL_SELECTED
static bool im_log_queue_serial_pending(uint32_t start_offset,
                                        im_log_queue_entry_t *entry_out,
                                        uint32_t *index_out,
                                        uint32_t *next_offset)
{
    uint32_t index;

    im_log_state_lock();

    for (index = start_offset; index < s_sdk_log_state.queue_count; index++) {
        uint32_t absolute =
            (s_sdk_log_state.queue_head + index) % IM_LOG_QUEUE_DEPTH;
        im_log_queue_entry_t *queued = &s_sdk_log_state.queue[absolute];

        if ((queued->state & IM_LOG_ENTRY_SERIAL_FINAL) != 0U) {
            continue;
        }

        if (entry_out != NULL) {
            *entry_out = *queued;
        }
        if (index_out != NULL) {
            *index_out = absolute;
        }
        if (next_offset != NULL) {
            *next_offset = index + 1U;
        }
        im_log_state_unlock();
        return true;
    }

    im_log_state_unlock();

    return false;
}

static void im_log_queue_finish(uint32_t index, bool serial,
                                error_code_t ret)
{
    im_log_state_lock();

    if (index < IM_LOG_QUEUE_DEPTH) {
        im_log_queue_entry_t *entry = &s_sdk_log_state.queue[index];

        if (serial) {
            entry->state |= (ret == IM_OK) ? IM_LOG_ENTRY_SERIAL_DONE
                                           : IM_LOG_ENTRY_SERIAL_FAILED;
            if (ret != IM_OK) {
                entry->serial_error = (uint8_t)ret;
            } else {
                s_sdk_log_state.reported_serial_error = 0U;
            }
        } else {
            entry->state |= (ret == IM_OK) ? IM_LOG_ENTRY_STORAGE_DONE
                                           : IM_LOG_ENTRY_STORAGE_FAILED;
            if (ret != IM_OK) {
                entry->storage_error = (uint8_t)ret;
            } else {
                s_sdk_log_state.reported_storage_error = 0U;
            }
        }
    }

    im_log_state_unlock();
}
#endif /* IM_LOG_DUAL_SELECTED */

static uint32_t im_log_queue_count(void)
{
    uint32_t count;

    im_log_state_lock();
    count = s_sdk_log_state.queue_count;
    im_log_state_unlock();

    return count;
}

static void im_log_queue_discard_front(void)
{
    im_log_state_lock();

    if (s_sdk_log_state.queue_count != 0U) {
        s_sdk_log_state.queue_head =
            (s_sdk_log_state.queue_head + 1U) % IM_LOG_QUEUE_DEPTH;
        s_sdk_log_state.queue_count--;

        if (s_sdk_log_state.queue_count == 0U) {
            s_sdk_log_state.queue_head = 0U;
            s_sdk_log_state.queue_tail = 0U;
        }
    }

    im_log_state_unlock();
}

static void im_log_add_dropped_count_locked(uint32_t count)
{
    if (count == 0U) {
        return;
    }

    if ((UINT32_MAX - s_sdk_log_state.dropped_count) < count) {
        s_sdk_log_state.dropped_count = UINT32_MAX;
        return;
    }

    s_sdk_log_state.dropped_count += count;
}

static void im_log_increment_dropped_count(void)
{
    im_log_state_lock();

    im_log_add_dropped_count_locked(1U);

    im_log_state_unlock();
}

static error_code_t im_log_output_entry(const im_log_backend_t *backend,
                                        const char *data, size_t data_len)
{
    error_code_t ret;

    if ((backend == NULL) || (backend->output == NULL) || (data == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (backend->lock != NULL) {
        backend->lock(backend->user_ctx);
    }

    ret = backend->output(data, data_len, backend->user_ctx);

    if (backend->unlock != NULL) {
        backend->unlock(backend->user_ctx);
    }

    return ret;
}

#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
/* Apply a deferred backend-ready notification while the storage lock is held.
 * Notifications can arrive from inside a sink call, so changing the file or
 * RAW state directly from the notifier would race with the write in progress. */
static void im_log_storage_apply_ready_locked(void)
{
    bool pending;

    im_log_state_lock();
    pending = s_storage_ready_pending;
    s_storage_ready_pending = false;
    im_log_state_unlock();

    if (!pending) {
        return;
    }

#if IM_LOG_STORAGE_FILE_ENABLED
    /* An open handle may still point at the root ramdisk directory that the
     * real filesystem has now been mounted over. */
    s_storage_fs_notified = true;
    im_log_fs_close();
#endif
#if IM_LOG_STORAGE_RAW_ENABLED
    im_log_raw_notify_ready();
#endif
}
#endif

#if IM_LOG_DUAL_SELECTED
static error_code_t im_log_serial_write(const char *data, size_t data_len,
                                        void *user_ctx)
{
#if defined(CONFIG_SDK_LOG_OUTPUT_SERIAL)
    return im_log_port_output(data, data_len, user_ctx);
#else
    (void)data;
    (void)data_len;
    (void)user_ctx;
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t im_log_storage_write(const char *data, size_t data_len)
{
#if IM_LOG_STORAGE_RAW_ENABLED
    return im_log_raw_sink_write(data, data_len);
#elif IM_LOG_STORAGE_FILE_ENABLED
    return im_log_fs_sink_write(data, data_len);
#else
    (void)data;
    (void)data_len;
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t im_log_serial_write_locked(
    const im_log_backend_t *backend, const char *data, size_t data_len)
{
    error_code_t ret;

    if (!im_log_port_can_drain()) {
        return IM_ERR_BUSY;
    }
    if (backend->lock != NULL) {
        backend->lock(backend->user_ctx);
    }
    ret = im_log_serial_write(data, data_len, backend->user_ctx);
    if (backend->unlock != NULL) {
        backend->unlock(backend->user_ctx);
    }

    return ret;
}

static error_code_t im_log_storage_write_locked(
    const im_log_backend_t *backend, const char *data, size_t data_len)
{
    error_code_t ret;

    if (backend->lock != NULL) {
        backend->lock(backend->user_ctx);
    }
    im_log_storage_apply_ready_locked();
    ret = im_log_storage_write(data, data_len);
    im_log_storage_apply_ready_locked();
    if (backend->unlock != NULL) {
        backend->unlock(backend->user_ctx);
    }

    return ret;
}

static bool im_log_error_is_retryable(error_code_t ret)
{
    return (ret == IM_ERR_BUSY) || (ret == IM_ERR_NOT_READY);
}

/* Emit every queued line that has not reached the serial sink yet. Storage
 * may still be waiting for a mount; that must not delay the console. The
 * earliest unfinished line is retried first, so a console that is briefly
 * busy cannot reorder the output. */
static bool im_log_dual_serial_pass(const im_log_backend_t *backend)
{
    bool progress = false;
    uint32_t offset = 0U;

    for (;;) {
        im_log_queue_entry_t entry;
        uint32_t index;
        error_code_t ret;

        if (!im_log_queue_serial_pending(offset, &entry, &index, &offset)) {
            break;
        }

        ret = im_log_serial_write_locked(backend, entry.data, entry.length);
        if (im_log_error_is_retryable(ret)) {
            break;
        }

        im_log_queue_finish(index, true, ret);
        progress = true;
    }

    return progress;
}

static bool im_log_failure_already_reported(bool serial, uint8_t error)
{
    bool reported;

    im_log_state_lock();
    reported = (serial ? s_sdk_log_state.reported_serial_error :
                         s_sdk_log_state.reported_storage_error) == error;
    im_log_state_unlock();

    return reported;
}

static void im_log_mark_failure_reported(bool serial, uint8_t error)
{
    im_log_state_lock();
    if (serial) {
        s_sdk_log_state.reported_serial_error = error;
    } else {
        s_sdk_log_state.reported_storage_error = error;
    }
    im_log_state_unlock();
}

/* Report a failed serial path on the storage path, or a failed storage path
 * on the serial path. The diagnostic never goes through the log queue: the
 * entry it describes is already being finalized here. */
static bool im_log_dual_report_failure(im_log_queue_entry_t *entry,
                                       const im_log_backend_t *backend)
{
    char report[192];
    error_code_t ret;
    int length;
    bool serial_failed = (entry->state & IM_LOG_ENTRY_SERIAL_FAILED) != 0U;
    bool storage_failed = (entry->state & IM_LOG_ENTRY_STORAGE_FAILED) != 0U;

    if ((!serial_failed && !storage_failed) ||
        ((serial_failed && storage_failed))) {
        return true; /* no surviving path can carry a report */
    }

    if (serial_failed) {
        if ((entry->state & IM_LOG_ENTRY_STORAGE_DONE) == 0U) {
            return false;
        }
        if (im_log_failure_already_reported(true, entry->serial_error)) {
            return true;
        }
        length = snprintf(report, sizeof(report),
                          "im_log: serial path failed ret=%d; "
                          "the line was kept on storage\r\n",
                          (int)entry->serial_error);
        if ((length <= 0) || ((size_t)length >= sizeof(report))) {
            return true;
        }
        ret = im_log_storage_write_locked(backend, report, (size_t)length);
        if (im_log_error_is_retryable(ret)) {
            return false;
        }
        im_log_mark_failure_reported(true, entry->serial_error);
        return true;
    }

    if ((entry->state & IM_LOG_ENTRY_SERIAL_DONE) == 0U) {
        return false;
    }
    if (im_log_failure_already_reported(false, entry->storage_error)) {
        return true;
    }

    length = snprintf(report, sizeof(report),
                      "im_log: storage path failed ret=%d; "
                      "the line was sent to the console only\r\n",
                      (int)entry->storage_error);
    if ((length <= 0) || ((size_t)length >= sizeof(report))) {
        return true;
    }
    ret = im_log_serial_write_locked(backend, report, (size_t)length);
    if (im_log_error_is_retryable(ret)) {
        return false;
    }
    im_log_mark_failure_reported(false, entry->storage_error);

    return true;
}

/* Try the head line on storage and consume it only after both paths are
 * final. A BUSY/NOT_READY storage result retains the entry for a later drain;
 * a terminal error is reported through the serial path. */
static bool im_log_dual_storage_pass(const im_log_backend_t *backend)
{
    im_log_queue_entry_t entry;
    uint32_t head_index = 0U;
    bool progress = false;
    error_code_t ret;

    if (!im_log_queue_peek(0U, &head_index, &entry)) {
        return false;
    }

    if ((entry.state & IM_LOG_ENTRY_STORAGE_FINAL) == 0U) {
        ret = im_log_storage_write_locked(backend, entry.data, entry.length);
        if (im_log_error_is_retryable(ret)) {
            return progress;
        }
        im_log_queue_finish(head_index, false, ret);
        progress = true;
    }

    if (!im_log_queue_peek(0U, &head_index, &entry)) {
        return progress;
    }

    if (((entry.state & IM_LOG_ENTRY_SERIAL_FINAL) == 0U) ||
        ((entry.state & IM_LOG_ENTRY_STORAGE_FINAL) == 0U)) {
        return progress;
    }

    if (im_log_dual_report_failure(&entry, backend)) {
        if ((entry.state & (IM_LOG_ENTRY_SERIAL_FAILED |
                            IM_LOG_ENTRY_STORAGE_FAILED)) != 0U) {
            im_log_increment_dropped_count();
        }
        im_log_queue_discard_front();
        progress = true;
    }

    return progress;
}
#endif /* IM_LOG_DUAL_SELECTED */

#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
/* Serialize with the sink writes without holding the queue state lock across
 * medium I/O. This keeps level queries and queue bookkeeping responsive while
 * fsync() or a RAW batch is in progress. */
static error_code_t im_log_storage_flush_locked(
    const im_log_backend_t *backend)
{
    error_code_t ret;

    if (backend == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (backend->lock != NULL) {
        backend->lock(backend->user_ctx);
    }
    im_log_storage_apply_ready_locked();
#if IM_LOG_STORAGE_FILE_ENABLED
    ret = im_log_fs_sink_flush();
#else
    ret = im_log_raw_sink_flush();
#endif
    if (backend->unlock != NULL) {
        backend->unlock(backend->user_ctx);
    }

    return ret;
}
#endif

static bool im_log_begin_drain(void)
{
    bool should_drain;

    im_log_state_lock();

    should_drain = !s_sdk_log_state.is_draining;
    if (should_drain) {
        s_sdk_log_state.is_draining = true;
    }

    im_log_state_unlock();

    return should_drain;
}

static bool im_log_finish_drain(void)
{
    bool is_finished;

    im_log_state_lock();

    is_finished = (s_sdk_log_state.queue_count == 0U);
    if (is_finished) {
        s_sdk_log_state.is_draining = false;
    }

    im_log_state_unlock();

    return is_finished;
}

static void im_log_abort_drain(void)
{
    im_log_state_lock();

    s_sdk_log_state.is_draining = false;

    im_log_state_unlock();
}

#if IM_LOG_DUAL_SELECTED
static bool im_log_drain_dual(const im_log_backend_t *backend)
{
    bool progress;

    if (!im_log_begin_drain()) {
        return false;
    }

    for (;;) {
        progress = im_log_dual_serial_pass(backend);
        if (im_log_dual_storage_pass(backend)) {
            progress = true;
        }

        if (im_log_queue_count() == 0U) {
            (void)im_log_finish_drain();
            return true;
        }
        if (progress) {
            continue;
        }

        /* A sink may have logged while it was being called; give those
         * re-entrant lines their console output before leaving the entry
         * queued for storage. */
        if (!im_log_dual_serial_pass(backend)) {
            im_log_abort_drain();
            return false;
        }
    }
}
#endif /* IM_LOG_DUAL_SELECTED */

static void im_log_drain_pending(void)
{
    im_log_backend_t backend;
    im_log_queue_entry_t entry;
    error_code_t ret;

    if (!im_log_capture_output_backend(&backend)) {
        return;
    }

#if IM_LOG_DUAL_SELECTED
    if (backend.output == im_log_default_output) {
        (void)im_log_drain_dual(&backend);
        return;
    }
#endif

    if (!im_log_port_can_drain()) {
        return;
    }

    if (!im_log_begin_drain()) {
        return;
    }

    for (;;) {
        while (im_log_queue_peek(0U, NULL, &entry)) {
            ret = im_log_output_entry(&backend, entry.data, entry.length);
            if (ret == IM_OK) {
                im_log_queue_discard_front();
                continue;
            }

            if (ret != IM_ERR_BUSY) {
                im_log_queue_discard_front();
                im_log_increment_dropped_count();
                continue;
            }

            im_log_abort_drain();
            return;
        }

        if (im_log_finish_drain()) {
            return;
        }
    }
}

/*
 * Compile time selected output sinks.
 *
 * The destination of every log line is fixed at build time by two independent
 * options: SDK_LOG_OUTPUT_SERIAL compiles the console sink in,
 * SDK_LOG_OUTPUT_STORAGE the storage sink. Enabling both writes every line to
 * the console and to the medium; enabling neither leaves the default backend
 * as a silent sink.
 *
 * The serial sink goes through im_log_port_output(), so a board can override
 * the weak default. The storage sink is one of the two backends implemented
 * at the bottom of this file:
 *
 *   FS  appends text to a log file through DFS and rotates it at
 *       SDK_LOG_STORAGE_FILE_MAX_SIZE.
 *   RAW writes the lines into the ring of the partition named by
 *       SDK_LOG_STORAGE_RAW_DEVICE or SDK_LOG_STORAGE_RAW_MSC_PARTITION.
 *
 * A line the sink cannot accept yet stays in the formatted queue and is
 * retried with the next log call. A line whose write failed half way through
 * is dropped and counted instead: replaying it would append it after its own
 * torn prefix.
 */

static error_code_t im_log_output_write(const char *data,
                                        size_t data_len,
                                        void *user_ctx)
{
#if defined(CONFIG_SDK_LOG_OUTPUT_SERIAL)
    error_code_t serial_ret;
#else
    (void)user_ctx;
#endif
#if defined(CONFIG_SDK_LOG_OUTPUT_STORAGE)
    error_code_t storage_ret;
#else
    (void)data_len;
#endif

    if (data == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
    im_log_storage_apply_ready_locked();
#endif

#if defined(CONFIG_SDK_LOG_OUTPUT_SERIAL)
    serial_ret = im_log_port_output(data, data_len, user_ctx);
#endif

#if IM_LOG_STORAGE_RAW_ENABLED
    storage_ret = im_log_raw_sink_write(data, data_len);
#elif IM_LOG_STORAGE_FILE_ENABLED
    storage_ret = im_log_fs_sink_write(data, data_len);
#endif

#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
    im_log_storage_apply_ready_locked();
#endif

#if defined(CONFIG_SDK_LOG_OUTPUT_SERIAL) && \
    defined(CONFIG_SDK_LOG_OUTPUT_STORAGE)
    /* Both selected paths must accept the line. The queue-aware dual drain
     * below keeps per-path completion state and reports a terminal failure
     * through the surviving path; this plain wrapper is only a fallback for
     * a direct call to the built-in backend. */
    if ((serial_ret == IM_OK) && (storage_ret == IM_OK)) {
        return IM_OK;
    }
    if (im_log_error_is_retryable(serial_ret) ||
        im_log_error_is_retryable(storage_ret)) {
        return IM_ERR_BUSY;
    }
    return (serial_ret != IM_OK) ? serial_ret : storage_ret;
#elif defined(CONFIG_SDK_LOG_OUTPUT_STORAGE)
    return storage_ret;
#elif defined(CONFIG_SDK_LOG_OUTPUT_SERIAL)
    return serial_ret;
#else
    /* No sink selected: the default backend consumes the line silently. An
     * application backend installed with im_log_set_backend() never gets
     * here. */
    return IM_OK;
#endif
}

error_code_t im_log_flush(void)
{
    error_code_t ret = IM_OK;

    /* A caller asking for a flush also expects the formatted startup queue
     * to be offered to the storage sink first. */
    im_log_drain_pending();

    /* Every selected path must finish before flush can report success. A
     * storage sink that is not ready yet leaves its lines queued here. */
    if (im_log_queue_count() != 0U) {
        ret = IM_ERR_BUSY;
    }

#if IM_LOG_STORAGE_FILE_ENABLED || IM_LOG_STORAGE_RAW_ENABLED
    {
        im_log_backend_t backend;

        if (im_log_capture_output_backend(&backend)) {
            error_code_t storage_ret = im_log_storage_flush_locked(&backend);

            if (storage_ret != IM_OK) {
                ret = storage_ret;
            }
        }
    }
#endif

    return ret;
}

/* ====================================================================== */
/* Storage sink: text file over DFS (SDK_LOG_STORAGE_BACKEND=FS)          */
/* ====================================================================== */

#if IM_LOG_STORAGE_FILE_ENABLED
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>

#include "dfs_device.h"
#include "dfs_fs.h"
#include "dfs_posix.h"

/* Longest "/dir/dir/file.txt.n" path built by the rotation helper. */
#define IM_LOG_STORAGE_PATH_MAX 128U
#define IM_LOG_STORAGE_ROTATE_SUFFIX_MAX 16U

_Static_assert(sizeof(CONFIG_SDK_LOG_STORAGE_FILE_PATH) <=
               IM_LOG_STORAGE_PATH_MAX,
               "CONFIG_SDK_LOG_STORAGE_FILE_PATH is too long");

static int s_storage_fd = -1;
static uint32_t s_storage_size;
static bool s_storage_dirs_created;

/* The log path must resolve through the directory that is expected to be its
 * mount point (for example /log or /mscblk1p0), not through the root
 * ramdisk. Before the real volume is mounted, the same directory exists on
 * the root filesystem and open() would silently write the startup lines into
 * RAM instead of the selected medium. */
static bool im_log_fs_mount_ready(void)
{
    struct dfs_filesystem *mounted;
    const char *path = CONFIG_SDK_LOG_STORAGE_FILE_PATH;
    const char *slash;
    size_t mount_length;

    if (!s_storage_fs_notified) {
        return false;
    }

    slash = strchr(path + 1, '/');
    if (slash == NULL) {
        return true; /* a file directly under the root filesystem */
    }

    mounted = dfs_filesystem_lookup(path);
    if ((mounted == NULL) || (mounted->path == NULL)) {
        return false;
    }

    mount_length = (size_t)(slash - path);
    return (strlen(mounted->path) == mount_length) &&
           (strncmp(mounted->path, path, mount_length) == 0);
}

/* FatFS reports an existing directory as -IM_ERR_ALREADY_EXISTS while YAFFS
 * reports the POSIX -EEXIST. Accept both by confirming the path is a directory
 * after mkdir fails. The caller checks the mount point first, so a missing
 * parent remains a real storage error. */
static bool im_log_fs_mkdir_ok(const char *path)
{
    struct stat st;

    return (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
}

static error_code_t im_log_fs_mkdirs(const char *path)
{
    char dir[IM_LOG_STORAGE_PATH_MAX];
    size_t length;
    char *cursor;

    if (path == NULL || path[0] != '/') {
        return IM_ERR_INVALID_PARAM;
    }

    length = strlen(path);
    if ((length == 0U) || (length >= sizeof(dir))) {
        return IM_ERR_INVALID_PARAM;
    }

    memcpy(dir, path, length + 1U);

    cursor = dir + 1;
    for (;;) {
        cursor = strchr(cursor, '/');
        if (cursor == NULL) {
            break;
        }

        *cursor = '\0';
        if (mkdir(dir, 0777) != 0 &&
            !im_log_fs_mkdir_ok(dir)) {
            return IM_ERR_IO;
        }
        *cursor = '/';
        cursor++;
    }

    return IM_OK;
}

static error_code_t im_log_fs_open(void)
{
    struct stat st;
    error_code_t ret;
    int fd;

    if (s_storage_fd >= 0) {
        return IM_OK;
    }

    if (!im_log_fs_mount_ready()) {
        return IM_ERR_NOT_READY;
    }

    if (!s_storage_dirs_created) {
        ret = im_log_fs_mkdirs(CONFIG_SDK_LOG_STORAGE_FILE_PATH);
        if (ret != IM_OK) {
            return ret;
        }
        s_storage_dirs_created = true;
    }

    fd = open(CONFIG_SDK_LOG_STORAGE_FILE_PATH,
              O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) {
        return IM_ERR_IO;
    }

    s_storage_size = 0U;
    if (fstat(fd, &st) == 0 && st.st_size > 0) {
        s_storage_size = (uint32_t)st.st_size;
    }

    s_storage_fd = fd;
    return IM_OK;
}

static void im_log_fs_close(void)
{
    if (s_storage_fd >= 0) {
        (void)fsync(s_storage_fd);
        (void)close(s_storage_fd);
        s_storage_fd = -1;
    }
    s_storage_size = 0U;
    s_storage_dirs_created = false;
}

static void im_log_fs_rotate(void)
{
    char old_path[IM_LOG_STORAGE_PATH_MAX + IM_LOG_STORAGE_ROTATE_SUFFIX_MAX];
    char new_path[IM_LOG_STORAGE_PATH_MAX + IM_LOG_STORAGE_ROTATE_SUFFIX_MAX];
    unsigned int index;

    (void)snprintf(old_path, sizeof(old_path), "%s.%u",
                   CONFIG_SDK_LOG_STORAGE_FILE_PATH,
                   CONFIG_SDK_LOG_STORAGE_FILE_COUNT);
    (void)unlink(old_path);

    for (index = CONFIG_SDK_LOG_STORAGE_FILE_COUNT; index > 1U; index--) {
        (void)snprintf(old_path, sizeof(old_path), "%s.%u",
                       CONFIG_SDK_LOG_STORAGE_FILE_PATH, index - 1U);
        (void)snprintf(new_path, sizeof(new_path), "%s.%u",
                       CONFIG_SDK_LOG_STORAGE_FILE_PATH, index);
        (void)rename(old_path, new_path);
    }

    (void)snprintf(old_path, sizeof(old_path), "%s.1",
                   CONFIG_SDK_LOG_STORAGE_FILE_PATH);
    (void)rename(CONFIG_SDK_LOG_STORAGE_FILE_PATH, old_path);
}

static error_code_t im_log_fs_sink_write(const char *data, size_t data_len)
{
    error_code_t ret;
    size_t offset;
    ssize_t written;

    if ((data == NULL) || (data_len == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_log_fs_open();
    if (ret != IM_OK) {
        return (ret == IM_ERR_NOT_READY) ? IM_ERR_BUSY : ret;
    }

    if ((CONFIG_SDK_LOG_STORAGE_FILE_MAX_SIZE != 0U) &&
        (s_storage_size > 0U) &&
        ((s_storage_size >= CONFIG_SDK_LOG_STORAGE_FILE_MAX_SIZE) ||
         (data_len > (CONFIG_SDK_LOG_STORAGE_FILE_MAX_SIZE -
                      s_storage_size)))) {
        im_log_fs_close();
        im_log_fs_rotate();
        ret = im_log_fs_open();
        if (ret != IM_OK) {
            return (ret == IM_ERR_NOT_READY) ? IM_ERR_BUSY : ret;
        }
    }

    offset = 0U;
    while (offset < data_len) {
        written = write(s_storage_fd, data + offset, data_len - offset);
        if (written <= 0) {
            break;
        }
        offset += (size_t)written;
    }

    if (offset != data_len) {
        /* The file already took a prefix of the line, so the line is not
         * replayed - a replay would append the whole line after that torn
         * fragment. Drop it and let the next line append at the end. */
        im_log_fs_close();
        return IM_ERR_IO;
    }

    s_storage_size += (uint32_t)data_len;

#if defined(CONFIG_SDK_LOG_STORAGE_FSYNC_EVERY_LINE)
    if (fsync(s_storage_fd) != 0) {
        im_log_fs_close();
        return IM_ERR_IO;
    }
#endif

    return IM_OK;
}

static error_code_t im_log_fs_sink_flush(void)
{
    if ((s_storage_fd >= 0) && (fsync(s_storage_fd) != 0)) {
        return IM_ERR_IO;
    }

    return IM_OK;
}
#endif /* IM_LOG_STORAGE_FILE_ENABLED */

/* ====================================================================== */
/* Storage sink: raw partition ring (SDK_LOG_STORAGE_BACKEND=RAW)         */
/* ====================================================================== */

#if IM_LOG_STORAGE_RAW_ENABLED
#if defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH)
#include "im_sfc_device.h"
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#include "im_sfc_nor.h"
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
#include "im_sfc_nand.h"
#endif
#else
#include "im_msc.h"
#endif

/*
 * Raw partition ring.
 *
 * The storage partition (flash partition name or eMMC/SD partition index) is
 * used as a ring of units. Each unit starts with a 12-byte header - "UIMG",
 * a sequence number and the number of text bytes in the unit, all little
 * endian - followed by plain text lines back to back. When a line does not
 * fit in the unit being filled, the ring advances to the next unit: on flash
 * it is erased (that drops the oldest lines) and stamped with the next
 * sequence number; on eMMC/SD it is overwritten in place. A dump tool reads
 * the headers, sorts the units by sequence and concatenates the text after
 * each header to restore the log in time order. Point this at a partition no
 * filesystem mounts and that no other module writes.
 *
 * All medium access goes through im_log_raw_medium_t: the ring only deals in
 * region-relative byte offsets, one unit size and an optional erase, so the
 * same code drives NOR (byte addressed), NAND (paged) and eMMC/SD (logical
 * blocks, partial access bounced and merged). Lines are collected in a small
 * RAM stage and handed to the medium in stride-sized batches - one NAND page,
 * one NOR page or one card block - so a line costs at most one program
 * instead of one medium write per line. The media without erase keep the
 * filled length in the unit header, because a card has no erased byte to scan
 * for; the header is refreshed whenever a batch reaches the medium.
 * im_log_flush() pushes the pending batch out immediately.
 */
#ifndef CONFIG_SDK_LOG_STORAGE_RAW_DEVICE
#define CONFIG_SDK_LOG_STORAGE_RAW_DEVICE "log"
#endif

#define IM_LOG_RAW_BLOCK_MAGIC  0x474D4955U /* "UIMG" */
#define IM_LOG_RAW_BLOCK_HEADER 12U         /* magic + sequence + used */
#define IM_LOG_RAW_STAGE_MAX    4096U       /* largest write granularity */

typedef enum {
    IM_LOG_RAW_NOT_READY = 0, /* probe the medium on the next write */
    IM_LOG_RAW_WAIT_EVENT,    /* wait for a board ready notification */
    IM_LOG_RAW_READY,         /* partition resolved, lines can be written */
    IM_LOG_RAW_OFF,           /* configuration error, the sink stays off */
} im_log_raw_status_t;

typedef struct {
    error_code_t (*read)(uint32_t offset, uint32_t length, uint8_t *buffer);
    error_code_t (*write)(uint32_t offset, uint32_t length,
                          const uint8_t *buffer);
    error_code_t (*erase)(uint32_t offset, uint32_t length); /* NULL: no erase */
    uint32_t unit;   /* Ring unit size in bytes (one erase block). */
    uint32_t count;  /* Number of units in the region. */
    uint32_t stride; /* Bytes staged before one write reaches the medium. */
    uint32_t align;  /* Resume alignment, 0 = byte granular (NAND page size). */
} im_log_raw_medium_t;

typedef struct {
    im_log_raw_medium_t *medium;
    uint32_t index;   /* Unit being filled. */
    uint32_t addr;    /* Offset inside it, staged bytes included. */
    uint32_t seq;     /* Sequence number of the unit being filled. */
    uint32_t base;    /* Region offset of stage[0]. */
    uint32_t staged;  /* Bytes sitting in stage[]. */
    uint32_t written; /* Bytes of stage[] already on the medium. */
    im_log_raw_status_t status;
    uint8_t stage[IM_LOG_RAW_STAGE_MAX];
} im_log_raw_state_t;

static im_log_raw_state_t s_raw;

static void im_log_raw_notify_ready(void)
{
    if (s_raw.status == IM_LOG_RAW_WAIT_EVENT) {
        s_raw.status = IM_LOG_RAW_NOT_READY;
    }
}

#if !defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH)
static bool s_raw_msc_listener_registered;

static void im_log_raw_msc_event(im_msc_device_t *device,
                                 im_msc_event_t event,
                                 im_msc_blk_t *blk, void *context)
{
    (void)device;
    (void)blk;
    (void)context;

    if (event == IM_MSC_EVENT_AVAILABLE) {
        im_log_notify_backend_ready();
    }
}

static void im_log_raw_msc_listen(void)
{
    error_code_t ret;

    if (s_raw_msc_listener_registered) {
        return;
    }

    ret = im_msc_event_register(im_log_raw_msc_event, NULL);
    if ((ret == IM_OK) || (ret == IM_ERR_ALREADY_REGISTERED)) {
        s_raw_msc_listener_registered = true;
    }
}
#endif

#if defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH) && \
    defined(CONFIG_MIDDLEWARE_SFC_NOR)
static struct {
    im_sfc_nor_t *nor;
    uint32_t base; /* Flash address of the region. */
} s_raw_nor;

static error_code_t im_log_raw_nor_read(uint32_t offset, uint32_t length,
                                        uint8_t *buffer)
{
    return im_sfc_nor_read(s_raw_nor.nor, s_raw_nor.base + offset, length,
                           buffer, 0U);
}

static error_code_t im_log_raw_nor_write(uint32_t offset, uint32_t length,
                                         const uint8_t *buffer)
{
    return im_sfc_nor_write(s_raw_nor.nor, s_raw_nor.base + offset, length,
                            buffer, 0U);
}

static error_code_t im_log_raw_nor_erase(uint32_t offset, uint32_t length)
{
    return im_sfc_nor_erase(s_raw_nor.nor, s_raw_nor.base + offset, length,
                            0U);
}

static im_log_raw_medium_t s_raw_nor_medium = {
    .read = im_log_raw_nor_read,
    .write = im_log_raw_nor_write,
    .erase = im_log_raw_nor_erase,
};
#endif /* CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH && CONFIG_MIDDLEWARE_SFC_NOR */

#if defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH) && \
    defined(CONFIG_MIDDLEWARE_SFC_NAND)
static struct {
    im_sfc_nand_t *nand;
    uint32_t first_block; /* Region start in erase blocks. */
    uint32_t block_size;  /* Bytes per erase block. */
    uint32_t page_size;   /* Bytes per page. */
} s_raw_nand;

static void im_log_raw_nand_location(uint32_t offset, uint32_t *block_out,
                                     uint32_t *page_out, uint32_t *column_out)
{
    uint32_t in_block = offset % s_raw_nand.block_size;

    *block_out = s_raw_nand.first_block + offset / s_raw_nand.block_size;
    *page_out = in_block / s_raw_nand.page_size;
    *column_out = in_block % s_raw_nand.page_size;
}

static error_code_t im_log_raw_nand_read(uint32_t offset, uint32_t length,
                                         uint8_t *buffer)
{
    while (length > 0U) {
        uint32_t block;
        uint32_t page;
        uint32_t column;
        uint32_t chunk = s_raw_nand.page_size;

        im_log_raw_nand_location(offset, &block, &page, &column);
        chunk -= column;
        if (chunk > length) {
            chunk = length;
        }

        if (im_sfc_nand_read(s_raw_nand.nand, block, page, column, buffer,
                             chunk, 0U) != IM_OK) {
            return IM_ERR_IO;
        }

        offset += chunk;
        buffer += chunk;
        length -= chunk;
    }

    return IM_OK;
}

static error_code_t im_log_raw_nand_write(uint32_t offset, uint32_t length,
                                          const uint8_t *buffer)
{
    uint32_t block;
    uint32_t page;
    uint32_t column;

    im_log_raw_nand_location(offset, &block, &page, &column);
    return im_sfc_nand_write(s_raw_nand.nand, block, page, column,
                             buffer, length, 0U);
}

static error_code_t im_log_raw_nand_erase(uint32_t offset, uint32_t length)
{
    uint32_t block = s_raw_nand.first_block + offset / s_raw_nand.block_size;

    (void)length; /* the ring erases exactly one unit at a time */

    return (im_sfc_nand_erase(s_raw_nand.nand, block, 0U) == IM_OK)
               ? IM_OK
               : IM_ERR_IO;
}

static im_log_raw_medium_t s_raw_nand_medium = {
    .read = im_log_raw_nand_read,
    .write = im_log_raw_nand_write,
    .erase = im_log_raw_nand_erase,
};
#endif /* CONFIG_MIDDLEWARE_SFC_NAND */

#if defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_EMMC) || \
    defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_SD)
#define IM_LOG_RAW_MSC_UNIT      (32U * 1024U)
#define IM_LOG_RAW_MSC_BLOCK_MAX 4096U
/* Bounds the boot time header scan (one block read per unit) and the ring
 * itself: the scan stays at IM_LOG_RAW_MSC_MAX_UNITS reads even for a card
 * whose partition is much larger, and log lines never eat a whole card. */
#ifndef CONFIG_SDK_LOG_STORAGE_RAW_MSC_MAX_KIB
#define CONFIG_SDK_LOG_STORAGE_RAW_MSC_MAX_KIB 8192U
#endif
#define IM_LOG_RAW_MSC_MAX_BYTES \
    ((uint64_t)CONFIG_SDK_LOG_STORAGE_RAW_MSC_MAX_KIB * 1024U)
#define IM_LOG_RAW_MSC_MAX_UNITS 256U

static struct {
    im_storage_block_device_t *dev;
    uint32_t block_size; /* Logical block size of the card. */
    uint8_t block[IM_LOG_RAW_MSC_BLOCK_MAX];
} s_raw_msc;

/* The storage layer moves whole logical blocks only, so every read and write
 * is merged through one bounce block. */
static error_code_t im_log_raw_msc_read(uint32_t offset, uint32_t length,
                                        uint8_t *buffer)
{
    while (length > 0U) {
        uint32_t lba = offset / s_raw_msc.block_size;
        uint32_t column = offset % s_raw_msc.block_size;
        uint32_t chunk = s_raw_msc.block_size - column;
        uint32_t done = 0U;

        if (chunk > length) {
            chunk = length;
        }
        /* im_storage_block_* reports transferred bytes in done. */
        if ((im_storage_block_read(s_raw_msc.dev,
                                   (uint64_t)lba * s_raw_msc.block_size,
                                   s_raw_msc.block, s_raw_msc.block_size,
                                   &done) != IM_OK) ||
            (done != s_raw_msc.block_size)) {
            return IM_ERR_IO;
        }
        memcpy(buffer, s_raw_msc.block + column, chunk);

        offset += chunk;
        buffer += chunk;
        length -= chunk;
    }

    return IM_OK;
}

static error_code_t im_log_raw_msc_write(uint32_t offset, uint32_t length,
                                         const uint8_t *buffer)
{
    while (length > 0U) {
        uint32_t lba = offset / s_raw_msc.block_size;
        uint32_t column = offset % s_raw_msc.block_size;
        uint32_t chunk = s_raw_msc.block_size - column;
        uint32_t done = 0U;

        if (chunk > length) {
            chunk = length;
        }
        if ((im_storage_block_read(s_raw_msc.dev,
                                   (uint64_t)lba * s_raw_msc.block_size,
                                   s_raw_msc.block, s_raw_msc.block_size,
                                   &done) != IM_OK) ||
            (done != s_raw_msc.block_size)) {
            return IM_ERR_IO;
        }
        memcpy(s_raw_msc.block + column, buffer, chunk);
        done = 0U;
        if ((im_storage_block_write(s_raw_msc.dev,
                                    (uint64_t)lba * s_raw_msc.block_size,
                                    s_raw_msc.block, s_raw_msc.block_size,
                                    &done) != IM_OK) ||
            (done != s_raw_msc.block_size)) {
            return IM_ERR_IO;
        }

        offset += chunk;
        buffer += chunk;
        length -= chunk;
    }

    return IM_OK;
}

static im_log_raw_medium_t s_raw_msc_medium = {
    .read = im_log_raw_msc_read,
    .write = im_log_raw_msc_write,
    .erase = NULL, /* the card rewrites in place, no erase is needed */
};
#endif /* CONFIG_SDK_LOG_STORAGE_MEDIUM_EMMC || CONFIG_SDK_LOG_STORAGE_MEDIUM_SD */

/* Read the header of a unit: false when it carries no valid header, otherwise
 * the sequence number and the number of text bytes written in it. */
static bool im_log_raw_block_header_get(uint32_t index, uint32_t *seq_out,
                                        uint32_t *used_out)
{
    uint8_t header[IM_LOG_RAW_BLOCK_HEADER];
    uint32_t magic;

    if (s_raw.medium->read(index * s_raw.medium->unit,
                           IM_LOG_RAW_BLOCK_HEADER, header) != IM_OK) {
        return false;
    }

    memcpy(&magic, header, sizeof(magic));
    if (magic != IM_LOG_RAW_BLOCK_MAGIC) {
        return false;
    }

    memcpy(seq_out, header + 4U, sizeof(*seq_out));
    memcpy(used_out, header + 8U, sizeof(*used_out));
    return true;
}

/* Region offset of the current write position. */
static uint32_t im_log_raw_pos(void)
{
    return s_raw.index * s_raw.medium->unit + s_raw.addr;
}

static void im_log_raw_stage_reset(void)
{
    s_raw.staged = 0U;
    s_raw.written = 0U;
}

/* Push staged bytes to the medium. A completed stride block drops the
 * staging, so the next byte starts a new one; a partial block keeps it to be
 * continued or closed later. */
static error_code_t im_log_raw_stage_push(void)
{
    if (s_raw.staged > s_raw.written) {
        if (s_raw.medium->write(s_raw.base + s_raw.written,
                                s_raw.staged - s_raw.written,
                                s_raw.stage + s_raw.written) != IM_OK) {
            return IM_ERR_IO;
        }
        s_raw.written = s_raw.staged;
    }

    if (((s_raw.base + s_raw.staged) % s_raw.medium->stride) == 0U) {
        s_raw.base += s_raw.staged;
        im_log_raw_stage_reset();
    }
    return IM_OK;
}

/* Buffer bytes at the current write position. One medium write never crosses
 * a stride boundary, so log lines are batched into whole NAND pages, NOR
 * pages or card blocks instead of one medium operation per line. */
static error_code_t im_log_raw_stage_write(const uint8_t *data, size_t data_len)
{
    while (data_len > 0U) {
        uint32_t room = s_raw.medium->stride -
                        (im_log_raw_pos() % s_raw.medium->stride);
        size_t chunk = (data_len < (size_t)room) ? data_len : (size_t)room;

        if (s_raw.staged == 0U) {
            s_raw.base = im_log_raw_pos();
        }
        memcpy(s_raw.stage + s_raw.staged, data, chunk);
        s_raw.staged += (uint32_t)chunk;
        s_raw.addr += (uint32_t)chunk;
        data += chunk;
        data_len -= chunk;

        if ((im_log_raw_pos() % s_raw.medium->stride) == 0U) {
            if (im_log_raw_stage_push() != IM_OK) {
                return IM_ERR_IO;
            }
        }
    }
    return IM_OK;
}

/* Stage the 12-byte header of the unit being opened. The header shares a
 * program with the first lines that follow it. */
static error_code_t im_log_raw_header_stage(void)
{
    uint8_t header[IM_LOG_RAW_BLOCK_HEADER];
    uint32_t magic = IM_LOG_RAW_BLOCK_MAGIC;
    uint32_t used = 0U;

    memcpy(header, &magic, sizeof(magic));
    memcpy(header + 4U, &s_raw.seq, sizeof(s_raw.seq));
    memcpy(header + 8U, &used, sizeof(used));

    return im_log_raw_stage_write(header, sizeof(header));
}

/* Rewrite the header of the unit being filled with the number of text bytes
 * that really reached the medium. Rewritable media need it because they have
 * no erased byte to scan for; the value also survives the next reboot. */
static error_code_t im_log_raw_header_store(uint32_t used)
{
    uint8_t header[IM_LOG_RAW_BLOCK_HEADER];
    uint32_t magic = IM_LOG_RAW_BLOCK_MAGIC;

    memcpy(header, &magic, sizeof(magic));
    memcpy(header + 4U, &s_raw.seq, sizeof(s_raw.seq));
    memcpy(header + 8U, &used, sizeof(used));

    return s_raw.medium->write(s_raw.index * s_raw.medium->unit,
                               IM_LOG_RAW_BLOCK_HEADER, header);
}

/* Text bytes of the unit being filled that are on the medium right now. */
static uint32_t im_log_raw_durable(void)
{
    return (s_raw.base + s_raw.written) -
           (s_raw.index * s_raw.medium->unit) - IM_LOG_RAW_BLOCK_HEADER;
}

/* Find the end of the last programmed page prefix. A flush may leave an
 * erased tail in a page and continue in the next one, so an erased tail is
 * followed across page boundaries. A read failure reports UINT32_MAX so the
 * next line retries the scan. */
static uint32_t im_log_raw_scan(uint32_t start, uint32_t end)
{
    uint8_t buf[64];
    uint32_t addr = start;

    while (addr < end) {
        uint32_t page_end = end;
        uint32_t scan = addr;
        uint32_t found = UINT32_MAX;

        /* A flush can leave the rest of a NAND page erased. Later writes
         * resume at the next page, so an erased tail is a hole rather than
         * the end of the unit when the following page carries data. */
        if ((s_raw.medium->align != 0U) && (s_raw.medium->stride != 0U)) {
            uint32_t in_page = addr % s_raw.medium->stride;

            page_end = addr + (s_raw.medium->stride - in_page);
            if (page_end > end) {
                page_end = end;
            }
        }

        while (scan < page_end) {
            uint32_t len = page_end - scan;
            uint32_t index;

            if (len > sizeof(buf)) {
                len = sizeof(buf);
            }

            if (s_raw.medium->read(scan, len, buf) != IM_OK) {
                return UINT32_MAX;
            }

            for (index = 0U; index < len; index++) {
                if (buf[index] == 0xFFU) {
                    found = scan + index;
                    break;
                }
            }
            if (found != UINT32_MAX) {
                break;
            }
            scan += len;
        }

        if (found == UINT32_MAX) {
            addr = page_end;
            continue;
        }
        if ((s_raw.medium->align == 0U) || (page_end >= end)) {
            return found;
        }
        {
            uint8_t probe;

            if (s_raw.medium->read(page_end, 1U, &probe) != IM_OK) {
                return UINT32_MAX;
            }
            if (probe == 0xFFU) {
                return found;
            }
        }
        addr = page_end;
    }

    return end; /* fully written, no byte left in the block */
}

/* Resolve the configured partition name in the Burner partition table and
 * bind the matching medium to the ring. */
static error_code_t im_log_raw_init(void)
{
    uint32_t count;
    uint32_t i;
    uint32_t newest = UINT32_MAX;
    uint32_t newest_seq = 0U;
    uint32_t newest_used = 0U;

#if defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH)
    uint32_t index;

    if (im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT) != IM_OK) {
        return IM_ERR_BUSY;
    }
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    {
        im_sfc_nor_t *nor = im_sfc_device_nor_get(IM_SFC_DEVICE_ID_DEFAULT);
        const im_sfc_nor_partition_t *partition = NULL;

        if (nor == NULL) {
            return IM_ERR_BUSY;
        }

        for (index = 0U; index < nor->partitions.num_partition_info; index++) {
            if (strcmp(nor->partitions.partition[index].name,
                       CONFIG_SDK_LOG_STORAGE_RAW_DEVICE) == 0) {
                partition = &nor->partitions.partition[index];
                break;
            }
        }

        if ((partition == NULL) || (nor->flash_info.erase_size == 0U) ||
            (nor->flash_info.page_size == 0U) ||
            (nor->flash_info.page_size > IM_LOG_RAW_STAGE_MAX) ||
            ((partition->offset % nor->flash_info.erase_size) != 0U) ||
            (partition->size < nor->flash_info.erase_size)) {
            return IM_ERR_UNSUPPORTED;
        }

        s_raw_nor.nor = nor;
        s_raw_nor.base = partition->offset;
        s_raw_nor_medium.unit = nor->flash_info.erase_size;
        s_raw_nor_medium.count = partition->size / nor->flash_info.erase_size;
        s_raw_nor_medium.stride = nor->flash_info.page_size;
        s_raw.medium = &s_raw_nor_medium;
    }
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
    {
        im_sfc_nand_t *nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
        const im_sfc_nand_partition_t *partition = NULL;
        uint32_t block_size;

        if (nand == NULL) {
            return IM_ERR_BUSY;
        }

        for (index = 0U; index < nand->partitions.num_partition_info; index++) {
            if (strcmp(nand->partitions.partition[index].name,
                       CONFIG_SDK_LOG_STORAGE_RAW_DEVICE) == 0) {
                partition = &nand->partitions.partition[index];
                break;
            }
        }

        block_size = nand->flash_info.page_size *
                     nand->flash_info.pages_per_block;
        if ((partition == NULL) || (block_size == 0U) ||
            (nand->flash_info.page_size == 0U) ||
            (nand->flash_info.page_size > IM_LOG_RAW_STAGE_MAX) ||
            ((partition->offset % block_size) != 0U) ||
            (partition->size < block_size)) {
            return IM_ERR_UNSUPPORTED;
        }

        s_raw_nand.nand = nand;
        s_raw_nand.block_size = block_size;
        s_raw_nand.page_size = nand->flash_info.page_size;
        s_raw_nand.first_block = partition->offset / block_size;
        s_raw_nand_medium.unit = block_size;
        s_raw_nand_medium.count = partition->size / block_size;
        s_raw_nand_medium.stride = nand->flash_info.page_size;
        s_raw_nand_medium.align = nand->flash_info.page_size;
        s_raw.medium = &s_raw_nand_medium;
    }
#endif
#else /* CONFIG_SDK_LOG_STORAGE_MEDIUM_EMMC || CONFIG_SDK_LOG_STORAGE_MEDIUM_SD */
    {
        im_msc_device_config_t config;
        im_storage_block_device_t *dev = NULL;
        char name[24];
        uint32_t ctrl;
        uint32_t found = UINT32_MAX;
        uint64_t bytes;
        uint32_t block_size;
        uint32_t unit;
        error_code_t ret;

        /* A card that is still probing is published later; the event closes
         * the gap between the last boot line and the first test line. */
        im_log_raw_msc_listen();

        /* Find the registered controller that carries the selected card. */
        for (ctrl = 0U; ctrl < 4U; ctrl++) {
            if (im_msc_device_registered_config_get(ctrl, &config) != IM_OK) {
                continue;
            }
#if defined(CONFIG_SDK_LOG_STORAGE_MEDIUM_EMMC)
            if (config.type != IM_MSC_DEVICE_EMMC) {
#else
            if (config.type != IM_MSC_DEVICE_SD) {
#endif
                continue;
            }
            found = ctrl;
            break;
        }
        if (found == UINT32_MAX) {
            /* The board may still be registering its controllers. Treat a
             * missing one like a card that has not been probed yet. */
            return IM_ERR_NOT_READY;
        }

        /* Starting an already started controller reports busy. */
        ret = im_msc_device_start(found);
        if ((ret != IM_OK) && (ret != IM_ERR_BUSY)) {
            return IM_ERR_BUSY; /* the card may still be probing */
        }

        (void)snprintf(name, sizeof(name), "mscblk%up%u", (unsigned)found,
                       (unsigned)CONFIG_SDK_LOG_STORAGE_RAW_MSC_PARTITION);
        if (im_storage_block_device_find(name, &dev) != IM_OK) {
            return IM_ERR_BUSY; /* the partition is not published yet */
        }

        block_size = dev->geometry.logical_block_size;
        if ((block_size == 0U) || (block_size > sizeof(s_raw_msc.block))) {
            return IM_ERR_UNSUPPORTED;
        }

        bytes = (uint64_t)dev->geometry.block_count * block_size;
        if (bytes > IM_LOG_RAW_MSC_MAX_BYTES) {
            bytes = IM_LOG_RAW_MSC_MAX_BYTES;
        }
        unit = (uint32_t)(bytes / IM_LOG_RAW_MSC_MAX_UNITS);
        if (unit < IM_LOG_RAW_MSC_UNIT) {
            unit = IM_LOG_RAW_MSC_UNIT;
        }
        unit = (unit + block_size - 1U) / block_size * block_size;

        s_raw_msc.dev = dev;
        s_raw_msc.block_size = block_size;
        s_raw_msc_medium.unit = unit;
        s_raw_msc_medium.count = (uint32_t)(bytes / unit);
        s_raw_msc_medium.stride = block_size;
        if (s_raw_msc_medium.count == 0U) {
            return IM_ERR_UNSUPPORTED;
        }
        s_raw.medium = &s_raw_msc_medium;
    }
#endif

    im_log_raw_stage_reset();
    count = s_raw.medium->count;

    /* The unit with the highest sequence number holds the newest lines, the
     * one after it holds the oldest and is erased next. */
    for (i = 0U; i < count; i++) {
        uint32_t seq;
        uint32_t used;

        if (!im_log_raw_block_header_get(i, &seq, &used)) {
            continue;
        }
        if ((newest == UINT32_MAX) || (seq > newest_seq)) {
            newest = i;
            newest_seq = seq;
            newest_used = used;
        }
    }

    if (newest == UINT32_MAX) {
        /* Blank region: start the ring on its first unit. */
        s_raw.index = 0U;
        s_raw.seq = 1U;
        s_raw.addr = 0U;
        return IM_OK;
    }

    s_raw.index = newest;
    s_raw.seq = newest_seq;
    s_raw.addr = 0U;

    if (s_raw.medium->erase == NULL) {
        /* Rewritable medium: the header carries the filled length. */
        if (newest_used < s_raw.medium->unit - IM_LOG_RAW_BLOCK_HEADER) {
            s_raw.addr = IM_LOG_RAW_BLOCK_HEADER + newest_used;
        }
    } else {
        uint32_t end = (newest + 1U) * s_raw.medium->unit;

        s_raw.addr = im_log_raw_scan(newest * s_raw.medium->unit +
                                         IM_LOG_RAW_BLOCK_HEADER,
                                     end);
        if (s_raw.addr == UINT32_MAX) {
            return IM_ERR_BUSY;
        }
        if (s_raw.addr == end) {
            s_raw.addr = 0U;
        } else {
            s_raw.addr -= newest * s_raw.medium->unit;
            /* Leaving a unit programs a partial page, so a resume point
             * inside a page must not be written again. Resume at the next
             * page instead of dropping the rest of the unit. */
            if ((s_raw.medium->align != 0U) &&
                ((s_raw.addr % s_raw.medium->align) != 0U)) {
                s_raw.addr += s_raw.medium->align -
                              (s_raw.addr % s_raw.medium->align);
            }
            if (s_raw.addr >= s_raw.medium->unit) {
                s_raw.addr = 0U;
            }
        }
    }

    if (s_raw.addr == 0U) {
        /* The newest unit is full: open the next one. */
        s_raw.index = (newest + 1U) % count;
        s_raw.seq = newest_seq + 1U;
    }

    return IM_OK;
}

/* Move to the next unit of the ring, dropping the oldest lines there. */
static void im_log_raw_advance(void)
{
    s_raw.index = (s_raw.index + 1U) % s_raw.medium->count;
    s_raw.seq++;
    s_raw.addr = 0U;
}

/* Open the unit the ring stopped at: its old lines (the oldest in the ring)
 * are erased here and the header of the new round is stamped. */
static error_code_t im_log_raw_block_begin(void)
{
    uint32_t offset = s_raw.index * s_raw.medium->unit;

    if (im_log_raw_stage_push() != IM_OK) {
        return IM_ERR_IO; /* the previous unit keeps the pending batch */
    }
    im_log_raw_stage_reset();

    if ((s_raw.medium->erase != NULL) &&
        (s_raw.medium->erase(offset, s_raw.medium->unit) != IM_OK)) {
        return IM_ERR_IO;
    }

    /* The staged header is written at the position staging starts from, so
     * the unit is opened at its first byte and the header staging itself
     * moves the write position past it. */
    s_raw.addr = 0U;
    return im_log_raw_header_stage();
}

/* A card can be pulled or swapped while the ring holds its position. Forget
 * the cached one so the next line re-reads the device and the unit header
 * instead of appending at an offset that now belongs to another card. Flash
 * keeps its position, the chip cannot be replaced at run time. */
static void im_log_raw_invalidate(void)
{
    /* Flash keeps its unit position across a failed program, so step back to
     * the last byte that really reached the medium instead of leaving a hole
     * the next read would mistake for the end of the unit. */
    if ((s_raw.medium != NULL) && (s_raw.medium->erase != NULL) &&
        (s_raw.status == IM_LOG_RAW_READY) && (s_raw.staged > s_raw.written)) {
        s_raw.addr -= s_raw.staged - s_raw.written;
    }

    im_log_raw_stage_reset();

    if ((s_raw.medium != NULL) && (s_raw.medium->erase == NULL)) {
        s_raw.status = IM_LOG_RAW_NOT_READY;
    }
}

static error_code_t im_log_raw_sink_write(const char *data, size_t data_len)
{
    error_code_t ret;

    if ((data == NULL) || (data_len == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (s_raw.status == IM_LOG_RAW_WAIT_EVENT) {
        return IM_ERR_BUSY;
    }

    if (s_raw.status == IM_LOG_RAW_NOT_READY) {
        ret = im_log_raw_init();
        if (ret == IM_ERR_UNSUPPORTED) {
            s_raw.status = IM_LOG_RAW_OFF;
            return IM_ERR_NO_SPACE;
        }
        if (ret != IM_OK) {
            s_raw.status = IM_LOG_RAW_WAIT_EVENT;
            return IM_ERR_BUSY;
        }
        s_raw.status = IM_LOG_RAW_READY;
    }

    if (s_raw.status == IM_LOG_RAW_OFF) {
        return IM_ERR_NO_SPACE;
    }

    if ((s_raw.addr == 0U) ||
        ((uint64_t)s_raw.addr + data_len > s_raw.medium->unit)) {
        if (s_raw.addr != 0U) {
            /* The line does not fit: the next unit is erased, which drops
             * the oldest lines, and this line opens the new round. */
            im_log_raw_advance();
        }
        if ((uint64_t)IM_LOG_RAW_BLOCK_HEADER + data_len > s_raw.medium->unit) {
            return IM_ERR_NO_SPACE; /* one line cannot exceed a unit */
        }
        if (im_log_raw_block_begin() != IM_OK) {
            uint32_t attempt;

            if (s_raw.medium->erase == NULL) {
                im_log_raw_invalidate(); /* card gone: re-read it next line */
                return IM_ERR_IO;
            }
            /* A unit may refuse to open, e.g. an erase block gone bad on
             * NAND: skip it and retry around the rest of the ring. */
            for (attempt = 1U; attempt < s_raw.medium->count; attempt++) {
                im_log_raw_advance();
                if (im_log_raw_block_begin() == IM_OK) {
                    break;
                }
            }
            if (attempt == s_raw.medium->count) {
                return IM_ERR_IO;
            }
        }
    }

    if (im_log_raw_stage_write((const uint8_t *)data, data_len) != IM_OK) {
        im_log_raw_invalidate();
        return IM_ERR_IO;
    }

    if ((s_raw.medium->erase == NULL) && (s_raw.staged == 0U)) {
        /* The line closed a card block, so the unit header is brought up to
         * date with what really reached the medium. */
        if (im_log_raw_header_store(im_log_raw_durable()) != IM_OK) {
            im_log_raw_invalidate();
            return IM_ERR_IO;
        }
    }

    return IM_OK;
}

/* Push the pending batch to the medium. Cards resume from the fill level in
 * the unit header, which is refreshed here (data first, header second, so a
 * power loss in between loses the batch instead of corrupting the ring).
 * Flash resumes at the first erased byte, so a page left half programed is
 * skipped: the next program starts at the following page, which wastes at
 * most one page of the ring. */
static error_code_t im_log_raw_sink_flush(void)
{
    if ((s_raw.status != IM_LOG_RAW_READY) || (s_raw.staged == 0U)) {
        return IM_OK;
    }

    if (im_log_raw_stage_push() != IM_OK) {
        im_log_raw_invalidate();
        return IM_ERR_IO;
    }

    if (s_raw.medium->erase == NULL) {
        if (im_log_raw_header_store(im_log_raw_durable()) != IM_OK) {
            im_log_raw_invalidate();
            return IM_ERR_IO;
        }
    }

    im_log_raw_stage_reset();

    if (s_raw.medium->align != 0U) {
        uint32_t mask = s_raw.medium->align - 1U;

        s_raw.addr = (s_raw.addr + mask) & ~mask;
    }

    return IM_OK;
}

#endif /* IM_LOG_STORAGE_RAW_ENABLED */
