#include <pthread.h>
#include <stdlib.h>
#include <os/os.h>
#include <errno.h>

#include "time_utils.h"

struct m_mutex {
    struct mutex lock;
    int type;
};

static int check_init_mutex(pthread_mutex_t *mutex)
{
    pthread_mutex_t candidate = 0;
    int ret;

    if (!mutex || !*mutex)
        return EINVAL;

    if (*mutex != PTHREAD_MUTEX_INITIALIZER)
        return 0;

    /* Allocate and create the native mutex outside the critical section. */
    ret = pthread_mutex_init(&candidate, NULL);
    if (ret)
        return ret;

    os_enter_critical();
    if (*mutex == PTHREAD_MUTEX_INITIALIZER) {
        *mutex = candidate;
        candidate = 0;
    } else if (!*mutex) {
        ret = EINVAL;
    }
    os_exit_critical();

    /* Another caller may have completed initialization while we allocated. */
    if (candidate)
        (void)pthread_mutex_destroy(&candidate);

    return ret;
}

int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attr)
{
    int type = attr ? attr->type : PTHREAD_MUTEX_DEFAULT;

    if (!mutex)
        return EINVAL;
    if (type != PTHREAD_MUTEX_DEFAULT && type != PTHREAD_MUTEX_NORMAL &&
        type != PTHREAD_MUTEX_RECURSIVE && type != PTHREAD_MUTEX_ERRORCHECK)
        return EINVAL;
    struct m_mutex *data = calloc(1, sizeof(*data));
    if (!data)
        return ENOMEM;
    data->type = type;
    if (type == PTHREAD_MUTEX_RECURSIVE)
        os_mutex_init_recursive(&data->lock);
    else
        os_mutex_init(&data->lock);
    if (!data->lock.native_handle) {
        free(data);
        return ENOMEM;
    }
    *mutex = (pthread_mutex_t)data;
    return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *mutex)
{
    struct m_mutex *data = NULL;

    if (!mutex || !*mutex)
        return EINVAL;

    os_enter_critical();
    if (*mutex != PTHREAD_MUTEX_INITIALIZER) {
        data = (void *)*mutex;
        if (data->lock.thread != NULL || !list_empty(&data->lock.wait_queue)) {
            os_exit_critical();
            return EBUSY;
        }
    }
    *mutex = 0;
    os_exit_critical();

    /* The handle is detached before releasing backend and heap resources. */
    if (data) {
        os_mutex_uninit(&data->lock);
        free(data);
    }

    return 0;
}

static int lock_mutex(pthread_mutex_t *mutex, unsigned int msec, int trylock)
{
    int ret = check_init_mutex(mutex);
    if (ret)
        return ret;
    struct m_mutex *data = (void *)*mutex;
    if (!trylock && data->type == PTHREAD_MUTEX_ERRORCHECK &&
        data->lock.thread == os_thread_get_current())
        return EDEADLK;
    return os_mutex_lock_timeout(&data->lock, msec) ?
        (trylock ? EBUSY : ETIMEDOUT) : 0;
}

int pthread_mutex_lock(pthread_mutex_t *mutex)
{
    return lock_mutex(mutex, OS_TIMEOUT_NOT_LIMIT_MS, 0);
}

int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *abstime)
{
    unsigned int msec;
    int ret = lock_mutex(mutex, 0, 1);
    if (ret != EBUSY)
        return ret;
    ret = timespec_to_timeout_msecs(abstime, &msec);
    return ret ? ret : lock_mutex(mutex, msec, 0);
}

int pthread_mutex_trylock(pthread_mutex_t *mutex)
{
    return lock_mutex(mutex, 0, 1);
}

int pthread_mutex_unlock(pthread_mutex_t *mutex)
{
    int ret = check_init_mutex(mutex);
    if (ret)
        return ret;
    struct m_mutex *data = (void *)*mutex;
    if (data->lock.thread != os_thread_get_current())
        return EPERM;
    os_mutex_unlock(&data->lock);
    return 0;
}

int pthread_mutexattr_init(pthread_mutexattr_t *attr)
{
    if (!attr)
        return EINVAL;
    *attr = (pthread_mutexattr_t){ .is_initialized = 1, .type = PTHREAD_MUTEX_DEFAULT };
    return 0;
}

int pthread_mutexattr_destroy(pthread_mutexattr_t *attr)
{
    if (!attr)
        return EINVAL;
    attr->is_initialized = 0;
    return 0;
}

int pthread_mutexattr_gettype(const pthread_mutexattr_t *attr, int *type)
{
    if (!attr || !type)
        return EINVAL;
    *type = attr->type;
    return 0;
}

int pthread_mutexattr_settype(pthread_mutexattr_t *attr, int type)
{
    if (!attr)
        return EINVAL;
    switch (type) {
    case PTHREAD_MUTEX_NORMAL:
    case PTHREAD_MUTEX_RECURSIVE:
    case PTHREAD_MUTEX_ERRORCHECK:
    case PTHREAD_MUTEX_DEFAULT:
        attr->type = type;
        return 0;
    default:
        return EINVAL;
    }
}
