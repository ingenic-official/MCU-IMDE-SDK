#ifndef IM_AF_CAP_COMMON_H
#define IM_AF_CAP_COMMON_H

#include <os.h>
#include "im_config.h"
#include "../backend/im_af_cap_backend.h"
#include "im_af_cap.h"

#define IM_AF_CAP_MAX_SUBSCRIBERS 8u

typedef struct {
    bool used;
    im_af_cap_frame_cb callback;
    void *user_data;
} im_af_cap_subscriber_t;

/**
 * @brief Cap-side 3A implementation callback table.
 *
 * All callbacks are required. The caller invokes init before processing and
 * deinit once for every successful init, even for a stateless NULL context.
 * On init failure, leave context NULL after cleanup, or return a partial
 * context that the caller must release with deinit.
 */
typedef struct im_af_cap_3a_ops {
    /** @brief Initialize 3A and its cap/loop frame synchronizer. */
    int (*init)(const im_af_pcm_format_t *format,
                const im_af_cap_3a_cfg_t *cfg, void **context);
    /** @brief Synchronize and process one cap/loop frame pair.
     *
     * Input frames are borrowed for the call. On success, cap and loop are
     * replaced with the synchronized pair used for processing. The caller
     * supplies each requested output storage large enough for cap->bytes;
     * either output may be NULL, but not both. */
    int (*process)(void *context, im_af_frame_t *cap,
                   im_af_frame_t *loop, im_af_frame_t *output,
                   im_af_frame_t *output_for_vi);
    /** @brief Read the current HDR hardware gain suggestion, when available. */
    int (*get_hdr_level)(void *context, int *level);
    /** @brief Report the hardware HDR gain level actually applied. */
    int (*set_hdr_applied_level)(void *context, int level);
    /** @brief Reset 3A and its synchronizer, discarding pending state. */
    void (*reset)(void *context, uint32_t reason);
    /** @brief Release a context created by init. */
    void (*deinit)(void *context);
} im_af_cap_3a_ops_t;

/**
 * @brief Get the compiled 3A implementation without allocating a context.
 * @param[out] ops_out Receives a shared, static read-only callback table.
 * @return IM_AF_OK on success, IM_AF_ERR_INVALID_PARAM for a NULL output, or
 * IM_AF_ERR_UNSUPPORTED when 3A is not compiled in (output is set to NULL).
 * @note The table remains valid for the lifetime of the cap session.
 *       The caller creates and releases its context through init/deinit.
 */
#ifdef CONFIG_IMAF_CAP_3A
int im_af_cap_3a_get_ops(const im_af_cap_3a_ops_t **ops_out);
#else
static inline int im_af_cap_3a_get_ops(const im_af_cap_3a_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

/**
 * @brief Internal cap session state.
 */
typedef struct im_af_cap_session {
    im_af_cap_cfg_t cfg;                               /**< Active cap configuration. */
    im_af_cap_backend_t *backend;                      /**< Input backend owned by the session. */
    const im_af_cap_3a_ops_t *audio_3a_ops;     /**< 3A implementation selected at init. */
    void *audio_3a_context;                     /**< Owned by audio_3a_ops until stop. */
    bool audio_3a_initialized;                  /**< 3A init succeeded, even if context is NULL. */
    im_af_stream_state_t stream_state;          /**< Current low-level stream state. */
    uint32_t stream_generation;                 /**< Generation assigned to produced frames. */
    thread_ptr_t work_thread;                   /**< Cap data worker handle. */
    struct mutex lock;                          /**< Protects state and subscribers. */
    bool worker_exited;                         /**< Worker has completed its exit path. */
    bool stop_requested;                        /**< Worker stop was requested. */
    uint32_t volume;                            /**< Logical cap volume, 0..150. */
    bool hw_volume_enabled;                     /**< Hardware volume is active. */
    bool hw_mute_enabled;                       /**< Hardware mute is active. */
    int hdr_applied_level;                       /**< Last applied HDR level. */
    bool hdr_applied_level_valid;                /**< HDR level has been applied. */
    bool muted;                                  /**< Software cap mute state. */
    im_af_cap_subscriber_t subscribers[IM_AF_CAP_MAX_SUBSCRIBERS];
} im_af_cap_session_t;

/**
 * @brief Get the global cap session created by im_af_cap_init.
 * @return The active session, or NULL when no session has been created yet.
 * @note The returned pointer is owned by the cap module and stays valid until
 *       im_af_cap_deinit releases it; callers must not free it. Concurrent
 *       access to session fields still requires the session lock.
 */
im_af_cap_session_t *im_af_cap_session_get(void);
/**
 * @brief Create and start the cap data worker.
 * @param cap Internal cap session.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_proc_start(im_af_cap_session_t *cap);
/**
 * @brief Request worker stop and wait for worker exit.
 * @param cap Internal cap session.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_proc_stop(im_af_cap_session_t *cap);

/**
 * @brief Allocate cap worker buffers and related data resources.
 * @param cap Internal cap session.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_proc_init(im_af_cap_session_t *cap);
/**
 * @brief Release cap worker buffers and data resources.
 * @param cap Internal cap session.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_proc_deinit(im_af_cap_session_t *cap);

#endif /* IM_AF_CAP_COMMON_H */
