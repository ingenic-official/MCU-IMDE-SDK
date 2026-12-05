#include <string.h>

#include "im_log.h"
#include "json_utils.h"
#include "smart_track_cfg.h"

#define SMART_TRACK_CONFIG_JSON_PATH "/fs/smart_track/config/smart_track_param.json"

static jz_smart_track_cfg_t g_smart_track_cfg;
static int g_smart_track_cfg_loaded;

static void jz_smart_track_cfg_default(jz_smart_track_cfg_t *config)
{
    if (!config) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->save_path = JZ_SMART_TRACK_CFG_SAVE_PATH_SD;
    config->pic_type = JZ_SMART_TRACK_CFG_PIC_TYPE_JPEG;
    config->pic_count = JZ_SMART_TRACK_CFG_PIC_COUNT_DEFAULT;
}

static int jz_smart_track_cfg_valid_save_path(uint8_t save_path)
{
    return (save_path == JZ_SMART_TRACK_CFG_SAVE_PATH_FLASH ||
            save_path == JZ_SMART_TRACK_CFG_SAVE_PATH_SD);
}

static int jz_smart_track_cfg_valid_pic_type(uint8_t pic_type)
{
    return (pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_JPEG ||
            pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_NV12 ||
            pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_BOTH);
}

static void jz_smart_track_cfg_sanitize(jz_smart_track_cfg_t *config)
{
    if (!config) {
        return;
    }

    if (!jz_smart_track_cfg_valid_save_path(config->save_path)) {
        config->save_path = JZ_SMART_TRACK_CFG_SAVE_PATH_SD;
    }

    if (!jz_smart_track_cfg_valid_pic_type(config->pic_type)) {
        config->pic_type = JZ_SMART_TRACK_CFG_PIC_TYPE_JPEG;
    }
}

static int jz_smart_track_cfg_set_number(cJSON *root, const char *key, int value)
{
    cJSON *item;

    if (!root || !key) {
        return -1;
    }

    item = cJSON_GetObjectItem(root, key);
    if (item && cJSON_IsNumber(item)) {
        if (item->valueint != value) {
            cJSON_SetNumberValue(item, value);
        }
        return 0;
    }

    if (item) {
        cJSON_DeleteItemFromObject(root, key);
    }
    cJSON_AddNumberToObject(root, key, value);
    return 0;
}

int jz_smart_track_cfg_save(const jz_smart_track_cfg_t *config)
{
    jz_smart_track_cfg_t cfg;
    cJSON *root;
    int ret;

    if (!config) {
        IM_LOGE("param invalid\n");
        return -1;
    }

    cfg = *config;
    jz_smart_track_cfg_sanitize(&cfg);

    root = json_load(SMART_TRACK_CONFIG_JSON_PATH);
    if (!root) {
        IM_LOGE("config load failed\n");
        return -1;
    }

    jz_smart_track_cfg_set_number(root, "save_path", cfg.save_path);
    jz_smart_track_cfg_set_number(root, "pic_type", cfg.pic_type);
    jz_smart_track_cfg_set_number(root, "pic_count", cfg.pic_count);

    ret = json_save(SMART_TRACK_CONFIG_JSON_PATH, root);
    json_release(root);

    if (ret == 0) {
        g_smart_track_cfg = cfg;
        g_smart_track_cfg_loaded = 1;
    } else {
        IM_LOGE("config save failed: %d\n", ret);
    }

    return ret;
}

static int jz_smart_track_cfg_load(void)
{
    cJSON *root;
    cJSON *item;

    root = json_load(SMART_TRACK_CONFIG_JSON_PATH);
    if (!root) {
        IM_LOGE("config load failed\n");
        return -1;
    }

    item = cJSON_GetObjectItem(root, "save_path");
    if (item && cJSON_IsNumber(item)) {
        g_smart_track_cfg.save_path = (uint8_t)item->valueint;
    }

    item = cJSON_GetObjectItem(root, "pic_type");
    if (item && cJSON_IsNumber(item)) {
        g_smart_track_cfg.pic_type = (uint8_t)item->valueint;
    }

    item = cJSON_GetObjectItem(root, "pic_count");
    if (item && cJSON_IsNumber(item)) {
        int value = item->valueint;

        if (value < 0) {
            value = 0;
        }
        if (value > (int)JZ_SMART_TRACK_CFG_PIC_COUNT_MAX) {
            value = (int)JZ_SMART_TRACK_CFG_PIC_COUNT_DEFAULT;
        }

        g_smart_track_cfg.pic_count = (uint16_t)value;
    }

    jz_smart_track_cfg_sanitize(&g_smart_track_cfg);
    json_release(root);
    return 0;
}

jz_smart_track_cfg_t *jz_smart_track_cfg_get(void)
{
    if (!g_smart_track_cfg_loaded) {
        jz_smart_track_cfg_default(&g_smart_track_cfg);
        if (jz_smart_track_cfg_load() == 0) {
            IM_LOGI("first load smart track config\n");
        }
        g_smart_track_cfg_loaded = 1;
    }

    return &g_smart_track_cfg;
}
