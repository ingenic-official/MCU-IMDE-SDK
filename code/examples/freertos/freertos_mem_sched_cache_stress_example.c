/*
 * FreeRTOS memory/scheduler/cache stress example.
 *
 * Copy this file's functions into the application, or compile this file into
 * the target and call example_freertos_mem_sched_cache_stress_start() after
 * early hardware init. If the scheduler is not running yet, the start function
 * creates tasks and starts it.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "im_cache.h"
#include "im_config.h"
#include "im_error.h"
#include "im_log.h"
#include "im_types.h"
#include "os/os.h"

#define EXAMPLE_STRESS_WORKER_COUNT        4U
#define EXAMPLE_STRESS_MALLOC_SLOTS        4U
/* 0 means run forever until stop is requested or an error is detected. */
#define EXAMPLE_STRESS_DEFAULT_ITERATIONS  0ULL
#define EXAMPLE_STRESS_WORKER_STACK_SIZE   3072U
#define EXAMPLE_STRESS_MONITOR_STACK_SIZE  2048U
#define EXAMPLE_STRESS_MONITOR_PERIOD_MS   1000U
#define EXAMPLE_STRESS_YIELD_MASK          0x07U
#define EXAMPLE_STRESS_SLEEP_MASK          0x1fU

typedef struct example_mem_sched_cache_stress example_mem_sched_cache_stress_t;

typedef struct {
    example_mem_sched_cache_stress_t *owner;
    thread_ptr_t thread;
    const char *name;
    os_priority_id priority;
    uint32_t id;
    uint32_t seed;
    uint64_t iterations;
    uint32_t base_size;
    volatile uint64_t pass_count;
    volatile uint64_t fail_count;
    volatile uint64_t bytes_checked;
} example_stress_worker_t;

struct example_mem_sched_cache_stress {
    thread_ptr_t monitor_thread;
    example_stress_worker_t workers[EXAMPLE_STRESS_WORKER_COUNT];
    volatile bool active;
    volatile bool stop_requested;
    volatile bool failure_seen;
    volatile uint32_t worker_count;
    volatile uint32_t finished_workers;
    uint32_t failure_worker_id;
    uint64_t failure_iteration;
    error_code_t failure_code;
};

static example_mem_sched_cache_stress_t s_mem_sched_cache_stress;

static void *example_stress_malloc(size_t size)
{
#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
    return pvPortMalloc(size);
#else
    return malloc(size);
#endif
}

static void example_stress_free(void *ptr)
{
    if (ptr == NULL) {
        return;
    }

#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
    vPortFree(ptr);
#else
    free(ptr);
#endif
}

static const char *example_stress_malloc_api_name(void)
{
#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
    return "pvPortMalloc/vPortFree";
#else
    return "malloc/free";
#endif
}

static size_t example_stress_heap_free_size(void)
{
#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
    return xPortGetFreeHeapSize();
#else
    return 0U;
#endif
}

static uint8_t example_stress_pattern(uint32_t seed,
                                      uint32_t iteration,
                                      size_t index,
                                      uint32_t phase)
{
    uint32_t value;

    value = seed;
    value ^= iteration * 37U;
    value ^= phase * 0x5dU;
    value += (uint32_t)index * 13U;
    value ^= (uint32_t)(index >> 3U);
    return (uint8_t)value;
}

static void example_stress_fill(uint8_t *buffer,
                                size_t size,
                                uint32_t seed,
                                uint32_t iteration,
                                uint32_t phase)
{
    size_t index;

    for (index = 0U; index < size; index++) {
        buffer[index] = example_stress_pattern(seed, iteration, index, phase);
    }
}

static error_code_t example_stress_verify(const uint8_t *buffer,
                                          size_t size,
                                          uint32_t seed,
                                          uint32_t iteration,
                                          uint32_t phase)
{
    size_t index;
    uint8_t expected;

    for (index = 0U; index < size; index++) {
        expected = example_stress_pattern(seed, iteration, index, phase);
        if (buffer[index] != expected) {
            IM_LOGE("freertos mem/cache stress: verify failed index=%u got=0x%02x expect=0x%02x",
                    (unsigned int)index,
                    buffer[index],
                    expected);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

static void example_stress_record_failure(example_stress_worker_t *worker,
                                          uint64_t iteration,
                                          error_code_t code,
                                          const char *step)
{
    example_mem_sched_cache_stress_t *stress;

    stress = worker->owner;

    os_enter_critical();

    if (!stress->failure_seen) {
        stress->failure_seen = true;
        stress->failure_worker_id = worker->id;
        stress->failure_iteration = iteration;
        stress->failure_code = code;
    }
    stress->stop_requested = true;
    worker->fail_count++;

    os_exit_critical();

    IM_LOGE("freertos mem/cache stress: worker=%u iter=%llu step=%s code=%u",
            (unsigned int)worker->id,
            (unsigned long long)iteration,
            step,
            (unsigned int)code);
}

static error_code_t example_stress_cache_memtest(example_stress_worker_t *worker,
                                                 void *memory,
                                                 size_t size,
                                                 uint32_t iteration,
                                                 uint32_t phase)
{
    uint8_t *buffer;
    error_code_t ret;

    if ((memory == NULL) || (size == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    buffer = (uint8_t *)memory;

    example_stress_fill(buffer, size, worker->seed, iteration, phase);
    sys_cache_data_clean_by_addr(buffer, size);
    sys_cache_data_prefetch_by_addr(buffer, size);
    sys_cache_data_invalidate_by_addr(buffer, size);

    ret = example_stress_verify(buffer, size, worker->seed, iteration, phase);
    if (ret != IM_OK) {
        return ret;
    }

    example_stress_fill(buffer, size, worker->seed ^ 0xa5a5a5a5U, iteration, phase + 1U);
    sys_cache_data_clean_by_addr(buffer, size);
    sys_cache_data_prefetch_by_addr(buffer, size);
    sys_cache_data_invalidate_by_addr(buffer, size);

    ret = example_stress_verify(buffer,
                                size,
                                worker->seed ^ 0xa5a5a5a5U,
                                iteration,
                                phase + 1U);
    if (ret != IM_OK) {
        return ret;
    }

    sys_cache_data_clean_by_addr(buffer, size);
    sys_cache_inst_invalidate_by_addr(buffer, size);
    memset(buffer, 0, size);
    sys_cache_data_clean_invalidate_by_addr(buffer, size);

    worker->bytes_checked += (uint64_t)size;
    return IM_OK;
}

static size_t example_stress_slot_size(const example_stress_worker_t *worker,
                                       uint64_t iteration,
                                       uint32_t slot)
{
    return (size_t)(worker->base_size +
                    (slot * 64U) +
                    ((((uint32_t)iteration + worker->id + slot) & 0x07U) * 32U));
}

static void example_stress_free_slots(void *slots[EXAMPLE_STRESS_MALLOC_SLOTS])
{
    uint32_t index;

    for (index = EXAMPLE_STRESS_MALLOC_SLOTS; index > 0U; index--) {
        example_stress_free(slots[index - 1U]);
        slots[index - 1U] = NULL;
    }
}

static error_code_t example_stress_malloc_round(example_stress_worker_t *worker,
                                                uint64_t iteration)
{
    void *slots[EXAMPLE_STRESS_MALLOC_SLOTS];
    void *aligned_buffer;
    uint32_t pattern_iteration;
    uint32_t slot;
    size_t size;
    error_code_t ret;

    memset(slots, 0, sizeof(slots));
    pattern_iteration = (uint32_t)iteration;

    for (slot = 0U; slot < EXAMPLE_STRESS_MALLOC_SLOTS; slot++) {
        size = example_stress_slot_size(worker, iteration, slot);
        slots[slot] = example_stress_malloc(size);
        if (slots[slot] == NULL) {
            IM_LOGE("freertos mem/cache stress: alloc failed api=%s worker=%u iter=%llu slot=%u size=%u free_heap=%u",
                    example_stress_malloc_api_name(),
                    (unsigned int)worker->id,
                    (unsigned long long)iteration,
                    (unsigned int)slot,
                    (unsigned int)size,
                    (unsigned int)example_stress_heap_free_size());
            example_stress_free_slots(slots);
            return IM_ERR_BUSY;
        }

        ret = example_stress_cache_memtest(worker,
                                           slots[slot],
                                           size,
                                           pattern_iteration,
                                           slot);
        if (ret != IM_OK) {
            example_stress_free_slots(slots);
            return ret;
        }

        if ((slot & 0x01U) == 0U) {
            os_thread_yield();
        }
    }

    example_stress_free_slots(slots);

    size = example_stress_slot_size(worker, iteration, EXAMPLE_STRESS_MALLOC_SLOTS);
    aligned_buffer = sys_cache_aligned_malloc(size);
    if (aligned_buffer == NULL) {
        IM_LOGE("freertos mem/cache stress: alloc failed api=sys_cache_aligned_malloc worker=%u iter=%llu size=%u free_heap=%u",
                (unsigned int)worker->id,
                (unsigned long long)iteration,
                (unsigned int)size,
                (unsigned int)example_stress_heap_free_size());
        return IM_ERR_BUSY;
    }

    ret = example_stress_cache_memtest(worker,
                                       aligned_buffer,
                                       size,
                                       pattern_iteration,
                                       EXAMPLE_STRESS_MALLOC_SLOTS);
    sys_cache_free(aligned_buffer);
    return ret;
}

static void example_stress_worker_task(void *data)
{
    example_stress_worker_t *worker;
    example_mem_sched_cache_stress_t *stress;
    uint64_t iteration;
    error_code_t ret;

    worker = (example_stress_worker_t *)data;
    stress = worker->owner;
    os_thread_set_priority(NULL, worker->priority);

    for (iteration = 0ULL; !stress->stop_requested; iteration++) {
        if ((worker->iterations != 0ULL) && (iteration >= worker->iterations)) {
            break;
        }

        ret = example_stress_malloc_round(worker, iteration);
        if (ret != IM_OK) {
            example_stress_record_failure(worker, iteration, ret, "malloc/cache/memtest");
            break;
        }

        worker->pass_count++;

        if ((iteration & EXAMPLE_STRESS_YIELD_MASK) == 0U) {
            os_thread_yield();
        }

        if ((iteration & EXAMPLE_STRESS_SLEEP_MASK) == 0U) {
            os_msleep(1U);
        }
    }

    os_enter_critical();

    stress->finished_workers++;

    os_exit_critical();

    IM_LOGI("freertos mem/cache stress: worker=%u done pass=%llu fail=%llu bytes=%llu",
            (unsigned int)worker->id,
            (unsigned long long)worker->pass_count,
            (unsigned long long)worker->fail_count,
            (unsigned long long)worker->bytes_checked);

    os_thread_delete(NULL);
}

static uint64_t example_stress_total_passes(const example_mem_sched_cache_stress_t *stress)
{
    uint32_t index;
    uint64_t total;

    total = 0ULL;
    for (index = 0U; index < stress->worker_count; index++) {
        total += stress->workers[index].pass_count;
    }

    return total;
}

static uint64_t example_stress_total_bytes(const example_mem_sched_cache_stress_t *stress)
{
    uint32_t index;
    uint64_t total;

    total = 0ULL;
    for (index = 0U; index < stress->worker_count; index++) {
        total += stress->workers[index].bytes_checked;
    }

    return total;
}

static void example_stress_monitor_task(void *data)
{
    example_mem_sched_cache_stress_t *stress;

    stress = (example_mem_sched_cache_stress_t *)data;
    os_thread_set_priority(NULL, OS_priority_low);

    while (stress->finished_workers < stress->worker_count) {
        IM_LOGI("freertos mem/cache stress: progress pass=%llu bytes=%llu finished=%u/%u",
                (unsigned long long)example_stress_total_passes(stress),
                (unsigned long long)example_stress_total_bytes(stress),
                (unsigned int)stress->finished_workers,
                (unsigned int)stress->worker_count);
        os_msleep(EXAMPLE_STRESS_MONITOR_PERIOD_MS);
    }

    if (stress->failure_seen) {
        IM_LOGE("freertos mem/cache stress: failed worker=%u iter=%llu code=%u",
                (unsigned int)stress->failure_worker_id,
                (unsigned long long)stress->failure_iteration,
                (unsigned int)stress->failure_code);
    } else {
        IM_LOGI("freertos mem/cache stress: pass total_rounds=%llu total_bytes=%llu",
                (unsigned long long)example_stress_total_passes(stress),
                (unsigned long long)example_stress_total_bytes(stress));
    }

    stress->stop_requested = true;
    stress->active = false;
    os_thread_delete(NULL);
}

static void example_stress_init_worker(example_mem_sched_cache_stress_t *stress,
                                       uint32_t index,
                                       const char *name,
                                       os_priority_id priority,
                                       uint32_t seed,
                                       uint32_t base_size)
{
    example_stress_worker_t *worker;

    worker = &stress->workers[index];
    worker->owner = stress;
    worker->thread = NULL;
    worker->name = name;
    worker->priority = priority;
    worker->id = index;
    worker->seed = seed;
    worker->iterations = EXAMPLE_STRESS_DEFAULT_ITERATIONS;
    worker->base_size = base_size;
    worker->pass_count = 0ULL;
    worker->fail_count = 0ULL;
    worker->bytes_checked = 0ULL;
}

static void example_stress_abort_start(example_mem_sched_cache_stress_t *stress,
                                       uint32_t created_workers)
{
    uint32_t index;

    stress->stop_requested = true;
    if (os_is_running() == 0) {
        for (index = 0U; index < created_workers; index++) {
            if (stress->workers[index].thread != NULL) {
                os_thread_delete(stress->workers[index].thread);
                stress->workers[index].thread = NULL;
            }
        }
        if (stress->monitor_thread != NULL) {
            os_thread_delete(stress->monitor_thread);
            stress->monitor_thread = NULL;
        }
    }

    stress->active = false;
}

error_code_t example_freertos_mem_sched_cache_stress_start(void)
{
    example_mem_sched_cache_stress_t *stress;
    uint32_t index;
    uint32_t line_size;

    stress = &s_mem_sched_cache_stress;
    if (stress->active) {
        return IM_ERR_BUSY;
    }

    memset(stress, 0, sizeof(*stress));
    stress->active = true;
    stress->worker_count = EXAMPLE_STRESS_WORKER_COUNT;

    sys_cache_init();
    line_size = (uint32_t)sys_cache_data_line_size_get();
    if ((line_size == 0U) || ((line_size & (line_size - 1U)) != 0U)) {
        stress->active = false;
        IM_LOGE("freertos mem/cache stress: invalid cache line size=%u",
                (unsigned int)line_size);
        return IM_ERR_NOT_READY;
    }

    IM_LOGI("freertos mem/cache stress: start line_size=%u iterations=%llu workers=%u mode=%s alloc=%s free_heap=%u",
            (unsigned int)line_size,
            (unsigned long long)EXAMPLE_STRESS_DEFAULT_ITERATIONS,
            (unsigned int)EXAMPLE_STRESS_WORKER_COUNT,
            (EXAMPLE_STRESS_DEFAULT_ITERATIONS == 0ULL) ? "forever" : "fixed",
            example_stress_malloc_api_name(),
            (unsigned int)example_stress_heap_free_size());

    example_stress_init_worker(stress,
                               0U,
                               "mem_hi",
                               OS_priority_high,
                               0x13572468U,
                               256U);
    example_stress_init_worker(stress,
                               1U,
                               "mem_norm0",
                               OS_priority_normal,
                               0x24681357U,
                               320U);
    example_stress_init_worker(stress,
                               2U,
                               "mem_norm1",
                               OS_priority_normal,
                               0x55aa33ccU,
                               384U);
    example_stress_init_worker(stress,
                               3U,
                               "mem_low",
                               OS_priority_low,
                               0xaa55cc33U,
                               448U);

    for (index = 0U; index < stress->worker_count; index++) {
        stress->workers[index].thread =
            os_thread_create(stress->workers[index].name,
                          EXAMPLE_STRESS_WORKER_STACK_SIZE,
                          example_stress_worker_task,
                          &stress->workers[index]);
        if (stress->workers[index].thread == NULL) {
            example_stress_abort_start(stress, index);
            return IM_ERR_BUSY;
        }

        os_thread_set_priority(stress->workers[index].thread,
                            stress->workers[index].priority);
    }

    stress->monitor_thread = os_thread_create("mem_mon",
                                           EXAMPLE_STRESS_MONITOR_STACK_SIZE,
                                           example_stress_monitor_task,
                                           stress);
    if (stress->monitor_thread == NULL) {
        example_stress_abort_start(stress, stress->worker_count);
        return IM_ERR_BUSY;
    }
    os_thread_set_priority(stress->monitor_thread, OS_priority_low);

    IM_LOGI("freertos mem/cache stress: tasks created free_heap=%u",
            (unsigned int)example_stress_heap_free_size());

    if (os_is_running() == 0) {
        IM_LOGI("freertos mem/cache stress: start scheduler");
        os_start_scheduler();
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

void example_freertos_mem_sched_cache_stress_stop(void)
{
    s_mem_sched_cache_stress.stop_requested = true;
}

bool example_freertos_mem_sched_cache_stress_is_active(void)
{
    return s_mem_sched_cache_stress.active;
}
