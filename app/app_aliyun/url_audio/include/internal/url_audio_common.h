/**
 * @file url_audio_common.h
 * @brief Logging, task settings, and default limits for URL audio playback.
 */

#ifndef IM_URL_AUDIO_COMMON_H
#define IM_URL_AUDIO_COMMON_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "im_log.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#define URL_AUDIO_LOG_TAG "[url_audio] "
#define URL_AUDIO_LOG_I(fmt, args...) IM_LOGD(URL_AUDIO_LOG_TAG fmt "\n", ##args)
#define URL_AUDIO_LOG_W(fmt, args...) IM_LOGW(URL_AUDIO_LOG_TAG fmt "\n", ##args)
#define URL_AUDIO_LOG_E(fmt, args...) IM_LOGE(URL_AUDIO_LOG_TAG fmt "\n", ##args)
#define URL_AUDIO_LOG_D(fmt, args...) IM_LOGD(URL_AUDIO_LOG_TAG fmt "\n", ##args)

/** @brief Default capacity for buffered MP3 data, in bytes. */
#define URL_AUDIO_RINGBUF_SIZE              (16 * 1024)
#define URL_AUDIO_HTTP_READ_SIZE            (4 * 1024)
#define URL_AUDIO_HTTP_RAW_BUFFER_SIZE      (4 * 1024)
#define URL_AUDIO_HTTP_REQUEST_BUFFER_SIZE  1024
#define URL_AUDIO_HTTP_HEADER_LINE_MAX      1024
#define URL_AUDIO_HTTP_URL_MAX_LEN          1024
#define URL_AUDIO_HTTP_HOST_MAX_LEN         256
#define URL_AUDIO_HTTP_PORT_MAX_LEN         8
#define URL_AUDIO_HTTP_PATH_MAX_LEN         768
/** @brief Maximum number of redirects followed per request. */
#define URL_AUDIO_HTTP_MAX_REDIRECTS        3

#define URL_AUDIO_TASK_PRIORITY_HTTP        5
#define URL_AUDIO_TASK_PRIORITY_SUBMIT      6
#define URL_AUDIO_TASK_STACK_HTTP           (128 * 1024)
#define URL_AUDIO_TASK_STACK_SUBMIT        (128 * 1024)
/** @brief Convert a task stack size from bytes to FreeRTOS stack words. */
#define URL_AUDIO_TASK_STACK_WORDS(bytes)   ((bytes) / sizeof(StackType_t))

#define URL_AUDIO_HTTP_READ_TIMEOUT_MS      25000
#define URL_AUDIO_HTTP_WRITE_TIMEOUT_MS     25000
#define URL_AUDIO_RINGBUF_WAIT_SLICE_MS     10
#define URL_AUDIO_RINGBUF_WRITE_TIMEOUT_MS  1000
#define URL_AUDIO_RINGBUF_READ_TIMEOUT_MS   500
/** @brief Maximum wait for the playback tasks to exit, in milliseconds. */
#define URL_AUDIO_TASK_STOP_WAIT_MS         2000

#define URL_AUDIO_HTTP_USER_AGENT           "fpga-url-audio/2.0"
#define URL_AUDIO_HTTP_STATUS_OK            200
#define URL_AUDIO_HTTP_STATUS_PARTIAL       206
#define URL_AUDIO_SERVICE_NAME              "url_audio_service"

#endif
