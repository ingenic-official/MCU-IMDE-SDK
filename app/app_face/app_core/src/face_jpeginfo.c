#include "im_log.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <malloc.h>

#include "hmi_service.h"
#include "im_vf_jpege.h"
#include "im_jpeg_info_proto.h"
#include "im_pic_store.h"
#include "im_time_service.h"
#include "face_jpeginfo.h"
#include "im_face_cfg.h"
#include "ui_language_face.h"

#define IM_FACE_JPEGINFO_JPEG_BUF_SIZE    (64U * 1024U)
#define IM_FACE_JPEGINFO_BOX_TEXT_LEN     32U
#define IM_FACE_JPEGINFO_TEXT_LEN         1536U
#define IM_FACE_JPEGINFO_MAX_BOXES        2U      /* One face BOX + one head BOX */
#define IM_FACE_JPEGINFO_MAX_TLVS         (IM_FACE_JPEGINFO_MAX_BOXES + 1U) /* BOXes + TEXT */
#define IM_FACE_JPEGINFO_FLASH_PATH       "/data/im_pic_store/face"
#define IM_FACE_JPEGINFO_SD_PATH          "/mscblk1p0/im_pic_store/face"
#define IM_FACE_JPEGINFO_APP_NAME          "face"

/* Data stream of the frame being saved; used internally to distinguish RGB and IR captures. */
typedef enum {
    IM_FACE_JPEGINFO_FRAME_TYPE_RGB = 0,
    IM_FACE_JPEGINFO_FRAME_TYPE_IR = 1,
} im_face_jpeginfo_frame_type_t;

/* Runtime context for face capture, including configuration, counters, and encoding buffers. */
typedef struct {
    bool inited;
    bool is_saving;
    bool jpeg_initialized;
    im_face_jpeginfo_config_t config;
    uint16_t saved_count;
    uint8_t *jpeg_buf;
    uint32_t jpeg_buf_size;
    im_jpeg_info_tlv_item_t tlvs[IM_FACE_JPEGINFO_MAX_TLVS];
    char box_text[IM_FACE_JPEGINFO_MAX_BOXES][IM_FACE_JPEGINFO_BOX_TEXT_LEN];
    char diag_text[IM_FACE_JPEGINFO_TEXT_LEN];
} im_face_jpeginfo_context_t;

static im_face_jpeginfo_context_t g_face_jpeginfo;

/**
 * Send a face capture message to the UI.
 *
 * The HMI message payload is consumed asynchronously, so it is copied by the send API
 * (free_cb == NULL) before this function returns.
 */
static int im_face_jpeginfo_send_msg_to_ui(im_face_jpeginfo_cmd_t cmd,
                                           const im_face_jpeginfo_message_t *payload)
{
    im_hmi_msg_t rsp;
    im_face_jpeginfo_message_t face_jpeginfo_result_payload = {0};

    if (payload != NULL) {
        face_jpeginfo_result_payload = *payload;
    }

    memset(&rsp, 0, sizeof(rsp));
    rsp.msg_type = IM_HMI_TYPE_FACE_JPEGINFO;
    rsp.cmd = cmd;
    rsp.data = &face_jpeginfo_result_payload;
    rsp.len = sizeof(face_jpeginfo_result_payload);

    if (!im_send_message_to_ui(rsp)) {
        return -1;
    }

    return 0;
}

/**
 * Report the result of a query or delete operation.
 *
 * Query conditions come from the original HMI request and result statistics come
 * from pic_store. The UI uses the same response to refresh the query or delete page.
 */
static void im_face_jpeginfo_send_pic_op_result(const im_hmi_msg_t *hmi_msg,
                                                int status,
                                                const im_pic_store_result_t *result,
                                                int is_delete)
{
    im_face_jpeginfo_message_t ui_msg;
    const im_face_jpeginfo_message_t *src_msg;

    memset(&ui_msg, 0, sizeof(ui_msg));
    ui_msg.status = status;
    ui_msg.is_delete = is_delete;

    if (hmi_msg != NULL && hmi_msg->data != NULL && hmi_msg->len >= sizeof(im_face_jpeginfo_message_t)) {
        src_msg = (const im_face_jpeginfo_message_t *)hmi_msg->data;
        ui_msg.search_pic_type = src_msg->search_pic_type;
        ui_msg.start_date = src_msg->start_date;
        ui_msg.end_date = src_msg->end_date;
        ui_msg.start_hour = src_msg->start_hour;
        ui_msg.end_hour = src_msg->end_hour;
    }

    if (result != NULL) {
        ui_msg.total_count = result->total_count;
        ui_msg.jpeg_count = result->jpeg_count;
        ui_msg.nv12_count = result->nv12_count;
        ui_msg.delete_count = result->delete_count;
        ui_msg.fail_count = result->fail_count;
    }

    if (im_face_jpeginfo_send_msg_to_ui(IM_FACE_JPEGINFO_CMD_PIC_OP_RESULT, &ui_msg) < 0) {
        IM_LOGE("send face jpeginfo pic op result failed\n");
    }
}

/**
 * Report the actual result of a start/stop saving command.
 *
 * is_saving uses the current service-side state so the UI cannot mistake its local
 * button state for a successfully started save operation.
 */
static void im_face_jpeginfo_send_saving_result(int status)
{
    im_face_jpeginfo_message_t ui_msg;

    memset(&ui_msg, 0, sizeof(ui_msg));
    ui_msg.status = status;
    ui_msg.is_saving = g_face_jpeginfo.is_saving ? 1 : 0;

    if (im_face_jpeginfo_send_msg_to_ui(IM_FACE_JPEGINFO_CMD_SAVING_RESULT, &ui_msg) < 0) {
        IM_LOGE("send face jpeginfo saving result failed\n");
    }
}

/**
 * Stop saving and notify the UI after the requested number of captures is complete.
 *
 * total_count is the number of input frames successfully processed by this module;
 * JPEG, NV12, and BOTH share this counter.
 */
static void im_face_jpeginfo_finish(void)
{
    im_face_jpeginfo_message_t payload;

    g_face_jpeginfo.is_saving = false;

    memset(&payload, 0, sizeof(payload));
    payload.is_saving = 0;
    payload.status = 0;
    payload.total_count = g_face_jpeginfo.saved_count;

    if (im_face_jpeginfo_send_msg_to_ui(IM_FACE_JPEGINFO_CMD_SNAP_DONE, &payload) < 0) {
        IM_LOGE("send face jpeginfo snap done failed\n");
    }
}

/**
 * Stop capture and notify the UI when the save path fails.
 *
 * Do not continue consuming frames after a failure, preventing the backend state
 * and button display from remaining inconsistent.
 */
static void im_face_jpeginfo_stop_for_store_failure(void)
{
    if (!g_face_jpeginfo.is_saving) {
        return;
    }

    g_face_jpeginfo.is_saving = false;
    IM_LOGE("face jpeginfo store failed, stop saving\n");
    im_face_jpeginfo_send_saving_result(-1);
}

/* Map the save location to the module root directory used by pic_store. */
static const char *im_face_jpeginfo_store_path(uint8_t save_path)
{
    switch (save_path) {
    case IM_FACE_JPEGINFO_SAVE_PATH_FLASH:
        return IM_FACE_JPEGINFO_FLASH_PATH;
    case IM_FACE_JPEGINFO_SAVE_PATH_SD:
        return IM_FACE_JPEGINFO_SD_PATH;
    default:
        return NULL;
    }
}

/**
 * Handle image query and delete requests.
 *
 * Select the FLASH or SD directory from save_path in the request and report the
 * resulting statistics through a common response.
 */
static void im_face_jpeginfo_handle_pic_op(const im_hmi_msg_t *hmi_msg, int do_delete)
{
    const im_face_jpeginfo_message_t *msg;
    im_pic_store_filter_t filter;
    im_pic_store_result_t result;
    int ret;

    memset(&filter, 0, sizeof(filter));
    memset(&result, 0, sizeof(result));

    if (hmi_msg == NULL || hmi_msg->data == NULL || hmi_msg->len < sizeof(im_face_jpeginfo_message_t)) {
        IM_LOGE("face jpeginfo pic op payload is invalid\n");
        im_face_jpeginfo_send_pic_op_result(hmi_msg, -1, &result, do_delete);
        return;
    }
    msg = (const im_face_jpeginfo_message_t *)hmi_msg->data;

    filter.base_path = im_face_jpeginfo_store_path(msg->save_path);
    filter.pic_type = msg->search_pic_type;
    filter.start_date = msg->start_date;
    filter.end_date = msg->end_date;
    filter.start_hour = msg->start_hour;
    filter.end_hour = msg->end_hour;

    if (do_delete) {
        ret = im_face_jpeginfo_delete(&filter, &result);
    } else {
        ret = im_face_jpeginfo_search(&filter, &result);
    }

    im_face_jpeginfo_send_pic_op_result(hmi_msg, ret, &result, do_delete);
}

/**
 * Entry point for the face capture HMI service.
 *
 * This callback only dispatches messages and moves parameters; module interfaces
 * perform configuration, save-state changes, queries, and deletes.
 */
static void im_face_jpeginfo_hmi_handler(const im_hmi_msg_t *hmi_msg)
{
    const im_face_jpeginfo_message_t *payload;
    im_face_jpeginfo_config_t config;

    if (hmi_msg == NULL) {
        IM_LOGE("face jpeginfo hmi msg is invalid\n");
        return;
    }

    if (hmi_msg->data != NULL && hmi_msg->len >= sizeof(im_face_jpeginfo_message_t)) {
        payload = (const im_face_jpeginfo_message_t *)hmi_msg->data;
    } else {
        payload = NULL;
    }

    switch (hmi_msg->cmd) {
    case IM_FACE_JPEGINFO_CMD_UPDATE_PIC_CFG:
        if (payload == NULL) {
            IM_LOGE("face jpeginfo cfg payload is invalid\n");
            break;
        }
        config.save_path = payload->save_path;
        config.pic_type = payload->pic_type;
        config.pic_count = payload->pic_count;
        if (im_face_jpeginfo_set_config(&config) < 0) {
            IM_LOGE("update face jpeginfo config failed\n");
        }
        break;
    case IM_FACE_JPEGINFO_CMD_SET_SAVING:
        if (payload == NULL) {
            IM_LOGE("face jpeginfo saving payload is invalid\n");
            im_face_jpeginfo_send_saving_result(-1);
            break;
        }
        if (im_face_jpeginfo_set_saving(payload->is_saving) < 0) {
            IM_LOGE("set face jpeginfo saving failed\n");
            im_face_jpeginfo_send_saving_result(-1);
            break;
        }
        im_face_jpeginfo_send_saving_result(0);
        break;
    case IM_FACE_JPEGINFO_CMD_SEARCH_PIC:
        im_face_jpeginfo_handle_pic_op(hmi_msg, 0);
        break;
    case IM_FACE_JPEGINFO_CMD_DELETE_PIC:
        im_face_jpeginfo_handle_pic_op(hmi_msg, 1);
        break;
    default:
        IM_LOGW("unsupported face jpeginfo msg type:%u\n", (unsigned int)hmi_msg->cmd);
        break;
    }
}

/**
 * @brief Register this module's service-side HMI handler with HMI
 */
int im_face_jpeginfo_hmi_register(void)
{
    return im_hmi_register_service_handler(IM_HMI_TYPE_FACE_JPEGINFO,
                                           im_face_jpeginfo_hmi_handler,
                                           "face_jpeginfo");
}

/* Check whether the image type sent by the UI is supported by the current protocol. */
static bool im_face_jpeginfo_pic_type_valid(uint8_t pic_type)
{
    return (pic_type == IM_FACE_JPEGINFO_PIC_TYPE_JPEG ||
            pic_type == IM_FACE_JPEGINFO_PIC_TYPE_NV12 ||
            pic_type == IM_FACE_JPEGINFO_PIC_TYPE_BOTH);
}

/* Check that the input frame is RGB or IR; reject all other values from the save path. */
static bool im_face_jpeginfo_frame_type_valid(im_face_jpeginfo_frame_type_t frame_type)
{
    return (frame_type == IM_FACE_JPEGINFO_FRAME_TYPE_RGB ||
            frame_type == IM_FACE_JPEGINFO_FRAME_TYPE_IR);
}

/* Append a TEXT TLV string with capacity checking; callers discard extra information on failure. */
static int im_face_jpeginfo_append_text(char *buf, size_t cap, size_t *len, const char *fmt, ...)
{
    va_list args;
    int ret;

    if (!buf || !len || !fmt || *len >= cap) {
        return -1;
    }

    va_start(args, fmt);
    ret = vsnprintf(buf + *len, cap - *len, fmt, args);
    va_end(args);
    if (ret < 0 || (size_t)ret >= cap - *len) {
        return -1;
    }

    *len += (size_t)ret;
    return 0;
}

/* Append AE diagnostic fields; prefix distinguishes RGB AE from IR AE. */
static int im_face_jpeginfo_append_ae_text(char *text,
                                           size_t cap,
                                           size_t *len,
                                           const char *prefix,
                                           const im_ae_result_t *ae_result,
                                           const im_ae_debug_t *ae_debug)
{
    char key[16]; /* The longest key, "rgb_ae_target", is 13 characters; leave spare capacity. */

    if (!text || !len || !prefix || !ae_result || !ae_debug) {
        return -1;
    }

    if (snprintf(key, sizeof(key), "%starget", prefix) >= (int)sizeof(key)) {
        return -1;
    }
    if (im_face_jpeginfo_append_text(text, cap, len,
                                     ";%s=%u",
                                     key,
                                     ae_result->target_value) < 0) {
        return -1;
    }

    if (snprintf(key, sizeof(key), "%svalue", prefix) >= (int)sizeof(key)) {
        return -1;
    }
    if (im_face_jpeginfo_append_text(text, cap, len,
                                     ";%s=cur:%u, next:%u, exp:%u, ag:%u, dg:%u",
                                     key,
                                     ae_result->cur_value,
                                     ae_debug->next_value,
                                     ae_debug->exp_value,
                                     ae_debug->ag_value,
                                     ae_debug->dg_value) < 0) {
        return -1;
    }

    if (snprintf(key, sizeof(key), "%sstate", prefix) >= (int)sizeof(key)) {
        return -1;
    }
    return im_face_jpeginfo_append_text(text,
                                        cap,
                                        len,
                                        ";%s=stable:%u, scene:%u, metered_rect_valid:%u, metered_rect:%d, %d, %d, %d, should_update:%u",
                                        key,
                                        ae_debug->stable,
                                        (unsigned int)ae_debug->scene,
                                        ae_debug->metered_rect_valid ? 1U : 0U,
                                        ae_debug->metered_rect.ul_x,
                                        ae_debug->metered_rect.ul_y,
                                        ae_debug->metered_rect.br_x,
                                        ae_debug->metered_rect.br_y,
                                        ae_result->should_update ? 1U : 0U);
}

/* Create one BOX TLV; each box gets its own text buffer so metadata strings do not overlap. */
static int im_face_jpeginfo_fill_box_tlv(im_jpeg_info_tlv_item_t *item,
                                         int x, int y, int w, int h,
                                         int track_id,
                                         uint16_t box_id,
                                         const char *box_label,
                                         im_jpeg_info_box_color_t color,
                                         char *box_text)
{
    int text_len;

    if (!item || !box_text) {
        return -1;
    }

    if (box_label != NULL) {
        text_len = snprintf(box_text, IM_FACE_JPEGINFO_BOX_TEXT_LEN,
                            "%s;track_id=%d", box_label, track_id);
    } else {
        text_len = snprintf(box_text, IM_FACE_JPEGINFO_BOX_TEXT_LEN,
                            "track_id=%d", track_id);
    }
    if (text_len < 0 || text_len >= (int)IM_FACE_JPEGINFO_BOX_TEXT_LEN) {
        return -1;
    }

    memset(item, 0, sizeof(*item));
    item->item_type = IM_JPEG_INFO_ITEM_BOX;
    item->data.box.box_id = box_id;
    item->data.box.box_color = color;
    item->data.box.bbox.x = (int16_t)x;
    item->data.box.bbox.y = (int16_t)y;
    item->data.box.bbox.w = (int16_t)w;
    item->data.box.bbox.h = (int16_t)h;
    item->data.box.text = box_text;
    item->data.box.text_len = (uint16_t)text_len;
    return 0;
}

/* Submit a TEXT TLV. */
static void im_face_jpeginfo_fill_text_tlv(im_jpeg_info_tlv_item_t *item,
                                           const char *text, uint16_t text_len)
{
    memset(item, 0, sizeof(*item));
    item->item_type = IM_JPEG_INFO_ITEM_TEXT;
    item->data.text.text = text;
    item->data.text.text_len = text_len;
}

/**
 * Merge one frame of diagnostic information into a single TEXT TLV.
 *
 * RGB captures write RGB detection/quality/compare/RGB AE and IR liveness/IR AE;
 * IR captures write only IR liveness/IR AE. If no diagnostic information is valid,
 * do not submit a TEXT TLV and keep only the common frame header and BOX.
 */
static int im_face_jpeginfo_add_extra_text_tlv(im_face_jpeginfo_frame_type_t frame_type,
                                               const face_rec_debug_info_t *rgb,
                                               const face_liveness_debug_info_t *ir,
                                               uint16_t *tlv_count)
{
    size_t len = 0U;
    bool has_extra = false;
    char *text;

    if (!tlv_count || *tlv_count >= IM_FACE_JPEGINFO_MAX_TLVS) {
        return -1;
    }

    text = g_face_jpeginfo.diag_text;
    if (im_face_jpeginfo_append_text(text, IM_FACE_JPEGINFO_TEXT_LEN, &len,
                                     "label=%s",
                                     UI_FACE_JPEG_TEXT_LABEL) < 0) {
        return -1;
    }

    if (frame_type == IM_FACE_JPEGINFO_FRAME_TYPE_RGB && rgb != NULL) {
        if (im_face_jpeginfo_append_text(text,
                                        IM_FACE_JPEGINFO_TEXT_LEN,
                                        &len,
                                        ";det_conf_th=%.6f;confidence=%.6f",
                                        rgb->det_conf_th, rgb->confidence) < 0) {
            return -1;
        }
        if (im_face_jpeginfo_append_text(text,
                                        IM_FACE_JPEGINFO_TEXT_LEN,
                                        &len,
                                        ";quality_th=yaw:%.6f, pitch:%.6f, roll:%.6f, blur:%.6f;quality_value=yaw:%.6f, pitch:%.6f, roll:%.6f, blur:%.6f",
                                        rgb->yaw_th, rgb->pitch_th, rgb->roll_th, rgb->blur_th,
                                        rgb->yaw, rgb->pitch, rgb->roll, rgb->blur_score) < 0) {
            return -1;
        }
        if (im_face_jpeginfo_append_text(text,
                                        IM_FACE_JPEGINFO_TEXT_LEN,
                                        &len,
                                        ";compare_th=%.6f;compare_value=min_dist:%.6f, score:%.6f;id=%lu;name=%s",
                                        rgb->compare_th,
                                        rgb->min_dist, rgb->compare_score,
                                        (unsigned long)rgb->feature_id,
                                        rgb->feature_name) < 0) {
            return -1;
        }
        has_extra = true;

        if (rgb->rgb_ae_valid) {
            if (im_face_jpeginfo_append_ae_text(text,
                                               IM_FACE_JPEGINFO_TEXT_LEN,
                                               &len,
                                               "rgb_ae_",
                                               &rgb->rgb_ae,
                                               &rgb->rgb_ae_debug) < 0) {
                return -1;
            }
            has_extra = true;
        }
        // RGB liveness (written only when RGB liveness is used)
        if (im_get_face_rec_param()->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) {
            if (im_face_jpeginfo_append_text(text,
                                            IM_FACE_JPEGINFO_TEXT_LEN,
                                            &len,
                                             ";live_type=%s;alive_th=%.6f;live_score=%.6f;brightness=%.1f;liveness_result=%d",
                                             "rgb",
                                             rgb->alive_th,
                                             rgb->live_score,
                                             rgb->brightness,
                                             rgb->liveness_result) < 0) {
                return -1;
            }
            has_extra = true;
        }
    }

    if (ir != NULL) {
        // IR liveness (written only when IR liveness is used and an IR face box exists)
        if (im_get_face_rec_param()->liveness_mode == IM_FACE_LIVENESS_MODE_IR && ir->box_valid) {
            if (im_face_jpeginfo_append_text(text,
                                            IM_FACE_JPEGINFO_TEXT_LEN,
                                            &len,
                                             ";live_type=%s;alive_th=%.6f;live_score=%.6f;brightness=%.1f;liveness_result=%d",
                                             "ir",
                                             ir->alive_th,
                                             ir->live_score,
                                             ir->brightness,
                                             ir->liveness_result) < 0) {
                return -1;
            }
            has_extra = true;
        }

        if (ir->ir_ae_valid) {
            if (im_face_jpeginfo_append_ae_text(text,
                                               IM_FACE_JPEGINFO_TEXT_LEN,
                                               &len,
                                               "ir_ae_",
                                               &ir->ir_ae,
                                               &ir->ir_ae_debug) < 0) {
                return -1;
            }
            has_extra = true;
        }
    }

    if (!has_extra) {
        return 0;
    }

    im_face_jpeginfo_fill_text_tlv(&g_face_jpeginfo.tlvs[*tlv_count], text, (uint16_t)len);
    (*tlv_count)++;
    return 0;
}

/**
 * Assemble IMJI information in the JPEG APP15 segment.
 *
 * The common frame header is always written; when diagnostic information is
 * present, append the available face/head BOXes and the additional face information.
 */
static int im_face_jpeginfo_prepare_info(const im_vf_image_t *frame,
                                         im_face_jpeginfo_frame_type_t frame_type,
                                         const face_rec_debug_info_t *rgb,
                                         const face_liveness_debug_info_t *ir,
                                         im_jpeg_info_t *frame_info)
{
    uint16_t tlv_count = 0U;

    if (!frame || !frame_info) {
        return -1;
    }

    memset(frame_info, 0, sizeof(*frame_info));
    frame_info->app_name = IM_FACE_JPEGINFO_APP_NAME;
    frame_info->timestamp_us = frame->timestamp;
    frame_info->frame_id = frame->frame_id;
    frame_info->image_width = (uint16_t)frame->width;
    frame_info->image_height = (uint16_t)frame->height;

    /* Write only the common frame header when the current stream has no diagnostics. */
    if ((frame_type == IM_FACE_JPEGINFO_FRAME_TYPE_RGB && rgb == NULL) ||
        (frame_type == IM_FACE_JPEGINFO_FRAME_TYPE_IR && ir == NULL)) {
        return 0;
    }

    memset(g_face_jpeginfo.tlvs, 0, sizeof(g_face_jpeginfo.tlvs));
    memset(g_face_jpeginfo.box_text, 0, sizeof(g_face_jpeginfo.box_text));
    memset(g_face_jpeginfo.diag_text, 0, sizeof(g_face_jpeginfo.diag_text));

    if (frame_type == IM_FACE_JPEGINFO_FRAME_TYPE_RGB) {
        im_jpeg_info_box_color_t box_color = IM_JPEG_INFO_BOX_COLOR_YELLOW;
        if (rgb->box_valid && tlv_count < IM_FACE_JPEGINFO_MAX_TLVS) {
            /* Use green for a recognized box (non-zero feature_id) and yellow otherwise. */
            if (rgb->feature_id != 0) {
                box_color = IM_JPEG_INFO_BOX_COLOR_GREEN;
            }
            if (im_face_jpeginfo_fill_box_tlv(&g_face_jpeginfo.tlvs[tlv_count],
                                              rgb->box_x, rgb->box_y, rgb->box_w, rgb->box_h,
                                              rgb->track_id, 1U, NULL, box_color,
                                              g_face_jpeginfo.box_text[0]) == 0) {
                tlv_count++;
            }
        }
        if (rgb->head_box_valid && tlv_count < IM_FACE_JPEGINFO_MAX_TLVS) {
            if (im_face_jpeginfo_fill_box_tlv(&g_face_jpeginfo.tlvs[tlv_count],
                                              rgb->head_box_x, rgb->head_box_y,
                                              rgb->head_box_w, rgb->head_box_h,
                                              rgb->head_track_id, 2U, "box_type=head",
                                              IM_JPEG_INFO_BOX_COLOR_CYAN,
                                              g_face_jpeginfo.box_text[1]) == 0) {
                tlv_count++;
            }
        }
    } else {
        if (ir->box_valid && tlv_count < IM_FACE_JPEGINFO_MAX_TLVS) {
            if (im_face_jpeginfo_fill_box_tlv(&g_face_jpeginfo.tlvs[tlv_count],
                                              ir->box_x, ir->box_y, ir->box_w, ir->box_h,
                                              ir->track_id, 1U, NULL,
                                              IM_JPEG_INFO_BOX_COLOR_YELLOW,
                                              g_face_jpeginfo.box_text[0]) == 0) {
                tlv_count++;
            }
        }
        if (ir->head_box_valid && tlv_count < IM_FACE_JPEGINFO_MAX_TLVS) {
            if (im_face_jpeginfo_fill_box_tlv(&g_face_jpeginfo.tlvs[tlv_count],
                                              ir->head_box_x, ir->head_box_y,
                                              ir->head_box_w, ir->head_box_h,
                                              ir->head_track_id, 2U, "box_type=head",
                                              IM_JPEG_INFO_BOX_COLOR_CYAN,
                                              g_face_jpeginfo.box_text[1]) == 0) {
                tlv_count++;
            }
        }
    }

    if (im_face_jpeginfo_add_extra_text_tlv(frame_type, rgb, ir, &tlv_count) < 0) {
        return -1;
    }

    frame_info->tlvs = g_face_jpeginfo.tlvs;
    frame_info->tlv_count = tlv_count;
    return 0;
}

/* Read the local calendar used by picture directory names, independently of frame timestamps. */
static int im_face_jpeginfo_get_datetime(im_pic_store_datetime_t *datetime)
{
    struct tm local_tm;
    error_code_t ret;

    ret = im_time_get_local_tm(&local_tm);
    if (ret != IM_OK) {
        IM_LOGE("face capture calendar time unavailable ret=%d", (int)ret);
        return -1;
    }

    datetime->date = (uint32_t)(local_tm.tm_year + 1900) * 10000U +
                     (uint32_t)(local_tm.tm_mon + 1) * 100U + (uint32_t)local_tm.tm_mday;
    datetime->hour = (uint8_t)local_tm.tm_hour;
    return 0;
}

/* Synchronously save the raw NV12 data according to the current configuration. */
static int im_face_jpeginfo_store_nv12(const im_vf_image_t *frame,
                                       const im_pic_store_datetime_t *datetime)
{
    im_pic_store_task_t task;
    uint32_t data_size;

    if (!frame || !frame->vaddr[0] || frame->width == 0U || frame->height == 0U) {
        return -1;
    }

    data_size = frame->data_size;
    if (data_size == 0U) {
        data_size = frame->width * frame->height * 3U / 2U;
    }

    memset(&task, 0, sizeof(task));
    task.base_path = im_face_jpeginfo_store_path(g_face_jpeginfo.config.save_path);
    task.head.type = IM_PIC_STORE_TYPE_NV12;
    task.head.timestamp_us = frame->timestamp;
    task.head.frame_id = frame->frame_id;
    task.datetime = *datetime;
    task.data = frame->vaddr[0];
    task.size = data_size;

    return im_pic_store_save_sync(&task);
}

/**
 * Encode the current frame as JPEG and write IMJI data into APP15.
 *
 * JPEG encoding uses a fixed module buffer, which must not be reused concurrently
 * before saving is complete.
 */
static int im_face_jpeginfo_store_jpeg(const im_vf_image_t *frame,
                                       im_face_jpeginfo_frame_type_t frame_type,
                                       const face_rec_debug_info_t *rgb,
                                       const face_liveness_debug_info_t *ir,
                                       const im_pic_store_datetime_t *datetime)
{
    im_jpeg_info_t frame_info;
    im_vf_jpege_encode_cfg_t encode_cfg;
    im_vf_jpege_output_t encode_result;
    im_pic_store_task_t task;
    size_t info_size;
    size_t final_size;

    if (!frame || !frame->vaddr[0] || frame->width == 0U || frame->height == 0U) {
        return -1;
    }

    if (im_face_jpeginfo_prepare_info(frame, frame_type, rgb, ir, &frame_info) < 0) {
        return -1;
    }

    info_size = im_jpeg_info_get_app15_size(&frame_info);
    if (info_size == 0U || info_size >= g_face_jpeginfo.jpeg_buf_size) {
        return -1;
    }

    memset(&encode_cfg, 0, sizeof(encode_cfg));
    encode_cfg.qp = 30U;
    memset(&encode_result, 0, sizeof(encode_result));
    encode_result.data = g_face_jpeginfo.jpeg_buf;
    encode_result.capacity = g_face_jpeginfo.jpeg_buf_size - (uint32_t)info_size;
    if (im_vf_jpege_encode_frame(frame, &encode_cfg, &encode_result) < 0) {
        return -1;
    }
    if (im_jpeg_info_append_to_jpeg(encode_result.data,
                                    encode_result.size,
                                    &frame_info,
                                    encode_result.data,
                                    g_face_jpeginfo.jpeg_buf_size,
                                    &final_size) < 0) {
        return -1;
    }

    memset(&task, 0, sizeof(task));
    task.base_path = im_face_jpeginfo_store_path(g_face_jpeginfo.config.save_path);
    task.head.type = IM_PIC_STORE_TYPE_JPEG;
    task.head.timestamp_us = frame->timestamp;
    task.head.frame_id = frame->frame_id;
    task.datetime = *datetime;
    task.data = encode_result.data;
    task.size = (uint32_t)final_size;

    if (im_pic_store_save_sync(&task) < 0) {
        return -1;
    }

    return 0;
}

/**
 * Initialize the face capture service.
 *
 * Initialize JPEG encoding, image storage, and the HMI service. Restore capture
 * parameters from persistent configuration; when absent, default to JPEG on SD
 * without automatically starting saving. Directory counters are loaded when
 * saving starts, after the calendar clock has been set.
 *
 * @return 0 on success; a negative value indicates initialization failure.
 */
int im_face_jpeginfo_init(void)
{
    im_face_jpeginfo_config_t *cfg;

    if (g_face_jpeginfo.inited) {
        return 0;
    }

    memset(&g_face_jpeginfo, 0, sizeof(g_face_jpeginfo));
    cfg = im_face_jpeginfo_cfg_get();
    if (cfg != NULL) {
        g_face_jpeginfo.config = *cfg;
    } else {
        g_face_jpeginfo.config.save_path = IM_FACE_JPEGINFO_SAVE_PATH_SD;
        g_face_jpeginfo.config.pic_type = IM_FACE_JPEGINFO_PIC_TYPE_JPEG;
        g_face_jpeginfo.config.pic_count = IM_FACE_JPEGINFO_PIC_COUNT_DEFAULT;
    }

    if (im_vf_jpege_init() < 0) {
        memset(&g_face_jpeginfo, 0, sizeof(g_face_jpeginfo));
        return -1;
    }
    g_face_jpeginfo.jpeg_initialized = true;
    g_face_jpeginfo.jpeg_buf_size = IM_FACE_JPEGINFO_JPEG_BUF_SIZE;
    g_face_jpeginfo.jpeg_buf = memalign(IM_VF_JPEGE_DMA_ALIGN,
                                         g_face_jpeginfo.jpeg_buf_size);
    if (g_face_jpeginfo.jpeg_buf == NULL) {
        im_vf_jpege_deinit();
        memset(&g_face_jpeginfo, 0, sizeof(g_face_jpeginfo));
        return -1;
    }
    if (im_pic_store_init() < 0) {
        free(g_face_jpeginfo.jpeg_buf);
        im_vf_jpege_deinit();
        memset(&g_face_jpeginfo, 0, sizeof(g_face_jpeginfo));
        return -1;
    }

    /* Service-side HMI registration of this module (UI -> service):
     * config update / switch save / query / delete */
    if (im_face_jpeginfo_hmi_register() < 0) {
        im_pic_store_uninit();
        free(g_face_jpeginfo.jpeg_buf);
        im_vf_jpege_deinit();
        memset(&g_face_jpeginfo, 0, sizeof(g_face_jpeginfo));
        return -1;
    }

    g_face_jpeginfo.inited = true;
    return 0;
}

/**
 * Shut down the face capture service.
 *
 * Stop saving and wait for asynchronous writes to finish before releasing
 * pic_store and JPEG encoder resources.
 */
void im_face_jpeginfo_uninit(void)
{
    if (!g_face_jpeginfo.inited) {
        return;
    }

    g_face_jpeginfo.is_saving = false;
    im_pic_store_flush(2000U);
    im_pic_store_uninit();
    free(g_face_jpeginfo.jpeg_buf);
    if (g_face_jpeginfo.jpeg_initialized) {
        im_vf_jpege_deinit();
    }
    memset(&g_face_jpeginfo, 0, sizeof(g_face_jpeginfo));
}

/**
 * Update the capture configuration.
 *
 * Flush the current write queue before changing the save path or format. Rebuild
 * counters when saving is active; idle configuration needs no calendar date.
 *
 * @param config New save path, image type, and target count.
 * @return 0 on success; a negative value indicates invalid parameters or an unavailable storage directory.
 */
int im_face_jpeginfo_set_config(const im_face_jpeginfo_config_t *config)
{
    const char *base_path;
    im_pic_store_datetime_t datetime;

    if (!g_face_jpeginfo.inited || !config ||
        !im_face_jpeginfo_store_path(config->save_path) ||
        !im_face_jpeginfo_pic_type_valid(config->pic_type)) {
        return -1;
    }

    base_path = im_face_jpeginfo_store_path(config->save_path);
    if (im_pic_store_flush(2000U) < 0) {
        return -1;
    }
    if (g_face_jpeginfo.is_saving) {
        if (im_face_jpeginfo_get_datetime(&datetime) < 0) {
            return -1;
        }
        if (im_pic_store_rebuild_count(base_path, &datetime) < 0) {
            return -1;
        }
    }

    g_face_jpeginfo.config = *config;
    g_face_jpeginfo.saved_count = 0U;
    return 0;
}

/**
 * Set the capture switch.
 *
 * Read the current calendar date and rebuild counters before starting to save;
 * an unset clock or unavailable directory leaves saving stopped.
 *
 * @param is_saving Non-zero starts saving; zero stops saving.
 * @return 0 on success; negative when not initialized, the clock is unset, or the directory is unavailable.
 */
int im_face_jpeginfo_set_saving(int is_saving)
{
    const char *base_path;
    im_pic_store_datetime_t datetime;

    if (!g_face_jpeginfo.inited) {
        return -1;
    }

    if (!is_saving) {
        g_face_jpeginfo.is_saving = false;
        return 0;
    }

    base_path = im_face_jpeginfo_store_path(g_face_jpeginfo.config.save_path);
    if (im_face_jpeginfo_get_datetime(&datetime) < 0) {
        return -1;
    }
    if (im_pic_store_rebuild_count(base_path, &datetime) < 0) {
        return -1;
    }

    g_face_jpeginfo.saved_count = 0U;
    g_face_jpeginfo.is_saving = true;
    return 0;
}

/**
 * Get the current capture switch state.
 *
 * @return 1 when saving; 0 when not saving or when the module is not initialized.
 */
int im_face_jpeginfo_is_saving(void)
{
    return (g_face_jpeginfo.inited && g_face_jpeginfo.is_saving) ? 1 : 0;
}

/**
 * Save one frame according to the current configuration.
 *
 * Count the input frame once when either NV12 or JPEG saving succeeds. On failure,
 * clear is_saving and notify the UI to prevent continued background saving.
 */
static int im_face_jpeginfo_store_pic(im_face_jpeginfo_frame_type_t frame_type,
                                      const im_vf_image_t *frame,
                                      const face_rec_debug_info_t *rgb,
                                      const face_liveness_debug_info_t *ir)
{
    bool failed = false;
    bool saved = false;
    int jpeg_ret;
    im_pic_store_datetime_t datetime;

    if (!g_face_jpeginfo.inited || !g_face_jpeginfo.is_saving || !frame) {
        return 0;
    }

    if (!im_face_jpeginfo_frame_type_valid(frame_type)) {
        return -1;
    }

    if (g_face_jpeginfo.config.pic_count > 0U &&
        g_face_jpeginfo.saved_count >= g_face_jpeginfo.config.pic_count) {
        g_face_jpeginfo.is_saving = false;
        return 0;
    }

    /* The raw image and JPEG of one input frame share a calendar directory at an hour boundary. */
    if (im_face_jpeginfo_get_datetime(&datetime) < 0) {
        im_face_jpeginfo_stop_for_store_failure();
        return -1;
    }

    if (g_face_jpeginfo.config.pic_type == IM_FACE_JPEGINFO_PIC_TYPE_NV12 ||
        g_face_jpeginfo.config.pic_type == IM_FACE_JPEGINFO_PIC_TYPE_BOTH) {
        if (im_face_jpeginfo_store_nv12(frame, &datetime) == 0) {
            saved = true;
        } else {
            failed = true;
        }
    }

    if (g_face_jpeginfo.config.pic_type == IM_FACE_JPEGINFO_PIC_TYPE_JPEG ||
        g_face_jpeginfo.config.pic_type == IM_FACE_JPEGINFO_PIC_TYPE_BOTH) {
        jpeg_ret = im_face_jpeginfo_store_jpeg(frame, frame_type, rgb, ir, &datetime);
        if (jpeg_ret == 0) {
            saved = true;
        } else if (jpeg_ret < 0) {
            failed = true;
        }
    }

    if (failed) {
        im_face_jpeginfo_stop_for_store_failure();
        return -1;
    }

    if (saved) {
        ++g_face_jpeginfo.saved_count;
        if (g_face_jpeginfo.config.pic_count > 0U &&
            g_face_jpeginfo.saved_count >= g_face_jpeginfo.config.pic_count) {
            im_face_jpeginfo_finish();
        }
    }

    return 0;
}

/**
 * Process one RGB capture frame.
 *
 * An RGB capture carries RGB recognition information and IR liveness information,
 * allowing one recognition snapshot to reconstruct the complete recognition event
 * (identity and liveness result).
 *
 * @param frame Current RGB input frame; preserve the actual pixel format in its header.
 * @return 0 on success or when saving is disabled; a negative value indicates a save failure.
 */
int im_face_jpeginfo_process_rgb(const im_vf_image_t *frame)
{
    return im_face_jpeginfo_store_pic(IM_FACE_JPEGINFO_FRAME_TYPE_RGB, frame,
                                      im_face_rec_get_debug_info(),
                                      im_face_ir_get_debug_info());
}

/**
 * Process one IR capture frame.
 *
 * An IR capture carries only IR liveness information.
 *
 * @param frame Current IR input frame; preserve the actual pixel format in its header.
 * @return 0 on success or when saving is disabled; a negative value indicates a save failure.
 */
int im_face_jpeginfo_process_ir(const im_vf_image_t *frame)
{
    return im_face_jpeginfo_store_pic(IM_FACE_JPEGINFO_FRAME_TYPE_IR, frame,
                                      NULL, im_face_ir_get_debug_info());
}

/**
 * Search face capture files.
 *
 * Stop saving and flush the JPEG queue before searching so the result is not affected
 * by files that are still being written.
 *
 * @param filter Search conditions.
 * @param result Search statistics.
 * @return 0 on success; a negative value indicates a search failure.
 */
int im_face_jpeginfo_search(const im_pic_store_filter_t *filter,
                            im_pic_store_result_t *result)
{
    if (!g_face_jpeginfo.inited || !filter || !filter->base_path || !result) {
        return -1;
    }

    g_face_jpeginfo.is_saving = false;
    if (im_pic_store_flush(2000U) < 0) {
        return -1;
    }

    return im_pic_store_search(filter, result);
}

/**
 * Delete face capture files.
 *
 * Stop saving and flush the JPEG queue before deletion to prevent background writes
 * from continuing during deletion.
 *
 * @param filter Delete conditions.
 * @param result Delete statistics.
 * @return 0 on success; a negative value indicates a delete failure.
 */
int im_face_jpeginfo_delete(const im_pic_store_filter_t *filter,
                            im_pic_store_result_t *result)
{
    if (!g_face_jpeginfo.inited || !filter || !filter->base_path || !result) {
        return -1;
    }

    g_face_jpeginfo.is_saving = false;
    if (im_pic_store_flush(2000U) < 0) {
        return -1;
    }

    return im_pic_store_delete(filter, result);
}
