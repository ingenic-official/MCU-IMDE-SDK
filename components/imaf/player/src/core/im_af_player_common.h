#ifndef IM_AF_PLAYER_COMMON_H
#define IM_AF_PLAYER_COMMON_H

#include <im_config.h>
#include <os.h>
#include <stdbool.h>
#include <stdint.h>
#include "../backend/im_af_player_backend.h"
#include "../source/im_af_player_source.h"
#include "im_af_player.h"
#include "im_af_decoder.h"
#include "im_af_format_convert.h"

#define IM_AF_PLAYER_MAX_TASKS 4u
#define IM_AF_PLAYER_WORKER_PERIOD_MS 10u
#define IM_AF_PLAYER_STREAM_BUFFER_MS 2000u
#define IM_AF_PLAYER_OUTPUT_BUFFER_MS 100u
#define IM_AF_PLAYER_OUTPUT_PERIOD_MS 10u
#define IM_AF_PLAYER_WRITE_TIMEOUT_PERIODS 2u
#define IM_AF_PLAYER_ENCODED_BUFFER_BYTES (16u * 1024u)

typedef im_af_decoder_t im_af_player_decoder_t;
typedef struct im_af_player_task im_af_player_task_t;

/** Decoder module: start is called with the player lock held. stop is called
 * without it, requests worker termination and waits until the decoder releases sources.
 * destroy is only called after stop, including failed-start cleanup. */
typedef struct {
    int (*create)(im_af_decoder_type_t decoder_type,
                  const im_af_decoder_config_t *config,
                  im_af_decoder_t **decoder_out);
    void (*destroy)(im_af_player_decoder_t *decoder);
    int (*start)(im_af_player_task_t *task);
    void (*stop)(im_af_player_task_t *task);
} im_af_player_decoder_runtime_ops_t;

/** @brief One mix input; samples cover the full output period, padded with silence.
 * current_gain_q8_8 is caller-owned ramp state, updated once per process call. */
typedef struct {
    const int16_t *samples;
    im_af_player_task_mix_cfg_t cfg;
    uint16_t gain_q8_8;
    uint16_t current_gain_q8_8;
    bool muted;
} im_af_player_mix_input_t;

typedef struct {
    int (*init)(const im_af_pcm_format_t *output_format, void **context_out);
    /** Called with the player lock held; starts shared mix and task feeder. */
    int (*start)(void *context, im_af_player_task_t *task);
    /** Mix at most IM_AF_PLAYER_MAX_TASKS inputs into frames of S16LE output.
     * The caller supplies frames * channels samples of output storage.
     * duck_active remains true across temporary prompt queue underruns. */
    int (*process)(void *context, im_af_player_mix_input_t *inputs,
                   uint32_t input_count, void *output, uint32_t frames,
                   bool duck_active);
    /** Called without the player lock; waits for shared worker and closes backend.
     * All input tasks must be closed before stop, then deinit is safe. */
    void (*stop)(void *context);
    void (*deinit)(void *context);
    /** Called without the player lock before exclusive backend acquisition. */
    void (*suspend_shared)(void *context);
} im_af_player_mix_ops_t;

/**
 * @brief Internal state owned by one player handle.
 */
struct im_af_player_task {
    bool in_use;                            /**< Slot is allocated to a public handle. */
    bool worker_exited;                     /**< Worker will no longer access this task. */
    bool stop_requested;                    /**< Asynchronous stop was requested. */
    bool close_requested;                   /**< Release the handle after workers finish. */
    bool pause_requested;                   /**< Asynchronous pause was requested. */
    bool eos_requested;                     /**< Live input has been marked end-of-stream. */
    bool is_file;                           /**< Encoded or PCM input is file-backed. */
    bool backend_started;                   /**< Backend is currently started by this task. */
    bool hw_volume_enabled;                 /**< Task backend volume is active. */
    bool hw_mute_enabled;                   /**< Task backend mute is active. */
    bool resume_pending;                    /**< Focus was reacquired after interruption. */
    bool decoder_worker_exited;             /**< Decoder will no longer access this task. */
    bool decoder_error;                     /**< Encoded input failed to decode. */
    bool source_done;                       /**< Source worker reached end-of-input. */
    bool mix_complete_notified;             /**< Mixer delivered completion once. */
    bool auto_close_pending;                /**< Terminal task awaits automatic release. */
    bool mix_in_use;                        /**< Mixer holds this task for one output iteration. */
    bool mix_muted;                         /**< Software mute for a mixable input. */
    uint16_t mix_gain_q8_8;                 /**< Current software gain. */
    uint16_t mix_duck_gain_q8_8;            /**< Smoothed gain currently applied. */
    uint16_t generation;                    /**< Generation used to reject stale handles. */
    uint8_t io_recovery_count;              /**< Consecutive output IO recoveries. */
    im_af_player_handle_t handle;           /**< Public handle for this task slot. */
    im_af_player_task_state_t state;        /**< Current task lifecycle state. */
    im_af_player_priority_t pri;            /**< Scheduler priority copied from attributes. */
    im_af_player_task_cfg_t task_cfg;       /**< User-supplied task configuration. */
    char name[32];                          /**< Stable storage for the worker name. */
    im_af_pcm_format_t input_format;        /**< PCM format supplied by the source. */
    im_af_pcm_format_t output_format;       /**< PCM format accepted by the backend. */
    im_af_player_stream_type_t stream_type; /**< PCM or encoded stream type. */
    im_af_player_backend_t *backend;            /**< Playback backend owned by this task. */
    im_af_player_file_source_t *file_source;    /**< PCM or encoded file input source. */
    im_af_player_stream_source_t *pcm_source;   /**< Decoded or converted PCM source. */
    im_af_player_stream_source_t *input_source; /**< Application input source; PCM or encoded data. */
    im_af_player_decoder_t *decoder;            /**< Per-task decoder for encoded input. */
    bool fmt_conv_initialized;                  /**< This task owns a converter context. */
    void *fmt_conv;                             /**< Owned by context->fmt_conv_ops. */
    thread_ptr_t worker;                        /**< Worker thread handle. */
    thread_ptr_t decoder_worker;                /**< Encoded-stream decoder thread. */
};

/**
 * @brief Singleton player service context.
 */
typedef struct {
    bool initialized;                       /**< Player service initialization state. */
    bool device_initialized;                /**< Device reference, retained on cleanup failure. */
    struct mutex lock;                      /**< Protects context and task state. */
    im_af_player_cfg_t cfg;                 /**< Active global configuration. */
    im_af_pcm_format_t output_format;       /**< Format accepted by the playback backend. */
    im_af_player_task_t tasks[IM_AF_PLAYER_MAX_TASKS]; /**< Fixed task pool. */
    im_af_player_task_t *focus;             /**< Task currently owning playback focus. */
    thread_ptr_t mix_worker;                /**< Shared output worker, including its callbacks. */
    const im_af_player_mix_ops_t *mix_ops;  /**< Shared mix implementation. */
    void *mix_context;                      /**< Owned by mix_ops. */
    bool mix_initialized;                   /**< Mix context initialized. */
    bool aic_playback_service_held;         /**< This service holds the shared AIC playback stream. */
    uint32_t output_volume;                 /**< Shared logical output volume. */
    bool output_muted;                      /**< Shared logical output mute state. */
    const im_af_player_decoder_runtime_ops_t *decoder_ops; /**< Decoder selected at init. */
    const im_af_format_convert_ops_t *fmt_conv_ops;
} im_af_player_context_t;

/**
 * @brief Scheduler result for one worker iteration.
 */
typedef enum {
    IM_AF_PLAYER_SCHED_WAIT = 0,             /**< Another task owns focus. */
    IM_AF_PLAYER_SCHED_RUN,                  /**< This task owns focus. */
    IM_AF_PLAYER_SCHED_INTERRUPT,            /**< This task must release focus. */
    IM_AF_PLAYER_SCHED_ERROR,                /**< Scheduling or backend failed. */
} im_af_player_scheduler_result_t;

/* Getters return a shared, static read-only table without creating an instance.
 * They reject NULL outputs and set *ops_out to NULL when unsupported. */
#if defined(CONFIG_IMAF_DECODER)
int im_af_player_decoder_get_ops(
    const im_af_player_decoder_runtime_ops_t **ops_out);
#else
static inline int im_af_player_decoder_get_ops(
    const im_af_player_decoder_runtime_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

#ifdef CONFIG_IMAF_PLAYER_MIX
int im_af_player_mix_get_ops(const im_af_player_mix_ops_t **ops_out);
#else
static inline int im_af_player_mix_get_ops(const im_af_player_mix_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

/**
 * @brief Return the singleton player context.
 * @return Pointer to the process-wide player context.
 */
im_af_player_context_t *im_af_player_context_get(void);
/**
 * @brief Find a task by handle while the caller holds the context lock.
 * @param handle Player task handle.
 * @return Matching task, or NULL when handle is invalid or stale.
 * @note The caller must hold the player context mutex.
 */
im_af_player_task_t *im_af_player_task_find(im_af_player_handle_t handle);
/**
 * @brief Player worker entry point.
 * @param data Pointer to the internal player task state.
 */
void im_af_player_task_worker(void *data);
/**
 * @brief Deliver an event to a task's optional callback.
 * @param task Internal player task receiving the event.
 * @param event Event to deliver.
 */
void im_af_player_notify(im_af_player_task_t *task, im_af_player_event_t event);
/**
 * @brief Attempt pending cleanup after the mixer releases its task references.
 * @param handle Handle of the terminal task. A stale or unknown handle is
 *               ignored.
 * @note Requires an explicit close request or pending auto-close. Workers must
 *       have finished, and the mixer must have released its iteration pin.
 */
void im_af_player_auto_close(im_af_player_handle_t handle);
/**
 * @brief Wait for the decoder, finish exclusive playback and attempt cleanup.
 * @param task Task owned by the current exclusive playback worker.
 * @note Call after releasing buffers and returning from all callbacks. The
 *       caller must not access the task or player context after this returns.
 */
void im_af_player_worker_finish(im_af_player_task_t *task);
/**
 * @brief Select playback focus for a worker iteration.
 * @param task Worker task requesting a scheduling decision.
 * @return Scheduler action for the worker.
 */
im_af_player_scheduler_result_t im_af_player_scheduler_prepare(im_af_player_task_t *task);
/**
 * @brief Handle a task's backend interruption and release focus.
 * @param task Task that stopped its backend.
 * @param stop_success Whether backend stop succeeded.
 */
void im_af_player_scheduler_interrupt(im_af_player_task_t *task,
                                      bool stop_success);
/**
 * @brief Release scheduler focus when a task exits.
 * @param task Exiting task.
 */
void im_af_player_scheduler_finish(im_af_player_task_t *task);

#endif /* IM_AF_PLAYER_COMMON_H */
