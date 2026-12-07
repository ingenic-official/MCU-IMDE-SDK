/*
* Copyright 2025 Alibaba Group Holding Ltd.
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*     http: *www.apache.org/licenses/LICENSE-2.0
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/

#include "c_decoder_opus.h"

extern uint8_t _log_level;

void *hal_decoder_init_opus(c_decoder_info_t *decoder)
{
    (void)decoder;
    UTIL_LOG_W("dummy");
    return NULL;
}

int32_t hal_decoder_deinit_opus(c_decoder_handle_opus_t *handle)
{
    (void)handle;
    UTIL_LOG_W("dummy");
    return UTIL_SUCCESS;
}

int32_t hal_decoder_process_opus(c_decoder_process_param_opus_t *param)
{
    (void)param;
    UTIL_LOG_W("dummy");
    return UTIL_SUCCESS;
}
