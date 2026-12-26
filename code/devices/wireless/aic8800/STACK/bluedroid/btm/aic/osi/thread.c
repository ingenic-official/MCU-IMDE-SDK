/******************************************************************************
 *
 *  Copyright (C) 2014 Google, Inc.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at:
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *  Ported to RTOS (adapt/osi); API compatible with ESP-IDF osi.
 *
 ******************************************************************************/

#include <string.h>
#include "osi/allocator.h"
#include "osi/mutex.h"
#include "osi/semaphore.h"
#include "osi/thread.h"
#include "rtos_port.h"

/* osi_thread task_id 从 40 起递增, 避开已占用编号:
 *   0  — 若干任务当“无编号”(wifi_init / bt_uart / tcp_ack 等)
 *   1–10 — enum aic_task_id:
 *          CONTROL, SUPPLICANT, SDIO_DATRX, SDIO_OOBIRQ, SDIO_PWRCTL,
 *          FHOST_TX, FHOST_RX, CLI_CMD, RWNX_TIMER, RWNX_APM
 *   20 — NimBLE 宿主 ble_hs (nimble_boot.c HOST_TASK_ID)
 *   21 — HCI RX (aic_hci.c HCI_RX_TASK_ID)
 */
#define BLUEDROID_OSI_TASK_ID_BASE 40

struct work_item {
	osi_thread_func_t func;
	void *context;
};

struct work_queue {
	rtos_queue queue;
	size_t capacity;
};

struct osi_thread {
	rtos_task_handle task;
	char name[16];
	bool stop;
	uint8_t work_queue_num;
	struct work_queue **work_queues;
	osi_sem_t work_sem;
	osi_sem_t stop_sem;
};

struct osi_thread_start_arg {
	osi_thread_t *thread;
	osi_sem_t start_sem;
};

struct osi_event {
	struct work_item item;
	osi_mutex_t lock;
	uint16_t is_queued;
	uint16_t queue_idx;
	osi_thread_t *thread;
};

static const size_t DEFAULT_WORK_QUEUE_CAPACITY = 100;
static int s_next_task_id = BLUEDROID_OSI_TASK_ID_BASE;

static int timeout_to_rtos(uint32_t timeout)
{
	return (timeout == OSI_THREAD_MAX_TIMEOUT) ? -1 : (int)timeout;
}

static struct work_queue * osi_work_queue_create(size_t capacity)
{
	struct work_queue *wq;

	if (capacity == 0) {
		return NULL;
	}
	wq = (struct work_queue *)osi_malloc(sizeof(*wq));
	if (wq == NULL) {
		return NULL;
	}
	wq->capacity = capacity;
	if (aicwf_rtos_queue_create((int)sizeof(struct work_item), (int)capacity,
	                            &wq->queue, "bthq") != 0) {
		osi_free(wq);
		return NULL;
	}
	return wq;
}

static void osi_work_queue_delete(struct work_queue *wq)
{
	if (wq == NULL) {
		return;
	}
	if (wq->queue != NULL) {
		aicwf_rtos_queue_delete(wq->queue);
		wq->queue = NULL;
	}
	osi_free(wq);
}

static bool osi_work_queue_get(struct work_queue *wq, struct work_item *item)
{
	if (wq == NULL || wq->queue == NULL || item == NULL) {
		return false;
	}
	return aicwf_rtos_queue_read(wq->queue, sizeof(*item), item, 0, false) == 0;
}

static bool osi_work_queue_put(struct work_queue *wq, const struct work_item *item, uint32_t timeout)
{
	if (wq == NULL || wq->queue == NULL || item == NULL) {
		return false;
	}
	return aicwf_rtos_queue_write(wq->queue, sizeof(*item), (void *)item,
	                             timeout_to_rtos(timeout), false) == 0;
}

static bool osi_work_queue_put_from_timer(struct work_queue *wq, const struct work_item *item)
{
	if (wq == NULL || wq->queue == NULL || item == NULL) {
		return false;
	}
	/* aicwf_rtos_queue_write(timeout=0) still waits 1 tick (ms_to_tick
	 * never returns 0) → TX_WAIT_ERROR on the timer thread. */
	return aicwf_rtos_queue_write_intimer(wq->queue, sizeof(*item),
	                                      (void *)item, 0, false) == 0;
}

static void osi_thread_worker(void *arg)
{
	struct osi_thread_start_arg *start = (struct osi_thread_start_arg *)arg;
	osi_thread_t *thread = start->thread;

	osi_sem_give(&start->start_sem);

	for (;;) {
		int idx = 0;
		struct work_item item;

		osi_sem_take(&thread->work_sem, OSI_SEM_MAX_TIMEOUT);
		if (thread->stop) {
			break;
		}
		while (!thread->stop && idx < thread->work_queue_num) {
			if (osi_work_queue_get(thread->work_queues[idx], &item)) {
				if (item.func != NULL) {
					item.func(item.context);
				}
				idx = 0;
			} else {
				idx++;
			}
		}
	}

	{
		rtos_task_handle self = aicwf_rtos_get_current_task();
		thread->task = NULL;
		osi_sem_give(&thread->stop_sem);
		aicwf_rtos_task_delete(self);
	}
}

static int osi_thread_join(osi_thread_t *thread, uint32_t wait_ms)
{
	return osi_sem_take(&thread->stop_sem, wait_ms);
}

static void osi_thread_stop(osi_thread_t *thread)
{
	int ret;

	thread->stop = true;
	osi_sem_give(&thread->work_sem);
	ret = osi_thread_join(thread, 1000);
	if (ret != 0 && thread->task != NULL) {
		aicwf_rtos_task_delete(thread->task);
		thread->task = NULL;
	}
}

static void osi_thread_destroy_queues(osi_thread_t *thread)
{
	int i;

	if (thread->work_queues == NULL) {
		return;
	}
	for (i = 0; i < thread->work_queue_num; i++) {
		if (thread->work_queues[i] != NULL) {
			osi_work_queue_delete(thread->work_queues[i]);
			thread->work_queues[i] = NULL;
		}
	}
	osi_free(thread->work_queues);
	thread->work_queues = NULL;
}

osi_thread_t * osi_thread_create(const char *name, size_t stack_size, int priority,
                  osi_thread_core_t core, uint8_t work_queue_num,
                  const size_t work_queue_len[])
{
	osi_thread_t *thread;
	struct osi_thread_start_arg start_arg;
	uint16_t stack;
	uint32_t stack_words;
	int tid;
	int i;

	memset(&start_arg, 0, sizeof(start_arg));
	/* core affinity has no aicwf_rtos equivalent; ignored (see README). */
	(void)core;

	if (stack_size == 0 ||
	    core < OSI_THREAD_CORE_0 || core > OSI_THREAD_CORE_AFFINITY ||
	    work_queue_num == 0 || work_queue_len == NULL) {
		return NULL;
	}

	thread = (osi_thread_t *)osi_calloc(sizeof(*thread));
	if (thread == NULL) {
		return NULL;
	}
	thread->stop = false;
	thread->work_queue_num = work_queue_num;
	if (name != NULL) {
		strncpy(thread->name, name, sizeof(thread->name) - 1);
	} else {
		strncpy(thread->name, "bthd", sizeof(thread->name) - 1);
	}

	thread->work_queues = (struct work_queue **)osi_calloc(
		sizeof(struct work_queue *) * work_queue_num);
	if (thread->work_queues == NULL) {
		goto err;
	}
	for (i = 0; i < work_queue_num; i++) {
		size_t qlen = work_queue_len[i] ? work_queue_len[i] : DEFAULT_WORK_QUEUE_CAPACITY;
		thread->work_queues[i] = osi_work_queue_create(qlen);
		if (thread->work_queues[i] == NULL) {
			goto err;
		}
	}

	if (osi_sem_new(&thread->work_sem, 1, 0) != 0) {
		goto err;
	}
	if (osi_sem_new(&thread->stop_sem, 1, 0) != 0) {
		goto err;
	}
	if (osi_sem_new(&start_arg.start_sem, 1, 0) != 0) {
		goto err;
	}

	/* osi_thread_create's stack_size follows the ESP-IDF contract and is in
	 * bytes, while aicwf_rtos_task_create/xTaskCreate take StackType_t words.
	 * Without the conversion every Bluedroid task reserves 4x its intended
	 * stack and exhausts the SDK FreeRTOS heap. */
	if (stack_size < 128u) {
		stack_size = 128u;
	}
	stack_words = (uint32_t)((stack_size + 3U) / 4U);
	if (stack_words > 0xffffu) {
		stack_words = 0xffffu;
	}
	stack = (uint16_t)stack_words;
	tid = s_next_task_id++;
	start_arg.thread = thread;
	if (aicwf_rtos_task_create(osi_thread_worker, thread->name, tid, stack,
	                           &start_arg, (rtos_prio)priority, &thread->task) != 0) {
		goto err;
	}

	osi_sem_take(&start_arg.start_sem, OSI_SEM_MAX_TIMEOUT);
	osi_sem_free(&start_arg.start_sem);
	return thread;

err:
	if (start_arg.start_sem != NULL) {
		osi_sem_free(&start_arg.start_sem);
	}
	if (thread->task != NULL) {
		aicwf_rtos_task_delete(thread->task);
		thread->task = NULL;
	}
	osi_thread_destroy_queues(thread);
	if (thread->work_sem != NULL) {
		osi_sem_free(&thread->work_sem);
	}
	if (thread->stop_sem != NULL) {
		osi_sem_free(&thread->stop_sem);
	}
	osi_free(thread);
	return NULL;
}

void osi_thread_free(osi_thread_t *thread)
{
	if (thread == NULL) {
		return;
	}
	osi_thread_stop(thread);
	osi_thread_destroy_queues(thread);
	if (thread->work_sem != NULL) {
		osi_sem_free(&thread->work_sem);
	}
	if (thread->stop_sem != NULL) {
		osi_sem_free(&thread->stop_sem);
	}
	osi_free(thread);
}

bool osi_thread_post(osi_thread_t *thread, osi_thread_func_t func, void *context,
                int queue_idx, uint32_t timeout)
{
	struct work_item item;

	if (thread == NULL || func == NULL) {
		return false;
	}
	if (queue_idx < 0 || queue_idx >= thread->work_queue_num) {
		return false;
	}
	item.func = func;
	item.context = context;
	if (!osi_work_queue_put(thread->work_queues[queue_idx], &item, timeout)) {
		return false;
	}
	osi_sem_give(&thread->work_sem);
	return true;
}

bool osi_thread_post_from_timer(osi_thread_t *thread, osi_thread_func_t func,
                           void *context, int queue_idx)
{
	struct work_item item;

	if (thread == NULL || func == NULL) {
		return false;
	}
	if (queue_idx < 0 || queue_idx >= thread->work_queue_num) {
		return false;
	}
	item.func = func;
	item.context = context;
	if (!osi_work_queue_put_from_timer(thread->work_queues[queue_idx], &item)) {
		return false;
	}
	osi_sem_give(&thread->work_sem);
	return true;
}

bool osi_thread_set_priority(osi_thread_t *thread, int priority)
{
	if (thread == NULL || thread->task == NULL) {
		return false;
	}
	aicwf_rtos_task_set_priority(thread->task, (uint32_t)priority);
	return true;
}

const char * osi_thread_name(osi_thread_t *thread)
{
	if (thread == NULL) {
		return "";
	}
	return thread->name;
}

int osi_thread_queue_wait_size(osi_thread_t *thread, int wq_idx)
{
	if (thread == NULL || thread->work_queues == NULL) {
		return -1;
	}
	if (wq_idx < 0 || wq_idx >= thread->work_queue_num ||
	    thread->work_queues[wq_idx] == NULL) {
		return -1;
	}
	return aicwf_rtos_queue_cnt(thread->work_queues[wq_idx]->queue);
}

struct osi_event * osi_event_create(osi_thread_func_t func, void *context)
{
	struct osi_event *event;

	event = (struct osi_event *)osi_calloc(sizeof(*event));
	if (event == NULL) {
		return NULL;
	}
	if (osi_mutex_new(&event->lock) != 0) {
		osi_free(event);
		return NULL;
	}
	event->item.func = func;
	event->item.context = context;
	return event;
}

void osi_event_delete(struct osi_event *event)
{
	if (event == NULL) {
		return;
	}
	osi_mutex_free(&event->lock);
	memset(event, 0, sizeof(*event));
	osi_free(event);
}

bool osi_event_bind(struct osi_event *event, osi_thread_t *thread, int queue_idx)
{
	if (event == NULL || event->thread != NULL) {
		return false;
	}
	if (thread == NULL || queue_idx < 0 || queue_idx >= thread->work_queue_num) {
		return false;
	}
	event->thread = thread;
	event->queue_idx = (uint16_t)queue_idx;
	return true;
}

static void osi_thread_generic_event_handler(void *context)
{
	struct osi_event *event = (struct osi_event *)context;

	if (event != NULL && event->item.func != NULL) {
		osi_mutex_lock(&event->lock, OSI_MUTEX_MAX_TIMEOUT);
		event->is_queued = 0;
		osi_mutex_unlock(&event->lock);
		event->item.func(event->item.context);
	}
}

bool osi_thread_post_event(struct osi_event *event, uint32_t timeout)
{
	bool ret = false;
	uint16_t acquire_cnt;

	if (event == NULL || event->thread == NULL) {
		return false;
	}
	if (event->queue_idx >= event->thread->work_queue_num) {
		return false;
	}
	if (event->is_queued == 0) {
		osi_mutex_lock(&event->lock, OSI_MUTEX_MAX_TIMEOUT);
		event->is_queued += 1;
		acquire_cnt = event->is_queued;
		osi_mutex_unlock(&event->lock);
		if (acquire_cnt == 1) {
			ret = osi_thread_post(event->thread, osi_thread_generic_event_handler,
			                     event, event->queue_idx, timeout);
			if (!ret) {
				osi_mutex_lock(&event->lock, OSI_MUTEX_MAX_TIMEOUT);
				event->is_queued = 0;
				osi_mutex_unlock(&event->lock);
			}
		}
	}
	return ret;
}
