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

#include "c_mmi.h"
#include "c_agent_visual.h"

#include "mbedtls/base64.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t c_agent_visual_vqa(char *query, uint8_t data_type, uint8_t *data, uint32_t data_size)
{
    char *buf;
    uint32_t len;
    int32_t err;

    if (data_type == C_VISUAL_DATA_BASE64) {
        len = (data_size / 3 + (data_size % 3 ? 1 : 0)) * 4 + 1;
        UTIL_LOG_D("len [%d]", len);
        buf = util_malloc(len);
        if (buf == NULL) {
            UTIL_LOG_E("no mem");
            return UTIL_ERR_NO_MEMORY;
        }

        // base64 编码
        uint32_t out_size;
        err = mbedtls_base64_encode((uint8_t *)buf, len, (size_t*)&out_size, data, data_size);
        if (err) {
            UTIL_LOG_E("base64 err");
            util_free(buf);
            return UTIL_ERR_FAIL;
        }
    } else if (data_type == C_VISUAL_DATA_URL) {
        buf = (char *)data;
    } else {
        UTIL_LOG_E("data_type err [%d]", data_type);
    }

    cJSON* parameters = cJSON_CreateObject();
    cJSON* image_array = cJSON_AddArrayToObject(parameters, "images");
    cJSON* image = cJSON_CreateObject();
    cJSON_AddItemToArray(image_array, image);
    // 根据数据类型添加相应字段
    const char* type_str = (data_type == C_VISUAL_DATA_BASE64) ? "base64" : "url";
    cJSON_AddStringToObject(image, "type", type_str);
    cJSON_AddStringToObject(image, "value", buf);
    if (data_type == C_VISUAL_DATA_BASE64) util_free(buf);

    cJSON *biz_params = cJSON_AddObjectToObject(parameters, "biz_params");
    cJSON *commands = cJSON_AddArrayToObject(biz_params, "commands");
    cJSON *command = cJSON_CreateObject();
    cJSON_AddItemToArray(commands, command);
    cJSON_AddStringToObject(command, "name", "agent_command");
    cJSON *exec_params = cJSON_AddObjectToObject(command, "exec_params");
    cJSON_AddStringToObject(exec_params, "app_id", "visual_qa");
    cJSON_AddStringToObject(exec_params, "intent", "open_visual_qa");

    return c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, query, parameters);
}