#ifndef _TIME_UTILS_H_
#define _TIME_UTILS_H_

#include <time.h>
#include <im_time.h>
#include <os/os.h>

#define USEC_PER_SEC 1000000ULL
#define USEC_PER_MSEC 1000ULL
#define NSEC_PER_SEC 1000000000L

static inline uint64_t timespec_to_usecs(const struct timespec *tp)
{
    return (uint64_t) tp->tv_sec * USEC_PER_SEC + tp->tv_nsec / 1000;
}

static inline void usecs_to_timespec(uint64_t us, struct timespec *tp)
{
    tp->tv_sec = us / USEC_PER_SEC;
    tp->tv_nsec = us % USEC_PER_SEC * 1000;
}

static inline int timespec_is_valid(const struct timespec *tp)
{
    if (!tp)
        return 0;

    if (tp->tv_sec >= 0 && 0 <= tp->tv_nsec && tp->tv_nsec < NSEC_PER_SEC)
        return 1;

    return 0;
}

/**
 * @brief Convert an absolute CLOCK_REALTIME deadline to a millisecond timeout.
 * @param abstime Absolute deadline. NULL requests an unlimited timeout.
 * @param msec Output timeout in milliseconds; it must be non-NULL.
 * @return 0 on success, or EINVAL when msec is NULL or abstime is invalid.
 * @note An expired deadline produces a zero timeout. The result is rounded up
 *       to the next millisecond and is intended for task-context wait APIs.
 */
int timespec_to_timeout_msecs(const struct timespec *abstime,
                              unsigned int *msec);

#endif /* _TIME_UTILS_H_ */
