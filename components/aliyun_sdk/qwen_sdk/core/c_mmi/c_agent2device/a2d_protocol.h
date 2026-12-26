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
#ifndef _A2D_PROTOCOL_H_
#define _A2D_PROTOCOL_H_

#include "c_utils.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ======== 可配常量 ======== */
#define A2D_LEN_REQUEST_ID   128
#define A2D_LEN_DEVICE_ID    128
#define A2D_LEN_ACTION_ID    128
#define A2D_LEN_STATUS       128
#define A2D_LEN_MESSAGE      128
#define A2D_LEN_TIMESTAMP    64
#define A2D_LEN_IDENTIFIER   64
#define A2D_LEN_VALUE        64
#define A2D_LEN_TEXT         64
#define A2D_LEN_BODY         1024     //消息体最大长度，结果返回接口除外

#define A2D_TASK_MAX   5

/* ======== 协议结构体 ======== */
// 指令执行结果 
typedef struct {
    char  status[A2D_LEN_STATUS];     /* "success" / "fail" / "timeout" */
    char  message[A2D_LEN_MESSAGE];   /* 失败原因（可为空）             */
    char *response_json;                  /* 返回结果 JSON object，支持可选字段text，images，audio，extra_params；可为空*/
    bool  is_complete;                    /* 是否已经填充完结果 */
} a2d_command_result_t;

//待执行的 command 任务节点 
typedef struct {
    char  action_id[A2D_LEN_ACTION_ID];
    char *commands_json;              /* commands 数组的原始 JSON 串   */
    a2d_command_result_t *results;  
    bool  is_requested;                   /* 是否已经发送请求 */
} a2d_command_task_node_t;

// 设备属性上报
typedef struct {
    char identifier[A2D_LEN_IDENTIFIER];
    char value[A2D_LEN_VALUE];
    char timestamp[A2D_LEN_TIMESTAMP];
} a2d_property_t;

typedef struct {
    uint32_t              prop_count;
    a2d_property_t       *properties;  /* 调用者自管的常量数组 */
} a2d_device_report_t;

/**
 * @brief    指令结果 JSON 发送回调。
 * @param    json_str: 指令结果 JSON 字符串。
 * @return   发送操作的结果。
 */
typedef int32_t (*a2d_send_callback)(const char *json_str);

/**
 * @brief  初始化协议模块
 */
int32_t a2d_init(a2d_send_callback user_cb);

/**
 * @brief  反初始化
 */
int32_t a2d_deinit(void);

// 初步解析平台下发 JSON 并挂入任务队列。 
int32_t a2d_command_task_add(const char *json,int32_t *added_task_count);

//读一条待处理指令
int32_t a2d_command_task_get(a2d_command_task_node_t **task_out);


//组包并且上报结果。仅当队列首节点已填充 results 时才真正发送；若队列为空或首节点未完成，返回 UTIL_ERR_FAIL。
int32_t a2d_command_task_result_send(const char *user_id,const char *device_id);

//删除任务首节点，收到云端回应接收任务结果成功后调用
//需要外部去释放 results_to_release
int32_t a2d_command_task_delete(a2d_command_result_t **results_to_release);

//JSON 组包辅助
int32_t a2d_gen_property_report_body(const char *user_id,const char *device_id, const a2d_device_report_t *report,char *buf, size_t buf_size);

int32_t a2d_gen_get_command_body(const char *user_id,const char *device_id, char *buf, size_t buf_size);

#ifdef __cplusplus
}
#endif
#endif /* _A2D_PROTOCOL_H_ */