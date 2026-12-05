#ifndef CPU_ARCH_SPINLOCK_H
#define CPU_ARCH_SPINLOCK_H

#include "arch_spinlock_type.h"
#include "v1_cpu.h"

#ifndef likely
#define likely(value) __builtin_expect(!!(value), 1)
#endif

#ifndef unlikely
#define unlikely(value) __builtin_expect(!!(value), 0)
#endif

#ifndef ACCESS_ONCE
#define ACCESS_ONCE(value) (*(volatile __typeof__(value) *)&(value))
#endif

#define cpu_relax() v1_cpu_nop()
#define barrier() __asm__ volatile("" : : : "memory")
#define mb() __asm__ volatile("fence iorw, iorw" : : : "memory")
#define rmb() __asm__ volatile("fence ir, ir" : : : "memory")
#define wmb() __asm__ volatile("fence ow, ow" : : : "memory")
#define smp_llsc_mb() mb()
#define smp_mb__before_llsc() smp_llsc_mb()
#define nudge_writes() mb()

static inline int arch_spin_is_locked(arch_spinlock_t *lock)
{
    return ACCESS_ONCE(lock->lock) != 0U;
}

static inline int arch_spin_value_unlocked(arch_spinlock_t lock)
{
    return lock.lock == 0U;
}

static inline int arch_spin_is_contended(arch_spinlock_t *lock)
{
    return arch_spin_is_locked(lock);
}

static inline unsigned int arch_spin_trylock(arch_spinlock_t *lock)
{
    uint32_t previous;
    uint32_t locked;

    locked = 1U;
    __asm__ volatile("amoswap.w.aq %0, %2, %1"
                     : "=r"(previous), "+A"(lock->lock)
                     : "r"(locked)
                     : "memory");
    return (previous == 0U) ? 1U : 0U;
}

static inline void arch_spin_lock(arch_spinlock_t *lock)
{
    while (arch_spin_trylock(lock) == 0U) {
        cpu_relax();
    }
    smp_llsc_mb();
}

static inline void arch_spin_unlock(arch_spinlock_t *lock)
{
    smp_mb__before_llsc();
    __asm__ volatile("amoswap.w.rl x0, x0, %0"
                     : "+A"(lock->lock)
                     :
                     : "memory");
}

#define arch_spin_lock_flags(lock, flags) arch_spin_lock(lock)
#define arch_spin_unlock_wait(lock) \
    do { \
        while (arch_spin_is_locked(lock)) { \
            cpu_relax(); \
        } \
    } while (0)

static inline int arch_read_can_lock(arch_rwlock_t *rw)
{
    return (int)((ACCESS_ONCE(rw->lock) & 0x80000000U) == 0U);
}

static inline int arch_write_can_lock(arch_rwlock_t *rw)
{
    return (int)(ACCESS_ONCE(rw->lock) == 0U);
}

static inline int arch_read_trylock(arch_rwlock_t *rw)
{
    uint32_t old_value;
    uint32_t new_value;

    do {
        old_value = __atomic_load_n(&rw->lock, __ATOMIC_RELAXED);
        if ((old_value & 0x80000000U) != 0U) {
            return 0;
        }
        new_value = old_value + 1U;
    } while (!__atomic_compare_exchange_n(&rw->lock,
                                          &old_value,
                                          new_value,
                                          false,
                                          __ATOMIC_ACQUIRE,
                                          __ATOMIC_RELAXED));

    smp_llsc_mb();
    return 1;
}

static inline void arch_read_lock(arch_rwlock_t *rw)
{
    while (arch_read_trylock(rw) == 0) {
        cpu_relax();
    }
}

static inline void arch_read_unlock(arch_rwlock_t *rw)
{
    smp_mb__before_llsc();
    (void)__atomic_sub_fetch(&rw->lock, 1U, __ATOMIC_RELEASE);
}

static inline int arch_write_trylock(arch_rwlock_t *rw)
{
    uint32_t expected;

    expected = 0U;
    if (__atomic_compare_exchange_n(&rw->lock,
                                    &expected,
                                    0x80000000U,
                                    false,
                                    __ATOMIC_ACQUIRE,
                                    __ATOMIC_RELAXED)) {
        smp_llsc_mb();
        return 1;
    }

    return 0;
}

static inline void arch_write_lock(arch_rwlock_t *rw)
{
    while (arch_write_trylock(rw) == 0) {
        cpu_relax();
    }
}

static inline void arch_write_unlock(arch_rwlock_t *rw)
{
    smp_mb__before_llsc();
    ACCESS_ONCE(rw->lock) = 0U;
    nudge_writes();
}

#endif /* CPU_ARCH_SPINLOCK_H */
