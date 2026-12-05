#ifndef IM_VF_IMG_CIRCULAR_BUFFER_H
#define IM_VF_IMG_CIRCULAR_BUFFER_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "im_vf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    IM_VF_IMG_CIRCULAR_BUF_OK = 0,
    IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_ARG,
    IM_VF_IMG_CIRCULAR_BUF_ERR_NO_MEMORY,
    IM_VF_IMG_CIRCULAR_BUF_ERR_EMPTY,
    IM_VF_IMG_CIRCULAR_BUF_ERR_FULL,
    IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY,
    IM_VF_IMG_CIRCULAR_BUF_ERR_INVALID_STATE,
    IM_VF_IMG_CIRCULAR_BUF_ERR_NOT_SUPPORTED,
};

typedef struct im_vf_img_circular_buf *im_vf_img_circular_buf_handle_t;

/**
 * Create an image circular buffer.
 * @param capacity Maximum number of frames.
 * @param max_data_size Maximum data size per frame, in bytes.
 * @param out_handle Output buffer handle; set to NULL on failure.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 */
int im_vf_img_circular_buf_create(size_t capacity, size_t max_data_size, im_vf_img_circular_buf_handle_t *out_handle);

/**
 * Prefill the UV components of all frame buffers with the neutral value.
 * @param handle Buffer handle.
 * @param width Frame width, in pixels.
 * @param height Frame height, in pixels.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 */
int im_vf_img_circular_buf_prefill_uv(im_vf_img_circular_buf_handle_t handle, uint16_t width, uint16_t height);

/**
 * Write an image frame (producer).
 * @param handle Buffer handle.
 * @param frame Image metadata and pixel addresses.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 *         Requires available capacity and an unused target frame.
 */
int im_vf_img_circular_buf_write(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame);

/**
 * Write the latest image frame (producer).
 *
 * Preserve the frame in use and overwrite pending frames with the latest data so slow consumers
 * skip stale frames. Writing fails if capacity is 1 and its only frame is in use.
 *
 * @param handle Buffer handle.
 * @param frame Image metadata and pixel addresses.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 */
int im_vf_img_circular_buf_write_latest(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame);

/**
 * Write a GREY/NV12 luma plane as NV12 with neutral chroma.
 * Other input formats return ERR_NOT_SUPPORTED without writing.
 * @param handle Buffer handle.
 * @param frame Source GREY/NV12 image metadata; the output format is NV12.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 */
int im_vf_img_circular_buf_write_grey_as_nv12(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame);


/**
 * Write only the Y component of a GREY/NV12 frame into a buffer with NV12 layout.
 * Other input formats return ERR_NOT_SUPPORTED without writing.
 * @param handle Buffer handle.
 * @param frame Source GREY/NV12 image metadata; the output format is NV12.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 */
int im_vf_img_circular_buf_write_y_only(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame);

/**
 * Write a packed YUYV frame as grey NV12.
 * The Y component is taken from the even bytes of each row; the U/V plane is filled with 0x80.
 * The frame must have an even width and height and a stride of at least width * 2 bytes.
 * Other input formats return ERR_NOT_SUPPORTED without writing.
 * @param handle Buffer handle.
 * @param frame Source YUYV image metadata; the output format is NV12.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 */
int im_vf_img_circular_buf_write_yuyv_as_grey(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame);

/**
 * Read an image frame (consumer).
 * @param handle Buffer handle.
 * @param frame Output internal frame pointer; release it by calling release.
 * @return IM_VF_IMG_CIRCULAR_BUF_OK on success; otherwise an error code.
 *         Requires a nonempty buffer.
 */
int im_vf_img_circular_buf_read(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t **frame);

/**
 * Release an image frame after consumer use.
 * @param handle Buffer handle.
 * @param frame Frame to release; must be a pointer returned by read.
 */
int im_vf_img_circular_buf_release(im_vf_img_circular_buf_handle_t handle, const im_vf_image_t *frame);

/**
 * Check whether the buffer is empty.
 * @param handle Buffer handle.
 * @return true if empty; otherwise false.
 */
bool im_vf_img_circular_buf_is_empty(im_vf_img_circular_buf_handle_t handle);

/**
 * Check whether the buffer is full.
 * @param handle Buffer handle.
 * @return true if full; otherwise false.
 */
bool im_vf_img_circular_buf_is_full(im_vf_img_circular_buf_handle_t handle);

/**
 * Destroy the buffer.
 * @param handle Buffer handle.
 */
int im_vf_img_circular_buf_destroy(im_vf_img_circular_buf_handle_t handle);

// Get the write index.
int im_vf_img_circular_buf_get_write_index(im_vf_img_circular_buf_handle_t handle, size_t *out_index);

// Get the read index.
int im_vf_img_circular_buf_get_read_index(im_vf_img_circular_buf_handle_t handle, size_t *out_index);

#ifdef __cplusplus
}
#endif

#endif // IM_VF_IMG_CIRCULAR_BUFFER_H
