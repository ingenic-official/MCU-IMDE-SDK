#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "tnpu_base.h"
#include "hal_tnpu_ctl.h"
#include "tnpu_loader.h"
#include "tnpu_os_cache.h"

#ifndef TNPU_CORE_DEBUG
#define TNPU_CORE_DEBUG                 0
#endif

#if TNPU_CORE_DEBUG
#define TNPU_CORE_PRINT(...)            do { printf("[TNPU] " __VA_ARGS__); } while (0)
#else
#define TNPU_CORE_PRINT(...)            do { } while (0)
#endif

#define TNPU_ERR(...)                   do { printf("[TNPU] ERROR: " __VA_ARGS__); } while (0)

#define TNPU_TASK_NUM                   2
#define TNPU_TASK_MASK                  (TNPU_TASK_NUM - 1)
#define TNPU_ID_HALF_RANGE              (0xFFFFFFFFU / 2 + 1)
#define TNPU_SLOT_TIMEOUT_MS            10000
#define TNPU_SUBMIT_WAIT_TIMEOUT_MS     10000

#define TNPU_IRQ_THREAD_STACK           8192
#define TNPU_IRQ_THREAD_PRIO            3

enum tnpu_ret {
	TNPU_RET_OK = 0,
	TNPU_RET_FAIL = -1,
	TNPU_RET_TIMEOUT = -2,
};

struct tnpu_job {
	unsigned int pc;
	unsigned int arg0;
	unsigned int arg1;
	unsigned int arg2;
	unsigned int arg3;
	unsigned int ctl;
};

struct tnpu_service {
	unsigned int             up;            /* 0: down, 1: started */
	unsigned int             submit_id;
	unsigned int             posted_id;
	struct tnpu_job          job[TNPU_TASK_NUM];
	volatile unsigned int    irq_tohost;    /* completion code handed over by the ISR */

	tnpu_mutex_t             lock;
	tnpu_cond_t              done;
	tnpu_sem_t               irq_sem;
	tnpu_thread_t            irq_thread;
	struct tnpu_loader      *loader;
};

static struct tnpu_service *s_svc;

static void tnpu_job_start(const struct tnpu_job *job)
{
	if (hal_tnpu_task_set(job->pc, job->arg0, job->arg1,
			job->arg2, job->arg3) != 0) {
		TNPU_ERR("start job failed pc=0x%x\n", job->pc);
		return;
	}

	if ((job->ctl & TNPU_JOB_KEEP_CACHE) == 0)
		tnpu_cache_sync();

	hal_tnpu_core_wakeup();
}

static void tnpu_irq_handler(TNPU_ISR_ARGS)
{
	struct tnpu_service *svc = arg;
	(void)irq;

	if (svc == NULL)
		return;

	svc->irq_tohost = hal_tnpu_irq_ack();
	if (svc->irq_tohost == 0)
		return;

	tnpu_sem_post_isr(&svc->irq_sem);
}

static void tnpu_irq_thread(void *arg)
{
	struct tnpu_service *svc = arg;
	unsigned int tohost;
	unsigned int done_id;
	unsigned int state;

	for (;;) {
		tnpu_sem_take(&svc->irq_sem);

		tnpu_mutex_lock(&svc->lock);

		if (!svc->up) {
			/* deinit is draining the thread. */
			tnpu_mutex_unlock(&svc->lock);
			break;
		}

		tohost = svc->irq_tohost;
		svc->irq_tohost = 0;
		done_id = hal_tnpu_task_done_id();

		if (tohost != 0 && tohost != 1) {
			TNPU_ERR("job failed id=%u tohost=%u pc=0x%x mepc=0x%x"
					" mtval=0x%x mcause=0x%x\n", done_id, tohost,
					hal_tnpu_task_pc(), hal_tnpu_task_arg(0),
					hal_tnpu_task_arg(1), hal_tnpu_task_arg(2));
		}

		if (!hal_tnpu_task_stack_ok())
			TNPU_ERR("Stack Overflow (job id=%u)\n", done_id);

		TNPU_CORE_PRINT("done: id=%u submit=%u tohost=%u\n",
				done_id, svc->submit_id, tohost);

		state = tnpu_critical_enter();
		done_id = hal_tnpu_task_done_id();

		if (svc->posted_id - done_id == 0) {

			hal_tnpu_task_clear();
			if (svc->submit_id - svc->posted_id > 0) {
				svc->posted_id++;
				tnpu_job_start(&svc->job[svc->posted_id &
						TNPU_TASK_MASK]);
			}
		} else if (svc->posted_id - done_id > 1) {
			TNPU_ERR("completion id=%u is ahead of posted id=%u\n",
					done_id, svc->posted_id);
		}

		tnpu_critical_exit(state);

		tnpu_cond_signal_all(&svc->done);
		tnpu_mutex_unlock(&svc->lock);
	}

	tnpu_thread_exit();
}

int tnpu_init(void)
{
	struct tnpu_service *svc;

	if (s_svc != NULL && s_svc->up)
		return TNPU_RET_OK;             /* already initialized */

	if (hal_tnpu_context_alloc() != 0) {
		TNPU_ERR("init: driver state is busy\n");
		return TNPU_RET_FAIL;
	}

	svc = calloc(1, sizeof(*svc));
	if (svc == NULL) {
		hal_tnpu_context_free();
		return TNPU_RET_FAIL;
	}
	s_svc = svc;

	if (tnpu_scheduler_running() == 0) {
		TNPU_ERR("init: scheduler is not running\n");
		goto err_dev;
	}

	if (tnpu_mutex_create(&svc->lock) != 0) {
		TNPU_ERR("init: create mutex failed\n");
		goto err_dev;
	}
	if (tnpu_cond_create(&svc->done) != 0) {
		TNPU_ERR("init: create completion object failed\n");
		goto err_lock;
	}
	svc->loader = tnpu_loader_create();
	if (svc->loader == NULL) {
		TNPU_ERR("init: create loader failed\n");
		goto err_cond;
	}
	if (tnpu_sem_create(&svc->irq_sem, 0) != 0) {
		TNPU_ERR("init: create irq semaphore failed\n");
		goto err_loader;
	}
	if (tnpu_thread_create(&svc->irq_thread, "tnpu_irq",
			TNPU_IRQ_THREAD_STACK, TNPU_IRQ_THREAD_PRIO,
			tnpu_irq_thread, svc) != 0) {
		TNPU_ERR("init: create irq thread failed\n");
		goto err_sem;
	}

	if (hal_tnpu_clock_enable(NULL, 0) != 0) {
		TNPU_ERR("init: enable clock failed\n");
		goto err_thread;
	}

	if (hal_tnpu_core_setup() != 0) {
		TNPU_ERR("init: core bring-up failed\n");
		goto err_clock;
	}
	if (hal_tnpu_core_status() != 0) {
		TNPU_ERR("init: core is not ready\n");
		goto err_core;
	}

	if (tnpu_irq_request(hal_tnpu_irq_num(), tnpu_irq_handler, svc) != 0) {
		TNPU_ERR("init: request irq failed\n");
		goto err_core;
	}
	tnpu_irq_enable(hal_tnpu_irq_num());

	tnpu_mutex_lock(&svc->lock);
	svc->submit_id = 0;
	svc->posted_id = 0;
	svc->irq_tohost = 0;
	svc->up = 1;
	tnpu_mutex_unlock(&svc->lock);

	TNPU_CORE_PRINT("init ok\n");
	return TNPU_RET_OK;

err_core:
	(void)hal_tnpu_core_stop();
err_clock:
	hal_tnpu_clock_disable();
err_thread:
	tnpu_thread_stop(&svc->irq_thread, &svc->irq_sem);
err_sem:
	tnpu_sem_delete(&svc->irq_sem);
err_loader:
	tnpu_loader_destroy(svc->loader);
	svc->loader = NULL;
err_cond:
	tnpu_cond_delete(&svc->done);
err_lock:
	tnpu_mutex_delete(&svc->lock);
err_dev:
	s_svc = NULL;
	free(svc);
	hal_tnpu_context_free();
	return TNPU_RET_FAIL;
}

void tnpu_deinit(void)
{
	struct tnpu_service *svc = s_svc;
	unsigned int state;

	if (svc == NULL || !svc->up)
		return;

	tnpu_irq_disable(hal_tnpu_irq_num());
	tnpu_irq_free(hal_tnpu_irq_num());

	tnpu_mutex_lock(&svc->lock);

	/* Mark the service down first: waiters see it, the IRQ thread leaves
	 * its semaphore wait instead of re-blocking. */
	svc->up = 0;
	tnpu_cond_signal_all(&svc->done);

	state = tnpu_critical_enter();
	(void)hal_tnpu_core_stop();
	tnpu_critical_exit(state);

	tnpu_mutex_unlock(&svc->lock);

	tnpu_thread_stop(&svc->irq_thread, &svc->irq_sem);

	tnpu_loader_destroy(svc->loader);
	svc->loader = NULL;

	tnpu_sem_delete(&svc->irq_sem);
	tnpu_cond_delete(&svc->done);
	tnpu_mutex_delete(&svc->lock);

	hal_tnpu_clock_disable();
	hal_tnpu_context_free();

	s_svc = NULL;
	free(svc);
}

int tnpu_submit(unsigned int ctl,
		unsigned int func_pc,
		unsigned int arg0,
		unsigned int arg1,
		unsigned int arg2,
		unsigned int arg3,
		unsigned int *task_id)
{
	struct tnpu_service *svc = s_svc;
	struct tnpu_job *job;
	unsigned int done_id;
	unsigned int id;
	unsigned int state;

	if (svc == NULL || !svc->up || func_pc == 0) {
		TNPU_ERR("submit: not initialized or invalid pc\n");
		return TNPU_RET_FAIL;
	}

	tnpu_mutex_lock(&svc->lock);

	done_id = hal_tnpu_task_done_id();
	while (svc->submit_id - done_id >= TNPU_TASK_NUM) {
		if (!svc->up) {
			tnpu_mutex_unlock(&svc->lock);
			return TNPU_RET_FAIL;
		}
		/* Bounded wait: a stuck core never advances done_id, so an
		 * unbounded wait here would wedge the caller for good. */
		if (tnpu_cond_wait(&svc->done, &svc->lock,
				TNPU_SLOT_TIMEOUT_MS) != 0) {
			tnpu_mutex_unlock(&svc->lock);
			TNPU_ERR("submit: no free slot in %ums, done=%u submit=%u\n",
					TNPU_SLOT_TIMEOUT_MS, done_id, svc->submit_id);
			return TNPU_RET_TIMEOUT;
		}
		done_id = hal_tnpu_task_done_id();
	}

	state = tnpu_critical_enter();
	done_id = hal_tnpu_task_done_id();

	id = ++svc->submit_id;
	job = &svc->job[id & TNPU_TASK_MASK];
	job->pc   = func_pc;
	job->arg0 = arg0;
	job->arg1 = arg1;
	job->arg2 = arg2;
	job->arg3 = arg3;
	job->ctl  = ctl;

	if (svc->irq_tohost == 0 && done_id == id - 1) {
		svc->posted_id = id;
		tnpu_job_start(job);
	}

	tnpu_critical_exit(state);
	tnpu_mutex_unlock(&svc->lock);

	if (task_id != NULL)
		*task_id = id;

	if ((ctl & TNPU_JOB_BACKGROUND) == 0)
		return tnpu_wait(id, TNPU_SUBMIT_WAIT_TIMEOUT_MS);

	return TNPU_RET_OK;
}

int tnpu_wait(unsigned int task_id, unsigned int timeout_ms)
{
	struct tnpu_service *svc = s_svc;
	unsigned int start = 0;
	unsigned int done_id;
	unsigned int wait_ms;

	if (svc == NULL || !svc->up) {
		TNPU_ERR("wait: not initialized\n");
		return TNPU_RET_FAIL;
	}

	if (timeout_ms != TNPU_TIMEOUT_NOT_LIMIT)
		start = tnpu_time_ms();

	for (;;) {
		tnpu_mutex_lock(&svc->lock);

		done_id = hal_tnpu_task_done_id();
		if ((unsigned int)(done_id - task_id) < TNPU_ID_HALF_RANGE) {
			tnpu_cache_sync_io();
			tnpu_mutex_unlock(&svc->lock);
			return TNPU_RET_OK;
		}
		if (!svc->up) {
			tnpu_mutex_unlock(&svc->lock);
			return TNPU_RET_FAIL;
		}

		if (timeout_ms == TNPU_TIMEOUT_NOT_LIMIT) {
			wait_ms = TNPU_WAIT_FOREVER;
		} else {
			unsigned int used_ms = tnpu_time_ms() - start;

			if (used_ms >= timeout_ms) {
				tnpu_mutex_unlock(&svc->lock);
				TNPU_ERR("wait: timeout id=%u done=%u\n",
						task_id, done_id);
				return TNPU_RET_TIMEOUT;
			}
			wait_ms = timeout_ms - used_ms;
		}

		(void)tnpu_cond_wait(&svc->done, &svc->lock, wait_ms);
		tnpu_mutex_unlock(&svc->lock);
	}
}

unsigned int tnpu_load(const char *name, const void *vaddr)
{
	struct tnpu_service *svc = s_svc;
	unsigned int paddr;

	if (svc == NULL || !svc->up)
		return 0;
	tnpu_mutex_lock(&svc->lock);
	if (!svc->up) {
		tnpu_mutex_unlock(&svc->lock);
		return 0;
	}
	paddr = tnpu_loader_load(svc->loader, name, vaddr);
	tnpu_mutex_unlock(&svc->lock);
	return paddr;
}

void tnpu_unload(unsigned int paddr)
{
	struct tnpu_service *svc = s_svc;

	if (svc == NULL || !svc->up || paddr == 0)
		return;
	tnpu_mutex_lock(&svc->lock);
	if (svc->up)
		tnpu_loader_unload(svc->loader, paddr);
	tnpu_mutex_unlock(&svc->lock);
}
