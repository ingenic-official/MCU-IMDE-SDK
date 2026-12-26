/**
 * @file aliyun_config.c
 * @brief Load, validate, and apply Aliyun device configuration.
 */

#include <string.h>
#include "aliyun_config.h"
#include "im_log.h"
#include "cJSON.h"
#include "c_mmi_storage.h"
#include "hal_util_fs.h"

static bool json_get_nonempty_string(cJSON *root,
                                     const char *key,
                                     char *out,
                                     size_t out_size)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    size_t len;

    if (item == NULL || cJSON_IsNull(item) || !cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }

    len = strlen(item->valuestring);
    if (len == 0 || len >= out_size) {
        return false;
    }

    memcpy(out, item->valuestring, len + 1);
    return true;
}

static bool workspace_id_is_valid(const char *ws_id)
{
    size_t len = strlen(ws_id);

    return (len == C_MMI_WORKSPACE_ID_LEN || len == C_MMI_WORKSPACE_ID_LEN - 1);
}

int aliyun_private_config_load(aliyun_private_config_t *cfg)
{
    FILE *fd;
    uint32_t file_size;
    uint32_t read_size;
    char *buf = NULL;
    cJSON *root = NULL;

    if (cfg == NULL) {
        return UTIL_ERR_INVALID_PARAM;
    }

    memset(cfg, 0, sizeof(*cfg));

    fd = util_open(ALIYUN_PRIVATE_CONFIG_PATH, O_RDONLY);
    if (fd == NULL) {
        IM_LOGE("aliyun config not found: %s\n", ALIYUN_PRIVATE_CONFIG_PATH);
        return UTIL_ERR_NOT_FOUND;
    }

    file_size = util_fsize(fd);
    if (file_size == 0) {
        util_close(fd);
        IM_LOGE("aliyun config empty\n");
        return UTIL_ERR_NOT_FOUND;
    }

    buf = util_malloc(file_size + 1);
    if (buf == NULL) {
        util_close(fd);
        IM_LOGE("aliyun config malloc failed\n");
        return UTIL_ERR_UNEXPECT;
    }

    memset(buf, 0, file_size + 1);
    read_size = util_read(fd, buf, file_size);
    util_close(fd);

    if (read_size != file_size) {
        util_free(buf);
        IM_LOGE("aliyun config read failed\n");
        return UTIL_ERR_UNEXPECT;
    }

    root = cJSON_Parse(buf);
    util_free(buf);
    if (root == NULL) {
        IM_LOGE("aliyun config parse failed\n");
        return UTIL_ERR_FAIL;
    }

    if (!json_get_nonempty_string(root, "app_id", cfg->app_id, sizeof(cfg->app_id)) ||
        !json_get_nonempty_string(root, "workspace_id", cfg->workspace_id, sizeof(cfg->workspace_id)) ||
        !json_get_nonempty_string(root, "api_key", cfg->api_key, sizeof(cfg->api_key))) {
        cJSON_Delete(root);
        IM_LOGE("aliyun config missing required field\n");
        return UTIL_ERR_NOT_FOUND;
    }

    if (!workspace_id_is_valid(cfg->workspace_id) ||
        strlen(cfg->api_key) != C_MMI_API_KEY_LEN) {
        cJSON_Delete(root);
        IM_LOGE("aliyun config field length invalid\n");
        return UTIL_ERR_INVALID_PARAM;
    }

    cfg->valid = true;
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

int aliyun_private_config_apply(const aliyun_private_config_t *cfg)
{
    int ret;

    if (cfg == NULL || !cfg->valid) {
        return UTIL_ERR_INVALID_PARAM;
    }

    ret = c_mmi_storage_set_app_id_str(cfg->app_id);
    if (ret) {
        return ret;
    }

    ret = c_mmi_storage_set_ws_id(cfg->workspace_id);
    if (ret) {
        return ret;
    }

    ret = c_mmi_storage_set_api_key(cfg->api_key);
    if (ret) {
        return ret;
    }

    return UTIL_SUCCESS;
}
