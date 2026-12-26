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

#include "c_mmi_cmd.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

// Bypass 回调函数指针，NULL 表示未使能
static c_mmi_cmd_bypass_func _bypass_func = NULL;

typedef struct _cmd_func_info_t {
    c_mmi_cmd_func func;
    char name[];
} cmd_func_info_t;

typedef struct _domain_info_t {
    util_list_t *cmd_list;
    char name[];
} domain_info_t;

static util_list_t *_domain_list = NULL;
static util_list_t *_ao_cmd_list = NULL;

static c_mmi_cmd_func _get_mm_cmd_func(char *domain_name, char *cmd)
{
    util_list_node_t *node;
    domain_info_t *domain_info = NULL;
    cmd_func_info_t *cmd_info = NULL;
    uint8_t match = 0;

    if (_domain_list == NULL) {
        UTIL_LOG_E("_domain_list is null");
        return NULL;
    }

    util_list_foreach(_domain_list, node) {
        domain_info = (domain_info_t *)node->data;
        if (domain_info == NULL) {
            UTIL_LOG_E("domain_info is null");
            return NULL;
        }
        // UTIL_LOG_D("domain [%s/%s]", domain_name, domain_info->name);
        if (strncmp(domain_name, domain_info->name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            // match domain
            UTIL_LOG_I("match domain [%s]", domain_name);
            match = 1;
            break;
        }
    }

    if (match == 0) {
        UTIL_LOG_E("domain [%s] no found", domain_name);
        return NULL;
    }

    // check again
    if (domain_info == NULL || domain_info->cmd_list == NULL) {
        UTIL_LOG_E("domain [%s] cmd_list is null", domain_name);
        return NULL;
    }

    util_list_foreach(domain_info->cmd_list, node) {
        cmd_info = (cmd_func_info_t *)node->data;
        if (cmd_info == NULL) {
            UTIL_LOG_E("cmd_info is null");
            return NULL;
        }
        if (strncmp(cmd, cmd_info->name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            UTIL_LOG_D("match cmd [%s/%s]", cmd, cmd_info->name);
            return cmd_info->func;
        }
    }

    UTIL_LOG_E("cmd [%s] no found", cmd);
    return NULL;
}

static int32_t _ao_cmd_analyze(cJSON *tool_calls)
{
    if (_ao_cmd_list == NULL) {
        UTIL_LOG_E("tool call list is null, need register again");
        return UTIL_ERR_FAIL;        
    }

    if (cJSON_IsArray(tool_calls)) {
        uint32_t array_size = cJSON_GetArraySize(tool_calls);
        int32_t ret = UTIL_SUCCESS;

        bool tool_call_found = false;
        for (uint32_t i = 0; i < array_size; i++) {
            cJSON *tool_call = cJSON_GetArrayItem(tool_calls, i);
            cJSON *function = cJSON_GetObjectItem(tool_call, "function");
            cJSON *name = NULL;
            cJSON *arguments = NULL;
            if (cJSON_IsObject(function)) {
                name = cJSON_GetObjectItem(function, "name");       
                arguments = cJSON_GetObjectItem(function, "arguments");  
                UTIL_LOG_D("function name [%s]", name->valuestring);
            }

            //多模态链路 params 是数组，语音链路 params 是 json 对象
            if (cJSON_IsString(name)) {
                util_list_node_t *node;

                UTIL_LOG_D("tool_call [%s]", name->valuestring);
                // UTIL_LOG_I("_ao_cmd_list count [%d]", _ao_cmd_list->node_count);
                util_list_foreach(_ao_cmd_list, node) {
                    cmd_func_info_t *analyze_data = node->data;

                    if (analyze_data == NULL) {
                        UTIL_LOG_E("tool_call list err");
                        return UTIL_ERR_UNEXPECT;
                    }

                    // UTIL_LOG_D("search [%s/%s]", analyze_data->name, name->valuestring);
                    if (strncmp(analyze_data->name, name->valuestring, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
                        UTIL_LOG_D("match [%s]", analyze_data->name);
                        if (analyze_data->func && cJSON_IsString(arguments)) {
                            ret= analyze_data->func(arguments->valuestring, NULL);
                        }
                        tool_call_found = true;
                        break;
                    }
                }

                // 如果未匹配到指令且 bypass 已注册，则调用 bypass 回调
                if (tool_call_found == false && _bypass_func) {
                    char *params_str;

                    UTIL_LOG_W("cmd not found, trigger bypass: %s", name->valuestring);
                    // 调用 bypass 回调
                    params_str = cJSON_IsString(arguments) ? arguments->valuestring : "{}";
                    ret = _bypass_func(name->valuestring, params_str, NULL);
                                
                    tool_call_found = true;  // 标记为已处理
                }
            }
        }
        //如果没找到指令或者解析失败，则返回失败
        if (!tool_call_found || ret != UTIL_SUCCESS) {
            UTIL_LOG_W("tool_call invalid or no found");
            return UTIL_ERR_FAIL;
        }
    }
    
    return UTIL_SUCCESS;
}

static int32_t _mm_cmd_analyze(char *cmds_str)
{
    cJSON *cmds;
    c_mmi_cmd_func cmd_func;
    int32_t ret = UTIL_ERR_FAIL;

    cmds = cJSON_Parse(cmds_str);
    if (cJSON_IsArray(cmds)) {
        uint32_t array_size = cJSON_GetArraySize(cmds);
        for (uint32_t i = 0; i < array_size; i++) {
            cJSON *command = cJSON_GetArrayItem(cmds, i);
            cJSON *intent_info = cJSON_GetObjectItemCaseSensitive(command, "intent_info");
            cJSON *domain = cJSON_GetObjectItemCaseSensitive(intent_info, "domain");
            if (cJSON_IsString(domain)) {
                cJSON *name = cJSON_GetObjectItemCaseSensitive(command, "name");
                if (cJSON_IsString(name)) {
                    //多模态链路 params 是数组
                    char *req_id = NULL;
                    cJSON *params = cJSON_GetObjectItemCaseSensitive(command, "params");
                    cJSON *command_request_id = cJSON_GetObjectItemCaseSensitive(command, "command_request_id");
                    req_id = cJSON_IsString(command_request_id) ? command_request_id->valuestring : NULL;
                    // 查找注册的指令处理函数
                    cmd_func = _get_mm_cmd_func(domain->valuestring, name->valuestring);
                    UTIL_LOG_W("command_request_id %p", command_request_id);
                    if (cmd_func) {
                        char *params_str = NULL;
                        params_str = cJSON_PrintUnformatted(params);
                        ret = cmd_func(params_str, req_id);
                        if (params_str) cJSON_free(params_str);
                    } else {
                        // 如果未找到且 bypass 已注册，则调用 bypass 回调
                        if (_bypass_func) {
                            char *params_str = NULL;

                            // 调用 bypass 回调
                            params_str = cJSON_PrintUnformatted(params);
                            ret = _bypass_func(name->valuestring, params_str ? params_str : "{}", req_id);
                            if (params_str) cJSON_free(params_str);
                            continue; // 跳过后续处理
                        }

                        UTIL_LOG_E("%s %s not found", domain->valuestring, name->valuestring);
                    }
                } else {
                    UTIL_LOG_E("cmd not found");
                }
            } else {
                UTIL_LOG_E("domain not found");
            }
        }
    }

    cJSON_Delete(cmds);
    return ret;
}

int32_t c_mmi_cmd_analyze(cJSON *extra_info)
{
    cJSON *commands = cJSON_GetObjectItemCaseSensitive(extra_info, "commands");
    cJSON *tool_calls = cJSON_GetObjectItemCaseSensitive(extra_info, "tool_calls");

    // 跳转extra_info模块，默认加载弱函数
    if (cJSON_IsString(commands)) {
        // 多模态应用
        return _mm_cmd_analyze(commands->valuestring);
    } else if (cJSON_IsArray(tool_calls)) {
        // 纯语音应用
        return _ao_cmd_analyze(tool_calls);
    } else {
        return UTIL_ERR_NOT_FOUND;
    }
}

int32_t c_mm_cmd_register(char *domain_name, char *cmd, c_mmi_cmd_func func)
{
    util_list_node_t *node;
    domain_info_t *domain_info = NULL;
    cmd_func_info_t *cmd_info = NULL;
    uint8_t match = 0;
    uint32_t str_len;
    int32_t err;

    if (_domain_list == NULL) {
        _domain_list = util_list_init(LIST_MAX_COUNT);
        if (_domain_list == NULL) {
            UTIL_LOG_E("create func list failed");
            return UTIL_ERR_INIT_FAIL;
        }
    }

    util_list_foreach(_domain_list, node) {
        domain_info = (domain_info_t *)node->data;
        if (domain_info == NULL) {
            UTIL_LOG_E("domain_info is null");
            return UTIL_ERR_FAIL;
        }
        // UTIL_LOG_D("domain [%s/%s]", domain_name, domain_info->name);
        if (strncmp(domain_name, domain_info->name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            // match domain
            // UTIL_LOG_D("match domain [%s]", domain_name);
            match = 1;
            break;
        }
    }

    if (match == 0) {
        // create new domain
        str_len = strlen(domain_name) + 1;
        domain_info = util_malloc(sizeof(domain_info_t) + str_len);
        if (domain_info == NULL) {
            UTIL_LOG_E("malloc failed");
            return UTIL_ERR_NO_MEMORY;
        }
        domain_info->cmd_list = util_list_init(LIST_MAX_COUNT);
        if (domain_info->cmd_list == NULL) {
            UTIL_LOG_E("create cmd_list failed [%s]", domain_name);
            util_free(domain_info);
            return UTIL_ERR_NO_MEMORY;
        }
        memcpy(domain_info->name, domain_name, str_len);
        UTIL_LOG_D("create new domain [%s]", domain_name);

        err = util_list_add(_domain_list, domain_info);
        if (err) {
            UTIL_LOG_E("add domain_list fail [%s]", domain_name);
            util_free(domain_info);
            return UTIL_ERR_FAIL;
        }
    }

    // check again
    if (domain_info == NULL || domain_info->cmd_list == NULL) {
        UTIL_LOG_E("domain [%s] cmd_list is null", domain_name);
        return UTIL_ERR_NO_INIT;
    }

    util_list_foreach(domain_info->cmd_list, node) {
        cmd_info = (cmd_func_info_t *)node->data;
        if (cmd_info == NULL) {
            UTIL_LOG_E("cmd_info is null");
            return UTIL_ERR_FAIL;
        }
        if (strncmp(cmd, cmd_info->name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            // UTIL_LOG_D("match cmd [%s/%s]", cmd, cmd_info->name);
            if (cmd_info->func != func) {
                UTIL_LOG_W("cmd func overwrite [%s]", cmd);
                cmd_info->func = func;
            }
            return UTIL_SUCCESS;
        }
    }

    // add new cmd
    str_len = strlen(cmd) + 1;
    cmd_info = util_malloc(sizeof(cmd_func_info_t) + str_len);
    if (cmd_info == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }

    cmd_info->func = func;
    memcpy(cmd_info->name, cmd, str_len);

    err = util_list_add(domain_info->cmd_list, cmd_info);
    if (err) {
        UTIL_LOG_E("domain [%s] add [%s] failed", domain_name, cmd);
        util_free(cmd_info);
        return UTIL_ERR_UNEXPECT;
    }

    //UTIL_LOG_D("domain [%s] add [%s]", domain_name, cmd);
    return UTIL_SUCCESS;
}

int32_t c_mm_cmd_unregister(char *domain_name, char *cmd)
{
    util_list_node_t *node;
    domain_info_t *domain_info = NULL;
    uint8_t match = 0;
    int32_t ret;

    util_list_foreach(_domain_list, node) {
        domain_info = (domain_info_t *)node->data;
        if (domain_info == NULL) {
            UTIL_LOG_E("domain_info is null");
            return UTIL_ERR_FAIL;
        }
        // UTIL_LOG_D("domain [%s/%s]", domain_name, domain_info->name);
        if (strncmp(domain_name, domain_info->name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            // match domain
            // UTIL_LOG_D("match domain [%s]", domain_name);
            match = 1;
            break;
        }
    }

    if (match == 0) {
        // create new domain
        UTIL_LOG_W("domain [%s] not found", domain_name);
        return UTIL_ERR_NOT_FOUND;
    }

    // check again
    if (domain_info == NULL || domain_info->cmd_list == NULL) {
        UTIL_LOG_E("domain [%s] cmd_list is null", domain_name);
        return UTIL_ERR_NO_INIT;
    }

    util_list_foreach(domain_info->cmd_list, node) {
        cmd_func_info_t *cmd_info = (cmd_func_info_t *)node->data;
        if (cmd_info == NULL) {
            UTIL_LOG_E("cmd_info is null");
            return UTIL_ERR_FAIL;
        }
        if (strncmp(cmd, cmd_info->name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            // UTIL_LOG_D("match cmd [%s/%s]", cmd, cmd_info->name);
            ret = util_list_remove(domain_info->cmd_list, cmd_info);
            util_free(cmd_info);
            return ret;
        }
    }

    UTIL_LOG_W("cmd [%s] not found", cmd);
    return UTIL_ERR_NOT_FOUND;
}

int32_t c_ao_cmd_register(char *name, c_mmi_cmd_func func)
{
    util_list_node_t *node;
    cmd_func_info_t *tool_call = NULL;
    int32_t err;

    if (name == NULL || func == NULL) {
        UTIL_LOG_E("name or func is NULL, name: [%p], func: [%p]", name, func);
        return UTIL_ERR_INVALID_PARAM;
    }

    if (_ao_cmd_list == NULL) {
        _ao_cmd_list = util_list_init(LIST_MAX_COUNT);

        if (_ao_cmd_list == NULL) {
            UTIL_LOG_E("util_list_init failed");
            return UTIL_ERR_NO_MEMORY;
        }
    }

    util_list_foreach(_ao_cmd_list, node) {
        tool_call = node->data;

        if (tool_call == NULL) {
            UTIL_LOG_E("list data is null");
            return UTIL_ERR_UNEXPECT;
        }
        if (strncmp(tool_call->name, name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            UTIL_LOG_W("tool_call %s already registered", name);
            tool_call->func = func;
            return UTIL_SUCCESS;
        }
    }

    tool_call = util_malloc(sizeof(cmd_func_info_t) + strlen(name) + 1);
    if (tool_call == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }

    tool_call->func = func;
    memcpy(tool_call->name, name, strlen(name) + 1);

    err = util_list_add(_ao_cmd_list, tool_call);
    if (err) {
        UTIL_LOG_E("add to list failed");
        util_free(tool_call);
        return UTIL_ERR_UNEXPECT;
    }
    UTIL_LOG_I("register [%s][%p]", tool_call->name, tool_call->func);
    UTIL_LOG_I("_ao_cmd_list count [%d][%s]", _ao_cmd_list->node_count, name);

    return UTIL_SUCCESS;
}

int32_t c_ao_cmd_unregister(char *name)
{
    util_list_node_t *node;
    int32_t ret;

    if (name == NULL) {
        UTIL_LOG_E("name is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }

    if (_ao_cmd_list == NULL) {
        UTIL_LOG_E("list is NULL");
        return UTIL_ERR_NO_INIT;
    }

    util_list_foreach(_ao_cmd_list, node) {
        cmd_func_info_t *tool_call = node->data;

        if (tool_call == NULL) {
            UTIL_LOG_E("list data is null");
            return UTIL_ERR_UNEXPECT;
        }
        if (strncmp(tool_call->name, name, C_MMI_CMD_STRING_MAX_LENGTH) == 0) {
            UTIL_LOG_W("tool_call [%s] match", name);
            ret = util_list_remove(_ao_cmd_list, tool_call);
            util_free(tool_call);
            return ret;
        }
    }

    UTIL_LOG_W("tool_call [%s] not found", name);
    return UTIL_ERR_NOT_FOUND;
}


int32_t c_mmi_cmd_register(char *cmd, c_mmi_cmd_func func)
{
    char *domain;

    domain = c_mm_get_domain_name(cmd);
    if (domain) {
        c_mm_cmd_register(domain, cmd, func);
    } else {
        c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, cmd, func);
    }

    c_ao_cmd_register(cmd, func);

    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_unregister(char *cmd)
{
    char *domain;

    domain = c_mm_get_domain_name(cmd);
    if (domain == NULL) {
        c_mm_cmd_unregister(domain, cmd);
    } else {
        c_mm_cmd_unregister(C_MM_DOMAIN_GEN_CMD_STR, cmd);
    }

    c_ao_cmd_unregister(cmd);

    return UTIL_SUCCESS;
}

/**
 * @brief 注册 bypass 回调函数
 */
int32_t c_mmi_cmd_bypass_register(c_mmi_cmd_bypass_func func)
{
    if (func == NULL) {
        UTIL_LOG_E("func is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    
    _bypass_func = func;
    UTIL_LOG_I("bypass registered [%p]", func);
    return UTIL_SUCCESS;
}

/**
 * @brief 注销 bypass 回调函数
 */
int32_t c_mmi_cmd_bypass_unregister(void)
{
    _bypass_func = NULL;
    UTIL_LOG_I("bypass unregistered");
    return UTIL_SUCCESS;
}