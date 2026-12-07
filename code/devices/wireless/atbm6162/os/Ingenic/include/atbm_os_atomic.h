/**
 * @file atbm_os_atomic.h
 * @brief ATBM atomic and bit operations — adapted for proj platform.
 */
#ifndef ATBM_OS_ATOMIC_H
#define ATBM_OS_ATOMIC_H

#include "atbm_type.h"
#include "os/os.h"

typedef struct _atbm_atomic_t {
    int val;
} atbm_atomic_t;

int        atbm_test_bit(int nr, atbm_uint32 *addr);
int        atbm_clear_bit(int nr, atbm_uint32 *addr);
int        atbm_set_bit(int nr, atbm_uint32 *addr);
int        atbm_find_first_zero_bit(atbm_uint32 *addr, int size);

atbm_void  atbm_atomic_set(atbm_atomic_t *at, int val);
int        atbm_atomic_read(atbm_atomic_t *at);
int        atbm_atomic_xchg(atbm_atomic_t *count, int value);
int        atbm_atomic_add_return(int value, atbm_atomic_t *count);

#define atbm_atomic_add                atbm_atomic_add_return
#define atbm_atomic_sub_return(i, v)   (atbm_atomic_add_return(-(int)(i), (v)))

/*
 * Local IRQ save / restore — use critical sections on single-core.
 */
static inline unsigned int atbm_local_irq_save(atbm_void)
{
    os_enter_critical();
    return 0;
}

static inline atbm_void atbm_local_irq_restore(unsigned int istate)
{
    (void)istate;
    os_exit_critical();
}

#endif /* ATBM_OS_ATOMIC_H */
