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
#include "c_mmi_cmd_telephone.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _telephone_cb = NULL;

static int32_t _parse_call_params(cJSON *p_cjson, c_mmi_cmd_call_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(p_cjson);
    out->record = false;

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItem(param, "name");
            cJSON *value = cJSON_GetObjectItem(param, "value");

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                UTIL_LOG_D("name [%s], value [%s]", name->valuestring, value->valuestring);
                if (strcmp(name->valuestring, "contact_name") == 0 || strcmp(name->valuestring, "contract_name") == 0) {
                    strncpy(out->contact_name, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
                } else if (strcmp(name->valuestring, "phone_number") == 0) {
                    strncpy(out->phone_number, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
                } else if (strcmp(name->valuestring, "phone_type") == 0) {
                    strncpy(out->phone_type, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
                } else if (strcmp(name->valuestring, "phone_entity") == 0) {
                    strncpy(out->phone_entity, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
                } else if (strcmp(name->valuestring, "record") == 0) {
                    if (strcmp(value->valuestring, "True") == 0 || strcmp(value->valuestring, "true") == 0) {
                        out->record = true;
                    }
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

static int32_t _parse_confirm_params(cJSON *p_cjson, c_mmi_cmd_confirm_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(p_cjson);
    out->record = false;

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItem(param, "name");
            cJSON *value = cJSON_GetObjectItem(param, "value");
            if (cJSON_IsString(name) && cJSON_IsString(value) && strcmp(name->valuestring, "record") == 0) {
                if (strcmp(value->valuestring, "True") == 0 || strcmp(value->valuestring, "true") == 0) {
                    out->record = true;
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

static int32_t _parse_answer_call_params(cJSON *p_cjson, c_mmi_cmd_answer_call_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(p_cjson);
    out->record = false;
    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItem(param, "name");
            cJSON *value = cJSON_GetObjectItem(param, "value");

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                if (strcmp(name->valuestring, "contact_name") == 0 || strcmp(name->valuestring, "contract_name") == 0) {
                    strncpy(out->contact_name, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
                } else if (strcmp(name->valuestring, "record") == 0) {
                    if (strcmp(value->valuestring, "True") == 0 || strcmp(value->valuestring, "true") == 0) {
                        out->record = true;
                    }
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

static int32_t _mm_call_func(char *json_str, char *req_id)   
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_call_param_t param = {0};

    // 如果没有参数，则传递 NULL
    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CALL, req_id, NULL);
        UTIL_LOG_D("call_func (no params)");
        return UTIL_SUCCESS;
    }
    
    if (_parse_call_params(root, &param) != UTIL_SUCCESS) {
        return UTIL_ERR_FAIL;
    }
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CALL, req_id, &param);
    UTIL_LOG_D("call_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_confirm_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_confirm_param_t param = {0};

    // 如果没有参数，则传递 NULL
    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CONFIRM, req_id, NULL);
        UTIL_LOG_D("confirm_func (no params)");
        return UTIL_SUCCESS;
    }

    if (_parse_confirm_params(root, &param) != UTIL_SUCCESS) {
        return UTIL_ERR_FAIL;
    }
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CONFIRM, req_id, &param);
    UTIL_LOG_D("confirm_func, record: %d", param.record);
    return UTIL_SUCCESS;
}

static int32_t _mm_cancel_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CANCEL, req_id, NULL);
    UTIL_LOG_D("cancel_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_open_call_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_OPEN_CALL, req_id, NULL);
    UTIL_LOG_D("open_call_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_quit_call_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_QUIT_CALL, req_id, NULL);
    UTIL_LOG_D("quit_call_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_answer_call_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_answer_call_param_t param = {0};

    // 如果没有参数，则传递 NULL
    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_ANSWER_CALL, req_id, NULL);
        UTIL_LOG_D("answer_call_func (no params)");
        return UTIL_SUCCESS;
    }
    
    if (_parse_answer_call_params(root, &param) != UTIL_SUCCESS) {
        return UTIL_ERR_FAIL;
    }
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_ANSWER_CALL, req_id, &param);
    UTIL_LOG_D("answer_call_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_reject_phone_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_REJECT_PHONE, req_id, NULL);
    UTIL_LOG_D("reject_phone_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_update_contacts_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_UPDATE_CONTACTS, req_id, NULL);
    UTIL_LOG_D("update_contacts_func");
    return UTIL_SUCCESS;
}

// static int32_t _parse_call_params(char *param, c_tool_call_call_param_t *out)
// {
//     if (p_cjson == NULL || out == NULL) {
//         return UTIL_ERR_FAIL;
//     }
//     memset(out, 0, sizeof(*out));
//     uint32_t param_size = cJSON_GetArraySize(p_cjson);
//     out->record = false;

//     for (uint32_t i = 0; i < param_size; i++) {
//         cJSON *param = cJSON_GetArrayItem(p_cjson, i);
//         if (cJSON_IsObject(param)) {
//             cJSON *name = cJSON_GetObjectItem(param, "name");
//             cJSON *value = cJSON_GetObjectItem(param, "value");

//             if (cJSON_IsString(name) && cJSON_IsString(value)) {
//                 UTIL_LOG_D("name [%s], value [%s]", name->valuestring, value->valuestring);
//                 if (strcmp(name->valuestring, "contact_name") == 0 || strcmp(name->valuestring, "contract_name") == 0) {
//                     strncpy(out->contact_name, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
//                 } else if (strcmp(name->valuestring, "phone_number") == 0) {
//                     strncpy(out->phone_number, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
//                 } else if (strcmp(name->valuestring, "phone_type") == 0) {
//                     strncpy(out->phone_type, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
//                 } else if (strcmp(name->valuestring, "phone_entity") == 0) {
//                     strncpy(out->phone_entity, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
//                 } else if (strcmp(name->valuestring, "record") == 0) {
//                     if (strcmp(value->valuestring, "True") == 0 || strcmp(value->valuestring, "true") == 0) {
//                         out->record = true;
//                     }
//                 }
//             }
//         }
//     }
//     return UTIL_SUCCESS;
// }

// static int32_t _parse_answer_call_params(char *param, c_tool_call_answer_call_param_t *out)
// {
//     if (p_cjson == NULL || out == NULL) {
//         return UTIL_ERR_FAIL;
//     }
//     memset(out, 0, sizeof(*out));
//     uint32_t param_size = cJSON_GetArraySize(p_cjson);
//     out->record = false;
//     for (uint32_t i = 0; i < param_size; i++) {
//         cJSON *param = cJSON_GetArrayItem(p_cjson, i);
//         if (cJSON_IsObject(param)) {
//             cJSON *name = cJSON_GetObjectItem(param, "name");
//             cJSON *value = cJSON_GetObjectItem(param, "value");

//             if (cJSON_IsString(name) && cJSON_IsString(value)) {
//                 if (strcmp(name->valuestring, "contact_name") == 0 || strcmp(name->valuestring, "contract_name") == 0) {
//                     strncpy(out->contact_name, value->valuestring, C_MMI_CMD_TELEPHONE_LEN - 1);
//                 } else if (strcmp(name->valuestring, "record") == 0) {
//                     if (strcmp(value->valuestring, "True") == 0 || strcmp(value->valuestring, "true") == 0) {
//                         out->record = true;
//                     }
//                 }
//             }
//         }
//     }
//     return UTIL_SUCCESS;
// }

static int32_t _ao_cancel_func(char *param, char *req_id)
{
    (void)param;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CANCEL, req_id, NULL);
    UTIL_LOG_D("cancel");
    return UTIL_SUCCESS;
}

static int32_t _ao_create_contacts_func(char *param, char *req_id)
{
    (void)param;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CANCEL, req_id, NULL);
    UTIL_LOG_D("create_contacts");
    return UTIL_SUCCESS;
}

static int32_t _ao_call_func(char *param, char *req_id)   
{
    (void)param;
    (void)req_id;
    // 如果没有参数，则传递 NULL
    // if (p_cjson == NULL || cJSON_GetArraySize(p_cjson) == 0) {
    //     if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CALL, req_id, NULL);
    //     UTIL_LOG_D("call_func (no params)");
    //     return UTIL_SUCCESS;
    // }
    
    // c_tool_call_call_param_t param = {0};
    // if (_parse_call_params(p_cjson, &param) != UTIL_SUCCESS) {
    //     return UTIL_ERR_FAIL;
    // }
    // if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_CALL, req_id, &param);
    // UTIL_LOG_D("call_func");
    UTIL_LOG_D("%s", param);
    return UTIL_SUCCESS;
}

static int32_t _ao_answer_call_func(char *param, char *req_id)
{
    (void)param;
    (void)req_id;
    // 如果没有参数，则传递 NULL
    // if (p_cjson == NULL || cJSON_GetArraySize(p_cjson) == 0) {
    //     if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_ANSWER_CALL, req_id, NULL);
    //     UTIL_LOG_D("answer_call_func (no params)");
    //     return UTIL_SUCCESS;
    // }
    
    // c_tool_call_answer_call_param_t param = {0};
    // if (_parse_answer_call_params(p_cjson, &param) != UTIL_SUCCESS) {
    //     return UTIL_ERR_FAIL;
    // }
    // if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_ANSWER_CALL, req_id, &param);
    // UTIL_LOG_D("answer_call_func");
    UTIL_LOG_D("%s", param);
    return UTIL_SUCCESS;
}

static int32_t _ao_reject_phone_func(char *param, char *req_id)
{
    (void)param;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_REJECT_PHONE, req_id, NULL);
    UTIL_LOG_D("reject_phone_func");
    return UTIL_SUCCESS;
}

static int32_t _ao_update_contacts_func(char *param, char *req_id)
{
    (void)param;
    if (_telephone_cb) _telephone_cb(C_MMI_CMD_TELEPHONE_UPDATE_CONTACTS, req_id, NULL);
    UTIL_LOG_D("update_contacts_func");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_telephone_register(c_mmi_cmd_event_callback cb)
{
    _telephone_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "call",              _mm_call_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "confirm",           _mm_confirm_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "cancel",            _mm_cancel_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "open_call",         _mm_open_call_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "quit_call",         _mm_quit_call_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "answer_call",       _mm_answer_call_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "reject_phone",      _mm_reject_phone_func);
    c_mm_cmd_register(C_MM_DOMAIN_TELEPHONE_STR, "update_contacts",   _mm_update_contacts_func);

    // 语音应用链路
    c_ao_cmd_register("CANCEL_phone_call",               _ao_cancel_func);
    c_ao_cmd_register("CREATE_contacts",                 _ao_create_contacts_func);
    c_ao_cmd_register("MAKE_A_PHONE_CALL_phone_call",    _ao_call_func);
    c_ao_cmd_register("ANSWER_phone_call",               _ao_answer_call_func);
    c_ao_cmd_register("REJECT_phone_call",               _ao_reject_phone_func);
    c_ao_cmd_register("UPDATE_contacts",                 _ao_update_contacts_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
