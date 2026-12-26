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

#include "lib_c_sdk.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t c_device_gen_register_req(char req_str[C_SDK_REQ_LEN_REGISTER], char *time_ms_str)
{
    return c_license_gen_register_str(req_str, C_SDK_REQ_LEN_REGISTER, time_ms_str);
}

int32_t c_device_analyze_register_rsp(char *rsp_str)
{
    c_license_analyze_register_rsp(rsp_str);
    return c_mmi_storage_save();
}

uint8_t c_mmi_is_token_expire(void)
{
    return c_license_is_token_expire(util_get_timestamp());
}

int32_t c_mmi_gen_get_token_req(char req_str[C_SDK_REQ_LEN_GET_TOKEN], char *time_ms_str)
{
    return c_license_gen_get_token_str(req_str, C_SDK_REQ_LEN_GET_TOKEN, time_ms_str, NULL);
}

int32_t c_mmi_analyze_get_token_rsp(char *rsp_str)
{
    return c_license_analyze_get_token_rsp(rsp_str);
}

uint8_t c_storage_device_is_registered(void)
{
    return c_license_device_is_registered();
}

int32_t c_storage_save(void)
{
    return c_mmi_storage_save();
}

int32_t c_storage_reset(void)
{
    return c_mmi_storage_reset();
}

int32_t c_storage_set_app_id_str(char *app_id_str)
{
    return c_mmi_storage_set_app_id_str(app_id_str);

}

int32_t c_storage_set_app_secret_str(char *app_secret_str)
{
    return c_license_set_app_secret_str(app_secret_str);
}

int32_t c_storage_set_device_name(char *device_name)
{
    return c_mmi_set_device_name(device_name);
}

int32_t c_storage_get_app_id_str(char *app_id_str)
{
    return c_mmi_storage_get_app_id_str(app_id_str);
}

int32_t c_storage_get_app_secret(uint8_t *app_secret)
{
    return c_license_get_app_secret(app_secret);
}

int32_t c_storage_get_device_name(char *deviceName)
{
    return c_mmi_storage_get_device_name(deviceName);
}

int32_t c_license_disable(void)
{
    return 0;
}
