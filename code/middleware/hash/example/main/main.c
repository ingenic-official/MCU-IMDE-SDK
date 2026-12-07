#include <string.h>

#include "im_error.h"
#include "im_hash.h"
#include "im_irq.h"
#include "im_log.h"

#define HASH_EXAMPLE_DMA_BUFFER_SIZE 256U
#define HASH_EXAMPLE_USE_DEFAULT_TIMEOUT 0U

static im_hash_t s_hash_device;
static uint8_t s_hash_dma_buffer[HASH_EXAMPLE_DMA_BUFFER_SIZE]
    __attribute__((aligned(IM_HASH_DMA_BUFFER_ALIGN_BYTES)));
static uint8_t s_hash_digest[HAL_HASH_SHA256_DIGEST_SIZE];

static const uint8_t s_hash_input[] = {
    'a', 'b', 'c',
};

static const uint8_t s_hash_sha256_abc[HAL_HASH_SHA256_DIGEST_SIZE] = {
    0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea,
    0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
    0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
    0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
};

static error_code_t hash_example_check_digest(const char *label)
{
    if (memcmp(s_hash_digest, s_hash_sha256_abc, sizeof(s_hash_sha256_abc)) != 0) {
        IM_LOGE("%s mismatch", label);
        return IM_ERR_NOT_READY;
    }

    IM_LOGI("%s PASS", label);
    return IM_OK;
}

static error_code_t hash_example_run_one_shot(void)
{
    error_code_t ret;

    memset(s_hash_digest, 0, sizeof(s_hash_digest));
    ret = im_hash_digest(&s_hash_device,
                         s_hash_input,
                         sizeof(s_hash_input),
                         s_hash_digest,
                         sizeof(s_hash_digest),
                         HASH_EXAMPLE_USE_DEFAULT_TIMEOUT);
    if (ret != IM_OK) {
        IM_LOGE("hash digest failed ret=%d", (int)ret);
        return ret;
    }

    return hash_example_check_digest("SHA256(abc) one-shot");
}

static error_code_t hash_example_run_stream(void)
{
    error_code_t ret;

    memset(s_hash_digest, 0, sizeof(s_hash_digest));

    ret = im_hash_begin(&s_hash_device);
    if (ret != IM_OK) {
        IM_LOGE("hash begin failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_hash_update(&s_hash_device, s_hash_input, 1U);
    if (ret != IM_OK) {
        IM_LOGE("hash update first chunk failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_hash_update(&s_hash_device, &s_hash_input[1], sizeof(s_hash_input) - 1U);
    if (ret != IM_OK) {
        IM_LOGE("hash update second chunk failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_hash_final(&s_hash_device, s_hash_digest, sizeof(s_hash_digest));
    if (ret != IM_OK) {
        IM_LOGE("hash final failed ret=%d", (int)ret);
        return ret;
    }

    return hash_example_check_digest("SHA256(abc) stream");
}

int main(void)
{
    im_hash_config_t config;
    error_code_t ret;

    IM_LOGI("hash_example start");

    im_hash_config_struct_init(&config);
    config.dma_buffer = s_hash_dma_buffer;
    config.dma_buffer_size = sizeof(s_hash_dma_buffer);

    ret = im_hash_init(&s_hash_device, &config);
    if (ret != IM_OK) {
        IM_LOGE("hash init failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = hash_example_run_one_shot();
    if (ret == IM_OK) {
        ret = hash_example_run_stream();
    }

    if (ret != IM_OK) {
        (void)im_hash_deinit(&s_hash_device);
        IM_LOGE("hash_example failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = im_hash_deinit(&s_hash_device);
    if (ret != IM_OK) {
        IM_LOGE("hash deinit failed ret=%d", (int)ret);
        return (int)ret;
    }

    IM_LOGI("hash_example PASS");
    return (int)IM_OK;
}
