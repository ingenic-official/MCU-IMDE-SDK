#include <errno.h>
#include <string.h>
#include <stdio.h>
#include "im_log.h"
#include "ivs_common.h"
#include "face_app.h"
#include "face_display.h"
#include "face_reg_core.h"
#include "face_reg_camera.h"
#include "face_alg.h"
#include "face_ae.h"
#include "face_internal.h"
#include "im_face_cfg.h"

static bool g_face_reg_camera_active = false;

int im_face_reg_camera_begin(void)
{
    int ret;

    if (g_face_reg_camera_active) {
        return -EBUSY;
    }

    ret = im_face_reg_begin();
    if (ret < 0) {
        return ret;
    }

    g_face_reg_camera_active = true;
    return 0;
}

int im_face_reg_camera_cancel(void)
{
    if (g_face_reg_camera_active) {
        g_face_reg_camera_active = false;
        im_face_reg_end();
    }

    return 0;
}

bool im_face_reg_camera_active(void)
{
    return g_face_reg_camera_active;
}

int im_face_reg_camera_handle_frame(const im_vf_image_t *frame)
{
    IVSFrame sframe;
    IMPIVSInterface *interface = im_face_alg_get_interface();
    rec_handle_t *rec_handle = im_face_alg_get_rec_handle();
    facecap_param_output_t *result = NULL;
    int ret = -1;
    int max_area = 0;
    int face_index = -1;
    im_vf_osd_box_t face_box = {0};

    if (!g_face_reg_camera_active) {
        IM_LOGE("camera reg is not active, skip handling frame\n");
        return 0;
    }

    if (!frame || !interface || !rec_handle) {
        IM_LOGE("invalid parameters\n");
        return -1;
    }

    /* im_vf_image_t -> IVSFrame, used by the algorithm */
    im_face_img_convert_ivs(frame, &sframe);
    sframe.sensor_index = FACE_RGB_CAMERA_INDEX;

    ret = im_face_alg_detect(interface, &sframe, (void **)&result);
    if (ret < 0) {
        IM_LOGE("face det error, ret:%d\n", ret);
        return -1;
    }

    facecap_param_output_t *r = (facecap_param_output_t *)result;
    for (int i = 0; i < r->count; ++i) {
        int current_area;

        /* Head boxes must not enter the registration, AE or face feature flow. */
        if (r->face[i].class_id != 0) {
            continue;
        }

        if (!r->face[i].face_state_quality) {
            IM_LOGI("face quality is bad!, face_state_quality:%d pose:%f,%f,%f blur:%f confidence:%f \n",
                     r->face[i].face_state_quality, r->face[i].face_pose_res.pitch, r->face[i].face_pose_res.yaw,
                     r->face[i].face_pose_res.roll, r->face[i].blur_score, r->face[i].confidence);
            continue;
        }

        face_box.x = r->face[i].show_box.ul.x;
        face_box.y = r->face[i].show_box.ul.y;
        face_box.width = r->face[i].show_box.br.x - r->face[i].show_box.ul.x;
        face_box.height = r->face[i].show_box.br.y - r->face[i].show_box.ul.y;
        face_box.color = IM_VF_OSD_COLOR_BLUE;
        face_box.valid = im_face_display_is_target_visible(IM_FACE_DISPLAY_SOURCE_RGB,
                                                              face_box.x,
                                                              face_box.y,
                                                              face_box.width,
                                                              face_box.height);
        if (!face_box.valid) {
            continue;
        }

        current_area = face_box.width * face_box.height;
        if (current_area > max_area) {
            max_area = current_area;
            face_index = i;
        }
    }

    /* The AE switch is the face parameter's own value and im_face_ae_process() returns early
     * when it is off, so every frame is offered to the wrapper, which decides whether to meter. */
    if (face_index != -1) {
        im_face_ae_process(frame, &r->face[face_index].show_box,IM_FACE_AE_TARGET_FACE);
    } else {
        im_face_ae_process(frame, NULL, IM_FACE_AE_TARGET_NONE);
    }

    if (face_index != -1) {
        fr_core_feature_t fr_output = {0};
        im_feature_data exist_feature = {0};
        im_hmi_msg_t data = {0};
        /* Copied by the send API (free_cb == NULL): no pool block to borrow. */
        im_face_message_t face_reg_feedback_payload = {0};

        /* Run the checks that may return early first so a bad frame sends nothing */
        if (r->face[face_index].confidence < FACE_REG_CONF_TH || r->face[face_index].blur_score < FACE_REG_BLUR_TH ||
            r->face[face_index].face_pose_res.yaw > FACE_REG_YAW_TH || r->face[face_index].face_pose_res.pitch > FACE_REG_PITCH_TH ||
            r->face[face_index].face_pose_res.roll > FACE_REG_ROLL_TH) {
            IM_LOGI("face is not good!, face_state_quality:%d pose:%f,%f,%f blur:%f confidence:%f \n",
                     r->face[face_index].face_state_quality, r->face[face_index].face_pose_res.pitch, r->face[face_index].face_pose_res.yaw,
                     r->face[face_index].face_pose_res.roll, r->face[face_index].blur_score, r->face[face_index].confidence);
            interface->releaseResult(interface, (void **)&result);
            return -1;
        }

        ret = im_face_alg_feature(rec_handle, r->face[face_index], sframe.data, &fr_output);
        if (ret < 0) {
            interface->releaseResult(interface, (void **)&result);
            return ret;
        }

        if (im_face_reg_find_duplicate(fr_output.emb, &exist_feature)) {
            data.msg_type = IM_HMI_TYPE_FACE;
            data.cmd = IM_FACE_CMD_STATUS_REG_DUP;
            face_reg_feedback_payload.sucess = false;
            snprintf(face_reg_feedback_payload.name,
                     sizeof(face_reg_feedback_payload.name),
                     "  id:%lu,name:%s",
                     exist_feature.header.id,
                     exist_feature.header.name);
            data.data = &face_reg_feedback_payload;
            data.len = sizeof(face_reg_feedback_payload);
            im_face_app_send_ui_msg(data);
            im_face_reg_camera_cancel();
            im_face_app_set_mode(IM_FACE_IDLE_MODE);
        } else {
            data.msg_type = IM_HMI_TYPE_FACE;
            data.cmd = IM_FACE_CMD_SEND_FEAT;
            face_reg_feedback_payload.mode = IM_FACE_IDLE_MODE;
            memcpy(face_reg_feedback_payload.feat, fr_output.emb, sizeof(fr_output.emb));
            data.data = &face_reg_feedback_payload;
            data.len = sizeof(face_reg_feedback_payload);
            im_face_app_send_ui_msg(data);
            im_face_app_set_mode(IM_FACE_IDLE_MODE);
        }
    }

    ret = interface->releaseResult(interface, (void **)&result);
    if (ret < 0) {
        IM_LOGE("releaseResult error\n");
    }

    return ret;
}
