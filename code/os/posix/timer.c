#include <os/os.h>
#include <im_hrtimer.h>
#include <soc/g32s10/irqflags.h>
#include <im_log.h>

#include <signal.h>
#include <time.h>
#include <errno.h>
#include <stdlib.h>

#include <assert.h>
#include <pthread.h>

#include "time_utils.h"

struct m_timer {
    struct hrtimer hrtimer;
    thread_waiter_t waiter;
    struct sigevent event;
    uint64_t period;
    uint64_t expire_time;
    clock_t clockid;
    int is_running;
    int timer_count;
    pthread_t thread;
};

struct m_timer_notify {
    void (*function)(union sigval);
    union sigval value;
};

static void timer_hrtimer_func(struct hrtimer *hrtimer)
{
    struct m_timer *timer = container_of(hrtimer, struct m_timer, hrtimer);
    irq_flags_t flags;
    uint64_t expire_time = 0;
    uint64_t period;
    int is_running;

    local_irq_save(flags);
    timer->timer_count++;
    timer->expire_time = 0;
    period = timer->period;
    is_running = timer->is_running;
    if (is_running && period) {
        expire_time = sys_time_get_us() + period;
        timer->expire_time = expire_time;
    }
    local_irq_restore(flags);

    if (expire_time != 0)
        (void)os_hrtimer_restart_at_expires(&timer->hrtimer, expire_time);
    os_thread_waiter_wakeup(&timer->waiter);
}

static void *timer_user_thread_func(void *data)
{
    struct m_timer_notify *notify = data;
    void (*function)(union sigval) = notify->function;
    union sigval value = notify->value;

    free(notify);
    function(value);

    return NULL;
}


static void *timer_thread_func(void *data)
{
    struct m_timer *timer = data;
    irq_flags_t flags;
    int is_running;

    for (;;) {
        os_thread_waiter_wait(&timer->waiter);

        local_irq_save(flags);
        is_running = timer->is_running;
        if (!is_running)
            timer->is_running = -1;
        if (is_running && timer->timer_count > 0)
            timer->timer_count--;
        local_irq_restore(flags);

        if (!is_running)
            break;

        if (timer->event.sigev_notify_attributes) {
            struct m_timer_notify *notify = malloc(sizeof(*notify));
            pthread_t thread;
            pthread_attr_t attr;
            int ret;

            if (!notify) {
                IM_LOGE("timer notification allocation failed");
                timer->event.sigev_notify_function(timer->event.sigev_value);
                continue;
            }
            notify->function = timer->event.sigev_notify_function;
            notify->value = timer->event.sigev_value;
            attr = *timer->event.sigev_notify_attributes;
            ret = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            if (ret != 0) {
                IM_LOGE("timer notification attributes failed: %d", ret);
                free(notify);
                timer->event.sigev_notify_function(timer->event.sigev_value);
                continue;
            }
            ret = pthread_create(&thread, &attr, timer_user_thread_func, notify);
            if (ret != 0) {
                IM_LOGE("timer notification thread creation failed: %d", ret);
                free(notify);
                timer->event.sigev_notify_function(timer->event.sigev_value);
            }
        } else {
            timer->event.sigev_notify_function(timer->event.sigev_value);
        }
    }

    os_thread_waiter_uninit(&timer->waiter);
    free(timer);

    return NULL;
}

int timer_settime(timer_t timerid, int flags,
    const struct itimerspec *value, struct itimerspec *ovalue)
{
    if (!timerid || !value || (flags & ~TIMER_ABSTIME) ||
        !timespec_is_valid(&value->it_value) ||
        !timespec_is_valid(&value->it_interval)) {
        errno = EINVAL;
        return -1;
    }
    uint64_t expire_time = timespec_to_usecs(&value->it_value);
    uint64_t period_time = timespec_to_usecs(&value->it_interval);

    struct m_timer *timer = (void *) timerid;

    if (ovalue)
        if (timer_gettime(timerid, ovalue))
            return -1;

    if (os_hrtimer_cancel(&timer->hrtimer) != IM_OK) {
        errno = EBUSY;
        return -1;
    }

    irq_flags_t irq_flags;

    local_irq_save(irq_flags);
    timer->period = 0;
    timer->timer_count = 0;
    timer->expire_time = 0;
    local_irq_restore(irq_flags);

    if (!expire_time)
        return 0;

    struct timespec nowtime;
    clock_gettime(CLOCK_REALTIME, &nowtime);
    uint64_t start_time = timespec_to_usecs(&nowtime);

    if (!(flags & TIMER_ABSTIME))
        expire_time += start_time;

    local_irq_save(irq_flags);
    timer->period = period_time;
    timer->expire_time = expire_time;
    if (os_hrtimer_start_at_expires(&timer->hrtimer, expire_time) != IM_OK) {
        timer->period = 0;
        timer->expire_time = 0;
        errno = EBUSY;
        local_irq_restore(irq_flags);
        return -1;
    }
    local_irq_restore(irq_flags);

    return 0;
}

int timer_create(clockid_t clockid, struct sigevent *evp, timer_t *timerid)
{
    if (!timerid || (clockid != CLOCK_REALTIME && clockid != CLOCK_MONOTONIC)) {
        errno = EINVAL;
        return -1;
    }

    /*
     * 1 当 evp == NULL 时,表示用 SIGEV_SIGNAL
     * 2 SIGEV_SIGNAL 不支持
     */
    if (evp == NULL || evp->sigev_notify != SIGEV_THREAD ||
        evp->sigev_notify_function == NULL) {
        errno = ENOTSUP;
        return -1;
    }

    struct m_timer *timer = malloc(sizeof(*timer));
    if (timer == NULL) {
        errno = ENOMEM;
        return -1;
    }


    timer->event = *evp;
    timer->period = 0;
    timer->is_running = 1;
    timer->clockid = clockid;
    os_thread_waiter_init(&timer->waiter);
    os_hrtimer_init(&timer->hrtimer, timer_hrtimer_func);

    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0 ||
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED) != 0 ||
        pthread_create(&timer->thread, &attr, timer_thread_func, timer) != 0) {
        os_thread_waiter_uninit(&timer->waiter);
        free(timer);
        errno = EAGAIN;
        return -1;
    }

    *timerid = (timer_t) timer;

    return 0;
}

int timer_delete(timer_t timerid)
{
    struct m_timer *timer = (void *) timerid;
    irq_flags_t flags;

    if (!timerid) {
        errno = EINVAL;
        return -1;
    }

    local_irq_save(flags);
    timer->is_running = 0;
    local_irq_restore(flags);
    if (os_hrtimer_cancel(&timer->hrtimer) != IM_OK) {
        errno = EBUSY;
        return -1;
    }
    os_thread_waiter_wakeup(&timer->waiter);

    return 0;
}

int timer_getoverrun(timer_t timerid)
{
    struct m_timer *timer = (void *) timerid;
    irq_flags_t flags;
    int timer_count;

    if (!timerid) {
        errno = EINVAL;
        return -1;
    }

    local_irq_save(flags);
    timer_count = timer->timer_count;
    local_irq_restore(flags);

    return timer_count;
}

int timer_gettime(timer_t timerid, struct itimerspec *value)
{
    struct m_timer *timer = (void *) timerid;

    if (!timerid || !value) {
        errno = EINVAL;
        return -1;
    }

    irq_flags_t flags;
    uint64_t delta = 0;

    local_irq_save(flags);
    if (timer->expire_time) {
        uint64_t now = sys_time_get_us();
        if (now < timer->expire_time)
            delta = timer->expire_time - now;
    }

    usecs_to_timespec(delta, &value->it_value);
    usecs_to_timespec(timer->period, &value->it_interval);
    local_irq_restore(flags);

    return 0;
}
