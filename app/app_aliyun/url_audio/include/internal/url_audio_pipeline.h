/**
 * @file url_audio_pipeline.h
 * @brief Download and submit MP3 data to a playback sink.
 */

#ifndef IM_URL_AUDIO_PIPELINE_H
#define IM_URL_AUDIO_PIPELINE_H

#include <stdbool.h>
#include <stdint.h>

#include "internal/url_audio_ringbuf.h"
#include "internal/url_audio_transport_http.h"

/**
 * @brief Consume a block of downloaded MP3 data.
 * @param[in] data MP3 data, valid only during the call.
 * @param[in] bytes Number of bytes available.
 * @param[in] user_data Caller-provided callback context.
 * @return 0 if the block was accepted; nonzero to fail the pipeline.
 */
typedef int (*url_audio_pipeline_data_cb)(const uint8_t *data,
                                           size_t bytes,
                                           void *user_data);

/** @brief State of the MP3 download and submission pipeline. */
typedef enum {
    URL_AUDIO_PIPELINE_IDLE = 0, /**< No request is active. */
    URL_AUDIO_PIPELINE_CONNECTING, /**< The HTTP connection is opening. */
    URL_AUDIO_PIPELINE_DOWNLOADING, /**< Download and data submission are in progress. */
    URL_AUDIO_PIPELINE_PAUSED, /**< Download and data submission are paused. */
    URL_AUDIO_PIPELINE_ERROR, /**< A download or submission step failed. */
    URL_AUDIO_PIPELINE_FINISHED, /**< All downloaded data was submitted. */
} url_audio_pipeline_state_t;

/** @brief Byte counters for the current pipeline request. */
typedef struct {
    uint32_t downloaded_bytes; /**< Bytes downloaded from the HTTP response. */
    uint32_t submitted_bytes; /**< Bytes accepted by the playback callback. */
} url_audio_pipeline_stats_t;

/** @brief Buffering settings for the pipeline. */
typedef struct {
    uint32_t ringbuf_size; /**< Buffer capacity in bytes; zero selects the default. */
    uint32_t write_timeout_ms; /**< Buffer write timeout in milliseconds; zero selects the default. */
} url_audio_pipeline_cfg_t;

/** @brief Pipeline context with download and submission tasks. */
typedef struct {
    url_audio_pipeline_cfg_t cfg;
    url_audio_ringbuf_t ringbuf;
    volatile url_audio_pipeline_state_t state;
    volatile bool running; /**< True while the tasks should process data; false to stop. */
    volatile bool paused; /**< True while the tasks should wait; false to process data. */
    volatile bool download_finished; /**< True after a successful download; false until then. */

    uint32_t total_downloaded;
    uint32_t total_submitted;

    url_audio_http_client_if_t *http_client;
    url_audio_pipeline_data_cb data_cb;
    void *data_user_data;

    TaskHandle_t http_task;
    TaskHandle_t submit_task;
    char *url;
} url_audio_pipeline_t;

/**
 * @brief Set the default ring buffer capacity and write timeout.
 * @param[out] cfg Configuration to initialize. NULL is ignored.
 */
void url_audio_pipeline_fill_default_cfg(url_audio_pipeline_cfg_t *cfg);
/**
 * @brief Initialize the pipeline and allocate its ring buffer.
 * @param[out] pipeline Pipeline context to initialize.
 * @param[in] cfg Buffer settings, or NULL for defaults.
 * @return 0 on success; -1 on failure.
 */
int url_audio_pipeline_init(url_audio_pipeline_t *pipeline,
                            const url_audio_pipeline_cfg_t *cfg);
/**
 * @brief Select the HTTP client for subsequent playback.
 * @param[in,out] pipeline Initialized pipeline.
 * @param[in] client Client interface, which must remain valid while in use.
 */
void url_audio_pipeline_set_http_client(url_audio_pipeline_t *pipeline,
                                        url_audio_http_client_if_t *client);
/**
 * @brief Start the download and data submission tasks.
 * @param[in,out] pipeline Initialized pipeline with an HTTP client.
 * @param[in] url Audio URL, copied before this call returns.
 * @param[in] data_cb Callback that accepts downloaded MP3 blocks.
 * @param[in] data_user_data Context passed to @p data_cb.
 * @return 0 if both tasks started; -1 on failure.
 */
int url_audio_pipeline_start(url_audio_pipeline_t *pipeline,
                             const char *url,
                             url_audio_pipeline_data_cb data_cb,
                             void *data_user_data);
/**
 * @brief Signal the pipeline tasks to stop without waiting for them to exit.
 * @param[in,out] pipeline Pipeline to stop. NULL is ignored.
 */
void url_audio_pipeline_stop(url_audio_pipeline_t *pipeline);
/**
 * @brief Pause downloading and delivering data.
 * @param[in,out] pipeline Running pipeline.
 * @return 0 on success; -1 if the pipeline is invalid or not running.
 */
int url_audio_pipeline_pause(url_audio_pipeline_t *pipeline);
/**
 * @brief Resume downloading and delivering data.
 * @param[in,out] pipeline Running pipeline.
 * @return 0 on success; -1 if the pipeline is invalid or not running.
 */
int url_audio_pipeline_resume(url_audio_pipeline_t *pipeline);
/**
 * @brief Read the current pipeline state.
 * @param[in] pipeline Pipeline to query.
 * @return The current state, or @ref URL_AUDIO_PIPELINE_ERROR for NULL.
 */
url_audio_pipeline_state_t url_audio_pipeline_get_state(const url_audio_pipeline_t *pipeline);
/**
 * @brief Read the download and submission counters.
 * @param[in] pipeline Pipeline to query.
 * @param[out] stats Destination for the counters.
 */
void url_audio_pipeline_get_stats(const url_audio_pipeline_t *pipeline,
                                  url_audio_pipeline_stats_t *stats);
/**
 * @brief Stop the pipeline and release resources after both tasks exit.
 * @param[in,out] pipeline Pipeline to release. NULL is ignored.
 * @note Resources are retained if the tasks do not exit before the shutdown timeout.
 */
void url_audio_pipeline_deinit(url_audio_pipeline_t *pipeline);

#endif
