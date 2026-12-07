#ifndef CPU_ARCH_SPINLOCK_TYPE_H
#define CPU_ARCH_SPINLOCK_TYPE_H

#include "im_types.h"

typedef union {
    volatile uint32_t lock;
    struct {
#ifdef __BIG_ENDIAN
        uint16_t ticket;
        uint16_t serving_now;
#else
        uint16_t serving_now;
        uint16_t ticket;
#endif
    } h;
} arch_spinlock_t;

#define __ARCH_SPIN_LOCK_UNLOCKED { .lock = 0U }

typedef struct {
    volatile uint32_t lock;
} arch_rwlock_t;

#define __ARCH_RW_LOCK_UNLOCKED { 0U }

#endif /* CPU_ARCH_SPINLOCK_TYPE_H */
