#include "os/os.h"
#include "im_time.h"

int os_semaphore_init(semaphore_t *sem, unsigned int value)
{
    if (sem == NULL) {
        return -1;
    }

    sem->value = (int)value;
    sem->native_handle = NULL;
    sem->max_count = 0U;
    INIT_LIST_HEAD(&sem->wait_queue);
    return 0;
}

void os_semaphore_uninit(semaphore_t *sem)
{
    if (sem != NULL)
        (void)os_semaphore_init(sem, 0U);
}

int os_semaphore_wait_timeout(semaphore_t *sem, unsigned int timeout_ms)
{
    uint32_t start_ms;

    if (sem == NULL) {
        return -1;
    }

    start_ms = sys_time_get_ms();
    while (sem->value <= 0) {
        if ((int32_t)timeout_ms != OS_TIMEOUT_NOT_LIMIT_MS) {
            if ((sys_time_get_ms() - start_ms) >= timeout_ms) {
                return -1;
            }
        }
    }

    sem->value--;
    return 0;
}

int os_semaphore_wait_until(semaphore_t *sem, uint64_t end)
{
    return os_semaphore_wait_timeout(sem, systick_us_to_timeout(end));
}

int os_semaphore_try_wait(semaphore_t *sem)
{
    return os_semaphore_wait_timeout(sem, 0U);
}

void os_semaphore_wait(semaphore_t *sem)
{
    (void)os_semaphore_wait_timeout(sem, (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS);
}

void os_semaphore_post(semaphore_t *sem)
{
    if (sem == NULL) {
        return;
    }

    sem->value++;
}

unsigned int os_semaphore_get_value(semaphore_t *sem)
{
    if (sem == NULL) {
        return 0U;
    }

    return (sem->value <= 0) ? 0U : (unsigned int)sem->value;
}
