#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <stdio.h>
#include "im_log.h"
#include "dfs_device.h"
#include "dfs_fs.h"
#include "im_vf_jpege.h"
#include "im_vf_frame.h"
#include "im_jpeg_info_proto.h"
#include "im_pic_store.h"
#include "smart_track_app.h"
#include "smart_track_cfg.h"
#include "smart_track_snap.h"
#include "ui_language_smart_track.h"
#include "hmi_service.h"
#include "time_statistics.h"

#ifdef CONFIG_TIME_SERVICE
#include <time.h>
#include "im_time_service.h"
#endif

#define JZ_SMART_TRACK_SNAP_JPEG_BUF_SIZE    (64U * 1024U)
#define JZ_SMART_TRACK_SNAP_MAX_BOXES        JZ_SMART_TRACK_DET_MAX_NUM
#define JZ_SMART_TRACK_SNAP_MAX_TLVS         (JZ_SMART_TRACK_SNAP_MAX_BOXES + 1U)
#define JZ_SMART_TRACK_SNAP_FRAME_TEXT_LEN   192U
#define JZ_SMART_TRACK_SNAP_FLASH_STORE_PATH "/data/im_pic_store/smart_track"
/* microSD card is mounted by DFS on MSC1 partition 0. */
#define JZ_SMART_TRACK_SNAP_SD_MOUNT_POINT   "/mscblk1p0"
#define JZ_SMART_TRACK_SNAP_SD_STORE_PATH    JZ_SMART_TRACK_SNAP_SD_MOUNT_POINT "/im_pic_store/smart_track"
#define JZ_SMART_TRACK_JPEG_APP_NAME         "smart_track"
typedef struct {
    uint8_t valid;
    uint16_t box_color;
    im_jpeg_info_rect_t rect;
    char text[128];
} jz_smart_track_snap_box_slot_t;

typedef struct {
    uint16_t box_count;
    jz_smart_track_snap_box_slot_t boxes[JZ_SMART_TRACK_SNAP_MAX_BOXES];
    uint32_t headperson_count;
    int32_t motor_track_id;
} jz_smart_track_snap_info_t;

typedef struct {
    uint8_t inited;
    uint8_t save_flag;
    uint8_t save_path;
    uint8_t pic_type;
    uint16_t pic_count;
    uint16_t saved_count;
    bool jpeg_initialized;
    uint8_t *jpeg_buf;
    uint32_t jpeg_buf_size;
    char frame_text[JZ_SMART_TRACK_SNAP_FRAME_TEXT_LEN];
    im_jpeg_info_tlv_item_t tlvs[JZ_SMART_TRACK_SNAP_MAX_TLVS];
} jz_smart_track_snap_ctx_t;

static jz_smart_track_snap_ctx_t g_smart_track_snap_ctx;
/* Fixed slot used while the clock carries no date, so capture still works offline. */
static const im_pic_store_datetime_t g_smart_track_snap_fallback_datetime = {
    .date = JZ_SMART_TRACK_SNAP_STORE_DATE,
    .hour = JZ_SMART_TRACK_SNAP_STORE_HOUR,
};

/**
 * @brief Calendar hour used for one capture session.
 *
 * Count rebuild and the stores of the same session must use the same value, or
 * the counter and the directory disagree. Falls back to the fixed slot before
 * the first NTP sync.
 */
static void jz_smart_track_snap_get_datetime(im_pic_store_datetime_t *out)
{
#ifdef CONFIG_TIME_SERVICE
    struct tm local_tm;

    if (im_time_get_local_tm(&local_tm) == IM_OK) {
        out->date = (uint32_t)(local_tm.tm_year + 1900) * 10000U +
                    (uint32_t)(local_tm.tm_mon + 1) * 100U +
                    (uint32_t)local_tm.tm_mday;
        out->hour = (uint8_t)local_tm.tm_hour;
        return;
    }
#endif
    *out = g_smart_track_snap_fallback_datetime;
}

static int jz_smart_track_send_msg_to_ui(jz_smart_track_cmd_t cmd,
                                         const jz_smart_track_message_t *payload)
{
    im_hmi_msg_t rsp;
    jz_smart_track_message_t smart_track_result_payload = {0};

    if (payload != NULL) {
        smart_track_result_payload = *payload;
    }

    memset(&rsp, 0, sizeof(rsp));
    rsp.msg_type = IM_HMI_TYPE_MULTI_OBJ;
    rsp.cmd = cmd;
    rsp.data = &smart_track_result_payload;
    rsp.len = sizeof(smart_track_result_payload);

    if (!im_send_message_to_ui(rsp)) {
        return -1;
    }

    return 0;
}

static int jz_smart_track_snap_valid_pic_type(uint8_t pic_type)
{
    return (pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_JPEG ||
            pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_NV12 ||
            pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_BOTH);
}

static const char *jz_smart_track_snap_store_base_path(uint8_t save_path)
{
    switch (save_path) {
    case JZ_SMART_TRACK_CFG_SAVE_PATH_FLASH:
        return JZ_SMART_TRACK_SNAP_FLASH_STORE_PATH;
    case JZ_SMART_TRACK_CFG_SAVE_PATH_SD:
        return JZ_SMART_TRACK_SNAP_SD_STORE_PATH;
    default:
        return NULL;
    }
}

static int jz_smart_track_snap_update_cfg(uint8_t save_path, uint8_t pic_type, uint16_t pic_count)
{
    const char *base_path = jz_smart_track_snap_store_base_path(save_path);
    im_pic_store_datetime_t datetime;

    if (!base_path || !jz_smart_track_snap_valid_pic_type(pic_type)) {
        IM_LOGE("invalid snap cfg: path=%d type=%d count=%d\n",
                save_path, pic_type, pic_count);
        return -1;
    }

    jz_smart_track_snap_get_datetime(&datetime);
    if (im_pic_store_rebuild_count(base_path, &datetime) < 0) {
        IM_LOGE("rebuild pic store count failed, path:%d\n", save_path);
        return -1;
    }

    g_smart_track_snap_ctx.save_path = save_path;
    g_smart_track_snap_ctx.pic_type = pic_type;
    g_smart_track_snap_ctx.pic_count = pic_count;
    g_smart_track_snap_ctx.saved_count = 0;

    return 0;
}

static int jz_smart_track_snap_set_save_flag(int save_flag)
{
    const char *base_path;
    im_pic_store_datetime_t datetime;

    g_smart_track_snap_ctx.save_flag = 0;
    if (!save_flag) {
        return 0;
    }

    g_smart_track_snap_ctx.saved_count = 0;
    if (g_smart_track_snap_ctx.save_path == JZ_SMART_TRACK_CFG_SAVE_PATH_SD) {
        device_t sd_device = device_find("mscblk1p0");
        char mounted_path[sizeof(JZ_SMART_TRACK_SNAP_SD_MOUNT_POINT)];

        /* An existing directory or an empty picture count does not prove an SD mount. */
        if (sd_device == NULL ||
            dfs_filesystem_mounted_path_copy(sd_device, mounted_path, sizeof(mounted_path)) != IM_OK ||
            strcmp(mounted_path, JZ_SMART_TRACK_SNAP_SD_MOUNT_POINT) != 0) {
            IM_LOGE("start snap failed: SD card is not mounted at %s\n",
                    JZ_SMART_TRACK_SNAP_SD_MOUNT_POINT);
            return -1;
        }
    }

    base_path = jz_smart_track_snap_store_base_path(g_smart_track_snap_ctx.save_path);
    jz_smart_track_snap_get_datetime(&datetime);
    if (!base_path || im_pic_store_rebuild_count(base_path, &datetime) < 0) {
        IM_LOGE("start snap failed, rebuild pic count failed\n");
        return -1;
    }

    g_smart_track_snap_ctx.save_flag = 1;
    return 0;
}

static void jz_smart_track_snap_send_result(const im_hmi_msg_t *hmi_msg,
                                            int status,
                                            const im_pic_store_result_t *result,
                                            int is_delete)
{
    jz_smart_track_message_t ui_smart_track_msg;
    const jz_smart_track_message_t *smart_track_msg;

    memset(&ui_smart_track_msg, 0, sizeof(ui_smart_track_msg));
    ui_smart_track_msg.status = status;
    ui_smart_track_msg.is_delete = is_delete;

    if (hmi_msg != NULL && hmi_msg->data != NULL && hmi_msg->len >= sizeof(jz_smart_track_message_t)) {
        smart_track_msg = (const jz_smart_track_message_t *)hmi_msg->data;
        ui_smart_track_msg.search_pic_type = smart_track_msg->search_pic_type;
        ui_smart_track_msg.start_date = smart_track_msg->start_date;
        ui_smart_track_msg.end_date = smart_track_msg->end_date;
        ui_smart_track_msg.start_hour = smart_track_msg->start_hour;
        ui_smart_track_msg.end_hour = smart_track_msg->end_hour;
    }
    if (result != NULL) {
        ui_smart_track_msg.total_count = result->total_count;
        ui_smart_track_msg.jpeg_count = result->jpeg_count;
        ui_smart_track_msg.nv12_count = result->nv12_count;
        ui_smart_track_msg.delete_count = result->delete_count;
        ui_smart_track_msg.fail_count = result->fail_count;
    }

    if (jz_smart_track_send_msg_to_ui(JZ_SMART_TRACK_CMD_PIC_OP_RESULT, &ui_smart_track_msg) < 0) {
        IM_LOGE("send smart track pic op result failed\n");
    }
}

static void jz_smart_track_snap_finish(void)
{
    jz_smart_track_message_t payload;

    g_smart_track_snap_ctx.save_flag = 0;

    memset(&payload, 0, sizeof(payload));
    payload.save_flag = 0;
    payload.status = 0;
    payload.total_count = g_smart_track_snap_ctx.saved_count;

    if (jz_smart_track_send_msg_to_ui(JZ_SMART_TRACK_CMD_SNAP_DONE, &payload) < 0) {
        IM_LOGE("send smart track snap done failed\n");
    }
}

static void jz_smart_track_snap_handle_pic_op(const im_hmi_msg_t *hmi_msg, int do_delete)
{
    const jz_smart_track_message_t *smart_track_msg;
    im_pic_store_filter_t store_filter;
    im_pic_store_result_t store_result;
    int ret;

    memset(&store_filter, 0, sizeof(store_filter));
    memset(&store_result, 0, sizeof(store_result));

    if (hmi_msg == NULL || hmi_msg->data == NULL || hmi_msg->len < sizeof(jz_smart_track_message_t)) {
        IM_LOGE("smart track pic op payload is invalid\n");
        jz_smart_track_snap_send_result(hmi_msg, -1, &store_result, do_delete);
        return;
    }
    smart_track_msg = (const jz_smart_track_message_t *)hmi_msg->data;

    jz_smart_track_snap_set_save_flag(0);
    if (im_pic_store_flush(2000) < 0) {
        IM_LOGE("flush pic store failed\n");
        jz_smart_track_snap_send_result(hmi_msg, -1, &store_result, do_delete);
        return;
    }

    store_filter.base_path = jz_smart_track_snap_store_base_path(g_smart_track_snap_ctx.save_path);
    store_filter.pic_type = smart_track_msg->search_pic_type;
    store_filter.start_date = smart_track_msg->start_date;
    store_filter.end_date = smart_track_msg->end_date;
    store_filter.start_hour = smart_track_msg->start_hour;
    store_filter.end_hour = smart_track_msg->end_hour;

    if (store_filter.base_path == NULL) {
        IM_LOGE("smart track pic store path is invalid\n");
        jz_smart_track_snap_send_result(hmi_msg, -1, &store_result, do_delete);
        return;
    }

    if (do_delete) {
        ret = im_pic_store_delete(&store_filter, &store_result);
    } else {
        ret = im_pic_store_search(&store_filter, &store_result);
    }

    jz_smart_track_snap_send_result(hmi_msg, ret, &store_result, do_delete);
}

static void jz_smart_track_snap_search_pic(const im_hmi_msg_t *hmi_msg)
{
    jz_smart_track_snap_handle_pic_op(hmi_msg, 0);
}

static void jz_smart_track_snap_delete_pic(const im_hmi_msg_t *hmi_msg)
{
    jz_smart_track_snap_handle_pic_op(hmi_msg, 1);
}

static void jz_smart_track_snap_hmi_handler(const im_hmi_msg_t *hmi_msg)
{
    const jz_smart_track_message_t *payload;

    if (!hmi_msg) {
        IM_LOGE("param is invalid!\n");
        return;
    }

    /* Detection can be stopped (snap_uninit) while the HMI registry keeps this
     * handler; drop late messages instead of touching released jpeg/store state. */
    if (!g_smart_track_snap_ctx.inited) {
        IM_LOGW("snap service is not running, drop cmd:%u\n",
                (unsigned)hmi_msg->cmd);
        return;
    }

    if (hmi_msg->data != NULL && hmi_msg->len >= sizeof(jz_smart_track_message_t)) {
        payload = (const jz_smart_track_message_t *)hmi_msg->data;
    } else {
        payload = NULL;
    }

    switch (hmi_msg->cmd) {
    case JZ_SMART_TRACK_CMD_UPDATE_PIC_CFG:
        if (payload == NULL) {
            IM_LOGE("update cfg payload is invalid\n");
            break;
        }
        if (jz_smart_track_snap_update_cfg(payload->save_path,
                                         payload->pic_type,
                                         payload->pic_count) < 0) {
            IM_LOGE("update smart track snap config failed\n");
        }
        break;
    case JZ_SMART_TRACK_CMD_SET_SNAP_SAVE_FLAG: {
        jz_smart_track_message_t result = {0};

        if (payload == NULL) {
            IM_LOGE("save flag payload is invalid\n");
            result.status = -1;
        } else {
            result.status = jz_smart_track_snap_set_save_flag(payload->save_flag);
        }
        result.save_flag = g_smart_track_snap_ctx.save_flag;
        if (jz_smart_track_send_msg_to_ui(JZ_SMART_TRACK_CMD_SNAP_SAVE_RESULT, &result) < 0) {
            IM_LOGE("send smart track snap save result failed\n");
        }
        break;
    }
    case JZ_SMART_TRACK_CMD_SEARCH_PIC:
        jz_smart_track_snap_search_pic(hmi_msg);
        break;
    case JZ_SMART_TRACK_CMD_DELETE_PIC:
        jz_smart_track_snap_delete_pic(hmi_msg);
        break;
    default:
        IM_LOGW("unsupported smart track msg type:%u\n", (unsigned)hmi_msg->cmd);
        break;
    }
}

static int jz_smart_track_snap_hmi_register(void)
{
    return im_hmi_register_service_handler(IM_HMI_TYPE_MULTI_OBJ, jz_smart_track_snap_hmi_handler, "smart_track_snap");
}

static int jz_smart_track_snap_convert_rect(const IVSRect *src,
                                            uint16_t frame_w,
                                            uint16_t frame_h,
                                            im_jpeg_info_rect_t *dst)
{
    int x0, y0, x1, y1;
    int width, height;

    if (!src || !dst || frame_w == 0 || frame_h == 0) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    x0 = src->ul.x;
    y0 = src->ul.y;
    x1 = src->br.x;
    y1 = src->br.y;

    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    if (x1 >= frame_w) {
        x1 = frame_w - 1;
    }
    if (y1 >= frame_h) {
        y1 = frame_h - 1;
    }

    width = x1 - x0 + 1;
    height = y1 - y0 + 1;
    if (width <= 0 || height <= 0) {
        return -1;
    }

    dst->x = (int16_t)x0;
    dst->y = (int16_t)y0;
    dst->w = (int16_t)width;
    dst->h = (int16_t)height;

    return 0;
}

static int jz_smart_track_snap_add_box_tlv(im_jpeg_info_tlv_item_t *item, uint16_t box_id,
                                           const jz_smart_track_snap_box_slot_t *slot)
{
    if (!item || !slot || !slot->valid) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    memset(item, 0, sizeof(*item));
    item->item_type = IM_JPEG_INFO_ITEM_BOX;
    item->data.box.box_id = box_id;
    item->data.box.box_color = slot->box_color;
    item->data.box.bbox = slot->rect;
    item->data.box.text = slot->text;
    item->data.box.text_len = (uint16_t)strnlen(slot->text, sizeof(slot->text));

    return 0;
}

static void jz_smart_track_snap_info_reset(jz_smart_track_snap_info_t *smart_track_info)
{
    if (!smart_track_info) {
        IM_LOGE("param is invalid!\n");
        return;
    }

    memset(smart_track_info, 0, sizeof(*smart_track_info));
    smart_track_info->motor_track_id = -1;
}

static jz_smart_track_snap_box_slot_t *jz_smart_track_snap_info_add_box(jz_smart_track_snap_info_t *smart_track_info,
                                                                        uint16_t box_color,
                                                                        const IVSRect *rect,
                                                                        const im_vf_image_t *frame)
{
    jz_smart_track_snap_box_slot_t *slot;

    if (!smart_track_info || !rect || !frame ||
        smart_track_info->box_count >= JZ_SMART_TRACK_SNAP_MAX_BOXES) {
        IM_LOGE("param is invalid!\n");
        return NULL;
    }

    slot = &smart_track_info->boxes[smart_track_info->box_count];
    memset(slot, 0, sizeof(*slot));
    if (jz_smart_track_snap_convert_rect(rect,(uint16_t)frame->width,
                                         (uint16_t)frame->height, &slot->rect) < 0) {
        return NULL;
    }

    slot->valid = 1;
    slot->box_color = box_color;
    smart_track_info->box_count++;
    return slot;
}

static int jz_smart_track_snap_add_box_tlvs(const jz_smart_track_snap_info_t *smart_track_info,
                                            uint16_t *tlv_count)
{
    uint16_t count;

    if (!smart_track_info || !tlv_count) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    count = *tlv_count;

    for (uint16_t i = 0; i < smart_track_info->box_count; ++i) {
        if (count >= JZ_SMART_TRACK_SNAP_MAX_TLVS - 1U) {
            IM_LOGE("tlv count(%d) is reach the limit(%d)\n", count, JZ_SMART_TRACK_SNAP_MAX_TLVS);
            break;
        }
        if (jz_smart_track_snap_add_box_tlv(&g_smart_track_snap_ctx.tlvs[count],
                                            (uint16_t)(count + 1U),
                                            &smart_track_info->boxes[i]) < 0) {
            IM_LOGE("add box tlv error\n");
            return -1;
        }
        count++;
    }

    *tlv_count = count;

    return 0;
}

static int jz_smart_track_snap_add_text_tlv(const jz_smart_track_snap_info_t *smart_track_info, uint16_t *tlv_count)
{
    int frame_text_len;
    uint16_t count;

    if (!smart_track_info || !tlv_count) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    count = *tlv_count;
    if (count >= JZ_SMART_TRACK_SNAP_MAX_TLVS) {
        IM_LOGE("tlv count(%d) is reach the limit(%d)\n", count, JZ_SMART_TRACK_SNAP_MAX_TLVS);
        return -1;
    }

    frame_text_len = snprintf(g_smart_track_snap_ctx.frame_text,
                              sizeof(g_smart_track_snap_ctx.frame_text),
                              "label=%s;headperson_count=%lu;motor_track_id=%ld",
                              UI_SMART_TRACK_JPEG_TEXT_LABEL,
                              (unsigned long)smart_track_info->headperson_count,
                              (long)smart_track_info->motor_track_id);
    if (frame_text_len < 0 || (size_t)frame_text_len >= sizeof(g_smart_track_snap_ctx.frame_text)) {
        return -1;
    }

    memset(&g_smart_track_snap_ctx.tlvs[count], 0, sizeof(g_smart_track_snap_ctx.tlvs[count]));
    g_smart_track_snap_ctx.tlvs[count].item_type = IM_JPEG_INFO_ITEM_TEXT;
    g_smart_track_snap_ctx.tlvs[count].data.text.text = g_smart_track_snap_ctx.frame_text;
    g_smart_track_snap_ctx.tlvs[count].data.text.text_len = (uint16_t)frame_text_len;
    count++;

    *tlv_count = count;
    return 0;
}

static int jz_smart_track_snap_build_head_info(const im_vf_image_t *frame, uint16_t tlv_count, im_jpeg_info_t *jpeg_info)
{
    if (!frame || !jpeg_info) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    memset(jpeg_info, 0, sizeof(*jpeg_info));
    jpeg_info->app_name = JZ_SMART_TRACK_JPEG_APP_NAME;
    jpeg_info->timestamp_us = frame->timestamp;
    jpeg_info->frame_id = frame->frame_id;
    jpeg_info->image_width = (uint16_t)frame->width;
    jpeg_info->image_height = (uint16_t)frame->height;
    jpeg_info->tlvs = g_smart_track_snap_ctx.tlvs;
    jpeg_info->tlv_count = tlv_count;

    return 0;
}

static int jz_smart_track_snap_cap_jpeg(const im_vf_image_t *frame, const im_jpeg_info_t *jpeg_info,
                                        im_vf_jpege_output_t *cap_result)
{
    im_vf_jpege_encode_cfg_t encode_cfg;
    size_t info_size;
    size_t final_size;

    if (!frame || !jpeg_info || !cap_result || !frame->vaddr[0] ||
        frame->width == 0U || frame->height == 0U) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    info_size = im_jpeg_info_get_app15_size(jpeg_info);
    if (info_size == 0U || info_size >= g_smart_track_snap_ctx.jpeg_buf_size) {
        return -1;
    }

    memset(cap_result, 0, sizeof(*cap_result));
    cap_result->data = g_smart_track_snap_ctx.jpeg_buf;
    cap_result->capacity = g_smart_track_snap_ctx.jpeg_buf_size - (uint32_t)info_size;
    memset(&encode_cfg, 0, sizeof(encode_cfg));
    encode_cfg.qp = 30U;
    if (im_vf_jpege_encode_frame(frame, &encode_cfg, cap_result) < 0) {
        IM_LOGE("cap image failed!\n");
        return -1;
    }
    if (im_jpeg_info_append_to_jpeg(cap_result->data,
                                    cap_result->size,
                                    jpeg_info,
                                    cap_result->data,
                                    g_smart_track_snap_ctx.jpeg_buf_size,
                                    &final_size) < 0) {
        IM_LOGE("cap image failed!\n");
        return -1;
    }
    cap_result->size = (uint32_t)final_size;

    return 0;
}

static int jz_smart_track_snap_store_jpeg(const im_vf_image_t *frame, const im_vf_jpege_output_t *cap_result)
{
    im_pic_store_task_t store_task;

    if (!frame || !cap_result || !cap_result->data || cap_result->size == 0) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    memset(&store_task, 0, sizeof(store_task));
    store_task.base_path = jz_smart_track_snap_store_base_path(g_smart_track_snap_ctx.save_path);
    store_task.head.type = IM_PIC_STORE_TYPE_JPEG;
    jz_smart_track_snap_get_datetime(&store_task.datetime);
    store_task.head.timestamp_us = frame->timestamp;
    store_task.head.frame_id = frame->frame_id;
    store_task.data = cap_result->data;
    store_task.size = cap_result->size;
    if (im_pic_store_save_async(&store_task) < 0) {
        IM_LOGE("image store failed!\n");
        return -1;
    }

    return 0;
}

static int jz_smart_track_snap_store_nv12(const im_vf_image_t *frame)
{
    im_pic_store_task_t store_task;
    uint32_t data_size;

    if (!frame || !frame->vaddr[0] || frame->width == 0 || frame->height == 0) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    data_size = frame->data_size;
    if (data_size == 0) {
        data_size = frame->width * frame->height * 3U / 2U;
    }

    memset(&store_task, 0, sizeof(store_task));
    store_task.base_path = jz_smart_track_snap_store_base_path(g_smart_track_snap_ctx.save_path);
    store_task.head.type = IM_PIC_STORE_TYPE_NV12;
    jz_smart_track_snap_get_datetime(&store_task.datetime);
    store_task.head.timestamp_us = frame->timestamp;
    store_task.head.frame_id = frame->frame_id;
    store_task.data = frame->vaddr[0];
    store_task.size = data_size;

    return im_pic_store_save_sync(&store_task);
}

static int jz_smart_track_snap_build(const im_vf_image_t *frame, const jz_smart_track_snap_info_t *smart_track_info)
{
    im_jpeg_info_t jpeg_info;
    im_vf_jpege_output_t cap_result;
    uint16_t tlv_count = 0;

    if (!g_smart_track_snap_ctx.save_flag || !frame || !smart_track_info) {
        IM_LOGE("param is invalid!\n");
        return -1;
    }

    if (smart_track_info->headperson_count == 0) {
        IM_LOGW("headperson_count is 0\n");
        return 1;
    }

    if (jz_smart_track_snap_add_box_tlvs(smart_track_info, &tlv_count) < 0) {
        IM_LOGE("build box info error\n");
        return -1;
    }

    if (jz_smart_track_snap_add_text_tlv(smart_track_info, &tlv_count) < 0) {
        IM_LOGE("build text info error\n");
        return -1;
    }

    if (jz_smart_track_snap_build_head_info(frame, tlv_count, &jpeg_info) < 0) {
        IM_LOGE("build head info error\n");
        return -1;
    }

    if (jz_smart_track_snap_cap_jpeg(frame, &jpeg_info, &cap_result) < 0) {
        IM_LOGE("cap jpeg error\n");
        return -1;
    }

    if (jz_smart_track_snap_store_jpeg(frame, &cap_result) < 0) {
        IM_LOGE("store jpeg error\n");
        return -1;
    }

    return 0;
}

static void jz_smart_track_snap_process_person_result(jz_smart_track_snap_info_t *smart_track_info,
                                                      const multiobjectdet_param_output_t *person_result,
                                                      const im_vf_image_t *frame)
{
    if (!smart_track_info || !person_result || !frame) {
        IM_LOGE("smart_track_info or person_result is null!\n");
        return;
    }

    smart_track_info->headperson_count = (uint32_t)person_result->headperson_count;

    for (int i = 0; i < person_result->headperson_count; ++i) {
        const headperson_info *hp = &person_result->headperson[i];
        jz_smart_track_snap_box_slot_t *slot;

        if (hp->person_count == 0 && hp->head_count == 0) {
            continue;
        }

        if (hp->person_count) {
            slot = jz_smart_track_snap_info_add_box(smart_track_info,
                                                    IM_JPEG_INFO_BOX_COLOR_ORANGE,
                                                    &hp->person.show_box,
                                                    frame);
            if (slot) {
                snprintf(slot->text, sizeof(slot->text), "box_type=person;p_track_id=%d", hp->p_track_id);
            }
        }

        slot = jz_smart_track_snap_info_add_box(smart_track_info,
                                                IM_JPEG_INFO_BOX_COLOR_GREEN,
                                                &hp->track_box,
                                                frame);
        if (slot) {
            snprintf(slot->text, sizeof(slot->text), "box_type=track;p_track_id=%d;person_count=%d;head_count=%d",
                     hp->p_track_id, hp->person_count, hp->head_count);
        }
    }
}

static void jz_smart_track_snap_process_gesture_result(jz_smart_track_snap_info_t *smart_track_info,
                                                       const multiobjectdet_param_output_t *gesture_result,
                                                       const im_vf_image_t *frame)
{
    if (!smart_track_info || !gesture_result || !frame) {
        IM_LOGE("smart_track_info or gesture_result is null!\n");
        return;
    }

    for (int i = 0; i < gesture_result->count; ++i) {
        const multiobject_info *obj = &gesture_result->multiobject[i];
        jz_smart_track_snap_box_slot_t *slot;

        if (obj->class_id != JZ_GESTURE_OK && obj->class_id != JZ_GESTURE_STOP) {
            continue;
        }

        slot = jz_smart_track_snap_info_add_box(smart_track_info,
                                                IM_JPEG_INFO_BOX_COLOR_BLUE,
                                                &obj->show_box,
                                                frame);
        if (slot) {
            snprintf(slot->text, sizeof(slot->text), "box_type=gesture;gesture_class=%d", obj->class_id);
        }
    }
}

static int jz_smart_track_snap_process_jpeg(const im_vf_image_t *frame,
                                            const multiobjectdet_param_output_t *person_result,
                                            const multiobjectdet_param_output_t *gesture_result,
                                            int motor_track_id)
{
    jz_smart_track_snap_info_t smart_track_info;
    int ret;

    if (!frame) {
        IM_LOGE("frame is null!\n");
        return -1;
    }

    jz_smart_track_snap_info_reset(&smart_track_info);
    smart_track_info.motor_track_id = motor_track_id;

    if (person_result) {
        jz_smart_track_snap_process_person_result(&smart_track_info, person_result, frame);
    }

    if (gesture_result) {
        jz_smart_track_snap_process_gesture_result(&smart_track_info, gesture_result, frame);
    }

    ret = jz_smart_track_snap_build(frame, &smart_track_info);
    if (ret < 0) {
        IM_LOGE("build jpeg info error\n");
        return -1;
    }

    return ret;
}

int jz_smart_track_snap_get_save_flag(void)
{
    return g_smart_track_snap_ctx.save_flag ? 1 : 0;
}

int jz_smart_track_snap_process(const im_vf_image_t *frame,
                                const multiobjectdet_param_output_t *person_result,
                                const multiobjectdet_param_output_t *gesture_result,
                                int motor_track_id)
{
    int saved = 0;
    int ret;

    if (!g_smart_track_snap_ctx.save_flag) {
        return 0;
    }

    if (!frame) {
        IM_LOGE("frame is null!\n");
        return -1;
    }

    if (g_smart_track_snap_ctx.pic_count > 0 &&
        g_smart_track_snap_ctx.saved_count >= g_smart_track_snap_ctx.pic_count) {
        IM_LOGW("saved_count:%d >= pic_count:%d\n",
                        g_smart_track_snap_ctx.saved_count, g_smart_track_snap_ctx.pic_count);
        jz_smart_track_snap_finish();
        return 0;
    }

    if (g_smart_track_snap_ctx.pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_NV12 ||
        g_smart_track_snap_ctx.pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_BOTH) {

        if (jz_smart_track_snap_store_nv12(frame) < 0) {
            IM_LOGE("store nv12 frame failed\n");
        } else {
            saved = 1;
        }
    }

    if (g_smart_track_snap_ctx.pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_JPEG ||
        g_smart_track_snap_ctx.pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_BOTH) {
        ret = jz_smart_track_snap_process_jpeg(frame, person_result, gesture_result, motor_track_id);
        if (ret < 0) {
            IM_LOGE("store jpeg frame failed\n");
        } else if (ret == 0) {
            saved = 1;
        }
    }

    if (saved) {
        g_smart_track_snap_ctx.saved_count++;
        if (g_smart_track_snap_ctx.pic_count > 0 &&
            g_smart_track_snap_ctx.saved_count >= g_smart_track_snap_ctx.pic_count) {
            jz_smart_track_snap_finish();
        }
    }

    return 0;
}

int jz_smart_track_snap_init(void)
{
    jz_smart_track_cfg_t *cfg;

    if (g_smart_track_snap_ctx.inited) {
        return 0;
    }

    memset(&g_smart_track_snap_ctx, 0, sizeof(g_smart_track_snap_ctx));
    g_smart_track_snap_ctx.jpeg_buf_size = JZ_SMART_TRACK_SNAP_JPEG_BUF_SIZE;
    g_smart_track_snap_ctx.jpeg_buf = memalign(IM_VF_JPEGE_DMA_ALIGN,
                                             g_smart_track_snap_ctx.jpeg_buf_size);
    if (g_smart_track_snap_ctx.jpeg_buf == NULL || im_vf_jpege_init() < 0) {
        free(g_smart_track_snap_ctx.jpeg_buf);
        memset(&g_smart_track_snap_ctx, 0, sizeof(g_smart_track_snap_ctx));
        return -1;
    }
    g_smart_track_snap_ctx.jpeg_initialized = true;
    if (im_pic_store_init() < 0) {
        IM_LOGE("smart track jpeg info store init failed\n");
        free(g_smart_track_snap_ctx.jpeg_buf);
        im_vf_jpege_deinit();
        memset(&g_smart_track_snap_ctx, 0, sizeof(g_smart_track_snap_ctx));
        return -1;
    }

    cfg = jz_smart_track_cfg_get();
    if (!cfg || jz_smart_track_snap_update_cfg(cfg->save_path, cfg->pic_type, cfg->pic_count) < 0) {
        IM_LOGE("apply snap config failed\n");
        goto err_uninit;
    }

    if (jz_smart_track_snap_hmi_register() < 0) {
        IM_LOGE("register smart track snap service handler failed\n");
        goto err_uninit;
    }

    g_smart_track_snap_ctx.inited = 1;
    return 0;

err_uninit:
    im_pic_store_uninit();
    free(g_smart_track_snap_ctx.jpeg_buf);
    if (g_smart_track_snap_ctx.jpeg_initialized) {
        im_vf_jpege_deinit();
    }
    memset(&g_smart_track_snap_ctx, 0, sizeof(g_smart_track_snap_ctx));
    return -1;
}

void jz_smart_track_snap_uninit(void)
{
    if (!g_smart_track_snap_ctx.inited) {
        return;
    }

    im_pic_store_uninit();
    free(g_smart_track_snap_ctx.jpeg_buf);
    if (g_smart_track_snap_ctx.jpeg_initialized) {
        im_vf_jpege_deinit();
    }
    memset(&g_smart_track_snap_ctx, 0, sizeof(g_smart_track_snap_ctx));
}
