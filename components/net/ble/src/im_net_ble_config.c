#include "im_net_ble_config.h"

#include <string.h>

#include "im_log.h"
#include "json_utils.h"
#include "os/mutex.h"

#define IM_NET_BLE_CONFIG_JSON_PATH "/data/ble_config.json"
#define IM_NET_BLE_CONFIG_PATH_MAX_LEN 128
#define IM_NET_BLE_CONFIG_DEFAULT_ENABLE 1

static im_net_ble_config_t g_net_ble_config = {
    .ble_enable = IM_NET_BLE_CONFIG_DEFAULT_ENABLE != 0,
};
static int g_net_ble_config_loaded;
static char g_net_ble_config_path[IM_NET_BLE_CONFIG_PATH_MAX_LEN] =
    IM_NET_BLE_CONFIG_JSON_PATH;
static DEFINE_MUTEX(g_net_ble_config_lock);

static int im_net_ble_load_config(void)
{
    cJSON *root = json_load(g_net_ble_config_path);

    if (root == NULL) {
        IM_LOGE("ble config load %s failed", g_net_ble_config_path);
        return -1;
    }

    cJSON *ble_enable = cJSON_GetObjectItem(root, "ble_enable");
    if (cJSON_IsNumber(ble_enable)) {
        g_net_ble_config.ble_enable = ble_enable->valueint != 0;
    }

    json_release(root);

    return 0;
}

error_code_t im_net_ble_config_init(const char *path)
{
    size_t len;
    int ret;

    os_mutex_lock(&g_net_ble_config_lock);
    if (g_net_ble_config_loaded) {
        os_mutex_unlock(&g_net_ble_config_lock);
        return IM_OK;
    }

    /* NULL means the built-in default file. */
    if (path == NULL) {
        path = IM_NET_BLE_CONFIG_JSON_PATH;
    }

    len = strlen(path);
    if (len == 0 || len >= sizeof(g_net_ble_config_path)) {
        IM_LOGE("invalid ble config path");
        os_mutex_unlock(&g_net_ble_config_lock);
        return IM_ERR_INVALID_PARAM;
    }
    memcpy(g_net_ble_config_path, path, len + 1);

    ret = im_net_ble_load_config();
    if (ret == 0) {
        g_net_ble_config_loaded = 1;
        IM_LOGI("ble config path: %s", g_net_ble_config_path);
    }
    os_mutex_unlock(&g_net_ble_config_lock);

    return ret == 0 ? IM_OK : IM_ERR_IO;
}

error_code_t im_net_ble_get_config(im_net_ble_config_t *config)
{
    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_net_ble_config_lock);
    if (!g_net_ble_config_loaded) {
        os_mutex_unlock(&g_net_ble_config_lock);
        IM_LOGE("ble config is not inited");
        return IM_ERR_NOT_READY;
    }

    memcpy(config, &g_net_ble_config, sizeof(*config));
    os_mutex_unlock(&g_net_ble_config_lock);
    return IM_OK;
}

error_code_t im_net_ble_update_config(const im_net_ble_config_t *config)
{
    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_net_ble_config_lock);
    if (!g_net_ble_config_loaded) {
        os_mutex_unlock(&g_net_ble_config_lock);
        IM_LOGE("ble config is not inited");
        return IM_ERR_NOT_READY;
    }

    /* RAM only: im_net_ble_save_config() is what writes the file. */
    g_net_ble_config.ble_enable = config->ble_enable;
    os_mutex_unlock(&g_net_ble_config_lock);

    return IM_OK;
}

error_code_t im_net_ble_save_config(void)
{
    cJSON *root;
    error_code_t ret;

    os_mutex_lock(&g_net_ble_config_lock);
    if (!g_net_ble_config_loaded) {
        os_mutex_unlock(&g_net_ble_config_lock);
        IM_LOGE("ble config is not inited");
        return IM_ERR_NOT_READY;
    }

    /* Re-read first so keys this module does not know about survive the
     * rewrite. The lock is held across the whole read-modify-write and the
     * file write, so the persisted state always matches the in-memory one. */
    root = json_load(g_net_ble_config_path);
    if (root == NULL) {
        IM_LOGE("ble config load %s failed", g_net_ble_config_path);
        os_mutex_unlock(&g_net_ble_config_lock);
        return IM_ERR_IO;
    }

    cJSON_DeleteItemFromObject(root, "ble_enable");
    cJSON_AddNumberToObject(root, "ble_enable",
                            g_net_ble_config.ble_enable ? 1 : 0);
    ret = json_save(g_net_ble_config_path, root) != 0 ? IM_ERR_IO : IM_OK;
    json_release(root);
    os_mutex_unlock(&g_net_ble_config_lock);

    return ret;
}
