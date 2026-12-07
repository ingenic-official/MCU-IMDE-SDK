#include <errno.h>
#include <pthread.h>
#include <os/os.h>
#include <stdlib.h>

#include "time_utils.h"

struct m_waiter {
    struct list_head link;
    thread_waiter_t waiter;
    int signaled;
};

struct m_thread_cond {
    struct list_head list;
    unsigned int waiters;
};

int pthread_cond_init(pthread_cond_t *cond, const pthread_condattr_t *attr)
{
    if (!cond)
        return EINVAL;
    if (attr && attr->clock != CLOCK_REALTIME)
        return ENOTSUP;
    struct m_thread_cond *data = calloc(1, sizeof(*data));
    if (!data)
        return ENOMEM;
    INIT_LIST_HEAD(&data->list);
    *cond = (pthread_cond_t)data;
    return 0;
}

static int check_init_cond(pthread_cond_t *cond)
{
    int ret = 0;
    if (!cond || !*cond)
        return EINVAL;
    os_enter_critical();
    if (*cond == PTHREAD_COND_INITIALIZER)
        ret = pthread_cond_init(cond, NULL);
    os_exit_critical();
    return ret;
}

int pthread_cond_timedwait(
    pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *abstime)
{
    unsigned int msec;
    int ret = timespec_to_timeout_msecs(abstime, &msec);
    if (ret)
        return ret;
    ret = check_init_cond(cond);
    if (ret)
        return ret;
    struct m_thread_cond *data = (void *)*cond;
    struct m_waiter waiter = {0};
    os_thread_waiter_init(&waiter.waiter);
    os_enter_critical();
    ret = pthread_mutex_unlock(mutex);
    if (ret) {
        os_exit_critical();
        os_thread_waiter_uninit(&waiter.waiter);
        return ret;
    }
    list_add_tail(&waiter.link, &data->list);
    data->waiters++;
    os_exit_critical();

    os_thread_waiter_wait_timeout(&waiter.waiter, msec);

    os_enter_critical();
    if (!waiter.signaled)
        list_del(&waiter.link);
    data->waiters--;
    ret = waiter.signaled ? 0 : ETIMEDOUT;
    os_exit_critical();
    os_thread_waiter_uninit(&waiter.waiter);
    int lock_ret = pthread_mutex_lock(mutex);
    return lock_ret ? lock_ret : ret;
}

int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex)
{
    return pthread_cond_timedwait(cond, mutex, NULL);
}

static int signal_cond(pthread_cond_t *cond, int broadcast)
{
    int ret = check_init_cond(cond);
    if (ret)
        return ret;
    struct m_thread_cond *data = (void *)*cond;
    os_enter_critical();
    while (!list_empty(&data->list)) {
        struct m_waiter *waiter = list_first_entry(&data->list, struct m_waiter, link);
        list_del(&waiter->link);
        waiter->signaled = 1;
        os_thread_waiter_wakeup(&waiter->waiter);
        if (!broadcast)
            break;
    }
    os_exit_critical();
    return 0;
}

int pthread_cond_broadcast(pthread_cond_t *cond)
{
    return signal_cond(cond, 1);
}

int pthread_cond_signal(pthread_cond_t *cond)
{
    return signal_cond(cond, 0);
}

int pthread_cond_destroy(pthread_cond_t *cond)
{
    struct m_thread_cond *data = NULL;

    if (!cond || !*cond)
        return EINVAL;
    os_enter_critical();
    if (*cond != PTHREAD_COND_INITIALIZER) {
        data = (void *)*cond;
        if (data->waiters) {
            os_exit_critical();
            return EBUSY;
        }
    }
    *cond = 0;
    os_exit_critical();
    free(data);
    return 0;
}

int pthread_condattr_init(pthread_condattr_t *attr)
{
    if (!attr)
        return EINVAL;
    *attr = (pthread_condattr_t){ .is_initialized = 1, .clock = CLOCK_REALTIME };
    return 0;
}

int pthread_condattr_destroy(pthread_condattr_t *attr)
{
    if (!attr)
        return EINVAL;
    attr->is_initialized = 0;
    return 0;
}
