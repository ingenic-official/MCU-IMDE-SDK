#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <malloc.h>
#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_capability.h"
#include "im_vf_jpege.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

#define EXAMPLE_IM_VF_CAM_JPEGE_CAMERA_ID       1U
#define EXAMPLE_IM_VF_CAM_JPEGE_STREAM_ID       1U
#define EXAMPLE_IM_VF_CAM_JPEGE_TARGET_FPS      5U
#define EXAMPLE_IM_VF_CAM_JPEGE_JPEG_QP         30U
#define EXAMPLE_IM_VF_CAM_JPEGE_PATH_SIZE       64U
#define EXAMPLE_IM_VF_CAM_JPEGE_PATH_FORMAT     \
    "/mscblk1p0/im_vf_cam_%06lu.jpg"
#define EXAMPLE_IM_VF_CAM_JPEGE_JPEG_BUF_SIZE   (128U * 1024U)

typedef struct {
    bool started;
    bool jpeg_initialized;
    uint32_t jpeg_seq;
    uint8_t *jpeg_buf;
    im_vf_graph_t *graph;
} example_im_vf_cam_jpege_ctx_t;

static example_im_vf_cam_jpege_ctx_t g_example_im_vf_cam_jpege;

static int example_im_vf_cam_jpege_write_file(const uint8_t *data,
                                                      uint32_t size,
                                                      uint32_t sequence)
{
    char path[EXAMPLE_IM_VF_CAM_JPEGE_PATH_SIZE];
    FILE *file;

    snprintf(path, sizeof(path), EXAMPLE_IM_VF_CAM_JPEGE_PATH_FORMAT,
             (unsigned long)sequence);
    file = fopen(path, "wb");
    if (file == NULL) {
        IM_LOGE("example_im_vf_cam_jpege: open %s failed", path);
        return IM_VF_ERR_DRIVER;
    }
    if (fwrite(data, 1, size, file) != size) {
        fclose(file);
        IM_LOGE("example_im_vf_cam_jpege: write %s failed", path);
        return IM_VF_ERR_DRIVER;
    }
    fclose(file);
    IM_LOGI("example_im_vf_cam_jpege: saved %s size=%lu",
           path, (unsigned long)size);
    return IM_VF_OK;
}

static int example_im_vf_cam_jpege_on_raw(const im_vf_frame_t *frame,
                                                  void *user_data)
{
    example_im_vf_cam_jpege_ctx_t *ctx =
        (example_im_vf_cam_jpege_ctx_t *)user_data;
    im_vf_jpege_encode_cfg_t encode_cfg = {
        .qp = EXAMPLE_IM_VF_CAM_JPEGE_JPEG_QP,
    };
    im_vf_jpege_output_t output;
    int ret;

    if (ctx == NULL || frame == NULL || ctx->jpeg_buf == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    memset(&output, 0, sizeof(output));
    output.data = ctx->jpeg_buf;
    output.capacity = EXAMPLE_IM_VF_CAM_JPEGE_JPEG_BUF_SIZE;
    ret = im_vf_jpege_encode_frame(&frame->image, &encode_cfg, &output);
    if (ret != IM_VF_OK) {
        return ret;
    }

    return example_im_vf_cam_jpege_write_file(
        output.data, output.size, ++ctx->jpeg_seq);
}

int example_im_vf_cam_jpege_start(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_graph_t *graph;
    int ret;

    im_vf_example_prepare_sensor();

    if (g_example_im_vf_cam_jpege.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_jpege.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    g_example_im_vf_cam_jpege.jpeg_buf = memalign(
        IM_VF_JPEGE_DMA_ALIGN, EXAMPLE_IM_VF_CAM_JPEGE_JPEG_BUF_SIZE);
    if (g_example_im_vf_cam_jpege.jpeg_buf == NULL) {
        example_im_vf_cam_jpege_stop();
        return IM_VF_ERR_NO_MEMORY;
    }

    ret = im_vf_jpege_init();
    if (ret != IM_VF_OK) {
        example_im_vf_cam_jpege_stop();
        return ret;
    }
    g_example_im_vf_cam_jpege.jpeg_initialized = true;

    memset(&cfg, 0, sizeof(cfg));
    cfg.stream_count = 1;
    cfg.streams[0].stream_id = EXAMPLE_IM_VF_CAM_JPEGE_STREAM_ID;
    cfg.streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_JPEGE_CAMERA_ID;
    cfg.streams[0].camera.enable = true;
    cfg.streams[0].camera.thread_stack_kb = 16;

    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_jpege: graph create failed ret=%d", ret);
        example_im_vf_cam_jpege_stop();
        return ret;
    }
    g_example_im_vf_cam_jpege.graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        example_im_vf_cam_jpege_stop();
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam1_save",
        .stream_id = EXAMPLE_IM_VF_CAM_JPEGE_STREAM_ID,
        .frame_type = IM_VF_FRAME_CAM_RAW,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = EXAMPLE_IM_VF_CAM_JPEGE_TARGET_FPS,
        .frame_cb = example_im_vf_cam_jpege_on_raw,
        .user_data = &g_example_im_vf_cam_jpege,
    }, NULL);
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_jpege.graph) != IM_VF_OK)
            IM_LOGE("example_im_vf_cam_jpege: graph destroy failed; retry stop");
        example_im_vf_cam_jpege_stop();
        return ret;
    }

    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_jpege.graph) != IM_VF_OK)
            IM_LOGE("example_im_vf_cam_jpege: graph destroy failed; retry stop");
        example_im_vf_cam_jpege_stop();
        return ret;
    }
    g_example_im_vf_cam_jpege.started = true;
    IM_LOGI("example_im_vf_cam_jpege: camera1 RAW -> JPEG -> SD started");
    return IM_VF_OK;
}

void example_im_vf_cam_jpege_stop(void)
{
    if (g_example_im_vf_cam_jpege.graph != NULL) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_jpege.graph) != IM_VF_OK) {
            IM_LOGW("example_im_vf_cam_jpege: graph destroy failed; keep buffers for retry");
            return;
        }
    }
    if (g_example_im_vf_cam_jpege.jpeg_buf != NULL) {
        free(g_example_im_vf_cam_jpege.jpeg_buf);
    }
    if (g_example_im_vf_cam_jpege.jpeg_initialized) {
        im_vf_jpege_deinit();
    }
    memset(&g_example_im_vf_cam_jpege, 0,
           sizeof(g_example_im_vf_cam_jpege));
}
