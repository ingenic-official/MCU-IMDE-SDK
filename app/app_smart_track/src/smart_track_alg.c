#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "im_config.h"
#include "im_log.h"
#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "ivs_interface.h"
#include "smart_track_alg.h"
#include "time_statistics.h"
#include "v1_cpu.h"
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
#include <sys/stat.h>
#include <sys/types.h>

#include "smart_track_model_loader.h"
#endif

#define JZ_REID_DET_NUM 3 /* reid模型处理人数 */

#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
/* Both interfaces borrow the same combined MGK. Its model data must remain
 * in RAM until both interfaces have exited. Calls are serialized
 * by the detection worker, including initialization, teardown and final release. */
static smart_track_model_buf_t g_smart_track_model;
static unsigned int g_model_interface_count;

extern int _mkdir(const char *path, mode_t mode);

/**
 * @brief Provide the mkdir entry required by the algorithm runtime.
 * @param path Directory path passed by the runtime.
 * @param mode Requested directory permissions.
 * @return -1 with the SDK unsupported error in the no-DFS product build.
 */
int __attribute__((weak)) mkdir(const char *path, mode_t mode)
{
    return _mkdir(path, mode);
}

static error_code_t smart_track_alg_load_model(void)
{
    error_code_t ret;

    if (g_smart_track_model.data != NULL) {
        return IM_OK;
    }

    ret = smart_track_model_flash_init();
    if (ret != IM_OK) {
        IM_LOGE("model flash init failed ret=%d\n", (int)ret);
        return ret;
    }

    ret = smart_track_model_load(SMART_TRACK_MODEL_NAME_COMBINED, &g_smart_track_model);
    if (ret != IM_OK) {
        IM_LOGE("model load failed ret=%d\n", (int)ret);
        smart_track_model_unload(&g_smart_track_model);
        return ret;
    }

    IM_LOGI("combined model loaded from flash: %lu bytes\n",
            (unsigned long)g_smart_track_model.size);

    return IM_OK;
}

void jz_smart_track_alg_flash_release(void)
{
    if (g_model_interface_count != 0U) {
        IM_LOGE("combined model still used by %u interfaces\n", g_model_interface_count);
        return;
    }

    smart_track_model_unload(&g_smart_track_model);
}
#endif

static void jz_person_set_param(IMPIVSInterface *person_interface, int tx, int ty, int motor_track_id)
{
    int ret = 0;
    multiobjectdet_param_input_t person_param;

    ret = person_interface->getParam(person_interface, &person_param);
    if (ret < 0) {
        IM_LOGE("person_interface->getParam failed\n");
        return;
    }

    person_param.fast_update_params = true;
    person_param.tx = tx;
    person_param.ty = ty;
    person_param.target_p_track_id = motor_track_id;

    ret = person_interface->setParam(person_interface, &person_param);
    if (ret < 0) {
        IM_LOGE("person_interface->setParam failed\n");
        return;
    }
}

static void jz_gesture_set_param(IMPIVSInterface *gesture_interface, multiobject_info *obj_info)
{
    int ret = 0;
    multiobjectdet_param_input_t gesture_param;

    ret = gesture_interface->getParam(gesture_interface, &gesture_param);
    if (ret < 0) {
        IM_LOGE("gesture_interface->getParam failed\n");
        return;
    }

    gesture_param.fast_update_params = true;
    gesture_param.box[0] = obj_info->show_box.ul.x;
    gesture_param.box[1] = obj_info->show_box.ul.y;
    gesture_param.box[2] = obj_info->show_box.br.x;
    gesture_param.box[3] = obj_info->show_box.br.y;

    ret = gesture_interface->setParam(gesture_interface, &gesture_param);
    if (ret < 0) {
        IM_LOGE("gesture_interface->setParam failed\n");
        return;
    }
}

int jz_smart_track_alg_run(IMPIVSInterface *interface, multiobject_info *obj_info, IVSFrame *frame,
                           void **result, model_type type, int frame_delta_pixels, int motor_track_id,
                           jz_smart_track_time_stats *time_stats)
{
    int ret = 0;

    if (type == MODEL_TYPE_PERSON_DET) {
        jz_person_set_param(interface, frame_delta_pixels, 0, motor_track_id);
        im_time_stats_start(time_stats->person_det);
    } else {
        jz_gesture_set_param(interface, obj_info);
        im_time_stats_start(time_stats->gesture_det);
    }

    ret = interface->preProcessSync(interface, frame);
    if (ret < 0) {
        IM_LOGE("preProcessSync_err\n");
        return -1;
    }

    ret = interface->processAsync(interface, frame);
    if (ret < 0) {
        IM_LOGE("processAsync_err\n");
        return -1;
    }

    ret = interface->getResult(interface, result);
    if (ret < 0) {
        IM_LOGE("getResult_err\n");
        return -1;
    }

    if (type == MODEL_TYPE_PERSON_DET) {
        im_time_stats_end(time_stats->person_det);
    } else {
        im_time_stats_end(time_stats->gesture_det);
    }

    return ret;
}

static void smart_track_alg_default_params(multiobjectdet_param_input_t *params, model_type type)
{
    int i;

    memset(params, 0, sizeof(*params));
    params->frameInfo.width = 640;
    params->frameInfo.height = 480;

    params->skip_num = 0;
    params->max_multiobject_box = 16;

    for (i = 0; i < 20; i++) {
        params->sense[i] = 0.75;
    }

    params->detdist = -1;
    params->det_size = type == MODEL_TYPE_PERSON_DET ? 320 : 160;
    params->enable_det_data = false;
    if (type == MODEL_TYPE_GESTURE_DET) {
        params->box[0] = 0;
        params->box[1] = 0;
        params->box[2] = 100;
        params->box[3] = 100;
    }
    params->switch_track = true;
    params->track_move_filter = false;
    if (params->track_move_filter) {
        params->track_move_iou = 0.7;
        params->track_move_ids_size = 1;
        params->track_move_ids[0] = 0;
    }
    if (params->switch_track || params->track_move_filter) {
        params->track_lifecycle = 30;
        params->track_hist_count = 3;
        params->active_count = 2;
    }

    params->enable_move = true;
    params->open_move_filter = false;
    params->enable_move_grid = false;
    if (params->enable_move || params->open_move_filter || params->enable_move_grid) {
        params->sensor_size = 1;
        params->move_det_size = 320;
        params->move_sense = 2;
        params->move_min_h = 20;
        params->move_min_w = 20;
        params->move_sldwin_size = 4;
        params->move_ids_size = 0;
        if (params->move_det_size == 320) {
            params->move_sense = 5;
            params->move_min_h = 10;
            params->move_min_w = 10;
            params->move_sldwin_size = 2;
        }
    }
    if (params->enable_move_grid) {
        params->det_w = 100;
        params->det_h = 100;
    }

    params->observation_period = 5;
    /* Match the combined-model sample. The product loader checks the MOBL CRC
     * once, so the algorithm need not check the same model again per interface. */
    params->check_model = false;
    params->model_type = type == MODEL_TYPE_PERSON_DET ?
                       JZ_PERSON_DET_MODEL_TYPE : JZ_GESTURE_DET_MODEL_TYPE;
    /* Separate ReID inputs are deprecated by the combined-MGK interface. */
    params->person_reid_model_path = NULL;
    params->person_reid_model_paddr = NULL;
    params->person_reid_model_size = 0U;
    params->reid_target_topk = type == MODEL_TYPE_PERSON_DET ? JZ_REID_DET_NUM : 0;

    params->ptime = false;
    params->switch_stop_det = false;
    params->fast_update_params = false;

    params->hotmap = false;
    if (params->hotmap) {
        params->hot_w = 60;
        params->hot_h = 34;
    }

    params->enable_perm = false;
}

int jz_smart_track_alg_init(int grp_num, int chn_num, IMPIVSInterface **interface, model_type type)
{
    int ret;
    multiobjectdet_param_input_t param;

    (void)grp_num;
    (void)chn_num;

    if (interface == NULL) {
        return -1;
    }
    *interface = NULL;
    if (type != MODEL_TYPE_PERSON_DET && type != MODEL_TYPE_GESTURE_DET) {
        return -1;
    }
    /* main() or the launcher owns TNPU startup, before model initialization. */
    if (multiobjectdet_get_version_info() != MULTIOBJECTDET_VERSION_NUM) {
        IM_LOGE("multiobjectdet version mismatch: lib=0x%08x header=0x%08x\n",
                (unsigned)multiobjectdet_get_version_info(), (unsigned)MULTIOBJECTDET_VERSION_NUM);
        return -1;
    }

    smart_track_alg_default_params(&param, type);
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
    if (smart_track_alg_load_model() != IM_OK) {
        return -1;
    }
    /* Identical AP virtual/physical addresses, as in the combined-MGK sample.
     * Both interface types receive the same complete buffer and size. */
    param.model_path[0] = (const char *)g_smart_track_model.data;
    param.model_path[1] = (const char *)g_smart_track_model.data;
    param.model_size = g_smart_track_model.size;
#else
    param.model_path[0] = JZ_MULTI_OBJ_MODEL_PATH;
    param.model_size = 0U;
#endif

    *interface = MultiobjectDetInterfaceInit(&param);
    if (*interface == NULL) {
        IM_LOGE("MultiobjectDetInterfaceInit failed\n");
        return -1;
    }
    ret = (*interface)->init(*interface);
    if (ret < 0) {
        IM_LOGE("interface_init error\n");
        MultiobjectDetInterfaceExit(*interface);
        *interface = NULL;
        return -1;
    }
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
    g_model_interface_count++;
#endif

    return 0;
}

int jz_smart_track_alg_uninit(int chn_num, IMPIVSInterface *interface)
{
    (void)chn_num;
    if (interface == NULL) {
        return -1;
    }
    interface->exit(interface);
    MultiobjectDetInterfaceExit(interface);
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
    if (g_model_interface_count != 0U) {
        g_model_interface_count--;
    }
#endif

    return 0;
}
