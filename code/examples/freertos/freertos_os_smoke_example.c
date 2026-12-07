/*
 * FreeRTOS OS smoke test example.
 *
 * Copy this file's functions into main.c and call
 * example_freertos_os_smoke_start() after early hardware init.
 */

#include "os/os.h"
#include "im_error.h"
#include "im_log.h"
#include "im_types.h"

typedef struct {
    thread_ptr_t producer_thread;
    thread_ptr_t consumer_thread;
    mutex_t lock;
    semaphore_t ready_sem;
    volatile uint32_t produced_count;
    uint32_t period_ms;
    bool running;
} example_freertos_os_smoke_t;

static example_freertos_os_smoke_t s_example_freertos_os_smoke;

static void example_freertos_os_producer_task(void *data)
{
    example_freertos_os_smoke_t *example;
    uint32_t next_count;

    example = (example_freertos_os_smoke_t *)data;

    while (example->running) {
        os_msleep(example->period_ms);

        os_mutex_lock(&example->lock);

        example->produced_count++;
        next_count = example->produced_count;

        os_mutex_unlock(&example->lock);

        os_semaphore_post(&example->ready_sem);
        IM_LOGI("freertos producer: count=%u", next_count);
    }

    os_thread_delete(NULL);
}

static void example_freertos_os_consumer_task(void *data)
{
    example_freertos_os_smoke_t *example;
    uint32_t snapshot;

    example = (example_freertos_os_smoke_t *)data;

    while (example->running) {
        if (os_semaphore_wait_timeout(&example->ready_sem,
                                   (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0) {
            continue;
        }

        os_mutex_lock(&example->lock);

        snapshot = example->produced_count;

        os_mutex_unlock(&example->lock);

        IM_LOGI("freertos consumer: count=%u", snapshot);
        os_thread_yield();
    }

    os_thread_delete(NULL);
}

/*
 * Quick validation sequence:
 * 1. Ensure CONFIG_OS_BACKEND_FREERTOS=y.
 * 2. Call this function once after console/timer init.
 * 3. Expected log stream:
 *    - "freertos smoke: start scheduler"
 *    - periodic "freertos producer/consumer" counts.
 *
 * Change only the two marked lines if you need a different task cadence
 * or stack size.
 */
error_code_t example_freertos_os_smoke_start(void)
{
    example_freertos_os_smoke_t *example;

    example = &s_example_freertos_os_smoke;
    example->period_ms = 1000U;
    example->running = true;
    example->produced_count = 0U;

    os_mutex_init(&example->lock);
    if (os_semaphore_init(&example->ready_sem, 0U) != 0) {
        return IM_ERR_BUSY;
    }

    example->producer_thread = os_thread_create("frt_prod",
                                             2048U,
                                             example_freertos_os_producer_task,
                                             example);
    if (example->producer_thread == NULL) {
        return IM_ERR_BUSY;
    }

    example->consumer_thread = os_thread_create("frt_cons",
                                             2048U,
                                             example_freertos_os_consumer_task,
                                             example);
    if (example->consumer_thread == NULL) {
        os_thread_delete(example->producer_thread);
        return IM_ERR_BUSY;
    }

    os_thread_set_priority(example->producer_thread, OS_priority_normal);
    os_thread_set_priority(example->consumer_thread, OS_priority_high);

    IM_LOGI("freertos smoke: start scheduler");
    os_start_scheduler();
    return IM_ERR_NOT_READY;
}
