#include "im_rsa.h"

#include "im_irq.h"

#include <string.h>

static void rsa_request_context_reset(im_rsa_t *dev)
{
    dev->output = NULL;
    dev->output_size = 0U;
    dev->modulus_bits = 0U;
    dev->modulus_word_count = 0U;
}

static uint32_t rsa_timeout_for_bits(uint32_t modulus_bits)
{
    if (modulus_bits > 2048U) {
        return 8000U;
    }
    if (modulus_bits > 1024U) {
        return 2000U;
    }
    if (modulus_bits > 96U) {
        return 500U;
    }

    return 200U;
}

static uint32_t rsa_effective_timeout(uint32_t timeout_ms, uint32_t modulus_bits)
{
    if (timeout_ms != 0U) {
        return timeout_ms;
    }

    return rsa_timeout_for_bits(modulus_bits);
}

static bool rsa_bytes_are_all_zero(const uint8_t *data, size_t size)
{
    size_t index;

    for (index = 0U; index < size; index++) {
        if (data[index] != 0U) {
            return false;
        }
    }

    return true;
}

static int rsa_input_compare_modulus(const uint8_t *input,
                                     size_t input_size,
                                     const uint8_t *modulus,
                                     size_t modulus_size)
{
    size_t index;
    size_t input_offset = modulus_size - input_size;
    uint8_t input_byte;

    for (index = 0U; index < modulus_size; index++) {
        input_byte = (index < input_offset) ? 0U : input[index - input_offset];
        if (input_byte < modulus[index]) {
            return -1;
        }
        if (input_byte > modulus[index]) {
            return 1;
        }
    }

    return 0;
}

static void rsa_bytes_to_words(const uint8_t *data,
                               size_t size,
                               uint32_t *words,
                               uint32_t *word_count)
{
    size_t byte_index = 0U;
    uint32_t word_index = 0U;
    uint32_t bytes_in_word;
    uint32_t value;
    uint32_t byte_count;

    (void)memset(words, 0, HAL_RSA_MAX_WORDS * sizeof(words[0]));
    if (size == 0U) {
        *word_count = 1U;
        return;
    }

    bytes_in_word = (uint32_t)(size % sizeof(uint32_t));
    if (bytes_in_word == 0U) {
        bytes_in_word = sizeof(uint32_t);
    }

    while (byte_index < size) {
        value = 0U;
        for (byte_count = 0U; byte_count < bytes_in_word; byte_count++) {
            value = (value << 8U) | data[byte_index++];
        }
        words[word_index++] = value;
        bytes_in_word = sizeof(uint32_t);
    }

    *word_count = word_index;
}

static void rsa_words_to_bytes(const uint32_t *words, uint32_t word_count, uint8_t *data)
{
    uint32_t word_index;
    uint32_t byte_index;
    uint32_t word;

    for (word_index = 0U; word_index < word_count; word_index++) {
        word = words[word_index];
        for (byte_index = 0U; byte_index < sizeof(uint32_t); byte_index++) {
            data[(word_index * sizeof(uint32_t)) + byte_index] =
                (uint8_t)(word >> ((sizeof(uint32_t) - byte_index - 1U) * 8U));
        }
    }
}

static error_code_t rsa_request_prepare(im_rsa_t *dev,
                                        const im_rsa_modexp_request_t *request,
                                        hal_rsa_modexp_config_t *modexp)
{
    const im_rsa_key_t *key;
    size_t modulus_size;
    uint32_t message_word_count;
    uint32_t exponent_word_count;

    if ((dev == NULL) || (request == NULL) || (modexp == NULL) ||
        (request->key == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    key = request->key;
    if ((key->modulus == NULL) || (key->exponent == NULL) ||
        (request->output == NULL) ||
        ((request->input == NULL) && (request->input_size != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((key->modulus_bits < HAL_RSA_MIN_N_BITS) ||
        (key->modulus_bits > HAL_RSA_MAX_N_BITS) ||
        ((key->modulus_bits % HAL_RSA_WORD_BITS) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    modulus_size = key->modulus_bits / 8U;
    if ((key->modulus_size != modulus_size) ||
        (key->exponent_size == 0U) ||
        (key->exponent_size > modulus_size) ||
        (request->input_size > modulus_size) ||
        (request->output_size < modulus_size) ||
        rsa_bytes_are_all_zero(key->modulus, modulus_size) ||
        rsa_bytes_are_all_zero(key->exponent, key->exponent_size) ||
        ((key->modulus[modulus_size - 1U] & 1U) == 0U) ||
        (rsa_input_compare_modulus(request->input,
                                      request->input_size,
                                      key->modulus,
                                      modulus_size) >= 0)) {
        return IM_ERR_INVALID_PARAM;
    }

    rsa_bytes_to_words(request->input,
                       request->input_size,
                       dev->message_words,
                       &message_word_count);
    rsa_bytes_to_words(key->exponent,
                       key->exponent_size,
                       dev->exponent_words,
                       &exponent_word_count);
    rsa_bytes_to_words(key->modulus,
                       modulus_size,
                       dev->modulus_words,
                       &dev->modulus_word_count);

    modexp->message_words = dev->message_words;
    modexp->exponent_words = dev->exponent_words;
    modexp->modulus_words = dev->modulus_words;
    modexp->n_bits = key->modulus_bits;
    modexp->message_word_count = message_word_count;
    modexp->exponent_word_count = exponent_word_count;
    modexp->modulus_word_count = dev->modulus_word_count;

    dev->output = request->output;
    dev->output_size = request->output_size;
    dev->modulus_bits = key->modulus_bits;
    return IM_OK;
}

static void rsa_irq_entry(uint32_t irq_id, void *user_data)
{
    im_rsa_t *dev = (im_rsa_t *)user_data;

    (void)irq_id;
    if ((dev == NULL) || !dev->irq_enabled ||
        (dev->state == IM_RSA_STATE_RESET)) {
        return;
    }

    hal_rsa_irq_handler(&dev->hal_handle);
}

static error_code_t rsa_irq_open(im_rsa_t *dev)
{
    const char *irq_name;
    error_code_t ret;

    if (dev->config.irq_id != (uint32_t)IRQ_RSA) {
        return IM_ERR_INVALID_PARAM;
    }

    irq_name = (dev->config.irq_name != NULL) ?
        dev->config.irq_name : IM_RSA_DEFAULT_IRQ_NAME;
    ret = sys_irq_request(dev->config.irq_id, rsa_irq_entry, irq_name, dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;

    ret = sys_irq_enable(dev->config.irq_id);
    if (ret != IM_OK) {
        (void)sys_irq_release(dev->config.irq_id);
        dev->irq_registered = false;
        return ret;
    }
    dev->irq_enabled = true;
    return IM_OK;
}

static void rsa_irq_close(im_rsa_t *dev)
{
    if (dev->irq_enabled) {
        (void)sys_irq_disable(dev->config.irq_id);
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        (void)sys_irq_release(dev->config.irq_id);
        dev->irq_registered = false;
    }
}

static void rsa_waiter_wakeup(im_rsa_t *dev, error_code_t status)
{
    if (!dev->task_active || dev->waiter_woken) {
        return;
    }

    dev->final_status = status;
    dev->waiter_woken = true;
    os_thread_waiter_wakeup(&dev->waiter);
}

static void rsa_hal_ncfg_done_callback(hal_rsa_handle_t *handle, void *user_data)
{
    im_rsa_t *dev = (im_rsa_t *)user_data;

    if ((dev == NULL) || (handle != &dev->hal_handle) ||
        !dev->task_active || (dev->state != IM_RSA_STATE_BUSY)) {
        return;
    }

    os_thread_waiter_wakeup(&dev->ncfg_waiter);
}

static void rsa_hal_complete_callback(hal_rsa_handle_t *handle, void *user_data)
{
    im_rsa_t *dev = (im_rsa_t *)user_data;

    if ((dev == NULL) || (handle != &dev->hal_handle) ||
        !dev->task_active || (dev->state != IM_RSA_STATE_BUSY)) {
        return;
    }

    rsa_waiter_wakeup(dev, IM_OK);
}

static void rsa_hal_error_callback(hal_rsa_handle_t *handle, void *user_data)
{
    im_rsa_t *dev = (im_rsa_t *)user_data;

    if ((dev == NULL) || (handle != &dev->hal_handle) ||
        !dev->task_active || (dev->state != IM_RSA_STATE_BUSY)) {
        return;
    }

    os_thread_waiter_wakeup(&dev->ncfg_waiter);
    rsa_waiter_wakeup(dev, handle->error_code);
}

static error_code_t rsa_abort_active(im_rsa_t *dev, error_code_t status)
{
    error_code_t ret;

    dev->task_active = false;
    ret = hal_rsa_abort(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->state = IM_RSA_STATE_ERROR;
        dev->final_status = ret;
        return ret;
    }

    dev->state = IM_RSA_STATE_READY;
    dev->final_status = status;
    return status;
}

void im_rsa_config_struct_init(im_rsa_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->irq_name = IM_RSA_DEFAULT_IRQ_NAME;
}

error_code_t im_rsa_init(im_rsa_t *dev, const im_rsa_config_t *config)
{
    error_code_t ret;

    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state != IM_RSA_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    (void)memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    dev->state = IM_RSA_STATE_RESET;
    dev->final_status = IM_ERR_NOT_READY;
    os_thread_waiter_init(&dev->ncfg_waiter);
    os_thread_waiter_init(&dev->waiter);

    ret = hal_rsa_init(&dev->hal_handle, &dev->config.hal_config);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_rsa_user_data_set(&dev->hal_handle, dev);
    if (ret == IM_OK) {
        ret = hal_rsa_callback_register(&dev->hal_handle,
                                        HAL_RSA_CALLBACK_N_CFG_DONE,
                                        rsa_hal_ncfg_done_callback);
    }
    if (ret == IM_OK) {
        ret = hal_rsa_callback_register(&dev->hal_handle,
                                        HAL_RSA_CALLBACK_COMPLETE,
                                        rsa_hal_complete_callback);
    }
    if (ret == IM_OK) {
        ret = hal_rsa_callback_register(&dev->hal_handle,
                                        HAL_RSA_CALLBACK_ERROR,
                                        rsa_hal_error_callback);
    }
    if (ret != IM_OK) {
        (void)hal_rsa_deinit(&dev->hal_handle);
        return ret;
    }

    ret = rsa_irq_open(dev);
    if (ret != IM_OK) {
        (void)hal_rsa_deinit(&dev->hal_handle);
        return ret;
    }

    dev->state = IM_RSA_STATE_READY;
    dev->final_status = IM_OK;
    return IM_OK;
}

error_code_t im_rsa_modexp(im_rsa_t *dev,
                           const im_rsa_modexp_request_t *request,
                           uint32_t timeout_ms)
{
    hal_rsa_modexp_config_t modexp;
    error_code_t ret;
    error_code_t wait_status;

    if ((dev == NULL) || (request == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_RSA_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_RSA_STATE_ERROR) {
        return IM_ERR_HARDWARE;
    }
    if (dev->state != IM_RSA_STATE_READY) {
        return IM_ERR_BUSY;
    }

    rsa_request_context_reset(dev);
    ret = rsa_request_prepare(dev, request, &modexp);
    if (ret != IM_OK) {
        rsa_request_context_reset(dev);
        return ret;
    }

    timeout_ms = rsa_effective_timeout(timeout_ms, request->key->modulus_bits);
    os_thread_waiter_init(&dev->ncfg_waiter);
    os_thread_waiter_init(&dev->waiter);
    dev->state = IM_RSA_STATE_BUSY;
    dev->final_status = IM_OK;
    dev->task_active = true;
    dev->waiter_woken = false;

    ret = hal_rsa_configure_it(&dev->hal_handle, &modexp);
    if (ret != IM_OK) {
        dev->task_active = false;
        dev->state = IM_RSA_STATE_READY;
        dev->final_status = ret;
        rsa_request_context_reset(dev);
        return ret;
    }

    if (os_thread_waiter_wait_timeout(&dev->ncfg_waiter, timeout_ms) != 0) {
        goto timeout;
    }

    wait_status = dev->final_status;
    if (wait_status != IM_OK) {
        goto error;
    }

    ret = hal_rsa_operation_start(&dev->hal_handle);
    if (ret != IM_OK) {
        goto error;
    }

    if (os_thread_waiter_wait_timeout(&dev->waiter, timeout_ms) != 0) {
        goto timeout;
    }

    wait_status = dev->final_status;
    if (wait_status != IM_OK) {
        goto error;
    }

    ret = hal_rsa_result_read(&dev->hal_handle,
                              dev->result_words,
                              dev->modulus_word_count);
    if (ret != IM_OK) {
        goto error;
    }
    rsa_words_to_bytes(dev->result_words,
                       dev->modulus_word_count,
                       dev->output);

    dev->task_active = false;
    dev->state = IM_RSA_STATE_READY;
    rsa_request_context_reset(dev);
    return IM_OK;

timeout:
    dev->state = IM_RSA_STATE_TIMEOUT;
    if (dev->irq_enabled) {
        (void)sys_irq_disable(dev->config.irq_id);
        dev->irq_enabled = false;
    }
    ret = rsa_abort_active(dev, IM_ERR_TIMEOUT);
    if (dev->irq_registered && (dev->state != IM_RSA_STATE_ERROR)) {
        if (sys_irq_enable(dev->config.irq_id) == IM_OK) {
            dev->irq_enabled = true;
        } else {
            dev->state = IM_RSA_STATE_ERROR;
            dev->final_status = IM_ERR_HARDWARE;
            ret = IM_ERR_HARDWARE;
        }
    }
    rsa_request_context_reset(dev);
    return ret;

error:
    ret = rsa_abort_active(dev, (ret != IM_OK) ? ret : wait_status);
    rsa_request_context_reset(dev);
    return ret;
}

error_code_t im_rsa_deinit(im_rsa_t *dev)
{
    error_code_t ret;
    error_code_t first_ret = IM_OK;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_RSA_STATE_RESET) {
        return IM_OK;
    }

    if (dev->irq_enabled) {
        ret = sys_irq_disable(dev->config.irq_id);
        if (ret == IM_OK) {
            dev->irq_enabled = false;
        } else {
            first_ret = ret;
        }
    }

    if ((dev->state == IM_RSA_STATE_BUSY) ||
        (dev->state == IM_RSA_STATE_TIMEOUT) ||
        (dev->state == IM_RSA_STATE_ERROR)) {
        dev->task_active = false;
        ret = hal_rsa_abort(&dev->hal_handle);
        if ((ret != IM_OK) && (first_ret == IM_OK)) {
            first_ret = ret;
        }
    }

    rsa_irq_close(dev);
    ret = hal_rsa_deinit(&dev->hal_handle);
    if ((ret != IM_OK) && (first_ret == IM_OK)) {
        first_ret = ret;
    }

    rsa_request_context_reset(dev);
    dev->task_active = false;
    dev->waiter_woken = false;
    dev->state = IM_RSA_STATE_RESET;
    dev->final_status = first_ret;
    return first_ret;
}
