#include "im_af_player_common.h"

static bool im_af_player_scheduler_candidate(const im_af_player_task_t *task)
{
    if (task == NULL || !task->in_use || task->worker_exited ||
        task->stop_requested || task->pause_requested) {
        return false;
    }
    if (task->task_cfg.mix.enable_mix) {
        return false;
    }
    return task->state == IM_AF_PLAYER_READY ||
           task->state == IM_AF_PLAYER_RUNNING ||
           task->state == IM_AF_PLAYER_INTERRUPTED;
}

static im_af_player_task_t *im_af_player_scheduler_choose_task(im_af_player_context_t *context)
{
    im_af_player_task_t *task = NULL;
    unsigned int i;

    for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
        im_af_player_task_t *candidate = &context->tasks[i];
        if (!im_af_player_scheduler_candidate(candidate)) {
            continue;
        }
        if (task == NULL || candidate->pri > task->pri) {
            task = candidate;
        }
    }
    return task;
}

im_af_player_scheduler_result_t im_af_player_scheduler_prepare(im_af_player_task_t *task)
{
    im_af_player_context_t *context = im_af_player_context_get();
    im_af_player_task_t *task_choose;

    if (task == NULL || context == NULL) {
        return IM_AF_PLAYER_SCHED_WAIT;
    }

    os_mutex_lock(&context->lock);
    task_choose = im_af_player_scheduler_choose_task(context);
    if (context->focus == task) {
        if (task->pause_requested) {
            task->state = IM_AF_PLAYER_PAUSED;
            os_mutex_unlock(&context->lock);
            return IM_AF_PLAYER_SCHED_INTERRUPT;
        }
        if (task_choose == task || task_choose == NULL || task_choose->pri <= task->pri) {
            os_mutex_unlock(&context->lock);
            return IM_AF_PLAYER_SCHED_RUN;
        }
        task->state = IM_AF_PLAYER_INTERRUPTED;
        os_mutex_unlock(&context->lock);
        return IM_AF_PLAYER_SCHED_INTERRUPT;
    }
    if (context->focus != NULL || task_choose != task) {
        os_mutex_unlock(&context->lock);
        return IM_AF_PLAYER_SCHED_WAIT;
    }
    task->resume_pending = task->state == IM_AF_PLAYER_INTERRUPTED ||
                           task->state == IM_AF_PLAYER_PAUSED;
    context->focus = task;
    task->state = IM_AF_PLAYER_RUNNING;
    os_mutex_unlock(&context->lock);
    return IM_AF_PLAYER_SCHED_RUN;
}

void im_af_player_scheduler_interrupt(im_af_player_task_t *task,
                                      bool stop_success)
{
    im_af_player_context_t *context = im_af_player_context_get();

    if (task == NULL || context == NULL) {
        return;
    }
    os_mutex_lock(&context->lock);
    if (context->focus == task) {
        context->focus = NULL;
    }
    if (!stop_success) {
        task->state = IM_AF_PLAYER_ERROR;
    }
    os_mutex_unlock(&context->lock);
}

void im_af_player_scheduler_finish(im_af_player_task_t *task)
{
    im_af_player_context_t *context = im_af_player_context_get();

    if (task == NULL || context == NULL) {
        return;
    }
    os_mutex_lock(&context->lock);
    if (context->focus == task) {
        context->focus = NULL;
    }
    os_mutex_unlock(&context->lock);
}
