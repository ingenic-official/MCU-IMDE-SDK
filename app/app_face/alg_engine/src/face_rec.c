#include <string.h>
#include <stdlib.h>
#include "im_time.h"
#include "ivs_common.h"
#include "im_af_player.h"
#include "time_statistics.h"
#include "face_app.h"
#include "face_display.h"
#include "face_rec.h"
#include "face_ae.h"
#include "face_alg.h"
#include "face_ir_liveness.h"
#include "face_jpeginfo.h"
#include "face_internal.h"
#include "face_common.h"
#include "face_feat_store_memory.h"
#include "im_face_cfg.h"
#include "im_log.h"

#define IM_FACE_HEAD_MIN_AREA 10000 /* Minimum area of an RGB AE head candidate box, in pixels squared. */
#define IM_FACE_HEAD_EDGE_MARGIN_X 24 /* Fixed left/right margin of a head box, in pixels. */
/* Minimum interval between two per-frame diagnostic lines, in milliseconds. */
#define IM_FACE_REC_LOG_INTERVAL_MS 1000U

static int g_old_rec_id = -1;
static uint64_t g_old_rec_time = 0;
static face_rec_debug_info_t g_rec_debug;
static im_af_player_handle_t g_prompt_handle = IM_AF_PLAYER_INVALID_HANDLE;
static uint32_t s_quality_log_ms;
static uint32_t s_liveness_log_ms;

static void im_face_rec_collect_debug_info(const faceCap_face_info *face,
                                           const faceCap_face_info *head,
                                           const IVSFrame *sframe, float score, float min_dist,
                                           uint32_t feature_id, const char *feature_name,
                                           float live_score,
                                           float brightness,
                                           int liveness_result);

static void im_adjust_box_above_h(im_vf_osd_box_t *box, int h)
{
    int truncated_height;
    float ratio;

    if (!box || !box->valid || box->height <= 0) {
        return;
    }

    if (box->y >= h) {
        return;
    }

    truncated_height = h - box->y;
    ratio = (float)truncated_height / box->height;
    if (ratio >= (1.0f / 3.0f)) {
        box->valid = false;
        return;
    }

    box->y = h;
    box->height -= truncated_height;
    if (box->height <= 0) {
        box->valid = false;
        box->height = 0;
    }
}

/* Collect the head boxes usable for RGB AE */
static const IVSRect *im_face_rec_select_head_ae_rect(const faceCap_face_info *face,
                                                     const IVSFrame *frame,
                                                     int *area)
{
    int head_width;
    int head_height;
    int head_area;

    head_width = face->show_box.br.x - face->show_box.ul.x;
    head_height = face->show_box.br.y - face->show_box.ul.y;
    if (frame->width <= 0 || head_width <= 0 || head_height <= 0) {
        return NULL;
    }

    head_area = head_width * head_height;
    if (head_area < IM_FACE_HEAD_MIN_AREA) {
        return NULL;
    }

    if (face->show_box.ul.x < IM_FACE_HEAD_EDGE_MARGIN_X ||
        face->show_box.br.x > frame->width - IM_FACE_HEAD_EDGE_MARGIN_X) {
        return NULL;
    }

    *area = head_area;
    return &face->show_box;
}

void im_face_rec_reset(void)
{
    g_old_rec_id = -1;
    g_old_rec_time = 0;
    im_face_ae_reset();
}

int im_face_rec_handle_frame(const im_vf_image_t *frame)
{
    IVSFrame sframe;
    IMPIVSInterface *interface = im_face_alg_get_interface();
    rec_handle_t *rec_handle = im_face_alg_get_rec_handle();
    im_feature_memory_manager *feat_manager = im_face_app_get_feat_manager();
    im_face_rec_alg_param *alg_cfg = im_get_face_rec_alg_config();
    im_face_rec_param *face_param = im_get_face_rec_config();
    im_face_time_stats *time_stats = im_face_alg_get_time_stats();
    facecap_param_output_t *result = NULL;
    im_vf_osd_box_t faces[IM_FACE_REC_MAX_FACE_NUM] = {0};
    const IVSRect *head_ae_rect = NULL;
    const faceCap_face_info *head_info = NULL;
    float score = 0.0f;
    float min_dist = 0.0f;
    uint32_t feature_id = 0U;
    char feature_name[IM_MAX_NAME_LENGTH] = {0};
    int max_area = 0;
    int face_index = -1;
    int max_head_area = 0;
    uint64_t now = sys_time_get_us();
    uint32_t now_ms = sys_time_get_ms();
    float live_score = 0.0f;
    float brightness = 0.0f;
    int liveness_result = -1;
    int ret;

    if (!frame || !interface || !rec_handle || !feat_manager || !alg_cfg || !face_param) {
        IM_LOGE("invalid parameters\n");
        return -1;
    }

    /* Liveness mode: IR uses IR liveness, RGB uses RGB frame liveness. */
    im_face_liveness_mode_t liveness_mode = face_param->liveness_mode;

    /* im_vf_image_t -> IVSFrame for the algorithm; jpeginfo uses the frame directly for fourcc/data_size */
    im_face_img_convert_ivs(frame, &sframe);
    sframe.sensor_index = FACE_RGB_CAMERA_INDEX;

    memset(&g_rec_debug, 0, sizeof(g_rec_debug));
    im_time_stats_start(time_stats->rec_all);

    if ((now - g_old_rec_time) > FACE_REC_INTERVAL_TIME) {
        if (g_old_rec_id != -1) {

            im_hmi_msg_t data = {0};
            data.msg_type = IM_HMI_TYPE_FACE;
            data.cmd = IM_FACE_CMD_STATUS_REC;
            im_face_app_send_ui_msg(data);

        }
        g_old_rec_time = 0;
        g_old_rec_id = -1;
    }

    /* Only the IR liveness mode handles IR frames, so RGB and off modes skip the IR
     * det/AE/liveness path entirely. */
    if (liveness_mode == IM_FACE_LIVENESS_MODE_IR) {
        im_face_ir_process_liveness(interface,
                                     alg_cfg->ir_alive_th,
                                     &live_score,
                                     &liveness_result,
                                     &brightness);
        /* A zero threshold turns the liveness gate off at the business level. */
        if (alg_cfg->ir_alive_th <= 0.0f) {
            liveness_result = 1;
        }
    }

    ret = im_face_alg_detect(interface, &sframe, (void **)&result);
    if (ret < 0) {
        IM_LOGE("face det error, ret:%d\n", ret);
        return -1;
    }

    facecap_param_output_t *r = (facecap_param_output_t *)result;
    for (int i = 0; i < r->count; ++i) {
        int current_area;

        /* A valid head box becomes the RGB AE fallback when no visible face is present. */
        if (r->face[i].class_id == IM_FACE_CLASS_HEAD) {
            const IVSRect *candidate_head_ae_rect;

            candidate_head_ae_rect = im_face_rec_select_head_ae_rect(&r->face[i],
                                                                     &sframe,
                                                                     &current_area);
            if (candidate_head_ae_rect != NULL &&
                current_area > max_head_area) {
                max_head_area = current_area;
                head_ae_rect = candidate_head_ae_rect;
                head_info = &r->face[i];
            }
            continue;
        }

        /* Skip unknown types. */
        if (r->face[i].class_id != 0) {
            continue;
        }

        faces[i].x = r->face[i].show_box.ul.x;
        faces[i].y = r->face[i].show_box.ul.y;
        faces[i].width = r->face[i].show_box.br.x - r->face[i].show_box.ul.x;
        faces[i].height = r->face[i].show_box.br.y - r->face[i].show_box.ul.y;
        faces[i].color = IM_VF_OSD_COLOR_YELLOW;
        faces[i].valid = im_face_display_is_target_visible(IM_FACE_DISPLAY_SOURCE_RGB,
                                                              faces[i].x,
                                                              faces[i].y,
                                                              faces[i].width,
                                                              faces[i].height);
        im_adjust_box_above_h(&faces[i], FACE_STATUS_BAR_HEIGHT);
        if (!faces[i].valid) {
            continue;
        }

        current_area = faces[i].width * faces[i].height;
        if (current_area > max_area) {
            max_area = current_area;
            face_index = i;
        }
    }

    im_time_stats_start(time_stats->face_ae);
    /* The AE switch is the face parameter's own value and im_face_ae_process() returns early
     * when it is off, so every frame is offered to the wrapper, which decides whether to meter. */
    if (face_index != -1) {
        /* Meter with the face box and mark the target type as "face" */
        im_face_ae_process(frame,
                           &r->face[face_index].show_box,
                           IM_FACE_AE_TARGET_FACE);
    } else if (head_ae_rect != NULL) {
        /* No face but a head box exists: meter with the head box and mark it as "head" */
        im_face_ae_process(frame,
                           head_ae_rect,
                           IM_FACE_AE_TARGET_HEAD);
    } else {
        /* Neither face nor head: meter the whole frame and mark it as "no target" */
        im_face_ae_process(frame, NULL, IM_FACE_AE_TARGET_NONE);
    }
    im_time_stats_end(time_stats->face_ae);

    if (face_index != -1) {
        faceCap_face_info *face_info = &r->face[face_index];

        if (liveness_mode == IM_FACE_LIVENESS_MODE_OFF) {
            /* Liveness is disabled: no score is computed and every detected face passes. */
            liveness_result = 1;
        } else if (liveness_mode == IM_FACE_LIVENESS_MODE_RGB) {
            im_face_alg_liveness(&sframe,
                                       *face_info,
                                       alg_cfg->rgb_alive_th,
                                       &live_score,
                                       &liveness_result,
                                       &brightness);
            /* A zero threshold turns the liveness gate off at the business level. */
            if (alg_cfg->rgb_alive_th <= 0.0f) {
                liveness_result = 1;
            }
            if (liveness_result != 1 && now_ms - s_liveness_log_ms >= IM_FACE_REC_LOG_INTERVAL_MS) {
                s_liveness_log_ms = now_ms;
                IM_LOGI("liveness result:%d, live_score:%f, alive_th:%f\n",
                        liveness_result, live_score, alg_cfg->rgb_alive_th);
            }
        }

        if (face_info->confidence < alg_cfg->det_conf || face_info->blur_score < face_param->blur_score ||
            abs(face_info->face_pose_res.yaw) > face_param->yaw || abs(face_info->face_pose_res.pitch) > face_param->pitch ||
            abs(face_info->face_pose_res.roll) > face_param->roll) {
            if (now_ms - s_quality_log_ms >= IM_FACE_REC_LOG_INTERVAL_MS) {
                s_quality_log_ms = now_ms;
                IM_LOGI("face quality is bad!, face_state_quality:%d pose:%f,%f,%f blur:%f confidence:%f \n",
                        face_info->face_state_quality, face_info->face_pose_res.yaw, face_info->face_pose_res.pitch,
                        face_info->face_pose_res.roll, face_info->blur_score, face_info->confidence);
            }
            goto END;
        }

        if (g_old_rec_id != r->face[face_index].track_id) {
            fr_core_feature_t fr_output = {0};
            int index = -1;

            if (liveness_result == 1) {
                ret = im_face_alg_feature(rec_handle,
                                          r->face[face_index],
                                          sframe.data,
                                          &fr_output);
                if (ret == 0 && feat_manager->valid_count > 0) {
                    im_time_stats_start(time_stats->compare);
                    ret = jz_ivs_facerec_FaceRec_ScoreCalc(fr_output.emb,
                                                           feat_manager->base_features,
                                                           feat_manager->valid_count,
                                                           &score,
                                                           &index,
                                                           &min_dist,
                                                           1,
                                                           0.117,
                                                           1.2,
                                                           10,
                                                           1.0);
                    im_time_stats_end(time_stats->compare);
                    IM_LOGI("compare score:%f, min_dist:%f, index:%d\n", score, min_dist, index);

                    if (ret >= 0 && index >= 0 && min_dist < alg_cfg->compare_th) {
                        im_feature_data *rec_result = im_feature_memory_get_by_base_index(feat_manager, index);
                        if (rec_result) {
                            faces[face_index].color = IM_VF_OSD_COLOR_GREEN;
                            feature_id = rec_result->header.id;
                            strncpy(feature_name, rec_result->header.name,
                                    sizeof(feature_name) - 1U);
                            g_old_rec_id = r->face[face_index].track_id;
                            g_old_rec_time = sys_time_get_us();

                            /* The send API copies the payload into the HMI pool before
                             * returning (free_cb == NULL), so a stack buffer is enough. */
                            im_face_message_t face_rec_result_payload = {0};
                            im_hmi_msg_t data = {0};

                            face_rec_result_payload.sucess = true;
                            memcpy(face_rec_result_payload.name,
                                   rec_result->header.name,
                                   sizeof(face_rec_result_payload.name));

                            data.msg_type = IM_HMI_TYPE_FACE;
                            data.cmd = IM_FACE_CMD_STATUS_REC_SUCCESS;
                            data.data = &face_rec_result_payload;
                            data.len = sizeof(face_rec_result_payload);
                            im_face_app_send_ui_msg(data);

                            if (im_get_face_rec_param()->rec_sound_enabled) {
                                im_af_player_task_cfg_t task_cfg;
                                im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
                                im_af_player_file_cfg_t file_cfg;
                                im_af_player_task_cfg_set_default(&task_cfg);
                                task_cfg.pri = IM_AF_PLAYER_PRI_URGENT;
                                im_af_player_file_cfg_set_default(&file_cfg);
                                file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_WAV;
                                /* A previous prompt may still own a task slot: stop it first. */
                                im_face_rec_stop_prompt();
                                int prompt_ret = im_af_player_open_file(ALG_AUDIO_REC_SUCCESS_PATH,
                                                                        &file_cfg, &task_cfg, &handle);
                                if (prompt_ret == IM_AF_OK)
                                    g_prompt_handle = handle;
                            }
                        }
                    }
                }
            }
        } else {
            faces[face_index].color = IM_VF_OSD_COLOR_GREEN;
        }
    }

END:
    /* Publish the boxes only while recognition owns the screen: a frame still in flight
     * across a page switch would otherwise draw them over the page that just opened. */
    if (im_face_app_get_mode() == IM_FACE_REC_MODE) {
        im_face_display_update_boxes(IM_FACE_DISPLAY_SOURCE_RGB, faces, IM_FACE_REC_MAX_FACE_NUM);
    } else {
        im_face_display_clear_boxes(IM_FACE_DISPLAY_SOURCE_RGB);
    }

    const faceCap_face_info *face = (face_index >= 0) ? &r->face[face_index] : NULL;
    im_face_rec_collect_debug_info(face, head_info,
                                   &sframe, score, min_dist, feature_id, feature_name,
                                   live_score, brightness, liveness_result);

    if (im_face_jpeginfo_process_rgb(frame) < 0) {
        IM_LOGE("rgb jpeginfo save failed\n");
    }

    ret = interface->releaseResult(interface, (void **)&result);
    if (ret < 0) {
        IM_LOGE("releaseResult error\n");
        }

    im_time_stats_end(time_stats->rec_all);
    return ret;
}

const face_rec_debug_info_t *im_face_rec_get_debug_info(void)
{
    return &g_rec_debug;
}

/* Collect the diagnostics of one RGB recognition frame so the picture store can serialise it. */
static void im_face_rec_collect_debug_info(const faceCap_face_info *face,
                                           const faceCap_face_info *head,
                                           const IVSFrame *sframe,
                                           float score,
                                           float min_dist,
                                           uint32_t feature_id,
                                           const char *feature_name,
                                           float live_score,
                                           float brightness,
                                           int liveness_result)
{
    const im_face_rec_alg_param *alg_cfg = im_get_face_rec_alg_config();
    const im_face_rec_param *face_param = im_get_face_rec_config();
    im_vf_image_t frame_header;

    /* Thresholds (independent of whether a face is present) */
    g_rec_debug.det_conf_th = alg_cfg->det_conf;
    g_rec_debug.compare_th = alg_cfg->compare_th;
    g_rec_debug.yaw_th = face_param->yaw;
    g_rec_debug.pitch_th = face_param->pitch;
    g_rec_debug.roll_th = face_param->roll;
    g_rec_debug.blur_th = face_param->blur_score;

    /* Comparison result */
    g_rec_debug.min_dist = min_dist;
    g_rec_debug.compare_score = score;
    g_rec_debug.feature_id = feature_id;
    if (feature_name != NULL) {
        strncpy(g_rec_debug.feature_name, feature_name, sizeof(g_rec_debug.feature_name) - 1U);
    }

    /* Liveness (filled in RGB liveness mode; the IR side provides it in IR mode) */
    g_rec_debug.alive_th = alg_cfg->rgb_alive_th;
    g_rec_debug.live_score = live_score;
    g_rec_debug.brightness = brightness;
    g_rec_debug.liveness_result = liveness_result;

    /* RGB AE of the same frame */
    memset(&frame_header, 0, sizeof(frame_header));
    frame_header.frame_id = (uint32_t)sframe->index;
    frame_header.timestamp = sframe->timeStamp;
    frame_header.width = (uint32_t)sframe->width;
    frame_header.height = (uint32_t)sframe->height;
    if (im_face_ae_get_frame_result(&frame_header, &g_rec_debug.rgb_ae,
                                    &g_rec_debug.rgb_ae_debug)) {
        g_rec_debug.rgb_ae_valid = true;
    }

    /* Record the largest head and face boxes separately so the JPEG metadata holds both results. */
    if (head != NULL) {
        g_rec_debug.head_box_valid = true;
        g_rec_debug.head_box_x = head->show_box.ul.x;
        g_rec_debug.head_box_y = head->show_box.ul.y;
        g_rec_debug.head_box_w = head->show_box.br.x - head->show_box.ul.x + 1;
        g_rec_debug.head_box_h = head->show_box.br.y - head->show_box.ul.y + 1;
        g_rec_debug.head_track_id = head->track_id;
    }

    /* Skip the detection/quality/box diagnostics when there is no valid face. */
    if (face == NULL) {
        return;
    }

    /* Raw detection values */
    g_rec_debug.confidence = face->confidence;

    /* Raw quality values */
    g_rec_debug.yaw = face->face_pose_res.yaw;
    g_rec_debug.pitch = face->face_pose_res.pitch;
    g_rec_debug.roll = face->face_pose_res.roll;
    g_rec_debug.blur_score = face->blur_score;

    /* Largest face box (single) */
    g_rec_debug.box_valid = true;
    g_rec_debug.box_x = face->show_box.ul.x;
    g_rec_debug.box_y = face->show_box.ul.y;
    g_rec_debug.box_w = face->show_box.br.x - face->show_box.ul.x + 1;
    g_rec_debug.box_h = face->show_box.br.y - face->show_box.ul.y + 1;
    g_rec_debug.track_id = face->track_id;
}

void im_face_rec_stop_prompt(void)
{
    if (g_prompt_handle != IM_AF_PLAYER_INVALID_HANDLE) {
        (void)im_af_player_stop(g_prompt_handle);
        g_prompt_handle = IM_AF_PLAYER_INVALID_HANDLE;
    }
}
