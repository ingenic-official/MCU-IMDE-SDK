/**
 * @file im_wdt.c
 * @brief Singleton WDT control middleware implementation.
 */
#include "im_wdt.h"

#include <string.h>

#include "hal_cpm.h"
#include "hal_wdt.h"
#include "im_check.h"
#include "im_irq.h"
#include "im_log.h"
#include "os/mutex.h"
#include "os/os.h"

#define IM_WDT_DEFAULT_IRQ_NAME    "im_wdt"

typedef struct {
    hal_wdt_handle_t hal_handle;
    im_wdt_config_t active_config;
    mutex_t lock;
    bool lock_initialized;
    bool service_initialized;
    bool irq_registered;
    bool irq_enabled;
    bool restart_pending;
} im_wdt_context_t;

static im_wdt_context_t s_wdt;

static bool im_wdt_instance_is_valid(im_wdt_instance_t instance)
{
    return (instance == IM_WDT_INSTANCE_HP) ||
           (instance == IM_WDT_INSTANCE_LP);
}

static bool im_wdt_reset_mode_is_valid(im_wdt_reset_mode_t reset_mode)
{
    return (reset_mode == IM_WDT_RESET_DIRECT) ||
           (reset_mode == IM_WDT_RESET_IRQ);
}

static error_code_t im_wdt_lock_init_once(void)
{
    os_enter_critical();
    if (!s_wdt.lock_initialized) {
        os_mutex_init(&s_wdt.lock);
        s_wdt.lock_initialized = true;
    }
    os_exit_critical();

    return IM_OK;
}

static error_code_t im_wdt_config_validate(const im_wdt_config_t *config)
{
    IM_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(im_wdt_instance_is_valid(config->instance),
                          IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(im_wdt_reset_mode_is_valid(config->reset_mode),
                          IM_ERR_INVALID_PARAM);

    if (config->reset_mode != IM_WDT_RESET_IRQ) {
        return IM_OK;
    }

    IM_PARAM_CHECK_RETURN(config->instance == IM_WDT_INSTANCE_HP,
                          IM_ERR_UNSUPPORTED);

    IM_PARAM_CHECK_RETURN(
        (config->irq_id > (uint32_t)IRQ_PLIC_START) &&
        (config->irq_id < (uint32_t)IRQ_NUMS),
        IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static wdt_regs_t *im_wdt_instance_get(im_wdt_instance_t instance)
{
    return (instance == IM_WDT_INSTANCE_HP) ? HP_WDT : LP_WDT;
}

static error_code_t im_wdt_clock_get(uint32_t *clock_hz_out)
{
#if defined(CONFIG_CPM_ENABLE_STUB)
    *clock_hz_out = HAL_WDT_DEFAULT_CLOCK_HZ;
    return IM_OK;
#else
    error_code_t status;

    status = hal_cpm_clk_enable(HAL_CPM_ID_GATE_WDT);
    if (status != IM_OK) {
        return status;
    }

    return hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_RTCLK, clock_hz_out);
#endif
}

static void im_wdt_hal_config_build(const im_wdt_config_t *config,
                                    uint32_t clock_hz,
                                    hal_wdt_config_t *hal_config)
{
    hal_config->timeout_ms = config->timeout_ms;
    hal_config->clock_hz = clock_hz;
    hal_config->prescaler = (uint8_t)config->prescaler;
    hal_config->auto_prescaler = config->auto_prescaler;
    hal_config->reset_mode = (config->reset_mode == IM_WDT_RESET_IRQ) ?
        (uint8_t)HAL_WDT_RESET_IRQ : (uint8_t)HAL_WDT_RESET_DIRECT;
}

static void im_wdt_timeout_bridge(hal_wdt_handle_t *hwdt,
                                  uint32_t event_mask)
{
    im_wdt_timeout_callback_t callback;
    void *user_data;

    (void)hwdt;
    (void)event_mask;

    callback = s_wdt.active_config.timeout_callback;
    user_data = s_wdt.active_config.user_data;
    if (callback != NULL) {
        callback(user_data);
    }
}

static void im_wdt_irq_entry(uint32_t irq_id, void *user_data)
{
    im_wdt_context_t *context = (im_wdt_context_t *)user_data;

    (void)irq_id;
    if ((context == NULL) || !context->service_initialized ||
        !context->irq_enabled) {
        return;
    }

    hal_wdt_irq_handler(&context->hal_handle);
}

static error_code_t im_wdt_irq_close_locked(void)
{
    error_code_t status = IM_OK;
    error_code_t current_status;

    if (s_wdt.irq_enabled) {
        current_status = sys_irq_disable(s_wdt.active_config.irq_id);
        if (current_status != IM_OK) {
            return current_status;
        }
        s_wdt.irq_enabled = false;
    }

    if (s_wdt.irq_registered) {
        current_status = sys_irq_release(s_wdt.active_config.irq_id);
        if (current_status != IM_OK) {
            return current_status;
        }
        s_wdt.irq_registered = false;
    }

    return status;
}

static error_code_t im_wdt_irq_open_locked(void)
{
    const char *irq_name;
    error_code_t status;
    error_code_t rollback_status;

    irq_name = (s_wdt.active_config.irq_name != NULL) ?
        s_wdt.active_config.irq_name : IM_WDT_DEFAULT_IRQ_NAME;
    status = sys_irq_request(s_wdt.active_config.irq_id,
                            im_wdt_irq_entry,
                            irq_name,
                            &s_wdt);
    if (status != IM_OK) {
        return status;
    }
    s_wdt.irq_registered = true;

    status = sys_irq_enable(s_wdt.active_config.irq_id);
    if (status != IM_OK) {
        rollback_status = im_wdt_irq_close_locked();
        if (rollback_status != IM_OK) {
            IM_LOGE("WDT IRQ rollback failed irq_id=%u enable_status=%d "
                    "release_status=%d",
                    (unsigned int)s_wdt.active_config.irq_id,
                    (int)status,
                    (int)rollback_status);
        }
        return status;
    }
    s_wdt.irq_enabled = true;
    return IM_OK;
}

static error_code_t im_wdt_stop_locked(void)
{
    error_code_t status;

    status = hal_wdt_stop(&s_wdt.hal_handle);
    if (status != IM_OK) {
        return status;
    }

    return im_wdt_irq_close_locked();
}

static void im_wdt_init_rollback_locked(void)
{
    (void)hal_wdt_stop(&s_wdt.hal_handle);
    (void)im_wdt_irq_close_locked();
    (void)memset(&s_wdt.active_config, 0, sizeof(s_wdt.active_config));
    s_wdt.service_initialized = false;
    s_wdt.restart_pending = false;
}

static void im_wdt_restart_config_build(uint32_t clock_hz,
                                        hal_wdt_config_t *hal_config)
{
    hal_config->timeout_ms = HAL_WDT_TIMEOUT_MS_MIN;
    hal_config->clock_hz = clock_hz;
    hal_config->prescaler = (uint8_t)HAL_WDT_PRESCALER_1;
    hal_config->auto_prescaler = true;
    hal_config->reset_mode = (uint8_t)HAL_WDT_RESET_DIRECT;
}

error_code_t im_wdt_config_default(im_wdt_config_t *config)
{
    hal_wdt_config_t hal_config;

    IM_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    (void)hal_wdt_config_default(&hal_config);
    config->instance = IM_WDT_INSTANCE_HP;
    config->timeout_ms = hal_config.timeout_ms;
    config->prescaler = (im_wdt_prescaler_t)hal_config.prescaler;
    config->auto_prescaler = hal_config.auto_prescaler;
    config->reset_mode = IM_WDT_RESET_DIRECT;
    config->irq_id = 0U;
    config->irq_name = NULL;
    config->timeout_callback = NULL;
    config->user_data = NULL;

    return IM_OK;
}

error_code_t im_wdt_init(const im_wdt_config_t *config)
{
    hal_wdt_config_t hal_config;
    hal_wdt_state_t state;
    uint32_t clock_hz;
    error_code_t status;

    status = im_wdt_lock_init_once();
    if (status != IM_OK) {
        return status;
    }

    os_mutex_lock(&s_wdt.lock);
    if (s_wdt.restart_pending) {
        status = IM_ERR_BUSY;
        goto exit;
    }

    if (s_wdt.service_initialized) {
        status = hal_wdt_state_get(&s_wdt.hal_handle, &state);
        if (status != IM_OK) {
            goto exit;
        }
        if (state == HAL_WDT_STATE_BUSY) {
            status = IM_ERR_BUSY;
            goto exit;
        }
    }

    status = im_wdt_config_validate(config);
    if (status != IM_OK) {
        goto exit;
    }

    status = im_wdt_clock_get(&clock_hz);
    if (status != IM_OK) {
        goto exit;
    }

    status = im_wdt_irq_close_locked();
    if (status != IM_OK) {
        goto exit;
    }
    s_wdt.service_initialized = false;
    status = hal_wdt_handle_init(&s_wdt.hal_handle,
                                 im_wdt_instance_get(config->instance));
    if (status != IM_OK) {
        goto rollback;
    }

    status = hal_wdt_init(&s_wdt.hal_handle);
    if (status != IM_OK) {
        goto rollback;
    }

    im_wdt_hal_config_build(config, clock_hz, &hal_config);
    status = hal_wdt_config(&s_wdt.hal_handle, &hal_config);
    if (status != IM_OK) {
        goto rollback;
    }

    if (config->reset_mode == IM_WDT_RESET_IRQ) {
        status = hal_wdt_callback_register(&s_wdt.hal_handle,
                                           im_wdt_timeout_bridge,
                                           &s_wdt);
        if (status != IM_OK) {
            goto rollback;
        }
    }

    /* Publish the callback pair atomically with respect to the WDT IRQ. */
    os_enter_critical();
    s_wdt.active_config = *config;
    s_wdt.service_initialized = true;
    os_exit_critical();

    status = IM_OK;
    goto exit;

rollback:
    im_wdt_init_rollback_locked();
exit:
    os_mutex_unlock(&s_wdt.lock);
    return status;
}

error_code_t im_wdt_start(void)
{
    hal_wdt_state_t state;
    error_code_t status;

    status = im_wdt_lock_init_once();
    if (status != IM_OK) {
        return status;
    }

    os_mutex_lock(&s_wdt.lock);
    if (!s_wdt.service_initialized) {
        status = IM_ERR_NOT_READY;
        goto exit;
    }
    if (s_wdt.restart_pending) {
        status = IM_ERR_BUSY;
        goto exit;
    }

    status = hal_wdt_state_get(&s_wdt.hal_handle, &state);
    if (status != IM_OK) {
        goto exit;
    }
    if (state == HAL_WDT_STATE_BUSY) {
        status = IM_ERR_BUSY;
        goto exit;
    }

    if (s_wdt.active_config.reset_mode == IM_WDT_RESET_IRQ) {
        status = im_wdt_irq_open_locked();
        if (status != IM_OK) {
            goto exit;
        }

        status = hal_wdt_start_it(&s_wdt.hal_handle);
        if (status != IM_OK) {
            (void)im_wdt_irq_close_locked();
        }
    } else {
        status = hal_wdt_start(&s_wdt.hal_handle);
    }

exit:
    os_mutex_unlock(&s_wdt.lock);
    return status;
}

error_code_t im_wdt_feed(void)
{
    error_code_t status;

    status = im_wdt_lock_init_once();
    if (status != IM_OK) {
        return status;
    }

    os_mutex_lock(&s_wdt.lock);
    if (!s_wdt.service_initialized) {
        status = IM_ERR_NOT_READY;
    } else if (s_wdt.restart_pending) {
        status = IM_ERR_BUSY;
    } else {
        status = hal_wdt_feed(&s_wdt.hal_handle);
    }
    os_mutex_unlock(&s_wdt.lock);

    return status;
}

error_code_t im_wdt_stop(void)
{
    error_code_t status;

    status = im_wdt_lock_init_once();
    if (status != IM_OK) {
        return status;
    }

    os_mutex_lock(&s_wdt.lock);
    if (!s_wdt.service_initialized) {
        status = IM_ERR_NOT_READY;
    } else if (s_wdt.restart_pending) {
        status = IM_ERR_BUSY;
    } else {
        status = im_wdt_stop_locked();
    }
    os_mutex_unlock(&s_wdt.lock);

    return status;
}

error_code_t im_wdt_restart(void)
{
    hal_wdt_config_t hal_config;
    uint32_t clock_hz;
    error_code_t status;

    status = im_wdt_lock_init_once();
    if (status != IM_OK) {
        return status;
    }

    os_mutex_lock(&s_wdt.lock);
    if (!s_wdt.service_initialized) {
        status = IM_ERR_NOT_READY;
        goto exit;
    }
    if (s_wdt.restart_pending) {
        status = IM_ERR_BUSY;
        goto exit;
    }

    status = im_wdt_stop_locked();
    if (status != IM_OK) {
        goto exit;
    }

    status = im_wdt_clock_get(&clock_hz);
    if (status != IM_OK) {
        goto exit;
    }

    status = hal_wdt_init(&s_wdt.hal_handle);
    if (status != IM_OK) {
        goto exit;
    }

    im_wdt_restart_config_build(clock_hz, &hal_config);
    status = hal_wdt_config(&s_wdt.hal_handle, &hal_config);
    if (status != IM_OK) {
        goto exit;
    }

    status = hal_wdt_start(&s_wdt.hal_handle);
    if (status == IM_OK) {
        s_wdt.restart_pending = true;
    }

exit:
    os_mutex_unlock(&s_wdt.lock);
    return status;
}
