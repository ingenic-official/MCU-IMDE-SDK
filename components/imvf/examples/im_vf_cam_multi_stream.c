#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

/* Save each I2D frame from both cameras to the SD card for inspection. */
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_SAVE_YUV       1
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_CAMERA0_ID     0U
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_CAMERA1_ID     1U
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM0_ID     0U
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM1_ID     1U
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_TARGET_FPS    5U
#define EXAMPLE_IM_VF_CAM_MULTI_STREAM_SAVE_DIR      "/mscblk1p0"

typedef struct {
    uint8_t stream_id;
    uint8_t camera_id;
    bool first_frame_logged;
    uint32_t saved_count;
} example_im_vf_cam_multi_stream_sub_ctx_t;

typedef struct {
    bool started;
    im_vf_graph_t *graph;
    im_vf_subscriber_t *subscribers[2];
    example_im_vf_cam_multi_stream_sub_ctx_t stream_ctx[2];
} example_im_vf_cam_multi_stream_ctx_t;

static example_im_vf_cam_multi_stream_ctx_t g_example_im_vf_cam_multi_stream;
static int example_im_vf_cam_multi_stream_power_on(void)
{
    return im_vf_example_lcd_power_on("LCD_POWER");
}

static void example_im_vf_cam_multi_stream_power_off(void)
{
    im_vf_example_lcd_power_off("LCD_POWER");
}

static int example_im_vf_cam_multi_stream_save_yuv(
    const im_vf_frame_t *frame,
    const example_im_vf_cam_multi_stream_sub_ctx_t *ctx)
{
    char path[192];
    uint32_t bytes;
    FILE *file;

    if (frame == NULL || ctx == NULL || frame->image.vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    bytes = frame->image.data_size;
    if (bytes == 0U) {
        bytes = im_vf_img_calc_size(frame->image.format, frame->image.width,
                                      frame->image.height, frame->image.stride[0]);
    }
    if (bytes == 0U) {
        return IM_VF_ERR_INVALID_ARG;
    }

    snprintf(path, sizeof(path), EXAMPLE_IM_VF_CAM_MULTI_STREAM_SAVE_DIR
             "/im_vf_stream%u_cam%u_f%06lu_%ux%u_%s.yuv",
             (unsigned int)ctx->stream_id, (unsigned int)ctx->camera_id,
             (unsigned long)ctx->saved_count,
             (unsigned int)frame->image.width, (unsigned int)frame->image.height,
             im_vf_format_name(frame->image.format));

    file = fopen(path, "wb");
    if (file == NULL) {
        return IM_VF_ERR_DRIVER;
    }
    if (fwrite(frame->image.vaddr[0], 1, bytes, file) != bytes) {
        fclose(file);
        return IM_VF_ERR_DRIVER;
    }
    fclose(file);
    IM_LOGI("example_im_vf_cam_multi_stream: saved %s bytes=%lu",
           path, (unsigned long)bytes);
    return IM_VF_OK;
}

static int example_im_vf_cam_multi_stream_frame_cb(const im_vf_frame_t *frame,
                                                   void *user_data)
{
    example_im_vf_cam_multi_stream_sub_ctx_t *ctx =
        (example_im_vf_cam_multi_stream_sub_ctx_t *)user_data;

    if (ctx == NULL || frame == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (!ctx->first_frame_logged) {
        ctx->first_frame_logged = true;
        IM_LOGI("example_im_vf_cam_multi_stream: first frame cam=%u stream=%u "
               "id=%lu %ux%u fmt=%s stride=%lu size=%lu y=%p uv=%p",
               (unsigned int)frame->camera_id,
               (unsigned int)frame->stream_id,
               (unsigned long)frame->image.frame_id,
               (unsigned int)frame->image.width,
               (unsigned int)frame->image.height,
               im_vf_format_name(frame->image.format),
               (unsigned long)frame->image.stride[0],
               (unsigned long)frame->image.data_size,
               frame->image.vaddr[0], frame->image.vaddr[1]);
    }

#if EXAMPLE_IM_VF_CAM_MULTI_STREAM_SAVE_YUV
    ctx->saved_count++;
    if (example_im_vf_cam_multi_stream_save_yuv(frame, ctx) != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_multi_stream: save failed cam=%u "
               "stream=%u frame=%lu fmt=%s",
               (unsigned int)frame->camera_id,
               (unsigned int)frame->stream_id,
               (unsigned long)frame->image.frame_id,
               im_vf_format_name(frame->image.format));
    }
#endif

    return IM_VF_OK;
}

int example_im_vf_cam_multi_stream_start(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_graph_t *graph;
    int ret;

    if (g_example_im_vf_cam_multi_stream.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_multi_stream.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    im_vf_example_prepare_sensor();

    memset(&g_example_im_vf_cam_multi_stream, 0,
           sizeof(g_example_im_vf_cam_multi_stream));
    g_example_im_vf_cam_multi_stream.stream_ctx[0].stream_id =
        EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM0_ID;
    g_example_im_vf_cam_multi_stream.stream_ctx[0].camera_id =
        EXAMPLE_IM_VF_CAM_MULTI_STREAM_CAMERA0_ID;
    g_example_im_vf_cam_multi_stream.stream_ctx[1].stream_id =
        EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM1_ID;
    g_example_im_vf_cam_multi_stream.stream_ctx[1].camera_id =
        EXAMPLE_IM_VF_CAM_MULTI_STREAM_CAMERA1_ID;

    memset(&cfg, 0, sizeof(cfg));
    cfg.i2d_pool_depth = 2;
    cfg.stream_count = 2;

    cfg.streams[0].stream_id = EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM0_ID;
    cfg.streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_MULTI_STREAM_CAMERA0_ID;
    cfg.streams[0].camera.enable = true;
    cfg.streams[0].camera.thread_stack_kb = 16;
    cfg.streams[0].i2d.enable = true;
    cfg.streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg.streams[0].i2d.dst_format = IM_VF_FMT_INVALID;

    cfg.streams[1].stream_id = EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM1_ID;
    cfg.streams[1].camera.camera_id = EXAMPLE_IM_VF_CAM_MULTI_STREAM_CAMERA1_ID;
    cfg.streams[1].camera.enable = true;
    cfg.streams[1].camera.thread_stack_kb = 16;
    cfg.streams[1].i2d.enable = true;
    cfg.streams[1].i2d.rotation = IM_VF_ROT_270;
    cfg.streams[1].i2d.dst_format = IM_VF_FMT_INVALID;

    cfg.display_count = 0;

    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_multi_stream: graph create failed ret=%d", ret);
        return ret;
    }
    g_example_im_vf_cam_multi_stream.graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_multi_stream: graph init failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_multi_stream.graph) == IM_VF_OK)
            memset(&g_example_im_vf_cam_multi_stream, 0,
                   sizeof(g_example_im_vf_cam_multi_stream));
        else {
            g_example_im_vf_cam_multi_stream.started = true;
            IM_LOGE("example_im_vf_cam_multi_stream: graph destroy failed; retry stop");
        }
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam0_i2d",
        .stream_id = EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM0_ID,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = EXAMPLE_IM_VF_CAM_MULTI_STREAM_TARGET_FPS,
        .frame_cb = example_im_vf_cam_multi_stream_frame_cb,
        .user_data = &g_example_im_vf_cam_multi_stream.stream_ctx[0],
    }, &g_example_im_vf_cam_multi_stream.subscribers[0]);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_multi_stream: cam0 subscribe failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_multi_stream.graph) == IM_VF_OK)
            memset(&g_example_im_vf_cam_multi_stream, 0,
                   sizeof(g_example_im_vf_cam_multi_stream));
        else {
            g_example_im_vf_cam_multi_stream.started = true;
            IM_LOGE("example_im_vf_cam_multi_stream: graph destroy failed; retry stop");
        }
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam1_i2d",
        .stream_id = EXAMPLE_IM_VF_CAM_MULTI_STREAM_STREAM1_ID,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = EXAMPLE_IM_VF_CAM_MULTI_STREAM_TARGET_FPS,
        .frame_cb = example_im_vf_cam_multi_stream_frame_cb,
        .user_data = &g_example_im_vf_cam_multi_stream.stream_ctx[1],
    }, &g_example_im_vf_cam_multi_stream.subscribers[1]);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_multi_stream: cam1 subscribe failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_multi_stream.graph) == IM_VF_OK)
            memset(&g_example_im_vf_cam_multi_stream, 0,
                   sizeof(g_example_im_vf_cam_multi_stream));
        else {
            g_example_im_vf_cam_multi_stream.started = true;
            IM_LOGE("example_im_vf_cam_multi_stream: graph destroy failed; retry stop");
        }
        return ret;
    }

    ret = example_im_vf_cam_multi_stream_power_on();
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_multi_stream.graph) == IM_VF_OK)
            memset(&g_example_im_vf_cam_multi_stream, 0,
                   sizeof(g_example_im_vf_cam_multi_stream));
        else
            IM_LOGE("example_im_vf_cam_multi_stream: graph destroy failed; retry stop");
        return ret;
    }

    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_multi_stream: graph start failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_multi_stream.graph) == IM_VF_OK) {
            example_im_vf_cam_multi_stream_power_off();
            memset(&g_example_im_vf_cam_multi_stream, 0,
                   sizeof(g_example_im_vf_cam_multi_stream));
        } else {
            IM_LOGE("example_im_vf_cam_multi_stream: graph destroy failed; retry stop");
        }
        return ret;
    }

    g_example_im_vf_cam_multi_stream.started = true;
    IM_LOGI("example_im_vf_cam_multi_stream: cam0(rot270) + cam1(rot270) "
           "I2D subscribers at %u fps",
           EXAMPLE_IM_VF_CAM_MULTI_STREAM_TARGET_FPS);
#if EXAMPLE_IM_VF_CAM_MULTI_STREAM_SAVE_YUV
    IM_LOGI("example_im_vf_cam_multi_stream: YUV save enabled dir=%s",
           EXAMPLE_IM_VF_CAM_MULTI_STREAM_SAVE_DIR);
#endif
    return IM_VF_OK;
}

void example_im_vf_cam_multi_stream_stop(void)
{
    im_vf_graph_t *graph = g_example_im_vf_cam_multi_stream.graph;

    if (graph == NULL) {
        example_im_vf_cam_multi_stream_power_off();
        memset(&g_example_im_vf_cam_multi_stream, 0,
               sizeof(g_example_im_vf_cam_multi_stream));
        return;
    }

    if (g_example_im_vf_cam_multi_stream.subscribers[0] != NULL) {
        im_vf_unsubscribe(graph,
                          g_example_im_vf_cam_multi_stream.subscribers[0]);
    }
    if (g_example_im_vf_cam_multi_stream.subscribers[1] != NULL) {
        im_vf_unsubscribe(graph,
                          g_example_im_vf_cam_multi_stream.subscribers[1]);
    }
    if (im_vf_graph_destroy(&g_example_im_vf_cam_multi_stream.graph) != IM_VF_OK) {
        IM_LOGW("example_im_vf_cam_multi_stream: graph destroy failed; stop can be retried");
        return;
    }
    example_im_vf_cam_multi_stream_power_off();
    memset(&g_example_im_vf_cam_multi_stream, 0,
           sizeof(g_example_im_vf_cam_multi_stream));
}
