#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

/* Keep SD-card I/O disabled for normal I2D and CPU measurements. */
#define EXAMPLE_IM_VF_CAM_I2D_SAVE_YUV       0
#define EXAMPLE_IM_VF_CAM_I2D_CAMERA_ID      1U
#define EXAMPLE_IM_VF_CAM_I2D_STREAM_ID      0U
#define EXAMPLE_IM_VF_CAM_I2D_TARGET_FPS     5U
#define EXAMPLE_IM_VF_CAM_I2D_ROTATION       IM_VF_ROT_270
#define EXAMPLE_IM_VF_CAM_I2D_SAVE_DIR       "/mscblk1p0"

typedef struct {
    bool started;
    bool first_frame_logged;
    uint32_t saved_count;
    im_vf_graph_t *graph;
    im_vf_subscriber_t *subscriber;
} example_im_vf_cam_i2d_ctx_t;

static example_im_vf_cam_i2d_ctx_t g_example_im_vf_cam_i2d;

static int example_im_vf_cam_i2d_save_yuv(const im_vf_frame_t *frame,
                                          uint32_t sequence)
{
    char path[160];
    uint32_t bytes;
    FILE *file;

    if (frame == NULL || frame->image.vaddr[0] == NULL) {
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

    snprintf(path, sizeof(path),
             EXAMPLE_IM_VF_CAM_I2D_SAVE_DIR
             "/im_vf_cam_i2d_f%06lu_%ux%u_%s.yuv",
             (unsigned long)sequence, (unsigned int)frame->image.width,
             (unsigned int)frame->image.height, im_vf_format_name(frame->image.format));

    file = fopen(path, "wb");
    if (file == NULL) {
        return IM_VF_ERR_DRIVER;
    }
    if (fwrite(frame->image.vaddr[0], 1, bytes, file) != bytes) {
        fclose(file);
        return IM_VF_ERR_DRIVER;
    }
    fclose(file);
    IM_LOGI("example_im_vf_cam_i2d: saved %s bytes=%lu stride=%lu",
           path, (unsigned long)bytes, (unsigned long)frame->image.stride[0]);
    return IM_VF_OK;
}

static int example_im_vf_cam_i2d_frame_cb(const im_vf_frame_t *frame,
                                          void *user_data)
{
    example_im_vf_cam_i2d_ctx_t *ctx =
        (example_im_vf_cam_i2d_ctx_t *)user_data;

    if (ctx == NULL || frame == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (!ctx->first_frame_logged) {
        ctx->first_frame_logged = true;
        IM_LOGI("example_im_vf_cam_i2d: first frame cam=%u stream=%u "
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

#if EXAMPLE_IM_VF_CAM_I2D_SAVE_YUV
    ctx->saved_count++;
    if (example_im_vf_cam_i2d_save_yuv(frame, ctx->saved_count) != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d: save failed frame=%lu fmt=%s",
                (unsigned long)frame->image.frame_id,
                im_vf_format_name(frame->image.format));
    }
#endif

    /* REF_SHORT requires all work, including optional I/O, to finish here. */
    return IM_VF_OK;
}

int example_im_vf_cam_i2d_start(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_graph_t *graph;
    int ret;

    if (g_example_im_vf_cam_i2d.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_i2d.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    ret = im_vf_example_camera_register(EXAMPLE_IM_VF_CAM_I2D_CAMERA_ID);
    if (ret != IM_OK) {
        IM_LOGE("example_im_vf_cam_i2d: camera register failed ret=%d", ret);
        return IM_VF_ERR_DRIVER;
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.i2d_pool_depth = 2;
    cfg.stream_count = 1;
    cfg.streams[0].stream_id = EXAMPLE_IM_VF_CAM_I2D_STREAM_ID;
    cfg.streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_I2D_CAMERA_ID;
    cfg.streams[0].camera.enable = true;
    cfg.streams[0].camera.thread_stack_kb = 16;
    cfg.streams[0].i2d.enable = true;
    cfg.streams[0].i2d.rotation = EXAMPLE_IM_VF_CAM_I2D_ROTATION;
    cfg.streams[0].i2d.dst_format = IM_VF_FMT_INVALID;
    cfg.display_count = 0;

    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d: graph create failed ret=%d", ret);
        return ret;
    }
    g_example_im_vf_cam_i2d.graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d: graph init failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d.graph) != IM_VF_OK)
            IM_LOGE("example_im_vf_cam_i2d: graph destroy failed; retry stop");
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam_i2d",
        .stream_id = EXAMPLE_IM_VF_CAM_I2D_STREAM_ID,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = EXAMPLE_IM_VF_CAM_I2D_TARGET_FPS,
        .frame_cb = example_im_vf_cam_i2d_frame_cb,
        .user_data = &g_example_im_vf_cam_i2d,
    }, &g_example_im_vf_cam_i2d.subscriber);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d: subscribe failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d.graph) != IM_VF_OK)
            IM_LOGE("example_im_vf_cam_i2d: graph destroy failed; retry stop");
        g_example_im_vf_cam_i2d.subscriber = NULL;
        return ret;
    }

    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d: graph start failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d.graph) == IM_VF_OK)
            memset(&g_example_im_vf_cam_i2d, 0,
                   sizeof(g_example_im_vf_cam_i2d));
        else
            IM_LOGE("example_im_vf_cam_i2d: graph destroy failed; retry stop");
        return ret;
    }

    g_example_im_vf_cam_i2d.started = true;
    IM_LOGI("example_im_vf_cam_i2d: camera%u -> I2D rot=%d subscriber at %u fps%s",
           EXAMPLE_IM_VF_CAM_I2D_CAMERA_ID,
           EXAMPLE_IM_VF_CAM_I2D_ROTATION,
           EXAMPLE_IM_VF_CAM_I2D_TARGET_FPS,
#if EXAMPLE_IM_VF_CAM_I2D_SAVE_YUV
           ", YUV save enabled"
#else
           ""
#endif
    );
    return IM_VF_OK;
}

void example_im_vf_cam_i2d_stop(void)
{
    im_vf_graph_t *graph = g_example_im_vf_cam_i2d.graph;

    if (graph == NULL) {
        memset(&g_example_im_vf_cam_i2d, 0,
               sizeof(g_example_im_vf_cam_i2d));
        return;
    }

    if (g_example_im_vf_cam_i2d.subscriber != NULL) {
        im_vf_unsubscribe(graph, g_example_im_vf_cam_i2d.subscriber);
    }
    if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d.graph) != IM_VF_OK) {
        IM_LOGW("example_im_vf_cam_i2d: graph destroy failed; stop can be retried");
        return;
    }
    memset(&g_example_im_vf_cam_i2d, 0, sizeof(g_example_im_vf_cam_i2d));
}
