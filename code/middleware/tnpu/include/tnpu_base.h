/*
 * Server layer: public TNPU service interface.
 * Return: 0 on success, negative error code, -2 on timeout.
 */
#ifndef TNPU_BASE_H
#define TNPU_BASE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Submit without waiting; collect the job with tnpu_wait(). */
#define TNPU_JOB_BACKGROUND            (1 << 0)

/* Caller maintains the job buffers' cache; skip the service flush. */
#define TNPU_JOB_KEEP_CACHE            (1 << 1)

/* Reserved0. */
#define TNPU_JOB_OTHER0                (1 << 2)

/* Reserved1. */
#define TNPU_JOB_OTHER1                (1 << 3)

/* Submit with raised priority. */
#define TNPU_JOB_HIGH_PRIORITY         (1 << 4)

/* timeout_ms of tnpu_wait(): wait until the job completes. */
#define TNPU_TIMEOUT_NOT_LIMIT         ((unsigned int)-1)

/**
 * tnpu_init - bring up the core and start the service.
 *
 * Loads the firmware, releases the core from reset, enables the completion
 * IRQ and starts the IRQ thread. Call from task context.
 *
 * Return: 0 on success, negative error code otherwise.
 */
int tnpu_init(void);

/**
 * tnpu_deinit - stop the core and release the service.
 *
 * No-op when not initialized.
 */
void tnpu_deinit(void);

/**
 * tnpu_load - load and relocate one job library.
 * @name: library name.
 * @vaddr: start of the ELF image.
 *
 * Dependencies must be loaded first; loading the same @name only bumps the
 * reference count.
 *
 * Return: physical base address, or 0 on failure.
 */
unsigned int tnpu_load(const char *name, const void *vaddr);

/**
 * tnpu_unload - drop one reference of a loaded library.
 * @paddr: base address returned by tnpu_load(); 0 is ignored.
 */
void tnpu_unload(unsigned int paddr);

/**
 * tnpu_submit - submit one job to the core.
 * @ctl: TNPU_JOB_* control bits.
 * @func_pc: job entry point, physical address, non-zero.
 * @arg0: first job argument.
 * @arg1: second job argument.
 * @arg2: third job argument.
 * @arg3: fourth job argument.
 * @task_id: optional job id output, may be NULL.
 *
 * Waits for a free queue slot; also waits for completion unless
 * TNPU_JOB_BACKGROUND is set.
 *
 * Return: 0 on success, -2 on timeout, negative error code otherwise.
 */
int tnpu_submit(unsigned int ctl,
		unsigned int func_pc,
		unsigned int arg0,
		unsigned int arg1,
		unsigned int arg2,
		unsigned int arg3,
		unsigned int *task_id);

/**
 * tnpu_wait - wait for one submitted job.
 * @task_id: id returned by tnpu_submit().
 * @timeout_ms: timeout in milliseconds; TNPU_TIMEOUT_NOT_LIMIT waits forever.
 *
 * Return 0 also covers jobs that faulted; the fault context stays in the
 * task block.
 *
 * Return: 0 on completion, -2 on timeout, negative error code otherwise.
 */
int tnpu_wait(unsigned int task_id,
		unsigned int timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* TNPU_BASE_H */
