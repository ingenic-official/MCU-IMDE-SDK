#include <os/os.h>
#include <semaphore.h>
#include <errno.h>
#include <stdlib.h>
#include "time_utils.h"

int sem_destroy(sem_t *sem)
{
    if (!sem || !*sem) {
        errno = EINVAL;
        return -1;
    }
    semaphore_t *ap = (void *)*sem;
    os_semaphore_uninit(ap);
    free(ap);
    *sem = 0;
    return 0;
}

int sem_getvalue(sem_t *sem, int *sval)
{
    if (!sem || !*sem || !sval) {
        errno = EINVAL;
        return -1;
    }
    *sval = os_semaphore_get_value((void *)*sem);
    return 0;
}

int sem_init(sem_t *sem, int pshared, unsigned value)
{
    if (!sem || value > SEM_VALUE_MAX) {
        errno = EINVAL;
        return -1;
    }
    if (pshared) {
        errno = ENOTSUP;
        return -1;
    }
    semaphore_t *ap = calloc(1, sizeof(*ap));
    if (!ap) {
        errno = ENOMEM;
        return -1;
    }
    if (os_semaphore_init(ap, value)) {
        free(ap);
        errno = ENOMEM;
        return -1;
    }
    *sem = (sem_t)ap;
    return 0;
}

int sem_post(sem_t *sem)
{
    if (!sem || !*sem) {
        errno = EINVAL;
        return -1;
    }
    semaphore_t *ap = (void *)*sem;
    os_enter_critical();
    if (os_semaphore_get_value(ap) >= SEM_VALUE_MAX) {
        os_exit_critical();
        errno = EOVERFLOW;
        return -1;
    }
    os_semaphore_post(ap);
    os_exit_critical();
    return 0;
}

int sem_timedwait(sem_t *sem, const struct timespec *abstime)
{
    unsigned int msec;
    if (!sem || !*sem) {
        errno = EINVAL;
        return -1;
    }
    semaphore_t *ap = (void *)*sem;
    if (!os_semaphore_try_wait(ap))
        return 0;
    int ret = timespec_to_timeout_msecs(abstime, &msec);
    if (ret) {
        errno = ret;
        return -1;
    }
    if (os_semaphore_wait_timeout(ap, msec)) {
        errno = ETIMEDOUT;
        return -1;
    }
    return 0;
}

int sem_trywait(sem_t *sem)
{
    if (!sem || !*sem) {
        errno = EINVAL;
        return -1;
    }
    if (os_semaphore_try_wait((void *)*sem)) {
        errno = EAGAIN;
        return -1;
    }
    return 0;
}

int sem_wait(sem_t *sem)
{
    return sem_timedwait(sem, NULL);
}
