/*
* Copyright 2025 Alibaba Group Holding Ltd.
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*     http://www.apache.org/licenses/LICENSE-2.0
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/

/**
 * @file app_module_json_config.c
 * @brief Read and save the SDK configuration as JSON.
 */

#include "hal_util_fs.h"
#include "c_mmi.h"
#if CONFIG_PLATFORM_MAC
#include <libgen.h>
#endif

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#if CONFIG_PLATFORM_MAC
#if CONFIG_MAC_TEST
#define CONFIG_FILE_PATH    "/config_test.json"
#else
#if CONFIG_ENV_PRE
#define CONFIG_FILE_PATH    "/../cmake/config_pre.json"
#else
#if !CONFIG_LICENSE_ENABLE
// Postpaid mode
#define CONFIG_FILE_PATH    "/../cmake/config.json"
#else
// Fully managed license mode
#define CONFIG_FILE_PATH    "/../cmake/config_license.json"
#endif
#endif
#endif
#elif JZ_FREERTOS
#define CONFIG_FILE_PATH    "/data/config.json"
#else
#define CONFIG_FILE_PATH    NULL
#endif

static char* _get_config_dir(void)
{
#if CONFIG_PLATFORM_MAC
    char tmp[200];
    uint32_t size = sizeof(tmp);

    if (_NSGetExecutablePath(tmp, &size) != 0)
        return NULL;

    char *real = realpath(tmp, NULL);
    if (!real) return NULL;

    uint32_t len;
    char *config_file;
    len = strlen(real) + strlen(CONFIG_FILE_PATH) + 1;
    config_file = util_malloc(len);
    if (config_file) {
        /* Strip the file name, keeping only the directory.
         * Resolve the configured path relative to that directory. */
        snprintf(config_file, len, "%s" CONFIG_FILE_PATH, dirname(real));
    }
    free(real);
    return config_file;
#else
    return CONFIG_FILE_PATH;
#endif
}

int32_t app_json_config_update(void)
{
    char* file;
    FILE* fd;
    uint32_t file_size;
    uint32_t read_size;

    file = _get_config_dir();
    if (file == NULL) {
        UTIL_LOG_E("get config file failed");
        return UTIL_ERR_NOT_FOUND;
    }

    fd = util_open(file, O_RDONLY);
#if CONFIG_PLATFORM_MAC
    util_free(file);
#endif

    if (fd == NULL) {
        UTIL_LOG_E("open config file failed");
        return UTIL_ERR_UNEXPECT;
    }

    file_size = util_fsize(fd);
    UTIL_LOG_D("file_size [%d]", file_size);

    char *buf = util_malloc(file_size + 1);
    if (buf == NULL) {
        UTIL_LOG_E("malloc buf failed");
        util_close(fd);
        return UTIL_ERR_UNEXPECT;
    }

    memset(buf, 0, file_size + 1);
    read_size = util_read(fd, buf, file_size);
    util_close(fd);

    if (read_size != file_size) {
        UTIL_LOG_E("read config file failed");
        util_free(buf);
        return UTIL_ERR_UNEXPECT;
    }

    UTIL_LOG_D("config [%s]", buf);
    c_mmi_config_update(buf);
    util_free(buf);

    return UTIL_SUCCESS;
}

int32_t app_json_config_save(void)
{
    char *json_str;
    FILE *fd;

    fd = util_open(CONFIG_FILE_PATH, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd == NULL) {
        UTIL_LOG_E("open config file failed");
        return UTIL_ERR_FAIL;
    }

    json_str = c_mmi_config_get_json();
    if (json_str) {
        util_write(fd, json_str, strlen(json_str));
        util_sync(fd);
        cJSON_free(json_str);
    }

    util_close(fd);

    UTIL_LOG_I("saved [%s]", CONFIG_FILE_PATH);
    return UTIL_SUCCESS;
}
