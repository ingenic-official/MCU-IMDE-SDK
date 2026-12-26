#include <stdlib.h>
#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include <dfs_posix.h>
#include <math.h>
#include <os.h>
#include <stdbool.h>
#include "im_log.h"
#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "ivs_interface.h"
#include "im_vf_frame.h"
#include "im_vf_osd.h"
#include "smart_track_app.h"
#include "smart_track_vf.h"
#include "smart_track_alg.h"
#include "smart_track_motor.h"
#include "smart_track_ae.h"
#include "smart_track_snap.h"

#if defined(CONFIG_TIME_SERVICE)
#include "im_time_service.h"
#endif

#include "time_statistics.h"

#define MODEL_INPUT_WIDTH 640
#define MODEL_INPUT_HEIGHT 480
#define SCREEN_INPUT_WIDTH 480
#define SCREEN_INPUT_HEIGHT 640

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

#define SMART_TRACK_GESTURE_SKIP_FRAME 1
#define SMART_TRACK_STOP_WAIT_MS 5000U
#define SMART_TRACK_STOP_WAIT_STEP_MS 5U
#define JZ_SMART_TRACK_PERSON_ROI_MAX_NUM 10

typedef struct {
    int person_index;   /* Original index inside p_r->headperson[] */
    int area;           /* Head box area */
} person_roi_t;

typedef enum {
    SMART_TRACK_INIT = 0,
    SMART_TRACK_STARTING,
    SMART_TRACK_RUNNING,
    SMART_TRACK_STOP
} smart_track_status_t;
static volatile smart_track_status_t smart_track_status = SMART_TRACK_INIT;

static im_vf_img_circular_buf_handle_t camera_buf; // Camera image buffer
static uint32_t last_frame_id = 0;
static jz_smart_track_time_stats smart_track_time_stats;
/*--------------------------------------- State lock ------------------------------------------------------*/
static struct mutex smart_track_status_mutex;
static bool smart_track_status_mutex_inited = false;

static void jz_smart_track_status_lock_init(void)
{
    if (smart_track_status_mutex_inited) {
        return;
    }

    os_mutex_init(&smart_track_status_mutex);
    smart_track_status_mutex_inited = true;
}

/**
 * @brief Set the smart-track application run state
 * @param status Target state
 * @return true: set; false: failed, the previous state is kept
 */
static bool jz_smart_track_set_status(smart_track_status_t status)
{
    bool set_success = false;
    smart_track_status_t cur_status;

    os_mutex_lock(&smart_track_status_mutex);
    cur_status = smart_track_status;

    switch (status) {
    case SMART_TRACK_INIT:
        set_success = (cur_status == SMART_TRACK_STARTING ||
                       cur_status == SMART_TRACK_RUNNING ||
                       cur_status == SMART_TRACK_STOP);
        break;
    case SMART_TRACK_STARTING:
        set_success = (cur_status == SMART_TRACK_INIT);
        break;
    case SMART_TRACK_RUNNING:
        set_success = (cur_status == SMART_TRACK_STARTING);
        break;
    case SMART_TRACK_STOP:
        set_success = (cur_status == SMART_TRACK_STARTING ||
                       cur_status == SMART_TRACK_RUNNING);
        break;
    default:
        break;
    }

    if (set_success) {
        smart_track_status = status;
    }

    os_mutex_unlock(&smart_track_status_mutex);

    if (!set_success) {
        IM_LOGE("smart track status set failed, current:%d target:%d\n",
                     cur_status, status);
    }

    return set_success;
}

static smart_track_status_t jz_smart_track_get_status(void)
{
    smart_track_status_t status;

    os_mutex_lock(&smart_track_status_mutex);
    status = smart_track_status;
    os_mutex_unlock(&smart_track_status_mutex);

    return status;
}

static smart_track_status_t jz_smart_track_request_stop(void)
{
    smart_track_status_t old_status;

    os_mutex_lock(&smart_track_status_mutex);
    old_status = smart_track_status;
    if (old_status == SMART_TRACK_STARTING ||
        old_status == SMART_TRACK_RUNNING) {
        smart_track_status = SMART_TRACK_STOP;
    }
    os_mutex_unlock(&smart_track_status_mutex);

    return old_status;
}
/* --------------------------------------Time statistics init-------------------------------------------- */
static jz_smart_track_time_stats *jz_smart_track_time_stats_get(void)
{
    return &smart_track_time_stats;
}

static void jz_smart_track_time_stats_init(void)
{
    smart_track_time_stats.module = im_time_stats_register_module("smart_track");
    smart_track_time_stats.person_det = im_time_stats_add_stage(smart_track_time_stats.module, "person_det");
    smart_track_time_stats.gesture_det = im_time_stats_add_stage(smart_track_time_stats.module, "gesture_det");
    smart_track_time_stats.soft_ae = im_time_stats_add_stage(smart_track_time_stats.module, "soft_ae");
    smart_track_time_stats.save_pic = im_time_stats_add_stage(smart_track_time_stats.module, "save_pic");
    smart_track_time_stats.rec_all = im_time_stats_add_stage(smart_track_time_stats.module, "rec_all");

    return;
}

/* --------------------------------------Video data handling--------------------------------------------- */
/**
 * @brief Read one frame from the image buffer
 * @param camera_buf Image buffer
 * @param frame Output: pointer to the frame that was read
 * @return true on success, false on failure
 */
static bool jz_img_buf_read(im_vf_img_circular_buf_handle_t camera_buf, const im_vf_image_t **frame)
{
    if (camera_buf == NULL) {
        IM_LOGE("invalid input parameters\n");
        return false;
    }

    if (im_vf_img_circular_buf_is_empty(camera_buf)) {
        return false;
    }

    if (im_vf_img_circular_buf_read(camera_buf, frame) != IM_VF_IMG_CIRCULAR_BUF_OK) {
        size_t write_index = 0;
        size_t read_index = 0;
        im_vf_img_circular_buf_get_write_index(camera_buf, &write_index);
        im_vf_img_circular_buf_get_read_index(camera_buf, &read_index);
        /* On failure do not touch frame (avoid a NULL dereference), just log the buffer state */
        IM_LOGE("Read frame failed. write_idx:%d, read_idx:%d\n",
                     (int)write_index, (int)read_index);
        return false;
    }

    /* Check the frame id continuity (a static keeps the previous frame id) */
    if ((*frame)->frame_id <= last_frame_id) {
        /* Sample the frame before releasing it, and log the previous id
         * before overwriting it. */
        uint32_t frame_id = (*frame)->frame_id;
        uint64_t timestamp = (*frame)->timestamp;

        im_vf_img_circular_buf_release(camera_buf, *frame);
        IM_LOGE("frame ID discontinuous. current=%u, last=%u, timestamp:%lld\n",
                (unsigned int)frame_id, (unsigned int)last_frame_id,
                (long long)timestamp);
        last_frame_id = frame_id;
        return false;
    }
    /* Remember the current frame id as the previous one */
    last_frame_id = (*frame)->frame_id;

    return true;
}

static void jz_smart_track_handle_ae(const im_vf_image_t *image, multiobjectdet_param_output_t *p_r, int obj_index)
{
    smart_track_ae_input_t ae_input = {
        .image = image,
        .track_id = jz_smart_track_motor_get_track_id(),
        .lost_cnt = jz_smart_track_motor_get_lost_cnt(),
        .person_box = NULL,
        .head_box = NULL,
    };

    if (!p_r->headperson_count || obj_index == -1) {
        ae_input.scene = SMART_TRACK_AE_SCENE_NO_TRACK;
    } else {
        ae_input.scene = SMART_TRACK_AE_SCENE_TRACK;
        if (p_r->headperson[obj_index].person_count > 0) {
            ae_input.person_box = &p_r->headperson[obj_index].person.box;
        }
        ae_input.head_box = &p_r->headperson[obj_index].head.box;
    }

    jz_smart_track_ae_process(&ae_input);
}

/* -------------------------------------- Target box handling --------------------------------------------- */
static void jz_rect_xy_convert(const IVSRect *rect, int *dst_ul_x, int *dst_ul_y, int *dst_br_x,
                               int *dst_br_y, uint8_t is_clock_wise)
{
    if (rect == NULL || dst_ul_x == NULL || dst_ul_y == NULL || dst_br_x == NULL || dst_br_y == NULL) {
        IM_LOGE("param invalid\n");
        return;
    }

    if (is_clock_wise) {
        *dst_ul_x = rect->ul.y;
        *dst_ul_y = MODEL_INPUT_WIDTH - rect->br.x - 1;
        *dst_br_x = rect->br.y;
        *dst_br_y = MODEL_INPUT_WIDTH - rect->ul.x - 1;
    } else {
        *dst_ul_x = MODEL_INPUT_HEIGHT - rect->br.y - 1;
        *dst_ul_y = rect->ul.x;
        *dst_br_x = MODEL_INPUT_HEIGHT - rect->ul.y - 1;
        *dst_br_y = rect->br.x;
    }

    *dst_ul_x = MAX(0, MIN(SCREEN_INPUT_WIDTH - 1, *dst_ul_x));
    *dst_ul_y = MAX(0, MIN(SCREEN_INPUT_HEIGHT - 1, *dst_ul_y));
    *dst_br_x = MAX(0, MIN(SCREEN_INPUT_WIDTH - 1, *dst_br_x));
    *dst_br_y = MAX(0, MIN(SCREEN_INPUT_HEIGHT - 1, *dst_br_y));

    return;
}

static void jz_box_process_by_rect(im_vf_osd_box_t *obj_box, int box_index,
                                   const IVSRect *rect,
                                   im_vf_osd_color_t color)
{
    int g_ul_x, g_ul_y, g_br_x, g_br_y;

    if (obj_box == NULL || rect == NULL || box_index < 0 ||
        box_index >= (int)JZ_SMART_TRACK_DET_MAX_NUM) {
        return;
    }
    jz_rect_xy_convert(rect, &g_ul_x, &g_ul_y, &g_br_x, &g_br_y, 1);

    obj_box[box_index].x = g_ul_x;
    obj_box[box_index].y = g_ul_y;
    obj_box[box_index].width = g_br_x - g_ul_x;
    obj_box[box_index].height = g_br_y - g_ul_y;
    obj_box[box_index].color = color;
    obj_box[box_index].valid = obj_box[box_index].width > 0 &&
                               obj_box[box_index].height > 0;
    jz_smart_track_vf_map_box(&obj_box[box_index]);
}

static void jz_smart_track_box_process(im_vf_osd_box_t *obj_box, int box_index,
                                       const multiobject_info *obj_info)
{
    im_vf_osd_color_t color =
        (obj_info->class_id == JZ_GESTURE_OK || obj_info->class_id == JZ_GESTURE_THUMBS_UP) ? IM_VF_OSD_COLOR_BLUE :
        (obj_info->class_id == JZ_GESTURE_STOP) ? IM_VF_OSD_COLOR_RED :
        (obj_info->class_id == JZ_PERSON_CLASS) ? IM_VF_OSD_COLOR_CYAN :
                                                   IM_VF_OSD_COLOR_YELLOW;
    jz_box_process_by_rect(obj_box, box_index, &obj_info->show_box, color);
}

static void jz_track_box_process(im_vf_osd_box_t *obj_box, int box_index,
                                 const IVSRect *track_box)
{
    jz_box_process_by_rect(obj_box, box_index, track_box,
                           IM_VF_OSD_COLOR_YELLOW);
}

static multiobject_info *jz_smart_track_get_valid_info(headperson_info *person)
{
    if (person->person_count > 0) {
        return &person->person;
    }

    if (person->head_count > 0) {
        return &person->head;
    }

    return NULL;
}

static int jz_smart_track_get_person_roi_area(const multiobject_info *info)
{
    int width = info->show_box.br.x - info->show_box.ul.x;
    int height = info->show_box.br.y - info->show_box.ul.y;

    if (width <= 0 || height <= 0) {
        return 0;
    }

    return width * height;
}

static int jz_smart_track_sort_person_rois(const multiobjectdet_param_output_t *p_r,
                                           int person_count,
                                           person_roi_t *person_rois)
{
    int roi_count = 0;
    int i;

    for (i = 0; i < person_count; ++i) {
        const headperson_info *hp_info = &p_r->headperson[i];
        const multiobject_info *valid_info = hp_info->person_count > 0 ? &hp_info->person :
                                             hp_info->head_count > 0 ? &hp_info->head : NULL;
        person_roi_t cur_person_roi;
        int insert_index;

        if (valid_info == NULL) {
            continue;
        }

        cur_person_roi.person_index = i;
        cur_person_roi.area = jz_smart_track_get_person_roi_area(valid_info);
        insert_index = roi_count;
        while (insert_index > 0 && person_rois[insert_index - 1].area < cur_person_roi.area) {
            --insert_index;
        }

        if (roi_count < JZ_SMART_TRACK_PERSON_ROI_MAX_NUM) {
            int j;

            for (j = roi_count; j > insert_index; --j) {
                person_rois[j] = person_rois[j - 1];
            }
            person_rois[insert_index] = cur_person_roi;
            ++roi_count;
        } else if (insert_index < JZ_SMART_TRACK_PERSON_ROI_MAX_NUM) {
            int j;

            /* When the candidate list is full keep only the 10 biggest valid head boxes. */
            for (j = JZ_SMART_TRACK_PERSON_ROI_MAX_NUM - 1; j > insert_index; --j) {
                person_rois[j] = person_rois[j - 1];
            }
            person_rois[insert_index] = cur_person_roi;
        }
    }

    return roi_count;
}

/* --------------------------------------Smart-track detection algorithm--------------------------------------------- */
static bool jz_gesture_result_process(const multiobjectdet_param_output_t *g_r,
                                      const multiobjectdet_param_output_t *p_r,
                                      im_vf_osd_box_t *obj_box, int box_index,
                                      int motor_track_id, int *obj_index)
{
    bool is_det = false;
    int j;

    if (g_r == NULL || p_r == NULL || obj_index == NULL) {
        return false;
    }

    IM_LOGD("g_r->count %d\n", g_r->count);

    for (j = 0; j < g_r->count; ++j) {
        const multiobject_info *gesture_info = &g_r->multiobject[j];

        if (gesture_info->class_id != JZ_GESTURE_OK
            && gesture_info->class_id != JZ_GESTURE_THUMBS_UP
            && gesture_info->class_id != JZ_GESTURE_STOP) {
            continue;
        }
        if (!motor_track_id &&
            (gesture_info->class_id == JZ_GESTURE_OK || gesture_info->class_id == JZ_GESTURE_THUMBS_UP)) {
            IM_LOGI("gesture class=%d p_track_id=%d\n", gesture_info->class_id, p_r->headperson[box_index].p_track_id);
            *obj_index = box_index;
            is_det = true;
        }

        if (motor_track_id && gesture_info->class_id == JZ_GESTURE_STOP) {
            IM_LOGI("gesture class=%d p_track_id=%d\n", gesture_info->class_id, p_r->headperson[box_index].p_track_id);
            jz_smart_track_motor_clear_track();
            *obj_index = -1;
            is_det = true;
        }

        int g_box_id = p_r->headperson_count * 2 + j;

        IM_LOGD("gesture location: classID[%d] [%d, %d, %d, %d]\n",
                gesture_info->class_id, gesture_info->show_box.ul.y,
                gesture_info->show_box.ul.x, gesture_info->show_box.br.x,
                gesture_info->show_box.br.y);
        if (g_box_id < (int)JZ_SMART_TRACK_DET_MAX_NUM) {
            jz_smart_track_box_process(obj_box, g_box_id, gesture_info);
        }
    }

    return is_det;
}

static int jz_smart_track_process_untracked_target(IMPIVSInterface *gesture_interface, multiobjectdet_param_output_t *p_r,
                                                   IVSFrame *sframe,
                                                   im_vf_osd_box_t *obj_box,
                                                   multiobjectdet_param_output_t **g_r,
                                                   jz_smart_track_time_stats *p_time_stats)
{
    person_roi_t person_rois[JZ_SMART_TRACK_PERSON_ROI_MAX_NUM];
    int person_roi_count;
    int i;

    person_roi_count = jz_smart_track_sort_person_rois(p_r, p_r->headperson_count, person_rois);

    /* After losing the target, track the one with the biggest area */
    if (jz_smart_track_motor_get_lost_retrack_pending()) {
        if (person_roi_count > 0) {
            int obj_index = person_rois[0].person_index;
            IM_LOGI("retrack, track_id=%d, area=%d\n",
                        p_r->headperson[obj_index].p_track_id, person_rois[0].area);
            return obj_index;
        }
        return -1;
    }

    for (i = 0; i < person_roi_count; ++i) {
        int person_index = person_rois[i].person_index;
        headperson_info *person = &p_r->headperson[person_index];
        int ret;
        int obj_index = -1;

        ret = jz_smart_track_alg_run(gesture_interface, jz_smart_track_get_valid_info(person),
                                     sframe, (void **)g_r, MODEL_TYPE_GESTURE_DET,
                                     jz_smart_track_motor_get_frame_delta_pixels(),
                                     0, p_time_stats);
        if (ret < 0) {
            IM_LOGE("gesture det error!, ret:%d \n", ret);
            continue;
        }

        if (jz_gesture_result_process(*g_r, p_r, obj_box, person_index, 0, &obj_index)) {
            return obj_index;
        }

        ret = gesture_interface->releaseResult(gesture_interface, (void **)g_r);
        if (ret < 0) {
            IM_LOGE("gesture result release err\n");
        }
        *g_r = NULL;
    }

    return -1;
}

static void jz_smart_track_release_results(IMPIVSInterface *person_interface,
                                           multiobjectdet_param_output_t **p_r,
                                           IMPIVSInterface *gesture_interface,
                                           multiobjectdet_param_output_t **g_r)
{
    int ret;

    if (p_r != NULL && *p_r != NULL) {
        ret = person_interface->releaseResult(person_interface, (void **)p_r);
        if (ret < 0) {
            IM_LOGE("person result release err\n");
        }
    }

    if (g_r != NULL && *g_r != NULL) {
        ret = gesture_interface->releaseResult(gesture_interface, (void **)g_r);
        if (ret < 0) {
            IM_LOGE("gesture result release err\n");
        }
    }
}

/**
 * @brief Smart-track detection worker thread
 */
static void jz_smart_track_process(void *arg)
{
    int ret;
    bool runtime_inited = false;
    int gesture_det_count = 0;
    bool motor_started = false;
    multiobjectdet_param_output_t *p_r = NULL;
    multiobjectdet_param_output_t *g_r = NULL;
    IMPIVSInterface *person_interface = NULL;
    IMPIVSInterface *gesture_interface = NULL;
    jz_smart_track_time_stats *p_time_stats = jz_smart_track_time_stats_get();
    im_vf_osd_box_t obj_box[JZ_SMART_TRACK_DET_MAX_NUM];

    (void)arg;
    /* The worker ends itself; without detach the OS keeps its object and join
     * semaphore forever because no caller ever joins it. */
    os_thread_detach(NULL);
    IM_LOGI("jz_smart_track_process \n");

    ret = jz_smart_track_init();
    if (ret < 0) {
        IM_LOGE("smart track init failed, ret:%d\n", ret);
        goto exit;
    }
    runtime_inited = true;

    ret = jz_smart_track_vf_start();
    if (ret < 0) {
        IM_LOGE("smart track vf start failed, ret:%d\n", ret);
        goto exit;
    }

    /* IMAE binds the camera handle the graph owns, so it starts after the
     * graph and is torn down before the graph goes away. */
    jz_smart_track_ae_init();

    ret = jz_smart_track_alg_init(0, 2, &person_interface, MODEL_TYPE_PERSON_DET);
    if (ret < 0) {
        IM_LOGE("person det model init failed\n");
        goto exit;
    }

    ret = jz_smart_track_alg_init(0, 2, &gesture_interface, MODEL_TYPE_GESTURE_DET);
    if (ret < 0) {
        IM_LOGE("gesture det model init failed\n");
        goto exit;
    }

    jz_smart_track_motor_start();
    motor_started = true;

    if (!jz_smart_track_set_status(SMART_TRACK_RUNNING)) {
        goto exit;
    }
    jz_smart_track_vf_set_accept_frames(true);

    while (smart_track_status == SMART_TRACK_RUNNING) {
        int motor_track_id = 0;
        int obj_index = -1;
        const im_vf_image_t *frame = NULL;
        p_r = NULL;
        g_r = NULL;
        ret = jz_img_buf_read(camera_buf, &frame);
        if (ret == false) {
            os_msleep(5);
            continue;
        }

        IVSFrame sframe;
        sframe.pixfmt = 0;
        sframe.data = frame->vaddr[0];
        sframe.height = frame->height;
        sframe.width = frame->width;
        sframe.timeStamp = frame->timestamp;
        IM_LOGD("befort det data:%p w:%d h:%d \n", sframe.data, sframe.width, sframe.height);
        jz_smart_track_motor_update_step();
        motor_track_id = jz_smart_track_motor_get_track_id();

        im_time_stats_start(p_time_stats->rec_all);
        /* Head detection */
        ret = jz_smart_track_alg_run(person_interface, NULL, &sframe, (void **)&p_r,
                                     MODEL_TYPE_PERSON_DET, jz_smart_track_motor_get_frame_delta_pixels(),
                                     motor_track_id, p_time_stats);
        if (ret < 0) {
            IM_LOGE("person det error!, ret:%d \n", ret);
            jz_smart_track_motor_stop();
            im_vf_img_circular_buf_release(camera_buf, frame);
            continue;
        }
        IM_LOGD("p_r->headperson_count %d\n", p_r->headperson_count);
        memset(obj_box, 0, sizeof(im_vf_osd_box_t) * JZ_SMART_TRACK_DET_MAX_NUM);
        for (int i = 0; i < p_r->headperson_count; ++i) {
            headperson_info *hp = &p_r->headperson[i];
            if (hp->person_count == 0 && hp->head_count == 0) {
                continue;
            }
            int track_id = hp->p_track_id;
            jz_track_box_process(obj_box, i, &hp->track_box);
            jz_smart_track_box_process(obj_box, i + p_r->headperson_count, &hp->person);

            /* A target is being tracked */
            if (motor_track_id != 0 && motor_track_id == track_id) {
                gesture_det_count++;
                obj_index = i;
                if (gesture_det_count > SMART_TRACK_GESTURE_SKIP_FRAME) {
                    gesture_det_count = 0;
                    ret = jz_smart_track_alg_run(gesture_interface, jz_smart_track_get_valid_info(hp),
                                                 &sframe, (void **)&g_r, MODEL_TYPE_GESTURE_DET,
                                                 jz_smart_track_motor_get_frame_delta_pixels(),
                                                 motor_track_id, p_time_stats);
                    if (ret < 0) {
                        IM_LOGE("gesture det error!, ret:%d \n", ret);
                    } else {
                        jz_gesture_result_process(g_r, p_r, obj_box, i, motor_track_id, &obj_index);
                    }
                }
            }
        }

        /* No target is being tracked */
        if (motor_track_id == 0) {
            obj_index = jz_smart_track_process_untracked_target(gesture_interface, p_r, &sframe,
                                                                obj_box, &g_r, p_time_stats);
        }

        im_time_stats_start(p_time_stats->soft_ae);
        jz_smart_track_handle_ae(frame, p_r, obj_index);
        im_time_stats_end(p_time_stats->soft_ae);

        /* Motor control */
        if (obj_index != -1) {
            obj_box[obj_index].color = IM_VF_OSD_COLOR_GREEN;
            jz_smart_track_motor_on_target(p_r->headperson[obj_index].p_track_id,
                                           p_r->headperson[obj_index].track_box);
        } else {
            jz_smart_track_motor_on_target_lost();
        }

        /* The OSD layer counts any non-zero entry as "has boxes", invalid ones
         * included, and that forces the software staging path. Publish only the
         * valid boxes so frames without detections keep the hardware-only path. */
        {
            size_t used = 0;

            for (int i = 0; i < (int)JZ_SMART_TRACK_DET_MAX_NUM; ++i) {
                if (obj_box[i].valid) {
                    if ((size_t)i != used) {
                        obj_box[used] = obj_box[i];
                    }
                    used++;
                }
            }
            jz_smart_track_vf_update_boxes(obj_box, used);
        }

        /* Capture */
        im_time_stats_start(p_time_stats->save_pic);
        jz_smart_track_snap_process(frame, p_r, g_r, motor_track_id);
        im_time_stats_end(p_time_stats->save_pic);

        /* Clear the detection results */
        jz_smart_track_release_results(person_interface, &p_r, gesture_interface, &g_r);

        im_time_stats_end(p_time_stats->rec_all);
        im_vf_img_circular_buf_release(camera_buf, frame);
    }

exit:
    jz_smart_track_vf_set_accept_frames(false);
    if (runtime_inited) {
        jz_smart_track_vf_clear_boxes();
        jz_smart_track_vf_stop();
    }
    if (motor_started) {
        jz_smart_track_motor_stop();
        jz_smart_track_motor_uninit();
    }

    if (gesture_interface != NULL) {
        jz_smart_track_alg_uninit(2, gesture_interface);
        gesture_interface = NULL;
    }

    if (person_interface != NULL) {
        jz_smart_track_alg_uninit(2, person_interface);
        person_interface = NULL;
    }

    if (runtime_inited) {
        jz_smart_track_ae_deinit();
        jz_smart_track_vf_deinit();
        if (camera_buf != NULL) {
            im_vf_img_circular_buf_destroy(camera_buf);
            camera_buf = NULL;
        }
        im_time_stats_unregister_module(smart_track_time_stats.module);
    }
    jz_smart_track_snap_uninit();
    last_frame_id = 0;
    jz_smart_track_set_status(SMART_TRACK_INIT);
    os_thread_delete(NULL);
}

/* --------------------------------------Smart-track service init--------------------------------------------- */
/**
 * @brief Initialise the smart-track image buffer
 * @param capacity Number of frames in the cache
 * @param max_data_size Max size of the buffer
 */
static void jz_smart_track_img_buffer_init(size_t capacity, size_t max_data_size)
{
    im_vf_img_circular_buf_create(capacity, max_data_size, &camera_buf);

    if (camera_buf == NULL) {
        IM_LOGE("Failed to create image buffers!\n");
        return;
    }
}

/**
 * @brief Initialise the smart-track service cache and the IM_VF graph
 * @return 0 on success, -1 on failure
 */
int jz_smart_track_init(void)
{
    int buf_size = JZ_SMART_TRACK_IMG_BUF_WIDTH * JZ_SMART_TRACK_IMG_BUF_HEIGHT * 3 / 2;
    jz_smart_track_img_buffer_init(JZ_SMART_TRACK_FRAME_CAPACITY, buf_size);

    if (camera_buf == NULL) {
        return -1;
    }
    if (jz_smart_track_vf_init(camera_buf) < 0) {
        im_vf_img_circular_buf_destroy(camera_buf);
        camera_buf = NULL;
        return -1;
    }

    jz_smart_track_time_stats_init();

    return 0;
}

int jz_smart_track_start(void)
{
    thread_ptr_t thread;
    int ret;

    jz_smart_track_status_lock_init();

    if (!jz_smart_track_set_status(SMART_TRACK_STARTING)) {
        IM_LOGI("smart track det already started, status:%d\n", jz_smart_track_get_status());
        return -1;
    }

#if defined(CONFIG_TIME_SERVICE)
    /* Snapshot directories carry the calendar. Both calls are idempotent, so
     * this app can start the worker even when the settings page never runs. */
    if (im_time_service_init(NULL) == IM_OK) {
        im_time_service_start();
    }
#endif

    ret = jz_smart_track_snap_init();
    if (ret < 0) {
        /* Snapshot storage lives on the SD card; detection must still run when
         * the card is absent. snap_process() stays a no-op in that case. */
        IM_LOGW("smart track snap init failed, ret:%d, run without capture\n", ret);
        jz_smart_track_snap_uninit();
    }

    thread = os_thread_create(SMART_TRACK_APP_NAME, 32 * 1024, jz_smart_track_process, NULL);
    if (thread == NULL) {
        IM_LOGE("smart track thread create failed\n");
        jz_smart_track_snap_uninit();
        jz_smart_track_set_status(SMART_TRACK_INIT);
        return -1;
    }

    return 0;
}

int jz_smart_track_stop(void)
{
    unsigned int waited_ms = 0;
    smart_track_status_t status;

    status = jz_smart_track_request_stop();
    if (status == SMART_TRACK_INIT) {
        return 0;
    }

    jz_smart_track_vf_set_accept_frames(false);

    while (jz_smart_track_get_status() != SMART_TRACK_INIT &&
           waited_ms < SMART_TRACK_STOP_WAIT_MS) {
        if (waited_ms == 25U) {
            IM_LOGI("smart track stop waiting\n");
        }
        os_msleep(SMART_TRACK_STOP_WAIT_STEP_MS);
        waited_ms += SMART_TRACK_STOP_WAIT_STEP_MS;
    }

    status = jz_smart_track_get_status();
    if (status != SMART_TRACK_INIT) {
        IM_LOGE("smart track stop timeout, waited:%u status:%d\n",
                waited_ms, status);
        return -1;
    }

    return 0;
}
