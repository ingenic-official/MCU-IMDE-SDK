#include "im_hrtimer.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "spinlock.h"
#include "systick.h"
#include "im_check.h"
#include "im_log.h"
#include "os/os.h"

#define IM_HRTIMER_LOG_PREFIX               "HRTIMER: "
#define IM_HRTIMER_CANCEL_WAIT_TIMEOUT_US   (100ULL * 1000ULL)
#define IM_HRTIMER_CHECK_TIMER_READY(timer) \
    do { \
        IM_PARAM_CHECK_RETURN((timer) != NULL, IM_ERR_INVALID_PARAM); \
        IM_PARAM_CHECK_RETURN((timer)->callback != NULL, IM_ERR_INVALID_PARAM); \
        IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_im_hrtimer_initialized, IM_ERR_NOT_READY); \
    } while (0)

typedef struct {
    spinlock_t lock;
    bool active_bases;
    uint64_t expires_next;
    struct list_head queue;
} im_hrtimer_cpu_base_t;

static im_hrtimer_cpu_base_t s_im_hrtimer_base;
static bool s_im_hrtimer_initialized;

static uint64_t im_hrtimer_add_delay_saturated(uint64_t now_us,
                                               uint64_t delay_us)
{
    if (delay_us > (IM_HRTIMER_TIME_MAX - now_us)) {
        return IM_HRTIMER_TIME_MAX;
    }

    return now_us + delay_us;
}

static void im_hrtimer_list_add(im_hrtimer_cpu_base_t *cpu_base,
                                os_hrtimer_t *timer)
{
    os_hrtimer_t *tmp;

    list_for_each_entry(tmp, &cpu_base->queue, node) {
        if (tmp->expires > timer->expires) {
            list_add_tail(&timer->node, &tmp->node);
            return;
        }
    }

    list_add_tail(&timer->node, &cpu_base->queue);
}

static void im_hrtimer_enqueue_locked(os_hrtimer_t *timer)
{
    im_hrtimer_list_add(&s_im_hrtimer_base, timer);
    s_im_hrtimer_base.active_bases = true;
    timer->state |= IM_HRTIMER_STATE_ENQUEUED;
}

static os_hrtimer_t *im_hrtimer_get_next(im_hrtimer_cpu_base_t *cpu_base)
{
    if (list_empty(&cpu_base->queue)) {
        return NULL;
    }

    return list_first_entry(&cpu_base->queue, os_hrtimer_t, node);
}

static void im_hrtimer_program_next_locked(void)
{
    os_hrtimer_t *timer;

    timer = im_hrtimer_get_next(&s_im_hrtimer_base);
    if (timer == NULL) {
        s_im_hrtimer_base.active_bases = false;
        s_im_hrtimer_base.expires_next = IM_HRTIMER_TIME_MAX;
        systick_cancel_event();
        return;
    }

    s_im_hrtimer_base.active_bases = true;
    s_im_hrtimer_base.expires_next = timer->expires;
    systick_set_next_time(timer->expires);
}

static void im_hrtimer_remove_locked(os_hrtimer_t *timer,
                                     unsigned long new_state)
{
    if (!os_hrtimer_is_queued(timer)) {
        timer->state = new_state;
        return;
    }

    list_del_init(&timer->node);
    timer->state = new_state;
    im_hrtimer_program_next_locked();
}

static void im_hrtimer_start_at_expires_internal(os_hrtimer_t *timer,
                                                 uint64_t expires_us)
{
    irq_flags_t flags;

    spin_lock_irqsave(&s_im_hrtimer_base.lock, flags);
    im_hrtimer_remove_locked(timer, timer->state & IM_HRTIMER_STATE_CALLBACK);
    timer->expires = expires_us;
    im_hrtimer_enqueue_locked(timer);
    im_hrtimer_program_next_locked();
    spin_unlock_irqrestore(&s_im_hrtimer_base.lock, flags);
}

static error_code_t im_hrtimer_restart_at_expires_internal(
    os_hrtimer_t *timer,
    uint64_t expires_us)
{
    error_code_t ret = IM_OK;
    irq_flags_t flags;

    spin_lock_irqsave(&s_im_hrtimer_base.lock, flags);
    if (!os_hrtimer_callback_is_running(timer)) {
        ret = IM_ERR_NOT_READY;
    } else if (os_hrtimer_is_queued(timer)) {
        ret = IM_ERR_BUSY;
    } else {
        timer->expires = expires_us;
        im_hrtimer_enqueue_locked(timer);
    }
    spin_unlock_irqrestore(&s_im_hrtimer_base.lock, flags);

    return ret;
}

error_code_t os_hrtimer_start_at_expires(os_hrtimer_t *timer,
                                         uint64_t expires_us)
{
    IM_HRTIMER_CHECK_TIMER_READY(timer);

    im_hrtimer_start_at_expires_internal(timer, expires_us);
    return IM_OK;
}

error_code_t os_hrtimer_start(os_hrtimer_t *timer, uint64_t delay_us)
{
    uint64_t expires_us;
    uint64_t now_us;

    IM_HRTIMER_CHECK_TIMER_READY(timer);

    now_us = systick_get_time_us();
    expires_us = im_hrtimer_add_delay_saturated(now_us, delay_us);

    im_hrtimer_start_at_expires_internal(timer, expires_us);
    return IM_OK;
}

error_code_t os_hrtimer_restart_at_expires(os_hrtimer_t *timer,
                                           uint64_t expires_us)
{
    error_code_t ret;

    IM_HRTIMER_CHECK_TIMER_READY(timer);

    ret = im_hrtimer_restart_at_expires_internal(timer, expires_us);
    if (ret != IM_OK) {
        IM_LOGE(IM_HRTIMER_LOG_PREFIX
                "os_hrtimer_restart_at_expires failed: ret=%d "
                "timer=%p expires_us=%llu",
                (int)ret,
                (void *)timer,
                (unsigned long long)expires_us);
    }

    return ret;
}

error_code_t os_hrtimer_restart(os_hrtimer_t *timer, uint64_t delay_us)
{
    uint64_t expires_us;
    uint64_t now_us;
    error_code_t ret;

    IM_HRTIMER_CHECK_TIMER_READY(timer);

    now_us = systick_get_time_us();
    expires_us = im_hrtimer_add_delay_saturated(now_us, delay_us);

    ret = im_hrtimer_restart_at_expires_internal(timer, expires_us);
    if (ret != IM_OK) {
        IM_LOGE(IM_HRTIMER_LOG_PREFIX
                "os_hrtimer_restart failed: ret=%d timer=%p delay_us=%llu",
                (int)ret,
                (void *)timer,
                (unsigned long long)delay_us);
    }

    return ret;
}

static error_code_t im_hrtimer_try_to_cancel_internal(os_hrtimer_t *timer)
{
    irq_flags_t flags;
    error_code_t ret;

    spin_lock_irqsave(&s_im_hrtimer_base.lock, flags);
    if (os_hrtimer_callback_is_running(timer)) {
        ret = IM_ERR_BUSY;
    } else {
        im_hrtimer_remove_locked(timer, IM_HRTIMER_STATE_INACTIVE);
        ret = IM_OK;
    }
    spin_unlock_irqrestore(&s_im_hrtimer_base.lock, flags);

    return ret;
}

error_code_t os_hrtimer_try_to_cancel(os_hrtimer_t *timer)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(timer != NULL, IM_ERR_INVALID_PARAM);
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_im_hrtimer_initialized, IM_ERR_NOT_READY);

    ret = im_hrtimer_try_to_cancel_internal(timer);
    if (ret != IM_OK) {
        IM_LOGE(IM_HRTIMER_LOG_PREFIX
                "os_hrtimer_try_to_cancel failed: ret=%d timer=%p",
                (int)ret,
                (void *)timer);
        return ret;
    }

    return IM_OK;
}

error_code_t os_hrtimer_cancel(os_hrtimer_t *timer)
{
    uint64_t elapsed_us;
    uint64_t start_us;
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(timer != NULL, IM_ERR_INVALID_PARAM);
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_im_hrtimer_initialized, IM_ERR_NOT_READY);

    start_us = systick_get_time_us();
    for (;;) {
        ret = im_hrtimer_try_to_cancel_internal(timer);
        if (ret == IM_OK) {
            break;
        }
        if (ret != IM_ERR_BUSY) {
            IM_LOGE(IM_HRTIMER_LOG_PREFIX
                    "os_hrtimer_cancel failed: ret=%d timer=%p",
                    (int)ret,
                    (void *)timer);
            return ret;
        }

        elapsed_us = systick_get_time_us() - start_us;
        if (elapsed_us >= IM_HRTIMER_CANCEL_WAIT_TIMEOUT_US) {
            error_code_t err = IM_ERR_TIMEOUT;

            IM_LOGE(IM_HRTIMER_LOG_PREFIX
                    "os_hrtimer_cancel failed: ret=%d timer=%p",
                    (int)err,
                    (void *)timer);
            return err;
        }

        os_thread_yield();
    }

    return IM_OK;
}

error_code_t os_hrtimer_init(os_hrtimer_t *timer,
                             os_hrtimer_callback_t callback)
{
    IM_PARAM_CHECK_RETURN(timer != NULL, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(callback != NULL, IM_ERR_INVALID_PARAM);

    memset(timer, 0, sizeof(*timer));
    timer->callback = callback;
    INIT_LIST_HEAD(&timer->node);

    return IM_OK;
}

static void im_hrtimer_interrupt(void)
{
    irq_flags_t flags;
    uint64_t now;

    spin_lock_irqsave(&s_im_hrtimer_base.lock, flags);
    now = systick_get_time_us();

    while (!list_empty(&s_im_hrtimer_base.queue)) {
        os_hrtimer_t *timer;

        timer = im_hrtimer_get_next(&s_im_hrtimer_base);
        if (timer->expires > now) {
            break;
        }

        list_del_init(&timer->node);
        timer->state &= ~IM_HRTIMER_STATE_ENQUEUED;
        timer->state |= IM_HRTIMER_STATE_CALLBACK;
        spin_unlock_irqrestore(&s_im_hrtimer_base.lock, flags);

        if (timer->callback != NULL) {
            timer->callback(timer);
        }

        spin_lock_irqsave(&s_im_hrtimer_base.lock, flags);
        timer->state &= ~IM_HRTIMER_STATE_CALLBACK;
        now = systick_get_time_us();
    }

    im_hrtimer_program_next_locked();
    spin_unlock_irqrestore(&s_im_hrtimer_base.lock, flags);
}

void os_hrtimer_reset_irq_time(void)
{
    irq_flags_t flags;

    IM_STATE_CHECK_RETURN_VOID(IM_CHECK_SCOPE_STATE, s_im_hrtimer_initialized);

    spin_lock_irqsave(&s_im_hrtimer_base.lock, flags);
    im_hrtimer_program_next_locked();
    spin_unlock_irqrestore(&s_im_hrtimer_base.lock, flags);
}

void os_hrtimer_core_init(void)
{
    if (s_im_hrtimer_initialized) {
        return;
    }

    s_im_hrtimer_base.active_bases = false;
    s_im_hrtimer_base.expires_next = IM_HRTIMER_TIME_MAX;
    spin_lock_init(&s_im_hrtimer_base.lock);
    INIT_LIST_HEAD(&s_im_hrtimer_base.queue);
    systick_set_event_callback(im_hrtimer_interrupt);
    s_im_hrtimer_initialized = true;
}
