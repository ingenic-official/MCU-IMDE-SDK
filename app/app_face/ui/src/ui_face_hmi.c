#include "ui_face_hmi.h"
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "hmi_service.h"
#include "face_types.h"         /* im_face_message_t / im_face_cmd_t */
#include "ui_face_reg.h"        /* face_reg_success_cb() */
#include "ui_video.h"           /* update_face_status_toast() */
#include "ui_face_jpeginfo.h"   /* im_ui_face_jpeginfo_hmi_register() */

/**
 * @brief Unified UI handler for face messages (dispatched by HMI, runs on the HMI thread)
 * @param msg HMI message: cmd values in im_face_cmd_t, payload is im_face_message_t, may be NULL
 */
static void im_ui_face_msg_handler(const im_hmi_msg_t *msg)
{
    const im_face_message_t *payload = NULL;

    if (msg == NULL) {
        IM_LOGE("face msg is NULL\n");
        return;
    }

    if (msg->data != NULL && msg->len >= sizeof(im_face_message_t)) {
        payload = (const im_face_message_t *)msg->data;
    }

    if (msg->cmd == IM_FACE_CMD_SEND_FEAT) {
        /* The registration result must carry the feature vector */
        if (payload == NULL) {
            IM_LOGE("face feat msg payload invalid, len: %u\n", (unsigned int)msg->len);
            return;
        }
        /* HMI dispatch runs outside the LVGL task. */
        lv_port_lvgl_mutex_lock();
        face_reg_success_cb(*payload);
        lv_port_lvgl_mutex_unlock();
        return;
    }

    /* Status toasts */
    update_face_status_toast((im_face_cmd_t)msg->cmd, payload);
}

/**
 * @brief Register all UI-side HMI handlers of the face APP (service -> UI direction)
 *
 * Must be called before im_face_app_start(): the service may send messages once it starts.
 *
 * @return 0 on success, -1 on failure
 */
int im_ui_face_hmi_register(void)
{
    int ret = 0;

    /* IM_HMI_TYPE_FACE: registration result + status toasts */
    ret |= im_hmi_register_ui_handler(IM_HMI_TYPE_FACE, im_ui_face_msg_handler, "ui_face");

    /* IM_HMI_TYPE_FACE_JPEGINFO: results of capture save/query/delete */
    ret |= im_ui_face_jpeginfo_hmi_register();

    /* Add new business registrations here: ret |= im_ui_xxx_hmi_register(); */

    return ret;
}
