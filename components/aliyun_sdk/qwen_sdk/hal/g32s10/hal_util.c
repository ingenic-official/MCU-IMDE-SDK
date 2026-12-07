#include "hal_util_storage.h"
#include "c_utils.h"
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <malloc.h>
#include <reent.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include <systick.h>
#include "im_log.h"
#include <sys/time.h>
#include <time.h>
#include "im_time_service.h"
#include "hal_util_task.h"
#include "os/thread.h"


static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define SAVE_PATH "/data/device_data.bin"

extern void msleep(unsigned int msec);

#if 1
void * util_malloc(int32_t size)
{
    void *ptr = malloc(size);
    if (ptr) {
        memset(ptr, 0, size);
        return ptr;
    }
    return NULL;
}

void util_free(void *ptr)
{
    if (ptr) {
        free(ptr);
    }
    ptr = NULL;
}
#endif

int32_t util_random_init(uint32_t seed)
{
    srand(seed);
    return UTIL_SUCCESS;
}


uint32_t util_random(void)
{
    return (uint32_t)rand();
}


int32_t util_storage_erase(void)
{
    int32_t err;

    err = unlink(SAVE_PATH);
    if (err) {
        UTIL_LOG_E("Erase 11 failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

int32_t util_storage_storage(uint8_t *data, uint32_t size)
{
    UTIL_NULL_CHECK(data, UTIL_ERR_INVALID_PARAM);
    UTIL_NULL_CHECK(size, UTIL_ERR_INVALID_PARAM);

    FILE *fp = fopen(SAVE_PATH, "wb");
    if (fp == NULL) {
        UTIL_LOG_E("Open [%s] for write failed: %s", SAVE_PATH, strerror(errno));
        return UTIL_ERR_FAIL;
    }

    size_t written = fwrite(data, 1, size, fp);
    if (written != size) {
        UTIL_LOG_E("Write incomplete (%d/%d)", written, size);
        fclose(fp);
        return UTIL_ERR_UNEXPECT;
    }

    if (fclose(fp) != 0) {
        UTIL_LOG_E("File close failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

int32_t util_storage_load(uint8_t *data, uint32_t size)
{
    UTIL_NULL_CHECK(data, UTIL_ERR_INVALID_PARAM);
    UTIL_NULL_CHECK(size, UTIL_ERR_INVALID_PARAM);

    FILE *fp = fopen(SAVE_PATH, "rb");
    if (fp == NULL) {
        UTIL_LOG_E("Open [%s] for read failed: %s", SAVE_PATH, strerror(errno));
        return UTIL_ERR_FAIL;
    }

    size_t read = fread(data, 1, size, fp);
    if (read != size && !feof(fp)) {
        UTIL_LOG_E("Read incomplete (%d/%d)", read, size);
        fclose(fp);
        return UTIL_ERR_UNEXPECT;
    }

    if (fclose(fp) != 0) {
        UTIL_LOG_E("File close failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

void util_msleep(uint32_t ms)
{
    os_msleep(ms);
}

int64_t util_now_ms(void)
{
    return systick_get_time_ms();
}

int64_t util_get_timestamp_ms(void)
{
    struct timespec ts = {0};
    if (im_time_gettimeofday(&ts) != IM_OK) {
        return 0;
    }
    return (int64_t)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

int64_t util_get_timestamp(void)
{
    return util_get_timestamp_ms();
}

uint8_t util_timestamp_inited(void)
{
    return 1;
}

util_mutex_t * util_mutex_create(void)
{
    util_mutex_t *util_mutex;

    util_mutex = malloc(sizeof(util_mutex_t));
    if (util_mutex == NULL) {
        UTIL_LOG_E("malloc failed");
        return NULL;
    }

    SemaphoreHandle_t mutex = xSemaphoreCreateMutex();
    if (NULL == mutex) {
        free(util_mutex);
        printf("xSemaphoreCreateMutex failed");
        return NULL;
    }

    util_mutex->mutex_handle = (void*)mutex;

    return util_mutex;
}

void util_mutex_delete(util_mutex_t *mutex)
{
    if (!mutex->mutex_handle) {
        printf("invalid mutex");
        return;
    }

    if (xSemaphoreTake(mutex->mutex_handle, 0) != pdTRUE) {
        printf("xSemaphoreTake failed");
    }

    vSemaphoreDelete(mutex->mutex_handle);
    util_free(mutex);
}

int32_t util_mutex_lock(util_mutex_t *mutex, int32_t timeout)
{
    if (mutex == NULL) {
        printf("invalid mutex");
        return -1;
    }

    if (!mutex->mutex_handle) {
        printf("invalid mutex_handle");
        return -1;
    }

    const TickType_t timeout_ticks = (timeout == MUTEX_WAIT_FOREVER) ? portMAX_DELAY : pdMS_TO_TICKS(timeout);
    //printf("util_mutex_lock \n");
    if (xSemaphoreTake(mutex->mutex_handle, timeout_ticks) != pdTRUE) {
        printf("xSemaphoreTake failed");
        return -1;
    }
    //printf("util_mutex_lock end \n");

    return 0;
}

int32_t util_mutex_unlock(util_mutex_t *mutex)
{
    if (!mutex->mutex_handle) {
        printf("invalid mutex");
        return -1;
    }

    if (xSemaphoreGive(mutex->mutex_handle) != pdTRUE) {
        printf("xSemaphoreGive failed");
        return -1;
    }

    return 0;
}

#if 1
long HAL_Random(void)
{
    // !获取随机数
    return rand();
}
#endif

util_task_t *util_task_create(char *name, uint8_t prio, uint32_t stack_size, util_task_entry_func entry, void *p1)
{
    util_task_t *util_task;

    util_task = malloc(sizeof(util_task_t));
    if (util_task == NULL) {
        UTIL_LOG_E("malloc failed");
        return NULL;
    }

    util_task->task_handle = os_thread_create(name, stack_size, entry, p1);

    if(!util_task->task_handle)
    {
        printf("pthread name:%s task_handle is null !!!\n", name);
    }
    //thread_set_priority
    return util_task;
}

void util_task_delete(util_task_t *task)
{
    thread_ptr_t thread;

    if (task == NULL || task->task_handle == NULL) {
        UTIL_LOG_W("task release already");
        return;
    }

    thread = task->task_handle;
    if (thread == os_thread_get_current()) {
        /* Self-delete does not return. Release the SDK wrapper first. */
        os_thread_detach(thread);
        free(task);
#if defined(__NEWLIB__) && !defined(_REENT_THREAD_LOCAL) && (configUSE_NEWLIB_REENTRANT == 1)
        const char *name = os_thread_get_name(thread);
        struct _reent *reent = _REENT;

        /* mbedTLS installs SIGPIPE handling; newlib does not reclaim this table. */
        if (name != NULL && strcmp(name, "ws_recv_mmi") == 0 &&
            reent != NULL && reent != _GLOBAL_REENT && _REENT_SIG_FUNC(reent) != NULL) {
            void *sig_table = _REENT_SIG_FUNC(reent);

            _REENT_SIG_FUNC(reent) = NULL;
            _free_r(reent, sig_table);
        }
#endif
        os_thread_delete(thread);
        return;
    }

    os_thread_delete(thread);
    /* Same detach-only ownership: no joiner. Detach runs after delete because
     * a finished thread's object is released immediately by detach. */
    os_thread_detach(thread);
    free(task);
}

