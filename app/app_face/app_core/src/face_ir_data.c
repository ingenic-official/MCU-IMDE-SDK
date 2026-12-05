#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "im_log.h"
#include "save_pic.h"
#include "face_internal.h"
#include "face_ir_data.h"

/* IR data boundary only holds the camera0 I2D rotated algorithm input buffer; it
 * does not reuse the color face face_data. */
static im_vf_img_circular_buf_handle_t g_face_ir_buf = NULL;
static int g_face_ir_last_frame_id = 0;
static bool g_face_ir_data_enabled = false;
static volatile bool g_face_ir_save_pic = false;
static im_vf_graph_t *g_face_ir_graph = NULL;
static im_vf_subscriber_t *g_face_ir_sub = NULL;

static int face_ir_data_cb(const im_vf_frame_t *frame, void *user_data);
static bool face_ir_data_write_grey_as_nv12(im_vf_img_circular_buf_handle_t buffer,
                                            const im_vf_image_t *frame);

/**
 * Initialize the IR data buffer
 * @param capacity Maximum number of frames the buffer can hold
 * @param max_data_size Max data size of a single frame, sized as the NV12
 *        size of the I2D output resolution
 * @return 0 if initialized or already initialized, negative value on allocation failure
 */
int im_face_ir_data_init(size_t capacity, size_t max_data_size)
{
    if (g_face_ir_buf) {
        return 0;
    }

    im_vf_img_circular_buf_create(capacity, max_data_size, &g_face_ir_buf);
    if (!g_face_ir_buf) {
        IM_LOGE(
                     "face_ir data buffer create failed, capacity=%zu, size=%zu\n",
                     capacity,
                     max_data_size);
        return -1;
    }

    im_vf_img_circular_buf_prefill_uv(g_face_ir_buf, FACE_IMG_BUF_WIDTH,
                             FACE_IMG_BUF_HEIGHT);

    g_face_ir_last_frame_id = 0;
    g_face_ir_data_enabled = false;
    IM_LOGI("face_ir data buffer created, capacity=%zu, max_size=%zu\n",
                capacity,
                max_data_size);

    return 0;
}

/**
 * Release the IR data buffer
 */
void im_face_ir_data_deinit(void)
{
    if (g_face_ir_sub != NULL && g_face_ir_graph != NULL) {
        im_vf_unsubscribe(g_face_ir_graph, g_face_ir_sub);
    }
    g_face_ir_sub = NULL;
    g_face_ir_graph = NULL;

    if (g_face_ir_buf) {
        im_vf_img_circular_buf_destroy(g_face_ir_buf);
        g_face_ir_buf = NULL;
    }

    g_face_ir_last_frame_id = 0;
    g_face_ir_data_enabled = false;
    g_face_ir_save_pic = false;
}

/**
 * Register the face_ir dedicated video data service
 * @return 0 if registered or already registered, negative value on failure
 */
int im_face_ir_data_service_init(im_vf_graph_t *graph)
{
    im_vf_subscribe_cfg_t config;
    int ret;

    if (graph == NULL) {
        return -1;
    }

    if (g_face_ir_sub != NULL) {
        if (g_face_ir_graph == graph) {
            return 0;
        }
        im_face_ir_data_deinit();
    }

    memset(&config, 0, sizeof(config));
    strncpy(config.name, "face_ir_rec", sizeof(config.name) - 1U);
    config.stream_id = FACE_IR_CAMERA_INDEX;
    config.frame_type = IM_VF_FRAME_I2D;
    config.delivery = IM_VF_DELIVERY_REF_SHORT;
    config.target_fps = 10;
    config.frame_cb = face_ir_data_cb;
    config.user_data = g_face_ir_buf;

    ret = im_vf_subscribe(graph, &config, &g_face_ir_sub);
    if (ret != IM_VF_OK) {
        return ret;
    }

    g_face_ir_graph = graph;
    return 0;
}

/**
 * Unregister the face_ir dedicated video data service
 */
void im_face_ir_data_service_deinit(void)
{
    if (g_face_ir_sub != NULL && g_face_ir_graph != NULL) {
        im_vf_unsubscribe(g_face_ir_graph, g_face_ir_sub);
    }
    g_face_ir_sub = NULL;
    g_face_ir_graph = NULL;
}

/**
 * Read one image frame from the IR data buffer
 * @param frame Output parameter, returns the image frame read
 * @return true on success, false on failure
 */
bool im_face_ir_data_read(const im_vf_image_t **frame)
{
    int frame_id;

    if (!g_face_ir_buf || !frame) {
        return false;
    }

    if (im_vf_img_circular_buf_is_empty(g_face_ir_buf)) {
        return false;
    }

    if (im_vf_img_circular_buf_read(g_face_ir_buf, frame) != IM_VF_IMG_CIRCULAR_BUF_OK || !*frame) {
        size_t write_index = 0;
        size_t read_index = 0;
        im_vf_img_circular_buf_get_write_index(g_face_ir_buf, &write_index);
        im_vf_img_circular_buf_get_read_index(g_face_ir_buf, &read_index);
        IM_LOGE(
                     "face_ir read frame failed, write_idx=%d, read_idx=%d\n",
                     (int)write_index,
                     (int)read_index);
        return false;
    }

    frame_id = (int)(*frame)->frame_id;
    if (frame_id <= g_face_ir_last_frame_id) {
        im_vf_img_circular_buf_release(g_face_ir_buf, *frame);
        *frame = NULL;
        IM_LOGW(
                       "face_ir drop repeated frame, current=%d, last=%d\n",
                       frame_id,
                       g_face_ir_last_frame_id);
        return false;
    }

    g_face_ir_last_frame_id = frame_id;
    return true;
}

/**
 * Release an IR image frame that has been read
 * @param frame Image frame successfully returned by im_face_ir_data_read()
 */
void im_face_ir_data_release(const im_vf_image_t *frame)
{
    if (g_face_ir_buf && frame) {
        im_vf_img_circular_buf_release(g_face_ir_buf, frame);
    }
}

/**
 * Control whether the IR data service accepts video callback frames
 * @param enabled true to allow enqueue, false to drop subsequent callback frames
 */
void im_face_ir_data_set_enabled(bool enabled)
{
    g_face_ir_data_enabled = enabled;
}

/**
 * Set to save the next face_ir service frame.
 */
void im_face_ir_set_save_pic(void)
{
    g_face_ir_save_pic = true;
}

/**
 * Save the current face_ir service frame.
 */
void im_face_ir_save_pic(const im_vf_image_t *frame)
{
    if (!g_face_ir_save_pic || frame == NULL) {
        return;
    }

    g_face_ir_save_pic = false;

    im_save_pic_save_raw("face_ir_app_frame",
                         frame->vaddr[0],
                         frame->data_size,
                         frame->width,
                         frame->height);
}

/**
 * Receive camera0 I2D frames dispatched by im_vf and write them into the IR data buffer
 */
static int face_ir_data_cb(const im_vf_frame_t *frame, void *user_data)
{
    im_vf_img_circular_buf_handle_t buffer = user_data;

    if (!frame || !g_face_ir_data_enabled || frame->camera_id != FACE_IR_CAMERA_INDEX) {
        return 0;
    }

    if (!buffer) {
        IM_LOGE("face_ir buffer is NULL while enabled\n");
        return 0;
    }

    if (!face_ir_data_write_grey_as_nv12(buffer, &frame->image)) {
        IM_LOGD(
                     "face_ir write grey frame failed, frame=%u fmt=%s\n",
                     (unsigned int)frame->image.frame_id,
                     im_vf_format_name(frame->image.format));
    }

    return 0;
}

/**
 * Convert a camera0 I2D GREY frame into an NV12 frame the algorithm accepts and
 * write it into the buffer
 */
static bool face_ir_data_write_grey_as_nv12(im_vf_img_circular_buf_handle_t buffer,
                                            const im_vf_image_t *frame)
{
    const uint8_t *buf;
    size_t y_size;

    if (!frame || !buffer) {
        return false;
    }

    buf = (const uint8_t *)frame->vaddr[0];
    if (!buf) {
        return false;
    }

    im_vf_image_t image;
    if (frame->data_size == 0) {
        image = *frame;
        image.data_size = im_vf_img_calc_size(frame->format, frame->width,
                                               frame->height, frame->stride[0]);
        frame = &image;
    }

    y_size = (size_t)frame->width * (size_t)frame->height;
    if (frame->data_size < y_size || im_vf_img_circular_buf_is_full(buffer)) {
        return false;
    }

    return im_vf_img_circular_buf_write_y_only(buffer, frame) == IM_VF_IMG_CIRCULAR_BUF_OK;
}

