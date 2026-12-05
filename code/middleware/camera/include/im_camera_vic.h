/**
 * @file im_camera_vic.h
 * @brief Camera capture middleware APIs for the G32S10 camera capture path.
 */
#ifndef IM_CAMERA_VIC_H
#define IM_CAMERA_VIC_H

#include "im_error.h"
#include "im_types.h"
#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t index;
    uint32_t width;
    uint32_t height;
    camera_pixel_format_t pixel_format;
    /** Meaningful only when @ref pixel_format is CAMERA_PIXEL_FORMAT_YUV422. */
    camera_yuv422_byte_order_t yuv422_byte_order;
    uint32_t size;
    uint32_t paddr;
    void *vaddr;
    uint32_t sequence;
    uint64_t timestamp_us;
} camera_frame_info_t;

typedef struct {
    uint32_t frame_done_count;
    uint32_t frame_error_count;
} camera_frame_stats_t;

typedef struct camera_device camera_device_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    camera_pixel_format_t pixel_format;
    /** Meaningful only when @ref pixel_format is CAMERA_PIXEL_FORMAT_YUV422. */
    camera_yuv422_byte_order_t yuv422_byte_order;
    uint32_t line_length;
    uint32_t frame_size;
    uint32_t frame_align_size;
    uint32_t uv_data_offset;
    uint32_t frame_count;
    uint32_t paddr;
    void *mapped_mem;
} camera_status_t;

/**
 * @brief Register one sensor with its matching camera hardware index.
 * @param index Camera index used by the public APIs and ISP/VIC/CIM resources.
 * @param sensor_ops Sensor operations. The operations are copied.
 * @param port_config Sensor port configuration (I2C device, power/reset
 *                    signals). The optional init callback of @p sensor_ops
 *                    is invoked internally with this configuration.
 * @return IM_OK on success, or an error code.
 * @note Keep the configured port resources valid for the lifetime of the
 *       registered device.
 */
error_code_t camera_register_device(uint32_t index,
                                    const camera_sensor_ops_t *sensor_ops,
                                    const camera_sensor_port_config_t *port_config);

/**
 * @brief Get a registered camera device handle by hardware index.
 * @param index Camera hardware instance index.
 * @return Camera device handle on success, or NULL when index is invalid or
 *         no sensor has been registered on this index.
 * @note Index is only used for discovery/binding. Runtime camera operations
 *       should use the returned device handle.
 */
camera_device_t *camera_detect(uint32_t index);

/**
 * @brief Open and configure a registered camera device.
 * @param dev Camera device returned by camera_detect().
 * @return IM_OK on success, or an error code.
 * @note The registered sensor declares both its input format and its default
 *       output format in its sensor attribute. This function configures the
 *       capture path with the sensor-declared default output format, powers on
 *       the sensor, and allocates capture buffers. Use camera_set_format()
 *       after open (and before camera_start()) to request a different format.
 */
error_code_t camera_open(camera_device_t *dev);

/**
 * @brief Change the capture output format of an opened camera.
 * @param dev Camera device returned by camera_detect().
 * @param output_pixel_format Requested format written to application frame buffers.
 * @return IM_OK on success, or an error code.
 * @note Must be called after camera_open() and before camera_start(). The
 *       capture path is reconfigured and buffers are reallocated; the sensor
 *       stays powered. Calling with the current format is a no-op returning
 *       IM_OK.
 */
error_code_t camera_set_format(camera_device_t *dev,
                               camera_pixel_format_t output_pixel_format);

/**
 * @brief Start camera streaming.
 * @param dev Camera device returned by camera_detect().
 * @return IM_OK on success, or an error code.
 * @note Configures the VIC/ISP path and submits one WDMA buffer. Each frame
 *       completion must rearm WDMA in time for the next frame. Unread frames
 *       are replaced by the latest completion; at most one frame is borrowed.
 */
error_code_t camera_start(camera_device_t *dev);

/**
 * @brief Stop camera streaming.
 * @param dev Camera device returned by camera_detect().
 * @return IM_OK on success, or an error code.
 * @note Prepared buffers are kept for a later camera_start().
 */
error_code_t camera_stop(camera_device_t *dev);

/**
 * @brief Close a camera instance.
 * @param dev Camera device returned by camera_detect().
 * @return None.
 * @note Stops streaming and releases IRQ, buffers, sensor, and board resources.
 */
void camera_close(camera_device_t *dev);

/**
 * @brief Set the sensor frame rate.
 * @param dev Camera device returned by camera_detect().
 * @param fps Frame rate in frames per second.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_set_fps(camera_device_t *dev, uint32_t fps);

/**
 * @brief Read the sensor frame rate.
 * @param dev Camera device returned by camera_detect().
 * @param fps_out Output frame rate in frames per second.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_get_fps(camera_device_t *dev, uint32_t *fps_out);

/**
 * @brief Set sensor gain.
 * @param dev Camera device returned by camera_detect().
 * @param gain Sensor gain value.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_set_gain(camera_device_t *dev, uint32_t gain);

/**
 * @brief Read sensor gain.
 * @param dev Camera device returned by camera_detect().
 * @param gain_out Output sensor gain value.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_get_gain(camera_device_t *dev, uint32_t *gain_out);

/**
 * @brief Set sensor exposure.
 * @param dev Camera device returned by camera_detect().
 * @param exposure Sensor exposure value.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_set_exposure(camera_device_t *dev, uint32_t exposure);

/**
 * @brief Read sensor exposure.
 * @param dev Camera device returned by camera_detect().
 * @param exposure_out Output sensor exposure value.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_get_exposure(camera_device_t *dev, uint32_t *exposure_out);

/**
 * @brief Wait for the latest completed frame.
 * @param dev Camera device returned by camera_detect().
 * @param timeout_ms Timeout in milliseconds. Use 0 for a non-blocking poll.
 * @return Frame virtual address, or NULL on timeout or error.
 * @note Return the buffer with camera_put_frame() before another wait.
 */
void *camera_wait_frame(camera_device_t *dev, uint32_t timeout_ms);

/**
 * @brief Wait for the latest completed frame and report its metadata.
 * @param dev Camera device returned by camera_detect().
 * @param frame_out Output frame descriptor. @c sequence is the WDMA
 *                  completion counter and @c timestamp_us is the completion
 *                  time in microseconds since boot.
 * @param timeout_ms Timeout in milliseconds. Use 0 for a non-blocking poll.
 * @return IM_OK on success, IM_ERR_TIMEOUT on timeout, IM_ERR_BUSY if a frame
 *         is already borrowed, or another error code.
 * @note Return the buffer with camera_put_frame(dev, frame_out->vaddr).
 */
error_code_t camera_wait_frame_info(camera_device_t *dev,
                                    camera_frame_info_t *frame_out,
                                    uint32_t timeout_ms);

/**
 * @brief Return a frame buffer to the camera middleware.
 * @param dev Camera device returned by camera_detect().
 * @param buffer Frame buffer returned by camera_wait_frame().
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_put_frame(camera_device_t *dev, void *buffer);

/**
 * @brief Get the number of completed frames available to users.
 * @param dev Camera device returned by camera_detect().
 * @return Available frame count, or 0 for an invalid device.
 */
uint32_t camera_get_available_frame_count(camera_device_t *dev);

/**
 * @brief Check whether a camera instance is streaming.
 * @param dev Camera device returned by camera_detect().
 * @return true if streaming, otherwise false.
 */
bool camera_is_streaming(camera_device_t *dev);

/**
 * @brief Query the current frame wait error state.
 * @param dev Camera device returned by camera_detect().
 * @return IM_OK when ready, or an error code.
 */
error_code_t camera_get_frame_error(camera_device_t *dev);

/**
 * @brief Read the current buffer and format status.
 * @param dev Camera device returned by camera_detect().
 * @param status_out Output camera status.
 * @return IM_OK on success, or an error code.
 * @note Returned memory pointers remain owned by the camera middleware.
 */
error_code_t camera_get_status(camera_device_t *dev, camera_status_t *status_out);

/**
 * @brief Read frame completion statistics.
 * @param dev Camera device returned by camera_detect().
 * @param stats_out Output frame statistics.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_get_frame_stats(camera_device_t *dev, camera_frame_stats_t *stats_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_CAMERA_VIC_H */
