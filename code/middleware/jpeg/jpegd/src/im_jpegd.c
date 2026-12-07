/**
 * @file im_jpegd.c
 * @brief JPEG parser/HAL bridge with serialized synchronous decode operations.
 */
#include "im_jpegd.h"

#include <string.h>

#include "im_irq.h"
#include "im_log.h"
#include "im_jpegd_parser.h"
#include "os/mutex.h"
#include "os/thread_waiter.h"

#define IM_JPEGD_IRQ_NAME             "im_jpegd"
#define IM_JPEGD_DEFAULT_TIMEOUT_MS   (1000U)

typedef enum {
    IM_JPEGD_STATE_UNINITIALIZED = 0,
    IM_JPEGD_STATE_INITIALIZED,
    IM_JPEGD_STATE_CONFIGURED,
    IM_JPEGD_STATE_RUNNING,
} im_jpegd_state_t;

typedef struct {
    im_jpegd_header_parse_result_t parse_result;
    thread_waiter_t waiter;
    volatile hal_jpegd_irq_event_t event;
    volatile im_jpegd_state_t state;
    uint32_t timeout_ms;
} im_jpegd_runtime_t;

static im_jpegd_runtime_t s_im_jpegd;
static DEFINE_MUTEX(s_im_jpegd_lock);

static void im_jpegd_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    (void)user_ctx;

    hal_jpegd_irq_handler();
}

static void im_jpegd_frame_done_callback(hal_jpegd_irq_event_t event)
{
    if (s_im_jpegd.state != IM_JPEGD_STATE_RUNNING) {
        return;
    }

    s_im_jpegd.event = event;
    os_thread_waiter_wakeup(&s_im_jpegd.waiter);
}

static error_code_t im_jpegd_irq_open(void)
{
    error_code_t ret;

    os_thread_waiter_init(&s_im_jpegd.waiter);

    ret = sys_irq_request((uint32_t)IRQ_JPEG_DEC,
                         im_jpegd_irq_entry,
                         IM_JPEGD_IRQ_NAME,
                         NULL);
    if (ret != IM_OK) {
        os_thread_waiter_uninit(&s_im_jpegd.waiter);
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_JPEG_DEC);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_JPEG_DEC);
        os_thread_waiter_uninit(&s_im_jpegd.waiter);
        return ret;
    }

    return IM_OK;
}

static void im_jpegd_irq_close(void)
{
    (void)sys_irq_disable((uint32_t)IRQ_JPEG_DEC);
    (void)sys_irq_release((uint32_t)IRQ_JPEG_DEC);
    os_thread_waiter_uninit(&s_im_jpegd.waiter);
}

static error_code_t im_jpegd_wait_for_frame_end(void)
{
    if (os_thread_waiter_wait_timeout(&s_im_jpegd.waiter,
                                   s_im_jpegd.timeout_ms) != 0) {
        IM_LOGE("im_jpegd wait frame end timeout");
        return IM_ERR_TIMEOUT;
    }

    if (s_im_jpegd.event == HAL_JPEGD_IRQ_EVENT_TIMEOUT) {
        return IM_ERR_TIMEOUT;
    }
    if (s_im_jpegd.event != HAL_JPEGD_IRQ_EVENT_FRAME_DONE) {
        return IM_ERR_IO;
    }

    return IM_OK;
}

void im_jpegd_job_struct_init(im_jpegd_job_t *job)
{
    hal_jpegd_param_t param;
    hal_jpegd_frame_t frame;

    if (job == NULL) {
        return;
    }

    hal_jpegd_struct_init(&param, &job->runtime, &frame);
    job->out_format = param.out_format;
}

static error_code_t im_jpegd_reset_after_error(const hal_jpegd_config_t *config,
                                               error_code_t original)
{
    error_code_t reset_ret;

    reset_ret = hal_jpegd_reset(config);
    if ((reset_ret != IM_OK) && (original == IM_OK)) {
        return reset_ret;
    }
    if (reset_ret != IM_OK) {
        IM_LOGE("im_jpegd reset after error failed ret=%d", (int)reset_ret);
    }
    return original;
}

error_code_t im_jpegd_init(uint32_t timeout_ms)
{
    hal_jpegd_param_t param;
    hal_jpegd_frame_t frame;
    hal_jpegd_config_t config;
    error_code_t ret;

    os_mutex_lock(&s_im_jpegd_lock);
    if (s_im_jpegd.state != IM_JPEGD_STATE_UNINITIALIZED) {
        os_mutex_unlock(&s_im_jpegd_lock);
        return IM_ERR_BUSY;
    }

    /* The HAL init takes a runtime config (it drives the block reset). Defaults
     * are enough here; each decode() carries its own job. */
    hal_jpegd_struct_init(&param, &config, &frame);
    config.timeout_ms = (timeout_ms == 0U) ? IM_JPEGD_DEFAULT_TIMEOUT_MS : timeout_ms;

    ret = im_jpegd_irq_open();
    if (ret != IM_OK) {
        os_mutex_unlock(&s_im_jpegd_lock);
        return ret;
    }

    ret = hal_jpegd_init(&config);
    if (ret != IM_OK) {
        im_jpegd_irq_close();
        os_mutex_unlock(&s_im_jpegd_lock);
        return ret;
    }

    ret = hal_jpegd_callback_register(im_jpegd_frame_done_callback);
    if (ret != IM_OK) {
        (void)hal_jpegd_deinit();
        im_jpegd_irq_close();
        os_mutex_unlock(&s_im_jpegd_lock);
        return ret;
    }

    s_im_jpegd.timeout_ms = config.timeout_ms;
    s_im_jpegd.event = HAL_JPEGD_IRQ_EVENT_NONE;
    s_im_jpegd.state = IM_JPEGD_STATE_INITIALIZED;
    os_mutex_unlock(&s_im_jpegd_lock);
    return ret;
}

error_code_t im_jpegd_decode(const im_jpegd_job_t *job, im_jpegd_frame_t *frame)
{
    hal_jpegd_config_t config;
    error_code_t ret;

    if ((job == NULL) || (frame == NULL) || (frame->jpeg_addr == NULL) ||
        (frame->jpeg_size == 0U) || (frame->dst_y_addr == NULL) ||
        (frame->dst_buf_size == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&s_im_jpegd_lock);
    if (s_im_jpegd.state == IM_JPEGD_STATE_UNINITIALIZED) {
        os_mutex_unlock(&s_im_jpegd_lock);
        return IM_ERR_NOT_READY;
    }
    if (s_im_jpegd.state == IM_JPEGD_STATE_RUNNING) {
        os_mutex_unlock(&s_im_jpegd_lock);
        return IM_ERR_BUSY;
    }

    ret = im_jpegd_parse_header(frame->jpeg_addr,
                                frame->jpeg_size,
                                &s_im_jpegd.parse_result);
    if (ret != IM_OK) {
        goto out;
    }

    s_im_jpegd.parse_result.param.out_format = job->out_format;
    config = job->runtime;
    config.re = s_im_jpegd.parse_result.config.re;

    s_im_jpegd.parse_result.frame.dst_y_addr = frame->dst_y_addr;
    s_im_jpegd.parse_result.frame.dst_uv_addr = frame->dst_uv_addr;
    s_im_jpegd.parse_result.frame.dst_buf_size = frame->dst_buf_size;

    ret = hal_jpegd_sequence_configure(&s_im_jpegd.parse_result.param,
                                       &config);
    if (ret != IM_OK) {
        goto reset_after_error;
    }
    s_im_jpegd.state = IM_JPEGD_STATE_CONFIGURED;

    s_im_jpegd.event = HAL_JPEGD_IRQ_EVENT_NONE;
    s_im_jpegd.state = IM_JPEGD_STATE_RUNNING;
    ret = hal_jpegd_start_frame(&s_im_jpegd.parse_result.frame);
    if (ret != IM_OK) {
        goto reset_after_error;
    }

    ret = im_jpegd_wait_for_frame_end();
    if (ret != IM_OK) {
        goto reset_after_error;
    }
    s_im_jpegd.state = IM_JPEGD_STATE_CONFIGURED;

    ret = hal_jpegd_get_result(&s_im_jpegd.parse_result.frame);
    if (ret != IM_OK) {
        goto reset_after_error;
    }

    frame->width = s_im_jpegd.parse_result.param.width;
    frame->height = s_im_jpegd.parse_result.param.height;
    frame->output_size = s_im_jpegd.parse_result.frame.output_size;
    goto out;

reset_after_error:
    s_im_jpegd.state = IM_JPEGD_STATE_INITIALIZED;
    ret = im_jpegd_reset_after_error(&config, ret);
out:
    os_mutex_unlock(&s_im_jpegd_lock);
    return ret;
}

error_code_t im_jpegd_deinit(void)
{
    error_code_t ret;

    os_mutex_lock(&s_im_jpegd_lock);
    if (s_im_jpegd.state == IM_JPEGD_STATE_UNINITIALIZED) {
        os_mutex_unlock(&s_im_jpegd_lock);
        return IM_OK;
    }

    (void)hal_jpegd_callback_register(NULL);
    ret = hal_jpegd_deinit();
    im_jpegd_irq_close();
    (void)memset(&s_im_jpegd, 0, sizeof(s_im_jpegd));
    os_mutex_unlock(&s_im_jpegd_lock);
    return ret;
}

error_code_t im_jpegd_set_clk_rate(uint32_t rate_hz)
{
    error_code_t ret;

    os_mutex_lock(&s_im_jpegd_lock);
    if (s_im_jpegd.state == IM_JPEGD_STATE_UNINITIALIZED) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
    if (s_im_jpegd.state == IM_JPEGD_STATE_RUNNING) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_jpegd_set_clock_rate(rate_hz);

out:
    os_mutex_unlock(&s_im_jpegd_lock);
    return ret;
}

uint32_t im_jpegd_get_clk_rate(void)
{
    uint32_t rate_hz;

    os_mutex_lock(&s_im_jpegd_lock);
    rate_hz = hal_jpegd_get_clock_rate();
    os_mutex_unlock(&s_im_jpegd_lock);

    return rate_hz;
}
