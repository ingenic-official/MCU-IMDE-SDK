/**
 * @file hash_ll_example.c
 * @brief HASH LL example: SHA-256("abc") through the DMA polling path.
 *
 * The example owns the CPM clock, builds the final SHA-256 block, performs
 * cache maintenance, programs the HASH DMA registers, polls HSSR.MRD, and
 * converts the HSDO digest words to the standard big-endian byte sequence.
 */

#include <stdint.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"
#include "im_mmio.h"
#include "ll_hash.h"

#define HASH_LL_BLOCK_BYTES       (64U)
#define HASH_LL_BLOCK_WORDS       (HASH_LL_BLOCK_BYTES / sizeof(uint32_t))
/* One HASH DMA block is defined by the controller as 512 bits. */
#define HASH_LL_DMA_BLOCK_BYTES   (64U)
#define HASH_LL_DMA_BLOCKS \
    (HASH_LL_BLOCK_BYTES / HASH_LL_DMA_BLOCK_BYTES)
#define HASH_LL_DIGEST_BYTES      (32U)
#define HASH_LL_DIGEST_WORDS      (HASH_LL_DIGEST_BYTES / sizeof(uint32_t))
#define HASH_LL_SPIN_LIMIT        (10000000U)
#define HASH_LL_CACHE_ALIGN       IM_CACHE_MAX_LINE_SIZE_BYTES

static uint8_t s_hash_ll_dma_block[HASH_LL_BLOCK_BYTES]
    __attribute__((aligned(HASH_LL_CACHE_ALIGN)));

static const uint8_t s_hash_ll_sha256_abc[HASH_LL_DIGEST_BYTES] = {
    0xbaU, 0x78U, 0x16U, 0xbfU, 0x8fU, 0x01U, 0xcfU, 0xeaU,
    0x41U, 0x41U, 0x40U, 0xdeU, 0x5dU, 0xaeU, 0x22U, 0x23U,
    0xb0U, 0x03U, 0x61U, 0xa3U, 0x96U, 0x17U, 0x7aU, 0x9cU,
    0xb4U, 0x10U, 0xffU, 0x61U, 0xf2U, 0x00U, 0x15U, 0xadU,
};

static void hash_ll_build_sha256_abc_block(void)
{
    (void)memset(s_hash_ll_dma_block, 0, sizeof(s_hash_ll_dma_block));
    s_hash_ll_dma_block[0] = 'a';
    s_hash_ll_dma_block[1] = 'b';
    s_hash_ll_dma_block[2] = 'c';
    s_hash_ll_dma_block[3] = 0x80U;

    /* SHA-256 uses a 64-bit big-endian bit length in the final block. */
    s_hash_ll_dma_block[HASH_LL_BLOCK_BYTES - 1U] = 24U;
}

static void hash_ll_words_to_digest(const uint32_t *words,
                                    uint32_t word_count,
                                    uint8_t *digest)
{
    uint32_t word_index;
    uint32_t byte_index;

    for (word_index = 0U; word_index < word_count; word_index++) {
        for (byte_index = 0U; byte_index < sizeof(uint32_t); byte_index++) {
            digest[(word_index * sizeof(uint32_t)) + byte_index] =
                (uint8_t)(words[word_index] >>
                          ((sizeof(uint32_t) - 1U - byte_index) * 8U));
        }
    }
}

static void hash_ll_clear_stale_status(hash_regs_t *hashx)
{
    if (ll_hash_is_ord_set(hashx)) {
        ll_hash_clear_ord(hashx);
    }
    if (ll_hash_is_mrd_set(hashx)) {
        ll_hash_clear_mrd(hashx);
    }
}

static error_code_t hash_ll_digest_sha256_abc(uint8_t *digest)
{
    hash_regs_t *hashx = HASH;
    uint32_t digest_words[HASH_LL_DIGEST_WORDS];
    uint32_t index;
    uint32_t spin;
    uintptr_t source_phys;
    error_code_t cleanup_ret;
    error_code_t ret;

    hash_ll_build_sha256_abc_block();
    sys_cache_data_clean_by_addr(s_hash_ll_dma_block,
                                sizeof(s_hash_ll_dma_block));
    source_phys = im_mmio_virt_to_phys(s_hash_ll_dma_block);
    if (source_phys == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_SC_HASH);
    if (ret != IM_OK) {
        return ret;
    }

    ll_hash_disable(hashx);
    ll_hash_disable_dma(hashx);
    ll_hash_disable_ord_interrupt(hashx);
    ll_hash_disable_mrd_interrupt(hashx);
    hash_ll_clear_stale_status(hashx);

    ll_hash_set_algorithm(hashx, HASH_HSCR_SEL_SHA256);
    ll_hash_set_input_big_endian(hashx);
    ll_hash_set_output_big_endian(hashx);
    ll_hash_enable_dma(hashx);
    ll_hash_enable(hashx);

    /* Match HAL ordering: HSSA is configured before INIT starts the round. */
    ll_hash_set_dma_source_addr(hashx, (uint32_t)source_phys);
    ll_hash_start_new_round(hashx);

    /* HSSA must be programmed before HSTC for the same DMA segment. */
    ll_hash_set_dma_transfer_words(hashx, HASH_LL_BLOCK_WORDS);
    ll_hash_set_dma_block_count(hashx, HASH_LL_DMA_BLOCKS);
    ll_hash_start_dma_transfer(hashx);

    for (spin = 0U; spin < HASH_LL_SPIN_LIMIT; spin++) {
        if (ll_hash_is_mrd_set(hashx)) {
            break;
        }
    }
    if (spin >= HASH_LL_SPIN_LIMIT) {
        IM_LOGE("HASH LL example: DMA timeout HSCR=0x%08x HSSR=0x%08x",
                (unsigned int)hashx->hscr,
                (unsigned int)hashx->hssr);
        ret = IM_ERR_TIMEOUT;
        goto out;
    }

    for (index = 0U; index < HASH_LL_DIGEST_WORDS; index++) {
        digest_words[index] = ll_hash_read_digest_word(hashx);
    }
    hash_ll_words_to_digest(digest_words, HASH_LL_DIGEST_WORDS, digest);
    ret = IM_OK;

out:
    if (ll_hash_is_mrd_set(hashx)) {
        ll_hash_clear_mrd(hashx);
    }
    ll_hash_disable_dma(hashx);
    ll_hash_disable(hashx);
    cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_SC_HASH);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }
    return ret;
}

/**
 * @brief Run the HASH LL DMA example.
 *
 * The function owns the HASH CPM clock gate, builds the SHA-256("abc") padded
 * block, performs DMA cache maintenance, configures the LL DMA registers,
 * polls MRD, and verifies the digest.
 *
 * @retval IM_OK SHA-256("abc") matches the standard vector.
 * @retval IM_ERR_INVALID_PARAM The DMA buffer has no valid physical address.
 * @retval IM_ERR_TIMEOUT The DMA completion poll exceeds its spin limit.
 * @retval IM_ERR_IO The generated digest does not match the expected vector.
 * @return Other errors are propagated from CPM clock or register operations.
 * @note Call from task context. The example owns static state and must not be
 *       invoked concurrently or re-entrantly.
 */
error_code_t hash_ll_example_run(void)
{
    uint8_t digest[HASH_LL_DIGEST_BYTES];
    error_code_t ret;

    (void)memset(digest, 0, sizeof(digest));
    ret = hash_ll_digest_sha256_abc(digest);
    if (ret != IM_OK) {
        IM_LOGE("HASH LL example: digest failed ret=%d", (int)ret);
        return ret;
    }
    if (memcmp(digest, s_hash_ll_sha256_abc, sizeof(digest)) != 0) {
        IM_LOGE("HASH LL example: SHA256(abc) mismatch");
        return IM_ERR_IO;
    }

    IM_LOGI("HASH LL example: SHA256(abc) DMA PASS");
    IM_LOGI("HASH LL example: PASS");
    return IM_OK;
}
