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
#include "c_agent_image.h"
#include "cJSON.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t c_agent_image_start(uint8_t mode)
{
    // 生图demo
    cJSON *biz = cJSON_CreateObject();
    cJSON *commands = cJSON_AddArrayToObject(biz, "commands");
    cJSON *command = cJSON_CreateObject();
    cJSON_AddItemToArray(commands, command);
    cJSON *exec_params = cJSON_AddObjectToObject(command, "exec_params");
    cJSON_AddStringToObject(exec_params, "app_id", "image_to_image");
    cJSON_AddStringToObject(exec_params, "intent", "open_image_to_image");
    cJSON *slots = cJSON_AddArrayToObject(exec_params, "slots");
    cJSON *s_function = cJSON_CreateObject();
    cJSON *s_size = cJSON_CreateObject();
    cJSON_AddStringToObject(s_function, "name", "function");
    switch (mode) {
        case C_AGENT_IMAGE_MODE_TEXT:
            cJSON_AddStringToObject(s_function, "norm_value", "textToImage");
            break;
        case C_AGENT_IMAGE_MODE_IMAGE:
            cJSON_AddStringToObject(s_function, "norm_value", "imageAssistant");
            break;
        case C_AGENT_IMAGE_MODE_DRAW:
            cJSON_AddStringToObject(s_function, "norm_value", "sketchToImage");
            break;
        default:
            UTIL_LOG_E("mode err [%d]", mode);
            cJSON_free(biz);
            return UTIL_ERR_INVALID_PARAM;
    }
    cJSON_AddStringToObject(s_size, "name", "size");
    cJSON_AddStringToObject(s_size, "norm_value", "768*768");
    cJSON_AddItemToArray(slots, s_function);
    cJSON_AddItemToArray(slots, s_size);
    cJSON_AddStringToObject(command, "name", "agent_command");
    cJSON *user_defined_params = cJSON_AddObjectToObject(biz, "user_defined_params");
    cJSON *image_to_image = cJSON_AddObjectToObject(user_defined_params, "image_to_image");
    cJSON *user_prompt_params = cJSON_AddObjectToObject(image_to_image, "user_prompt_params");
    cJSON *positive = cJSON_AddObjectToObject(user_prompt_params, "positive");
    cJSON_AddStringToObject(positive, "query", "");
    c_mmi_update_biz_params(biz);
    return UTIL_SUCCESS;
}

int32_t c_agent_image_end(void)
{
    cJSON *biz = cJSON_CreateObject();

    cJSON_AddObjectToObject(biz, "user_defined_params");
    c_mmi_update_biz_params(biz);

    cJSON *commands = cJSON_AddArrayToObject(biz, "commands");
    cJSON *command = cJSON_CreateObject();
    cJSON_AddItemToArray(commands, command);
    cJSON_AddObjectToObject(command, "exec_params");

    return UTIL_SUCCESS;
}