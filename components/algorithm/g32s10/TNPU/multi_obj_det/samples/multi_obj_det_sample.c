/*
 * G32S10 multi_obj_det full pipeline sample.
 *
 * Pipeline:
 *   personDet + ReID
 *       -> select the largest valid person box
 *       -> update gestureDet box with getParam/setParam
 *       -> gestureDet
 *
 * The sample processes one embedded 640x480 NV12 image and prints one
 * compact result summary after each complete inference batch.
 *
 * switch_track=true requires a sequence of frames for the algorithm to
 * establish its tracking thresholds. The embedded image is therefore sent
 * for MULTI_OBJ_DEMO_TRACK_FRAMES frames before gestureDet runs.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "common/im_include_bin.h"
#include "im_time.h"
#include "os/os.h"
#include "task.h"
#include "tnpu_base.h"
#include "v1_cpu.h"

#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "ivs_interface.h"

#define MULTI_OBJ_DET_ROI_MIN_WIDTH 8
#define MULTI_OBJ_DET_ROI_MIN_HEIGHT 8

typedef struct {
    IVSRect box;
    int p_track_id;
} multi_obj_det_roi_t;

static bool multi_obj_det_roi_normalize(const IVSRect *input,
                                        int frame_width,
                                        int frame_height,
                                        IVSRect *output)
{
    int x0;
    int y0;
    int x1;
    int y1;

    if (input == NULL || output == NULL ||
        frame_width <= 0 || frame_height <= 0) {
        return false;
    }

    x0 = input->ul.x;
    y0 = input->ul.y;
    x1 = input->br.x;
    y1 = input->br.y;
    if (x0 > x1) {
        int swap = x0;
        x0 = x1;
        x1 = swap;
    }
    if (y0 > y1) {
        int swap = y0;
        y0 = y1;
        y1 = swap;
    }

    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    if (x1 >= frame_width) {
        x1 = frame_width - 1;
    }
    if (y1 >= frame_height) {
        y1 = frame_height - 1;
    }
    if (x1 - x0 + 1 < MULTI_OBJ_DET_ROI_MIN_WIDTH ||
        y1 - y0 + 1 < MULTI_OBJ_DET_ROI_MIN_HEIGHT) {
        return false;
    }

    output->ul.x = x0;
    output->ul.y = y0;
    output->br.x = x1;
    output->br.y = y1;
    return true;
}

static bool multi_obj_det_roi_better(const IVSRect *candidate,
                                     const multi_obj_det_roi_t *best,
                                     bool has_best)
{
    long long candidate_area;
    long long best_area;

    if (!has_best) {
        return true;
    }
    candidate_area =
        (long long)(candidate->br.x - candidate->ul.x + 1) *
        (long long)(candidate->br.y - candidate->ul.y + 1);
    best_area =
        (long long)(best->box.br.x - best->box.ul.x + 1) *
        (long long)(best->box.br.y - best->box.ul.y + 1);
    return candidate_area > best_area;
}

static bool multi_obj_det_roi_select(
    const multiobjectdet_param_output_t *result,
    int frame_width,
    int frame_height,
    multi_obj_det_roi_t *selected)
{
    multi_obj_det_roi_t best;
    bool has_best = false;
    int i;

    if (result == NULL || selected == NULL) {
        return false;
    }

    for (i = 0; i < result->headperson_count &&
                i < NUM_OF_MULTIOBJECTS; ++i) {
        const headperson_info *pair = &result->headperson[i];
        IVSRect box;

        if (pair->person_count <= 0 ||
            !multi_obj_det_roi_normalize(&pair->person.show_box,
                                         frame_width, frame_height, &box)) {
            continue;
        }
        if (multi_obj_det_roi_better(&box, &best, has_best)) {
            best.box = box;
            best.p_track_id = pair->p_track_id;
            has_best = true;
        }
    }

    if (!has_best) {
        for (i = 0; i < result->count && i < NUM_OF_MULTIOBJECTS; ++i) {
            const multiobject_info *object = &result->multiobject[i];
            IVSRect box;

            if (object->class_id != 0 ||
                !multi_obj_det_roi_normalize(&object->show_box,
                                             frame_width, frame_height,
                                             &box)) {
                continue;
            }
            if (multi_obj_det_roi_better(&box, &best, has_best)) {
                best.box = box;
                best.p_track_id = object->track_id;
                has_best = true;
            }
        }
    }

    if (has_best) {
        *selected = best;
    }
    return has_best;
}

#define MULTI_OBJ_DEMO_IMAGE_WIDTH 640
#define MULTI_OBJ_DEMO_IMAGE_HEIGHT 480
#define MULTI_OBJ_DEMO_IMAGE_SIZE \
    (MULTI_OBJ_DEMO_IMAGE_WIDTH * MULTI_OBJ_DEMO_IMAGE_HEIGHT * 3 / 2)
#define MULTI_OBJ_DEMO_PIXFMT_NV12 0
#define MULTI_OBJ_DEMO_THREAD_STACK 131072U
#define MULTI_OBJ_DEMO_TRACK_FRAMES 10U
#define MULTI_OBJ_DEMO_TRACK_FRAME_DELAY_MS 100U
#define MULTI_OBJ_DEMO_REID_FEATURE_BYTES 512U
#define MULTI_OBJ_DEMO_REID_FEATURE_WORDS \
    (MULTI_OBJ_DEMO_REID_FEATURE_BYTES / sizeof(uint32_t))

/*
 * Both values are repeat counts, not enable/disable switches.
 *
 * INFERENCE_REPEAT_COUNT=N:
 *   initialize once, run N batches of TRACK_FRAMES frames.
 *
 * REINIT_REPEAT_COUNT=M:
 *   repeat the complete initialize/run/cleanup flow M times.
 *
 * When both values are greater than 1, reinitialization is the outer loop
 * and each initialization runs INFERENCE_REPEAT_COUNT batches.
 */
#define MULTI_OBJ_DEMO_INFERENCE_REPEAT_COUNT 100U /* 初始化一次，反复执行多少个 10 帧推理批次 */ //推理次数
#define MULTI_OBJ_DEMO_REINIT_REPEAT_COUNT 1U /* 完整初始化/推理/清理流程重复多少轮 */ //初始化次数

#if MULTI_OBJ_DEMO_TRACK_FRAMES == 0
#error "MULTI_OBJ_DEMO_TRACK_FRAMES must be greater than zero"
#endif
#if MULTI_OBJ_DEMO_INFERENCE_REPEAT_COUNT == 0
#error "MULTI_OBJ_DEMO_INFERENCE_REPEAT_COUNT must be greater than zero"
#endif
#if MULTI_OBJ_DEMO_REINIT_REPEAT_COUNT == 0
#error "MULTI_OBJ_DEMO_REINIT_REPEAT_COUNT must be greater than zero"
#endif

#define MULTI_OBJ_DEMO_MODEL_PERSON 0
#define MULTI_OBJ_DEMO_MODEL_GESTURE 1

#ifndef MULTI_OBJ_DEMO_COMBINED_MODEL_MGK
#error "MULTI_OBJ_DEMO_COMBINED_MODEL_MGK is not defined"
#endif
#ifndef MULTI_OBJ_DEMO_IMAGE_NV12
#error "MULTI_OBJ_DEMO_IMAGE_NV12 is not defined"
#endif
#if defined(MULTI_OBJ_DEMO_FROM_SD)
#error "Full pipeline sample requires embedded image and MGK resources"
#endif

IM_INCBIN(multi_obj_demo_combined_model, MULTI_OBJ_DEMO_COMBINED_MODEL_MGK);
IM_INCBIN(multi_obj_demo_image, MULTI_OBJ_DEMO_IMAGE_NV12);

static void *g_combined_model_bin;
static void *g_person_network_handle;
static void *g_gesture_network_handle;
static void *g_reid_network_handle;
static void *g_reid_output_tensor;
static uint32_t g_reid_feature_words[MULTI_OBJ_DEMO_REID_FEATURE_WORDS];
static int g_reid_feature_bytes;
static bool g_reid_feature_valid;
static unsigned g_person_inference_runs;
static unsigned g_person_inference_failures;
static unsigned g_gesture_inference_runs;
static unsigned g_gesture_inference_failures;
static unsigned g_reid_feature_runs;
static unsigned g_reid_feature_failures;
static multiobjectdet_param_output_t g_last_person_result;
static multiobjectdet_param_output_t g_last_gesture_result;
static bool g_last_person_result_valid;
static bool g_last_gesture_result_valid;

extern int __real_uranus_network_run(void *handle);
extern int __real_uranus_network_load_multi(
    void **network_out, int *network_count, void *model, void *config);
extern int __real_uranus_network_get_output_by_idx(
    void *handle, int output_index, void *tensor);
extern int __real_get_tensor_bytes_size(void *tensor);
extern void *tensor_vdata(void *tensor);

int __wrap_uranus_network_load_multi(
    void **network_out, int *network_count, void *model, void *config)
{
    int ret = __real_uranus_network_load_multi(
        network_out, network_count, model, config);
    void **handles = network_out != NULL ? *network_out : NULL;

    if (ret == 0 && handles != NULL && network_count != NULL &&
        *network_count == 3) {
        g_reid_network_handle = handles[0];
        g_person_network_handle = handles[1];
        g_gesture_network_handle = handles[2];
    } else {
        printf("[ALGORITHM_RESULT] combined model load failed ret=%d\n", ret);
    }
    return ret;
}

int __wrap_uranus_network_run(void *handle)
{
    int ret = __real_uranus_network_run(handle);

    if (g_person_network_handle != NULL &&
        handle == g_person_network_handle) {
        if (ret == 0) {
            g_person_inference_runs++;
        } else {
            g_person_inference_failures++;
        }
    } else if (g_gesture_network_handle != NULL &&
               handle == g_gesture_network_handle) {
        if (ret == 0) {
            g_gesture_inference_runs++;
        } else {
            g_gesture_inference_failures++;
        }
    } else if (g_reid_network_handle != NULL &&
               handle == g_reid_network_handle) {
        if (ret == 0) {
            g_reid_feature_runs++;
        } else {
            g_reid_feature_failures++;
        }
    }
    return ret;
}

int __wrap_uranus_network_get_output_by_idx(
    void *handle, int output_index, void *tensor)
{
    int ret = __real_uranus_network_get_output_by_idx(
        handle, output_index, tensor);

    if (ret == 0 && g_reid_network_handle != NULL &&
        handle == g_reid_network_handle) {
        g_reid_output_tensor = tensor;
    }
    return ret;
}

int __wrap_get_tensor_bytes_size(void *tensor)
{
    int bytes = __real_get_tensor_bytes_size(tensor);

    if (tensor != NULL && tensor == g_reid_output_tensor &&
        bytes >= (int)MULTI_OBJ_DEMO_REID_FEATURE_BYTES) {
        memcpy(g_reid_feature_words, tensor_vdata(tensor),
               sizeof(g_reid_feature_words));
        g_reid_feature_bytes = bytes;
        g_reid_feature_valid = true;
    }
    return bytes;
}

static void multi_obj_demo_reset_inference_stats(void)
{
    g_reid_output_tensor = NULL;
    g_reid_feature_bytes = 0;
    g_reid_feature_valid = false;
    g_person_inference_runs = 0U;
    g_person_inference_failures = 0U;
    g_gesture_inference_runs = 0U;
    g_gesture_inference_failures = 0U;
    g_reid_feature_runs = 0U;
    g_reid_feature_failures = 0U;
    g_last_person_result_valid = false;
    g_last_gesture_result_valid = false;
    memset(g_reid_feature_words, 0, sizeof(g_reid_feature_words));
    memset(&g_last_person_result, 0, sizeof(g_last_person_result));
    memset(&g_last_gesture_result, 0, sizeof(g_last_gesture_result));
}

static void multi_obj_demo_reset_init_state(void)
{
    g_person_network_handle = NULL;
    g_gesture_network_handle = NULL;
    g_reid_network_handle = NULL;
    multi_obj_demo_reset_inference_stats();
}

static void *multi_obj_demo_malloc_aligned(size_t size, size_t alignment)
{
    void *raw;
    void *aligned;

    raw = malloc(size + alignment - 1U + sizeof(void *));
    if (raw == NULL) {
        return NULL;
    }
    memset(raw, 0, size + alignment - 1U + sizeof(void *));
    aligned = (void *)(((uintptr_t)raw + sizeof(void *) + alignment - 1U) &
                       ~((uintptr_t)alignment - 1U));
    ((void **)aligned)[-1] = raw;
    return aligned;
}

static void multi_obj_demo_free_aligned(void *aligned)
{
    if (aligned != NULL) {
        free(((void **)aligned)[-1]);
    }
}

static void *multi_obj_demo_copy_model(const uint8_t *data, uint32_t size)
{
    void *copy = multi_obj_demo_malloc_aligned(size, 64U);

    if (copy == NULL) {
        printf("[ALGORITHM_RESULT] model allocation failed size=%u\n",
               (unsigned)size);
        return NULL;
    }
    memcpy(copy, data, size);
    return copy;
}

static const char *multi_obj_demo_model_status(unsigned runs,
                                                unsigned failures)
{
    if (failures > 0U) {
        return "failed";
    }
    return runs > 0U ? "success" : "not_run";
}

static void multi_obj_demo_print_person_result(void)
{
    const multiobjectdet_param_output_t *result = &g_last_person_result;
    int i;

    if (!g_last_person_result_valid) {
        printf("[ALGORITHM_RESULT] personDet result=not_available\n");
        return;
    }

    for (i = 0; i < result->headperson_count &&
                i < NUM_OF_MULTIOBJECTS; ++i) {
        const headperson_info *pair = &result->headperson[i];
        const IVSRect *person_box = &pair->person.show_box;
        const IVSRect *head_box = &pair->head.show_box;

        printf("[ALGORITHM_RESULT] person[%d] "
               "person_box=[%d,%d,%d,%d] "
               "head_box=[%d,%d,%d,%d] "
               "class(person/head)=%d/%d "
               "confidence(person/head)=%.4f/%.4f "
               "track_id(person/head)=%d/%d "
               "bind_id(person/head)=%d/%d p_track_id=%d\n",
               i,
               person_box->ul.x, person_box->ul.y,
               person_box->br.x, person_box->br.y,
               head_box->ul.x, head_box->ul.y,
               head_box->br.x, head_box->br.y,
               pair->person.class_id, pair->head.class_id,
               pair->person.confidence, pair->head.confidence,
               pair->person.track_id, pair->head.track_id,
               pair->person.bind_id, pair->head.bind_id,
               pair->p_track_id);
    }

    if (result->headperson_count > 0) {
        return;
    }

    for (i = 0; i < result->count && i < NUM_OF_MULTIOBJECTS; ++i) {
        const multiobject_info *object = &result->multiobject[i];
        const IVSRect *box = &object->show_box;

        printf("[ALGORITHM_RESULT] person.det[%d] "
               "box=[%d,%d,%d,%d] class=%d confidence=%.4f "
               "track_id=%d bind_id=%d\n",
               i, box->ul.x, box->ul.y, box->br.x, box->br.y,
               object->class_id, object->confidence,
               object->track_id, object->bind_id);
    }
}

static void multi_obj_demo_print_reid_result(void)
{
    const uint8_t *raw = (const uint8_t *)g_reid_feature_words;
    unsigned long byte_sum = 0UL;
    int i;

    if (!g_reid_feature_valid ||
        g_reid_feature_bytes < (int)MULTI_OBJ_DEMO_REID_FEATURE_BYTES) {
        printf("[ALGORITHM_RESULT] ReID feature=not_available\n");
        return;
    }

    for (i = 0; i < (int)MULTI_OBJ_DEMO_REID_FEATURE_BYTES; ++i) {
        byte_sum += raw[i];
    }

    printf("[ALGORITHM_RESULT] ReID print_sum=%lu\n", byte_sum);
}

static void multi_obj_demo_print_gesture_result(void)
{
    const multiobjectdet_param_output_t *result = &g_last_gesture_result;
    int i;

    if (!g_last_gesture_result_valid) {
        printf("[ALGORITHM_RESULT] gestureDet result=not_available\n");
        return;
    }

    for (i = 0; i < result->count && i < NUM_OF_MULTIOBJECTS; ++i) {
        const multiobject_info *object = &result->multiobject[i];
        const IVSRect *box = &object->show_box;

        printf("[ALGORITHM_RESULT] gesture[%d] "
               "box=[%d,%d,%d,%d] class=%d confidence=%.4f\n",
               i, box->ul.x, box->ul.y, box->br.x, box->br.y,
               object->class_id, object->confidence);
    }
}

static void multi_obj_demo_print_inference_result(
    unsigned init_count,
    unsigned inference_count)
{
    multi_obj_demo_print_person_result();
    multi_obj_demo_print_reid_result();
    multi_obj_demo_print_gesture_result();

    printf("[ALGORITHM_RESULT] model_status "
           "personDet=%s(runs=%u failures=%u) "
           "ReID=%s(runs=%u failures=%u) "
           "gestureDet=%s(runs=%u failures=%u)\n",
           multi_obj_demo_model_status(
               g_person_inference_runs, g_person_inference_failures),
           g_person_inference_runs, g_person_inference_failures,
           multi_obj_demo_model_status(
               g_reid_feature_runs, g_reid_feature_failures),
           g_reid_feature_runs, g_reid_feature_failures,
           multi_obj_demo_model_status(
               g_gesture_inference_runs, g_gesture_inference_failures),
           g_gesture_inference_runs, g_gesture_inference_failures);
    printf("algorithm_init_count:%u;algorithm_inference_count:%u\n",
           init_count, inference_count);
}

static int multi_obj_demo_start_model(int model_kind,
                                      IMPIVSInterface **interface)
{
    multiobjectdet_param_input_t param;
    size_t model_size;
    int i;
    int ret;

    memset(&param, 0, sizeof(param));
    param.frameInfo.width = MULTI_OBJ_DEMO_IMAGE_WIDTH;
    param.frameInfo.height = MULTI_OBJ_DEMO_IMAGE_HEIGHT;
    param.max_multiobject_box = 32;
    param.check_model = false;
    param.detdist = -1;
    param.switch_track = true;
    param.track_lifecycle = 30;
    param.track_hist_count = 10;
    param.observation_period = 5;
    param.active_count = 2;
    param.ptime = false;
    param.switch_stop_det = false;
    param.fast_update_params = false;
    param.hotmap = false;
    param.enable_perm = false;
    param.reid_target_topk =
        model_kind == MULTI_OBJ_DEMO_MODEL_PERSON ? 3 : 0;
    for (i = 0; i < MAX_CLASSES; ++i) {
        param.sense[i] = 0.3f;
    }

    model_size = multi_obj_demo_combined_modelSize;
    param.model_type = model_kind == MULTI_OBJ_DEMO_MODEL_PERSON ?
        "personDet" : "gestureDet";
    param.det_size =
        model_kind == MULTI_OBJ_DEMO_MODEL_PERSON ? 320 : 160;

    if (g_combined_model_bin == NULL) {
        g_combined_model_bin = multi_obj_demo_copy_model(
            multi_obj_demo_combined_modelData, model_size);
    }
    if (g_combined_model_bin == NULL) {
        return -1;
    }
    param.model_path[0] = (const char *)g_combined_model_bin;
    param.model_path[1] = (const char *)g_combined_model_bin;
    param.model_size = model_size;

    if (model_kind == MULTI_OBJ_DEMO_MODEL_PERSON) {
        param.person_reid_model_path = NULL;
        param.person_reid_model_paddr = NULL;
        param.person_reid_model_size = 0;
    }

    *interface = MultiobjectDetInterfaceInit(&param);
    if (*interface == NULL) {
        printf("[ALGORITHM_RESULT] MultiobjectDetInterfaceInit failed: %s\n",
               param.model_type);
        return -1;
    }
    ret = (*interface)->init(*interface);
    if (ret < 0) {
        printf("[ALGORITHM_RESULT] interface init failed: %s ret=%d\n",
               param.model_type, ret);
        MultiobjectDetInterfaceExit(*interface);
        *interface = NULL;
        return ret;
    }
    return ret;
}

static void multi_obj_demo_stop_model(IMPIVSInterface *interface)
{
    if (interface != NULL) {
        interface->exit(interface);
        MultiobjectDetInterfaceExit(interface);
    }
}

static void multi_obj_demo_release_models(void)
{
    multi_obj_demo_free_aligned(g_combined_model_bin);
    g_combined_model_bin = NULL;
}

static int multi_obj_demo_run_person_frame(
    IMPIVSInterface *person_interface,
    IVSFrame *frame,
    multi_obj_det_roi_t *roi)
{
    multiobjectdet_param_output_t *result = NULL;
    bool has_roi;
    int ret;

    ret = person_interface->preProcessSync(person_interface, frame);
    if (ret < 0) {
        return ret;
    }
    ret = person_interface->processAsync(person_interface, frame);
    if (ret < 0) {
        return ret;
    }
    ret = person_interface->getResult(person_interface, (void **)&result);
    if ((ret < 0) || (result == NULL)) {
        return ret < 0 ? ret : -1;
    }

    g_last_person_result = *result;
    g_last_person_result_valid = true;
    has_roi = multi_obj_det_roi_select(result, frame->width, frame->height,
                                       roi);
    ret = person_interface->releaseResult(person_interface,
                                          (void **)&result);
    if (ret < 0) {
        return ret;
    }
    return has_roi ? 1 : 0;
}

static int multi_obj_demo_update_gesture_roi(
    IMPIVSInterface *gesture_interface,
    const multi_obj_det_roi_t *roi,
    int32_t frame_index)
{
    multiobjectdet_param_input_t param;
    int ret;

    memset(&param, 0, sizeof(param));
    ret = gesture_interface->getParam(gesture_interface, &param);
    if (ret < 0) {
        printf("[ALGORITHM_RESULT] frame=%ld getParam failed ret=%d\n",
               (long)frame_index, ret);
        return ret;
    }

    param.box[0] = roi->box.ul.x;
    param.box[1] = roi->box.ul.y;
    param.box[2] = roi->box.br.x;
    param.box[3] = roi->box.br.y;
    param.fast_update_params = true;
    ret = gesture_interface->setParam(gesture_interface, &param);
    if (ret < 0) {
        printf("[ALGORITHM_RESULT] frame=%ld setParam failed ret=%d\n",
               (long)frame_index, ret);
        return ret;
    }
    return 0;
}

static int multi_obj_demo_run_gesture_frame(
    IMPIVSInterface *gesture_interface,
    IVSFrame *frame)
{
    multiobjectdet_param_output_t *result = NULL;
    int ret;

    ret = gesture_interface->preProcessSync(gesture_interface, frame);
    if (ret < 0) {
        return ret;
    }
    ret = gesture_interface->processAsync(gesture_interface, frame);
    if (ret < 0) {
        return ret;
    }
    ret = gesture_interface->getResult(gesture_interface, (void **)&result);
    if ((ret < 0) || (result == NULL)) {
        return ret < 0 ? ret : -1;
    }

    g_last_gesture_result = *result;
    g_last_gesture_result_valid = true;
    return gesture_interface->releaseResult(gesture_interface,
                                            (void **)&result);
}

static int multi_obj_demo_run_full_pipeline(
    IMPIVSInterface *person_interface,
    IMPIVSInterface *gesture_interface,
    IVSFrame *frame)
{
    multi_obj_det_roi_t roi;
    int person_ret;
    int ret;

    person_ret = multi_obj_demo_run_person_frame(person_interface, frame, &roi);
    if (person_ret < 0) {
        return person_ret;
    }
    if (person_ret == 0) {
        return 0;
    }

    ret = multi_obj_demo_update_gesture_roi(gesture_interface, &roi,
                                             frame->index);
    if (ret < 0) {
        return ret;
    }
    return multi_obj_demo_run_gesture_frame(gesture_interface, frame);
}

static int multi_obj_demo_run_inference_batch(
    IMPIVSInterface *person_interface,
    IMPIVSInterface *gesture_interface,
    uint8_t *image,
    unsigned reinit_index,
    unsigned inference_index)
{
    IVSFrame frame;
    unsigned frame_index;
    int ret;

    memset(&frame, 0, sizeof(frame));
    frame.sensor_index = 0;
    frame.data = image;
    frame.width = MULTI_OBJ_DEMO_IMAGE_WIDTH;
    frame.height = MULTI_OBJ_DEMO_IMAGE_HEIGHT;
    frame.pixfmt = MULTI_OBJ_DEMO_PIXFMT_NV12;
    multi_obj_demo_reset_inference_stats();

    for (frame_index = 0U; frame_index < MULTI_OBJ_DEMO_TRACK_FRAMES;
         ++frame_index) {
        frame.index = (int32_t)(
            inference_index * MULTI_OBJ_DEMO_TRACK_FRAMES + frame_index);
        frame.timeStamp = (int64_t)sys_time_get_us();
        ret = multi_obj_demo_run_full_pipeline(
            person_interface, gesture_interface, &frame);
        if (ret < 0) {
            printf("[ALGORITHM_RESULT] pipeline failed reinit=%u "
                   "inference=%u frame=%u ret=%d\n",
                   reinit_index + 1U, inference_index + 1U,
                   frame_index, ret);
            return ret;
        }

        if (frame_index + 1U < MULTI_OBJ_DEMO_TRACK_FRAMES) {
            vTaskDelay(pdMS_TO_TICKS(MULTI_OBJ_DEMO_TRACK_FRAME_DELAY_MS));
        }
    }

    multi_obj_demo_print_inference_result(
        reinit_index + 1U, inference_index + 1U);
    return 0;
}

static void multi_obj_demo_full_pipeline_thread(void *arg)
{
    IMPIVSInterface *person_interface = NULL;
    IMPIVSInterface *gesture_interface = NULL;
    uint8_t *image = NULL;
    bool tnpu_ready = false;
    uint32_t library_version;
    unsigned reinit_index;
    int overall_ret = 0;
    int ret;

    (void)arg;
    printf("[ALGORITHM_RESULT] algorithm_start\n");
    library_version = multiobjectdet_get_version_info();
    if (library_version != MULTIOBJECTDET_VERSION_NUM) {
        printf("[ALGORITHM_RESULT] version mismatch header=%08x library=%08x\n",
               (unsigned)MULTIOBJECTDET_VERSION_NUM,
               (unsigned)library_version);
        overall_ret = -1;
        goto cleanup;
    }

    (void)arch_enable_fpu();
    (void)arch_enable_ingenic_aie_vector();
    if (tnpu_init() != 0) {
        printf("[ALGORITHM_RESULT] tnpu_init failed\n");
        overall_ret = -1;
        goto cleanup;
    }
    tnpu_ready = true;

    if (multi_obj_demo_imageSize != MULTI_OBJ_DEMO_IMAGE_SIZE) {
        printf("[ALGORITHM_RESULT] invalid image size: %u expected=%u\n",
               (unsigned)multi_obj_demo_imageSize,
               (unsigned)MULTI_OBJ_DEMO_IMAGE_SIZE);
        overall_ret = -1;
        goto cleanup;
    }

    image = multi_obj_demo_malloc_aligned(MULTI_OBJ_DEMO_IMAGE_SIZE, 64U);
    if (image == NULL) {
        printf("[ALGORITHM_RESULT] image allocation failed\n");
        overall_ret = -1;
        goto cleanup;
    }
    memcpy(image, multi_obj_demo_imageData, MULTI_OBJ_DEMO_IMAGE_SIZE);

    for (reinit_index = 0U;
         reinit_index < MULTI_OBJ_DEMO_REINIT_REPEAT_COUNT;
         ++reinit_index) {
        unsigned inference_index;

        multi_obj_demo_reset_init_state();
        person_interface = NULL;
        gesture_interface = NULL;
        ret = multi_obj_demo_start_model(
            MULTI_OBJ_DEMO_MODEL_PERSON, &person_interface);
        if (ret < 0) {
            overall_ret = ret;
            goto cycle_cleanup;
        }
        ret = multi_obj_demo_start_model(
            MULTI_OBJ_DEMO_MODEL_GESTURE, &gesture_interface);
        if (ret < 0) {
            overall_ret = ret;
            goto cycle_cleanup;
        }

        for (inference_index = 0U;
             inference_index < MULTI_OBJ_DEMO_INFERENCE_REPEAT_COUNT;
             ++inference_index) {
            ret = multi_obj_demo_run_inference_batch(
                person_interface, gesture_interface, image,
                reinit_index, inference_index);
            if (ret < 0) {
                overall_ret = ret;
                break;
            }
        }

cycle_cleanup:
        multi_obj_demo_stop_model(gesture_interface);
        multi_obj_demo_stop_model(person_interface);
        multi_obj_demo_release_models();
        person_interface = NULL;
        gesture_interface = NULL;
        if (overall_ret < 0) {
            break;
        }
    }

cleanup:
    multi_obj_demo_stop_model(gesture_interface);
    multi_obj_demo_stop_model(person_interface);
    multi_obj_demo_release_models();
    multi_obj_demo_free_aligned(image);
    if (tnpu_ready) {
        tnpu_deinit();
    }
    if (overall_ret < 0) {
        printf("[ALGORITHM_RESULT] algorithm_end ret=%d\n", overall_ret);
    } else {
        printf("[ALGORITHM_RESULT] algorithm_end ret=0\n");
    }
}

int multi_obj_det_sample_start(void)
{
    if (os_thread_create("multiobj full", MULTI_OBJ_DEMO_THREAD_STACK,
                      multi_obj_demo_full_pipeline_thread, NULL) == NULL) {
        printf("[ALGORITHM_RESULT] create thread failed\n");
        return 1;
    }
    return 0;
}

/*
 * Compatibility for prebuilt algorithm libraries built against the old SDK.
 * New SDK uses os_msleep().
 */
void msleep(unsigned int msec)
{
    os_msleep(msec);
}
