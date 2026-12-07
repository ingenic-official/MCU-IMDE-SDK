/**
 * @file hal_i2d.h
 * @brief HAL APIs for the G32S10 I2D image rotation engine.
 */
#ifndef HAL_I2D_H
#define HAL_I2D_H

#include <stddef.h>

#include "im_error.h"
#include "im_types.h"
#include "ll_i2d.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Minimum image width accepted by the I2D hardware. */
#define HAL_I2D_MIN_WIDTH              8U
/** @brief Minimum image height accepted by the I2D hardware. */
#define HAL_I2D_MIN_HEIGHT             8U
/** @brief Maximum image width accepted by the I2D hardware. */
#define HAL_I2D_MAX_WIDTH              3840U
/** @brief Maximum image height accepted by the I2D hardware. */
#define HAL_I2D_MAX_HEIGHT             2160U
/** @brief Default blocking wait timeout in milliseconds. */
#define HAL_I2D_DEFAULT_TIMEOUT_MS     400U
/** @brief Default AXI read outstanding limit. */
#define HAL_I2D_DEFAULT_OUTSTANDING    1U
/** @brief Recommended alignment for I2D image buffers used with cache maintenance. */
#define HAL_I2D_BUFFER_ALIGN           64U

/**
 * @brief I2D pixel format selection.
 */
typedef enum {
    HAL_I2D_FORMAT_NV12 = I2D_MODE_DATA_TYPE_NV12,         /**< NV12 semi-planar YUV 4:2:0. */
    HAL_I2D_FORMAT_RAW8 = I2D_MODE_DATA_TYPE_RAW8,         /**< RAW8/Y8 single-plane format. */
    HAL_I2D_FORMAT_RGB565 = I2D_MODE_DATA_TYPE_RGB565,     /**< RGB565 packed format. */
    HAL_I2D_FORMAT_ARGB8888 = I2D_MODE_DATA_TYPE_ARGB8888, /**< ARGB8888 packed format. */
    HAL_I2D_FORMAT_YUV422 = I2D_MODE_DATA_TYPE_YUV422,     /**< YUV422 packed format. */
} hal_i2d_format_t;

/**
 * @brief I2D rotation angle selection.
 */
typedef enum {
    HAL_I2D_ROTATE_0 = I2D_MODE_ROTATE_0,     /**< Rotate 0 degrees. */
    HAL_I2D_ROTATE_90 = I2D_MODE_ROTATE_90,   /**< Rotate 90 degrees. */
    HAL_I2D_ROTATE_180 = I2D_MODE_ROTATE_180, /**< Rotate 180 degrees. */
    HAL_I2D_ROTATE_270 = I2D_MODE_ROTATE_270, /**< Rotate 270 degrees. */
} hal_i2d_rotate_t;

/**
 * @brief I2D HAL runtime state.
 */
typedef enum {
    HAL_I2D_STATE_RESET = 0, /**< I2D handle is not initialized. */
    HAL_I2D_STATE_READY,     /**< I2D is initialized and idle. */
    HAL_I2D_STATE_BUSY,      /**< I2D is processing one frame. */
    HAL_I2D_STATE_TIMEOUT,   /**< I2D processing timed out. */
    HAL_I2D_STATE_ERROR,     /**< I2D recorded an error. */
} hal_i2d_state_t;

/**
 * @brief I2D interrupt source mask used by hal_i2d_irq_config().
 */
typedef enum {
    HAL_I2D_IRQ_FRAME_DONE = 1UL << 0U,   /**< Enable frame-done interrupt. */
    HAL_I2D_IRQ_TIMEOUT = 1UL << 1U,      /**< Enable hardware timeout interrupt. */
    HAL_I2D_IRQ_OUTSTANDING = 1UL << 2U,  /**< Enable outstanding-limit interrupt. */
} hal_i2d_irq_t;

/**
 * @brief I2D callback event selector.
 */
typedef enum {
    HAL_I2D_EVENT_FRAME_DONE = HAL_I2D_IRQ_FRAME_DONE,        /**< Frame processing completed. */
    HAL_I2D_EVENT_TIMEOUT = HAL_I2D_IRQ_TIMEOUT,              /**< Hardware timeout occurred. */
    HAL_I2D_EVENT_OUTSTANDING = HAL_I2D_IRQ_OUTSTANDING,      /**< Outstanding limit interrupt occurred. */
} hal_i2d_event_t;

/**
 * @brief I2D HAL error flags.
 */
typedef enum {
    HAL_I2D_ERROR_NONE = 0U,                         /**< No error has been recorded. */
    HAL_I2D_ERROR_INVALID_PARAM = (1UL << 0U),       /**< Invalid parameter error. */
    HAL_I2D_ERROR_TIMEOUT = (1UL << 1U),             /**< Timeout error. */
    HAL_I2D_ERROR_OUTSTANDING = (1UL << 2U),         /**< Outstanding limit error. */
} hal_i2d_error_t;

/** @brief Forward declaration for the I2D HAL handle. */
typedef struct hal_i2d_handle hal_i2d_handle_t;

/**
 * @brief I2D interrupt callback type.
 * @param hi2d I2D HAL handle.
 * @param event Event that triggered the callback.
 * @param user_ctx Caller-provided context pointer.
 * @note This callback is a low-level event bridge and may run in I2D IRQ
 *       context. It must not block or perform cache maintenance.
 */
typedef void (*hal_i2d_callback_t)(hal_i2d_handle_t *hi2d,
                                   hal_i2d_event_t event,
                                   void *user_ctx);

/**
 * @brief I2D initialization payload.
 */
typedef struct {
    /** I2D register block pointer, for example I2D. */
    i2d_regs_t *instance;
    /** AXI read outstanding limit. Must not be zero. */
    uint32_t outstanding_limit;
    /** Hardware timeout limit register value. Zero disables hardware timeout. */
    uint32_t timeout_value;
    /** true to enable hardware timeout auto-restart. */
    bool timeout_restart;
    /** true to enable FRAME_DONE interrupt delivery. */
    bool frame_done_irq_enable;
    /** true to enable TIMEOUT interrupt delivery. */
    bool timeout_irq_enable;
    /** true to enable OUTSTANDING interrupt delivery. */
    bool outstanding_irq_enable;
} hal_i2d_init_config_t;

/**
 * @brief I2D image processing configuration.
 */
typedef struct {
    /** Source image buffer base address. */
    void *src_buf;
    /** Destination image buffer base address. */
    void *dst_buf;
    /** NV12 source UV plane address; NULL lets the HAL derive it. Must be NULL for other formats. */
    void *src_uv_buf;
    /** NV12 destination UV plane address; NULL lets the HAL derive it. Must be NULL for other formats. */
    void *dst_uv_buf;
    /** Source image width in pixels. */
    uint32_t width;
    /** Source image height in pixels. */
    uint32_t height;
    /** Source and destination pixel format. */
    hal_i2d_format_t format;
    /** Rotation angle. */
    hal_i2d_rotate_t rotate;
    /** true to enable horizontal mirror. */
    bool horizontal_mirror;
    /** true to enable vertical flip. */
    bool vertical_flip;
    /** Source Y stride in bytes. Zero lets the HAL derive the stride. */
    uint32_t src_stride_y;
    /** NV12 source UV stride in bytes; zero lets the HAL derive it. Must be zero for other formats. */
    uint32_t src_stride_uv;
    /** Destination Y stride in bytes. Zero lets the HAL derive the stride. */
    uint32_t dst_stride_y;
    /** NV12 destination UV stride in bytes; zero lets the HAL derive it. Must be zero for other formats. */
    uint32_t dst_stride_uv;
} hal_i2d_config_t;

/**
 * @brief Resolved plane addresses, strides, and memory footprints for one transform.
 *
 * The middleware uses this description for cache maintenance. The HAL owns
 * the address derivation because it follows the I2D hardware layout rules.
 */
typedef struct {
    uint32_t src_y_addr;
    uint32_t src_uv_addr;
    uint32_t dst_y_addr;
    uint32_t dst_uv_addr;
    uint32_t src_y_stride;
    uint32_t src_uv_stride;
    uint32_t dst_y_stride;
    uint32_t dst_uv_stride;
    uint32_t src_y_size;
    uint32_t src_uv_size;
    uint32_t dst_y_size;
    uint32_t dst_uv_size;
    uint32_t src_buffer_size;
    uint32_t dst_buffer_size;
} hal_i2d_layout_t;

/**
 * @brief I2D HAL handle.
 */
struct hal_i2d_handle {
    /** I2D register block base pointer. */
    i2d_regs_t *instance;
    /** Initialization payload used by hal_i2d_init(). */
    hal_i2d_init_config_t init;
    /** Current HAL runtime state. */
    hal_i2d_state_t state;
    /** Latched HAL_I2D_ERROR_* flags. */
    uint32_t error_code;
    /** Optional low-level interrupt event callback. */
    hal_i2d_callback_t callback;
    /** Caller-provided callback context. */
    void *user_ctx;
};

/**
 * @brief Fill I2D initialization payload with SDK default values.
 * @param init Initialization payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_i2d_init_config_default(hal_i2d_init_config_t *init);

/**
 * @brief Fill I2D image processing payload with safe defaults.
 * @param config Image processing payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_i2d_config_default(hal_i2d_config_t *config);

/**
 * @brief Initialize an I2D HAL handle, bind an instance, and initialize the hardware.
 * @param hi2d I2D HAL handle to initialize.
 * @param init Initialization payload. The instance pointer inside is bound to the
 *        handle and the payload is copied into it.
 * @return IM_OK on success, otherwise an error code.
 * @note Fill the payload with hal_i2d_init_config_default() before overriding
 *       fields.
 */
error_code_t hal_i2d_init(hal_i2d_handle_t *hi2d,
                          const hal_i2d_init_config_t *init);

/**
 * @brief Deinitialize the I2D hardware and reset the handle state.
 * @param hi2d I2D HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_i2d_deinit(hal_i2d_handle_t *hi2d);

/**
 * @brief Start one I2D image processing operation.
 * @param hi2d I2D HAL handle.
 * @param config Image processing payload.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller is responsible for source and destination cache maintenance.
 */
error_code_t hal_i2d_start(hal_i2d_handle_t *hi2d,
                           const hal_i2d_config_t *config);

/** @brief Resolve plane addresses, strides, and memory footprints. */
error_code_t hal_i2d_layout_get(const hal_i2d_config_t *config,
                                hal_i2d_layout_t *layout);

/**
 * @brief Configure I2D peripheral interrupt enables.
 * @param enable_mask HAL_I2D_IRQ_* bitmask. Pass 0 to mask all I2D IRQ sources.
 * @return IM_OK on success, otherwise an error code.
 * @note This only updates HAL IRQ source semantics and non-shared I2D
 *       interrupt gates. It does not request, prioritize, enable, or release
 *       the SoC IRQ line.
 * @note Masking gates the interrupt line only; it does not clear IRQ_STATE, so
 *       a masked source stays latched and can still be polled.
 */
error_code_t hal_i2d_irq_config(hal_i2d_handle_t *hi2d,
                                uint32_t enable_mask);

/**
 * @brief Service pending I2D peripheral interrupt status.
 * @note This function only acknowledges hardware status, latches HAL errors,
 *       updates HAL state, and emits the registered low-level event callback.
 * @note Only the enabled bits reported by this call are acknowledged. Sources
 *       masked through hal_i2d_irq_config() keep their latched IRQ_STATE bit
 *       for callers that poll the raw status register.
 */
void hal_i2d_irq_handler(hal_i2d_handle_t *hi2d);

/**
 * @brief Stop the current I2D image processing operation.
 * @param hi2d I2D HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_i2d_stop(hal_i2d_handle_t *hi2d);

/**
 * @brief Register or unregister the I2D callback.
 * @param hi2d I2D HAL handle.
 * @param callback Callback function pointer. Pass NULL to unregister.
 * @param user_ctx Caller-provided context pointer.
 * @return IM_OK on success, otherwise an error code.
 * @note The callback may be invoked more than once for one IRQ entry when
 *       multiple I2D IRQ status bits are pending. Users that need to record
 *       callback events should use a bitmask or counters instead of storing
 *       only the last event, otherwise HAL_I2D_EVENT_FRAME_DONE may be
 *       overwritten by a later HAL_I2D_EVENT_TIMEOUT or
 *       HAL_I2D_EVENT_OUTSTANDING callback.
 */
error_code_t hal_i2d_callback_register(hal_i2d_handle_t *hi2d,
                                       hal_i2d_callback_t callback,
                                       void *user_ctx);

/**
 * @brief Read the current I2D HAL runtime state.
 * @param hi2d I2D HAL handle.
 * @param state_out Output current state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_i2d_state_get(const hal_i2d_handle_t *hi2d,
                               hal_i2d_state_t *state_out);

/**
 * @brief Read latched I2D HAL error flags.
 * @param hi2d I2D HAL handle.
 * @return HAL_I2D_ERROR_* bitmask, or HAL_I2D_ERROR_NONE when `hi2d` is invalid.
 */
uint32_t hal_i2d_error_get(const hal_i2d_handle_t *hi2d);

/**
 * @brief Clear selected latched I2D HAL error flags.
 * @param hi2d I2D HAL handle.
 * @param error_mask HAL_I2D_ERROR_* flags to clear.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_i2d_error_clear(hal_i2d_handle_t *hi2d,
                                 uint32_t error_mask);

#ifdef __cplusplus
}
#endif

#endif /* HAL_I2D_H */
