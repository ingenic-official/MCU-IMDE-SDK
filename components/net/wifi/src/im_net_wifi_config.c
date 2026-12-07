#include "im_net_wifi_config.h"

#include <string.h>
#include <sys/stat.h>

#include "im_log.h"
#include "json_utils.h"
#include "os/mutex.h"

#define NET_CONFIG_JSON_PATH "/data/net_config.json"
#define NET_CONFIG_PATH_MAX_LEN 128

/* Private storage: the credentials never leave this module
 * (im_net_wifi_get_config() is the view everyone else sees, and it carries no
 * password). */
typedef struct {
    uint8_t wifi_enable;
    uint8_t active_profile;
    uint8_t profile_count;
    im_net_wifi_profile_credentials_t profiles[IM_NET_WIFI_PROFILE_MAX];
} im_net_wifi_net_config_t;

static im_net_wifi_net_config_t g_net_config;
static int g_net_config_loaded;
static char g_net_config_path[NET_CONFIG_PATH_MAX_LEN] = NET_CONFIG_JSON_PATH;
static DEFINE_MUTEX(g_net_config_lock);
static DEFINE_MUTEX(g_net_config_save_lock);

static void im_net_wifi_copy_string(char *dst, size_t dst_size,
                                       const char *src)
{
    if (dst == NULL || dst_size == 0) {
        return;
    }

    memset(dst, 0, dst_size);
    if (src != NULL) {
        strncpy(dst, src, dst_size - 1);
    }
}

static void im_net_wifi_normalize_config(im_net_wifi_net_config_t *config)
{
    if (config == NULL) {
        return;
    }

    if (config->profile_count > IM_NET_WIFI_PROFILE_MAX) {
        config->profile_count = IM_NET_WIFI_PROFILE_MAX;
    }

    if (config->profile_count > 0 &&
        config->active_profile >= config->profile_count) {
        config->active_profile = 0;
    }

    if (config->profile_count > 0 &&
        config->profiles[config->active_profile].ssid[0] != '\0') {
        return;
    }

    config->profile_count = 0;
    config->active_profile = 0;
}

static int im_net_wifi_find_profile_by_ssid(const im_net_wifi_net_config_t *config,
                                       const char *ssid)
{
    int i;

    if (config == NULL || ssid == NULL || ssid[0] == '\0') {
        return -1;
    }

    for (i = 0; i < config->profile_count && i < IM_NET_WIFI_PROFILE_MAX; i++) {
        if (strcmp(config->profiles[i].ssid, ssid) == 0) {
            return i;
        }
    }

    return -1;
}

static int im_net_wifi_load_config_from_json(cJSON *root,
                                         im_net_wifi_net_config_t *config)
{
    cJSON *profiles = cJSON_GetObjectItem(root, "wifi_profiles");
    int count;
    int i;

    if (profiles == NULL || !cJSON_IsArray(profiles)) {
        return -1;
    }

    count = cJSON_GetArraySize(profiles);
    for (i = 0; i < count && config->profile_count < IM_NET_WIFI_PROFILE_MAX; i++) {
        cJSON *profile = cJSON_GetArrayItem(profiles, i);
        cJSON *ssid = NULL;
        cJSON *pwd = NULL;
        uint8_t index = config->profile_count;

        if (profile == NULL || !cJSON_IsObject(profile)) {
            continue;
        }

        ssid = cJSON_GetObjectItem(profile, "ssid");
        pwd = cJSON_GetObjectItem(profile, "pwd");
        if (ssid == NULL || !cJSON_IsString(ssid) ||
            ssid->valuestring[0] == '\0') {
            continue;
        }

        im_net_wifi_copy_string(config->profiles[index].ssid,
                                   sizeof(config->profiles[index].ssid),
                                   ssid->valuestring);
        if (pwd != NULL && cJSON_IsString(pwd)) {
            im_net_wifi_copy_string(config->profiles[index].password,
                                       sizeof(config->profiles[index].password),
                                       pwd->valuestring);
        }
        config->profile_count++;
    }

    return 0;
}

static void im_net_wifi_save_config_to_json(cJSON *root,
                                        const im_net_wifi_net_config_t *config)
{
    cJSON *profiles = NULL;
    int i;

    cJSON_DeleteItemFromObject(root, "wifi_enable");
    cJSON_AddNumberToObject(root, "wifi_enable", config->wifi_enable);

    cJSON_DeleteItemFromObject(root, "connect_status");

    cJSON_DeleteItemFromObject(root, "active_profile");
    cJSON_AddNumberToObject(root, "active_profile", config->active_profile);

    cJSON_DeleteItemFromObject(root, "profile_count");
    cJSON_AddNumberToObject(root, "profile_count", config->profile_count);

    cJSON_DeleteItemFromObject(root, "wifi_name");
    cJSON_DeleteItemFromObject(root, "wifi_pwd");

    cJSON_DeleteItemFromObject(root, "wifi_profiles");
    profiles = cJSON_AddArrayToObject(root, "wifi_profiles");
    if (profiles == NULL) {
        return;
    }

    for (i = 0; i < config->profile_count && i < IM_NET_WIFI_PROFILE_MAX; i++) {
        cJSON *profile;

        if (config->profiles[i].ssid[0] == '\0') {
            continue;
        }

        profile = cJSON_CreateObject();
        if (profile == NULL) {
            continue;
        }

        cJSON_AddStringToObject(profile, "ssid", config->profiles[i].ssid);
        cJSON_AddStringToObject(profile, "pwd", config->profiles[i].password);
        cJSON_AddItemToArray(profiles, profile);
    }
}

static int im_net_wifi_load_config(const char *path)
{
    cJSON *wifi_enable = NULL;
    cJSON *active_profile = NULL;
    struct stat config_stat;
    cJSON *root;
    int config_exists;
    int ret;

    config_exists = stat(path, &config_stat) == 0 && config_stat.st_size > 0;

    root = json_load(path);
    if (root == NULL) {
        IM_LOGE("net config load %s failed", path);
        return -1;
    }

    memset(&g_net_config, 0, sizeof(g_net_config));
    g_net_config.wifi_enable = 1;
    wifi_enable = cJSON_GetObjectItem(root, "wifi_enable");
    if (wifi_enable != NULL && cJSON_IsNumber(wifi_enable)) {
        g_net_config.wifi_enable = wifi_enable->valueint;
    }

    active_profile = cJSON_GetObjectItem(root, "active_profile");
    if (active_profile != NULL && cJSON_IsNumber(active_profile)) {
        g_net_config.active_profile = active_profile->valueint;
    }

    im_net_wifi_load_config_from_json(root, &g_net_config);
    im_net_wifi_normalize_config(&g_net_config);

    if (!config_exists) {
        im_net_wifi_save_config_to_json(root, &g_net_config);
        ret = json_save(path, root) != 0 ? -1 : 0;
        if (ret != 0) {
            /* No writable DFS root (the default root stub, for example).
             * Keep the defaults in RAM instead of failing the whole load. */
            IM_LOGW("create default net config failed: %d, using RAM defaults",
                    ret);
        } else {
            IM_LOGI("create default net config: %s", path);
        }
    }

    json_release(root);

    return 0;
}

error_code_t im_net_wifi_set_active_profile(uint8_t index)
{
    error_code_t ret = IM_ERR_NOT_FOUND;

    if (!g_net_config_loaded) {
        IM_LOGE("net config is not inited");
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&g_net_config_lock);
    if (index < g_net_config.profile_count &&
        index < IM_NET_WIFI_PROFILE_MAX &&
        g_net_config.profiles[index].ssid[0] != '\0') {
        g_net_config.active_profile = index;
        im_net_wifi_normalize_config(&g_net_config);
        ret = IM_OK;
    }
    os_mutex_unlock(&g_net_config_lock);

    return ret;
}

error_code_t im_net_wifi_set_profile(const char *ssid, const char *password)
{
    int index;
    size_t length;

    if (!g_net_config_loaded) {
        IM_LOGE("net config is not inited");
        return IM_ERR_NOT_READY;
    }

    if (ssid == NULL || ssid[0] == '\0') {
        return IM_ERR_INVALID_PARAM;
    }

    /* Refuse to truncate: a cut-down password is a different password, and a
     * cut-down SSID is a different network. */
    length = strlen(ssid);
    if (length >= IM_NET_WIFI_SSID_MAX_LEN) {
        IM_LOGE("ssid too long: %u bytes, max %d", (unsigned)length,
                IM_NET_WIFI_SSID_MAX_LEN - 1);
        return IM_ERR_INVALID_PARAM;
    }

    length = password != NULL ? strlen(password) : 0;
    if (length >= IM_NET_WIFI_PWD_MAX_LEN) {
        IM_LOGE("password too long: %u bytes, max %d", (unsigned)length,
                IM_NET_WIFI_PWD_MAX_LEN - 1);
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_net_config_lock);

    index = im_net_wifi_find_profile_by_ssid(&g_net_config, ssid);
    if (index < 0) {
        if (g_net_config.profile_count < IM_NET_WIFI_PROFILE_MAX) {
            index = g_net_config.profile_count++;
        } else {
            index = g_net_config.active_profile;
            if (index >= IM_NET_WIFI_PROFILE_MAX) {
                index = 0;
            }
        }
    }

    im_net_wifi_copy_string(g_net_config.profiles[index].ssid,
                               sizeof(g_net_config.profiles[index].ssid),
                               ssid);
    im_net_wifi_copy_string(g_net_config.profiles[index].password,
                               sizeof(g_net_config.profiles[index].password),
                               password);
    g_net_config.active_profile = index;
    im_net_wifi_normalize_config(&g_net_config);

    os_mutex_unlock(&g_net_config_lock);
    return IM_OK;
}

error_code_t im_net_wifi_set_enabled(bool enabled)
{
    if (!g_net_config_loaded) {
        IM_LOGE("net config is not inited");
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&g_net_config_lock);
    g_net_config.wifi_enable = enabled ? 1 : 0;
    os_mutex_unlock(&g_net_config_lock);

    return IM_OK;
}

bool im_net_wifi_is_enabled(void)
{
    bool enabled;

    os_mutex_lock(&g_net_config_lock);
    enabled = g_net_config.wifi_enable != 0;
    os_mutex_unlock(&g_net_config_lock);

    return enabled;
}

uint8_t im_net_wifi_get_profile_count(void)
{
    uint8_t count;

    os_mutex_lock(&g_net_config_lock);
    count = g_net_config.profile_count;
    os_mutex_unlock(&g_net_config_lock);

    return count;
}

uint8_t im_net_wifi_get_active_profile(void)
{
    uint8_t index;

    os_mutex_lock(&g_net_config_lock);
    index = g_net_config.active_profile;
    os_mutex_unlock(&g_net_config_lock);

    return index;
}

error_code_t im_net_wifi_get_profile(uint8_t index, char *ssid, size_t ssid_size,
                                         char *password, size_t password_size)
{
    error_code_t ret = IM_ERR_NOT_FOUND;

    if (!g_net_config_loaded) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&g_net_config_lock);
    if (index < g_net_config.profile_count &&
        index < IM_NET_WIFI_PROFILE_MAX &&
        g_net_config.profiles[index].ssid[0] != '\0') {
        if (ssid != NULL && ssid_size > 0) {
            im_net_wifi_copy_string(ssid, ssid_size,
                                       g_net_config.profiles[index].ssid);
        }
        if (password != NULL && password_size > 0) {
            im_net_wifi_copy_string(password, password_size,
                                       g_net_config.profiles[index].password);
        }
        ret = IM_OK;
    }
    os_mutex_unlock(&g_net_config_lock);

    return ret;
}

error_code_t im_net_wifi_get_config(im_net_wifi_config_view_t *config)
{
    uint8_t i;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!g_net_config_loaded) {
        return IM_ERR_NOT_READY;
    }

    memset(config, 0, sizeof(*config));

    os_mutex_lock(&g_net_config_lock);
    config->enabled = g_net_config.wifi_enable != 0;
    config->active_profile = g_net_config.active_profile;
    config->profile_count = g_net_config.profile_count;
    for (i = 0; i < g_net_config.profile_count && i < IM_NET_WIFI_PROFILE_MAX;
         i++) {
        im_net_wifi_copy_string(config->ssid[i], IM_NET_WIFI_SSID_MAX_LEN,
                                   g_net_config.profiles[i].ssid);
    }
    os_mutex_unlock(&g_net_config_lock);

    return IM_OK;
}

error_code_t im_net_wifi_save_config(void)
{
    im_net_wifi_net_config_t config;
    cJSON *root;
    error_code_t ret;

    if (!g_net_config_loaded) {
        IM_LOGE("net config is not inited");
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&g_net_config_save_lock);

    os_mutex_lock(&g_net_config_lock);
    im_net_wifi_normalize_config(&g_net_config);
    memcpy(&config, &g_net_config, sizeof(config));
    os_mutex_unlock(&g_net_config_lock);

    root = json_load(g_net_config_path);
    if (root == NULL) {
        IM_LOGE("net config load %s failed", g_net_config_path);
        os_mutex_unlock(&g_net_config_save_lock);
        return IM_ERR_IO;
    }

    im_net_wifi_save_config_to_json(root, &config);
    ret = json_save(g_net_config_path, root) != 0 ? IM_ERR_IO : IM_OK;
    json_release(root);

    os_mutex_unlock(&g_net_config_save_lock);

    return ret;
}

error_code_t im_net_wifi_config_init(const char *path)
{
    size_t len;
    int ret;

    os_mutex_lock(&g_net_config_lock);
    if (g_net_config_loaded) {
        os_mutex_unlock(&g_net_config_lock);
        return IM_OK;
    }

    /* NULL means the built-in default file. */
    if (path == NULL) {
        path = NET_CONFIG_JSON_PATH;
    }

    len = strlen(path);
    if (len == 0 || len >= sizeof(g_net_config_path)) {
        IM_LOGE("invalid net config path");
        os_mutex_unlock(&g_net_config_lock);
        return IM_ERR_INVALID_PARAM;
    }
    memcpy(g_net_config_path, path, len + 1);

    ret = im_net_wifi_load_config(g_net_config_path);
    if (ret == 0) {
        g_net_config_loaded = 1;
        IM_LOGI("net config path: %s", g_net_config_path);
    }
    os_mutex_unlock(&g_net_config_lock);

    return ret == 0 ? IM_OK : IM_ERR_IO;
}

error_code_t im_net_wifi_update_config(const im_net_wifi_config_t *config)
{
    uint8_t count;
    uint8_t i;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    count = config->profile_count > IM_NET_WIFI_PROFILE_MAX
                ? IM_NET_WIFI_PROFILE_MAX
                : config->profile_count;

    os_mutex_lock(&g_net_config_lock);
    memset(&g_net_config, 0, sizeof(g_net_config));
    g_net_config.wifi_enable = config->enabled ? 1 : 0;
    g_net_config.active_profile = config->active_profile;
    g_net_config.profile_count = count;
    for (i = 0; i < count; i++) {
        im_net_wifi_copy_string(g_net_config.profiles[i].ssid,
                                   sizeof(g_net_config.profiles[i].ssid),
                                   config->profiles[i].ssid);
        im_net_wifi_copy_string(g_net_config.profiles[i].password,
                                   sizeof(g_net_config.profiles[i].password),
                                   config->profiles[i].password);
    }
    im_net_wifi_normalize_config(&g_net_config);
    g_net_config_loaded = 1;
    os_mutex_unlock(&g_net_config_lock);

    return IM_OK;
}
