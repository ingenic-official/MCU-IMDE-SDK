#include <string.h>
#include <pthread.h>
#include <os/os.h>
#include <errno.h>
#include <stdlib.h>
#include <lib/im_list.h>
#include <limits.h>
#include "FreeRTOS.h"
#include "task.h"

struct m_key {
    struct list_head list;
    void (*destructor)(void *);
};

struct m_key_data {
    struct list_head link; // link 到每个线程
    struct list_head link2; // link 到对应的 key
    struct m_key *key;
    void *data;
};

struct m_thread {
    int detachstate;
    int stacksize;
    void *(*startroutine)(void *);
    void *arg;
    thread_ptr_t thread;
    void *ret_value;
    thread_waiter_t start_waiter;

    int join_started;
    struct list_head keylist;
    int is_stop;
};

#define M_DEFAULT_STACK_SIZE 8192

static const pthread_attr_t default_attr = {
    .is_initialized = 1,
    .schedpolicy = SCHED_OTHER,
    .schedparam.sched_priority = OS_priority_normal,
    .detachstate = PTHREAD_CREATE_JOINABLE,
    .stacksize = M_DEFAULT_STACK_SIZE,
};

int pthread_attr_init(pthread_attr_t *attr)
{
    if (!attr)
        return EINVAL;
    *attr = default_attr;
    return 0;
}

int pthread_attr_destroy(pthread_attr_t *attr)
{
    (void) attr;

    return 0;
}

int pthread_attr_getdetachstate(const pthread_attr_t *attr, int *detachstate)
{
    if (attr->detachstate == PTHREAD_CREATE_JOINABLE)
        *detachstate = PTHREAD_CREATE_JOINABLE;
    else
        *detachstate = PTHREAD_CREATE_DETACHED;

    return 0;
}

int pthread_attr_setdetachstate(pthread_attr_t *attr, int detachstate)
{
    if (detachstate != PTHREAD_CREATE_DETACHED &&
        detachstate != PTHREAD_CREATE_JOINABLE)
        return EINVAL;

    attr->detachstate = detachstate;

    return 0;
}

int pthread_attr_getschedparam(
    const pthread_attr_t *attr, struct sched_param *param)
{
    *param = attr->schedparam;

    return 0;
}

int pthread_attr_setschedparam(
    pthread_attr_t *attr, const struct sched_param *param)
{
    if (param == NULL)
        return EINVAL;

    if (param->sched_priority > OS_priority_realtime ||
        param->sched_priority < OS_priority_idle)
        return ENOTSUP;

    attr->schedparam = *param;

    return 0;
}

int pthread_attr_setschedpolicy(pthread_attr_t *attr, int policy)
{
    if (!attr)
        return EINVAL;
    if (policy != SCHED_OTHER)
        return ENOTSUP;
    attr->schedpolicy = policy;

    return 0;
}

int pthread_attr_getstacksize(const pthread_attr_t *attr, size_t *stacksize)
{
    *stacksize = attr->stacksize;

    return 0;
}

int pthread_attr_setstacksize(pthread_attr_t *attr, size_t stacksize)
{
    if (!attr || stacksize < PTHREAD_STACK_MIN || stacksize > INT_MAX)
        return EINVAL;

    attr->stacksize = stacksize;

    return 0;
}

pthread_t pthread_self(void)
{
    return (pthread_t)pvTaskGetThreadLocalStoragePointer(NULL, 1);
}

int pthread_equal(pthread_t t1, pthread_t t2)
{
    return t1 == t2;
}

int pthread_getschedparam(
    pthread_t thread, int *policy, struct sched_param *param)
{
    struct m_thread *thread_data = (void *)thread;

    if (!thread_data)
        return ESRCH;

    if (policy)
        *policy = SCHED_OTHER;
    if (param)
        param->sched_priority = os_thread_get_priority(thread_data->thread);

    return 0;
}

int pthread_setschedparam(
    pthread_t thread, int policy, const struct sched_param *param)
{
    struct m_thread *thread_data = (void *)thread;

    if (!thread_data)
        return ESRCH;

    if (param == NULL)
        return EINVAL;

    if (param->sched_priority > OS_priority_realtime ||
        param->sched_priority < OS_priority_idle)
        return ENOTSUP;

    if (policy != SCHED_OTHER)
        return ENOTSUP;
    os_thread_set_priority(thread_data->thread, param->sched_priority);

    return 0;
}


static void pthread_do_exit(struct m_thread *thread_data)
{
    /* 删除线程私有数据
     */
    struct list_head *pos, *n;
    list_for_each_safe(pos, n, &thread_data->keylist) {
        struct m_key_data *data = list_entry(pos, struct m_key_data, link);
        void (*destructor)(void *) = NULL;
        os_enter_critical();
        list_del(&data->link);
        if (data->key) {
            list_del(&data->link2);
            destructor = data->key->destructor;
        }
        os_exit_critical();

        if (destructor && data->data)
            destructor(data->data);

        free(data);
    }

    os_thread_set_retval(NULL, thread_data->ret_value);
    os_enter_critical();
    thread_data->is_stop = 1;
    vTaskSetThreadLocalStoragePointer(NULL, 1, NULL);
    if (thread_data->detachstate == PTHREAD_CREATE_DETACHED)
        free(thread_data);
    os_exit_critical();
    os_thread_delete(NULL);
    for (;;)
        os_thread_yield();
}

static void pthread_thread_func(void *data)
{
    struct m_thread *thread_data = data;

    if (!thread_data) {
        os_thread_delete(NULL);
        return;
    }

    os_thread_waiter_wait(&thread_data->start_waiter);
    os_thread_waiter_uninit(&thread_data->start_waiter);

    vTaskSetThreadLocalStoragePointer(NULL, 1, thread_data);
    thread_data->ret_value = thread_data->startroutine(thread_data->arg);
    pthread_do_exit(thread_data);
}

void pthread_exit(void *retval)
{
    struct m_thread *thread_data = (void *)pthread_self();

    if (thread_data) {
        thread_data->ret_value = retval;
        pthread_do_exit(thread_data);
    }
    os_thread_delete(NULL);
    vTaskDelete(NULL);
    for (;;)
        os_thread_yield();
}

int pthread_join(pthread_t pthread, void **retval)
{
    struct m_thread *thread_data = (void *)pthread;

    if (!thread_data)
        return ESRCH;
    if (pthread == pthread_self())
        return EDEADLK;
    os_enter_critical();
    if (thread_data->detachstate != PTHREAD_CREATE_JOINABLE || thread_data->join_started) {
        os_exit_critical();
        return EINVAL;
    }
    thread_data->join_started = 1;
    os_exit_critical();
    if (os_thread_join(thread_data->thread, retval)) {
        thread_data->join_started = 0;
        return EINVAL;
    }
    free(thread_data);
    return 0;
}

int pthread_create(pthread_t *thread,
    const pthread_attr_t *attr, void *(*startroutine)(void *), void *arg)
{
    if (!thread || !startroutine)
        return EINVAL;
    if (!attr)
        attr = &default_attr;
    if (attr->stacksize < PTHREAD_STACK_MIN ||
        (attr->detachstate != PTHREAD_CREATE_JOINABLE &&
         attr->detachstate != PTHREAD_CREATE_DETACHED))
        return EINVAL;
    if (!os_priority_is_valid(attr->schedparam.sched_priority) ||
        attr->schedpolicy != SCHED_OTHER)
        return ENOTSUP;

    struct m_thread *thread_data = calloc(1, sizeof(*thread_data));
    if (!thread_data)
        return EAGAIN;
    thread_data->stacksize = attr->stacksize;
    thread_data->detachstate = attr->detachstate;
    thread_data->startroutine = startroutine;
    thread_data->arg = arg;
    INIT_LIST_HEAD(&thread_data->keylist);
    os_thread_waiter_init(&thread_data->start_waiter);
    if (thread_data->start_waiter.native_handle == NULL) {
        free(thread_data);
        return EAGAIN;
    }

    thread_data->thread = os_thread_create(
        "pthread", thread_data->stacksize, pthread_thread_func, thread_data);
    if (!thread_data->thread) {
        os_thread_waiter_uninit(&thread_data->start_waiter);
        free(thread_data);
        return EAGAIN;
    }
    os_thread_set_priority(thread_data->thread, attr->schedparam.sched_priority);
    if (attr->detachstate == PTHREAD_CREATE_DETACHED)
        os_thread_detach(thread_data->thread);
    *thread = (pthread_t)thread_data;
    os_thread_waiter_wakeup(&thread_data->start_waiter);
    return 0;
}

int pthread_detach(pthread_t pthread)
{
    struct m_thread *thread_data = (void *)pthread;

    if (!thread_data)
        return ESRCH;
    os_enter_critical();
    if (thread_data->detachstate != PTHREAD_CREATE_JOINABLE || thread_data->join_started) {
        os_exit_critical();
        return EINVAL;
    }
    thread_data->detachstate = PTHREAD_CREATE_DETACHED;
    os_thread_detach(thread_data->thread);
    if (thread_data->is_stop)
        free(thread_data);
    os_exit_critical();
    return 0;
}

int pthread_key_create(pthread_key_t *__key,
                void (*destructor)(void *))
{
    if (!__key)
        return EINVAL;
    struct m_key *key = malloc(sizeof(*key));

    if (!key)
        return EAGAIN;

    key->destructor = destructor;
    INIT_LIST_HEAD(&key->list);

    *__key = (long) key;

    return 0;
}

int pthread_setspecific(pthread_key_t __key, const void *value)
{
    struct m_key *key = (void *) __key;

    struct m_thread *thread_data = (void *)pthread_self();

    if (!thread_data || !key)
        return EINVAL;
    os_enter_critical();

    struct m_key_data *m_data = NULL;

    struct list_head *pos;
    list_for_each(pos, &thread_data->keylist) {
        struct m_key_data *data = list_entry(pos, struct m_key_data, link);
        if ((void *)data->key == key) {
            m_data = data;
            break;
        }
    }

    if (!m_data) {
        m_data = malloc(sizeof(*m_data));
        if (!m_data) {
            os_exit_critical();
            return ENOMEM;
        }
        m_data->key = key;
        list_add_tail(&m_data->link, &thread_data->keylist);
        list_add_tail(&m_data->link2, &key->list);
    }

    m_data->data = (void *)value;

    os_exit_critical();

    return 0;
}

void *pthread_getspecific(pthread_key_t __key)
{
    struct m_key *key = (void *) __key;

    struct m_thread *thread_data = (void *)pthread_self();

    if (!thread_data || !key)
        return NULL;

    os_enter_critical();

    struct m_key_data *m_data = NULL;

    struct list_head *pos;
    list_for_each(pos, &thread_data->keylist) {
        struct m_key_data *data = list_entry(pos, struct m_key_data, link);
        if ((void *)data->key == key) {
            m_data = data;
            break;
        }
    }

    os_exit_critical();

    return m_data ? m_data->data : NULL;
}

/* Thread-Specific Data Key Deletion, P1003.1c/Draft 10, p. 167 */

int pthread_key_delete(pthread_key_t __key)
{
    struct m_key *key = (void *) __key;

    if (!key)
        return EINVAL;

    os_enter_critical();

    struct list_head *pos, *n;
    list_for_each_safe(pos, n, &key->list) {
        struct m_key_data *data = list_entry(pos, struct m_key_data, link2);
        list_del(&data->link2);
        list_del(&data->link);
        free(data);
    }

    free(key);

    os_exit_critical();

    return 0;
}
