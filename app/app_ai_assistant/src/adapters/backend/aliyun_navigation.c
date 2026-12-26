/**
 * @file aliyun_navigation.c
 * @brief Adapt Aliyun application commands to HMI application requests.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "adapters/backend/ai_assistant_aliyun_navigation.h"
#include "ai_assistant.h"
#include "cJSON.h"
#include "c_mmi_cmd.h"
#include "c_mmi_cmd_application.h"
#include "c_mmi_cmd_camera.h"
#include "hmi_service.h"
#include "im_config.h"
#include "im_log.h"

static const struct {
    const char *name;
    va_hmi_app_id_t app_id;
} g_app_names[] = {
#ifdef CONFIG_APP_FACE
    {"人脸", VA_HMI_APP_ID_CAMERA}, {"人脸识别", VA_HMI_APP_ID_CAMERA},
    {"相机", VA_HMI_APP_ID_CAMERA}, {"Camera", VA_HMI_APP_ID_CAMERA},
#endif
#ifdef CONFIG_APP_AUDIO
    {"音频", VA_HMI_APP_ID_AUDIO}, {"Audio", VA_HMI_APP_ID_AUDIO},
#endif
#ifdef CONFIG_APPLICATION_SETTING_PAGE
    {"设置", VA_HMI_APP_ID_SETTINGS}, {"系统设置", VA_HMI_APP_ID_SETTINGS},
    {"Settings", VA_HMI_APP_ID_SETTINGS},
#endif
#ifdef CONFIG_APP_SMART_TRACK
    {"智能跟随", VA_HMI_APP_ID_SMART_TRACK}, {"智能追踪", VA_HMI_APP_ID_SMART_TRACK},
    {"智能跟踪", VA_HMI_APP_ID_SMART_TRACK}, {"Smart Track", VA_HMI_APP_ID_SMART_TRACK},
#endif
#ifdef CONFIG_APP_TTS
    {"朗读", VA_HMI_APP_ID_TTS}, {"文本朗读", VA_HMI_APP_ID_TTS},
    {"TTS", VA_HMI_APP_ID_TTS}, {"Text Reader", VA_HMI_APP_ID_TTS},
#endif
#ifdef CONFIG_APP_BT
    {"蓝牙", VA_HMI_APP_ID_BLUETOOTH}, {"蓝牙音频", VA_HMI_APP_ID_BLUETOOTH},
    {"Bluetooth", VA_HMI_APP_ID_BLUETOOTH},
#endif
#ifdef CONFIG_APP_CLOCK
    {"闹钟", VA_HMI_APP_ID_CLOCK}, {"Clock", VA_HMI_APP_ID_CLOCK},
#endif
#ifdef CONFIG_APP_WEATHER_TIME
    {"天气", VA_HMI_APP_ID_WEATHER_TIME}, {"Weather", VA_HMI_APP_ID_WEATHER_TIME},
#endif
    {NULL, VA_HMI_APP_ID_NONE},
};

static int32_t request_open_app(va_hmi_app_id_t app_id)
{
    im_hmi_msg_t msg = {0};
    va_hmi_open_app_payload_t payload = {
        .app_id = (uint32_t)app_id,
    };

    /* Pass the application request to the UI without changing pages here. */
    msg.msg_type = IM_HMI_TYPE_VOICE_ASSISTANT;
    msg.cmd = VA_HMI_UI_CMD_OPEN_APP;
    msg.data = &payload;
    msg.len = sizeof(payload);
    /* A NULL free_cb asks HMI to copy this stack payload into its pool. */
    if (!im_send_message_to_ui(msg)) {
        IM_LOGW("cannot queue open app: %u", (unsigned)app_id);
        return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t open_app_by_name(const char *name)
{
    size_t i;

    if (name == NULL) {
        return UTIL_ERR_FAIL;
    }
    for (i = 0; g_app_names[i].name != NULL; ++i) {
        if (strcmp(name, g_app_names[i].name) == 0) {
            return request_open_app(g_app_names[i].app_id);
        }
    }
    IM_LOGD("unsupported app name: %s", name);
    return UTIL_ERR_FAIL;
}

static int32_t aliyun_app_handle_application_command(uint32_t event, char *request_id,
                                                     void *param)
{
    (void)request_id;

    switch (event) {
    case C_MM_CMD_APP_OPEN_APP:
        if (param != NULL) {
            const c_mm_cmd_app_name_param_t *app = param;

            if (memchr(app->app_name, '\0', sizeof(app->app_name)) != NULL) {
                return open_app_by_name(app->app_name);
            }
        }
        break;
#ifdef CONFIG_APPLICATION_SETTING_PAGE
    case C_MM_CMD_APP_OPEN_SETTING:
        return request_open_app(VA_HMI_APP_ID_SETTINGS);
#endif
#ifdef CONFIG_APP_AUDIO
    case C_MM_CMD_APP_OPEN_PLAYER:
        return request_open_app(VA_HMI_APP_ID_AUDIO);
#endif
    default:
        break;
    }
    IM_LOGW("unsupported application command: %u", (unsigned)event);
    return UTIL_ERR_FAIL;
}

static int32_t _cmd_open_local_app(char *json, char *request_id)
{
    cJSON *root;
    int32_t ret = UTIL_ERR_FAIL;
    uint32_t i;

    (void)request_id;
    if (json == NULL) {
        return ret;
    }
    root = cJSON_Parse(json);
    if (cJSON_IsArray(root)) {
        uint32_t count = cJSON_GetArraySize(root);

        for (i = 0; i < count; ++i) {
            cJSON *item = cJSON_GetArrayItem(root, i);
            cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
            cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "value");

            if (cJSON_IsString(name) && cJSON_IsString(value) &&
                strcmp(name->valuestring, "app_name") == 0) {
                ret = open_app_by_name(value->valuestring);
                break;
            }
        }
    }
    if (root != NULL) {
        cJSON_Delete(root);
    }
    return ret;
}

#ifdef CONFIG_APP_FACE
static int32_t _cmd_camera_callback(uint32_t event, char *request_id, void *param)
{
    (void)request_id;
    (void)param;

    if (event == C_MMI_CMD_CAMERA_OPEN_CAMERA || event == C_MMI_CMD_CAMERA_OPEN_PREVIEW) {
        return request_open_app(VA_HMI_APP_ID_CAMERA);
    }
    IM_LOGW("unsupported camera command: %u", (unsigned)event);
    return UTIL_ERR_FAIL;
}
#endif

void aliyun_navigation_register(void)
{
    /* False until all navigation commands are registered; true across cloud restarts. */
    static bool commands_registered;
    int32_t ret;
    bool loaded = true;

    if (commands_registered) {
        return;
    }

    /* Navigation registers before app_mmi_init(); apply the same SDK log level here. */
    util_set_log_level(UTIL_LOG_LV_WARN);

    ret = c_mmi_cmd_application_register(aliyun_app_handle_application_command);
    if (ret != UTIL_SUCCESS) {
        IM_LOGW("cannot register application commands: %d", (int)ret);
        loaded = false;
    }
    ret = c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "open_local_app", _cmd_open_local_app);
    if (ret != UTIL_SUCCESS) {
        IM_LOGW("cannot register open_local_app: %d", (int)ret);
        loaded = false;
    }
#ifdef CONFIG_APP_FACE
    ret = c_mmi_cmd_camera_register(_cmd_camera_callback);
    if (ret != UTIL_SUCCESS) {
        IM_LOGW("cannot register camera commands: %d", (int)ret);
        loaded = false;
    }
#endif
    commands_registered = loaded;
}
