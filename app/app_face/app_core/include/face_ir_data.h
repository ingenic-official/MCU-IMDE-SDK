#ifndef FACE_IR_DATA_H
#define FACE_IR_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include "im_vf_img_circular_buffer.h"
#include "im_vf.h"

/**
 * Initialize the IR data buffer
 * @param capacity Maximum number of frames the buffer can hold
 * @param max_data_size Max data size of a single frame, sized as the NV12
 *        size of the I2D output resolution
 * @return 0 if initialized or already initialized, negative value on allocation failure
 */
int im_face_ir_data_init(size_t capacity, size_t max_data_size);

/**
 * Release the IR data buffer
 */
void im_face_ir_data_deinit(void);

/**
 * Register the face_ir dedicated video data service
 * @return 0 if registered or already registered, negative value on failure
 */
int im_face_ir_data_service_init(im_vf_graph_t *graph);

/**
 * Unregister the face_ir dedicated video data service
 */
void im_face_ir_data_service_deinit(void);

/**
 * Read one image frame from the IR data buffer
 * @param frame Output parameter, returns the image frame read
 * @return true on success, false on failure
 */
bool im_face_ir_data_read(const im_vf_image_t **frame);

/**
 * Release an IR image frame that has been read
 * @param frame Image frame successfully returned by im_face_ir_data_read()
 */
void im_face_ir_data_release(const im_vf_image_t *frame);

/**
 * Control whether the IR data service accepts video callback frames
 * @param enabled true to allow enqueue, false to drop subsequent callback frames
 */
void im_face_ir_data_set_enabled(bool enabled);

/**
 * Set to save the next face_ir service frame.
 */
void im_face_ir_set_save_pic(void);

/**
 * Save the current face_ir service frame.
 * @param frame Image frame successfully returned by im_face_ir_data_read()
 */
void im_face_ir_save_pic(const im_vf_image_t *frame);

#endif

