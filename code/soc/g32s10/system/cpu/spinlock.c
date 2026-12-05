#include "spinlock.h"

#include "arch_spinlock.h"
#include "im_config.h"
#include "im_log.h"
#include "v1_cpu.h"

#if defined(CONFIG_OS)
#include "os.h"
#endif

static void *spinlock_get_owner(void)
{
#if defined(CONFIG_OS)
    if (!os_in_handler_mode()) {
        return os_thread_get_current();
    }
#endif

    return (void *)(uintptr_t)(v1_cpu_get_hart_id() + 1UL);
}

static void spinlock_disable_preempt(void)
{
#if defined(CONFIG_OS)
    if (!os_in_handler_mode()) {
        os_disable_preempt();
    }
#endif
}

static void spinlock_enable_preempt(void)
{
#if defined(CONFIG_OS)
    if (!os_in_handler_mode()) {
        os_enable_preempt();
    }
#endif
}

static void spinlock_init_common(spinlock_t *lock, bool recursive)
{
    if (lock == NULL) {
        return;
    }

    lock->name = "spinlock";
    lock->count = 0;
    lock->is_irq = 0;
    lock->arch_lock.lock = 0U;
    lock->recursive = recursive ? 1 : 0;
    lock->re_count = 0;
    lock->thread = NULL;
}

void spin_lock_init(spinlock_t *lock)
{
    spinlock_init_common(lock, false);
}

void spin_lock_init_recursive(spinlock_t *lock)
{
    spinlock_init_common(lock, true);
}

void spin_lock(spinlock_t *lock)
{
    void *owner;

    if (lock == NULL) {
        return;
    }

    owner = spinlock_get_owner();
    spinlock_disable_preempt();

    if ((lock->recursive != 0) && (lock->thread == owner)) {
        lock->re_count++;
        spinlock_enable_preempt();
        return;
    }

    arch_spin_lock(&lock->arch_lock);

    lock->count++;
    if (lock->count != 1) {
        IM_LOGE("spin lock imbalance: %s count=%d",
                (lock->name != NULL) ? lock->name : "spinlock",
                (int)lock->count);
    }

    if (lock->recursive != 0) {
        lock->thread = owner;
    }
}

void spin_unlock(spinlock_t *lock)
{
    if (lock == NULL) {
        return;
    }

    if (lock->recursive != 0) {
        if (lock->re_count > 0) {
            lock->re_count--;
            return;
        }
        lock->thread = NULL;
    }

    if (lock->count != 1) {
        IM_LOGE("spin unlock imbalance: %s count=%d",
                (lock->name != NULL) ? lock->name : "spinlock",
                (int)lock->count);
        if (lock->count > 0) {
            lock->count--;
        }
    } else {
        lock->count--;
    }

    arch_spin_unlock(&lock->arch_lock);

    spinlock_enable_preempt();
}

void spin_lock_irq(spinlock_t *lock)
{
    local_irq_disable();

    spin_lock(lock);
}

void spin_unlock_irq(spinlock_t *lock)
{
    spin_unlock(lock);

    local_irq_enable();
}
