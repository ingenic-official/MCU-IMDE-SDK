#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

#include <malloc.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_capability.h"
#include "im_vf_jpege.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_CAMERA_ID       1U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_STREAM_ID       1U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_DISPLAY_ID      0U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OSD_SOURCE      0U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_LCD_WIDTH       480U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_LCD_HEIGHT      854U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_VIDEO_Y         106U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_VIDEO_HEIGHT    640U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_PATH_SIZE        64U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_PATH_FORMAT      \
    "/mscblk1p0/im_vf_cam_i2d_%06lu.jpg"
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OUTPUT_BUF_SIZE  (512U * 1024U)

typedef int (*example_im_vf_cam_i2d_display_jpege_process_cb_t)(
    const im_vf_frame_t *frame, void *user_data);
typedef void (*example_im_vf_jpege_cb_t)(const uint8_t *jpeg, uint32_t jpeg_len,
                                         void *user_data);

typedef struct {
    uint8_t *jpeg_buf;
    uint32_t jpeg_buf_size;
    uint8_t target_fps;
    uint8_t jpeg_qp;
    example_im_vf_cam_i2d_display_jpege_process_cb_t frame_process;
    example_im_vf_jpege_cb_t on_jpeg;
    void *user_data;
} example_im_vf_cam_i2d_display_jpege_cfg_t;

typedef struct {
    bool started;
    bool jpeg_initialized;
    uint32_t jpeg_seq;
    example_im_vf_cam_i2d_display_jpege_cfg_t cfg;
    uint8_t *jpeg_buf;
    im_vf_graph_t *graph;
} example_im_vf_cam_i2d_display_jpege_ctx_t;

static example_im_vf_cam_i2d_display_jpege_ctx_t g_example_im_vf_cam_i2d_display_jpege;

static void example_im_vf_cam_i2d_display_jpege_fill_graph_cfg(im_vf_graph_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->i2d_pool_depth = 2;
    cfg->stream_count = 1;
    cfg->streams[0].stream_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_STREAM_ID;
    cfg->streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_CAMERA_ID;
    cfg->streams[0].camera.enable = true;
    cfg->streams[0].camera.thread_stack_kb = 16;
    cfg->streams[0].i2d.enable = true;
    cfg->streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg->streams[0].i2d.dst_format = IM_VF_FMT_NV12;

    cfg->display_count = 1;
    cfg->displays[0].display_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_DISPLAY_ID;
    cfg->displays[0].device_id = 0;
    cfg->displays[0].enable = true;
    cfg->displays[0].source_stream_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_STREAM_ID;
    cfg->displays[0].enable_osd = true;
    cfg->displays[0].osd_max_boxes_per_display = 10;
    cfg->displays[0].backend = IM_VF_DISPLAY_BACKEND_AUTO;
    cfg->displays[0].lcd_size.w = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_LCD_WIDTH;
    cfg->displays[0].lcd_size.h = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_LCD_HEIGHT;
    cfg->displays[0].pool_depth = 2;
    cfg->displays[0].layer_count = 1;
    cfg->displays[0].layers[0].layer_id = 0;
    cfg->displays[0].layers[0].enable = true;
    cfg->displays[0].layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    cfg->displays[0].layers[0].source.stream.frame_type = IM_VF_FRAME_I2D;
    cfg->displays[0].layers[0].dst_rect = (im_vf_rect_t) {
        .x = 0,
        .y = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_VIDEO_Y,
        .w = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_LCD_WIDTH,
        .h = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_VIDEO_HEIGHT,
    };
}

static int example_im_vf_cam_i2d_display_jpege_set_config(
    example_im_vf_cam_i2d_display_jpege_cfg_t *cfg)
{
    if (cfg == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (g_example_im_vf_cam_i2d_display_jpege.jpeg_buf == NULL) {
        g_example_im_vf_cam_i2d_display_jpege.jpeg_buf = memalign(
            IM_VF_JPEGE_DMA_ALIGN,
            EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OUTPUT_BUF_SIZE);
    }
    if (g_example_im_vf_cam_i2d_display_jpege.jpeg_buf == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }

    memset(cfg, 0, sizeof(*cfg));
    cfg->jpeg_buf = g_example_im_vf_cam_i2d_display_jpege.jpeg_buf;
    cfg->jpeg_buf_size = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OUTPUT_BUF_SIZE;
    cfg->target_fps = 1;
    cfg->jpeg_qp = 30;
    return IM_VF_OK;
}

static void example_im_vf_cam_i2d_display_jpege_free_buffers(void)
{
    if (g_example_im_vf_cam_i2d_display_jpege.jpeg_buf != NULL) {
        free(g_example_im_vf_cam_i2d_display_jpege.jpeg_buf);
        g_example_im_vf_cam_i2d_display_jpege.jpeg_buf = NULL;
    }
}

static int example_im_vf_cam_i2d_display_jpege_save_sdcard(
    const uint8_t *jpeg, uint32_t jpeg_len, uint32_t sequence)
{
    char path[EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_PATH_SIZE];
    FILE *file;

    if (jpeg == NULL || jpeg_len == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }
    snprintf(path, sizeof(path), EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_PATH_FORMAT,
             (unsigned long)sequence);
    file = fopen(path, "wb");
    if (file == NULL) {
        IM_LOGE("example_im_vf_cam_i2d_display_jpege: open %s failed", path);
        return IM_VF_ERR_DRIVER;
    }
    if (fwrite(jpeg, 1, jpeg_len, file) != jpeg_len) {
        fclose(file);
        IM_LOGE("example_im_vf_cam_i2d_display_jpege: write %s failed", path);
        return IM_VF_ERR_DRIVER;
    }
    IM_LOGI("example_im_vf_cam_i2d_display_jpege: write %s succeeded", path);
    fclose(file);
    return IM_VF_OK;
}

static int example_im_vf_cam_i2d_display_jpege_on_i2d(const im_vf_frame_t *frame, void *user_data)
{
    example_im_vf_cam_i2d_display_jpege_ctx_t *ctx = (example_im_vf_cam_i2d_display_jpege_ctx_t *)user_data;
    im_vf_jpege_encode_cfg_t encode_cfg;
    im_vf_jpege_output_t output;
    int ret;
    if (ctx == NULL || frame == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (ctx->cfg.frame_process != NULL) {
        ret = ctx->cfg.frame_process(frame, ctx->cfg.user_data);
        if (ret != IM_VF_OK) {
            return ret;
        }
    }

    if (ctx->cfg.jpeg_buf == NULL || ctx->cfg.jpeg_buf_size == 0) {
        return IM_VF_OK;
    }
    memset(&encode_cfg, 0, sizeof(encode_cfg));
    encode_cfg.qp = ctx->cfg.jpeg_qp;
    memset(&output, 0, sizeof(output));
    output.data = ctx->cfg.jpeg_buf;
    output.capacity = ctx->cfg.jpeg_buf_size;
    ret = im_vf_jpege_encode_frame(&frame->image, &encode_cfg, &output);
    if (ret != IM_VF_OK) {
        return ret;
    }

    ret = example_im_vf_cam_i2d_display_jpege_save_sdcard(
        output.data, output.size, ++ctx->jpeg_seq);
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (ctx->cfg.on_jpeg != NULL) {
        ctx->cfg.on_jpeg(output.data, output.size, ctx->cfg.user_data);
    }
    return IM_VF_OK;
}

int example_im_vf_cam_i2d_display_jpege_update_boxes(
    const im_vf_osd_box_t *boxes, size_t count)
{
    im_vf_osd_box_t display_boxes[10];
    size_t i;

    if ((count != 0U && boxes == NULL) ||
        count > sizeof(display_boxes) / sizeof(display_boxes[0])) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (count == 0U) {
        return im_vf_display_osd_clear(EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_DISPLAY_ID,
            EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OSD_SOURCE);
    }
    for (i = 0; i < count; i++) {
        int64_t display_y = (int64_t)boxes[i].y +
            EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_VIDEO_Y;
        display_boxes[i] = boxes[i];
        if (display_y > INT_MAX || display_y < INT_MIN) {
            return IM_VF_ERR_INVALID_ARG;
        }
        display_boxes[i].y = (int)display_y;
    }
    return im_vf_display_osd_update(EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_DISPLAY_ID,
                                  EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OSD_SOURCE,
                                  display_boxes, count);
}

int example_im_vf_cam_i2d_display_jpege_start(void)
{
    im_vf_graph_cfg_t graph_cfg;
    im_vf_graph_t *graph;
    example_im_vf_cam_i2d_display_jpege_cfg_t cfg;
    int ret;

    if (g_example_im_vf_cam_i2d_display_jpege.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_i2d_display_jpege.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    ret = example_im_vf_cam_i2d_display_jpege_set_config(&cfg);
    if (ret != IM_VF_OK) {
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    g_example_im_vf_cam_i2d_display_jpege.cfg = cfg;
    if (g_example_im_vf_cam_i2d_display_jpege.cfg.target_fps == 0) {
        g_example_im_vf_cam_i2d_display_jpege.cfg.target_fps = 5;
    }
    if (g_example_im_vf_cam_i2d_display_jpege.cfg.jpeg_qp == 0) {
        g_example_im_vf_cam_i2d_display_jpege.cfg.jpeg_qp = 30;
    }
    g_example_im_vf_cam_i2d_display_jpege.jpeg_seq = 0;

    ret = im_vf_jpege_init();
    if (ret != IM_VF_OK) {
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = true;

    ret = im_vf_example_prepare_camera_display(
        EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_CAMERA_ID);
    if (ret != IM_OK) {
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return IM_VF_ERR_DRIVER;
    }
    example_im_vf_cam_i2d_display_jpege_fill_graph_cfg(&graph_cfg);
    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_display_jpege: graph create failed ret=%d", ret);
        im_vf_example_lcd_power_off(NULL);
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    g_example_im_vf_cam_i2d_display_jpege.graph = graph;
    ret = im_vf_graph_init(graph, &graph_cfg);
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display_jpege.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display_jpege.started = true;
            IM_LOGE("example_im_vf_cam_i2d_display_jpege: graph destroy failed; retry stop");
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    ret = im_vf_display_osd_register_source(EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_DISPLAY_ID,
        EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_OSD_SOURCE, 10, 2);
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display_jpege.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display_jpege.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam_i2d_jpeg",
        .stream_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_JPEG_STREAM_ID,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = g_example_im_vf_cam_i2d_display_jpege.cfg.target_fps,
        .frame_cb = example_im_vf_cam_i2d_display_jpege_on_i2d,
        .user_data = &g_example_im_vf_cam_i2d_display_jpege,
    }, NULL);
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display_jpege.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display_jpege.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display_jpege.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display_jpege.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
        example_im_vf_cam_i2d_display_jpege_free_buffers();
        return ret;
    }
    g_example_im_vf_cam_i2d_display_jpege.started = true;
    IM_LOGI("example_im_vf_cam_i2d_display_jpege: camera1 -> I2D -> display + frame/JPEG at %u fps",
           (unsigned int)g_example_im_vf_cam_i2d_display_jpege.cfg.target_fps);
    return IM_VF_OK;
}

void example_im_vf_cam_i2d_display_jpege_stop(void)
{
    if (g_example_im_vf_cam_i2d_display_jpege.graph == NULL) {
        return;
    }
    if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display_jpege.graph) != IM_VF_OK) {
        IM_LOGW("example_im_vf_cam_i2d_display_jpege: graph still busy; stop can be retried");
        return;
    }
    im_vf_example_lcd_power_off(NULL);
    g_example_im_vf_cam_i2d_display_jpege.graph = NULL;
    g_example_im_vf_cam_i2d_display_jpege.started = false;
    if (g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized) {
        im_vf_jpege_deinit();
        g_example_im_vf_cam_i2d_display_jpege.jpeg_initialized = false;
    }
}

void example_im_vf_cam_i2d_display_jpege_deinit(void)
{
    example_im_vf_cam_i2d_display_jpege_stop();
    if (g_example_im_vf_cam_i2d_display_jpege.graph != NULL) {
        return;
    }
    example_im_vf_cam_i2d_display_jpege_free_buffers();
    memset(&g_example_im_vf_cam_i2d_display_jpege, 0, sizeof(g_example_im_vf_cam_i2d_display_jpege));
}
