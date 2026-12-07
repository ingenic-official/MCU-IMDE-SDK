#include "im_jpege.h"

#include "im_check.h"
#include "im_irq.h"
#include "im_log.h"
#include "os/mutex.h"
#include "os/thread_waiter.h"

#include <string.h>

#define IM_JPEGE_IRQ_NAME    "im_jpege"

typedef struct {
    volatile im_jpege_state_t state;
    uint32_t timeout_ms;
    volatile error_code_t irq_result;
    im_jpege_job_t job;
    thread_waiter_t waiter;
} im_jpege_runtime_t;

static im_jpege_runtime_t s_im_jpege;
static DEFINE_MUTEX(s_im_jpege_lock);

static error_code_t im_jpege_irq_event_to_error(hal_jpege_irq_event_t event)
{
    switch (event) {
    case HAL_JPEGE_IRQ_EVENT_FRAME_DONE:
        return IM_OK;
    case HAL_JPEGE_IRQ_EVENT_TIMEOUT:
        return IM_ERR_TIMEOUT;
    case HAL_JPEGE_IRQ_EVENT_OVERFLOW:
    case HAL_JPEGE_IRQ_EVENT_FRAME_START_ABNORMAL:
        return IM_ERR_HARDWARE;
    default:
        return IM_ERR_IO;
    }
}

static void im_jpege_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    (void)user_ctx;

    hal_jpege_irq_handler();
}

static void im_jpege_frame_callback(hal_jpege_irq_event_t event)
{
    if (s_im_jpege.state != IM_JPEGE_STATE_RUNNING) {
        return;
    }

    s_im_jpege.irq_result = im_jpege_irq_event_to_error(event);
    os_thread_waiter_wakeup(&s_im_jpege.waiter);
}

static error_code_t im_jpege_irq_open(void)
{
    error_code_t ret;

    os_thread_waiter_init(&s_im_jpege.waiter);

    ret = sys_irq_request((uint32_t)IRQ_JPEG_ENC,
                         im_jpege_irq_entry,
                         IM_JPEGE_IRQ_NAME,
                         NULL);
    if (ret != IM_OK) {
        os_thread_waiter_uninit(&s_im_jpege.waiter);
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_JPEG_ENC);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_JPEG_ENC);
        os_thread_waiter_uninit(&s_im_jpege.waiter);
        return ret;
    }

    return IM_OK;
}

static void im_jpege_irq_close(void)
{
    (void)sys_irq_disable((uint32_t)IRQ_JPEG_ENC);
    (void)sys_irq_release((uint32_t)IRQ_JPEG_ENC);
    os_thread_waiter_uninit(&s_im_jpege.waiter);
}

static error_code_t im_jpege_wait_for_irq_event(void)
{
    if (os_thread_waiter_wait_timeout(&s_im_jpege.waiter,
                                   s_im_jpege.timeout_ms) != 0) {
        IM_LOGE("jpege wait frame event timeout");
        return IM_ERR_TIMEOUT;
    }

    return s_im_jpege.irq_result;
}

static error_code_t im_jpege_start_frame_locked(const hal_jpege_frame_t *frame)
{
    error_code_t ret;

    if (frame == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_im_jpege.state == IM_JPEGE_STATE_RUNNING) {
        return IM_ERR_BUSY;
    }
    if (s_im_jpege.state != IM_JPEGE_STATE_CONFIGURED) {
        return IM_ERR_NOT_READY;
    }

    s_im_jpege.irq_result = IM_ERR_BUSY;
    s_im_jpege.state = IM_JPEGE_STATE_RUNNING;

    ret = hal_jpege_start_frame(frame);
    if (ret != IM_OK) {
        s_im_jpege.state = IM_JPEGE_STATE_CONFIGURED;
        return ret;
    }

    return IM_OK;
}

static error_code_t im_jpege_wait_frame_locked(hal_jpege_frame_t *frame)
{
    error_code_t ret;

    if (frame == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_im_jpege.state != IM_JPEGE_STATE_RUNNING) {
        return IM_ERR_NOT_READY;
    }

    ret = im_jpege_wait_for_irq_event();

    if (ret != IM_OK) {
        s_im_jpege.state = IM_JPEGE_STATE_ERROR;
        IM_LOGE("jpege frame aborted ret=%d, the next encode resets and "
                "reconfigures the sequence",
                (int)ret);
        return ret;
    }

    s_im_jpege.state = IM_JPEGE_STATE_CONFIGURED;

    return hal_jpege_get_result(frame);
}

static error_code_t im_jpege_process_frame(hal_jpege_frame_t *frame)
{
    error_code_t ret;

    ret = im_jpege_start_frame_locked(frame);
    if (ret != IM_OK) {
        return ret;
    }

    return im_jpege_wait_frame_locked(frame);
}

static error_code_t im_jpege_configure_locked(const im_jpege_job_t *job)
{
    error_code_t ret;

    if (s_im_jpege.state == IM_JPEGE_STATE_ERROR) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_jpege_sequence_configure(&job->param, &job->config);
    if (ret != IM_OK) {
        return ret;
    }

    s_im_jpege.job = *job;
    s_im_jpege.state = IM_JPEGE_STATE_CONFIGURED;

    return IM_OK;
}

static error_code_t im_jpege_apply_shadow(const im_jpege_shadow_update_t *shadow)
{
    if (shadow == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    switch (shadow->type) {
    case IM_JPEGE_SHADOW_NONE:
        return IM_OK;
    case IM_JPEGE_SHADOW_QP:
        return hal_jpege_update_qp_with_shadow(shadow->timing, shadow->value);
    case IM_JPEGE_SHADOW_QK_TABLE:
        return hal_jpege_update_qk_table_with_shadow(shadow->timing,
                                                      (hal_jpege_qk_table_t)shadow->value);
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static bool im_jpege_param_matches(const hal_jpege_param_t *lhs,
                                   const hal_jpege_param_t *rhs)
{
    return (lhs->width == rhs->width) &&
           (lhs->height == rhs->height) &&
           (lhs->pix_format == rhs->pix_format) &&
           (lhs->bayer_format == rhs->bayer_format) &&
           (lhs->qp == rhs->qp) &&
           (lhs->qk_table == rhs->qk_table);
}

static bool im_jpege_config_matches(const hal_jpege_config_t *lhs,
                                    const hal_jpege_config_t *rhs)
{
    return (lhs->codec.restart_markers_en == rhs->codec.restart_markers_en) &&
           (lhs->codec.restart_mcu_num == rhs->codec.restart_mcu_num) &&
           (lhs->codec.qt_mode == rhs->codec.qt_mode) &&
           (lhs->codec.qt_table == rhs->codec.qt_table) &&
           (lhs->start_auto == rhs->start_auto) &&
           (lhs->reset_auto == rhs->reset_auto) &&
           (lhs->wrap == rhs->wrap) &&
           (lhs->ar_outstanding == rhs->ar_outstanding) &&
           (lhs->awlen == rhs->awlen) &&
           (lhs->isp_en == rhs->isp_en) &&
           (lhs->reset_cycle == rhs->reset_cycle) &&
           (lhs->hw_timeout.is_enabled == rhs->hw_timeout.is_enabled) &&
           (lhs->hw_timeout.thrd == rhs->hw_timeout.thrd);
}

static bool im_jpege_job_matches(const im_jpege_job_t *lhs,
                                 const im_jpege_job_t *rhs)
{
    return im_jpege_param_matches(&lhs->param, &rhs->param) &&
           im_jpege_config_matches(&lhs->config, &rhs->config);
}

void im_jpege_struct_init(im_jpege_job_t *job, im_jpege_frame_t *frame)
{
    if ((job == NULL) || (frame == NULL)) {
        return;
    }

    (void)memset(&frame->shadow, 0, sizeof(frame->shadow));
    hal_jpege_struct_init(&job->param, &job->config, &frame->hal_frame);
}

error_code_t im_jpege_init(uint32_t timeout_ms)
{
    error_code_t ret;

    os_mutex_lock(&s_im_jpege_lock);

    if (s_im_jpege.state != IM_JPEGE_STATE_UNINITIALIZED) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = im_jpege_irq_open();
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_jpege_init();
    if (ret != IM_OK) {
        im_jpege_irq_close();
        goto out;
    }

    (void)hal_jpege_callback_register(im_jpege_frame_callback);
    s_im_jpege.timeout_ms = (timeout_ms == 0U) ?
                            IM_JPEGE_DEFAULT_TIMEOUT_MS : timeout_ms;
    s_im_jpege.state = IM_JPEGE_STATE_INITIALIZED;

out:
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}

error_code_t im_jpege_set_clk_rate(uint32_t rate_hz)
{
    error_code_t ret;

    os_mutex_lock(&s_im_jpege_lock);

    if (s_im_jpege.state == IM_JPEGE_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    if (s_im_jpege.state == IM_JPEGE_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_jpege_set_clock_rate(rate_hz);

out:
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}

uint32_t im_jpege_get_clk_rate(void)
{
    uint32_t rate_hz;

    os_mutex_lock(&s_im_jpege_lock);
    rate_hz = hal_jpege_get_clock_rate();
    os_mutex_unlock(&s_im_jpege_lock);

    return rate_hz;
}

error_code_t im_jpege_set_configure(const im_jpege_job_t *job)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(job != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_jpege_lock);

    if (s_im_jpege.state == IM_JPEGE_STATE_ERROR) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    if (s_im_jpege.state == IM_JPEGE_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    if (s_im_jpege.state == IM_JPEGE_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = im_jpege_configure_locked(job);

out:
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}

error_code_t im_jpege_deinit(void)
{
    os_mutex_lock(&s_im_jpege_lock);

    if (s_im_jpege.state != IM_JPEGE_STATE_UNINITIALIZED) {
        (void)hal_jpege_callback_register(NULL);
        (void)hal_jpege_deinit();
        im_jpege_irq_close();
        s_im_jpege.state = IM_JPEGE_STATE_UNINITIALIZED;
    }

    os_mutex_unlock(&s_im_jpege_lock);
    return IM_OK;
}

error_code_t im_jpege_start_frame(const hal_jpege_frame_t *frame)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_jpege_lock);
    ret = im_jpege_start_frame_locked(frame);
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}

error_code_t im_jpege_wait_frame(hal_jpege_frame_t *frame)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_jpege_lock);
    ret = im_jpege_wait_frame_locked(frame);
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}

static error_code_t im_jpege_recover_locked(void)
{
    error_code_t ret;

    ret = hal_jpege_reset();
    if (ret != IM_OK) {
        s_im_jpege.state = IM_JPEGE_STATE_ERROR;
        IM_LOGE("jpege reset failed ret=%d", (int)ret);
        return ret;
    }

    s_im_jpege.irq_result = IM_ERR_BUSY;
    s_im_jpege.state = IM_JPEGE_STATE_INITIALIZED;

    return IM_OK;
}

error_code_t im_jpege_reset(void)
{
    error_code_t ret;

    os_mutex_lock(&s_im_jpege_lock);

    if (s_im_jpege.state == IM_JPEGE_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    if (s_im_jpege.state == IM_JPEGE_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = im_jpege_recover_locked();

out:
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}

im_jpege_state_t im_jpege_get_state(void)
{
    return s_im_jpege.state;
}

error_code_t im_jpege_encode(const im_jpege_job_t *job, im_jpege_frame_t *frame)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(job != NULL, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(frame != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_jpege_lock);

    if (s_im_jpege.state == IM_JPEGE_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    if (s_im_jpege.state == IM_JPEGE_STATE_ERROR) {
        ret = im_jpege_recover_locked();
        if (ret != IM_OK) {
            goto out;
        }
    }

    if (s_im_jpege.state == IM_JPEGE_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    if ((s_im_jpege.state == IM_JPEGE_STATE_INITIALIZED) ||
        !im_jpege_job_matches(job, &s_im_jpege.job)) {
        ret = im_jpege_configure_locked(job);
        if (ret != IM_OK) {
            goto out;
        }
    }

    ret = im_jpege_apply_shadow(&frame->shadow);
    if (ret == IM_OK) {
        ret = im_jpege_process_frame(&frame->hal_frame);
    }

out:
    os_mutex_unlock(&s_im_jpege_lock);
    return ret;
}
