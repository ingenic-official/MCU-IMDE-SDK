#include "im_mscaler.h"

#include "im_check.h"
#include "im_irq.h"
#include "im_log.h"
#include "os/mutex.h"
#include "os/thread_waiter.h"

#define IM_MSCALER_IRQ_NAME    "im_mscaler"

#define IM_MSCALER_DEFAULT_TIMEOUT_MS    800U

typedef struct {
    hal_mscaler_input_param_t configured_param;
    uint32_t timeout_ms;
    volatile im_mscaler_state_t state;
    thread_waiter_t waiter;
} im_mscaler_runtime_t;

static im_mscaler_runtime_t s_im_mscaler;
static DEFINE_MUTEX(s_im_mscaler_lock);

static void im_mscaler_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    (void)user_ctx;

    hal_mscaler_irq_handler();
}

static void im_mscaler_frame_done_callback(hal_mscaler_irq_event_t event)
{
    (void)event;

    if (s_im_mscaler.state != IM_MSCALER_STATE_RUNNING) {
        return;
    }
    os_thread_waiter_wakeup(&s_im_mscaler.waiter);
}

static bool im_mscaler_is_initialized(void)
{
    return s_im_mscaler.state != IM_MSCALER_STATE_RESET;
}

static error_code_t im_mscaler_irq_open(void)
{
    error_code_t ret;

    os_thread_waiter_init(&s_im_mscaler.waiter);

    ret = sys_irq_request((uint32_t)IRQ_SCALER,
                         im_mscaler_irq_entry,
                         IM_MSCALER_IRQ_NAME,
                         NULL);
    if (ret != IM_OK) {
        os_thread_waiter_uninit(&s_im_mscaler.waiter);
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_SCALER);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_SCALER);
        os_thread_waiter_uninit(&s_im_mscaler.waiter);
        return ret;
    }

    return IM_OK;
}

static void im_mscaler_irq_close(void)
{
    (void)sys_irq_disable((uint32_t)IRQ_SCALER);
    (void)sys_irq_release((uint32_t)IRQ_SCALER);
    os_thread_waiter_uninit(&s_im_mscaler.waiter);
}

static error_code_t im_mscaler_wait_for_frame_end(void)
{
    uint32_t timeout_ms = s_im_mscaler.timeout_ms;

    if (timeout_ms == 0U) {
        timeout_ms = IM_MSCALER_DEFAULT_TIMEOUT_MS;
    }

    if (os_thread_waiter_wait_timeout(&s_im_mscaler.waiter, timeout_ms) != 0) {
        IM_LOGE("im_mscaler wait frame end timeout");
        return IM_ERR_TIMEOUT;
    }

    return IM_OK;
}

static error_code_t im_mscaler_release(void)
{
    error_code_t ret;

    (void)hal_mscaler_callback_register(NULL);
    ret = hal_mscaler_deinit();
    if (ret != IM_OK) {
        return ret;
    }

    s_im_mscaler.state = IM_MSCALER_STATE_RESET;
    im_mscaler_irq_close();
    return IM_OK;
}

static error_code_t im_mscaler_recover_locked(void)
{
    error_code_t ret;

    ret = hal_mscaler_reset();
    if (ret != IM_OK) {
        return ret;
    }

    (void)os_thread_waiter_wait_timeout(&s_im_mscaler.waiter, 0U);
    s_im_mscaler.state = IM_MSCALER_STATE_INITIALIZED;
    return IM_OK;
}

static bool im_mscaler_param_matches(const hal_mscaler_input_param_t *lhs,
                                     const hal_mscaler_input_param_t *rhs)
{
    return (lhs->out_fmt == rhs->out_fmt) &&
           (lhs->src_width == rhs->src_width) &&
           (lhs->src_height == rhs->src_height) &&
           (lhs->dst_width == rhs->dst_width) &&
           (lhs->dst_height == rhs->dst_height) &&
           (lhs->mstj.out_buff_num == rhs->mstj.out_buff_num) &&
           (lhs->mstj.is_enabled == rhs->mstj.is_enabled);
}

static error_code_t im_mscaler_configure_locked(im_mscaler_frame_t *msca)
{
    error_code_t ret;

    ret = hal_mscaler_set_configure(&msca->param);
    if (ret != IM_OK) {
        return ret;
    }

    s_im_mscaler.configured_param = msca->param;
    s_im_mscaler.state = IM_MSCALER_STATE_CONFIGURED;
    return ret;
}

error_code_t im_mscaler_set_clk_rate(uint32_t rate_hz)
{
    error_code_t ret;

    os_mutex_lock(&s_im_mscaler_lock);

    if (!im_mscaler_is_initialized()) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    if (s_im_mscaler.state == IM_MSCALER_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_mscaler_set_clock_rate(rate_hz);
    if (ret != IM_OK) {
        goto out;
    }

out:
    os_mutex_unlock(&s_im_mscaler_lock);
    return ret;
}

im_mscaler_state_t im_mscaler_get_state(void)
{
    return s_im_mscaler.state;
}

uint32_t im_mscaler_get_clk_rate(void)
{
    uint32_t rate_hz;

    os_mutex_lock(&s_im_mscaler_lock);
    rate_hz = hal_mscaler_get_clock_rate();
    os_mutex_unlock(&s_im_mscaler_lock);

    return rate_hz;
}

error_code_t im_mscaler_init(uint32_t timeout_ms)
{
    error_code_t ret;

    os_mutex_lock(&s_im_mscaler_lock);
    if (im_mscaler_is_initialized()) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = im_mscaler_irq_open();
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_mscaler_init();
    if (ret != IM_OK) {
        im_mscaler_irq_close();
        goto out;
    }

    ret = hal_mscaler_callback_register(im_mscaler_frame_done_callback);
    if (ret != IM_OK) {
        goto cleanup;
    }

    s_im_mscaler.timeout_ms = timeout_ms;
    s_im_mscaler.state = IM_MSCALER_STATE_INITIALIZED;
    goto out;

cleanup:
    {
        error_code_t release_ret = im_mscaler_release();

        if (release_ret != IM_OK) {
            IM_LOGE("im_mscaler init cleanup failed ret=%d", (int)release_ret);
        }
    }
out:
    os_mutex_unlock(&s_im_mscaler_lock);
    return ret;
}

error_code_t im_mscaler_deinit(void)
{
    error_code_t ret = IM_OK;

    os_mutex_lock(&s_im_mscaler_lock);
    if (s_im_mscaler.state == IM_MSCALER_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    if (im_mscaler_is_initialized()) {
        ret = im_mscaler_release();
    }

out:
    os_mutex_unlock(&s_im_mscaler_lock);
    return ret;
}

error_code_t im_mscaler_convert(im_mscaler_frame_t *msca)
{
    error_code_t ret;

    IM_PARAM_CHECK_RETURN(msca != NULL, IM_ERR_INVALID_PARAM);

    os_mutex_lock(&s_im_mscaler_lock);

    if (s_im_mscaler.state == IM_MSCALER_STATE_ERROR) {
        ret = im_mscaler_recover_locked();
        if (ret != IM_OK) {
            goto out;
        }
    }

    if ((s_im_mscaler.state != IM_MSCALER_STATE_INITIALIZED) &&
        (s_im_mscaler.state != IM_MSCALER_STATE_CONFIGURED)) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    if ((s_im_mscaler.state == IM_MSCALER_STATE_INITIALIZED) ||
        !im_mscaler_param_matches(&msca->param,
                                  &s_im_mscaler.configured_param)) {
        s_im_mscaler.state = IM_MSCALER_STATE_INITIALIZED;
        ret = im_mscaler_configure_locked(msca);
        if (ret != IM_OK) {
            goto out;
        }
    }

    s_im_mscaler.state = IM_MSCALER_STATE_RUNNING;
    ret = hal_mscaler_start(&msca->frame);
    if (ret != IM_OK) {
        s_im_mscaler.state = IM_MSCALER_STATE_CONFIGURED;
        goto out;
    }

    ret = im_mscaler_wait_for_frame_end();
    if (ret != IM_OK) {
        error_code_t reset_ret;

        s_im_mscaler.state = IM_MSCALER_STATE_ERROR;
        reset_ret = hal_mscaler_reset();
        if (reset_ret != IM_OK) {
            IM_LOGE("mscaler frame aborted ret=%d but hardware stop failed "
                    "ret=%d; retain buffers until reset succeeds",
                    (int)ret, (int)reset_ret);
            ret = reset_ret;
        } else {
            IM_LOGE("mscaler frame aborted ret=%d, hardware stopped; the next "
                    "convert reconfigures the sequence", (int)ret);
        }
        goto out;
    }

    ret = hal_mscaler_get_result(&msca->frame);
    s_im_mscaler.state = IM_MSCALER_STATE_CONFIGURED;

out:
    os_mutex_unlock(&s_im_mscaler_lock);
    return ret;
}

error_code_t im_mscaler_reset(void)
{
    error_code_t ret = IM_OK;

    os_mutex_lock(&s_im_mscaler_lock);

    if (!im_mscaler_is_initialized()) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    if (s_im_mscaler.state == IM_MSCALER_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = im_mscaler_recover_locked();

out:
    os_mutex_unlock(&s_im_mscaler_lock);
    return ret;
}
