#include "im_time_config.h"
#include "im_time_internal.h"

#include <string.h>

#include "im_log.h"
#include "json_utils.h"
#include "os/mutex.h"

#define IM_TIME_CONFIG_JSON_PATH "/data/time_config.json"
#define IM_TIME_CONFIG_PATH_MAX_LEN 128

/* Guards g_time_config, g_time_config_loaded and the file I/O that reads or
 * writes them. The settings page (a UI task), the NTP worker and the save path
 * all reach the same object, so every access goes through this lock and no
 * caller ever holds a pointer to it. */
static DEFINE_MUTEX(g_time_config_lock);
static im_time_config_t g_time_config = {0};
static int g_time_config_loaded;
static char g_time_config_path[IM_TIME_CONFIG_PATH_MAX_LEN] =
    IM_TIME_CONFIG_JSON_PATH;

static void im_time_copy_string(char *dst, size_t dst_size, const char *src)
{
    if (src == NULL) {
        return;
    }

    strncpy(dst, src, dst_size - 1);
    dst[dst_size - 1] = '\0';
}

/* Caller holds g_time_config_lock. */
static error_code_t im_time_load_config(void)
{
    /* Automatic synchronisation stays on unless the file says otherwise, so a
     * configuration written before the field existed keeps syncing. A RAM-only
     * build has no file: the defaults are all there is to load. */
    g_time_config.auto_time_enable = true;

#if defined(CONFIG_TIME_PERSIST)
    {
        cJSON *auto_time_enable;
        cJSON *server_ip;
        cJSON *time_zone;
        cJSON *root = json_load(g_time_config_path);

        if (root == NULL) {
            IM_LOGE("time config load %s failed", g_time_config_path);
            return IM_ERR_IO;
        }

        auto_time_enable = cJSON_GetObjectItem(root, "auto_time_enable");
        if (auto_time_enable != NULL && cJSON_IsNumber(auto_time_enable)) {
            g_time_config.auto_time_enable = auto_time_enable->valueint != 0;
        }

        server_ip = cJSON_GetObjectItem(root, "server_ip");
        if (server_ip != NULL && cJSON_IsString(server_ip)) {
            im_time_copy_string(g_time_config.server_ip,
                                sizeof(g_time_config.server_ip),
                                server_ip->valuestring);
        }

        time_zone = cJSON_GetObjectItem(root, "time_zone");
        if (time_zone != NULL && cJSON_IsString(time_zone)) {
            im_time_copy_string(g_time_config.time_zone,
                                sizeof(g_time_config.time_zone),
                                time_zone->valuestring);
        }

        json_release(root);
    }
#endif

    return IM_OK;
}

/* Caller holds g_time_config_lock. */
static error_code_t im_time_get_config_loaded(void)
{
    if (g_time_config_loaded) {
        return IM_OK;
    }

    if (im_time_load_config() != IM_OK) {
        return IM_ERR_IO;
    }

    g_time_config_loaded = 1;
    IM_LOGI("first load time config");

    return IM_OK;
}

/* Write the in-memory configuration back to the file. Caller holds
 * g_time_config_lock. */
static error_code_t im_time_write_config(void)
{
#if defined(CONFIG_TIME_PERSIST)
    cJSON *root;
    error_code_t ret;

    root = json_load(g_time_config_path);
    if (root == NULL) {
        IM_LOGE("time config load %s failed", g_time_config_path);
        return IM_ERR_IO;
    }

    cJSON_DeleteItemFromObject(root, "auto_time_enable");
    cJSON_AddNumberToObject(root, "auto_time_enable",
                            g_time_config.auto_time_enable ? 1 : 0);

    if (g_time_config.server_ip[0] != '\0') {
        cJSON_DeleteItemFromObject(root, "server_ip");
        cJSON_AddStringToObject(root, "server_ip", g_time_config.server_ip);
    }

    if (g_time_config.time_zone[0] != '\0') {
        cJSON_DeleteItemFromObject(root, "time_zone");
        cJSON_AddStringToObject(root, "time_zone", g_time_config.time_zone);
    }

    ret = json_save(g_time_config_path, root) != 0 ? IM_ERR_IO : IM_OK;
    json_release(root);

    return ret;
#else
    /* RAM-only build: there is nothing to write, and "saved" is successful. */
    return IM_OK;
#endif
}

error_code_t im_time_get_config(im_time_config_t *out)
{
    error_code_t ret;

    if (out == NULL) {
        IM_LOGE("invalid parameter");
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_time_config_lock);
    ret = im_time_get_config_loaded();
    /* Copied out under the lock: the caller owns this snapshot and may edit it
     * freely without the service seeing the change. */
    *out = g_time_config;
    os_mutex_unlock(&g_time_config_lock);

    return ret;
}

error_code_t im_time_update_config(const im_time_config_t *config)
{
    if (config == NULL) {
        IM_LOGE("invalid parameter");
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_time_config_lock);
    /* RAM only: im_time_save_config() is what writes the file, so a settings
     * page can change several fields and commit them once. */
    g_time_config = *config;
    g_time_config_loaded = 1;
    os_mutex_unlock(&g_time_config_lock);

    return IM_OK;
}

error_code_t im_time_save_config(void)
{
    error_code_t ret;

    os_mutex_lock(&g_time_config_lock);
    ret = im_time_get_config_loaded();
    if (ret != IM_OK) {
        os_mutex_unlock(&g_time_config_lock);
        return ret;
    }
    ret = im_time_write_config();
    os_mutex_unlock(&g_time_config_lock);

    return ret;
}

error_code_t im_time_set_config_server(const char *server)
{
    if (server == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Read-modify-write under one lock: a concurrent setter cannot lose this
     * field, and the loader cannot overwrite it halfway. A load failure still
     * leaves the defaults in RAM, which is what the setter can work from. */
    os_mutex_lock(&g_time_config_lock);
    if (im_time_get_config_loaded() != IM_OK) {
        IM_LOGW("time config load failed, use defaults");
    }
    im_time_copy_string(g_time_config.server_ip,
                               sizeof(g_time_config.server_ip), server);
    g_time_config_loaded = 1;
    os_mutex_unlock(&g_time_config_lock);

    return IM_OK;
}

error_code_t im_time_config_init(const char *path)
{
    error_code_t ret;
    size_t len;

    if (path == NULL) {
        path = IM_TIME_CONFIG_JSON_PATH;
    }

    len = strlen(path);
    if (len == 0 || len >= sizeof(g_time_config_path)) {
        IM_LOGE("invalid time config path");
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_time_config_lock);
    memcpy(g_time_config_path, path, len + 1);

    /* Re-read from scratch: fields absent from the file must not keep values
     * left over by an earlier load or import. */
    memset(&g_time_config, 0, sizeof(g_time_config));
    g_time_config_loaded = 0;

    ret = im_time_load_config();
    if (ret == IM_OK) {
        g_time_config_loaded = 1;
#if defined(CONFIG_TIME_PERSIST)
        IM_LOGI("time config path: %s", g_time_config_path);
#endif
    }
    os_mutex_unlock(&g_time_config_lock);

    return ret;
}

