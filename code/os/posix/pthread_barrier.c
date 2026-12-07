#include <pthread.h>
#include <errno.h>
#include <stdlib.h>
#include <os/os.h>

struct m_thread_barrier {
    unsigned int count;
    unsigned int index;
    unsigned int active;
    struct list_head waiters;
};

struct m_barrier_waiter {
    struct list_head link;
    thread_waiter_t waiter;
};

int pthread_barrier_init(pthread_barrier_t *barrier,
    const pthread_barrierattr_t *attr, unsigned int count)
{
    (void)attr;
    if (!barrier || !count)
        return EINVAL;
    struct m_thread_barrier *data = calloc(1, sizeof(*data));
    if (!data)
        return ENOMEM;
    data->count = count;
    INIT_LIST_HEAD(&data->waiters);
    *barrier = (pthread_barrier_t)data;
    return 0;
}

int pthread_barrier_destroy(pthread_barrier_t *barrier)
{
    if (!barrier || !*barrier)
        return EINVAL;
    struct m_thread_barrier *data = (void *)*barrier;
    os_enter_critical();
    if (data->active) {
        os_exit_critical();
        return EBUSY;
    }
    free(data);
    *barrier = 0;
    os_exit_critical();
    return 0;
}

int pthread_barrier_wait(pthread_barrier_t *barrier)
{
    if (!barrier || !*barrier)
        return EINVAL;
    struct m_thread_barrier *data = (void *)*barrier;
    struct m_barrier_waiter waiter = {0};
    int ret = 0;
    os_thread_waiter_init(&waiter.waiter);
    os_enter_critical();
    data->active++;
    if (++data->index == data->count) {
        data->index = 0;
        while (!list_empty(&data->waiters)) {
            struct m_barrier_waiter *entry =
                list_first_entry(&data->waiters, struct m_barrier_waiter, link);
            list_del(&entry->link);
            os_thread_waiter_wakeup(&entry->waiter);
        }
        ret = PTHREAD_BARRIER_SERIAL_THREAD;
        os_exit_critical();
    } else {
        list_add_tail(&waiter.link, &data->waiters);
        os_exit_critical();
        os_thread_waiter_wait(&waiter.waiter);
    }
    os_enter_critical();
    data->active--;
    os_thread_waiter_uninit(&waiter.waiter);
    os_exit_critical();
    return ret;
}
