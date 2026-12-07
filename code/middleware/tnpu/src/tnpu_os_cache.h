/*
 * Server layer private OS adaptation.
 *
 * All three RTOS projects differ here and nowhere else in the service:
 *   CONFIG_SOC_T33               imp_rtos        imp_mutex / imp_event / imp_sem / imp_thread
 *                                                soc/t33_cache.h   t33_flush_dcache_bidir_all,
 *                                                                  t33_flush_dcache_wb_range,
 *                                                                  t33_flush_icache_inv_range
 *
 *   CONFIG_SOC_SERIES_G32S10     rtos_g32s10     im_* / mutex / cond / semaphore / thread
 *                                                im_cache.h        im_cache_data_clean_invalidate_*,
 *                                                                  sys_cache_inst_invalidate_by_range
 *
 *   CONFIG_RISCV1_G32S10X        fpga_test       drv api + os.h (no *_uninit variants)
 *                                                driver/cache.h    flush_dcache_all,
 *                                                                  flush_dcache_range,
 *                                                                  flush_icache_range
 *
 */
#ifndef TNPU_OS_CACHE_H
#define TNPU_OS_CACHE_H

#include <stdint.h>

#if defined(CONFIG_SOC_T33)

#include "os/imp_diag.h"
#include "os/imp_mutex.h"
#include "os/imp_event.h"
#include "os/imp_sem.h"
#include "os/imp_thread.h"
#include "os/imp_critical.h"
#include "soc/t33_interrupt.h"

#include "soc/t33_cache.h"

typedef imp_os_mutex_t  tnpu_mutex_t;
typedef imp_os_event_t  tnpu_cond_t;
typedef imp_os_sem_t    tnpu_sem_t;
typedef imp_os_thread_t tnpu_thread_t;

#define TNPU_WAIT_FOREVER    IMP_OS_WAIT_FOREVER
#define TNPU_COND_BIT        (1 << 0)   /* completion bit inside the event group */

#elif defined(CONFIG_SOC_SERIES_G32S10)

#include "mutex.h"
#include "os.h"
#include "im_irq.h"
#include "im_time.h"

#include "im_cache.h"

typedef struct mutex  tnpu_mutex_t;
typedef thread_cond_t tnpu_cond_t;
typedef semaphore_t   tnpu_sem_t;
typedef thread_ptr_t  tnpu_thread_t;

#define TNPU_WAIT_FOREVER    OS_TIMEOUT_NOT_LIMIT_MS

#else /* CONFIG_RISCV1_G32S10X */

#include <os.h>
#include <driver/irq.h>
#include <driver/systick.h>

#include <driver/cache.h>

typedef struct mutex  tnpu_mutex_t;
typedef thread_cond_t tnpu_cond_t;
typedef semaphore_t   tnpu_sem_t;
typedef thread_ptr_t  tnpu_thread_t;

#define TNPU_WAIT_FOREVER    OS_TIMEOUT_NOT_LIMIT_MS

#endif

/* ---- cache--------------------------------------------------------------- */
/* Flush TNPU I/O cache so completion results are visible to the host. */
static inline void tnpu_cache_sync_io(void)
{
#if defined(CONFIG_SOC_SERIES_G32S10) || defined(CONFIG_RISCV1_G32S10X)
        /* NPU_CACHE_SYNC_IO */
        asm volatile("csrrw zero, 0x802, zero" ::: "memory");

        /* NPU_CACHE_SYNC_IC */
        //asm volatile("csrrw zero, 0x803, zero" ::: "memory");
#else
        /* T33 has no equivalent cache sync operation. */
#endif
}

/* whole data cache */
static inline void tnpu_cache_sync(void)
{
#if defined(CONFIG_SOC_T33)
	t33_flush_dcache_bidir_all();
#elif defined(CONFIG_SOC_SERIES_G32S10)
	sys_cache_data_clean_invalidate_all();
#else
	flush_dcache_all();
#endif
}

/* Data range written by the host: make it visible to the TNPU core. */
static inline void tnpu_cache_sync_for_device(void *vaddr, unsigned int size)
{
#if defined(CONFIG_SOC_T33)
	t33_flush_dcache_wb_range((uintptr_t)vaddr, size);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	sys_cache_data_clean_invalidate_by_range((uintptr_t)vaddr,
			(uintptr_t)vaddr + size);
#else
	flush_dcache_range((unsigned long)vaddr, (unsigned long)vaddr + size);
#endif
}

/* Instruction range: invalidate so the core fetches the newly loaded code. */
static inline void tnpu_cache_sync_instruction(void *vaddr, unsigned int size)
{
#if defined(CONFIG_SOC_T33)
	t33_flush_icache_inv_range((uintptr_t)vaddr, size);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	sys_cache_inst_invalidate_by_range((uintptr_t)vaddr,
			(uintptr_t)vaddr + size);
#else
	flush_icache_range((unsigned long)vaddr, (unsigned long)vaddr + size);
#endif
}

/* data range about to be released back to the heap */
static inline void tnpu_cache_invalidate_range(void *vaddr, unsigned int size)
{
#if defined(CONFIG_SOC_T33)
	t33_flush_dcache_bidir_range((uintptr_t)vaddr, size);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	sys_cache_data_clean_invalidate_by_range((uintptr_t)vaddr,
			(uintptr_t)vaddr + size);
#else
	flush_dcache_range((unsigned long)vaddr, (unsigned long)vaddr + size);
#endif
}

/* ---- scheduler ---------------------------------------------------------- */
static inline int tnpu_scheduler_running(void)
{
#if defined(CONFIG_SOC_T33)
	if (imp_os_scheduler_state() == IMP_OS_SCHEDULER_RUNNING)
		return 1;
	return 0;
#else
	/* Both s10 SDKs start the scheduler before the application runs. */
	return 1;
#endif
}

/* ---- mutex -------------------------------------------------------------- */

static inline int tnpu_mutex_create(tnpu_mutex_t *mutex)
{
#if defined(CONFIG_SOC_T33)
	if (imp_mutex_create(mutex, NULL) == IMP_OS_OK)
		return 0;
	return -1;
#else
	(void)os_mutex_init(mutex);
	return 0;
#endif
}

static inline void tnpu_mutex_delete(tnpu_mutex_t *mutex)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_mutex_delete(*mutex);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)os_mutex_uninit(mutex);
#else
	(void)mutex;    /* this SDK has no os_mutex_uninit() */
#endif
}

static inline void tnpu_mutex_lock(tnpu_mutex_t *mutex)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_mutex_lock(*mutex, IMP_OS_WAIT_FOREVER);
#else
	os_mutex_lock(mutex);
#endif
}

static inline void tnpu_mutex_unlock(tnpu_mutex_t *mutex)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_mutex_unlock(*mutex);
#else
	os_mutex_unlock(mutex);
#endif
}

/* ---- completion signal (cond var vs event group) ------------------------ */

static inline int tnpu_cond_create(tnpu_cond_t *cond)
{
#if defined(CONFIG_SOC_T33)
	if (imp_event_create(cond, NULL) == IMP_OS_OK)
		return 0;
	return -1;
#else
	os_thread_cond_init(cond);
	return 0;
#endif
}

static inline void tnpu_cond_delete(tnpu_cond_t *cond)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_event_delete(*cond);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)os_thread_cond_uninit(cond);
#else
	(void)cond;     /* this SDK has no os_thread_cond_uninit() */
#endif
}

/* Wake every waiter (s10 broadcast / t33 event set). */
static inline void tnpu_cond_signal_all(tnpu_cond_t *cond)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_event_set(*cond, TNPU_COND_BIT);
#else
	os_thread_cond_broadcast(cond);
#endif
}

/*
 * Caller holds the mutex.  Returns 0 when signalled, -1 on timeout.
 * s10: the cond var releases and re-acquires the mutex by itself.
 * t33: clear the bit, drop the mutex, wait on the event, take the mutex back.
 */
static inline int tnpu_cond_wait(tnpu_cond_t *cond, tnpu_mutex_t *mutex,
		unsigned int timeout_ms)
{
#if defined(CONFIG_SOC_T33)
	int ret;

	(void)imp_event_clear(*cond, TNPU_COND_BIT);
	(void)imp_mutex_unlock(*mutex);
	ret = imp_event_wait(*cond, TNPU_COND_BIT, 0, 0, timeout_ms, NULL);
	(void)imp_mutex_lock(*mutex, IMP_OS_WAIT_FOREVER);

	if (ret == IMP_OS_OK)
		return 0;
	return -1;
#else
	if (os_thread_cond_wait_timeout(cond, mutex, timeout_ms))
		return -1;
	return 0;
#endif
}

/* ---- counting semaphore (IRQ -> thread) --------------------------------- */
static inline int tnpu_sem_create(tnpu_sem_t *sem, unsigned int count)
{
#if defined(CONFIG_SOC_T33)
	const imp_os_sem_attr_t attr = {
		.name = "tnpu-irq",
		.max_count = 1,
		.initial_count = count,
	};

	if (imp_sem_create(sem, &attr) == IMP_OS_OK)
		return 0;
	return -1;
#else
	return os_semaphore_init(sem, count);
#endif
}

static inline void tnpu_sem_delete(tnpu_sem_t *sem)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_sem_delete(*sem);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)os_semaphore_uninit(sem);
#else
	(void)sem;      /* this SDK has no os_semaphore_uninit() */
#endif
}

static inline void tnpu_sem_take(tnpu_sem_t *sem)
{
#if defined(CONFIG_SOC_T33)
	(void)imp_sem_take(*sem, IMP_OS_WAIT_FOREVER);
#else
	os_semaphore_wait(sem);
#endif
}

/* ISR context. */
static inline void tnpu_sem_post_isr(tnpu_sem_t *sem)
{
#if defined(CONFIG_SOC_T33)
	uint8_t woken = 0;

	(void)imp_sem_give_from_isr(*sem, &woken);
	imp_os_yield_from_isr(woken);
#else
	os_semaphore_post(sem);
#endif
}

/* ---- thread ------------------------------------------------------------- */
static inline int tnpu_thread_create(tnpu_thread_t *thread, const char *name,
		unsigned int stack_bytes, unsigned int prio,
		void (*fn)(void *), void *arg)
{
#if defined(CONFIG_SOC_T33)
	const imp_os_thread_attr_t attr = {
		.name = name,
		.stack_size_bytes = stack_bytes,
		.priority = prio,
	};

	if (imp_thread_create(thread, fn, arg, &attr) == IMP_OS_OK)
		return 0;
	return -1;
#else
	(void)prio;     /* both s10 SDKs use the default priority */
	*thread = os_thread_create(name, stack_bytes, fn, arg);
	if (*thread == NULL)
		return -1;
	return 0;
#endif
}

/* End of the thread body.  t33 has imp_thread_exit() for exactly this. */
static inline void tnpu_thread_exit(void)
{
#if defined(CONFIG_SOC_T33)
	imp_thread_exit();      /* noreturn */
#else
	os_thread_delete(NULL);
#endif
}

/*
 * Stop and reclaim the thread from deinit.  s10 wakes it and joins; t33 has no
 * join, so - like the reference driver - deinit deletes it (normally while it
 * is still parked in the semaphore wait).
 */
static inline void tnpu_thread_stop(tnpu_thread_t *thread, tnpu_sem_t *wake)
{
#if defined(CONFIG_SOC_T33)
	(void)wake;
	(void)imp_thread_delete(*thread);
#else
	os_semaphore_post(wake);
	(void)os_thread_join(*thread, NULL);
#endif
}

/* ---- critical section --------------------------------------------------- */
static inline unsigned int tnpu_critical_enter(void)
{
#if defined(CONFIG_SOC_T33)
	return imp_critical_enter();
#else
	os_enter_critical();
	return 0;
#endif
}

static inline void tnpu_critical_exit(unsigned int state)
{
#if defined(CONFIG_SOC_T33)
	imp_critical_exit(state);
#else
	(void)state;
	os_exit_critical();
#endif
}

/* ---- IRQ ----------------------------------------------------------------- */
/*
 * ISR prototype.  Two SDKs declare the handler with an int IRQ number, the
 * imde SDK with a uint32_t; the service writes its handler as
 * tnpu_irq_handler(TNPU_ISR_ARGS).
 */
#if defined(CONFIG_SOC_T33) || defined(CONFIG_RISCV1_G32S10X)
#define TNPU_ISR_ARGS        int irq, void *arg
#else
#define TNPU_ISR_ARGS        uint32_t irq, void *arg
#endif

static inline int tnpu_irq_request(unsigned int irq,
		void (*fn)(TNPU_ISR_ARGS), void *arg)
{
#if defined(CONFIG_SOC_T33)
	if (t33_request_irq(irq, fn, arg, "tnpu-irq") == 0)
		return 0;
	return -1;
#elif defined(CONFIG_SOC_SERIES_G32S10)
	if (sys_irq_request(irq, fn, "TNPU", arg) == IM_OK)
		return 0;
	return -1;
#else
	/* This SDK enables the interrupt inside request_irq(). */
	request_irq(irq, 0, fn, "TNPU", arg);
	return 0;
#endif
}

static inline void tnpu_irq_enable(unsigned int irq)
{
#if defined(CONFIG_SOC_T33)
	t33_enable_irq(irq);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)sys_irq_enable(irq);
#else
	(void)irq;      /* enabled by request_irq() */
#endif
}

static inline void tnpu_irq_disable(unsigned int irq)
{
#if defined(CONFIG_SOC_T33)
	t33_disable_irq(irq);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)sys_irq_disable(irq);
#else
	disable_irq(irq);
#endif
}

static inline void tnpu_irq_free(unsigned int irq)
{
#if defined(CONFIG_SOC_T33)
	t33_free_irq(irq);
#elif defined(CONFIG_SOC_SERIES_G32S10)
	(void)sys_irq_release(irq);
#else
	release_irq(irq);
#endif
}

/* ---- time --------------------------------------------------------------- */
static inline unsigned int tnpu_time_ms(void)
{
#if defined(CONFIG_SOC_T33)
	return imp_os_time_ms();
#elif defined(CONFIG_SOC_SERIES_G32S10)
	return (unsigned int)(sys_time_get_us() / 1000);
#else
	return (unsigned int)(systick_get_time_us() / 1000);
#endif
}

#endif /* TNPU_OS_CACHE_H */
