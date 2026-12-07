/**
 * @file aes_hal_example.c
 * @brief AES HAL example: DMA data path, ECB / CBC with AES-128, interrupt completion.
 *
 * The HAL reports completion through the DMA_DONE callback, so this example wires
 * the AES IRQ to hal_aes_irq_handler() and then polls a flag set by the callback.
 * Test vectors come from NIST SP 800-38A (F.1.1 ECB, F.2.1 CBC); every result is
 * compared byte by byte against the golden ciphertext.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_aes.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_mmio.h"
#include "im_time.h"
#include "im_utils.h"

/* Constants */
#define AES_EXAMPLE_INSTANCE      AES
#define AES_EXAMPLE_IRQ           IRQ_AES
#define AES_EXAMPLE_IRQ_NAME      "aes_hal_example"
#define AES_EXAMPLE_TIMEOUT_MS    (100U)

#define AES_EXAMPLE_BLOCK_BYTES   HAL_AES_BLOCK_SIZE_BYTES
#define AES_EXAMPLE_BLOCKS        (4U)
#define AES_EXAMPLE_BYTES         (AES_EXAMPLE_BLOCKS * AES_EXAMPLE_BLOCK_BYTES)
#define AES_EXAMPLE_KEY_BYTES     (16U)
#define AES_EXAMPLE_DMA_ALIGN     IM_CACHE_MAX_LINE_SIZE_BYTES
#define AES_EXAMPLE_DMA_BYTES     IM_ALIGN_UP(AES_EXAMPLE_BYTES, AES_EXAMPLE_DMA_ALIGN)

/* Test vectors (NIST SP 800-38A, AES-128, first 4 blocks) */
static const uint8_t s_key[AES_EXAMPLE_KEY_BYTES] = {
    0x2bU, 0x7eU, 0x15U, 0x16U, 0x28U, 0xaeU, 0xd2U, 0xa6U,
    0xabU, 0xf7U, 0x15U, 0x88U, 0x09U, 0xcfU, 0x4fU, 0x3cU,
};

static const uint8_t s_plain[AES_EXAMPLE_BYTES] = {
    0x6bU, 0xc1U, 0xbeU, 0xe2U, 0x2eU, 0x40U, 0x9fU, 0x96U,
    0xe9U, 0x3dU, 0x7eU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2aU,
    0xaeU, 0x2dU, 0x8aU, 0x57U, 0x1eU, 0x03U, 0xacU, 0x9cU,
    0x9eU, 0xb7U, 0x6fU, 0xacU, 0x45U, 0xafU, 0x8eU, 0x51U,
    0x30U, 0xc8U, 0x1cU, 0x46U, 0xa3U, 0x5cU, 0xe4U, 0x11U,
    0xe5U, 0xfbU, 0xc1U, 0x19U, 0x1aU, 0x0aU, 0x52U, 0xefU,
    0xf6U, 0x9fU, 0x24U, 0x45U, 0xdfU, 0x4fU, 0x9bU, 0x17U,
    0xadU, 0x2bU, 0x41U, 0x7bU, 0xe6U, 0x6cU, 0x37U, 0x10U,
};

static const uint8_t s_ecb_cipher[AES_EXAMPLE_BYTES] = {
    0x3aU, 0xd7U, 0x7bU, 0xb4U, 0x0dU, 0x7aU, 0x36U, 0x60U,
    0xa8U, 0x9eU, 0xcaU, 0xf3U, 0x24U, 0x66U, 0xefU, 0x97U,
    0xf5U, 0xd3U, 0xd5U, 0x85U, 0x03U, 0xb9U, 0x69U, 0x9dU,
    0xe7U, 0x85U, 0x89U, 0x5aU, 0x96U, 0xfdU, 0xbaU, 0xafU,
    0x43U, 0xb1U, 0xcdU, 0x7fU, 0x59U, 0x8eU, 0xceU, 0x23U,
    0x88U, 0x1bU, 0x00U, 0xe3U, 0xedU, 0x03U, 0x06U, 0x88U,
    0x7bU, 0x0cU, 0x78U, 0x5eU, 0x27U, 0xe8U, 0xadU, 0x3fU,
    0x82U, 0x23U, 0x20U, 0x71U, 0x04U, 0x72U, 0x5dU, 0xd4U,
};

static const uint8_t s_cbc_iv[AES_EXAMPLE_BLOCK_BYTES] = {
    0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
    0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
};

static const uint8_t s_cbc_cipher[AES_EXAMPLE_BYTES] = {
    0x76U, 0x49U, 0xabU, 0xacU, 0x81U, 0x19U, 0xb2U, 0x46U,
    0xceU, 0xe9U, 0x8eU, 0x9bU, 0x12U, 0xe9U, 0x19U, 0x7dU,
    0x50U, 0x86U, 0xcbU, 0x9bU, 0x50U, 0x72U, 0x19U, 0xeeU,
    0x95U, 0xdbU, 0x11U, 0x3aU, 0x91U, 0x76U, 0x78U, 0xb2U,
    0x73U, 0xbeU, 0xd6U, 0xb8U, 0xe3U, 0xc1U, 0x74U, 0x3bU,
    0x71U, 0x16U, 0xe6U, 0x9eU, 0x22U, 0x22U, 0x95U, 0x16U,
    0x3fU, 0xf1U, 0xcaU, 0xa1U, 0x68U, 0x1fU, 0xacU, 0x09U,
    0x12U, 0x0eU, 0xcaU, 0x30U, 0x75U, 0x86U, 0xe1U, 0xa7U,
};

/* HAL handle, DMA buffers (cache line aligned) and completion flag */
static hal_aes_handle_t s_aes;
static uint8_t s_dma_in[AES_EXAMPLE_DMA_BYTES] __attribute__((aligned(AES_EXAMPLE_DMA_ALIGN)));
static uint8_t s_dma_out[AES_EXAMPLE_DMA_BYTES] __attribute__((aligned(AES_EXAMPLE_DMA_ALIGN)));
static volatile bool s_dma_done;
static volatile error_code_t s_dma_status;

/** @brief AES IRQ entry: the HAL turns ASSR.DMAD into the DMA_DONE callback. */
static void aes_example_irq_handler(uint32_t irq_id, void *user_data)
{
    (void)irq_id;

    hal_aes_irq_handler((hal_aes_handle_t *)user_data);
}

/** @brief DMA done callback: only records the result, runs in IRQ context. */
static void aes_example_dma_done(hal_aes_handle_t *haes, error_code_t status,
                                 void *user_data)
{
    (void)haes;
    (void)user_data;

    s_dma_status = status;
    s_dma_done = true;
}

/** @brief Swap the four bytes of every word: the DMA path uses the opposite order. */
static void aes_example_swap_words(uint8_t *dst, const uint8_t *src, uint32_t bytes)
{
    uint32_t word;

    for (word = 0U; word < (bytes / 4U); word++) {
        dst[word * 4U + 0U] = src[word * 4U + 3U];
        dst[word * 4U + 1U] = src[word * 4U + 2U];
        dst[word * 4U + 2U] = src[word * 4U + 1U];
        dst[word * 4U + 3U] = src[word * 4U + 0U];
    }
}

static void aes_example_dump(const char *tag, const uint8_t *data, uint32_t bytes)
{
    uint32_t index;

    IM_LOGI("AES HAL %s (%lu bytes):", tag, (unsigned long)bytes);
    for (index = 0U; index + 16U <= bytes; index += 16U) {
        IM_LOGI("AES HAL   %02lx: %02lx %02lx %02lx %02lx %02lx %02lx %02lx %02lx "
                "%02lx %02lx %02lx %02lx %02lx %02lx %02lx %02lx",
                (unsigned long)index,
                (unsigned long)data[index + 0U], (unsigned long)data[index + 1U],
                (unsigned long)data[index + 2U], (unsigned long)data[index + 3U],
                (unsigned long)data[index + 4U], (unsigned long)data[index + 5U],
                (unsigned long)data[index + 6U], (unsigned long)data[index + 7U],
                (unsigned long)data[index + 8U], (unsigned long)data[index + 9U],
                (unsigned long)data[index + 10U], (unsigned long)data[index + 11U],
                (unsigned long)data[index + 12U], (unsigned long)data[index + 13U],
                (unsigned long)data[index + 14U], (unsigned long)data[index + 15U]);
    }
}

static error_code_t aes_example_expect(const char *tag, const uint8_t *actual,
                                       const uint8_t *expected)
{
    uint32_t index;

    for (index = 0U; index < AES_EXAMPLE_BYTES; index++) {
        if (actual[index] != expected[index]) {
            IM_LOGE("AES HAL %s FAIL @%lu actual=0x%02lx expected=0x%02lx", tag,
                    (unsigned long)index, (unsigned long)actual[index],
                    (unsigned long)expected[index]);
            aes_example_dump("actual", actual, AES_EXAMPLE_BYTES);
            aes_example_dump("expected", expected, AES_EXAMPLE_BYTES);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("AES HAL %s PASS", tag);
    return IM_OK;
}

/**
 * @brief Run one AES encryption or decryption through the HAL DMA segment API.
 * @param mode    HAL_AES_MODE_ECB or HAL_AES_MODE_CBC.
 * @param decrypt true to decrypt, false to encrypt.
 * @param iv      CBC initial vector, NULL for ECB.
 * @param input   Input buffer, AES_EXAMPLE_BYTES bytes.
 * @param output  Output buffer, AES_EXAMPLE_BYTES bytes.
 */
static error_code_t aes_example_dma_crypt(hal_aes_mode_t mode, bool decrypt,
                                          const uint8_t *iv, const uint8_t *input,
                                          uint8_t *output)
{
    hal_aes_dma_segment_t segment;
    uint32_t start_ms;
    error_code_t ret;

    (void)memset(s_dma_in, 0, sizeof(s_dma_in));
    (void)memset(s_dma_out, 0, sizeof(s_dma_out));
    aes_example_swap_words(s_dma_in, input, AES_EXAMPLE_BYTES);
    sys_cache_data_clean_by_addr(s_dma_in, sizeof(s_dma_in));
    sys_cache_data_clean_invalidate_by_addr(s_dma_out, sizeof(s_dma_out));

    (void)memset(&segment, 0, sizeof(segment));
    segment.direction = decrypt ? HAL_AES_DIRECTION_DECRYPT : HAL_AES_DIRECTION_ENCRYPT;
    segment.mode = mode;
    segment.key_length = HAL_AES_KEY_LENGTH_128;
    segment.key_source = HAL_AES_KEY_SOURCE_SOFTWARE;
    segment.key = s_key;
    segment.key_size_bytes = sizeof(s_key);
    segment.iv = iv;
    segment.src_phys_addr = im_mmio_virt_to_phys(s_dma_in);
    segment.dst_phys_addr = im_mmio_virt_to_phys(s_dma_out);
    segment.byte_count = AES_EXAMPLE_BYTES;

    s_dma_done = false;
    s_dma_status = IM_ERR_NOT_READY;
    ret = hal_aes_dma_segment_start(&s_aes, &segment);
    if (ret != IM_OK) {
        return ret;
    }

    /* Completion arrives through the DMA_DONE callback, polled here */
    start_ms = sys_time_get_ms();
    while (!s_dma_done) {
        if ((uint32_t)(sys_time_get_ms() - start_ms) > AES_EXAMPLE_TIMEOUT_MS) {
            IM_LOGE("AES HAL DMA timeout: mode=%lu decrypt=%lu",
                    (unsigned long)mode, (unsigned long)decrypt);
            (void)hal_aes_abort(&s_aes);
            return IM_ERR_TIMEOUT;
        }
    }
    if (s_dma_status != IM_OK) {
        IM_LOGE("AES HAL DMA failed: mode=%lu decrypt=%lu status=%d",
                (unsigned long)mode, (unsigned long)decrypt, (int)s_dma_status);
        return s_dma_status;
    }

    sys_time_delay_us(500U);
    sys_cache_data_invalidate_by_addr(s_dma_out, sizeof(s_dma_out));
    aes_example_swap_words(output, s_dma_out, AES_EXAMPLE_BYTES);
    return IM_OK;
}

/** @brief ECB and CBC, encrypt and decrypt, all checked against the golden vectors. */
error_code_t aes_hal_example_dma_run(void)
{
    uint8_t buffer[AES_EXAMPLE_BYTES];
    error_code_t ret;

    ret = aes_example_dma_crypt(HAL_AES_MODE_ECB, false, NULL, s_plain, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_example_expect("DMA ECB encrypt", buffer, s_ecb_cipher);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_example_dma_crypt(HAL_AES_MODE_ECB, true, NULL, s_ecb_cipher, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_example_expect("DMA ECB decrypt", buffer, s_plain);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_example_dma_crypt(HAL_AES_MODE_CBC, false, s_cbc_iv, s_plain, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_example_expect("DMA CBC encrypt", buffer, s_cbc_cipher);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_example_dma_crypt(HAL_AES_MODE_CBC, true, s_cbc_iv, s_cbc_cipher, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_example_expect("DMA CBC decrypt", buffer, s_plain);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("AES HAL example: ECB/CBC AES-128 DMA selftest passed");
    return IM_OK;
}

error_code_t aes_hal_example_run(void)
{
    hal_aes_config_t config;
    bool aes_initialized = false;
    bool irq_requested = false;
    bool irq_enabled = false;
    error_code_t ret;
    error_code_t cleanup_ret;

    hal_aes_config_struct_init(&config);
    config.instance = AES_EXAMPLE_INSTANCE;
    ret = hal_aes_init(&s_aes, &config);
    if (ret != IM_OK) {
        goto out;
    }
    aes_initialized = true;

    ret = hal_aes_callback_register(&s_aes, HAL_AES_CALLBACK_DMA_DONE,
                                    aes_example_dma_done);
    if (ret != IM_OK) {
        goto out;
    }

    ret = sys_irq_request(AES_EXAMPLE_IRQ, aes_example_irq_handler,
                         AES_EXAMPLE_IRQ_NAME, &s_aes);
    if (ret == IM_OK) {
        irq_requested = true;
        ret = sys_irq_enable(AES_EXAMPLE_IRQ);
        if (ret == IM_OK) {
            irq_enabled = true;
        }
    }
    if ((ret == IM_OK) && irq_enabled) {
        ret = aes_hal_example_dma_run();
    }

out:
    if (irq_enabled) {
        cleanup_ret = sys_irq_disable(AES_EXAMPLE_IRQ);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (irq_requested) {
        cleanup_ret = sys_irq_release(AES_EXAMPLE_IRQ);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (aes_initialized) {
        cleanup_ret = hal_aes_deinit(&s_aes);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }

    if (ret != IM_OK) {
        IM_LOGE("AES HAL example: FAIL ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("AES HAL example: PASS");
    return IM_OK;
}
