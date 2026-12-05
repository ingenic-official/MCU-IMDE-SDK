#include <string.h>
#include "im_log.h"
#include "ivs_common.h"
#include "save_pic.h"
#include "face_internal.h"
#include "face_data.h"

static im_vf_img_circular_buf_handle_t g_camera_buf = NULL;
static int g_last_frame_id = 0;
static bool g_face_data_enabled = false;
static volatile bool g_face_data_save_pic = false;
static im_vf_graph_t *g_face_data_graph = NULL;
static im_vf_subscriber_t *g_face_data_sub = NULL;

static int face_data_write_frame(im_vf_img_circular_buf_handle_t buffer,
                                  const im_vf_image_t *frame)
{
    const uint8_t *face_buf;

    if (!frame || !buffer) {
        return -1;
    }

    face_buf = (const uint8_t *)frame->vaddr[0];
    if (!face_buf) {
        return -1;
    }


    im_vf_image_t image;
    if (frame->data_size == 0) {
        image = *frame;
        image.data_size = im_vf_img_calc_size(frame->format, frame->width,
                                               frame->height, frame->stride[0]);
        frame = &image;
    }

    if (frame->format == IM_VF_FMT_GREY) {
        return im_vf_img_circular_buf_write_grey_as_nv12(buffer, frame) == IM_VF_IMG_CIRCULAR_BUF_OK ? 0 : -1;
    }

    if (frame->data_size == 0) {
        return -1;
    }

    if (im_vf_img_circular_buf_is_full(buffer)) {
        return -1;
    }

    return im_vf_img_circular_buf_write(buffer, frame) == IM_VF_IMG_CIRCULAR_BUF_OK ? 0 : -1;
}

static int face_data_cb(const im_vf_frame_t *frame, void *user_data)
{
    im_vf_img_circular_buf_handle_t buffer = user_data;

    if (!g_face_data_enabled || frame == NULL || frame->camera_id != FACE_RGB_CAMERA_INDEX) {
        return 0;
    }

    if (face_data_write_frame(buffer, &frame->image) < 0) {
        IM_LOGD(
                     "face_data drop frame=%u fmt=%s\n",
                     (unsigned int)frame->image.frame_id,
                     im_vf_format_name(frame->image.format));
    }

    return 0;
}

int im_face_data_init(size_t capacity, size_t max_data_size)
{
    if (g_camera_buf) {
        return 0;
    }

    im_vf_img_circular_buf_create(capacity, max_data_size, &g_camera_buf);
    if (!g_camera_buf) {
        IM_LOGE("Failed to create image buffers\n");
        return -1;
    }

    g_last_frame_id = 0;
    return 0;
}

void im_face_data_deinit(void)
{
    if (g_face_data_sub != NULL && g_face_data_graph != NULL) {
        im_vf_unsubscribe(g_face_data_graph, g_face_data_sub);
    }
    g_face_data_sub = NULL;
    g_face_data_graph = NULL;

    if (g_camera_buf) {
        im_vf_img_circular_buf_destroy(g_camera_buf);
        g_camera_buf = NULL;
    }
    g_last_frame_id = 0;
    g_face_data_enabled = false;
    g_face_data_save_pic = false;
}

int im_face_data_service_init(im_vf_graph_t *graph)
{
    im_vf_subscribe_cfg_t config;
    int ret;

    if (graph == NULL) {
        return -1;
    }

    if (g_face_data_sub != NULL) {
        if (g_face_data_graph == graph) {
            return 0;
        }
        im_face_data_deinit();
    }

    memset(&config, 0, sizeof(config));
    strncpy(config.name, "face_rec", sizeof(config.name) - 1U);
    config.stream_id = FACE_RGB_CAMERA_INDEX;
    config.frame_type = IM_VF_FRAME_I2D;
    config.delivery = IM_VF_DELIVERY_REF_SHORT;
    config.target_fps = 0;
    config.frame_cb = face_data_cb;
    config.user_data = g_camera_buf;

    ret = im_vf_subscribe(graph, &config, &g_face_data_sub);
    if (ret != IM_VF_OK) {
        return ret;
    }

    g_face_data_graph = graph;
    return 0;
}

void im_face_data_service_deinit(void)
{
    if (g_face_data_sub != NULL && g_face_data_graph != NULL) {
        im_vf_unsubscribe(g_face_data_graph, g_face_data_sub);
    }
    g_face_data_sub = NULL;
    g_face_data_graph = NULL;
}

bool im_face_data_read(const im_vf_image_t **frame)
{
    int frame_id;

    if (!g_camera_buf || !frame) {
        return false;
    }

    if (im_vf_img_circular_buf_is_empty(g_camera_buf)) {
        return false;
    }

    if (im_vf_img_circular_buf_read(g_camera_buf, frame) != IM_VF_IMG_CIRCULAR_BUF_OK || !*frame) {
        size_t write_index = 0;
        size_t read_index = 0;
        im_vf_img_circular_buf_get_write_index(g_camera_buf, &write_index);
        im_vf_img_circular_buf_get_read_index(g_camera_buf, &read_index);
        IM_LOGE(
                     "face_data read frame failed, write_idx=%d, read_idx=%d\n",
                     (int)write_index,
                     (int)read_index);
        return false;
    }

    frame_id = (int)(*frame)->frame_id;
    if (frame_id <= g_last_frame_id) {
        im_vf_img_circular_buf_release(g_camera_buf, *frame);
        *frame = NULL;
        IM_LOGW(
                       "face_data drop repeated frame, current=%d, last=%d\n",
                       frame_id,
                       g_last_frame_id);
        return false;
    }

    g_last_frame_id = frame_id;
    return true;
}

void im_face_data_release(const im_vf_image_t *frame)
{
    if (g_camera_buf && frame) {
        im_vf_img_circular_buf_release(g_camera_buf, frame);
    }
}

void im_face_data_set_enabled(bool enabled)
{
    g_face_data_enabled = enabled;
}

void im_face_data_reset_seq(void)
{
    g_last_frame_id = 0;
}

void im_face_set_save_pic(void)
{
    g_face_data_save_pic = true;
}

void im_face_save_pic(const im_vf_image_t *frame)
{
    if (!g_face_data_save_pic || frame == NULL) {
        return;
    }

    g_face_data_save_pic = false;

    im_save_pic_save_raw("face_rgb_app_frame",
                         frame->vaddr[0],
                         frame->data_size,
                         frame->width,
                         frame->height);
}

