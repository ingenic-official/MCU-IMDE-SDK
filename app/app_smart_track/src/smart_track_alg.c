#include <stdlib.h>
#include <string.h>
#include "im_log.h"
#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "ivs_interface.h"
#include "smart_track_alg.h"
#include "time_statistics.h"

#define JZ_REID_DET_NUM 3 /* reid模型处理人数 */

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

int jz_smart_track_alg_init(int grp_num, int chn_num, IMPIVSInterface **interface, model_type type)
{
    int ret = 0;
    int i;
    multiobjectdet_param_input_t param;

    (void)grp_num;
    (void)chn_num;

    /* The TNPU core is already up: app_board_init() owns that service for the firmware
     * lifetime, before any algorithm loads a model. */
    if (multiobjectdet_get_version_info() != MULTIOBJECTDET_VERSION_NUM) {
        IM_LOGE("multiobjectdet version mismatch: lib=0x%08x header=0x%08x\n",
                (unsigned)multiobjectdet_get_version_info(), (unsigned)MULTIOBJECTDET_VERSION_NUM);
        return -1;
    }

    memset(&param, 0, sizeof(multiobjectdet_param_input_t));
    param.frameInfo.width = 640;
    param.frameInfo.height = 480;

    param.skip_num = 0;
    param.max_multiobject_box = 16;

    for (i = 0; i < 20; i++) {
        param.sense[i] = 0.75;
    }

    param.detdist = -1;
    param.det_size = type == MODEL_TYPE_PERSON_DET ? 320 : 160;
    param.enable_det_data = false;
    if (type == MODEL_TYPE_GESTURE_DET) {
        param.box[0] = 0;
        param.box[1] = 0;
        param.box[2] = 100;
        param.box[3] = 100;
    }
    param.switch_track = true;
    param.track_move_filter = false;
    if (param.track_move_filter) {
        param.track_move_iou = 0.7;
        param.track_move_ids_size = 1;
        param.track_move_ids[0] = 0;
    }
    if (param.switch_track || param.track_move_filter) {
        param.track_lifecycle = 30;
        param.track_hist_count = 3;
        param.active_count = 2;
    }

    param.enable_move = true;
    param.open_move_filter = false;
    param.enable_move_grid = false;
    if (param.enable_move || param.open_move_filter || param.enable_move_grid) {
        param.sensor_size = 1;
        param.move_det_size = 320;
        param.move_sense = 2;
        param.move_min_h = 20;
        param.move_min_w = 20;
        param.move_sldwin_size = 4;
        param.move_ids_size = 0;
        if (param.move_det_size == 320) {
            param.move_sense = 5;
            param.move_min_h = 10;
            param.move_min_w = 10;
            param.move_sldwin_size = 2;
        }
    }
    if (param.enable_move_grid) {
        param.det_w = 100;
        param.det_h = 100;
    }

    param.observation_period = 5;
    /* One combined MGK (ReID + personDet + gestureDet) backs both interfaces; the
     * sub-network is selected by model_type. MD5 checking is skipped: the fs image is
     * staged from the algorithm pack, and the check would re-read 812 KB per init. */
    param.check_model = false;
    param.model_path[0] = JZ_MULTI_OBJ_MODEL_PATH;
    param.model_size = 0; /* 0 selects file mode: model_path[0] is a path. */
    param.model_type = type == MODEL_TYPE_PERSON_DET ? JZ_PERSON_DET_MODEL_TYPE : JZ_GESTURE_DET_MODEL_TYPE;
    param.person_reid_model_path = NULL; /* Deprecated; must be NULL in combined-MGK mode. */
    param.reid_target_topk = type == MODEL_TYPE_PERSON_DET ? JZ_REID_DET_NUM : 0;

    param.ptime = false;
    param.switch_stop_det = false;
    param.fast_update_params = false;

    param.hotmap = false;
    if (param.hotmap) {
        param.hot_w = 60;
        param.hot_h = 34;
    }

    param.enable_perm = false;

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

    return 0;
}

int jz_smart_track_alg_uninit(int chn_num, IMPIVSInterface *interface)
{
    (void)chn_num;
    interface->exit(interface);
    MultiobjectDetInterfaceExit(interface);

    return 0;
}
