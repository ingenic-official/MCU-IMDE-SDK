/**
 * @file im_i2d.h
 * @brief Transfer-oriented I2D middleware APIs for G32S10 devices.
 *
 * The middleware provides blocking and non-blocking transfer control on top of
 * the I2D HAL. It manages IRQ registration, cache maintenance, completion
 * status, and timeout handling.
 */
#ifndef IM_I2D_H
#define IM_I2D_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_i2d.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default timeout used when a timeout argument or configuration value is zero. */
#define IM_I2D_DEFAULT_TIMEOUT_MS HAL_I2D_DEFAULT_TIMEOUT_MS

/**
 * @brief I2D middleware pixel format.
 */
typedef enum {
    IM_I2D_FORMAT_NV12 = 0,     /**< NV12 semi-planar YUV 4:2:0. */
    IM_I2D_FORMAT_RAW8,         /**< RAW8/Y8 single-plane format. */
    IM_I2D_FORMAT_RGB565,       /**< RGB565 packed format. */
    IM_I2D_FORMAT_ARGB8888,     /**< ARGB8888 packed format. */
    IM_I2D_FORMAT_YUV422,       /**< YUV422 packed format. */
} im_i2d_format_t;

/**
 * @brief I2D middleware rotation angle.
 */
typedef enum {
    IM_I2D_ROTATE_0 = 0,        /**< Rotate 0 degrees. */
    IM_I2D_ROTATE_90,           /**< Rotate 90 degrees. */
    IM_I2D_ROTATE_180,          /**< Rotate 180 degrees. */
    IM_I2D_ROTATE_270,          /**< Rotate 270 degrees. */
} im_i2d_rotate_t;

/**
 * @brief I2D middleware device object.
 * @note The object layout is private to the middleware implementation. G32S10
 *       exposes one I2D hardware instance; the middleware owns the single
 *       module instance internally. Applications must not allocate or access
 *       struct im_i2d directly.
 */
typedef struct im_i2d im_i2d_t;

/** @brief I2D peripheral instance selected by the MID. */
typedef enum {
    IM_I2D_INSTANCE_0 = 0, /**< The first and currently supported I2D instance. */
} im_i2d_instance_t;

/**
 * @brief I2D middleware initialization configuration.
 * @note Initialize this structure with im_i2d_config_struct_init() before
 *       overriding fields.
 */
typedef struct {
    /** I2D instance selected; only IM_I2D_INSTANCE_0 is supported. */
    im_i2d_instance_t instance;
    /** HAL initialization payload passed to the I2D HAL. */
    hal_i2d_init_config_t hal_init;
    /** Default wait timeout in milliseconds. Zero selects IM_I2D_DEFAULT_TIMEOUT_MS. */
    uint32_t timeout_ms;
    /** true to clean/invalidate source and destination buffers around transforms. */
    bool manage_cache;
} im_i2d_config_t;

/**
 * @brief One I2D image plane descriptor.
 *
 * For packed formats such as RGB565, ARGB8888, RAW8, and YUV422, @c y is the
 * image base address and @c uv must be NULL. For NV12, @c y points to the Y
 * plane and @c uv either points to the UV plane or is NULL to use the
 * contiguous layout derived by the HAL.
 */
typedef struct {
    /** Y plane or packed image base address. */
    void *y;
    /** NV12 UV plane address, or NULL for contiguous NV12 / non-planar formats. */
    void *uv;
    /** Y plane or packed image stride in bytes. Zero selects the HAL default. */
    uint32_t stride_y;
    /** NV12 UV plane stride in bytes. Zero selects the HAL default. */
    uint32_t stride_uv;
} im_i2d_plane_t;

/**
 * @brief One I2D image transform descriptor.
 */
typedef struct {
    /** Source image plane information. */
    im_i2d_plane_t src;
    /** Destination image plane information. */
    im_i2d_plane_t dst;
    /** Source image width in pixels. */
    uint32_t width;
    /** Source image height in pixels. */
    uint32_t height;
    /** Source and destination pixel format. */
    im_i2d_format_t format;
    /** Rotation angle. */
    im_i2d_rotate_t rotate;
    /** true to enable horizontal mirror. */
    bool horizontal_mirror;
    /** true to enable vertical flip. */
    bool vertical_flip;
} im_i2d_transform_t;

/**
 * @brief Fill an I2D middleware configuration with default values.
 * @param config Non-NULL configuration structure to initialize.
 * @note The default timeout is IM_I2D_DEFAULT_TIMEOUT_MS, and cache management
 *       is enabled.
 * @note Passing NULL is invalid and has no effect for compatibility with the
 *       SPI middleware initializer. Do not pass an uninitialized configuration
 *       object to im_i2d_init().
 */
void im_i2d_config_struct_init(im_i2d_config_t *config);

/**
 * @brief Fill one I2D transform object with safe default values.
 * @param transform Non-NULL transform object to initialize.
 * @note The default format is IM_I2D_FORMAT_NV12 and the default rotation is
 *       IM_I2D_ROTATE_0. Buffer addresses, dimensions, and strides are cleared.
 * @note Passing NULL is invalid and has no effect for compatibility with the
 *       SPI middleware initializer. Do not pass an uninitialized transform object to
 *       im_i2d_process().
 */
void im_i2d_transform_default(im_i2d_transform_t *transform);

/**
 * @brief Initialize the I2D middleware module and bind it to hardware.
 * @param out_dev Receives the MID-owned device handle after the module is
 *        initialized. It is not modified when validation fails or the module
 *        is already initialized.
 * @param config Initialization configuration copied into the module.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid configuration;
 *         IM_ERR_BUSY when the I2D instance is already initialized;
 *         otherwise a HAL error code.
 * @note On success the module is ready for im_i2d_process().
 * @note This function registers and enables the IRQ, and configures the HAL.
 *       Call it from task or initialization context, not from interrupt context.
 * @note The device object is MID-owned and must not be freed or dereferenced
 *       by the application.
 */
error_code_t im_i2d_init(im_i2d_t **out_dev, const im_i2d_config_t *config);

/**
 * @brief Deinitialize the I2D middleware module and release IRQ/HAL resources.
 * @param dev Device handle initialized by im_i2d_init().
 * @return IM_OK on success, otherwise an error code.
 * @note If a transform is running, it is cancelled internally before resources are
 *       released.
 * @note Call this function from task or shutdown context, not from interrupt
 *       context.
 */
error_code_t im_i2d_deinit(im_i2d_t *dev);

/**
 * @brief Start one I2D transform and wait for it to complete.
 * @param dev Device handle initialized by im_i2d_init().
 * @param transform Transform configuration to process.
 * @param timeout_ms Wait timeout in milliseconds. Zero selects the module
 *        default timeout, then IM_I2D_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on success, IM_ERR_TIMEOUT on timeout, IM_ERR_HARDWARE on
 *         hardware error, otherwise an error code.
 * @note This is a blocking API. The transform runs to completion, timeout,
 *       or cancellation before returning.
 * @note Call this function from task/thread context, not from interrupt context.
 */
error_code_t im_i2d_process(im_i2d_t *dev,
                            const im_i2d_transform_t *transform,
                            uint32_t timeout_ms);

/**
 * @brief Cancel the currently running I2D transform.
 * @param dev Device handle initialized by im_i2d_init().
 * @return IM_ERR_INVALID_STATE when a running transform is cancelled;
 *         otherwise the module's last status when no transform is running.
 * @note Cancelling finalizes cache and state processing.
 * @note Call this function from task context, not from interrupt context.
 */
error_code_t im_i2d_cancel(im_i2d_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_I2D_H */
