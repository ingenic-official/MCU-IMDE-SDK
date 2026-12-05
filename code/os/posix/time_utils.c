#include "time_utils.h"
#include "time.h"
#include <errno.h>
#include <limits.h>

int timespec_to_timeout_msecs(
    const struct timespec *abstime, unsigned int *msec)
{
    struct timespec nowtime;

    if (!msec)
        return EINVAL;

    if (!abstime) {
        *msec = OS_TIMEOUT_NOT_LIMIT_MS;
        return 0;
    }

    if (!timespec_is_valid(abstime))
        return EINVAL;

    clock_gettime(CLOCK_REALTIME, &nowtime);

    uint64_t now = timespec_to_usecs(&nowtime);
    uint64_t abs = timespec_to_usecs(abstime);

    if (abs <= now) {
        *msec = 0;
        return 0;
    }

    uint64_t timeout = (abs - now + USEC_PER_MSEC - 1) / USEC_PER_MSEC;
    *msec = timeout >= UINT_MAX ? UINT_MAX - 1 : (unsigned int)timeout;

    return 0;
}
