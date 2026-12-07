/**
 * @file im_log.h
 * @brief Common logging framework API.
 *
 * The logger is not interrupt safe and IM_LOG*() must not be called from
 * interrupt context: a line is formatted into a buffer on the caller stack,
 * the formatted queue is serialized through the backend lock, and the storage
 * sink enters DFS or the medium driver, which take locks and wait for the
 * device. Interrupt handlers that need to record an event should set a flag or
 * counter instead and log it from task or super-loop context.
 */
#ifndef IM_LOG_H
#define IM_LOG_H

#include <stdarg.h>

#include "im_error.h"
#include "im_types.h"

#ifdef __has_include
#if __has_include("im_config.h")
#include "im_config.h"
#endif
#endif

#define IM_LOG_LEVEL_ASSERT_VALUE   0
#define IM_LOG_LEVEL_ERROR_VALUE    1
#define IM_LOG_LEVEL_WARN_VALUE     2
#define IM_LOG_LEVEL_INFO_VALUE     3
#define IM_LOG_LEVEL_DEBUG_VALUE    4
#define IM_LOG_LEVEL_VERBOSE_VALUE  5

#ifndef CONFIG_SDK_LOG_COMPILETIME_LEVEL
#define CONFIG_SDK_LOG_COMPILETIME_LEVEL IM_LOG_LEVEL_INFO_VALUE
#endif

#ifndef CONFIG_SDK_LOG_LINE_BUFFER_SIZE
#define CONFIG_SDK_LOG_LINE_BUFFER_SIZE 512U
#endif

#ifndef CONFIG_SDK_LOG_QUEUE_DEPTH
#define CONFIG_SDK_LOG_QUEUE_DEPTH 64U
#endif

#ifndef CONFIG_SDK_LOG_INCLUDE_FUNCTION
#define CONFIG_SDK_LOG_INCLUDE_FUNCTION 0
#endif

#ifndef CONFIG_SDK_LOG_TIMESTAMP_SEC_US
#define CONFIG_SDK_LOG_TIMESTAMP_SEC_US 0
#endif

#ifndef CONFIG_SDK_LOG_TIMESTAMP_HHMMSS_US
#define CONFIG_SDK_LOG_TIMESTAMP_HHMMSS_US 0
#endif

#ifndef IM_LOG_COMPILETIME_LEVEL
#define IM_LOG_COMPILETIME_LEVEL CONFIG_SDK_LOG_COMPILETIME_LEVEL
#endif

#ifndef IM_LOG_LINE_BUFFER_SIZE
#define IM_LOG_LINE_BUFFER_SIZE CONFIG_SDK_LOG_LINE_BUFFER_SIZE
#endif

#ifndef IM_LOG_QUEUE_DEPTH
#define IM_LOG_QUEUE_DEPTH CONFIG_SDK_LOG_QUEUE_DEPTH
#endif

#ifndef IM_LOG_LINE_ENDING
#define IM_LOG_LINE_ENDING "\r\n"
#endif

#ifndef IM_LOG_TRUNCATED_SUFFIX
#define IM_LOG_TRUNCATED_SUFFIX "...[TRUNC]" IM_LOG_LINE_ENDING
#endif

#ifndef IM_LOG_INCLUDE_FUNCTION
#define IM_LOG_INCLUDE_FUNCTION CONFIG_SDK_LOG_INCLUDE_FUNCTION
#endif

#ifndef IM_LOG_SOURCE_FILE
#if defined(__FILE_NAME__)
#define IM_LOG_SOURCE_FILE __FILE_NAME__
#else
#define IM_LOG_SOURCE_FILE __FILE__
#endif
#endif

#if (IM_LOG_COMPILETIME_LEVEL < IM_LOG_LEVEL_ASSERT_VALUE) || \
    (IM_LOG_COMPILETIME_LEVEL > IM_LOG_LEVEL_VERBOSE_VALUE)
#error "IM_LOG_COMPILETIME_LEVEL must be in range 0..5"
#endif

#if IM_LOG_LINE_BUFFER_SIZE < 2U
#error "IM_LOG_LINE_BUFFER_SIZE must be at least 2"
#endif

#if IM_LOG_QUEUE_DEPTH < 1U
#error "IM_LOG_QUEUE_DEPTH must be at least 1"
#endif

#if defined(__GNUC__) || defined(__clang__)
#define IM_LOG_PRINTF_ATTRIBUTE(format_index, first_arg_index) \
    __attribute__((format(printf, format_index, first_arg_index)))
#else
#define IM_LOG_PRINTF_ATTRIBUTE(format_index, first_arg_index)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IM_LOG_LEVEL_ASSERT = IM_LOG_LEVEL_ASSERT_VALUE,
    IM_LOG_LEVEL_ERROR = IM_LOG_LEVEL_ERROR_VALUE,
    IM_LOG_LEVEL_WARN = IM_LOG_LEVEL_WARN_VALUE,
    IM_LOG_LEVEL_INFO = IM_LOG_LEVEL_INFO_VALUE,
    IM_LOG_LEVEL_DEBUG = IM_LOG_LEVEL_DEBUG_VALUE,
    IM_LOG_LEVEL_VERBOSE = IM_LOG_LEVEL_VERBOSE_VALUE,
} im_log_level_t;

typedef uint64_t (*im_log_get_timestamp_fn_t)(void *user_ctx);
typedef error_code_t (*im_log_output_fn_t)(const char *data,
                                           size_t data_len,
                                           void *user_ctx);
typedef void (*im_log_lock_fn_t)(void *user_ctx);
typedef void (*im_log_unlock_fn_t)(void *user_ctx);

typedef struct {
    im_log_output_fn_t output;
    im_log_get_timestamp_fn_t get_timestamp;
    im_log_lock_fn_t lock;
    im_log_unlock_fn_t unlock;
    void *user_ctx;
} im_log_backend_t;

/**
 * @brief Install a log backend.
 * @param backend Backend callbacks and user context.
 * @return IM_OK on success, otherwise an error code.
 * @note Backends should return IM_OK only after fully accepting one line.
 *       IM_ERR_BUSY keeps the line queued for a later retry.
 *       Missing timestamp callbacks fall back to the weak timestamp hook.
 *       Missing lock callbacks default to no-op; logger drain already serializes
 *       log backend output.
 */
error_code_t im_log_set_backend(const im_log_backend_t *backend);

/**
 * @brief Restore the weak default backend hooks.
 * @note Until a board or application installs a real backend, log output
 *       attempts are treated as rejected and counted through
 *       im_log_get_dropped_count().
 */
void im_log_reset_backend(void);

/**
 * @brief Set the runtime log level.
 * @param level New runtime level.
 * @note The runtime level is clamped by IM_LOG_COMPILETIME_LEVEL.
 */
void im_log_set_level(im_log_level_t level);

/**
 * @brief Get the current runtime log level.
 * @return Current runtime log level.
 */
im_log_level_t im_log_get_level(void);

/**
 * @brief Enable or disable formatted log output globally.
 * @param is_enabled true to enable logs, false to disable logs.
 */
void im_log_set_enabled(bool is_enabled);

/**
 * @brief Query whether formatted log output is enabled globally.
 * @return true when logs are enabled.
 */
bool im_log_is_enabled(void);

/**
 * @brief Get the number of lines not delivered to every selected output path.
 * @return Accumulated dropped-line count.
 * @note Counts queue overflow and lines consumed after a terminal failure on
 *       the serial or storage path.
 */
uint32_t im_log_get_dropped_count(void);

/**
 * @brief Check whether a log level passes both compile-time and runtime filters.
 * @param level Log level to evaluate.
 * @return true when the log should be emitted.
 */
bool im_log_should_output(im_log_level_t level);

/**
 * @brief Write a formatted log line.
 * @param level Log level.
 * @param file Source file path.
 * @param line Source line number.
 * @param function Source function name.
 * @param format printf-style format string interpreted by the toolchain snprintf implementation.
 * @note The logger guarantees a trailing IM_LOG_LINE_ENDING. Overlong lines are truncated and
 *       terminated with IM_LOG_TRUNCATED_SUFFIX instead of silently dropping the newline.
 */
void im_log_write(im_log_level_t level,
                   const char *file,
                   uint32_t line,
                   const char *function,
                   const char *format,
                   ...) IM_LOG_PRINTF_ATTRIBUTE(5, 6);

/**
 * @brief Write a formatted log line with a va_list.
 * @param level Log level.
 * @param file Source file path.
 * @param line Source line number.
 * @param function Source function name.
 * @param format printf-style format string interpreted by the toolchain snprintf implementation.
 * @param args Variable argument list.
 */
void im_log_vwrite(im_log_level_t level,
                    const char *file,
                    uint32_t line,
                    const char *function,
                    const char *format,
                    va_list args) IM_LOG_PRINTF_ATTRIBUTE(5, 0);

/**
 * @brief Ask the logger to retry queued lines after the backend becomes writable again.
 * @note Async backends and the storage init path call this once a filesystem or
 *       raw partition is usable. Lines logged before that point are kept in the
 *       startup queue and written in order here.
 */
void im_log_notify_backend_ready(void);

/**
 * @brief Push buffered log data out to the storage sink.
 * @return IM_OK when every selected output path completed and the storage
 *         sink flushed; IM_ERR_BUSY when a path still has queued lines.
 * @note fsync()s the log file with the file backend; with the raw backend it
 *       programs the batch still held in RAM and refreshes the unit header on
 *       eMMC/SD, so a NAND page already programed is never programed twice.
 *       Call it at key points before a reset or power loss. Without a storage
 *       sink it returns IM_OK; with a selected sink not ready yet, queued
 *       lines make it return IM_ERR_BUSY.
 */
error_code_t im_log_flush(void);

/**
 * @brief Convert a log level to its uppercase text name.
 * @param level Log level.
 * @return Uppercase log level name.
 */
const char *im_log_level_name(im_log_level_t level);

/**
 * @brief Extract the file name from a source path.
 * @param path Full source path.
 * @return Base file name.
 */
const char *im_log_file_name(const char *path);

#define IM_LOG_INTERNAL_WRITE(level, format, ...) \
    do { \
        if (im_log_should_output(level)) { \
            im_log_write(level, \
                         IM_LOG_SOURCE_FILE, \
                         (uint32_t)__LINE__, \
                         __func__, \
                         format, \
                         ##__VA_ARGS__); \
        } \
    } while (0)

#if IM_LOG_COMPILETIME_LEVEL >= IM_LOG_LEVEL_ASSERT_VALUE
#define IM_LOGA(format, ...) \
    IM_LOG_INTERNAL_WRITE(IM_LOG_LEVEL_ASSERT, format, ##__VA_ARGS__)
#else
#define IM_LOGA(...) ((void)0)
#endif

#if IM_LOG_COMPILETIME_LEVEL >= IM_LOG_LEVEL_ERROR_VALUE
#define IM_LOGE(format, ...) \
    IM_LOG_INTERNAL_WRITE(IM_LOG_LEVEL_ERROR, format, ##__VA_ARGS__)
#else
#define IM_LOGE(...) ((void)0)
#endif

#if IM_LOG_COMPILETIME_LEVEL >= IM_LOG_LEVEL_WARN_VALUE
#define IM_LOGW(format, ...) \
    IM_LOG_INTERNAL_WRITE(IM_LOG_LEVEL_WARN, format, ##__VA_ARGS__)
#else
#define IM_LOGW(...) ((void)0)
#endif

#if IM_LOG_COMPILETIME_LEVEL >= IM_LOG_LEVEL_INFO_VALUE
#define IM_LOGI(format, ...) \
    IM_LOG_INTERNAL_WRITE(IM_LOG_LEVEL_INFO, format, ##__VA_ARGS__)
#else
#define IM_LOGI(...) ((void)0)
#endif

#if IM_LOG_COMPILETIME_LEVEL >= IM_LOG_LEVEL_DEBUG_VALUE
#define IM_LOGD(format, ...) \
    IM_LOG_INTERNAL_WRITE(IM_LOG_LEVEL_DEBUG, format, ##__VA_ARGS__)
#else
#define IM_LOGD(...) ((void)0)
#endif

#if IM_LOG_COMPILETIME_LEVEL >= IM_LOG_LEVEL_VERBOSE_VALUE
#define IM_LOGV(format, ...) \
    IM_LOG_INTERNAL_WRITE(IM_LOG_LEVEL_VERBOSE, format, ##__VA_ARGS__)
#else
#define IM_LOGV(...) ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* IM_LOG_H */
