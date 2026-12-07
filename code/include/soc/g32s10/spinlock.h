#ifndef CPU_SPINLOCK_H
#define CPU_SPINLOCK_H

#include "arch_spinlock_type.h"
#include "irqflags.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct spinlock {
    const char *name;
    short count;
    short is_irq;
    arch_spinlock_t arch_lock;
    short recursive;
    short re_count;
    volatile void *thread;
} spinlock_t;

#define SPINLOCK_INITIALIZER(lock_name) \
    (spinlock_t){ \
        .name = #lock_name, \
        .count = 0, \
        .is_irq = 0, \
        .arch_lock = __ARCH_SPIN_LOCK_UNLOCKED, \
        .recursive = 0, \
        .re_count = 0, \
        .thread = NULL, \
    }

#define DEFINE_SPINLOCK(lock_name) \
    spinlock_t lock_name = SPINLOCK_INITIALIZER(lock_name)

#define SPINLOCK_RECURSIVE_INITIALIZER(lock_name) \
    (spinlock_t){ \
        .name = #lock_name, \
        .count = 0, \
        .is_irq = 0, \
        .arch_lock = __ARCH_SPIN_LOCK_UNLOCKED, \
        .recursive = 1, \
        .re_count = 0, \
        .thread = NULL, \
    }

#define DEFINE_SPINLOCK_RECURSIVE(lock_name) \
    spinlock_t lock_name = SPINLOCK_RECURSIVE_INITIALIZER(lock_name)

void spin_lock_init(spinlock_t *lock);
void spin_lock_init_recursive(spinlock_t *lock);
void spin_lock(spinlock_t *lock);
void spin_unlock(spinlock_t *lock);
void spin_lock_irq(spinlock_t *lock);
void spin_unlock_irq(spinlock_t *lock);

#define spin_lock_irqsave(lock, flags) \
    do { \
        local_irq_save(flags); \
        spin_lock(lock); \
    } while (0)

#define spin_unlock_irqrestore(lock, flags) \
    do { \
        spin_unlock(lock); \
        local_irq_restore(flags); \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* CPU_SPINLOCK_H */
