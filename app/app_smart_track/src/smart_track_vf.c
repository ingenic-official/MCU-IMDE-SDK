#include "im_log.h"
#include <string.h>

#include "im_vf_graph.h"
#include "im_vf_lvgl.h"
#include "smart_track_app.h"
#include "smart_track_vf.h"

#define SMART_TRACK_I2D_ROTATION IM_VF_ROT_270
#define SMART_TRACK_LVGL_LAYER_ID 1U
#define SMART_TRACK_ROUTE_TIMEOUT_MS 3000U

static im_vf_graph_t *g_smart_track_vf_graph;
static im_vf_subscriber_t *g_smart_track_vf_subscriber;
static im_vf_lvgl_adapter_t g_smart_track_vf_adapter;
static bool g_smart_track_vf_inited;
static bool g_smart_track_vf_started;
/* Boxes are suppressed while a page that must not inherit them is open; the
 * detection keeps running, only the LCD drawing stops. */
static bool g_smart_track_boxes_hidden;
static volatile bool g_smart_track_vf_accept_frames;
static unsigned int g_smart_track_vf_frame_skip = 1U;

static int smart_track_vf_cb(const im_vf_frame_t *frame, void *user_data)
{
    im_vf_img_circular_buf_handle_t buffer = (im_vf_img_circular_buf_handle_t)user_data;

    if (frame == NULL || buffer == NULL || !g_smart_track_vf_accept_frames) {
        return IM_VF_OK;
    }
    if (frame->frame_type != IM_VF_FRAME_CAM_RAW ||
        frame->image.format != IM_VF_FMT_NV12 || frame->image.vaddr[0] == NULL ||
        frame->image.width != SMART_TRACK_CAMERA_WIDTH ||
        frame->image.height != SMART_TRACK_CAMERA_HEIGHT || frame->image.data_size == 0) {
        IM_LOGE("smart_track_vf_cb invalid frame id=%u type=%d fmt=%s %ux%u size=%u\n",
                (unsigned int)frame->image.frame_id, (int)frame->frame_type,
                im_vf_format_name(frame->image.format),
                (unsigned int)frame->image.width, (unsigned int)frame->image.height,
                (unsigned int)frame->image.data_size);
        return IM_VF_ERR_INVALID_ARG;
    }

    if (im_vf_img_circular_buf_write_latest(buffer, &frame->image) != IM_VF_IMG_CIRCULAR_BUF_OK) {
        IM_LOGD("smart_track_vf_cb write failed frame=%u size=%u\n",
                (unsigned int)frame->image.frame_id,
                (unsigned int)frame->image.data_size);
        return IM_VF_ERR_BUSY;
    }

    return IM_VF_OK;
}

void jz_smart_track_vf_set_accept_frames(bool enable)
{
    g_smart_track_vf_accept_frames = enable;
}

int jz_smart_track_vf_set_frame_skip(unsigned int frame_skip)
{
    uint8_t target_fps;

    if (frame_skip == 0U || frame_skip > 30U) {
        return -1;
    }
    g_smart_track_vf_frame_skip = frame_skip;
    target_fps = (uint8_t)(30U / frame_skip);
    if (target_fps == 0U) {
        target_fps = 1U;
    }
    if (!g_smart_track_vf_inited || g_smart_track_vf_graph == NULL) {
        return 0;
    }
    return im_vf_display_set_target_fps(g_smart_track_vf_graph,
                                        SMART_TRACK_DISPLAY_ID, target_fps);
}

unsigned int jz_smart_track_vf_get_frame_skip(void)
{
    return g_smart_track_vf_frame_skip;
}

int jz_smart_track_vf_update_boxes(const im_vf_osd_box_t *boxes, size_t count)
{
    if (!g_smart_track_vf_inited) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (g_smart_track_boxes_hidden) {
        return IM_VF_OK;
    }
    if (boxes == NULL || count == 0) {
        im_vf_display_osd_clear(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS);
        return IM_VF_OK;
    }
    if (count > JZ_SMART_TRACK_DET_MAX_NUM) {
        count = JZ_SMART_TRACK_DET_MAX_NUM;
    }

    return im_vf_display_osd_update(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS,
                                    boxes, count);
}

void jz_smart_track_vf_clear_boxes(void)
{
    im_vf_display_osd_clear(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS);
}

void jz_smart_track_vf_set_boxes_visible(bool visible)
{
    g_smart_track_boxes_hidden = !visible;
    /* Clear on the way in, so the page that opens next does not inherit the
     * boxes already on screen. */
    if (g_smart_track_boxes_hidden && g_smart_track_vf_inited) {
        jz_smart_track_vf_clear_boxes();
    }
}

void jz_smart_track_vf_map_box(im_vf_osd_box_t *box)
{
    int left;
    int top;
    int right;
    int bottom;

    if (box == NULL || !box->valid) {
        return;
    }

    left = box->x + SMART_TRACK_VIDEO_DST_X;
    top = box->y + SMART_TRACK_VIDEO_DST_Y;
    right = left + box->width;
    bottom = top + box->height;

    if (left < 0) {
        left = 0;
    }
    if (top < 0) {
        top = 0;
    }
    if (right > (int)SMART_TRACK_LCD_WIDTH) {
        right = (int)SMART_TRACK_LCD_WIDTH;
    }
    if (bottom > (int)SMART_TRACK_LCD_HEIGHT) {
        bottom = (int)SMART_TRACK_LCD_HEIGHT;
    }
    if (right <= left || bottom <= top) {
        box->valid = false;
        box->width = 0;
        box->height = 0;
        return;
    }

    box->x = left;
    box->y = top;
    box->width = right - left;
    box->height = bottom - top;
}

static void smart_track_vf_fill_cfg(im_vf_graph_cfg_t *cfg)
{
    im_vf_stream_cfg_t *stream;
    im_vf_display_cfg_t *display;
    im_vf_display_layer_cfg_t *layer;

    memset(cfg, 0, sizeof(*cfg));
    cfg->i2d_pool_depth = 2;
    cfg->scaler_pool_depth = 0;
    cfg->stream_count = 1;
    cfg->display_count = 1;

    stream = &cfg->streams[0];
    stream->stream_id = SMART_TRACK_STREAM_ID;
    stream->camera.camera_id = SMART_TRACK_CAMERA_ID;
    stream->camera.enable = true;
    stream->camera.thread_stack_kb = 20;
    stream->i2d.enable = true;
    stream->i2d.rotation = SMART_TRACK_I2D_ROTATION;
    stream->i2d.dst_format = IM_VF_FMT_NV12;

    display = &cfg->displays[0];
    display->display_id = SMART_TRACK_DISPLAY_ID;
    display->device_id = 0;
    display->enable = true;
    display->enable_osd = true;
    display->osd_max_boxes_per_display = JZ_SMART_TRACK_DET_MAX_NUM;
    display->backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    display->mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    display->lcd_size.w = SMART_TRACK_LCD_WIDTH;
    display->lcd_size.h = SMART_TRACK_LCD_HEIGHT;
    display->pool_depth = 2;
    display->target_fps = (uint8_t)(30U / g_smart_track_vf_frame_skip);
    if (display->target_fps == 0U) {
        display->target_fps = 1U;
    }
    /* Layer 0: rotated camera preview. */
    layer = &display->layers[0];
    layer->layer_id = 0;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
    layer->source.stream.stream_id = SMART_TRACK_STREAM_ID;
    layer->source.stream.frame_type = IM_VF_FRAME_I2D;
    layer->dst_rect.x = SMART_TRACK_VIDEO_DST_X;
    layer->dst_rect.y = SMART_TRACK_VIDEO_DST_Y;
    layer->dst_rect.w = SMART_TRACK_VIDEO_DST_W;
    layer->dst_rect.h = SMART_TRACK_VIDEO_DST_H;

    /* Layer 1: LVGL UI borrowed straight from the panel double buffer. */
    display->layer_count = 1;
    {
        im_vf_lvgl_status_t ui_status;

        if (im_vf_lvgl_adapter_get_status(&g_smart_track_vf_adapter, &ui_status) == IM_VF_OK) {
            display->layer_count = 2;
            /* The LVGL adapter owns the panel until the graph is started and
             * the route is handed over, so the display must start suspended. */
            display->start_suspended = true;
            layer = &display->layers[1];
            layer->layer_id = SMART_TRACK_LVGL_LAYER_ID;
            layer->enable = true;
            layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
            layer->source.provider.instance = &g_smart_track_vf_adapter.provider;
            layer->source.provider.policy = IM_VF_BUFFER_BORROW;
            layer->dst_rect.x = 0;
            layer->dst_rect.y = 0;
            layer->dst_rect.w = SMART_TRACK_LCD_WIDTH;
            layer->dst_rect.h = SMART_TRACK_LCD_HEIGHT;
        }
    }
}

int jz_smart_track_vf_init(im_vf_img_circular_buf_handle_t buffer)
{
    im_vf_graph_cfg_t cfg;
    im_vf_subscribe_cfg_t sub_cfg;
    int ret;

    if (buffer == NULL) {
        return -1;
    }
    if (g_smart_track_vf_inited) {
        return 0;
    }

    /* A new session starts with the boxes shown again. */
    g_smart_track_boxes_hidden = false;

    if (g_smart_track_vf_graph != NULL || g_smart_track_vf_adapter.private_data != NULL) {
        IM_LOGE("smart_track previous cleanup incomplete; retry deinit");
        return IM_VF_ERR_BUSY;
    }
    ret = im_vf_graph_create(&g_smart_track_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph create failed ret=%d", ret);
        return ret;
    }
    /* The IMVF LVGL adapter owns the UI layer: it must exist before the graph
     * is initialized so layer 1 can reference its provider. The UI layer is
     * optional, though; if it cannot be set up the graph still runs with the
     * camera preview alone, as the legacy lvgl_overlay path did. */
    ret = im_vf_lvgl_adapter_init(&g_smart_track_vf_adapter,
                                  g_smart_track_vf_graph, SMART_TRACK_DISPLAY_ID);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track lvgl adapter init failed ret=%d, UI layer disabled\n", ret);
    }

    smart_track_vf_fill_cfg(&cfg);
    ret = im_vf_graph_init(g_smart_track_vf_graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph init failed ret=%d\n", ret);
        goto fail;
    }

    ret = im_vf_display_osd_register_source(SMART_TRACK_DISPLAY_ID,
                                            SMART_TRACK_OSD_BUSINESS,
                                            JZ_SMART_TRACK_DET_MAX_NUM,
                                            JZ_SMART_TRACK_DET_DRAW_LINE_WIDTH);
    if (ret < 0) {
        IM_LOGE("smart_track osd register failed ret=%d\n", ret);
        goto fail;
    }
    im_vf_display_osd_set_enable(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS, true);

    memset(&sub_cfg, 0, sizeof(sub_cfg));
    strncpy(sub_cfg.name, "smart_track", sizeof(sub_cfg.name) - 1U);
    sub_cfg.stream_id = SMART_TRACK_STREAM_ID;
    sub_cfg.frame_type = IM_VF_FRAME_CAM_RAW;
    sub_cfg.delivery = IM_VF_DELIVERY_APP_COPY;
    sub_cfg.target_fps = 0;
    sub_cfg.frame_cb = smart_track_vf_cb;
    sub_cfg.user_data = buffer;
    ret = im_vf_subscribe(g_smart_track_vf_graph, &sub_cfg,
                          &g_smart_track_vf_subscriber);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track subscribe failed ret=%d\n", ret);
        im_vf_display_osd_set_enable(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS, false);
        goto fail;
    }

    g_smart_track_vf_accept_frames = false;
    g_smart_track_vf_inited = true;
    return IM_VF_OK;

fail:
    {
        int cleanup_ret = jz_smart_track_vf_deinit();
        return cleanup_ret == IM_VF_OK ? ret : cleanup_ret;
    }
}

void *jz_smart_track_vf_get_camera_handle(void)
{
    return g_smart_track_vf_graph == NULL ? NULL :
        im_vf_camera_get_handle(g_smart_track_vf_graph, SMART_TRACK_CAMERA_ID);
}

int jz_smart_track_vf_start(void)
{
    int ret;

    if (!g_smart_track_vf_inited || g_smart_track_vf_graph == NULL) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (g_smart_track_vf_started) {
        return IM_VF_OK;
    }

    ret = im_vf_graph_start(g_smart_track_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph start failed ret=%d\n", ret);
        return ret;
    }

    {
        im_vf_lvgl_status_t ui_status;

        if (im_vf_lvgl_adapter_get_status(&g_smart_track_vf_adapter, &ui_status) == IM_VF_OK) {
            ret = im_vf_lvgl_adapter_set_route(&g_smart_track_vf_adapter,
                                               IM_VF_LVGL_ROUTE_GRAPH,
                                               SMART_TRACK_ROUTE_TIMEOUT_MS);
            if (ret != IM_VF_OK) {
                IM_LOGE("smart_track lvgl route failed ret=%d\n", ret);
                int stop_ret = jz_smart_track_vf_stop();
                return stop_ret == IM_VF_OK ? ret : stop_ret;
            }
        }
    }

    g_smart_track_vf_started = true;
    return IM_VF_OK;
}

int jz_smart_track_vf_stop(void)
{
    int ret = IM_VF_OK;

    g_smart_track_vf_accept_frames = false;
    if (!g_smart_track_vf_inited || g_smart_track_vf_graph == NULL) {
        return IM_VF_OK;
    }

    /* Also recover a partially failed start/route switch. */
    if (g_smart_track_vf_adapter.private_data != NULL) {
        ret = im_vf_lvgl_adapter_set_route(&g_smart_track_vf_adapter,
                                           IM_VF_LVGL_ROUTE_DIRECT, 5000U);
        if (ret != IM_VF_OK) {
            IM_LOGE("smart_track lvgl return direct failed ret=%d", ret);
            return ret;
        }
    }
    ret = im_vf_graph_stop(g_smart_track_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph stop failed ret=%d", ret);
        return ret;
    }
    g_smart_track_vf_started = false;
    if (g_smart_track_vf_subscriber != NULL) {
        int unsub_ret = im_vf_unsubscribe(g_smart_track_vf_graph,
                                          g_smart_track_vf_subscriber);
        if (unsub_ret != IM_VF_OK)
            return unsub_ret;
        g_smart_track_vf_subscriber = NULL;
    }
    return ret;
}

int jz_smart_track_vf_deinit(void)
{
    int ret;

    if (g_smart_track_vf_graph == NULL && g_smart_track_vf_adapter.private_data == NULL) {
        return IM_VF_OK;
    }

    ret = jz_smart_track_vf_stop();
    if (ret != IM_VF_OK)
        return ret;
    im_vf_display_osd_clear(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS);
    im_vf_display_osd_set_enable(SMART_TRACK_DISPLAY_ID, SMART_TRACK_OSD_BUSINESS, false);
    if (g_smart_track_vf_graph != NULL) {
        int deinit_ret = im_vf_graph_deinit(g_smart_track_vf_graph);
        /* An init failure can leave an acquired but uninitialized slot. */
        if (deinit_ret != IM_VF_OK &&
            (g_smart_track_vf_inited || deinit_ret != IM_VF_ERR_INVALID_ARG)) {
            IM_LOGE("smart_track graph deinit failed ret=%d; handle retained", deinit_ret);
            return deinit_ret;
        }
    }
    g_smart_track_vf_inited = false;
    if (g_smart_track_vf_adapter.private_data != NULL) {
        int adapter_ret = im_vf_lvgl_adapter_deinit(&g_smart_track_vf_adapter);
        if (adapter_ret != IM_VF_OK)
            return adapter_ret;
    }
    if (g_smart_track_vf_graph != NULL) {
        ret = im_vf_graph_destroy(&g_smart_track_vf_graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("smart_track graph destroy failed ret=%d; handle retained", ret);
            return ret;
        }
    }
    g_smart_track_vf_subscriber = NULL;
    g_smart_track_vf_inited = false;
    g_smart_track_vf_started = false;
    g_smart_track_vf_accept_frames = false;
    g_smart_track_vf_frame_skip = 1U;
    return ret;
}
