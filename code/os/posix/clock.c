#include <os/os.h>
#include <im_time.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include "time_utils.h"

clock_t clock(void)
{
    return os_thread_get_totalruntime(NULL) * CLOCKS_PER_SEC / USEC_PER_SEC;
}

int clock_getcpuclockid(pid_t pid, clockid_t *clock_id)
{
    (void)pid;
    (void)clock_id;
    return ENOTSUP;
}

int clock_getres(clockid_t clock_id, struct timespec *res)
{
    if (clock_id != CLOCK_REALTIME && clock_id != CLOCK_MONOTONIC) {
        errno = EINVAL;
        return -1;
    }
    if (res) {
        res->tv_sec = 0;
        res->tv_nsec = 1000;
    }
    return 0;
}

int clock_gettime(clockid_t clock_id, struct timespec *tp)
{
    if (!tp || (clock_id != CLOCK_REALTIME && clock_id != CLOCK_MONOTONIC)) {
        errno = EINVAL;
        return -1;
    }
    /* This port retains the source SDK's boot-relative realtime clock. */
    usecs_to_timespec(sys_time_get_us(), tp);
    return 0;
}

int clock_nanosleep(clockid_t clock_id, int flags,
    const struct timespec *rqtp, struct timespec *rmtp)
{
    if ((clock_id != CLOCK_REALTIME && clock_id != CLOCK_MONOTONIC) ||
        (flags != 0 && flags != TIMER_ABSTIME) || !timespec_is_valid(rqtp))
        return EINVAL;

    uint64_t delay = timespec_to_usecs(rqtp) + (rqtp->tv_nsec % 1000 != 0);
    uint64_t now = sys_time_get_us();
    if (flags == TIMER_ABSTIME)
        delay = delay > now ? delay - now : 0;
    while (delay) {
        unsigned int part = delay > 1000000000ULL ? 1000000000U : (unsigned int)delay;
        usleep(part);
        delay -= part;
    }
    if (rmtp && !flags)
        usecs_to_timespec(0, rmtp);
    return 0;
}

int clock_settime(clockid_t clock_id, const struct timespec *tp)
{
    if (clock_id != CLOCK_REALTIME || !timespec_is_valid(tp))
        errno = EINVAL;
    else
        errno = EPERM;
    return -1;
}

int nanosleep(const struct timespec *rqtp, struct timespec *rmtp)
{
    int ret = clock_nanosleep(CLOCK_REALTIME, 0, rqtp, rmtp);
    if (ret) {
        errno = ret;
        return -1;
    }
    return 0;
}
