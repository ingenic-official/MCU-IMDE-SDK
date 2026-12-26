/**
 * @file atbm_os_spinlock.h
 * @brief ATBM OS spinlock — mapped to proj critical section API.
 */
#ifndef ATBM_OS_SPINLOCK_H
#define ATBM_OS_SPINLOCK_H

#include "atbm_type.h"
#include "os/os.h"

typedef long atbm_spinlock_t;

/* Spinlock — use critical sections on single-core */
#define atbm_spin_lock_init(x)
#define atbm_spin_lock(x)                  os_enter_critical()
#define atbm_spin_unlock(x)                os_exit_critical()
#define atbm_spin_lock_bh(x)               os_enter_critical()
#define atbm_spin_unlock_bh(x)             os_exit_critical()
#define atbm_spin_lock_irqsave(x, y)       os_enter_critical()
#define atbm_spin_unlock_irqrestore(x, y)  os_exit_critical()

/*
 * IRQ disable/enable — bridged to proj critical section.
 * ATBM uses atbm_disable_irq/atbm_enable_irq to protect short
 * register-access sequences.  On a single-core system a critical
 * section is sufficient.  atbm_disable_irq() must return a value
 * (saved context) that is later passed to atbm_enable_irq().
 */
#define atbm_disable_irq()                 (os_enter_critical(), 1)
#define atbm_enable_irq(saved)             ((void)(saved), os_exit_critical())

#endif /* ATBM_OS_SPINLOCK_H */
