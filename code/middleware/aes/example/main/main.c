#include <string.h>

#include "im_aes.h"
#include "im_error.h"
#include "im_log.h"

static im_aes_t s_aes_device;
static uint8_t s_dma_input[IM_AES_DEFAULT_DMA_BUFFER_SIZE]
    __attribute__((aligned(IM_AES_DMA_BUFFER_ALIGN_BYTES)));
static uint8_t s_dma_output[IM_AES_DEFAULT_DMA_BUFFER_SIZE]
    __attribute__((aligned(IM_AES_DMA_BUFFER_ALIGN_BYTES)));
static uint8_t s_ciphertext[IM_AES_BLOCK_SIZE_BYTES];
static uint8_t s_decrypted[IM_AES_BLOCK_SIZE_BYTES];

/* NIST SP 800-38A AES-128 ECB single-block known-answer vector. */
static const uint8_t s_key[16] = {
    0x2bU, 0x7eU, 0x15U, 0x16U, 0x28U, 0xaeU, 0xd2U, 0xa6U,
    0xabU, 0xf7U, 0x15U, 0x88U, 0x09U, 0xcfU, 0x4fU, 0x3cU,
};

static const uint8_t s_plaintext[IM_AES_BLOCK_SIZE_BYTES] = {
    0x6bU, 0xc1U, 0xbeU, 0xe2U, 0x2eU, 0x40U, 0x9fU, 0x96U,
    0xe9U, 0x3dU, 0x7eU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2aU,
};

static const uint8_t s_expected_ciphertext[IM_AES_BLOCK_SIZE_BYTES] = {
    0x3aU, 0xd7U, 0x7bU, 0xb4U, 0x0dU, 0x7aU, 0x36U, 0x60U,
    0xa8U, 0x9eU, 0xcaU, 0xf3U, 0x24U, 0x66U, 0xefU, 0x97U,
};

static error_code_t aes_example_crypt(const uint8_t *input,
                                      uint8_t *output,
                                      im_aes_direction_t direction)
{
    im_aes_request_t request;

    (void)memset(&request, 0, sizeof(request));
    request.input = input;
    request.output = output;
    request.length_bytes = IM_AES_BLOCK_SIZE_BYTES;
    request.direction = direction;
    request.mode = IM_AES_MODE_ECB;
    request.key_source = IM_AES_KEY_SOURCE_SOFTWARE;
    request.key = s_key;
    request.key_size_bytes = sizeof(s_key);

    return im_aes_crypt(&s_aes_device, &request, 0U);
}

int main(void)
{
    im_aes_config_t config;
    error_code_t ret;

    IM_LOGI("AES middleware example: AES-128 ECB DMA start");

    im_aes_config_struct_init(&config);
    config.dma_input_buffer = s_dma_input;
    config.dma_output_buffer = s_dma_output;
    config.dma_buffer_size = sizeof(s_dma_input);

    ret = im_aes_init(&s_aes_device, &config);
    if (ret != IM_OK) {
        IM_LOGE("AES middleware example: init failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = aes_example_crypt(s_plaintext, s_ciphertext, IM_AES_DIRECTION_ENCRYPT);
    if (ret == IM_OK &&
        memcmp(s_ciphertext, s_expected_ciphertext, sizeof(s_ciphertext)) != 0) {
        IM_LOGE("AES middleware example: encrypt result mismatch");
        ret = IM_ERR_NOT_READY;
    }

    if (ret == IM_OK) {
        ret = aes_example_crypt(s_ciphertext, s_decrypted, IM_AES_DIRECTION_DECRYPT);
    }
    if (ret == IM_OK && memcmp(s_decrypted, s_plaintext, sizeof(s_decrypted)) != 0) {
        IM_LOGE("AES middleware example: decrypt result mismatch");
        ret = IM_ERR_NOT_READY;
    }

    if (ret == IM_OK) {
        IM_LOGI("AES middleware example: AES-128 ECB DMA PASS");
    } else {
        IM_LOGE("AES middleware example: failed ret=%d", (int)ret);
    }

    {
        error_code_t deinit_ret = im_aes_deinit(&s_aes_device);

        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            IM_LOGE("AES middleware example: deinit failed ret=%d", (int)deinit_ret);
            ret = deinit_ret;
        }
    }

    return (int)ret;
}
