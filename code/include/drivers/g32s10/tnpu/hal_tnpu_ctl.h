#ifndef HAL_TNPU_H
#define HAL_TNPU_H

int hal_tnpu_context_alloc(void);
void hal_tnpu_context_free(void);

int hal_tnpu_clock_enable(const char *father, unsigned int rate_hz);
void hal_tnpu_clock_disable(void);

int hal_tnpu_core_setup(void);
int hal_tnpu_core_status(void);
void hal_tnpu_core_wakeup(void);
int hal_tnpu_core_stop(void);

int hal_tnpu_task_set(
		unsigned int func_pc,
		unsigned int arg0,
		unsigned int arg1,
		unsigned int arg2,
		unsigned int arg3);

void hal_tnpu_task_clear(void);

unsigned int hal_tnpu_task_done_id(void);
unsigned int hal_tnpu_task_pc(void);
unsigned int hal_tnpu_task_arg(unsigned int index);

int hal_tnpu_task_stack_ok(void);

unsigned int hal_tnpu_irq_ack(void);
unsigned int hal_tnpu_irq_num(void);

#endif /* HAL_TNPU_H */
