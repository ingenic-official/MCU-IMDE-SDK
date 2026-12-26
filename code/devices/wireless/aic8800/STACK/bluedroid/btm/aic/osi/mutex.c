#include "osi/mutex.h"
#include "rtos_port.h"

static osi_mutex_t s_gl_mutex;
static rtos_task_handle s_gl_owner;
static int s_gl_count;

int osi_mutex_new(osi_mutex_t *mutex)
{
	if (mutex == NULL) {
		return -1;
	}
	if (aicwf_rtos_mutex_create(mutex, "btmx") != 0) {
		*mutex = NULL;
		return -1;
	}
	return 0;
}

int osi_mutex_lock(osi_mutex_t *mutex, uint32_t timeout)
{
	int to;

	if (mutex == NULL || *mutex == NULL) {
		return -1;
	}
	to = (timeout == OSI_MUTEX_MAX_TIMEOUT) ? -1 : (int)timeout;
	if (aicwf_rtos_mutex_lock(*mutex, to) != 0) {
		return -1;
	}
	return 0;
}

void osi_mutex_unlock(osi_mutex_t *mutex)
{
	if (mutex != NULL && *mutex != NULL) {
		(void)aicwf_rtos_mutex_unlock(*mutex);
	}
}

void osi_mutex_free(osi_mutex_t *mutex)
{
	if (mutex == NULL || *mutex == NULL) {
		return;
	}
	aicwf_rtos_mutex_delete(*mutex);
	*mutex = NULL;
}

int osi_mutex_global_init(void)
{
	s_gl_owner = NULL;
	s_gl_count = 0;
	if (osi_mutex_new(&s_gl_mutex) != 0) {
		return -1;
	}
	osi_mutex_global_lock();
	osi_mutex_global_lock();
	osi_mutex_global_unlock();
	osi_mutex_global_unlock();
	return 0;
}

void osi_mutex_global_deinit(void)
{
	s_gl_owner = NULL;
	s_gl_count = 0;
	osi_mutex_free(&s_gl_mutex);
}

void osi_mutex_global_lock(void)
{
	rtos_task_handle me = aicwf_rtos_get_current_task();

	if (s_gl_count > 0 && s_gl_owner == me) {
		s_gl_count++;
		return;
	}
	(void)osi_mutex_lock(&s_gl_mutex, OSI_MUTEX_MAX_TIMEOUT);
	s_gl_owner = me;
	s_gl_count = 1;
}

void osi_mutex_global_unlock(void)
{
	if (s_gl_count > 1) {
		s_gl_count--;
		return;
	}
	s_gl_count = 0;
	s_gl_owner = NULL;
	osi_mutex_unlock(&s_gl_mutex);
}
