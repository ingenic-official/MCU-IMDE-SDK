#include "hal_rsa.h"

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_rsa.h"

#define RSA_POLL_INTERVAL_US  100U
#define RSA_ABORT_TIMEOUT_MS  100U

typedef struct {
    uint32_t n_words;
    uint32_t message_zero_words;
    uint32_t exponent_zero_words;
} rsa_modexp_info_t;

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_RSA_ENABLE_DEBUG_HELPERS)
static const char *rsa_name_get_by_instance(const rsa_regs_t *instance)
{
    if (instance == RSA) {
        return "RSA";
    }

    return "ERR";
}

static void rsa_dump_reg(const char *rsa_name,
                         uint32_t offset,
                         const char *reg_name,
                         uint32_t value)
{
    IM_LOGI("%s[0x%03lx] %-8s = 0x%08lx",
            rsa_name,
            (unsigned long)offset,
            reg_name,
            (unsigned long)value);
}

static void rsa_dump_skipped_reg(const char *rsa_name,
                                 uint32_t offset,
                                 const char *reg_name)
{
    IM_LOGI("%s[0x%03lx] %-8s = skipped",
            rsa_name,
            (unsigned long)offset,
            reg_name);
}
#endif

static uint32_t rsa_status_to_clear_mask(uint32_t status_mask)
{
    uint32_t clear_mask = 0U;

    if ((status_mask & RSA_RSAINFO_RD_UFW_FLAG_MASK) != 0U) {
        clear_mask |= RSA_RSACLR_RD_UFW_CLR_MASK;
    }
    if ((status_mask & RSA_RSAINFO_WR_OFW_FLAG_MASK) != 0U) {
        clear_mask |= RSA_RSACLR_WR_OFW_CLR_MASK;
    }
    if ((status_mask & RSA_RSAINFO_N_EVEN_FLAG_MASK) != 0U) {
        clear_mask |= RSA_RSACLR_N_EVEN_CLR_MASK;
    }
    if ((status_mask & RSA_RSAINFO_N_CFG_DONE_MASK) != 0U) {
        clear_mask |= RSA_RSACLR_N_CFG_CLR_MASK;
    }
    if ((status_mask & RSA_RSAINFO_INT_DONE_MASK) != 0U) {
        clear_mask |= RSA_RSACLR_INT_CLR_MASK;
    }

    return clear_mask;
}

static void rsa_irq_report_error(hal_rsa_handle_t *handle,
                                 uint32_t clear_mask,
                                 error_code_t error_code)
{
    ll_rsa_clear_status(handle->instance, clear_mask);
    ll_rsa_disable_interrupts(handle->instance, RSA_RSAEN_ALL_MASK);
    handle->error_code = error_code;
    handle->state = HAL_RSA_STATE_ERROR;

    if (handle->error_callback != NULL) {
        handle->error_callback(handle, handle->user_data);
    }
}

static bool rsa_poll_timeout_begin(uint32_t timeout_ms, uint64_t *start_us)
{
    if (timeout_ms == 0U) {
        *start_us = 0U;
        return true;
    }

    if (!sys_time_is_initialized()) {
        return false;
    }

    *start_us = sys_time_get_us();
    return true;
}

static bool rsa_poll_timeout_elapsed(uint64_t start_us, uint32_t timeout_ms)
{
    if (timeout_ms == 0U) {
        return true;
    }

    return (sys_time_get_us() - start_us) >= ((uint64_t)timeout_ms * 1000ULL);
}

static error_code_t rsa_reset_controller(rsa_regs_t *instance, uint32_t timeout_ms)
{
    uint64_t start_us;
    bool is_timer_ready;

    IM_HAL_INTERNAL_CHECK_RETURN(instance != NULL, IM_ERR_INVALID_PARAM);

    is_timer_ready = rsa_poll_timeout_begin(timeout_ms, &start_us);
    IM_HAL_STATE_CHECK_RETURN(is_timer_ready, IM_ERR_NOT_READY);

    ll_rsa_trigger_software_reset(instance);
    do {
        if (ll_rsa_is_reset_done(instance)) {
            ll_rsa_clear_status(instance, RSA_RSACLR_ALL_STATUS_MASK);
            return IM_OK;
        }
        sys_time_delay_us(RSA_POLL_INTERVAL_US);
    } while (!rsa_poll_timeout_elapsed(start_us, timeout_ms));

    return IM_ERR_TIMEOUT;
}

static error_code_t rsa_handle_check_active(const hal_rsa_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(handle->in_use, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(handle->instance != NULL, IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static bool rsa_words_are_all_zero(const uint32_t *words, uint32_t word_count)
{
    uint32_t index;

    for (index = 0U; index < word_count; index++) {
        if (words[index] != 0U) {
            return false;
        }
    }

    return true;
}

static error_code_t rsa_check_modexp_config(const hal_rsa_modexp_config_t *modexp)
{
    uint32_t n_words;

    IM_HAL_PARAM_CHECK_RETURN(modexp != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((modexp->message_words != NULL) &&
                              (modexp->exponent_words != NULL) &&
                              (modexp->modulus_words != NULL),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((modexp->n_bits >= HAL_RSA_MIN_N_BITS) &&
                              (modexp->n_bits <= HAL_RSA_MAX_N_BITS) &&
                              ((modexp->n_bits % HAL_RSA_WORD_BITS) == 0U),
                              IM_ERR_INVALID_PARAM);

    n_words = modexp->n_bits / HAL_RSA_WORD_BITS;

    IM_HAL_PARAM_CHECK_RETURN((modexp->message_word_count != 0U) &&
                              (modexp->message_word_count <= HAL_RSA_MAX_WORDS),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((modexp->exponent_word_count != 0U) &&
                              (modexp->exponent_word_count <= HAL_RSA_MAX_WORDS),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(modexp->modulus_word_count == n_words,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(!rsa_words_are_all_zero(modexp->exponent_words,
                                                      modexp->exponent_word_count),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((modexp->modulus_words[n_words - 1U] & 1U) != 0U,
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static void rsa_fill_modexp_info(const hal_rsa_modexp_config_t *modexp,
                                 rsa_modexp_info_t *info_out)
{
    info_out->n_words = modexp->n_bits / HAL_RSA_WORD_BITS;
    info_out->message_zero_words = HAL_RSA_MAX_WORDS - modexp->message_word_count;
    info_out->exponent_zero_words = HAL_RSA_MAX_WORDS - modexp->exponent_word_count;
}

static void rsa_write_padded_words(rsa_regs_t *instance,
                                   const uint32_t *words,
                                   uint32_t zero_word_count,
                                   void (*write_word)(rsa_regs_t *instance,
                                                      uint32_t word))
{
    uint32_t index;

    for (index = 0U; index < zero_word_count; index++) {
        write_word(instance, 0U);
    }
    for (index = zero_word_count; index < HAL_RSA_MAX_WORDS; index++) {
        write_word(instance, words[index - zero_word_count]);
    }
}

static void rsa_write_input_words(hal_rsa_handle_t *handle,
                                  const hal_rsa_modexp_config_t *modexp,
                                  const rsa_modexp_info_t *info)
{
    uint32_t index;

    rsa_write_padded_words(handle->instance,
                           modexp->message_words,
                           info->message_zero_words,
                           ll_rsa_write_message_word);
    rsa_write_padded_words(handle->instance,
                           modexp->exponent_words,
                           info->exponent_zero_words,
                           ll_rsa_write_exponent_word);
    for (index = 0U; index < info->n_words; index++) {
        ll_rsa_write_modulus_word(handle->instance, modexp->modulus_words[index]);
    }
}

static void rsa_read_result_words(hal_rsa_handle_t *handle,
                                  uint32_t *output_words)
{
    uint32_t index;
    uint32_t p_words = ll_rsa_get_p_length(handle->instance);

    /* P_LENGTH is the number of valid result words. Reading beyond it raises
     * PRD_OFW, so clamp to the configured modulus width and zero-fill the
     * high-order words that the controller did not produce. */
    if (p_words > handle->n_words) {
        p_words = handle->n_words;
    }
    for (index = 0U; index < (handle->n_words - p_words); index++) {
        output_words[index] = 0U;
    }
    for (index = 0U; index < p_words; index++) {
        output_words[handle->n_words - index - 1U] =
            ll_rsa_read_result_word(handle->instance);
    }
}

static error_code_t rsa_start_n_config(hal_rsa_handle_t *handle,
                                       const hal_rsa_modexp_config_t *modexp,
                                       const rsa_modexp_info_t *info)
{
    handle->n_words = info->n_words;

    ll_rsa_clear_control(handle->instance);
    ll_rsa_disable_interrupts(handle->instance, RSA_RSAEN_ALL_MASK);
    ll_rsa_clear_status(handle->instance, RSA_RSACLR_ALL_STATUS_MASK);
    ll_rsa_enable_interrupts(handle->instance, RSA_RSAEN_N_CFG_EN_MASK | RSA_RSAEN_ERROR_MASK);
    ll_rsa_set_modulus_word_count(handle->instance, info->n_words);
    rsa_write_input_words(handle, modexp, info);

    return IM_OK;
}

error_code_t hal_rsa_init(hal_rsa_handle_t *handle,
                          const hal_rsa_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->instance != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_rsa_is_supported_instance(config->instance),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(!handle->in_use, IM_ERR_BUSY);

    handle->clock_enabled = false;
    if (hal_cpm_clk_enable(HAL_CPM_ID_GATE_RSA) != IM_OK) {
        return IM_ERR_HARDWARE;
    }
    handle->clock_enabled = true;

    ll_rsa_disable_interrupts(config->instance, RSA_RSAEN_ALL_MASK);
    ll_rsa_clear_status(config->instance, RSA_RSACLR_ALL_STATUS_MASK);

    handle->instance = config->instance;
    handle->n_words = 0U;
    handle->error_code = IM_OK;
    handle->in_use = true;
    handle->state = HAL_RSA_STATE_READY;
    handle->phase = HAL_RSA_PHASE_IDLE;
    handle->n_cfg_done_callback = NULL;
    handle->complete_callback = NULL;
    handle->error_callback = NULL;
    handle->user_data = NULL;

    return IM_OK;
}

error_code_t hal_rsa_callback_register(hal_rsa_handle_t *handle,
                                       hal_rsa_callback_type_t callback_id,
                                       hal_rsa_callback_t callback)
{
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(callback_id < HAL_RSA_CALLBACK_COUNT,
                              IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_RSA_CALLBACK_N_CFG_DONE:
        handle->n_cfg_done_callback = callback;
        break;

    case HAL_RSA_CALLBACK_COMPLETE:
        handle->complete_callback = callback;
        break;

    case HAL_RSA_CALLBACK_ERROR:
        handle->error_callback = callback;
        break;

    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_rsa_user_data_set(hal_rsa_handle_t *handle, void *user_data)
{
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }

    handle->user_data = user_data;
    return IM_OK;
}

error_code_t hal_rsa_configure_it(hal_rsa_handle_t *handle,
                                  const hal_rsa_modexp_config_t *modexp)
{
    rsa_modexp_info_t info;
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }
    ret = rsa_check_modexp_config(modexp);
    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_STATE_CHECK_RETURN(handle->state == HAL_RSA_STATE_READY, IM_ERR_NOT_READY);

    rsa_fill_modexp_info(modexp, &info);
    handle->state = HAL_RSA_STATE_BUSY;
    handle->phase = HAL_RSA_PHASE_N_CONFIG;
    handle->error_code = IM_OK;

    ret = rsa_start_n_config(handle, modexp, &info);
    if (ret != IM_OK) {
        handle->n_words = 0U;
        handle->state = HAL_RSA_STATE_READY;
        handle->phase = HAL_RSA_PHASE_IDLE;
        handle->error_code = ret;
    }

    return ret;
}

error_code_t hal_rsa_operation_start(hal_rsa_handle_t *handle)
{
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_STATE_CHECK_RETURN(handle->state == HAL_RSA_STATE_BUSY, IM_ERR_NOT_READY);
    IM_HAL_STATE_CHECK_RETURN(handle->phase == HAL_RSA_PHASE_N_CONFIG, IM_ERR_NOT_READY);

    /* Run in middleware task context after N_CFG_DONE. Switch local IRQ
     * sources before enabling RSA.EN; the IRQ handler handles any stale
     * N_CFG_DONE indication during the operation phase. */
    handle->phase = HAL_RSA_PHASE_OPERATION;
    ll_rsa_disable_interrupts(handle->instance, RSA_RSAEN_N_CFG_EN_MASK);
    ll_rsa_enable_interrupts(handle->instance, RSA_RSAEN_INT_EN_MASK | RSA_RSAEN_ERROR_MASK);
    ll_rsa_start_operation(handle->instance);
    handle->error_code = IM_OK;

    return IM_OK;
}

error_code_t hal_rsa_result_read(hal_rsa_handle_t *handle,
                                 uint32_t *output_words,
                                 uint32_t output_word_count)
{
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(output_words != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(output_word_count >= handle->n_words, IM_ERR_INVALID_PARAM);
    IM_HAL_STATE_CHECK_RETURN(handle->state == HAL_RSA_STATE_BUSY, IM_ERR_NOT_READY);
    IM_HAL_STATE_CHECK_RETURN(handle->phase == HAL_RSA_PHASE_DONE, IM_ERR_NOT_READY);

    rsa_read_result_words(handle, output_words);
    handle->n_words = 0U;
    handle->phase = HAL_RSA_PHASE_IDLE;
    handle->state = HAL_RSA_STATE_READY;
    handle->error_code = IM_OK;

    return IM_OK;
}

void hal_rsa_irq_handler(hal_rsa_handle_t *handle)
{
    uint32_t status;
    uint32_t clear_mask;

    if (rsa_handle_check_active(handle) != IM_OK) {
        return;
    }
    if (handle->state != HAL_RSA_STATE_BUSY) {
        return;
    }

    status = ll_rsa_get_status(handle->instance);
    if ((status & RSA_RSAINFO_WARNING_MASK) != 0U) {
        ll_rsa_clear_status(handle->instance, RSA_RSACLR_PRD_OFW_CLR_MASK);
        status &= ~RSA_RSAINFO_WARNING_MASK;
    }
    if (status == 0U) {
        return;
    }

    clear_mask = rsa_status_to_clear_mask(status);
    if ((status & RSA_RSAINFO_ERROR_MASK) != 0U) {
        rsa_irq_report_error(handle, clear_mask, IM_ERR_HARDWARE);
        return;
    }

    switch (handle->phase) {
    case HAL_RSA_PHASE_N_CONFIG:
        if ((status & RSA_RSAINFO_N_CFG_DONE_MASK) == 0U) {
            rsa_irq_report_error(handle, clear_mask, IM_ERR_IO);
            return;
        }
        ll_rsa_clear_status(handle->instance, RSA_RSACLR_N_CFG_CLR_MASK);
        handle->error_code = IM_OK;
        if (handle->n_cfg_done_callback != NULL) {
            handle->n_cfg_done_callback(handle, handle->user_data);
        }
        break;

    case HAL_RSA_PHASE_OPERATION:
        /* The controller can retain/reassert N_CFG_DONE after the task has
         * switched to INT_DONE. It is not a calculation failure and must not
         * wake the synchronous caller with IM_ERR_IO. */
        if (((status & RSA_RSAINFO_N_CFG_DONE_MASK) != 0U) &&
            ((status & RSA_RSAINFO_INT_DONE_MASK) == 0U)) {
            ll_rsa_clear_status(handle->instance, RSA_RSACLR_N_CFG_CLR_MASK);
            return;
        }
        if ((status & RSA_RSAINFO_INT_DONE_MASK) == 0U) {
            rsa_irq_report_error(handle, clear_mask, IM_ERR_IO);
            return;
        }
        ll_rsa_clear_status(handle->instance, RSA_RSACLR_INT_CLR_MASK);
        handle->phase = HAL_RSA_PHASE_DONE;
        handle->error_code = IM_OK;
        if (handle->complete_callback != NULL) {
            handle->complete_callback(handle, handle->user_data);
        }
        break;

    case HAL_RSA_PHASE_IDLE:
    case HAL_RSA_PHASE_DONE:
    default:
        rsa_irq_report_error(handle, clear_mask, IM_ERR_NOT_READY);
        break;
    }
}

error_code_t hal_rsa_abort(hal_rsa_handle_t *handle)
{
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }

    ll_rsa_disable_interrupts(handle->instance, RSA_RSAEN_ALL_MASK);
    ret = rsa_reset_controller(handle->instance, RSA_ABORT_TIMEOUT_MS);
    if (ret != IM_OK) {
        handle->state = HAL_RSA_STATE_ERROR;
        handle->error_code = ret;
        return ret;
    }

    ll_rsa_clear_status(handle->instance, RSA_RSACLR_ALL_STATUS_MASK);
    handle->n_words = 0U;
    handle->phase = HAL_RSA_PHASE_IDLE;
    handle->state = HAL_RSA_STATE_READY;
    handle->error_code = IM_OK;

    return IM_OK;
}

error_code_t hal_rsa_regs_dump(const hal_rsa_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_RSA_ENABLE_DEBUG_HELPERS)
    const char *name;
    error_code_t ret;

    ret = rsa_handle_check_active(handle);
    if (ret != IM_OK) {
        return ret;
    }

    name = rsa_name_get_by_instance(handle->instance);
    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08lx", name, (unsigned long)(uintptr_t)handle->instance);
    rsa_dump_reg(name, 0x000U, "RSAC", handle->instance->rsac);
    rsa_dump_skipped_reg(name, 0x004U, "RSAE");
    rsa_dump_skipped_reg(name, 0x008U, "RSAN");
    rsa_dump_skipped_reg(name, 0x00CU, "RSAM");
    rsa_dump_skipped_reg(name, 0x010U, "RSAP");
    rsa_dump_skipped_reg(name, 0x014U, "RSACLR");
    rsa_dump_reg(name, 0x018U, "RSAINFO", handle->instance->rsainfo);
    rsa_dump_reg(name, 0x01CU, "RSAEN", handle->instance->rsaen);
    rsa_dump_reg(name, 0x020U, "RSADBG0", handle->instance->rsadbg0);
    rsa_dump_reg(name, 0x024U, "RSADBG1", handle->instance->rsadbg1);
    rsa_dump_reg(name, 0x028U, "RSARSTN", handle->instance->rsarstn);
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_rsa_deinit(hal_rsa_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    if (!handle->in_use) {
        return IM_OK;
    }

    ll_rsa_disable_interrupts(handle->instance, RSA_RSAEN_ALL_MASK);
    if ((handle->state == HAL_RSA_STATE_BUSY) ||
        (handle->state == HAL_RSA_STATE_ERROR)) {
        ret = rsa_reset_controller(handle->instance, RSA_ABORT_TIMEOUT_MS);
        if (ret != IM_OK) {
            handle->state = HAL_RSA_STATE_ERROR;
            handle->error_code = ret;
            return ret;
        }
    }
    ll_rsa_clear_status(handle->instance, RSA_RSACLR_ALL_STATUS_MASK);

    if (handle->clock_enabled) {
        (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_RSA);
    }
    handle->instance = NULL;
    handle->n_words = 0U;
    handle->error_code = IM_OK;
    handle->in_use = false;
    handle->state = HAL_RSA_STATE_RESET;
    handle->phase = HAL_RSA_PHASE_IDLE;
    handle->n_cfg_done_callback = NULL;
    handle->complete_callback = NULL;
    handle->error_callback = NULL;
    handle->user_data = NULL;
    handle->clock_enabled = false;

    return IM_OK;
}
