/**
 * @file im_ae_by_imvf.c
 * @brief An IMVF graph captures, rotates and shows the picture,
 *        and the application meters the frames it delivers.
 *
 * The graph owns the camera and the display: NV12 or YUYV frames turned by I2D
 * reach the metering loop through an image ring buffer plus one semaphore.
 *
 * The file is ordered as the reader needs it: the metering loop and the AE calls
 * first, then the graph that feeds them, then the tools they use.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <os/semaphore.h>

#include "im_ae_example.h"
#include "im_ae_example_board.h"

#include "im_ae.h"
#include "im_error.h"
#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_capability.h"
#include "im_vf_osd.h"
#include "im_vf_img_circular_buffer.h"

#define IMAE_EXAMPLE_GRAPH_ROTATION IM_VF_ROT_270
#define IMAE_EXAMPLE_VIEW_X         0
#define IMAE_EXAMPLE_VIEW_Y         106
#define IMAE_EXAMPLE_VIEW_WIDTH     480
#define IMAE_EXAMPLE_VIEW_HEIGHT    640
#define IMAE_EXAMPLE_DISPLAY_ID     0U
#define IMAE_EXAMPLE_LAYER_ID       0U
#define IMAE_EXAMPLE_OSD_SOURCE     0U
#define IMAE_EXAMPLE_OSD_LINE_WIDTH 2U
#define IMAE_EXAMPLE_AE_INSTANCE_ID 0U
#define IMAE_EXAMPLE_IR_CAMERA_INDEX 0U
#define IMAE_EXAMPLE_SOFT_NORMAL_TH     108U
#define IMAE_EXAMPLE_SOFT_LOW_LIGHT_TH  70U
#define IMAE_EXAMPLE_SOFT_HIGH_LIGHT_TH 128U
/* Policy files are read from the microSD card the board mounts at /mscblk1p0;
 * the card is written outside the board, so a policy change needs no rebuild. */
#define IMAE_EXAMPLE_INI_HW_PATH   "/mscblk1p0/imae_ae_hw.ini"
#define IMAE_EXAMPLE_INI_SOFT_PATH "/mscblk1p0/imae_ae_soft.ini"
#define IMAE_EXAMPLE_WAIT_TIMEOUT_MS 2000U
/* One metering status line every N frames (~1 s at 30 fps). The AE module's own
 * per-frame log is a debug build option, so this keeps a plain image observable. */
#define IMAE_EXAMPLE_STATUS_LOG_FRAMES 30U

/* Everything the frame callback works on; the graph hands it back unchanged as
 * the subscription context. */
typedef struct {
    im_vf_graph_t *graph;
    im_vf_subscriber_t *sub;
    uint8_t camera_id;
    im_vf_img_circular_buf_handle_t ring;
    im_ae_frame_t frame;
    semaphore_t frame_ready;
    bool sem_ready;
    uint32_t dropped; /* Frames the callback could not store because the ring was full/busy */
} im_ae_example_vf_t;

static im_ae_example_vf_t s_vf;

static im_ae_ctx_t *s_ctx;
static error_code_t vf_init(uint32_t camera_id);
static error_code_t vf_read_frame(im_ae_frame_t *frame_out, const im_vf_image_t **image_out);
static void vf_release_frame(const im_vf_image_t *image);
static void vf_show_box(const im_ae_rect_t *box);
static int vf_frame_cb(const im_vf_frame_t *frame, void *user_data);
static error_code_t vf_deinit(void);

/* ---- AE: the part this example exists to show ---- */

/**
 * @brief Meter every delivered frame and draw the metered region once.
 * @return The error that stopped the loop; on success this function does not return.
 */
static error_code_t im_ae_example_process(void)
{
    const im_vf_image_t *image;
    im_ae_frame_t frame;
    im_ae_rect_t box;
    im_ae_result_t result;
    im_ae_debug_t debug = {0};
    uint32_t metered_frames = 0U;
    error_code_t ret;
    bool box_shown = false;

    while (1) {
        ret = vf_read_frame(&frame, &image);
        if (ret != IM_OK) {
            return ret;
        }

        /* Stands in for the rect an application gets from its own tracking. */
        box.ul_x = frame.width / 4;
        box.ul_y = frame.height / 4;
        box.br_x = frame.width * 3 / 4 - 1;
        box.br_y = frame.height * 3 / 4 - 1;

        ret = im_ae_process(s_ctx, &frame, &box, &result);
        /* The pixels are only needed while AE meters them. */
        vf_release_frame(image);
        if (ret != IM_OK) {
            return ret;
        }

        /* The metered region is fixed, so its box is drawn once. */
        if (!box_shown) {
            box_shown = true;
            vf_show_box(&box);
        }

        /* Periodic status line: layout, luma and exposure, plus the frames the
         * callback had to drop, so a quiet debug build stays observable. */
        if (++metered_frames >= IMAE_EXAMPLE_STATUS_LOG_FRAMES) {
            metered_frames = 0U;
            im_ae_get_debug(s_ctx, &debug);
            IM_LOGI("imae example: %s %ux%u stride:%u luma:%u/%u exp:%u ag:%u dg:%u stable:%u drops:%u",
                    frame.format == IM_AE_FMT_YUYV ? "YUYV" : "NV12",
                    (unsigned int)frame.width, (unsigned int)frame.height,
                    (unsigned int)frame.stride_bytes,
                    result.cur_value, result.target_value,
                    debug.exp_value, debug.ag_value, debug.dg_value, debug.stable,
                    (unsigned int)s_vf.dropped);
            s_vf.dropped = 0U;
        }
    }
}

/**
 * @brief Take the AE instance, configure it and bind it to the camera.
 * @param sensor_id Metering path: 0 the CIM hardware statistics, any other id
 *                  the frame luma. The module resolves the path from this id
 *                  alone; the example passes the camera the board reports.
 * @param camera Camera handle the frames come from, so the hardware path can
 *               drive its exposure.
 * @param raw_rotation Turn applied to the raw frame before it is handed over, so
 *                     the hardware metering window maps back to sensor coordinates.
 * @param ini_path Policy file; NULL takes the policy from the code table instead.
 * @return IM_OK on success, otherwise the error of the init call.
 */
static error_code_t im_ae_example_init(int sensor_id, void *camera,
                                               im_ae_raw_rotation_t raw_rotation,
                                               const char *ini_path)
{
    im_ae_ini_init_param_t ini_param = {0};
    im_ae_cfg_init_param_t cfg_param = {0};
    im_ae_cfg_t cfg;
    error_code_t ret;

    s_ctx = im_ae_get_instance(IMAE_EXAMPLE_AE_INSTANCE_ID);

    if (ini_path != NULL) {
        /* INI route: the module reads the file itself. A file missing from the
         * card is reported by the module, which keeps its built-in tables. */
        ini_param.cfg_path = ini_path;
        ini_param.sensor_id = sensor_id;
        ini_param.camera_handle = camera;
        ini_param.raw_rotation = raw_rotation;
        ret = im_ae_init_from_ini(s_ctx, &ini_param);
    } else {
        /* Code table route: module defaults, raised for the frame-luma loop, which
         * regulates to a brighter picture than the hardware statistics path. */
        ret = im_ae_get_default_cfg(&cfg);
        if ((ret == IM_OK) && (sensor_id != 0)) {
            cfg.normal_th = IMAE_EXAMPLE_SOFT_NORMAL_TH;
            cfg.low_light_th = IMAE_EXAMPLE_SOFT_LOW_LIGHT_TH;
            cfg.high_light_th = IMAE_EXAMPLE_SOFT_HIGH_LIGHT_TH;
        }
        if (ret == IM_OK) {
            cfg_param.cfg = &cfg;
            cfg_param.sensor_id = sensor_id;
            cfg_param.camera_handle = camera;
            cfg_param.raw_rotation = raw_rotation;
            ret = im_ae_init_from_cfg(s_ctx, &cfg_param);
        }
    }

    if (ret != IM_OK) {
        im_ae_deinit(s_ctx);
        s_ctx = NULL;
        return ret;
    }
    return IM_OK;
}

static void im_ae_example_deinit(void)
{
    if (s_ctx != NULL) {
        im_ae_stop(s_ctx);
        im_ae_deinit(s_ctx);
        s_ctx = NULL;
    }
}

error_code_t im_ae_example_run(void)
{
    /* The board reports the controller to open, and the same number goes to AE:
     * it reads 0 as the hardware CIM unit and any other id as the software path
     * over frame luma. */
    uint32_t camera_id = im_ae_example_board_camera();
    const char *ini_path = (camera_id == 0U) ? IMAE_EXAMPLE_INI_HW_PATH : IMAE_EXAMPLE_INI_SOFT_PATH;
    error_code_t ret = vf_init(camera_id);

    if (ret == IM_OK) {
        ret = im_ae_example_init((int)camera_id,
                                         im_vf_camera_get_handle(s_vf.graph, s_vf.camera_id),
                                         IM_AE_RAW_ROT_90, ini_path);
    }
    if (ret == IM_OK) {
        ret = im_ae_example_process();
    }
    im_ae_example_deinit();
    {
        error_code_t cleanup_ret = vf_deinit();
        if (ret == IM_OK && cleanup_ret != IM_OK)
            ret = cleanup_ret;
    }

    if (ret != IM_OK) {
        IM_LOGE("imae example: stopped ret=%d", (int)ret);
    }
    return ret;
}

/* ---- IMVF: the graph this example meters ---- */

static error_code_t vf_init(uint32_t camera_id)
{
    static im_vf_graph_cfg_t cfg;
    im_vf_subscribe_cfg_t sub_cfg;
    im_vf_camera_info_t camera_info;
    uint32_t frame_width;
    uint32_t frame_height;
    size_t ring_size;
    error_code_t failure = IM_ERR_HARDWARE;
    int ret;

    if (s_vf.graph != NULL || s_vf.ring != NULL || s_vf.sem_ready) {
        error_code_t cleanup_ret = vf_deinit();
        if (cleanup_ret != IM_OK)
            return cleanup_ret;
    }
    memset(&s_vf, 0, sizeof(s_vf));
    s_vf.camera_id = (uint8_t)camera_id;

    if (os_semaphore_init(&s_vf.frame_ready, 0U) != 0) {
        return IM_ERR_NO_MEMORY;
    }
    s_vf.sem_ready = true;

    memset(&cfg, 0, sizeof(cfg));
    cfg.stream_count = 1U;
    cfg.streams[0].stream_id = s_vf.camera_id;
    cfg.streams[0].camera.camera_id = s_vf.camera_id;
    cfg.streams[0].camera.enable = true;
    cfg.streams[0].camera.thread_stack_kb = 16;
    cfg.streams[0].i2d.enable = true;
    cfg.streams[0].i2d.rotation = IMAE_EXAMPLE_GRAPH_ROTATION;
    cfg.streams[0].i2d.dst_format = IM_VF_FMT_INVALID;
    cfg.i2d_pool_depth = 2U;

    cfg.display_count = 1U;
    cfg.displays[0].display_id = IMAE_EXAMPLE_DISPLAY_ID;
    cfg.displays[0].device_id = 0U;
    cfg.displays[0].enable = true;
    cfg.displays[0].source_stream_id = s_vf.camera_id;
    /* The IR module has no IR-cut filter, so its chroma is noise: it is shown as
     * grey while the RGB module keeps its colour. */
    cfg.displays[0].grey_display = (camera_id == IMAE_EXAMPLE_IR_CAMERA_INDEX);
    cfg.displays[0].enable_osd = true;
    cfg.displays[0].osd_max_boxes_per_display = 1U;
    cfg.displays[0].backend = IM_VF_DISPLAY_BACKEND_AUTO;
    cfg.displays[0].lcd_size.w = IMAE_EXAMPLE_BOARD_PANEL_WIDTH;
    cfg.displays[0].lcd_size.h = IMAE_EXAMPLE_BOARD_PANEL_HEIGHT;
    cfg.displays[0].pool_depth = 2U;
    cfg.displays[0].layer_count = 1U;
    cfg.displays[0].layers[0].layer_id = IMAE_EXAMPLE_LAYER_ID;
    cfg.displays[0].layers[0].enable = true;
    cfg.displays[0].layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    cfg.displays[0].layers[0].source.stream.frame_type = IM_VF_FRAME_I2D;
    cfg.displays[0].layers[0].dst_rect = (im_vf_rect_t) {
        .x = IMAE_EXAMPLE_VIEW_X,
        .y = IMAE_EXAMPLE_VIEW_Y,
        .w = IMAE_EXAMPLE_VIEW_WIDTH,
        .h = IMAE_EXAMPLE_VIEW_HEIGHT,
    };

    ret = im_vf_graph_create(&s_vf.graph);
    if (ret == IM_VF_OK)
        ret = im_vf_graph_init(s_vf.graph, &cfg);
    if (ret == IM_VF_OK) {
        ret = im_vf_graph_start(s_vf.graph);
    }
    if (ret != IM_VF_OK) {
        goto fail;
    }

    /* The camera publishes its layout at start. Allocate before subscribing, using
     * the tight output stride supplied by I2D, not the display rectangle's size. */
    ret = im_vf_camera_query_info(s_vf.graph, s_vf.camera_id, &camera_info);
    if (ret != IM_VF_OK) {
        IM_LOGE("imae example: camera layout query failed ret=%d", ret);
        goto fail;
    }
    if (camera_info.pixel_format != IM_VF_FMT_NV12 &&
        camera_info.pixel_format != IM_VF_FMT_YUYV) {
        IM_LOGE("imae example: unsupported camera format fmt=%d stride=%u size=%ux%u ret=%d",
                (int)camera_info.pixel_format, (unsigned int)camera_info.line_length,
                (unsigned int)camera_info.width, (unsigned int)camera_info.height,
                (int)IM_ERR_UNSUPPORTED);
        failure = IM_ERR_UNSUPPORTED;
        goto fail;
    }
    frame_width = camera_info.width;
    frame_height = camera_info.height;
    if (cfg.streams[0].i2d.rotation == IM_VF_ROT_90 ||
        cfg.streams[0].i2d.rotation == IM_VF_ROT_270) {
        frame_width = camera_info.height;
        frame_height = camera_info.width;
    }
    ring_size = im_vf_img_calc_size(camera_info.pixel_format, frame_width, frame_height, 0U);
    if (ring_size == 0U) {
        IM_LOGE("imae example: invalid ring layout fmt=%d size=%ux%u ret=%d",
                (int)camera_info.pixel_format, (unsigned int)frame_width,
                (unsigned int)frame_height, (int)IM_ERR_INVALID_PARAM);
        failure = IM_ERR_INVALID_PARAM;
        goto fail;
    }
    ret = im_vf_img_circular_buf_create(2U, ring_size, &s_vf.ring);
    if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
        failure = IM_ERR_NO_MEMORY;
        goto fail;
    }
    s_vf.dropped = 0U;
    if (camera_info.pixel_format == IM_VF_FMT_NV12) {
        /* NV12 refreshes only Y, so initialize the ring's UV once. */
        ret = im_vf_img_circular_buf_prefill_uv(s_vf.ring, frame_width, frame_height);
        if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
            failure = IM_ERR_INVALID_PARAM;
            goto fail;
        }
    }

    memset(&sub_cfg, 0, sizeof(sub_cfg));
    snprintf(sub_cfg.name, sizeof(sub_cfg.name), "imae_meter");
    sub_cfg.stream_id = s_vf.camera_id;
    sub_cfg.frame_type = IM_VF_FRAME_I2D;
    sub_cfg.delivery = IM_VF_DELIVERY_APP_COPY;
    sub_cfg.target_fps = 0U;
    sub_cfg.frame_cb = vf_frame_cb;
    sub_cfg.user_data = &s_vf;
    ret = im_vf_subscribe(s_vf.graph, &sub_cfg, &s_vf.sub);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    return IM_OK;

fail:
    ret = vf_deinit();
    if (ret != IM_OK) {
        return ret;
    }
    return failure;
}

static error_code_t vf_read_frame(im_ae_frame_t *frame_out, const im_vf_image_t **image_out)
{
    const im_vf_image_t *image = NULL;
    int ret;

    ret = im_vf_img_circular_buf_read(s_vf.ring, &image);
    /* Empty is not an error: the callback posts the semaphore for every frame it
     * writes, so one wait buys one more read. */
    while (ret == IM_VF_IMG_CIRCULAR_BUF_ERR_EMPTY) {
        if (os_semaphore_wait_timeout(&s_vf.frame_ready, IMAE_EXAMPLE_WAIT_TIMEOUT_MS) != 0) {
            IM_LOGE("imae example: camera %u delivered no frame for %u ms",
                    (unsigned int)s_vf.camera_id, (unsigned int)IMAE_EXAMPLE_WAIT_TIMEOUT_MS);
            return IM_ERR_TIMEOUT;
        }
        ret = im_vf_img_circular_buf_read(s_vf.ring, &image);
    }
    if ((ret != IM_VF_IMG_CIRCULAR_BUF_OK) || (image == NULL)) {
        IM_LOGE("imae example: ring read failed ret=%d", ret);
        return IM_ERR_IO;
    }

    memset(&s_vf.frame, 0, sizeof(s_vf.frame));
    s_vf.frame.index = (int)image->frame_id;
    s_vf.frame.data = image->vaddr[0];
    s_vf.frame.width = (int)image->width;
    s_vf.frame.height = (int)image->height;
    s_vf.frame.timeStamp = (int64_t)image->timestamp;
    /* Use the cached image's layout: the NV12 Y-only writer owns its tight stride. */
    s_vf.frame.format = image->format == IM_VF_FMT_YUYV ? IM_AE_FMT_YUYV : IM_AE_FMT_NV12;
    s_vf.frame.stride_bytes = image->stride[0];
    *frame_out = s_vf.frame;
    *image_out = image;
    return IM_OK;
}

static void vf_release_frame(const im_vf_image_t *image)
{
    int ret = im_vf_img_circular_buf_release(s_vf.ring, image);

    if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
        IM_LOGE("imae example: ring release failed ret=%d", ret);
    }
}

static void vf_show_box(const im_ae_rect_t *box)
{
    im_vf_osd_box_t osd_box = {0};
    int ret;

    osd_box.x = IMAE_EXAMPLE_VIEW_X + box->ul_x;
    osd_box.y = IMAE_EXAMPLE_VIEW_Y + box->ul_y;
    osd_box.width = box->br_x - box->ul_x + 1;
    osd_box.height = box->br_y - box->ul_y + 1;
    osd_box.color = IM_VF_OSD_COLOR_GREEN;
    osd_box.valid = true;

    ret = im_vf_display_osd_register_source(IMAE_EXAMPLE_DISPLAY_ID,
        IMAE_EXAMPLE_OSD_SOURCE, 1U, IMAE_EXAMPLE_OSD_LINE_WIDTH);
    if (ret == IM_VF_OK) {
        ret = im_vf_display_osd_update(IMAE_EXAMPLE_DISPLAY_ID,
            IMAE_EXAMPLE_OSD_SOURCE, &osd_box, 1U);
    }
    if (ret != IM_VF_OK) {
        IM_LOGE("imae example: submit metering OSD failed ret=%d", ret);
        return;
    }

    IM_LOGI("imae example: metering box %dx%d at (%d,%d) on the panel",
            osd_box.width, osd_box.height, osd_box.x, osd_box.y);
}

static int vf_frame_cb(const im_vf_frame_t *frame, void *user_data)
{
    im_ae_example_vf_t *vf = (im_ae_example_vf_t *)user_data;
    int ret;

    if ((frame == NULL) || (vf == NULL)) {
        return IM_VF_OK;
    }

    switch (frame->image.format) {
    case IM_VF_FMT_NV12:
        /* This subscription receives tight I2D output, as required by the Y-only writer. */
        ret = im_vf_img_circular_buf_write_y_only(vf->ring, &frame->image);
        break;
    case IM_VF_FMT_YUYV:
        /* Keep packed Y/U/V and its byte stride intact; AE reads Y in place. */
        ret = im_vf_img_circular_buf_write(vf->ring, &frame->image);
        break;
    default:
        IM_LOGE("imae example: unsupported frame format fmt=%d stride=%u size=%ux%u ret=%d",
                (int)frame->image.format, (unsigned int)frame->image.stride[0],
                (unsigned int)frame->image.width, (unsigned int)frame->image.height,
                (int)IM_VF_ERR_NOT_SUPPORTED);
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
        /* Full/busy slots drop frames while the consumer is still metering; the
         * count reaches the status line so a dropping pipeline is still visible. */
        if (ret == IM_VF_IMG_CIRCULAR_BUF_ERR_FULL || ret == IM_VF_IMG_CIRCULAR_BUF_ERR_BUSY) {
            vf->dropped++;
        } else {
            IM_LOGE("imae example: ring write failed fmt=%d stride=%u bytes=%u ret=%d",
                    (int)frame->image.format, (unsigned int)frame->image.stride[0],
                    (unsigned int)frame->image.data_size, ret);
        }
        return IM_VF_OK;
    }

    os_semaphore_post(&vf->frame_ready);
    return IM_VF_OK;
}

static error_code_t vf_deinit(void)
{
    if (s_vf.graph != NULL) {
        int ret = im_vf_graph_destroy(&s_vf.graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("imae example: Graph destroy failed ret=%d; preserve ring and semaphore", ret);
            return ret;
        }
        s_vf.sub = NULL;
    }

    if (s_vf.ring != NULL) {
        if (im_vf_img_circular_buf_destroy(s_vf.ring) != IM_VF_IMG_CIRCULAR_BUF_OK)
            return IM_ERR_BUSY;
        s_vf.ring = NULL;
    }
    if (s_vf.sem_ready) {
        os_semaphore_uninit(&s_vf.frame_ready);
        s_vf.sem_ready = false;
    }
    return IM_OK;
}
