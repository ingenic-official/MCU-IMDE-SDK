/**
 * @file im_camera_frame.h
 * @brief Internal VIC camera frame buffer and queue APIs.
 */
#ifndef IM_CAMERA_FRAME_H
#define IM_CAMERA_FRAME_H

#include "im_camera_device.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Release all frame buffers owned by one camera device.
 * @param dev Camera device object.
 * @return None.
 * @note Clears frame queues, format state, and frame statistics.
 */
void camera_release_buffers(camera_device_t *dev);

/**
 * @brief Allocate frame descriptors and DMA buffers.
 * @param dev Camera device object.
 * @param format Prepared frame format context.
 * @return IM_OK on success, or an error code.
 * @note One extra internal frame is allocated for WDMA pipelining.
 */
error_code_t camera_allocate_buffers(camera_device_t *dev,
                                     const camera_format_context_t *format);

/**
 * @brief Get the physical base address of the first frame buffer.
 * @param dev Camera device object.
 * @return Physical base address, or 0 when no frame buffer is allocated.
 */
uint32_t camera_get_buffer_phys_base(const camera_device_t *dev);

/**
 * @brief Return a frame buffer by virtual address.
 * @param dev Camera device object.
 * @param buffer Frame buffer returned by camera_wait_frame().
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_enqueue_buffer(camera_device_t *dev, void *buffer);

/**
 * @brief Drop completed frames from the usable queue.
 * @param dev Camera device object.
 * @param frames Maximum number of usable frames to discard.
 * @return None.
 */
void camera_skip_usable_frames(camera_device_t *dev, uint32_t frames);

/**
 * @brief Reset frame queues and counters.
 * @param dev Camera device object.
 * @return None.
 */
void camera_reset_lists(camera_device_t *dev);

/**
 * @brief Submit the first WDMA frame from the free queue.
 * @param dev Camera device object.
 * @return IM_OK on success, or an error code.
 * @note Each subsequent address is submitted in the frame completion handler.
 */
error_code_t camera_prime_wdma(camera_device_t *dev);

/**
 * @brief Dequeue the latest completed frame.
 * @param dev Camera device object.
 * @param frame_out Output frame descriptor.
 * @param timeout_ms Timeout in milliseconds; 0 means polling.
 * @return IM_OK on success, or an error code.
 * @note Return the frame with camera_enqueue_frame() after use. A second
 *       dequeue while a user frame is held returns IM_ERR_BUSY.
 */
error_code_t camera_dequeue_frame(camera_device_t *dev,
                                  camera_frame_info_t *frame_out,
                                  uint32_t timeout_ms);

/**
 * @brief Return a dequeued frame to the free queue.
 * @param dev Camera device object.
 * @param frame Frame descriptor from camera_dequeue_frame().
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_enqueue_frame(camera_device_t *dev, const camera_frame_info_t *frame);

/**
 * @brief Handle one WDMA completion event.
 * @param dev Camera device object.
 * @return None.
 */
void camera_handle_wdma_done(camera_device_t *dev, bool drop_completed_frame);

#ifdef __cplusplus
}
#endif

#endif /* IM_CAMERA_FRAME_H */
