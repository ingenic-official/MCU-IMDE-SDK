#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "im_log.h"
#include "im_time.h"
#include "time_statistics.h"
#include "ivs_common.h"
#include "face_alg.h"
#include "face_app.h"
#include "face_common.h"
#include "face_display.h"
#include "face_jpeginfo.h"
#include "face_ir_ae.h"
#include "face_ir_data.h"
#include "face_ir_liveness.h"
#include "face_internal.h"
#include "im_face_cfg.h"

#define IM_FACE_IR_HEAD_MIN_AREA 10000
#define IM_FACE_IR_HEAD_EDGE_MARGIN_X 24
/* Minimum interval between two per-frame diagnostic lines, in milliseconds. */
#define IM_FACE_IR_LOG_INTERVAL_MS 1000U

static void im_face_ir_img_convert_ivs(const im_vf_image_t *frame, IVSFrame *sframe);
static int im_face_ir_filter_box(const facecap_param_output_t *result,
                                 const IVSFrame *frame,
                                 im_face_class_type_t class_type,
                                 int min_area,
                                 int edge_margin_x,
                                 int *indices);
static void im_face_ir_update_boxes(const facecap_param_output_t *result);
static void im_face_ir_collect_debug_info(const im_vf_image_t *ir_frame,
                                          const faceCap_face_info *face,
                                          const faceCap_face_info *head,
                                          float live_score,
                                          float brightness,
                                          int liveness_result);

static face_liveness_debug_info_t g_ir_debug;
static uint32_t s_liveness_log_ms;

/**
 * Initialize the face_ir pipeline: allocate the IR data buffer and register the IR data service.
 */
int im_face_ir_init(im_vf_graph_t *graph, size_t capacity, size_t max_data_size)
{
    if (graph == NULL) {
        return -1;
    }
    if (im_face_ir_data_init(capacity, max_data_size) < 0) {
        return -1;
    }

    if (im_face_ir_data_service_init(graph) < 0) {
        im_face_ir_data_deinit();
        return -1;
    }

    return 0;
}

/**
 * Stop the IR input pipeline: disable writes and release the AE context.
 */
void im_face_ir_stop(void)
{
    im_face_ir_data_set_enabled(false);
    im_face_ir_ae_deinit();
}

/**
 * Release the buffers and subscriptions of the IR input pipeline.
 */
void im_face_ir_deinit(void)
{
    im_face_ir_stop();
    im_face_ir_data_service_deinit();
    im_face_ir_data_deinit();
}

/**
 * Start IR runtime processing: initialize IR AE and allow IR data to be queued.
 */
void im_face_ir_start(void)
{
    im_face_ir_ae_init();
    im_face_ir_data_set_enabled(true);
}

/**
 * Process one IR frame, output the liveness result and save the current IR image before release.
 */
int im_face_ir_process_liveness(IMPIVSInterface *interface,
                                float alive_th,
                                float *live_score,
                                int *liveness_result,
                                float *brightness)
{
    const im_vf_image_t *ir_frame = NULL;
    IVSFrame ir_sframe;
    facecap_param_output_t *result = NULL;
    faceCap_face_info ir_face;
    int indices[IM_FACE_REC_MAX_FACE_NUM];
    int candidate_count = 0;
    int face_index = -1;
    int head_index = -1;
    const faceCap_face_info *head_info = NULL;
    int ret = 0;
    int ir_rec_stage;

    if (!interface || !live_score || !liveness_result || !brightness) {
        return -1;
    }

    *live_score = 0.0f;
    *brightness = 0.0f;
    *liveness_result = -1;
    memset(&g_ir_debug, 0, sizeof(g_ir_debug));

    if (!im_face_ir_data_read(&ir_frame)) {
        return -1;
    }

    /* The reader has already rejected repeated frames; time this IR frame only. */
    ir_rec_stage = im_face_alg_get_time_stats()->ir_rec;
    im_time_stats_start(ir_rec_stage);
    ir_sframe.sensor_index = FACE_IR_CAMERA_INDEX;
    im_face_ir_img_convert_ivs(ir_frame, &ir_sframe);
    im_face_ir_save_pic(ir_frame);

    ret = im_face_alg_detect(interface, &ir_sframe, (void **)&result);
    if (ret < 0 || !result) {
        IM_LOGE("ir face det error, ret:%d\n", ret);
        ret = -1;
        goto out;
    }

    im_face_ir_update_boxes(result);
    candidate_count = im_face_ir_filter_box(result,
                                            &ir_sframe,
                                            IM_FACE_CLASS_HEAD,
                                            IM_FACE_IR_HEAD_MIN_AREA,
                                            IM_FACE_IR_HEAD_EDGE_MARGIN_X,
                                            indices);
    head_index = im_face_select_max_box(result, indices, candidate_count);
    if (head_index >= 0) {
        head_info = &result->face[head_index];
    }

    candidate_count = im_face_ir_filter_box(result,
                                            &ir_sframe,
                                            IM_FACE_CLASS_FACE,
                                            0,
                                            0,
                                            indices);
    face_index = im_face_select_max_box(result, indices, candidate_count);
    if (face_index >= 0) {
        ir_face = result->face[face_index];
        im_face_ir_ae_process(ir_frame,
                              &ir_face.show_box,
                              IM_FACE_IR_AE_TARGET_FACE);
        ret = im_face_alg_liveness(&ir_sframe,
                                   ir_face,
                                   alive_th,
                                   live_score,
                                   liveness_result,
                                   brightness);
        if (*liveness_result != 1) {
            uint32_t now_ms = sys_time_get_ms();

            if (now_ms - s_liveness_log_ms >= IM_FACE_IR_LOG_INTERVAL_MS) {
                s_liveness_log_ms = now_ms;
                IM_LOGI("liveness result:%d, live_score:%f, alive_th:%f\n",
                        *liveness_result, *live_score, alive_th);
            }
        }
    } else {
        /* No face: fall back to head metering; head boxes are not used for liveness/display. */
        if (head_index >= 0) {
            im_face_ir_ae_process(ir_frame,
                                  &result->face[head_index].show_box,
                                  IM_FACE_IR_AE_TARGET_HEAD);
        } else {
            im_face_ir_ae_process(ir_frame,
                                  NULL,
                                  IM_FACE_IR_AE_TARGET_NONE);
        }
    }

out:
    const faceCap_face_info *face = (face_index >= 0) ? &ir_face : NULL;
    im_face_ir_collect_debug_info(ir_frame, face, head_info,
                                  *live_score, *brightness, *liveness_result);
    if (im_face_jpeginfo_process_ir(ir_frame) < 0) {
        IM_LOGE("ir jpeginfo save failed\n");
    }

    if (result) {
        int release_ret = interface->releaseResult(interface, (void **)&result);
        if (release_ret < 0) {
            IM_LOGE("ir releaseResult error\n");
            ret = release_ret;
        }
    }
    im_face_ir_data_release(ir_frame);
    if (ret >= 0) {
        im_time_stats_end(ir_rec_stage);
    }
    return ret;
}

/**
 * Convert an IR data buffer frame into an algorithm input frame
 */
static void im_face_ir_img_convert_ivs(const im_vf_image_t *frame, IVSFrame *sframe)
{
    memset(sframe, 0, sizeof(*sframe));
    sframe->index = (int)frame->frame_id;
    sframe->data = frame->vaddr[0];
    sframe->height = frame->height;
    sframe->width = frame->width;
    sframe->timeStamp = frame->timestamp;
}

/**
 * Update the IR detection boxes; display draws these business boxes when the source switches to IR.
 */
static void im_face_ir_update_boxes(const facecap_param_output_t *result)
{
    im_vf_osd_box_t faces[IM_FACE_REC_MAX_FACE_NUM] = {0};

    if (!result) {
        im_face_display_clear_boxes(IM_FACE_DISPLAY_SOURCE_IR);
        return;
    }

    for (int i = 0; i < result->count && i < IM_FACE_REC_MAX_FACE_NUM; ++i) {
        /* The current business displays only targets the SDK marks as faces. */
        if (result->face[i].class_id != IM_FACE_CLASS_FACE) {
            continue;
        }

        faces[i].x = result->face[i].show_box.ul.x;
        faces[i].y = result->face[i].show_box.ul.y;
        faces[i].width = result->face[i].show_box.br.x - result->face[i].show_box.ul.x;
        faces[i].height = result->face[i].show_box.br.y - result->face[i].show_box.ul.y;
        faces[i].color = IM_VF_OSD_COLOR_YELLOW;
        faces[i].valid = im_face_display_is_target_visible(IM_FACE_DISPLAY_SOURCE_IR,
                                                              faces[i].x,
                                                              faces[i].y,
                                                              faces[i].width,
                                                              faces[i].height);
    }

    /* Same rule as the RGB side: no boxing once recognition left the screen. */
    if (im_face_app_get_mode() == IM_FACE_REC_MODE) {
        im_face_display_update_boxes(IM_FACE_DISPLAY_SOURCE_IR, faces, IM_FACE_REC_MAX_FACE_NUM);
    } else {
        im_face_display_clear_boxes(IM_FACE_DISPLAY_SOURCE_IR);
    }
}

/* Filter the metering candidate boxes out of the IR detection result */
static int im_face_ir_filter_box(const facecap_param_output_t *result,
                                 const IVSFrame *frame,
                                 im_face_class_type_t class_type,
                                 int min_area,
                                 int edge_margin_x,
                                 int *indices)
{
    int count = 0;

    if (result == NULL || indices == NULL) {
        return 0;
    }

    /* The margin check needs a valid frame size; an invalid frame yields no candidate. */
    if (edge_margin_x > 0 &&
        (frame == NULL || frame->width <= 0 || frame->height <= 0)) {
        return 0;
    }

    for (int i = 0; i < result->count && i < IM_FACE_REC_MAX_FACE_NUM; ++i) {
        const faceCap_face_info *face = &result->face[i];
        int width = face->show_box.br.x - face->show_box.ul.x;
        int height = face->show_box.br.y - face->show_box.ul.y;
        int area;

        if (face->class_id != (int)class_type) {
            continue;
        }

        if (width <= 0 || height <= 0) {
            continue;
        }

        area = width * height;
        if (area < min_area) {
            continue;
        }

        if (edge_margin_x > 0 &&
            (face->show_box.ul.x < edge_margin_x ||
             face->show_box.br.x > frame->width - edge_margin_x)) {
            continue;
        }

        indices[count++] = i;
    }

    return count;
}

const face_liveness_debug_info_t *im_face_ir_get_debug_info(void)
{
    return &g_ir_debug;
}

/* Collect the diagnostics of one IR liveness frame for picture saving to serialise to disk. */
static void im_face_ir_collect_debug_info(const im_vf_image_t *ir_frame,
                                          const faceCap_face_info *face,
                                          const faceCap_face_info *head,
                                          float live_score,
                                          float brightness,
                                          int liveness_result)
{
    /* Liveness */
    g_ir_debug.alive_th = im_get_face_rec_alg_config()->ir_alive_th;
    g_ir_debug.live_score = live_score;
    g_ir_debug.brightness = brightness;
    g_ir_debug.liveness_result = liveness_result;

    /* IR AE of the same frame */
    if (im_face_ir_ae_get_frame_result(ir_frame, &g_ir_debug.ir_ae,
                                       &g_ir_debug.ir_ae_debug)) {
        g_ir_debug.ir_ae_valid = true;
    }

    if (head != NULL) {
        g_ir_debug.head_box_valid = true;
        g_ir_debug.head_box_x = head->show_box.ul.x;
        g_ir_debug.head_box_y = head->show_box.ul.y;
        g_ir_debug.head_box_w = head->show_box.br.x - head->show_box.ul.x + 1;
        g_ir_debug.head_box_h = head->show_box.br.y - head->show_box.ul.y + 1;
        g_ir_debug.head_track_id = head->track_id;
    }

    if (face == NULL) {
        return;
    }

    /* Largest face box (single) */
    g_ir_debug.box_valid = true;
    g_ir_debug.box_x = face->show_box.ul.x;
    g_ir_debug.box_y = face->show_box.ul.y;
    g_ir_debug.box_w = face->show_box.br.x - face->show_box.ul.x + 1;
    g_ir_debug.box_h = face->show_box.br.y - face->show_box.ul.y + 1;
    g_ir_debug.track_id = face->track_id;
}
