#include "im_check.h"

typedef struct {
    uint32_t failure_count;
    bool has_first_failure;
    bool has_last_failure;
    im_check_failure_t first_failure;
    im_check_failure_t last_failure;
} im_check_state_t;

static im_check_state_t s_sdk_check_state;
static im_check_failure_t s_sdk_check_last_failure_snapshot;

static void im_check_lock(void);
static void im_check_unlock(void);
static void im_check_clear_failure(im_check_failure_t *failure);
static void im_check_clear_state_locked(void);
static void im_check_record_failure_locked(const char *scope,
                                            const char *expression,
                                            const char *file,
                                            uint32_t line);

void __attribute__((weak)) im_check_port_lock(void)
{
}

void __attribute__((weak)) im_check_port_unlock(void)
{
}

void __attribute__((weak)) im_check_port_debug_break(void)
{
}

void __attribute__((weak)) im_check_port_panic(void)
{
    __builtin_trap();
    (*(volatile unsigned int *)0) = 0;
    for (;;) {
    }
}

static void im_check_lock(void)
{
    im_check_port_lock();
}

static void im_check_unlock(void)
{
    im_check_port_unlock();
}

static void im_check_clear_failure(im_check_failure_t *failure)
{
    if (failure == NULL) {
        return;
    }

    failure->scope = NULL;
    failure->expression = NULL;
    failure->file = NULL;
    failure->line = 0U;
}

static void im_check_clear_state_locked(void)
{
    s_sdk_check_state.failure_count = 0U;
    s_sdk_check_state.has_first_failure = false;
    s_sdk_check_state.has_last_failure = false;
    im_check_clear_failure(&s_sdk_check_state.first_failure);
    im_check_clear_failure(&s_sdk_check_state.last_failure);
}

static void im_check_record_failure_locked(const char *scope,
                                            const char *expression,
                                            const char *file,
                                            uint32_t line)
{
    if (s_sdk_check_state.failure_count < UINT32_MAX) {
        s_sdk_check_state.failure_count++;
    }

#if CONFIG_SDK_PARAM_CHECK_RECORD
    im_check_failure_t failure;

    failure.scope = scope;
    failure.expression = expression;
    failure.file = file;
    failure.line = line;

    if (!s_sdk_check_state.has_first_failure) {
        s_sdk_check_state.first_failure = failure;
        s_sdk_check_state.has_first_failure = true;
    }

    s_sdk_check_state.last_failure = failure;
    s_sdk_check_state.has_last_failure = true;
#else
    (void)scope;
    (void)expression;
    (void)file;
    (void)line;
#endif
}

void im_check_record_failure(const char *scope,
                              const char *expression,
                              const char *file,
                              uint32_t line)
{
    im_check_lock();

    im_check_record_failure_locked(scope, expression, file, line);

    im_check_unlock();
}

void im_check_handle_failure(const char *scope,
                              const char *expression,
                              const char *file,
                              uint32_t line)
{
    im_check_record_failure(scope, expression, file, line);

#if CONFIG_SDK_PARAM_CHECK_DEBUG_BREAK
    im_check_port_debug_break();
#endif
}

void im_check_assert_failed(const char *scope,
                             const char *expression,
                             const char *file,
                             uint32_t line)
{
    im_check_record_failure(scope, expression, file, line);
    im_check_port_debug_break();

#if CONFIG_SDK_ASSERT_HALT
    im_check_port_panic();
#endif
}

uint32_t im_check_get_failure_count(void)
{
    uint32_t failure_count;

    im_check_lock();

    failure_count = s_sdk_check_state.failure_count;

    im_check_unlock();

    return failure_count;
}

const im_check_failure_t *im_check_get_last_failure(void)
{
    if (!im_check_copy_last_failure(&s_sdk_check_last_failure_snapshot)) {
        im_check_clear_failure(&s_sdk_check_last_failure_snapshot);
    }

    return &s_sdk_check_last_failure_snapshot;
}

bool im_check_copy_first_failure(im_check_failure_t *failure_out)
{
    bool has_failure;

    if (failure_out == NULL) {
        return false;
    }

    im_check_lock();

    has_failure = s_sdk_check_state.has_first_failure;
    if (has_failure) {
        *failure_out = s_sdk_check_state.first_failure;
    } else {
        im_check_clear_failure(failure_out);
    }

    im_check_unlock();

    return has_failure;
}

bool im_check_copy_last_failure(im_check_failure_t *failure_out)
{
    bool has_failure;

    if (failure_out == NULL) {
        return false;
    }

    im_check_lock();

    has_failure = s_sdk_check_state.has_last_failure;
    if (has_failure) {
        *failure_out = s_sdk_check_state.last_failure;
    } else {
        im_check_clear_failure(failure_out);
    }

    im_check_unlock();

    return has_failure;
}

void im_check_get_snapshot(im_check_snapshot_t *snapshot_out)
{
    if (snapshot_out == NULL) {
        return;
    }

    im_check_lock();

    snapshot_out->failure_count = s_sdk_check_state.failure_count;
    snapshot_out->has_first_failure = s_sdk_check_state.has_first_failure;
    snapshot_out->has_last_failure = s_sdk_check_state.has_last_failure;
    snapshot_out->first_failure = s_sdk_check_state.first_failure;
    snapshot_out->last_failure = s_sdk_check_state.last_failure;

    im_check_unlock();
}

void im_check_reset_failures(void)
{
    im_check_lock();

    im_check_clear_state_locked();

    im_check_unlock();

    im_check_clear_failure(&s_sdk_check_last_failure_snapshot);
}
