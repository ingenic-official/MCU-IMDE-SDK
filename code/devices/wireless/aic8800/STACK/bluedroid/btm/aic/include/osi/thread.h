/*
 * SPDX-FileCopyrightText: 2015-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Ported to RTOS (adapt/osi); API compatible with ESP-IDF osi.
 */

#ifndef __THREAD_H__
#define __THREAD_H__

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "osi/semaphore.h"

#define OSI_THREAD_MAX_TIMEOUT OSI_SEM_MAX_TIMEOUT

struct osi_thread;
struct osi_event;

typedef struct osi_thread osi_thread_t;
typedef void (*osi_thread_func_t)(void *context);

typedef enum {
	OSI_THREAD_CORE_0 = 0,
	OSI_THREAD_CORE_1,
	OSI_THREAD_CORE_AFFINITY,
} osi_thread_core_t;

osi_thread_t *osi_thread_create(const char *name, size_t stack_size, int priority,
                                osi_thread_core_t core, uint8_t work_queue_num,
                                const size_t work_queue_len[]);
void osi_thread_free(osi_thread_t *thread);
bool osi_thread_post(osi_thread_t *thread, osi_thread_func_t func, void *context,
                     int queue_idx, uint32_t timeout);
bool osi_thread_post_from_timer(osi_thread_t *thread, osi_thread_func_t func,
                                void *context, int queue_idx);
bool osi_thread_set_priority(osi_thread_t *thread, int priority);
const char *osi_thread_name(osi_thread_t *thread);
int osi_thread_queue_wait_size(osi_thread_t *thread, int wq_idx);
struct osi_event *osi_event_create(osi_thread_func_t func, void *context);
bool osi_event_bind(struct osi_event *event, osi_thread_t *thread, int queue_idx);
void osi_event_delete(struct osi_event *event);
bool osi_thread_post_event(struct osi_event *event, uint32_t timeout);

#endif
