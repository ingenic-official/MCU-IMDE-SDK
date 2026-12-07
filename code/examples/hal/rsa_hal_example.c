/**
 * @file rsa_hal_example.c
 * @brief RSA HAL example: 96-bit modular exponentiation with IRQ phases.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define RSA_EXAMPLE_ENABLE_96_VECTORS
#include "rsa_example_vectors.h"

#include "hal_rsa.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

#define RSA_HAL_IRQ            IRQ_RSA
#define RSA_HAL_IRQ_NAME       "rsa_hal_example"
#define RSA_HAL_TIMEOUT_MS     (1000U)
#define RSA_HAL_N_WORDS        RSA_EXAMPLE_96_WORDS
#define RSA_HAL_N_BITS         RSA_EXAMPLE_96_BITS

static hal_rsa_handle_t s_rsa_hal;
static volatile bool s_rsa_hal_n_cfg_done;
static volatile bool s_rsa_hal_complete;
static volatile bool s_rsa_hal_error;
static volatile error_code_t s_rsa_hal_error_status;

static void rsa_hal_irq_entry(uint32_t irq_id, void *user_data)
{
    (void)irq_id;

    hal_rsa_irq_handler((hal_rsa_handle_t *)user_data);
}

static void rsa_hal_n_cfg_callback(hal_rsa_handle_t *handle, void *user_data)
{
    (void)handle;
    (void)user_data;

    s_rsa_hal_n_cfg_done = true;
}

static void rsa_hal_complete_callback(hal_rsa_handle_t *handle, void *user_data)
{
    (void)handle;
    (void)user_data;

    s_rsa_hal_complete = true;
}

static void rsa_hal_error_callback(hal_rsa_handle_t *handle, void *user_data)
{
    (void)user_data;

    s_rsa_hal_error_status = handle->error_code;
    s_rsa_hal_error = true;
}

static error_code_t rsa_hal_wait_event(volatile bool *event_flag)
{
    uint64_t deadline_us;

    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }
    deadline_us =
        sys_time_get_us() + ((uint64_t)RSA_HAL_TIMEOUT_MS * 1000U);

    while (!*event_flag) {
        if (s_rsa_hal_error) {
            return s_rsa_hal_error_status;
        }
        if (sys_time_get_us() >= deadline_us) {
            return IM_ERR_TIMEOUT;
        }
    }
    return IM_OK;
}

static error_code_t rsa_hal_modexp(const uint32_t *message_words,
                                   const uint32_t *exponent_words,
                                   uint32_t *output_words)
{
    const hal_rsa_modexp_config_t modexp = {
        .message_words = message_words,
        .exponent_words = exponent_words,
        .modulus_words = s_rsa_example_96_n,
        .n_bits = RSA_HAL_N_BITS,
        .message_word_count = RSA_HAL_N_WORDS,
        .exponent_word_count = RSA_HAL_N_WORDS,
        .modulus_word_count = RSA_HAL_N_WORDS,
    };
    error_code_t ret;

    s_rsa_hal_n_cfg_done = false;
    s_rsa_hal_complete = false;
    s_rsa_hal_error = false;
    s_rsa_hal_error_status = IM_ERR_NOT_READY;

    ret = hal_rsa_configure_it(&s_rsa_hal, &modexp);
    if (ret != IM_OK) {
        return ret;
    }
    ret = rsa_hal_wait_event(&s_rsa_hal_n_cfg_done);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_rsa_operation_start(&s_rsa_hal);
    if (ret != IM_OK) {
        return ret;
    }
    ret = rsa_hal_wait_event(&s_rsa_hal_complete);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_rsa_result_read(&s_rsa_hal,
                               output_words,
                               RSA_HAL_N_WORDS);
}

error_code_t rsa_hal_example_run(void)
{
    uint32_t encrypt_output[RSA_HAL_N_WORDS];
    uint32_t decrypt_output[RSA_HAL_N_WORDS];
    bool initialized = false;
    bool irq_requested = false;
    bool irq_enabled = false;
    error_code_t cleanup_ret;
    error_code_t ret;

    (void)memset(&s_rsa_hal, 0, sizeof(s_rsa_hal));
    {
        const hal_rsa_config_t config = {
            .instance = RSA,
        };

        ret = hal_rsa_init(&s_rsa_hal, &config);
    }
    if (ret != IM_OK) {
        goto out;
    }
    initialized = true;

    ret = hal_rsa_callback_register(&s_rsa_hal,
                                    HAL_RSA_CALLBACK_N_CFG_DONE,
                                    rsa_hal_n_cfg_callback);
    if (ret == IM_OK) {
        ret = hal_rsa_callback_register(&s_rsa_hal,
                                        HAL_RSA_CALLBACK_COMPLETE,
                                        rsa_hal_complete_callback);
    }
    if (ret == IM_OK) {
        ret = hal_rsa_callback_register(&s_rsa_hal,
                                        HAL_RSA_CALLBACK_ERROR,
                                        rsa_hal_error_callback);
    }
    if (ret == IM_OK) {
        ret = sys_irq_request(RSA_HAL_IRQ,
                             rsa_hal_irq_entry,
                             RSA_HAL_IRQ_NAME,
                             &s_rsa_hal);
        irq_requested = (ret == IM_OK);
    }
    if (ret == IM_OK) {
        ret = sys_irq_enable(RSA_HAL_IRQ);
        irq_enabled = (ret == IM_OK);
    }

    (void)memset(encrypt_output, 0, sizeof(encrypt_output));
    (void)memset(decrypt_output, 0, sizeof(decrypt_output));

    if (ret == IM_OK) {
        ret = rsa_hal_modexp(s_rsa_example_96_m,
                             s_rsa_example_96_e,
                             encrypt_output);
    }
    if ((ret == IM_OK) &&
        (memcmp(encrypt_output,
                s_rsa_example_96_g,
                sizeof(encrypt_output)) != 0)) {
        IM_LOGE("RSA HAL example: 96-bit encrypt mismatch");
        ret = IM_ERR_IO;
    }
    if (ret == IM_OK) {
        ret = rsa_hal_modexp(encrypt_output,
                             s_rsa_example_96_d,
                             decrypt_output);
    }
    if ((ret == IM_OK) &&
        (memcmp(decrypt_output,
                s_rsa_example_96_m,
                sizeof(decrypt_output)) != 0)) {
        IM_LOGE("RSA HAL example: 96-bit decrypt mismatch");
        ret = IM_ERR_IO;
    }

out:
    if (irq_enabled) {
        cleanup_ret = sys_irq_disable(RSA_HAL_IRQ);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (irq_requested) {
        cleanup_ret = sys_irq_release(RSA_HAL_IRQ);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (initialized) {
        if ((ret != IM_OK) &&
            ((s_rsa_hal.state == HAL_RSA_STATE_BUSY) ||
             (s_rsa_hal.state == HAL_RSA_STATE_ERROR))) {
            (void)hal_rsa_abort(&s_rsa_hal);
        }
        cleanup_ret = hal_rsa_deinit(&s_rsa_hal);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }

    if (ret == IM_OK) {
        IM_LOGI("RSA HAL example: %u-bit encrypt/decrypt PASS",
                (unsigned int)RSA_HAL_N_BITS);
        IM_LOGI("RSA HAL example: PASS");
    } else {
        IM_LOGE("RSA HAL example: FAIL ret=%d", (int)ret);
    }
    return ret;
}
