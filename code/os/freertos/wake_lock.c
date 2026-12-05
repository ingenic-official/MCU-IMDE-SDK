#include <os/os.h>

#include <stddef.h>

#include "im_log.h"
#include "im_time.h"

static struct wake_lock *s_wake_lock_list;
static int s_wake_lock_locked_count;
static unsigned int s_wake_lock_waiter_count;
static DEFINE_CRITICAL_THREADCOND(s_wake_lock_cond);

static void wake_lock_list_add(struct wake_lock *lock)
{
    lock->prev = NULL;
    lock->next = s_wake_lock_list;
    if (s_wake_lock_list != NULL) {
        s_wake_lock_list->prev = lock;
    }
    s_wake_lock_list = lock;
}

static void wake_lock_list_remove(struct wake_lock *lock)
{
    if (lock->prev != NULL) {
        lock->prev->next = lock->next;
    } else if (s_wake_lock_list == lock) {
        s_wake_lock_list = lock->next;
    }

    if (lock->next != NULL) {
        lock->next->prev = lock->prev;
    }

    lock->prev = NULL;
    lock->next = NULL;
}

static bool wake_lock_is_valid_locked(const struct wake_lock *lock)
{
    return (lock != NULL) && lock->is_initialized;
}

static void wake_lock_signal_waiters_locked(void)
{
    if ((s_wake_lock_locked_count == 0) && (s_wake_lock_waiter_count != 0U)) {
        os_critical_thread_cond_broadcast(&s_wake_lock_cond);
    }
}

static void wake_lock_increment_locked(struct wake_lock *lock)
{
    if (lock->ref_count == 0U) {
        s_wake_lock_locked_count++;
    }
    lock->ref_count++;
}

static void wake_lock_decrement_locked(struct wake_lock *lock)
{
    if (lock->ref_count == 0U) {
        return;
    }

    lock->ref_count--;
    if (lock->ref_count == 0U) {
        lock->timeout_active = false;
        lock->timeout_deadline_us = 0ULL;
        if (s_wake_lock_locked_count > 0) {
            s_wake_lock_locked_count--;
        }
        wake_lock_signal_waiters_locked();
    }
}

static void wake_lock_refresh_expired_locked(void)
{
    struct wake_lock *lock;
    uint64_t now_us;

    now_us = sys_time_get_us();
    lock = s_wake_lock_list;
    while (lock != NULL) {
        struct wake_lock *next = lock->next;

        if (lock->timeout_active &&
            (lock->timeout_deadline_us != 0ULL) &&
            (now_us >= lock->timeout_deadline_us)) {
            lock->timeout_active = false;
            lock->timeout_deadline_us = 0ULL;
            wake_lock_decrement_locked(lock);
        }

        lock = next;
    }
}

static uint64_t wake_lock_next_deadline_locked(uint64_t wait_end_us)
{
    struct wake_lock *lock;
    uint64_t next_deadline_us;

    next_deadline_us = wait_end_us;
    for (lock = s_wake_lock_list; lock != NULL; lock = lock->next) {
        if (!lock->timeout_active || (lock->timeout_deadline_us == 0ULL)) {
            continue;
        }

        if (((int64_t)next_deadline_us == OS_TIMEOUT_NOT_LIMIT_END) ||
            (lock->timeout_deadline_us < next_deadline_us)) {
            next_deadline_us = lock->timeout_deadline_us;
        }
    }

    return next_deadline_us;
}

void vApplicationIdleHook(void)
{
    os_enter_critical();

    wake_lock_refresh_expired_locked();

    os_exit_critical();
}

void os_wake_lock_init(struct wake_lock *lock, const char *name)
{
    if (lock == NULL) {
        return;
    }

    os_enter_critical();

    *lock = (struct wake_lock){0};
    lock->name = name;
    lock->is_initialized = true;
    wake_lock_list_add(lock);

    os_exit_critical();
}

void os_wake_lock_deinit(struct wake_lock *lock)
{
    if (lock == NULL) {
        return;
    }

    os_enter_critical();

    if (lock->is_initialized) {
        if ((lock->ref_count != 0U) && (s_wake_lock_locked_count > 0)) {
            s_wake_lock_locked_count--;
        }
        wake_lock_list_remove(lock);
        *lock = (struct wake_lock){0};
        wake_lock_signal_waiters_locked();
    }

    os_exit_critical();
}

void wake_lock(struct wake_lock *lock)
{
    if (lock == NULL) {
        return;
    }

    os_enter_critical();

    if (wake_lock_is_valid_locked(lock)) {
        wake_lock_refresh_expired_locked();
        wake_lock_increment_locked(lock);
    }

    os_exit_critical();
}

void os_wake_lock_timeout(struct wake_lock *lock, uint32_t timeout_us)
{
    if (lock == NULL) {
        return;
    }

    os_enter_critical();

    if (wake_lock_is_valid_locked(lock)) {
        wake_lock_refresh_expired_locked();
        if (!lock->timeout_active) {
            wake_lock_increment_locked(lock);
        }
        lock->timeout_active = true;
        lock->timeout_deadline_us = sys_time_get_us() + (uint64_t)timeout_us;
        if (timeout_us == 0U) {
            lock->timeout_active = false;
            lock->timeout_deadline_us = 0ULL;
            wake_lock_decrement_locked(lock);
        }
    }

    os_exit_critical();
}

void wake_unlock(struct wake_lock *lock)
{
    if (lock == NULL) {
        return;
    }

    os_enter_critical();

    if (wake_lock_is_valid_locked(lock)) {
        wake_lock_refresh_expired_locked();
        if ((lock->ref_count == 1U) && lock->timeout_active) {
            lock->timeout_active = false;
            lock->timeout_deadline_us = 0ULL;
        }
        wake_lock_decrement_locked(lock);
    }

    os_exit_critical();
}

int os_wake_lock_is_locked(struct wake_lock *lock)
{
    int ret;

    ret = 0;

    os_enter_critical();

    wake_lock_refresh_expired_locked();
    if (wake_lock_is_valid_locked(lock) && (lock->ref_count != 0U)) {
        ret = 1;
    }

    os_exit_critical();

    return ret;
}

int os_wake_lock_get_locked_count(void)
{
    int count;

    os_enter_critical();

    wake_lock_refresh_expired_locked();
    count = s_wake_lock_locked_count;

    os_exit_critical();

    return count;
}

int os_wake_lock_wait_timeout(uint32_t timeout_ms)
{
    uint64_t end;
    int ret;

    ret = 0;
    end = timeout_to_systick_us(timeout_ms);

    wake_lock_refresh_expired_locked();
    while (s_wake_lock_locked_count != 0) {
        uint64_t wait_end;

        wait_end = wake_lock_next_deadline_locked(end);
        s_wake_lock_waiter_count++;
        ret = os_critical_thread_cond_wait_until(&s_wake_lock_cond, wait_end);
        if (s_wake_lock_waiter_count > 0U) {
            s_wake_lock_waiter_count--;
        }

        wake_lock_refresh_expired_locked();
        if ((ret != 0) && (s_wake_lock_locked_count != 0)) {
            if (((int64_t)end != OS_TIMEOUT_NOT_LIMIT_END) &&
                (sys_time_get_us() >= end)) {
                return -1;
            }
        }
    }

    return 0;
}

int os_wake_lock_wait_unlock_timeout(uint32_t timeout_ms)
{
    int ret;

    os_enter_critical();

    ret = os_wake_lock_wait_timeout(timeout_ms);

    os_exit_critical();

    return ret;
}

void wake_locks_show(void)
{
    struct wake_lock *lock;

    os_enter_critical();

    wake_lock_refresh_expired_locked();
    IM_LOGI("wake lock list: locked=%d", s_wake_lock_locked_count);
    for (lock = s_wake_lock_list; lock != NULL; lock = lock->next) {
        IM_LOGI("wake lock: %s refs=%u timeout=%u",
                (lock->name != NULL) ? lock->name : "unnamed",
                (unsigned int)lock->ref_count,
                lock->timeout_active ? 1U : 0U);
    }

    os_exit_critical();
}
