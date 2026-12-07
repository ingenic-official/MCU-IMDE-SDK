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
#include "cJSON.h"
#include "a2d_protocol.h"
#include <time.h>

static util_list_t  *cmd_task_list  = NULL;   // 任务队列       
static util_mutex_t *cmd_list_mutex = NULL;   // 互斥锁保护队列  
static a2d_send_callback cmd_send_cb = NULL;  // 结果发送回调 

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

//释放node数据
static void _data_free(void *data)
{
    a2d_command_task_node_t *node = (a2d_command_task_node_t *)data;
    if (node == NULL) return ;

    if (node->commands_json) util_free(node->commands_json);
    // if (node->results) {
    //     if (node->results->response_json) util_free(node->results->response_json);
    //     util_free(node->results);
    // }
    util_free(node);
}

//生成request_id
static int32_t _a2d_gen_request_id(char *buf)
{
    int64_t ms = util_now_ms();        /* 毫秒时间戳 */
    uint32_t rnd = util_random();       /* 平台随机数 */
    /* 64-bit 时间 + 32-bit 随机 = 唯一性 */
    sprintf(buf, "%016llx-%08x", (unsigned long long)ms, rnd);
    return UTIL_SUCCESS;
}

//初始化
int32_t a2d_init(a2d_send_callback cb)
{
    if (cmd_task_list != NULL) return UTIL_ERR_FAIL;

    /* 先创建锁，保证若资源存在则锁必存在 */
    cmd_list_mutex = util_mutex_create();
    if (cmd_list_mutex == NULL) return  UTIL_ERR_FAIL;

    /*  再创建受锁保护的队列 */
    cmd_task_list = util_list_init(A2D_TASK_MAX);
    if (cmd_task_list == NULL) {
        util_mutex_delete(cmd_list_mutex);
        cmd_list_mutex = NULL;
        return UTIL_ERR_FAIL;
    }

    cmd_send_cb = cb;
    UTIL_LOG_I("a2d_protocol init ok");
    return UTIL_SUCCESS;
}

int32_t a2d_deinit(void)
{
    if (cmd_task_list == NULL) return UTIL_SUCCESS;

    /* 加锁后销毁队列 */
    if (util_mutex_lock(cmd_list_mutex, 100) == UTIL_SUCCESS) {
        util_list_destroy_with_data(cmd_task_list, _data_free);
        cmd_task_list = NULL;
        util_mutex_unlock(cmd_list_mutex);
    }else{
        UTIL_LOG_E("a2d_protocol deinit failed");
        return UTIL_ERR_FAIL;
    }

    util_mutex_delete(cmd_list_mutex);
    cmd_list_mutex = NULL;
    cmd_send_cb    = NULL;
    UTIL_LOG_I("a2d_protocol deinit done");
    return UTIL_SUCCESS;
}

int32_t a2d_command_task_add(const char *json_str, int32_t *added_task_count)
{
    if (cmd_task_list == NULL || json_str == NULL) 
    {
        UTIL_LOG_E("a2d_protocol add task failed");
        return UTIL_ERR_INVALID_PARAM;
    }

    cJSON *root = cJSON_Parse(json_str);
    if (root == NULL) return UTIL_ERR_FAIL;

    cJSON *tasks = cJSON_GetObjectItemCaseSensitive(root, "commandTasks");
    if (tasks == NULL || !cJSON_IsArray(tasks)) {
        cJSON_Delete(root);
        return UTIL_ERR_NOT_FOUND;
    }


    if (util_mutex_lock(cmd_list_mutex, 100) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_TIMEOUT;
    }

    int32_t added = 0;
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, tasks)
    {
        cJSON *action_id = cJSON_GetObjectItemCaseSensitive(item, "action_id");
        cJSON *device_id = cJSON_GetObjectItemCaseSensitive(item, "device_id");
        cJSON *commands  = cJSON_GetObjectItemCaseSensitive(item, "commands");

        if (action_id == NULL || device_id == NULL || commands == NULL) {
            continue;   /* 略过格式异常条目 */
            UTIL_LOG_E("add task %s failed", action_id);
        }

         bool is_duplicate = false;

        for (util_list_node_t *list_node = cmd_task_list->head; list_node != NULL; list_node = list_node->next) {
            a2d_command_task_node_t *existing_node = (a2d_command_task_node_t *)list_node->data;
            if (strcmp(existing_node->action_id, action_id->valuestring) == 0) {
                is_duplicate = true;
                UTIL_LOG_D("Duplicate action_id found: %s", action_id->valuestring);
                break; 
            }
        }

        if (is_duplicate) {
            UTIL_LOG_I("Duplicate action_id [%s], skipping task.", action_id->valuestring);
            continue; // 跳过重复任务
        }

        a2d_command_task_node_t *node = (a2d_command_task_node_t *)util_malloc(sizeof(*node));
        if (node == NULL) 
        {   
            UTIL_LOG_E("create task node failed");
            break;
        }   
        memset(node, 0, sizeof(*node)); /* 清零 */
        node->is_requested = false;
        
        /* 如果action_id为NULL，则设置为空字符串 */
        if (action_id != NULL && cJSON_IsString(action_id)) {
            strncpy(node->action_id, action_id->valuestring, A2D_LEN_ACTION_ID - 1);
        } else {
            node->action_id[0] = '\0';  /* 设置为空字符串 */
        }

        if (cJSON_IsArray(commands)) {
        /* commands 是数组*/
            node->commands_json = cJSON_PrintUnformatted(commands);
            node->results       = NULL;
            if(util_list_add(cmd_task_list, node)==UTIL_SUCCESS)
            {
                UTIL_LOG_D("add task %s", node->commands_json);
                added++;
            }else{
                _data_free(node);
                UTIL_LOG_E("add task %s failed", node->commands_json);
            }
        }
    }
    util_mutex_unlock(cmd_list_mutex);
    cJSON_Delete(root);

    *added_task_count = added;

    if (added == 0) 
    {   
        return UTIL_ERR_FAIL;
        UTIL_LOG_E("add no task ");
    }

    return UTIL_SUCCESS;
}

int32_t a2d_command_task_get(a2d_command_task_node_t **out)
{
    if (!out) return UTIL_ERR_INVALID_PARAM;

    if (util_mutex_lock(cmd_list_mutex, 100) != UTIL_SUCCESS)
    return UTIL_ERR_TIMEOUT;


    a2d_command_task_node_t *node =(a2d_command_task_node_t *)util_list_get(cmd_task_list);

    util_mutex_unlock(cmd_list_mutex);

    if (!node || node->results!=NULL || node->is_requested==true) 
    {
       // UTIL_LOG_D("no task or task is completed");
        return UTIL_ERR_FAIL;  
    }
    
    *out = node;
    return UTIL_SUCCESS;
}

//查询任务节点是否完成，发送结果
int32_t a2d_command_task_result_send(const char *user_id,const char *device_id)
{
    /* 参数与前置条件检查 */
    if(cmd_task_list == NULL)
    {
        UTIL_LOG_D("cmd_task_list is NULL");
        return UTIL_ERR_FAIL;
    }

    if ( user_id == NULL ||device_id == NULL || cmd_send_cb == NULL)
    {
        UTIL_LOG_E("user_id or device_id is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }

    /* --- 1. 加锁并只读首节点 --- */
    if (util_mutex_lock(cmd_list_mutex, 100) != UTIL_SUCCESS)
        return UTIL_ERR_TIMEOUT;                              

    a2d_command_task_node_t *head =(a2d_command_task_node_t *)util_list_get(cmd_task_list);

    //这里之后做一个超时任务处理
    if (head == NULL || head->results == NULL || head->is_requested==true || head->results->is_complete==false ) {              /* 未完成或者已经发送请求 */
        util_mutex_unlock(cmd_list_mutex);
        return UTIL_ERR_FAIL;
    }
    
    /* --- 2. 解锁，后续操作不影响队列 --- */
    util_mutex_unlock(cmd_list_mutex);

    /* --- 3. 组包 JSON --- */
    char req_id[A2D_LEN_REQUEST_ID];
    _a2d_gen_request_id(req_id);

    cJSON *root  = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "request_id", req_id);
    cJSON_AddStringToObject(root, "user_id",    user_id);
    cJSON *array = cJSON_AddArrayToObject(root, "commandResults");
    cJSON *obj   = cJSON_CreateObject();

    cJSON_AddStringToObject(obj, "action_id",  head->action_id);
    cJSON_AddStringToObject(obj, "device_id",  device_id);

    if (head->results->response_json) {
        cJSON *response_obj = cJSON_Parse(head->results->response_json);
        if (response_obj) {
            cJSON_AddItemToObject(obj, "response", response_obj);
        }
    }

    cJSON_AddStringToObject(obj, "status", head->results->status);

    if(strcmp(head->results->message, "") != 0)
    {
        cJSON_AddStringToObject(obj, "message", head->results->message);
    }

    cJSON_AddItemToArray(array, obj);

    char *body = cJSON_PrintUnformatted(root);                
    cJSON_Delete(root);

    if (!body) {
        UTIL_LOG_E("print json failed");
        return UTIL_ERR_FAIL;
    }
    
    /* --- 4. 调用回调发送请求--- */
    int32_t send_ret = cmd_send_cb(body);

    cJSON_free(body);           

    if(send_ret != UTIL_SUCCESS) {
        UTIL_LOG_E("send command result failed");
        return UTIL_ERR_FAIL;
    }else{
        UTIL_LOG_I("send command result success");
        head->is_requested = true;
    }

    return UTIL_SUCCESS;
}

int32_t a2d_command_task_delete(a2d_command_result_t **results_to_release_out)
{
    // 参数校验
    if (results_to_release_out == NULL) {
        return UTIL_ERR_INVALID_PARAM;
    }
    // 初始化输出参数
    *results_to_release_out = NULL;

    if (util_mutex_lock(cmd_list_mutex, 100) != UTIL_SUCCESS) {
        return UTIL_ERR_TIMEOUT;
    }

    // 从队列中获取头节点的数据指针，但不立即移除
    a2d_command_task_node_t *head_node_data = (a2d_command_task_node_t *)util_list_get(cmd_task_list);

    if (head_node_data == NULL) { // 队列已空
        util_mutex_unlock(cmd_list_mutex);
        return UTIL_ERR_NOT_FOUND;
    }

    // 1. 将 results 指针通过出参“透传”出去
    *results_to_release_out = head_node_data->results;

    // 2. 将节点从链表中正式移除
    util_list_remove(cmd_task_list, head_node_data);

    util_mutex_unlock(cmd_list_mutex);

    // 3. 在锁外安全地释放节点自身内存
    //    _data_free 只会释放 node 和 commands_json
    UTIL_LOG_I("[A2D] node deleted: %s. Caller is now responsible for freeing results.", head_node_data->action_id);
    _data_free(head_node_data);

    return UTIL_SUCCESS;
}

//生成属性上报请求体
int32_t a2d_gen_property_report_body(const char *user_id,const char *device_id, const a2d_device_report_t *report,char *buf, size_t buf_size)
{
        if (user_id == NULL || device_id == NULL || report == NULL || buf == NULL || buf_size ==0 ) {
            return UTIL_ERR_INVALID_PARAM;
        }

        char req_id[A2D_LEN_REQUEST_ID];
        _a2d_gen_request_id(req_id);

        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "request_id", req_id);
        cJSON_AddStringToObject(root, "user_id",    user_id);
        cJSON_AddStringToObject(root, "device_id",  device_id);

        cJSON *props = cJSON_AddArrayToObject(root, "properties");
        uint8_t i;
        for (i = 0; i < report->prop_count; ++i) {
            const a2d_property_t *p = &(report->properties[i]);
            cJSON *property = cJSON_CreateObject();
            cJSON_AddStringToObject(property, "identifier", p->identifier);
            cJSON_AddStringToObject(property, "value",      p->value);
            cJSON_AddStringToObject(property, "timestamp",  p->timestamp);
            cJSON_AddItemToArray(props, property);
        }

        /* 尝试直接打印到调用者给定缓冲区 */
        int32_t ret = cJSON_PrintPreallocated(root, buf, (int32_t)buf_size, 0);
        cJSON_Delete(root);

        if (ret == 0) return UTIL_ERR_FAIL;   /* 缓冲区不够 */
        return UTIL_SUCCESS;
}

//生成获取指令请求体
int32_t a2d_gen_get_command_body(const char *user_id,const char *device_id, char *buf, size_t buf_size)
{
    if (user_id == NULL || device_id == NULL || buf == NULL || buf_size == 0) {
        return UTIL_ERR_INVALID_PARAM;
    }

    char req_id[A2D_LEN_REQUEST_ID];
    _a2d_gen_request_id(req_id); 

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return UTIL_ERR_FAIL;
    }

    cJSON_AddStringToObject(root, "request_id", req_id);
    cJSON_AddStringToObject(root, "user_id",    user_id);
    cJSON_AddStringToObject(root, "device_id",  device_id);

    int32_t ret = cJSON_PrintPreallocated(root, buf, (int32_t)buf_size, 0 );

    cJSON_Delete(root);

    if (!ret) {
        UTIL_LOG_E("Buffer too small . Required size is larger than " PRI_SIZET ".", buf_size);
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}