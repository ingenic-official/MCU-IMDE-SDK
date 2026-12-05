/**
 * @file im_setting_cfg.c
 * @brief Device configuration snapshot loaded from the JSON config file.
 */

#include "im_setting_cfg.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "im_error.h"
#include "im_log.h"
#include "json_utils.h"

#define IM_SETTING_CFG_JSON_PATH "/data/setting/config/dev_config.json"

static im_setting_cfg_t s_app_config;
static bool s_config_initialized;

static void im_setting_cfg_copy_item(cJSON *root, const char *key,
                                     char *out, size_t out_size)
{
    cJSON *item;

    if ((root == NULL) || (key == NULL) || (out == NULL) || (out_size == 0U)) {
        return;
    }

    item = cJSON_GetObjectItem(root, key);
    if ((item != NULL) && (item->valuestring != NULL)) {
        snprintf(out, out_size, "%s", item->valuestring);
    }
}

static error_code_t im_setting_cfg_load(void)
{
    cJSON *root;
    cJSON *display;
    cJSON *sensor;

    root = json_load(IM_SETTING_CFG_JSON_PATH);
    if (root == NULL) {
        IM_LOGE("load %s failed", IM_SETTING_CFG_JSON_PATH);
        return IM_ERR_IO;
    }

    memset(&s_app_config, 0, sizeof(s_app_config));

    im_setting_cfg_copy_item(root, "os", s_app_config.os,
                             sizeof(s_app_config.os));
    im_setting_cfg_copy_item(root, "software_version", s_app_config.version,
                             sizeof(s_app_config.version));
    im_setting_cfg_copy_item(root, "compiler", s_app_config.compiler,
                             sizeof(s_app_config.compiler));

    display = cJSON_GetObjectItem(root, "display_device");
    im_setting_cfg_copy_item(display, "type", s_app_config.display_type,
                             sizeof(s_app_config.display_type));
    im_setting_cfg_copy_item(display, "name", s_app_config.display_name,
                             sizeof(s_app_config.display_name));

    sensor = cJSON_GetObjectItem(root, "sensor");
    im_setting_cfg_copy_item(sensor, "type", s_app_config.sensor_type,
                             sizeof(s_app_config.sensor_type));
    im_setting_cfg_copy_item(sensor, "name", s_app_config.sensor_name,
                             sizeof(s_app_config.sensor_name));

    im_setting_cfg_copy_item(root, "detected_codec", s_app_config.codec_name,
                             sizeof(s_app_config.codec_name));
    im_setting_cfg_copy_item(root, "hotplug", s_app_config.hotplug,
                             sizeof(s_app_config.hotplug));

    json_release(root);
    return IM_OK;
}

const im_setting_cfg_t *im_setting_cfg_get(void)
{
    if (!s_config_initialized) {
        if (im_setting_cfg_load() == IM_OK) {
            s_config_initialized = true;
        }
    }

    return &s_app_config;
}
