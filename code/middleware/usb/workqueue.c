#include <common.h>
#include <list.h>
#include <spinlock.h>
#include <os.h>
#include "im_hrtimer.h"

#include "workqueue.h"

static void workqueue_thread(void *data)
{
	unsigned long flags;
	struct work_struct *work;
	struct workqueue_struct *wq = data;

	spin_lock_irqsave(&wq->lock, flags);
	while(wq->active) {
		while(list_empty(&wq->list)) {
			spin_unlock_irqrestore(&wq->lock, flags);

			os_thread_wait();

			if (!wq->active) {
				os_thread_waiter_wakeup(&wq->thread_notifier);
				return;
			}
			spin_lock_irqsave(&wq->lock, flags);
		}

		work = list_first_entry(&wq->list, struct work_struct, entry);
		work->state = WORK_STRUCT_STATE_PENDING;
		spin_unlock_irqrestore(&wq->lock, flags);

		if (work->thread_func)
			work->thread_func(work->data);

		spin_lock_irqsave(&wq->lock, flags);
		list_del(&work->entry);
		work->state = WORK_STRUCT_STATE_INACTIVE;
	}
	spin_unlock_irqrestore(&wq->lock, flags);
	os_thread_waiter_wakeup(&wq->thread_notifier);
}

void create_workqueue(struct workqueue_struct *wq)
{
	assert(wq);

	INIT_LIST_HEAD(&wq->list);
	spin_lock_init(&wq->lock);

	wq->active = 1;
	os_thread_waiter_init(&wq->thread_notifier);
	/* MTP command processing nests storage/object descriptors and filesystem
	 * callbacks, so keep enough headroom for the largest USB function. */
	wq->thread_task = os_thread_create("workqueue_thread", 8192, workqueue_thread, wq);
}

void destroy_workqueue(struct workqueue_struct *wq)
{
	unsigned int active;
	unsigned long flags;
	struct work_struct *work;

	assert(wq);

	spin_lock_irqsave(&wq->lock, flags);
	active = wq->active;
	if (active) {
		while(!list_empty(&wq->list)) {
			work = list_first_entry(&wq->list, struct work_struct, entry);
			list_del(&work->entry);
			work->state = WORK_STRUCT_STATE_INACTIVE;
		}

		wq->active = 0;
		os_thread_wakeup(wq->thread_task);
	}
	spin_unlock_irqrestore(&wq->lock, flags);

	if (active)
		os_thread_waiter_wait(&wq->thread_notifier);
}

void init_work_struct(struct work_struct *work, thread_func_t thread_func, void *data)
{
	assert(work);

	work->state = WORK_STRUCT_STATE_INACTIVE;
	work->data = data;
	work->thread_func = thread_func;
}

int queue_work(struct workqueue_struct *wq, struct work_struct *work)
{
	int ret = 0;
	unsigned long flags;

	assert(wq);
	assert(work);

	spin_lock_irqsave(&wq->lock, flags);
	assert(wq->active);
	if (work->state == WORK_STRUCT_STATE_INACTIVE) {
		work->state = WORK_STRUCT_STATE_ACTIVE;
		list_add_tail(&work->entry, &wq->list);
		os_thread_wakeup(wq->thread_task);
		ret = 1;
	}
	spin_unlock_irqrestore(&wq->lock, flags);

	return ret;
}

int work_pending(struct work_struct *work)
{
	return work->state != WORK_STRUCT_STATE_INACTIVE;
}


static void delayed_work_timer_callback(os_hrtimer_t *hrtimer)
{
	struct delayed_work *dwork = container_of(hrtimer, struct delayed_work, timer);

	queue_work(dwork->wq, &dwork->work);
}

void init_delayed_work_struct(struct delayed_work *dwork, thread_func_t thread_func, void *data)
{
	error_code_t ret;

	assert(dwork);

	ret = os_hrtimer_init(&dwork->timer, delayed_work_timer_callback);
	if (ret != IM_OK) {
		printf("%s: os_hrtimer_init failed dwork=%p callback=%p data=%p ret=%d\n",
		       __func__, dwork, delayed_work_timer_callback, data, ret);
		return;
	}

	init_work_struct(&dwork->work, thread_func, data);
}

void queue_delayed_work(struct workqueue_struct *wq, struct delayed_work *dwork, unsigned long delay)
{
	error_code_t ret;

	assert(wq);
	assert(dwork);

	dwork->wq = wq;
	ret = os_hrtimer_start(&dwork->timer, delay);
	if (ret != IM_OK) {
		printf("%s: os_hrtimer_start failed wq=%p dwork=%p timer=%p delay=%lu ret=%d\n",
		       __func__, wq, dwork, &dwork->timer, delay, ret);
	}
}

void cancel_delayed_work(struct delayed_work *dwork)
{
	error_code_t ret;

	assert(dwork);

	ret = os_hrtimer_cancel(&dwork->timer);
	if (ret != IM_OK) {
		printf("%s: os_hrtimer_cancel failed dwork=%p timer=%p ret=%d\n",
		       __func__, dwork, &dwork->timer, ret);
	}
}

int delayed_work_pending(struct delayed_work *dwork)
{
	return dwork->work.state != WORK_STRUCT_STATE_INACTIVE;
}
