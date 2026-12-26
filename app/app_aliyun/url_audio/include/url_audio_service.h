/**
 * @file url_audio_service.h
 * @brief Public API for streaming MP3 audio from a URL.
 */
#ifndef IM_URL_AUDIO_SERVICE_H
#define IM_URL_AUDIO_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_af_player.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Pluggable HTTP client interface for the URL audio service.
 *
 * To replace the default transport, supply the required callbacks.
 */
typedef struct {
    void *handle; /**< Client context passed unchanged to each callback. */
    /** @brief Open the URL and make its response body available for reading.
     * This callback is required.
     * Return a nonnegative value on success or a negative value on error.
     */
    int (*open_fn)(void *handle, const char *url);
    /** @brief Read up to @c len body bytes into @c buf.
     * This callback is required.
     * Return the byte count, zero at end of stream, or a negative value on error.
     */
    int (*read_fn)(void *handle, uint8_t *buf, size_t len);
    /** @brief Close the connection and release its resources, including after a failed open.
     * This callback is optional. Its return value is ignored.
     */
    int (*close_fn)(void *handle);
    /** @brief Return the content length in bytes, or a negative value if unknown.
     * This callback is optional.
     */
    int (*get_content_length_fn)(void *handle);
} url_audio_http_client_if_t;

/** @brief How to interrupt playback when higher-priority audio takes over. */
typedef enum {
    URL_AUDIO_INTERRUPT_STOP = 0, /**< Stop the current playback. */
    URL_AUDIO_INTERRUPT_PAUSE, /**< Pause the current playback so it can be resumed. */
} url_audio_interrupt_policy_t;

/** @brief Bit flags describing why a pending URL cannot start. */
typedef enum {
    URL_AUDIO_BLOCK_NONE = 0, /**< No active block reasons. */
    URL_AUDIO_BLOCK_FOCUS = 1u << 0, /**< Audio focus is unavailable. */
    URL_AUDIO_BLOCK_RESOURCE = 1u << 1, /**< A required playback resource is unavailable. */
    URL_AUDIO_BLOCK_USER = 1u << 2, /**< The user or application has blocked playback. */
} url_audio_block_reason_t;

/** @brief Observable states of the URL audio service. */
typedef enum {
    URL_AUDIO_SERVICE_IDLE = 0, /**< The service is initialized and has not started playback. */
    URL_AUDIO_SERVICE_WAIT_START, /**< A pending URL is waiting for all block reasons to clear. */
    URL_AUDIO_SERVICE_RUNNING, /**< The URL playback pipeline is running. */
    URL_AUDIO_SERVICE_PAUSED, /**< The current playback is paused. */
    URL_AUDIO_SERVICE_STOPPED, /**< Playback was stopped. */
    URL_AUDIO_SERVICE_FINISHED, /**< The pipeline finished; the player may still be draining. */
    URL_AUDIO_SERVICE_ERROR, /**< Playback could not start or the pipeline failed. */
} url_audio_service_state_t;

/** @brief Parameters for a single URL playback request. */
typedef struct {
    const char *url; /**< Nonempty, null-terminated URL to play. The service copies it during
                         * @ref url_audio_service_submit, so it only needs to be valid for that call.
                         */
    url_audio_interrupt_policy_t interrupt_policy; /**< Policy to use when higher-priority audio interrupts playback. */
} url_audio_service_request_t;

/** @brief Player resource configuration for URL playback. */
typedef struct {
    const char *name; /**< Player name for logging and resource identification. Use NULL for the
                          * default name. A supplied name must remain valid until service destruction.
                          */
    im_af_player_priority_t priority; /**< Scheduling priority for a player created by the service. */
    im_af_player_handle_t handle; /**< Caller-supplied player handle, or IM_AF_PLAYER_INVALID_HANDLE
                                       * when the service creates its own player.
                                       */
    bool external_handle; /**< If true, use the caller's handle without taking ownership. If false,
                               * create the player internally.
                               */
} url_audio_service_player_cfg_t;

/** @brief Buffering, HTTP transport, and player settings for the service. */
typedef struct {
    uint32_t ringbuf_size; /**< Capacity in bytes for downloaded MP3 data awaiting delivery to the
                               * player. Larger buffers absorb more network jitter but use more memory.
                               * Use zero for the default capacity.
                               */
    uint32_t write_timeout_ms; /**< Timeout in milliseconds for writes to the player and the
                                    * download ring buffer. Use zero for the default timeout.
                                    */
    url_audio_http_client_if_t *http_client; /**< HTTP transport interface, or NULL for the default.
                                                  * A custom interface and its context must remain
                                                  * valid until service destruction.
                                                  */
    url_audio_service_player_cfg_t player; /**< Player configuration for URL playback. */
} url_audio_service_cfg_t;

/** @brief Opaque URL audio service handle. */
typedef struct url_audio_service url_audio_service_t;

/**
 * @brief Fill a configuration with the service defaults before overriding individual settings.
 * @param[out] cfg Configuration to initialize. NULL is ignored.
 */
void url_audio_service_fill_default_cfg(url_audio_service_cfg_t *cfg);
/**
 * @brief Create a URL audio service instance.
 * @param[in] cfg Configuration to use, or NULL for the defaults.
 * @return The new service handle, or NULL on failure.
 */
url_audio_service_t *url_audio_service_create(const url_audio_service_cfg_t *cfg);
/**
 * @brief Stop playback and destroy a URL audio service instance.
 * @param[in] service Service to destroy. NULL is ignored.
 */
void url_audio_service_destroy(url_audio_service_t *service);

/**
 * @brief Submit a new URL playback request, replacing any pending request.
 *
 * If blocked, the service saves the request for later. Otherwise it stops any
 * current playback and starts the new request asynchronously.
 *
 * @param[in] service Service to use.
 * @param[in] request Playback request. The URL is copied before the call returns.
 * @retval 0 Playback started or the request was queued.
 * @retval -1 Invalid input or failure to start playback.
 */
int url_audio_service_submit(url_audio_service_t *service,
                             const url_audio_service_request_t *request);
/**
 * @brief Pause the current playback if it is running.
 * @param[in] service Service to use.
 * @return Zero on success, or a nonzero error code.
 */
int url_audio_service_pause(url_audio_service_t *service);
/**
 * @brief Resume the current playback if it is paused.
 * @note The block mask is not checked for an explicit resume.
 * @param[in] service Service to use.
 * @return Zero on success, or a nonzero error code.
 */
int url_audio_service_resume(url_audio_service_t *service);
/**
 * @brief Stop the current playback and discard any pending request.
 * @param[in] service Service to use.
 * @retval 0 The stop request was processed.
 * @retval -1 Invalid service or failure to acquire the service lock.
 */
int url_audio_service_stop(url_audio_service_t *service);
/**
 * @brief Apply the current request's interruption policy immediately if playback is running.
 * @param[in] service Service to use.
 * @return Zero if the policy was applied or playback was not running, or a nonzero error code.
 */
int url_audio_service_interrupt(url_audio_service_t *service);
/**
 * @brief Add block reasons to prevent pending or newly submitted requests from starting.
 * @note This does not pause or stop current playback.
 * @param[in] service Service to use.
 * @param[in] reason_mask Bitwise OR of the @ref url_audio_block_reason_t flags to add.
 * @retval 0 The block mask was updated.
 * @retval -1 Invalid service or failure to acquire the service lock.
 */
int url_audio_service_block(url_audio_service_t *service, uint32_t reason_mask);
/**
 * @brief Clear block reasons and start any pending request if none remain.
 * @note This does not automatically resume paused playback.
 * @param[in] service Service to use.
 * @param[in] reason_mask Bitwise OR of the @ref url_audio_block_reason_t flags to clear.
 * @retval 0 The block mask was updated and any required start succeeded.
 * @retval -1 Invalid service, failure to acquire the service lock, or failure to start playback.
 */
int url_audio_service_unblock(url_audio_service_t *service, uint32_t reason_mask);
/**
 * @brief Get the current service state after checking the playback pipeline.
 * @param[in] service Service to query.
 * @return The current state, or @ref URL_AUDIO_SERVICE_ERROR if the service cannot be queried.
 */
url_audio_service_state_t url_audio_service_get_state(url_audio_service_t *service);
/**
 * @brief Wait for the playback pipeline to finish and the player to drain.
 * @note Stopping playback does not end this wait.
 * @param[in] service Service to wait on.
 * @param[in] timeout_ms Timeout in milliseconds, or zero to wait without a timeout.
 * @retval 0 The pipeline finished and the player drained.
 * @retval -1 The service is invalid or reports an error.
 * @retval -2 The wait timed out.
 */
int url_audio_service_wait_finish(url_audio_service_t *service, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif
