/**
 * @file aes_ll_example.c
 * @brief AES LL example: DMA data path only, ECB / CBC with AES-128, poll ASSR.DMAD.
 *
 * Test vectors come from NIST SP 800-38A (F.1.1 ECB, F.2.1 CBC); every result is
 * compared byte by byte against the golden ciphertext.
 */
#include <stdint.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"
#include "im_mmio.h"
#include "im_time.h"
#include "im_utils.h"
#include "ll_aes.h"

/* Constants */
#define AES_LL_EXAMPLE_INSTANCE   AES
#define AES_LL_EXAMPLE_CLOCK      HAL_CPM_ID_GATE_AES

#define AES_LL_BLOCK_BYTES        (16U)
#define AES_LL_BLOCKS             (4U)
#define AES_LL_BYTES              (AES_LL_BLOCKS * AES_LL_BLOCK_BYTES)
#define AES_LL_KEY_BYTES          (16U)
#define AES_LL_KEY_WORDS          (AES_LL_KEY_BYTES / 4U)
#define AES_LL_DMA_ALIGN          IM_CACHE_MAX_LINE_SIZE_BYTES
#define AES_LL_DMA_BYTES          IM_ALIGN_UP(AES_LL_BYTES, AES_LL_DMA_ALIGN)
#define AES_LL_SPIN_LIMIT         (2000000U)
#define AES_LL_DMA_DRAIN_US       (500U)

/* Test vectors (NIST SP 800-38A, AES-128, first 4 blocks) */
static const uint8_t s_key[AES_LL_KEY_BYTES] = {
    0x2bU, 0x7eU, 0x15U, 0x16U, 0x28U, 0xaeU, 0xd2U, 0xa6U,
    0xabU, 0xf7U, 0x15U, 0x88U, 0x09U, 0xcfU, 0x4fU, 0x3cU,
};

static const uint8_t s_plain[AES_LL_BYTES] = {
    0x6bU, 0xc1U, 0xbeU, 0xe2U, 0x2eU, 0x40U, 0x9fU, 0x96U,
    0xe9U, 0x3dU, 0x7eU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2aU,
    0xaeU, 0x2dU, 0x8aU, 0x57U, 0x1eU, 0x03U, 0xacU, 0x9cU,
    0x9eU, 0xb7U, 0x6fU, 0xacU, 0x45U, 0xafU, 0x8eU, 0x51U,
    0x30U, 0xc8U, 0x1cU, 0x46U, 0xa3U, 0x5cU, 0xe4U, 0x11U,
    0xe5U, 0xfbU, 0xc1U, 0x19U, 0x1aU, 0x0aU, 0x52U, 0xefU,
    0xf6U, 0x9fU, 0x24U, 0x45U, 0xdfU, 0x4fU, 0x9bU, 0x17U,
    0xadU, 0x2bU, 0x41U, 0x7bU, 0xe6U, 0x6cU, 0x37U, 0x10U,
};

static const uint8_t s_ecb_cipher[AES_LL_BYTES] = {
    0x3aU, 0xd7U, 0x7bU, 0xb4U, 0x0dU, 0x7aU, 0x36U, 0x60U,
    0xa8U, 0x9eU, 0xcaU, 0xf3U, 0x24U, 0x66U, 0xefU, 0x97U,
    0xf5U, 0xd3U, 0xd5U, 0x85U, 0x03U, 0xb9U, 0x69U, 0x9dU,
    0xe7U, 0x85U, 0x89U, 0x5aU, 0x96U, 0xfdU, 0xbaU, 0xafU,
    0x43U, 0xb1U, 0xcdU, 0x7fU, 0x59U, 0x8eU, 0xceU, 0x23U,
    0x88U, 0x1bU, 0x00U, 0xe3U, 0xedU, 0x03U, 0x06U, 0x88U,
    0x7bU, 0x0cU, 0x78U, 0x5eU, 0x27U, 0xe8U, 0xadU, 0x3fU,
    0x82U, 0x23U, 0x20U, 0x71U, 0x04U, 0x72U, 0x5dU, 0xd4U,
};

static const uint8_t s_cbc_iv[AES_LL_BLOCK_BYTES] = {
    0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
    0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
};

static const uint8_t s_cbc_cipher[AES_LL_BYTES] = {
    0x76U, 0x49U, 0xabU, 0xacU, 0x81U, 0x19U, 0xb2U, 0x46U,
    0xceU, 0xe9U, 0x8eU, 0x9bU, 0x12U, 0xe9U, 0x19U, 0x7dU,
    0x50U, 0x86U, 0xcbU, 0x9bU, 0x50U, 0x72U, 0x19U, 0xeeU,
    0x95U, 0xdbU, 0x11U, 0x3aU, 0x91U, 0x76U, 0x78U, 0xb2U,
    0x73U, 0xbeU, 0xd6U, 0xb8U, 0xe3U, 0xc1U, 0x74U, 0x3bU,
    0x71U, 0x16U, 0xe6U, 0x9eU, 0x22U, 0x22U, 0x95U, 0x16U,
    0x3fU, 0xf1U, 0xcaU, 0xa1U, 0x68U, 0x1fU, 0xacU, 0x09U,
    0x12U, 0x0eU, 0xcaU, 0x30U, 0x75U, 0x86U, 0xe1U, 0xa7U,
};

/* DMA buffers (cache line aligned) */
static uint8_t s_dma_in[AES_LL_DMA_BYTES] __attribute__((aligned(AES_LL_DMA_ALIGN)));
static uint8_t s_dma_out[AES_LL_DMA_BYTES] __attribute__((aligned(AES_LL_DMA_ALIGN)));

/** @brief Pack one 32-bit word in big-endian order (key and IV FIFO order). */
static uint32_t aes_ll_get_u32_be(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24U) | ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) | (uint32_t)data[3];
}

/** @brief Swap the four bytes of every word: the DMA path uses the opposite order. */
static void aes_ll_dma_swap_words(uint8_t *dst, const uint8_t *src, uint32_t bytes)
{
    uint32_t word;

    for (word = 0U; word < (bytes / 4U); word++) {
        dst[word * 4U + 0U] = src[word * 4U + 3U];
        dst[word * 4U + 1U] = src[word * 4U + 2U];
        dst[word * 4U + 2U] = src[word * 4U + 1U];
        dst[word * 4U + 3U] = src[word * 4U + 0U];
    }
}

static void aes_ll_dump(const char *tag, const uint8_t *data, uint32_t bytes)
{
    uint32_t index;

    IM_LOGI("AES LL %s (%lu bytes):", tag, (unsigned long)bytes);
    for (index = 0U; index + 16U <= bytes; index += 16U) {
        IM_LOGI("AES LL   %02lx: %02lx %02lx %02lx %02lx %02lx %02lx %02lx %02lx "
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

static error_code_t aes_ll_expect(const char *tag, const uint8_t *actual,
                                  const uint8_t *expected)
{
    uint32_t index;

    for (index = 0U; index < AES_LL_BYTES; index++) {
        if (actual[index] != expected[index]) {
            IM_LOGE("AES LL %s FAIL @%lu actual=0x%02lx expected=0x%02lx", tag,
                    (unsigned long)index, (unsigned long)actual[index],
                    (unsigned long)expected[index]);
            aes_ll_dump("actual", actual, AES_LL_BYTES);
            aes_ll_dump("expected", expected, AES_LL_BYTES);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("AES LL %s PASS", tag);
    return IM_OK;
}

/**
 * @brief Run one AES encryption or decryption through the DMA data path.
 * @param mode    AES_ASCR_MODE_ECB or AES_ASCR_MODE_CBC.
 * @param decrypt true to decrypt, false to encrypt.
 * @param iv      CBC initial vector, NULL for ECB.
 * @param input   Input buffer, AES_LL_BYTES bytes.
 * @param output  Output buffer, AES_LL_BYTES bytes.
 */
static error_code_t aes_ll_dma_crypt(aes_ascr_mode_t mode, bool decrypt,
                                     const uint8_t *iv, const uint8_t *input,
                                     uint8_t *output)
{
    uint32_t index;
    uint32_t spin;

    (void)memset(s_dma_in, 0, sizeof(s_dma_in));
    (void)memset(s_dma_out, 0, sizeof(s_dma_out));
    aes_ll_dma_swap_words(s_dma_in, input, AES_LL_BYTES);

    /* ASCR: stale status, page size, endian, key length, mode, direction, DMA enable */
    ll_aes_disable_dma(AES_LL_EXAMPLE_INSTANCE);
    if (ll_aes_is_cpu_done(AES_LL_EXAMPLE_INSTANCE)) {
        ll_aes_clear_cpu_done(AES_LL_EXAMPLE_INSTANCE);
    }
    if (ll_aes_is_dma_done(AES_LL_EXAMPLE_INSTANCE)) {
        ll_aes_clear_dma_done(AES_LL_EXAMPLE_INSTANCE);
    }
    ll_aes_clear(AES_LL_EXAMPLE_INSTANCE);
    ll_aes_set_page_size(AES_LL_EXAMPLE_INSTANCE, AES_ASCR_PS_DEFAULT);
    ll_aes_set_input_endian(AES_LL_EXAMPLE_INSTANCE, AES_ENDIAN_BIG);
    ll_aes_set_output_endian(AES_LL_EXAMPLE_INSTANCE, AES_ENDIAN_BIG);
    ll_aes_set_key_length(AES_LL_EXAMPLE_INSTANCE, AES_ASCR_KEYL_128);
    ll_aes_set_mode(AES_LL_EXAMPLE_INSTANCE, mode);
    if (decrypt) {
        ll_aes_select_decrypt(AES_LL_EXAMPLE_INSTANCE);
    } else {
        ll_aes_select_encrypt(AES_LL_EXAMPLE_INSTANCE);
    }
    ll_aes_enable_dma(AES_LL_EXAMPLE_INSTANCE);
    ll_aes_enable(AES_LL_EXAMPLE_INSTANCE);

    /* Write the key (and the IV for CBC), then start the key expansion */
    for (index = 0U; index < AES_LL_KEY_WORDS; index++) {
        ll_aes_write_key(AES_LL_EXAMPLE_INSTANCE,
                         aes_ll_get_u32_be(&s_key[index * 4U]));
    }
    if (mode == AES_ASCR_MODE_CBC) {
        for (index = 0U; index < (AES_LL_BLOCK_BYTES / 4U); index++) {
            ll_aes_write_iv(AES_LL_EXAMPLE_INSTANCE,
                            aes_ll_get_u32_be(&iv[index * 4U]));
        }
        ll_aes_init_iv(AES_LL_EXAMPLE_INSTANCE);
    }
    ll_aes_start_key_expansion(AES_LL_EXAMPLE_INSTANCE);

    /* Cache state of the DMA buffers */
    sys_cache_data_clean_by_addr(s_dma_in, sizeof(s_dma_in));
    sys_cache_data_clean_invalidate_by_addr(s_dma_out, sizeof(s_dma_out));

    /* Addresses, transfer length in words, block count, then start */
    ll_aes_set_source_addr(AES_LL_EXAMPLE_INSTANCE,
                           (uint32_t)im_mmio_virt_to_phys(s_dma_in));
    ll_aes_set_destination_addr(AES_LL_EXAMPLE_INSTANCE,
                                (uint32_t)im_mmio_virt_to_phys(s_dma_out));
    ll_aes_set_source_transfer_count(AES_LL_EXAMPLE_INSTANCE, AES_LL_BYTES / 4U);
    ll_aes_set_destination_transfer_count(AES_LL_EXAMPLE_INSTANCE, AES_LL_BYTES / 4U);
    ll_aes_set_block_count(AES_LL_EXAMPLE_INSTANCE, AES_LL_BLOCKS);
    ll_aes_start_dma(AES_LL_EXAMPLE_INSTANCE);

    /* Poll ASSR.DMAD until the transfer completes */
    for (spin = 0U; spin < AES_LL_SPIN_LIMIT; spin++) {
        if (ll_aes_is_dma_done(AES_LL_EXAMPLE_INSTANCE)) {
            break;
        }
    }
    if (spin >= AES_LL_SPIN_LIMIT) {
        IM_LOGE("AES LL DMA timeout: mode=%lu decrypt=%lu ASCR=0x%08lx ASSR=0x%08lx",
                (unsigned long)mode, (unsigned long)decrypt,
                (unsigned long)AES_LL_EXAMPLE_INSTANCE->ascr,
                (unsigned long)AES_LL_EXAMPLE_INSTANCE->assr);
        return IM_ERR_TIMEOUT;
    }

    /* Read the result back */
    sys_time_delay_us(AES_LL_DMA_DRAIN_US);
    sys_cache_data_invalidate_by_addr(s_dma_out, sizeof(s_dma_out));
    aes_ll_dma_swap_words(output, s_dma_out, AES_LL_BYTES);

    if (ll_aes_is_dma_done(AES_LL_EXAMPLE_INSTANCE)) {
        ll_aes_clear_dma_done(AES_LL_EXAMPLE_INSTANCE);
    }
    ll_aes_disable_dma(AES_LL_EXAMPLE_INSTANCE);
    ll_aes_disable(AES_LL_EXAMPLE_INSTANCE);
    return IM_OK;
}

/** @brief ECB and CBC, encrypt and decrypt, all checked against the golden vectors. */
error_code_t aes_ll_example_dma_run(void)
{
    uint8_t buffer[AES_LL_BYTES];
    error_code_t ret;

    ret = aes_ll_dma_crypt(AES_ASCR_MODE_ECB, false, NULL, s_plain, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_ll_expect("DMA ECB encrypt", buffer, s_ecb_cipher);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_ll_dma_crypt(AES_ASCR_MODE_ECB, true, NULL, s_ecb_cipher, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_ll_expect("DMA ECB decrypt", buffer, s_plain);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_ll_dma_crypt(AES_ASCR_MODE_CBC, false, s_cbc_iv, s_plain, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_ll_expect("DMA CBC encrypt", buffer, s_cbc_cipher);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_ll_dma_crypt(AES_ASCR_MODE_CBC, true, s_cbc_iv, s_cbc_cipher, buffer);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aes_ll_expect("DMA CBC decrypt", buffer, s_plain);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("AES LL example: ECB/CBC AES-128 DMA selftest passed");
    return IM_OK;
}

error_code_t aes_ll_example_run(void)
{
    error_code_t cleanup_ret;
    error_code_t ret;

    ret = hal_cpm_clk_enable(AES_LL_EXAMPLE_CLOCK);
    if (ret != IM_OK) {
        IM_LOGE("AES LL example: enable clock failed ret=%d", (int)ret);
        return ret;
    }

    ret = aes_ll_example_dma_run();

    ll_aes_clear(AES_LL_EXAMPLE_INSTANCE);
    ll_aes_disable(AES_LL_EXAMPLE_INSTANCE);
    cleanup_ret = hal_cpm_clk_disable(AES_LL_EXAMPLE_CLOCK);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }

    if (ret != IM_OK) {
        IM_LOGE("AES LL example: FAIL ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("AES LL example: PASS");
    return IM_OK;
}
