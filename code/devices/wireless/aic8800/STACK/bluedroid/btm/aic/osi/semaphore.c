#include "osi/semaphore.h"
#include "rtos_port.h"

int osi_sem_new(osi_sem_t *sem, uint32_t max_count, uint32_t init_count)
{
	if (sem == NULL) {
		return -1;
	}
	if (aicwf_rtos_semaphore_create(sem, "btsm", (int)max_count, (int)init_count) != 0) {
		*sem = NULL;
		return -1;
	}
	return 0;
}

void osi_sem_free(osi_sem_t *sem)
{
	if (sem == NULL || *sem == NULL) {
		return;
	}
	aicwf_rtos_semaphore_delete(*sem);
	*sem = NULL;
}

int osi_sem_take(osi_sem_t *sem, uint32_t timeout)
{
	int to;

	if (sem == NULL || *sem == NULL) {
		return -1;
	}
	to = (timeout == OSI_SEM_MAX_TIMEOUT) ? -1 : (int)timeout;
	if (aicwf_rtos_semaphore_wait(*sem, to) != 0) {
		return -1;
	}
	return 0;
}

void osi_sem_give(osi_sem_t *sem)
{
	if (sem != NULL && *sem != NULL) {
		(void)aicwf_rtos_semaphore_signal(*sem, false);
	}
}
