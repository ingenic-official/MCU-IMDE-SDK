/**
 * @file hash_hal_example.c
 * @brief HASH HAL example: SHA-256("abc") through CPU and DMA paths.
 *
 * Completion is delivered through IRQ_HASH and the HAL callbacks. The example
 * owns SoC IRQ registration, padding, cache maintenance, and the SHA-256
 * digest-word byte conversion; HASH HAL owns only the controller session.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_hash.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_mmio.h"
#include "im_time.h"

#define HASH_HAL_BLOCK_BYTES       (64U)
#define HASH_HAL_BLOCK_WORDS       (HASH_HAL_BLOCK_BYTES / sizeof(uint32_t))
#define HASH_HAL_DMA_BLOCK_BYTES   HAL_HASH_DMA_BLOCK_BYTES
#define HASH_HAL_DMA_BLOCKS \
    (HASH_HAL_BLOCK_BYTES / HASH_HAL_DMA_BLOCK_BYTES)
#define HASH_HAL_DIGEST_WORDS      (HAL_HASH_SHA256_DIGEST_SIZE / sizeof(uint32_t))
#define HASH_HAL_TIMEOUT_MS        (1000U)
#define HASH_HAL_CACHE_ALIGN       IM_CACHE_MAX_LINE_SIZE_BYTES

static uint8_t s_hash_hal_cpu_block[HASH_HAL_BLOCK_BYTES]
    __attribute__((aligned(HASH_HAL_CACHE_ALIGN)));
static uint8_t s_hash_hal_dma_block[HASH_HAL_BLOCK_BYTES]
    __attribute__((aligned(HASH_HAL_CACHE_ALIGN)));

/*
 * Single-operation completion state shared between ISR and task contexts.
 *
 * Writer: hash_hal_callback(), called from IRQ_HASH context.
 * Reader: hash_hal_wait_done(), called from the example's task context.
 * Lifecycle: static for the firmware lifetime; the task clears both fields
 * before each CPU/DMA submission, and the callback publishes status before
 * setting done.
 *
 * volatile prevents the compiler from caching either value in a register and
 * is sufficient for this single-core IRQ/task handoff. It does not make the
 * example re-entrant or safe for concurrent callers. hash_hal_example_run()
 * must be called by one task at a time.
 */
static volatile bool s_hash_hal_done;
static volatile error_code_t s_hash_hal_status;

static const uint8_t s_hash_hal_sha256_abc[HAL_HASH_SHA256_DIGEST_SIZE] = {
    0xbaU, 0x78U, 0x16U, 0xbfU, 0x8fU, 0x01U, 0xcfU, 0xeaU,
    0x41U, 0x41U, 0x40U, 0xdeU, 0x5dU, 0xaeU, 0x22U, 0x23U,
    0xb0U, 0x03U, 0x61U, 0xa3U, 0x96U, 0x17U, 0x7aU, 0x9cU,
    0xb4U, 0x10U, 0xffU, 0x61U, 0xf2U, 0x00U, 0x15U, 0xadU,
};

static void hash_hal_build_sha256_abc_block(uint8_t *block)
{
    (void)memset(block, 0, HASH_HAL_BLOCK_BYTES);
    block[0] = 'a';
    block[1] = 'b';
    block[2] = 'c';
    block[3] = 0x80U;

    /* SHA-256 uses a 64-bit big-endian bit length in the final block. */
    block[HASH_HAL_BLOCK_BYTES - 1U] = 24U;
}

static void hash_hal_words_to_digest(const uint32_t *words,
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

static void hash_hal_irq_entry(uint32_t irq_id, void *user_data)
{
    (void)irq_id;

    hal_hash_irq_handler((hal_hash_handle_t *)user_data);
}

/**
 * @brief IRQ-context completion callback.
 * @note Writes status before done so the task observes the result only after
 *       the completion flag is visible.
 */
static void hash_hal_callback(hal_hash_handle_t *handle,
                              error_code_t status,
                              void *user_data)
{
    (void)handle;
    (void)user_data;

    s_hash_hal_status = status;
    s_hash_hal_done = true;
}

/**
 * @brief Wait in task context for an ISR-published completion.
 * @return Completion status or IM_ERR_TIMEOUT.
 */
static error_code_t hash_hal_wait_done(void)
{
    const uint64_t deadline_us =
        sys_time_get_us() + ((uint64_t)HASH_HAL_TIMEOUT_MS * 1000U);

    while (!s_hash_hal_done) {
        if (sys_time_get_us() >= deadline_us) {
            return IM_ERR_TIMEOUT;
        }
    }
    return s_hash_hal_status;
}

static error_code_t hash_hal_run_mode(hal_hash_mode_t mode, uint8_t *digest)
{
    hal_hash_config_t config;
    hal_hash_handle_t handle;
    hal_hash_callback_type_t callback_type;
    uint32_t digest_words[HASH_HAL_DIGEST_WORDS];
    uint8_t *block;
    uintptr_t source_phys = 0U;
    bool irq_requested = false;
    bool irq_enabled = false;
    bool initialized = false;
    const char *mode_name =
        (mode == HAL_HASH_MODE_DMA) ? "DMA" : "CPU";
    error_code_t ret;

    block = (mode == HAL_HASH_MODE_DMA) ?
            s_hash_hal_dma_block : s_hash_hal_cpu_block;
    hash_hal_build_sha256_abc_block(block);
    if (mode == HAL_HASH_MODE_DMA) {
        sys_cache_data_clean_by_addr(block, HASH_HAL_BLOCK_BYTES);
        source_phys = im_mmio_virt_to_phys(block);
        if (source_phys == 0U) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    (void)memset(&handle, 0, sizeof(handle));
    (void)memset(&config, 0, sizeof(config));
    config.instance = HASH;
    config.alg = HAL_HASH_ALG_SHA256;
    config.mode = mode;
    config.dma_source_phys_addr = source_phys;

    ret = hal_hash_init(&handle, &config);
    if (ret != IM_OK) {
        return ret;
    }
    initialized = true;

    callback_type = (mode == HAL_HASH_MODE_DMA) ?
                    HAL_HASH_CALLBACK_DMA_DONE :
                    HAL_HASH_CALLBACK_CPU_DONE;
    ret = hal_hash_callback_register(&handle, callback_type, hash_hal_callback);
    if (ret == IM_OK) {
        ret = sys_irq_request((uint32_t)IRQ_HASH,
                             hash_hal_irq_entry,
                             "hash_hal_example",
                             &handle);
        irq_requested = (ret == IM_OK);
    }
    if (ret == IM_OK) {
        ret = sys_irq_enable((uint32_t)IRQ_HASH);
        irq_enabled = (ret == IM_OK);
    }
    if (ret == IM_OK) {
        ret = hal_hash_round_start(&handle);
    }

    s_hash_hal_done = false;
    s_hash_hal_status = IM_ERR_NOT_READY;
    if (ret == IM_OK) {
        if (mode == HAL_HASH_MODE_DMA) {
            ret = hal_hash_dma_segment_start(&handle,
                                             HASH_HAL_BLOCK_WORDS,
                                             HASH_HAL_DMA_BLOCKS);
        } else {
            ret = hal_hash_cpu_block_start(
                &handle,
                (const uint32_t *)(const void *)block,
                HASH_HAL_BLOCK_WORDS);
        }
    }
    if (ret == IM_OK) {
        ret = hash_hal_wait_done();
    }
    if (ret == IM_OK) {
        ret = hal_hash_digest_read(&handle,
                                   digest_words,
                                   HASH_HAL_DIGEST_WORDS);
    }
    if (ret == IM_OK) {
        hash_hal_words_to_digest(digest_words, HASH_HAL_DIGEST_WORDS, digest);
        if (memcmp(digest, s_hash_hal_sha256_abc,
                   HAL_HASH_SHA256_DIGEST_SIZE) != 0) {
            IM_LOGE("HASH HAL example: %s SHA256(abc) mismatch", mode_name);
            ret = IM_ERR_IO;
        }
    }

    if (irq_enabled) {
        const error_code_t cleanup_ret = sys_irq_disable((uint32_t)IRQ_HASH);

        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (irq_requested) {
        const error_code_t cleanup_ret = sys_irq_release((uint32_t)IRQ_HASH);

        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (initialized) {
        if (ret != IM_OK) {
            (void)hal_hash_abort(&handle);
        }
        {
            const error_code_t cleanup_ret = hal_hash_deinit(&handle);

            if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
                ret = cleanup_ret;
            }
        }
    }
    if (ret == IM_OK) {
        IM_LOGI("HASH HAL example: %s SHA256(abc) PASS", mode_name);
    }
    return ret;
}

/**
 * @brief Run the HASH HAL CPU and DMA examples.
 *
 * The function initializes a HASH HAL session, waits for IRQ callback
 * completion, computes SHA-256("abc") through both CPU and DMA paths, compares
 * each digest with the standard vector, and releases the HAL session after
 * each path.
 *
 * @retval IM_OK Both CPU and DMA results match SHA-256("abc").
 * @retval IM_ERR_INVALID_PARAM HASH configuration or DMA physical address is
 *         invalid.
 * @retval IM_ERR_NOT_READY The HASH handle, callback, or required time base is
 *         not ready.
 * @retval IM_ERR_BUSY The static HASH session is already active.
 * @retval IM_ERR_TIMEOUT The completion callback or cleanup operation times
 *         out.
 * @retval IM_ERR_HARDWARE IRQ completion status is inconsistent with the
 *         active transfer mode.
 * @retval IM_ERR_IO The generated digest does not match the expected vector.
 * @return Other errors are propagated from HASH HAL, IRQ, cache, or cleanup
 *         operations.
 * @note Call from task context with HASH IRQ and the SDK time base available.
 *       The example uses static HAL, IRQ, and buffer state and must not be
 *       invoked concurrently or re-entrantly.
 */
error_code_t hash_hal_example_run(void)
{
    uint8_t digest[HAL_HASH_SHA256_DIGEST_SIZE];
    error_code_t ret;

    (void)memset(digest, 0, sizeof(digest));
    ret = hash_hal_run_mode(HAL_HASH_MODE_CPU, digest);
    if (ret != IM_OK) {
        IM_LOGE("HASH HAL example: CPU path failed ret=%d", (int)ret);
        return ret;
    }

    (void)memset(digest, 0, sizeof(digest));
    ret = hash_hal_run_mode(HAL_HASH_MODE_DMA, digest);
    if (ret != IM_OK) {
        IM_LOGE("HASH HAL example: DMA path failed ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("HASH HAL example: PASS");
    return IM_OK;
}
