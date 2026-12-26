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

#include "c_utils.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
// extern uint8_t _log_level;

util_list_t *util_list_init(int32_t max_count)
{
    util_list_t *list;

    list = (util_list_t *)util_list_malloc(sizeof(util_list_t));
    if (list == NULL) {
        return NULL;
    }

    list->head = NULL;
    list->tail = NULL;
    list->node_count = 0;

    if(max_count) {
        list->max_count = max_count;
    } else {
        list->max_count = LIST_MAX_COUNT;
    }

    return list;
}

// 仅释放node指针，node下data指针需要用户手动释放
void util_list_destroy(util_list_t *list)
{
    util_list_destroy_with_data(list, NULL);
}

void util_list_destroy_with_data(util_list_t *list, util_list_destory_data destory_func)
{
    util_list_node_t *node = NULL;
    util_list_node_t *next = NULL;

    if (list == NULL) {
        return;
    }

    node = list->head;
    while (node) {
        if (node->data && destory_func) {
            destory_func(node->data);
        }
        next = node->next;
        util_list_free(node);
        node = next;
    }

    util_list_free(list);
}

void *util_list_get(util_list_t *list)
{
    if (list == NULL) {
        return NULL;
    }

    if (list->node_count > 0 && list->head) {
        return list->head->data;
    }

    return NULL;
}

// 在链表最后插入新数据
int32_t util_list_add(util_list_t *list, void *data)
{
    util_list_node_t *new_node;

    if (list == NULL) {
        return UTIL_ERR_INVALID_PARAM;
    }

    if (list->node_count >= list->max_count) {
        return UTIL_ERR_UNEXPECT;
    }
    // UTIL_LOG_D("cur count %d", list->node_count);

    // 添加数据时去重
    if (util_list_found(list, data) == true) {
        return UTIL_ERR_ALREADY;
    }

    new_node = (util_list_node_t *)util_list_malloc(sizeof(util_list_node_t));
    if (new_node == NULL) {
        return UTIL_ERR_NO_MEMORY;
    }
    new_node->data = data;
    // UTIL_LOG_D("new_node %p", new_node);

    new_node->next = NULL;
    if (list->tail) {
        list->tail->next = new_node;
        list->tail = new_node;
    } else {
        list->head = list->tail = new_node;
    }

    list->node_count++;

    // UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

// 在链表头插入新数据
int32_t util_list_add_head(util_list_t *list, void *data)
{
    util_list_node_t *new_node;

    if (list == NULL) {
        return UTIL_ERR_INVALID_PARAM;
    }

    if (list->node_count >= list->max_count) {
        return UTIL_ERR_UNEXPECT;
    }
    // UTIL_LOG_D("cur count %d", list->node_count);

    // 添加数据时去重
    if (util_list_found(list, data) == true) {
        return UTIL_ERR_ALREADY;
    }

    new_node = (util_list_node_t *)util_list_malloc(sizeof(util_list_node_t));
    if (new_node == NULL) {
        return UTIL_ERR_NO_MEMORY;
    }
    new_node->data = data;
    // UTIL_LOG_D("new_node %p", new_node);

    new_node->next = list->head;
    list->head = new_node;
    if (list->tail == NULL) {
        list->tail = new_node;
    }

    list->node_count++;

    // UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

// 从链表中删除数据*data, 该函数不释放data
int32_t util_list_remove(util_list_t *list, void *data)
{
    util_list_node_t *prev_node, *node;

    if (list == NULL) {
        return UTIL_ERR_INVALID_PARAM;
    }

    if (list->node_count <= 0) {
        return UTIL_ERR_UNEXPECT;
    }

    node = list->head;
    prev_node = NULL;
    while (node) {
        if (node->data == data) {
            if (prev_node) {
                prev_node->next = node->next;
                if (list->tail == node) {
                    list->tail = prev_node;
                }
            } else {
                list->head = node->next;
                if (list->tail == node) {
                    list->tail = NULL;
                }
            }
            util_list_free(node);
            list->node_count--;

            return UTIL_SUCCESS;
        }
        prev_node = node;
        node = node->next;
    }

    return UTIL_ERR_NOT_FOUND;
}

int32_t util_list_get_count(util_list_t *list)
{
    if (list == NULL) {
        return 0;
    }

    return list->node_count;
}

util_list_node_t *util_list_get_node_by_index(util_list_t *list, int32_t idx)
{
    util_list_node_t *node;

    if (list == NULL || idx < 0) {
        return NULL;
    }

    node = list->head;
    while (idx > 0) {
        if (node == NULL) {
            break;
        }
        node = node->next;
        idx--;
    }

    if (node) {
        return node;
    } else {
        return NULL;
    }
}

bool util_list_found(util_list_t *list, void *data)
{
    util_list_node_t *node;

    if (list == NULL) {
        return false;
    }

    util_list_foreach(list, node) {
        if (node->data == data) {
            return true;
        }
    }

    return false;
}


