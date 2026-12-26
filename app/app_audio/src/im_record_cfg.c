/**
 * @file im_record_cfg.c
 * @brief Defaults and persistence for recording settings.
 */

#include <string.h>
#include "im_record_cfg.h"
#include "json_utils.h"
#include "audio_record.h"
#include "im_log.h"

#define RECORD_CONFIG_JSON_PATH "/fs/audio/config/record_param.json"

static im_record_cfg_t g_record_config = {0};
static int g_record_config_loaded = 0;

/** @brief Default recording configuration. */
static void init_default_config(void)
{
    memset(&g_record_config, 0, sizeof(g_record_config));
    strncpy(g_record_config.save_path, RECORD_FILE_BASE_DIR_DEFAULT, RECORD_FILE_PATH_LEN - 1);
    g_record_config.save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
}

int im_save_record_config(im_record_cfg_t *config)
{
    cJSON *save_cap_file = NULL;
    cJSON *cap_file_time = NULL;
    cJSON *save_loop_file = NULL;
    cJSON *loop_file_time = NULL;
    cJSON *save_valid_file = NULL;
    cJSON *valid_file_time = NULL;
    cJSON *save_valid_for_vi_file = NULL;
    cJSON *valid_for_vi_file_time = NULL;
    cJSON *save_path = NULL;

    if (config == NULL) {
        IM_LOGE("param invalid\n");
        return -1;
    }

    cJSON *root = json_load(RECORD_CONFIG_JSON_PATH);
    if (!root) {
        IM_LOGE("json load failed\n");
        return -1;
    }

    if (cJSON_HasObjectItem(root, "save_cap_file")) {
        save_cap_file = cJSON_GetObjectItem(root, "save_cap_file");
        if (save_cap_file != NULL && cJSON_IsNumber(save_cap_file)) {
            if (save_cap_file->valueint != config->save_cap_file) {
                cJSON_SetNumberValue(save_cap_file, config->save_cap_file);
                g_record_config.save_cap_file = config->save_cap_file;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "save_cap_file", config->save_cap_file);
        g_record_config.save_cap_file = config->save_cap_file;
    }

    if (cJSON_HasObjectItem(root, "cap_file_time")) {
        cap_file_time = cJSON_GetObjectItem(root, "cap_file_time");
        if (cap_file_time != NULL && cJSON_IsNumber(cap_file_time)) {
            if (cap_file_time->valueint != config->cap_file_time) {
                cJSON_SetNumberValue(cap_file_time, config->cap_file_time);
                g_record_config.cap_file_time = config->cap_file_time;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "cap_file_time", config->cap_file_time);
        g_record_config.cap_file_time = config->cap_file_time;
    }

    if (cJSON_HasObjectItem(root, "save_loop_file")) {
        save_loop_file = cJSON_GetObjectItem(root, "save_loop_file");
        if (save_loop_file != NULL && cJSON_IsNumber(save_loop_file)) {
            if (save_loop_file->valueint != config->save_loop_file) {
                cJSON_SetNumberValue(save_loop_file, config->save_loop_file);
                g_record_config.save_loop_file = config->save_loop_file;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "save_loop_file", config->save_loop_file);
        g_record_config.save_loop_file = config->save_loop_file;
    }

    if (cJSON_HasObjectItem(root, "loop_file_time")) {
        loop_file_time = cJSON_GetObjectItem(root, "loop_file_time");
        if (loop_file_time != NULL && cJSON_IsNumber(loop_file_time)) {
            if (loop_file_time->valueint != config->loop_file_time) {
                cJSON_SetNumberValue(loop_file_time, config->loop_file_time);
                g_record_config.loop_file_time = config->loop_file_time;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "loop_file_time", config->loop_file_time);
        g_record_config.loop_file_time = config->loop_file_time;
    }

    if (cJSON_HasObjectItem(root, "save_valid_file")) {
        save_valid_file = cJSON_GetObjectItem(root, "save_valid_file");
        if (save_valid_file != NULL && cJSON_IsNumber(save_valid_file)) {
            if (save_valid_file->valueint != config->save_valid_file) {
                cJSON_SetNumberValue(save_valid_file, config->save_valid_file);
                g_record_config.save_valid_file = config->save_valid_file;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "save_valid_file", config->save_valid_file);
        g_record_config.save_valid_file = config->save_valid_file;
    }

    if (cJSON_HasObjectItem(root, "valid_file_time")) {
        valid_file_time = cJSON_GetObjectItem(root, "valid_file_time");
        if (valid_file_time != NULL && cJSON_IsNumber(valid_file_time)) {
            if (valid_file_time->valueint != config->valid_file_time) {
                cJSON_SetNumberValue(valid_file_time, config->valid_file_time);
                g_record_config.valid_file_time = config->valid_file_time;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "valid_file_time", config->valid_file_time);
        g_record_config.valid_file_time = config->valid_file_time;
    }

    if (cJSON_HasObjectItem(root, "save_valid_for_vi_file")) {
        save_valid_for_vi_file = cJSON_GetObjectItem(root,
                                                     "save_valid_for_vi_file");
        if (save_valid_for_vi_file != NULL &&
            cJSON_IsNumber(save_valid_for_vi_file)) {
            if (save_valid_for_vi_file->valueint !=
                config->save_valid_for_vi_file) {
                cJSON_SetNumberValue(save_valid_for_vi_file,
                                     config->save_valid_for_vi_file);
                g_record_config.save_valid_for_vi_file =
                    config->save_valid_for_vi_file;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "save_valid_for_vi_file",
                                config->save_valid_for_vi_file);
        g_record_config.save_valid_for_vi_file =
            config->save_valid_for_vi_file;
    }

    if (cJSON_HasObjectItem(root, "valid_for_vi_file_time")) {
        valid_for_vi_file_time = cJSON_GetObjectItem(root,
                                                     "valid_for_vi_file_time");
        if (valid_for_vi_file_time != NULL &&
            cJSON_IsNumber(valid_for_vi_file_time)) {
            if (valid_for_vi_file_time->valueint !=
                config->valid_for_vi_file_time) {
                cJSON_SetNumberValue(valid_for_vi_file_time,
                                     config->valid_for_vi_file_time);
                g_record_config.valid_for_vi_file_time =
                    config->valid_for_vi_file_time;
            }
        }
    } else {
        cJSON_AddNumberToObject(root, "valid_for_vi_file_time",
                                config->valid_for_vi_file_time);
        g_record_config.valid_for_vi_file_time =
            config->valid_for_vi_file_time;
    }

    if (cJSON_HasObjectItem(root, "save_path")) {
        save_path = cJSON_GetObjectItem(root, "save_path");
        if (save_path != NULL && cJSON_IsString(save_path)) {
            if (strcmp(save_path->valuestring, config->save_path) != 0) {
                cJSON_SetValuestring(save_path, config->save_path);
                strncpy(g_record_config.save_path, config->save_path, RECORD_FILE_PATH_LEN - 1);
                g_record_config.save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
            }
        }
    } else {
        cJSON_AddStringToObject(root, "save_path", config->save_path);
        strncpy(g_record_config.save_path, config->save_path, RECORD_FILE_PATH_LEN - 1);
        g_record_config.save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
    }

    int ret = json_save(RECORD_CONFIG_JSON_PATH, root);
    if (ret != 0) {
        IM_LOGE("json save failed: %d\n", ret);
    }
    json_release(root);

    return 0;
}

static int load_record_config(void)
{
    cJSON *save_cap_file = NULL;
    cJSON *cap_file_time = NULL;
    cJSON *save_loop_file = NULL;
    cJSON *loop_file_time = NULL;
    cJSON *save_valid_file = NULL;
    cJSON *valid_file_time = NULL;
    cJSON *save_valid_for_vi_file = NULL;
    cJSON *valid_for_vi_file_time = NULL;
    cJSON *save_path = NULL;

    cJSON *root = json_load(RECORD_CONFIG_JSON_PATH);
    if (!root) {
        IM_LOGE("json load failed\n");
        return -1;
    }

    if (cJSON_HasObjectItem(root, "save_cap_file")) {
        save_cap_file = cJSON_GetObjectItem(root, "save_cap_file");
        if (save_cap_file != NULL && cJSON_IsNumber(save_cap_file)) {
            g_record_config.save_cap_file = save_cap_file->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "cap_file_time")) {
        cap_file_time = cJSON_GetObjectItem(root, "cap_file_time");
        if (cap_file_time != NULL && cJSON_IsNumber(cap_file_time)) {
            g_record_config.cap_file_time = cap_file_time->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "save_loop_file")) {
        save_loop_file = cJSON_GetObjectItem(root, "save_loop_file");
        if (save_loop_file != NULL && cJSON_IsNumber(save_loop_file)) {
            g_record_config.save_loop_file = save_loop_file->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "loop_file_time")) {
        loop_file_time = cJSON_GetObjectItem(root, "loop_file_time");
        if (loop_file_time != NULL && cJSON_IsNumber(loop_file_time)) {
            g_record_config.loop_file_time = loop_file_time->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "save_valid_file")) {
        save_valid_file = cJSON_GetObjectItem(root, "save_valid_file");
        if (save_valid_file != NULL && cJSON_IsNumber(save_valid_file)) {
            g_record_config.save_valid_file = save_valid_file->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "valid_file_time")) {
        valid_file_time = cJSON_GetObjectItem(root, "valid_file_time");
        if (valid_file_time != NULL && cJSON_IsNumber(valid_file_time)) {
            g_record_config.valid_file_time = valid_file_time->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "save_valid_for_vi_file")) {
        save_valid_for_vi_file = cJSON_GetObjectItem(root,
                                                     "save_valid_for_vi_file");
        if (save_valid_for_vi_file != NULL &&
            cJSON_IsNumber(save_valid_for_vi_file)) {
            g_record_config.save_valid_for_vi_file =
                save_valid_for_vi_file->valueint;
        }
    }

    if (cJSON_HasObjectItem(root, "valid_for_vi_file_time")) {
        valid_for_vi_file_time = cJSON_GetObjectItem(root,
                                                     "valid_for_vi_file_time");
        if (valid_for_vi_file_time != NULL &&
            cJSON_IsNumber(valid_for_vi_file_time)) {
            g_record_config.valid_for_vi_file_time =
                valid_for_vi_file_time->valueint;
        }
    } else {
        /** Use the processed audio duration when the voice interaction duration field is absent. */
        g_record_config.valid_for_vi_file_time = g_record_config.valid_file_time;
    }

    if (cJSON_HasObjectItem(root, "save_path")) {
        save_path = cJSON_GetObjectItem(root, "save_path");
        if (save_path != NULL && cJSON_IsString(save_path)) {
            strncpy(g_record_config.save_path, save_path->valuestring, RECORD_FILE_PATH_LEN - 1);
            g_record_config.save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
        } else {
            strncpy(g_record_config.save_path, RECORD_FILE_BASE_DIR_DEFAULT, RECORD_FILE_PATH_LEN - 1);
            g_record_config.save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
        }
    } else {
        strncpy(g_record_config.save_path, RECORD_FILE_BASE_DIR_DEFAULT, RECORD_FILE_PATH_LEN - 1);
        g_record_config.save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
    }

    json_release(root);

    return 0;
}

im_record_cfg_t *im_get_record_config(void)
{
    if (!g_record_config_loaded) {
        init_default_config();
        if (load_record_config() == 0) {
            IM_LOGD("first load record config\n");
            g_record_config_loaded = 1;
        }
    }

    return &g_record_config;
}
