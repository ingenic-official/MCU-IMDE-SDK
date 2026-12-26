#ifndef IM_AF_PLAYER_H
#define IM_AF_PLAYER_H

#include <stdbool.h>
#include <stdint.h>
#include "im_af_types.h"

/**
 * @brief Opaque numeric handle identifying a player task.
 */
typedef uint32_t im_af_player_handle_t;
/**
 * @brief Invalid player handle value.
 */
#define IM_AF_PLAYER_INVALID_HANDLE ((im_af_player_handle_t)0u)

/**
 * @brief Lifecycle state of a player task.
 */
typedef enum {
    IM_AF_PLAYER_CREATED = 0, /**< Task slot allocated but not configured. */
    IM_AF_PLAYER_BUFFERING,   /**< Stream source is collecting startup data. */
    IM_AF_PLAYER_READY,       /**< Source and backend are ready to start. */
    IM_AF_PLAYER_RUNNING,     /**< Worker is consuming and rendering samples. */
    IM_AF_PLAYER_PAUSED,      /**< Rendering is temporarily paused. */
    IM_AF_PLAYER_INTERRUPTED, /**< Rendering was interrupted by another task. */
    IM_AF_PLAYER_DRAINING,    /**< End-of-stream data is being rendered. */
    IM_AF_PLAYER_COMPLETED,   /**< Source reached end-of-stream normally. */
    IM_AF_PLAYER_STOPPED,     /**< Task was stopped explicitly. */
    IM_AF_PLAYER_ERROR,       /**< Worker or backend entered an error state. */
} im_af_player_task_state_t;

/**
 * @brief Source type used by a player task.
 */
typedef enum {
    IM_AF_PLAYER_SOURCE_FILE = 0,   /**< PCM, WAV, MP3, Opus, or APE file source. */
    IM_AF_PLAYER_SOURCE_STREAM = 1, /**< Application-fed live encoded or PCM stream. */
} im_af_player_source_type_t;

/**
 * @brief Data type supplied to an application-fed player stream.
 */
typedef enum {
    IM_AF_PLAYER_STREAM_TYPE_PCM = 0, /**< Interleaved PCM bytes. */
    IM_AF_PLAYER_STREAM_TYPE_MP3,     /**< MP3 bitstream decoded inside Player. */
    IM_AF_PLAYER_STREAM_TYPE_OPUS,    /**< Ogg or framed Opus decoded inside Player. */
    IM_AF_PLAYER_STREAM_TYPE_APE,     /**< APE file bytes decoded inside Player. */
} im_af_player_stream_type_t;

/**
 * @brief File container or raw-data type supplied to a file-backed player.
 */
typedef enum {
    IM_AF_PLAYER_FILE_TYPE_PCM = 0, /**< Raw PCM with caller-provided format. */
    IM_AF_PLAYER_FILE_TYPE_WAV,     /**< WAV file with format in its header. */
    IM_AF_PLAYER_FILE_TYPE_MP3,     /**< MP3 file decoded inside Player. */
    IM_AF_PLAYER_FILE_TYPE_OPUS,    /**< Standard Ogg Opus file. */
    IM_AF_PLAYER_FILE_TYPE_APE,     /**< Monkey's Audio APE file decoded inside Player. */
} im_af_player_file_type_t;

/**
 * @brief Input configuration for a file-backed player task.
 */
typedef struct {
    im_af_player_file_type_t file_type; /**< File container or raw-data type. */
    im_af_pcm_format_t pcm_format;      /**< Required when file_type is PCM. */
} im_af_player_file_cfg_t;

/**
 * @brief Relative priority used when player tasks compete for playback focus.
 */
typedef enum {
    IM_AF_PLAYER_PRI_LOW = 0,
    IM_AF_PLAYER_PRI_NORMAL = 50,
    IM_AF_PLAYER_PRI_HIGH = 100,
    IM_AF_PLAYER_PRI_URGENT = 255,
} im_af_player_priority_t;

/**
 * @brief Per-task software mixing and ducking controls.
 * @note Gain values use unsigned Q8.8 fixed point; 256 represents unity.
 * @note A zero duck_attenuation_db field selects the default absolute
 *       ducking gain of 64 (one quarter of unity).
 *       Zero attack/release values select 20 ms/200 ms defaults.
 */
typedef struct {
    bool enable_mix;          /**< This task participates in software mixing. */
    uint16_t gain_q8_8;       /**< Normal linear gain, 256 is unity. */
    bool duckable;             /**< This input may be ducked by a prompt. */
    bool duck_background;      /**< This input ducks other duckable inputs. */
    uint16_t duck_attenuation_db; /**< Preferred attenuation in dB; supported range is 1-45. */
    uint16_t duck_attack_ms;   /**< Time to reach ducked gain; zero selects 20 ms. */
    uint16_t duck_release_ms;  /**< Time to restore normal gain; zero selects 200 ms. */
} im_af_player_task_mix_cfg_t;

/**
 * @brief Global software mix configuration.
 */
typedef struct {
    bool enable_mix;                    /**< Enable software mixing support. */
    uint16_t max_mix_inputs;            /**< Maximum simultaneous mix inputs. */
    uint32_t mix_period_frames;         /**< Mixer period; zero uses backend period. */
} im_af_player_mix_cfg_t;

/** @brief Behavior when a live stream has no free input-buffer space. */
typedef enum {
    IM_AF_PLAYER_OVERFLOW_BLOCK = 0, /**< Wait according to write timeout. */
    IM_AF_PLAYER_OVERFLOW_DROP_NEW,  /**< Reject the new block. */
    IM_AF_PLAYER_OVERFLOW_DROP_OLD,  /**< Discard oldest PCM; unsupported for encoded input. */
} im_af_player_overflow_policy_t;

/** @brief Behavior when a PCM stream has insufficient data for one read. */
typedef enum {
    IM_AF_PLAYER_UNDERFLOW_WAIT = 0,    /**< Preserve queued PCM and wait for the resume threshold. */
    IM_AF_PLAYER_UNDERFLOW_SILENCE,     /**< Pad the first short block, then send silence until refilled. */
    IM_AF_PLAYER_UNDERFLOW_STOP,        /**< Stop the stream. */
} im_af_player_underflow_policy_t;

/**
 * @brief Configuration for an application-fed PCM or encoded stream.
 */
typedef struct {
    im_af_player_stream_type_t stream_type; /**< Type passed to im_af_player_write(). */
    im_af_pcm_format_t pcm_input_format;    /**< Required when stream_type is PCM. */
    im_af_opus_framing_t opus_framing;      /**< Used when stream_type is OPUS. */
    uint32_t input_buffer_bytes;             /**< Encoded input capacity; zero selects default. */
    uint32_t start_threshold_ms;             /**< Initial PCM buffering time. */
    uint32_t resume_threshold_ms;            /**< PCM buffered time required after underflow. */
    im_af_player_overflow_policy_t overflow_policy; /**< Input-buffer overflow behavior. */
    im_af_player_underflow_policy_t underflow_policy; /**< PCM underflow behavior. */
} im_af_player_stream_cfg_t;

/**
 * @brief Events delivered to a player task callback.
 */
typedef enum {
    IM_AF_PLAYER_EVENT_COMPLETE = 0, /**< File or stream reached completion. */
    IM_AF_PLAYER_EVENT_INTERRUPTED,  /**< Task was interrupted. */
    IM_AF_PLAYER_EVENT_RESUMED,      /**< Task resumed after a pause/interruption. */
    IM_AF_PLAYER_EVENT_PAUSED,       /**< Task entered the paused state. */
    IM_AF_PLAYER_EVENT_STOPPED,      /**< Task stopped explicitly or by its underflow policy. */
    IM_AF_PLAYER_EVENT_ERROR,        /**< Task encountered an unrecoverable error. */
} im_af_player_event_t;

/**
 * @brief Callback invoked when a player task changes externally visible state.
 * @param handle Player task handle associated with the event.
 * @param event Event that occurred.
 * @param user_data User context supplied in im_af_player_task_cfg_t.
 */
typedef void (*im_af_player_event_cb)(im_af_player_handle_t handle,
                                      im_af_player_event_t event,
                                      void *user_data);

/**
 * @brief Per-task configuration supplied when opening a player task.
 * @note im_af_player_task_cfg_set_default() enables automatic start and
 *       automatic close, and disables per-task mixing.
 */
typedef struct {
    const char *name;             /**< Optional task name; copied into internal storage. */
    im_af_player_priority_t pri;  /**< Relative playback focus priority. */
    im_af_player_event_cb event_cb;  /**< Optional event callback. */
    void *user_data;                 /**< User context passed to event_cb. */
    bool auto_start;              /**< Start the task automatically after open. */
    bool auto_close;              /**< Release after completion, explicit stop, or error. */
    im_af_player_task_mix_cfg_t mix; /**< Per-input gain and ducking policy. */
} im_af_player_task_cfg_t;

/**
 * @brief Global player configuration.
 */
typedef struct {
    im_af_pcm_format_t output_format;      /**< Hardware output format. */
    uint32_t output_buffer_time_ms;        /**< Hardware output buffer duration; zero uses default. */
    uint32_t output_period_time_ms;        /**< Hardware output service period; zero uses default. */
    uint32_t stream_buffer_ms;             /**< Live stream ring-buffer capacity. */
    uint32_t stream_start_threshold_ms;    /**< Minimum buffered time before playback. */
    uint32_t task_stack_size;              /**< Worker stack size in bytes. */
    bool use_aic_path;                     /**< Also feed aic-playback for AEC loop data. */
    bool enable_decoder;                   /**< Enable encoded-stream decoder support. */
    bool enable_fmt_conv;                  /**< Enable PCM sample/channel/rate conversion. */
    im_af_player_mix_cfg_t mix;            /**< Global software mix configuration. */
} im_af_player_cfg_t;

/**
 * @brief Fill a configuration structure with default player settings.
 * @param[out] cfg Configuration structure to initialize.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when cfg is NULL.
 */
int im_af_player_cfg_default(im_af_player_cfg_t *cfg);
/**
 * @brief Fill a player task configuration with default settings.
 * @param[out] cfg Task configuration to initialize.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when cfg is NULL.
 */
int im_af_player_task_cfg_set_default(im_af_player_task_cfg_t *cfg);
/**
 * @brief Fill an application-fed stream configuration with default settings.
 * @param[out] cfg Stream configuration to initialize.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when cfg is NULL.
 * @note The default stream type is PCM. Encoded callers should change
 *       stream_type and do not need to fill pcm_input_format. OPUS callers
 *       should also select OGG or CUSTOM framing through opus_framing.
 */
int im_af_player_stream_cfg_set_default(im_af_player_stream_cfg_t *cfg);
/**
 * @brief Fill a file configuration structure with default settings.
 * @param[out] cfg File configuration to initialize.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when cfg is NULL.
 * @note The default is raw 16 kHz mono S16LE PCM.
 */
int im_af_player_file_cfg_set_default(im_af_player_file_cfg_t *cfg);
/**
 * @brief Query the current state of a player task.
 * @param handle Player task handle.
 * @param[out] state Receives the current task state.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_get_state(im_af_player_handle_t handle, im_af_player_task_state_t *state);
/**
 * @brief Set the software volume of a mixed player task.
 * @param handle Player task handle.
 * @param volume Volume in the range 0..100.
 * @return IM_AF_OK on success, IM_AF_ERR_UNSUPPORTED when the task is not
 *         configured for mixing, or another im_af_err_t value on failure.
 */
int im_af_player_set_mix_volume(im_af_player_handle_t handle, uint32_t volume);
/**
 * @brief Set or clear a mixed player task's software mute state.
 * @param handle Player task handle.
 * @param mute true to mute output, false to unmute it.
 * @return IM_AF_OK on success, IM_AF_ERR_UNSUPPORTED when the task is not
 *         configured for mixing, or another im_af_err_t value on failure.
 */
int im_af_player_set_mix_mute(im_af_player_handle_t handle, bool mute);
/**
 * @brief Set the shared logical player output volume.
 * @param volume Output gain in the range 0..IM_AF_VOLUME_MAX_PERCENT;
 *               100 is unity gain. Hardware volume is preferred when
 *               supported; software gain is used as the fallback.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note The value is retained and applied when a playback backend starts.
 */
int im_af_player_set_volume(uint32_t volume);
/**
 * @brief Set or clear the shared player output mute state.
 * @param mute true to mute output, false to unmute it.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note The value is retained and applied when a playback backend starts.
 */
int im_af_player_set_mute(bool mute);
/**
 * @brief Get the configured hardware output format.
 * @param[out] format Receives the active output format.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when unavailable.
 */
int im_af_player_get_output_format(im_af_pcm_format_t *format);
/**
 * @brief Query whether playback is currently interrupted.
 * @return true when playback is interrupted, otherwise false.
 */
bool im_af_player_is_interrupted(void);
/**
 * @brief Open a file-backed player task with an explicit input type.
 * @param path Path to an Opus, MP3, WAV, or supported raw PCM file.
 * @param file_cfg File type and raw PCM format configuration; NULL selects defaults.
 * @param cfg Optional task configuration; NULL selects defaults.
 * @param[out] handle_out Receives the newly allocated player handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note MP3 and standard Ogg Opus files are decoded independently inside
 *       their player task. Opus file input always uses Ogg framing.
 * @note PCM uses file_cfg->pcm_format, or the default 16 kHz mono S16LE format
 *       when file_cfg is NULL; WAV reads its format from the file header; MP3
 *       and Opus do not use pcm_format.
 * @note Opening starts playback automatically when cfg->auto_start is true;
 * otherwise call im_af_player_start() explicitly.
 */
int im_af_player_open_file(const char *path,
                           const im_af_player_file_cfg_t *file_cfg,
                           const im_af_player_task_cfg_t *cfg,
                           im_af_player_handle_t *handle_out);
/**
 * @brief Open an application-fed PCM or encoded stream player task.
 * @param stream_cfg Input type, framing, and decoded PCM output configuration;
 *                   NULL selects defaults.
 * @param cfg Optional task configuration; NULL selects defaults.
 * @param[out] handle_out Receives the newly allocated player handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note For encoded streams, each handle owns an independent decoder context.
 * Opus streams accept either Ogg pages or the IMAF custom length-prefixed
 * framing selected by im_af_player_stream_cfg_t::opus_framing.
 * Recovery thresholds use PCM time, rounded up to whole frames. DROP_OLD is PCM-only.
 * Zero-initialized policies select BLOCK and WAIT. Keep buffer headroom above
 * the recovery threshold for incoming blocks, since writes are all-or-nothing.
 * Opening starts playback automatically when cfg->auto_start is true;
 * otherwise call im_af_player_start() explicitly.
 */
int im_af_player_open_stream(const im_af_player_stream_cfg_t *stream_cfg,
                             const im_af_player_task_cfg_t *cfg,
                             im_af_player_handle_t *handle_out);
/**
 * @brief Close a player task and release source/backend resources.
 * @param handle Player task handle.
 * @return IM_AF_OK on completion, or an im_af_err_t value if cleanup fails.
 *         An unknown handle is treated as already closed.
 * @note A task with auto_close enabled may already be released when this is called.
 * @note In task context, requests stop and waits until workers and mixer callbacks
 *       no longer use the resources. From the task's own callback, only requests
 *       close; cleanup runs after the callback returns, including auto_close=false.
 *       Service initialization/deinitialization must be serialized with API calls.
 */
int im_af_player_close(im_af_player_handle_t handle);
/**
 * @brief Start a configured player task.
 * @param handle Player task handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Calling start while the task is already active is idempotent.
 */
int im_af_player_start(im_af_player_handle_t handle);
/**
 * @brief Request that a running task enter the paused state.
 * @param handle Player task handle.
 * @return IM_AF_OK when the request is accepted, or an im_af_err_t value.
 */
int im_af_player_pause(im_af_player_handle_t handle);
/**
 * @brief Resume a paused player task.
 * @param handle Player task handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_resume(im_af_player_handle_t handle);
/**
 * @brief Request explicit stop of a player task.
 * @param handle Player task handle.
 * @return IM_AF_OK when the request is accepted, or an im_af_err_t value.
 * @note The worker performs the actual stop asynchronously.
 * @note With auto_close enabled, resources are released after the stop event.
 */
int im_af_player_stop(im_af_player_handle_t handle);
/**
 * @brief Mark a live stream source as end-of-stream.
 * @param handle Player task handle for a live stream task.
 * @return IM_AF_OK when EOS is accepted, or an im_af_err_t value.
 * @note Buffered samples are rendered before the task enters COMPLETED.
 */
int im_af_player_set_eos(im_af_player_handle_t handle);
/**
 * @brief Write bytes into a live stream source.
 * @param handle Player task handle for a live stream task.
 * @param data PCM or encoded bytes matching the format selected at open time.
 * @param bytes Number of bytes to write; PCM input must contain whole frames.
 * @param timeout_ms Maximum wait for free source-buffer space; 0 does not wait
 * and UINT32_MAX waits indefinitely.
 * @return bytes on success; DROP_NEW returns IM_AF_ERR_OVERFLOW on rejection.
 * BLOCK returns IM_AF_ERR_NOT_READY without waiting or IM_AF_ERR_TIMEOUT when
 * its finite wait expires. A stop/close request can end the wait early with
 * IM_AF_ERR_BAD_STATE, or IM_AF_ERR_NOT_FOUND if the handle was released.
 * @note Writes accept the entire new block or none of it. DROP_OLD may evict old
 * PCM frames. Oversized or unaligned PCM blocks return IM_AF_ERR_INVALID_PARAM.
 * Call from task context. Serialize service init/deinit with this call.
 */
int im_af_player_write(im_af_player_handle_t handle, const void *data,
                       uint32_t bytes, uint32_t timeout_ms);
/**
 * @brief Query player subsystem initialization state.
 * @return true if initialized, otherwise false.
 */
bool im_af_player_is_initialized(void);
/**
 * @brief Initialize or retain the player subsystem.
 * @param cfg Configuration for the first successful init; NULL selects defaults.
 *            Later calls retain the existing configuration.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Pair every successful call with im_af_player_deinit().
 *       Call from task context.
 */
int im_af_player_init(const im_af_player_cfg_t *cfg);
/**
 * @brief Release one player reference; only the last call shuts it down.
 * @return IM_AF_OK on success, IM_AF_ERR_BUSY if the last reference still has
 *         open tasks, or a device cleanup error.
 * @note Close the caller's tasks before releasing its reference. A failed
 *       final deinit retains the reference for retry. Call from task context.
 */
int im_af_player_deinit(void);

#endif /* IM_AF_PLAYER_H */
