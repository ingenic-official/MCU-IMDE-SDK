/**
 * @file rsa_ll_example.c
 * @brief RSA LL example: 96-bit modular exponentiation through polling.
 */

#include <stdint.h>
#include <string.h>

#define RSA_EXAMPLE_ENABLE_96_VECTORS
#include "rsa_example_vectors.h"

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "ll_rsa.h"

#define RSA_LL_N_WORDS       RSA_EXAMPLE_96_WORDS
#define RSA_LL_N_BITS        RSA_EXAMPLE_96_BITS
#define RSA_LL_SPIN_LIMIT    (10000000U)

static error_code_t rsa_ll_wait_status(uint32_t done_mask)
{
    uint32_t spin;
    uint32_t status;

    for (spin = 0U; spin < RSA_LL_SPIN_LIMIT; spin++) {
        status = ll_rsa_get_status(RSA);
        if ((status & RSA_RSAINFO_ERROR_MASK) != 0U) {
            IM_LOGE("RSA LL example: hardware error RSAINFO=0x%08x",
                    (unsigned int)status);
            return IM_ERR_HARDWARE;
        }
        if ((status & done_mask) != 0U) {
            return IM_OK;
        }
    }
    IM_LOGE("RSA LL example: timeout RSAINFO=0x%08x",
            (unsigned int)ll_rsa_get_status(RSA));
    return IM_ERR_TIMEOUT;
}

static void rsa_ll_write_padded(const uint32_t *words,
                                uint32_t word_count,
                                void (*write_word)(rsa_regs_t *, uint32_t))
{
    uint32_t index;
    const uint32_t zero_words = HAL_RSA_MAX_WORDS - word_count;

    for (index = 0U; index < zero_words; index++) {
        write_word(RSA, 0U);
    }
    for (index = 0U; index < word_count; index++) {
        write_word(RSA, words[index]);
    }
}

static error_code_t rsa_ll_modexp(const uint32_t *message_words,
                                  const uint32_t *exponent_words,
                                  uint32_t *output_words)
{
    uint32_t index;
    error_code_t ret;

    ll_rsa_clear_control(RSA);
    ll_rsa_disable_interrupts(RSA, RSA_RSAEN_ALL_MASK);
    ll_rsa_clear_status(RSA, RSA_RSACLR_ALL_STATUS_MASK);
    ll_rsa_set_modulus_word_count(RSA, RSA_LL_N_WORDS);

    rsa_ll_write_padded(message_words, RSA_LL_N_WORDS,
                        ll_rsa_write_message_word);
    rsa_ll_write_padded(exponent_words, RSA_LL_N_WORDS,
                        ll_rsa_write_exponent_word);
    for (index = 0U; index < RSA_LL_N_WORDS; index++) {
        ll_rsa_write_modulus_word(RSA, s_rsa_example_96_n[index]);
    }

    ret = rsa_ll_wait_status(RSA_RSAINFO_N_CFG_DONE_MASK);
    if (ret != IM_OK) {
        return ret;
    }
    ll_rsa_clear_status(RSA, RSA_RSACLR_N_CFG_CLR_MASK);

    ll_rsa_start_operation(RSA);
    ret = rsa_ll_wait_status(RSA_RSAINFO_INT_DONE_MASK);
    if (ret != IM_OK) {
        return ret;
    }
    ll_rsa_clear_status(RSA, RSA_RSACLR_INT_CLR_MASK);

    for (index = 0U; index < RSA_LL_N_WORDS; index++) {
        output_words[RSA_LL_N_WORDS - index - 1U] =
            ll_rsa_read_result_word(RSA);
    }
    return IM_OK;
}

error_code_t rsa_ll_example_run(void)
{
    uint32_t encrypt_output[RSA_LL_N_WORDS];
    uint32_t decrypt_output[RSA_LL_N_WORDS];
    uint32_t spin;
    error_code_t cleanup_ret;
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_RSA);
    if (ret != IM_OK) {
        return ret;
    }

    ll_rsa_disable_interrupts(RSA, RSA_RSAEN_ALL_MASK);
    ll_rsa_trigger_software_reset(RSA);
    for (spin = 0U; spin < RSA_LL_SPIN_LIMIT; spin++) {
        if (ll_rsa_is_reset_done(RSA)) {
            break;
        }
    }
    if (spin >= RSA_LL_SPIN_LIMIT) {
        ret = IM_ERR_TIMEOUT;
        goto out;
    }
    ll_rsa_clear_status(RSA, RSA_RSACLR_ALL_STATUS_MASK);

    (void)memset(encrypt_output, 0, sizeof(encrypt_output));
    (void)memset(decrypt_output, 0, sizeof(decrypt_output));

    ret = rsa_ll_modexp(s_rsa_example_96_m,
                        s_rsa_example_96_e,
                        encrypt_output);
    if (ret != IM_OK) {
        goto out;
    }
    if (memcmp(encrypt_output, s_rsa_example_96_g,
               sizeof(encrypt_output)) != 0) {
        IM_LOGE("RSA LL example: 96-bit encrypt mismatch");
        ret = IM_ERR_IO;
        goto out;
    }

    ret = rsa_ll_modexp(encrypt_output,
                        s_rsa_example_96_d,
                        decrypt_output);
    if (ret != IM_OK) {
        goto out;
    }
    if (memcmp(decrypt_output, s_rsa_example_96_m,
               sizeof(decrypt_output)) != 0) {
        IM_LOGE("RSA LL example: 96-bit decrypt mismatch");
        ret = IM_ERR_IO;
        goto out;
    }

    IM_LOGI("RSA LL example: %u-bit encrypt/decrypt PASS",
            (unsigned int)RSA_LL_N_BITS);
    IM_LOGI("RSA LL example: PASS");
    ret = IM_OK;

out:
    ll_rsa_disable_interrupts(RSA, RSA_RSAEN_ALL_MASK);
    cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_RSA);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }
    if (ret != IM_OK) {
        IM_LOGE("RSA LL example: FAIL ret=%d", (int)ret);
    }
    return ret;
}
