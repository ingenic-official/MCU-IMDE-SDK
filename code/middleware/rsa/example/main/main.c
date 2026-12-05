#include <string.h>

#define RSA_EXAMPLE_ENABLE_96_VECTORS
#define RSA_EXAMPLE_ENABLE_1024_VECTORS
#define RSA_EXAMPLE_ENABLE_2048_VECTORS
#define RSA_EXAMPLE_ENABLE_4096_VECTORS
#include "rsa_example_vectors.h"

#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_rsa.h"

typedef struct {
    const char *name;
    uint32_t modulus_bits;
    uint32_t word_count;
    const uint32_t *public_exponent_words;
    const uint32_t *private_exponent_words;
    const uint32_t *modulus_words;
    const uint32_t *message_words;
    const uint32_t *cipher_words;
} rsa_example_case_t;

static im_rsa_t s_rsa_device;
static uint8_t s_modulus_bytes[IM_RSA_MAX_MODULUS_BYTES];
static uint8_t s_exponent_bytes[IM_RSA_MAX_MODULUS_BYTES];
static uint8_t s_input_bytes[IM_RSA_MAX_MODULUS_BYTES];
static uint8_t s_expected_bytes[IM_RSA_MAX_MODULUS_BYTES];
static uint8_t s_output_bytes[IM_RSA_MAX_MODULUS_BYTES];

static const rsa_example_case_t s_rsa_cases[] = {
    {
        "96",
        RSA_EXAMPLE_96_BITS,
        RSA_EXAMPLE_96_WORDS,
        s_rsa_example_96_e,
        s_rsa_example_96_d,
        s_rsa_example_96_n,
        s_rsa_example_96_m,
        s_rsa_example_96_g,
    },
    {
        "1024",
        RSA_EXAMPLE_1024_BITS,
        RSA_EXAMPLE_1024_WORDS,
        s_rsa_example_1024_e,
        s_rsa_example_1024_d,
        s_rsa_example_1024_n,
        s_rsa_example_1024_m,
        s_rsa_example_1024_g,
    },
    {
        "2048",
        RSA_EXAMPLE_2048_BITS,
        RSA_EXAMPLE_2048_WORDS,
        s_rsa_example_2048_e,
        s_rsa_example_2048_d,
        s_rsa_example_2048_n,
        s_rsa_example_2048_m,
        s_rsa_example_2048_g,
    },
    {
        "4096",
        RSA_EXAMPLE_4096_BITS,
        RSA_EXAMPLE_4096_WORDS,
        s_rsa_example_4096_e,
        s_rsa_example_4096_d,
        s_rsa_example_4096_n,
        s_rsa_example_4096_m,
        s_rsa_example_4096_g,
    },
};

static void rsa_example_words_to_be_bytes(const uint32_t *words,
                                          uint32_t word_count,
                                          uint8_t *bytes)
{
    uint32_t i;
    uint32_t word;

    for (i = 0U; i < word_count; i++) {
        word = words[i];
        bytes[i * 4U] = (uint8_t)(word >> 24U);
        bytes[i * 4U + 1U] = (uint8_t)(word >> 16U);
        bytes[i * 4U + 2U] = (uint8_t)(word >> 8U);
        bytes[i * 4U + 3U] = (uint8_t)word;
    }
}

static size_t rsa_example_trim_leading_zeroes(const uint8_t *bytes, size_t size)
{
    size_t offset;

    offset = 0U;
    while ((offset + 1U < size) && (bytes[offset] == 0U)) {
        offset++;
    }

    return offset;
}

static error_code_t rsa_example_expect(const rsa_example_case_t *test_case,
                                       const char *step,
                                       const uint8_t *actual,
                                       const uint8_t *expected)
{
    size_t byte_count;

    byte_count = (size_t)test_case->word_count * sizeof(uint32_t);
    if (memcmp(actual, expected, byte_count) != 0) {
        IM_LOGE("RSA middleware example: %s mismatch bits=%lu",
                step,
                (unsigned long)test_case->modulus_bits);
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static error_code_t rsa_example_modexp(const rsa_example_case_t *test_case,
                                       const uint32_t *message_words,
                                       const uint32_t *exponent_words,
                                       uint8_t *output)
{
    im_rsa_key_t key;
    im_rsa_modexp_request_t request;
    size_t byte_count;
    size_t exponent_offset;
    size_t input_offset;
    error_code_t ret;

    byte_count = (size_t)test_case->word_count * sizeof(uint32_t);
    rsa_example_words_to_be_bytes(test_case->modulus_words,
                                  test_case->word_count,
                                  s_modulus_bytes);
    rsa_example_words_to_be_bytes(exponent_words,
                                  test_case->word_count,
                                  s_exponent_bytes);
    rsa_example_words_to_be_bytes(message_words,
                                  test_case->word_count,
                                  s_input_bytes);

    exponent_offset = rsa_example_trim_leading_zeroes(s_exponent_bytes, byte_count);
    input_offset = rsa_example_trim_leading_zeroes(s_input_bytes, byte_count);

    key.modulus = s_modulus_bytes;
    key.modulus_size = byte_count;
    key.modulus_bits = test_case->modulus_bits;
    key.exponent = &s_exponent_bytes[exponent_offset];
    key.exponent_size = byte_count - exponent_offset;

    request.key = &key;
    request.input = &s_input_bytes[input_offset];
    request.input_size = byte_count - input_offset;
    request.output = output;
    request.output_size = byte_count;

    memset(output, 0, byte_count);
    ret = im_rsa_modexp(&s_rsa_device, &request, 0U);
    if (ret != IM_OK) {
        IM_LOGE("RSA middleware example: modexp failed bits=%lu ret=%d",
                (unsigned long)test_case->modulus_bits,
                (int)ret);
    }

    return ret;
}

static error_code_t rsa_example_run_case(const rsa_example_case_t *test_case)
{
    error_code_t ret;

    IM_LOGI("RSA middleware example: bits=%s encrypt start", test_case->name);
    ret = rsa_example_modexp(test_case,
                             test_case->message_words,
                             test_case->public_exponent_words,
                             s_output_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    rsa_example_words_to_be_bytes(test_case->cipher_words,
                                  test_case->word_count,
                                  s_expected_bytes);
    ret = rsa_example_expect(test_case, "encrypt", s_output_bytes, s_expected_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("RSA middleware example: bits=%s encrypt done", test_case->name);
    IM_LOGI("RSA middleware example: bits=%s decrypt start", test_case->name);
    ret = rsa_example_modexp(test_case,
                             test_case->cipher_words,
                             test_case->private_exponent_words,
                             s_output_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    rsa_example_words_to_be_bytes(test_case->message_words,
                                  test_case->word_count,
                                  s_expected_bytes);
    ret = rsa_example_expect(test_case, "decrypt", s_output_bytes, s_expected_bytes);
    if (ret == IM_OK) {
        IM_LOGI("RSA middleware example: bits=%s decrypt done", test_case->name);
        IM_LOGI("RSA middleware example: bits=%s PASS", test_case->name);
    }

    return ret;
}

static error_code_t rsa_example_run_all(void)
{
    im_rsa_config_t config;
    error_code_t ret;
    error_code_t cleanup_ret;
    size_t i;
    bool initialized;

    initialized = false;
    IM_LOGI("RSA middleware example: main entered");
    IM_LOGI("RSA middleware example: initializing");
    im_rsa_config_struct_init(&config);
    config.hal_config.instance = RSA;
    config.irq_id = (uint32_t)IRQ_RSA;

    ret = im_rsa_init(&s_rsa_device, &config);
    if (ret != IM_OK) {
        IM_LOGE("RSA middleware example: init failed ret=%d", (int)ret);
        return ret;
    }
    initialized = true;
    IM_LOGI("RSA middleware example: init done");

    for (i = 0U; i < sizeof(s_rsa_cases) / sizeof(s_rsa_cases[0]); i++) {
        ret = rsa_example_run_case(&s_rsa_cases[i]);
        if (ret != IM_OK) {
            goto cleanup;
        }
    }

    IM_LOGI("RSA middleware example: PASS");

cleanup:
    if (initialized) {
        cleanup_ret = im_rsa_deinit(&s_rsa_device);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }

    return ret;
}

int main(void)
{
    IM_LOGI("main start");
    return (rsa_example_run_all() == IM_OK) ? 0 : -1;
}
