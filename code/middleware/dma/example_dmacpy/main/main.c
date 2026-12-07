/**
 * @file main.c
 * @brief IM DMA memcpy service example.
 *
 * Runs on the V1 core and exercises the blocking thread-safe im_dmacpy service:
 *  - normal aligned copy and content verification;
 *  - misaligned input rejection;
 *  - repeated copies to exercise channel pool reuse;
 *  - deinitialization.
 *
 * Caller data-buffer cache maintenance is performed inside im_dmacpy, so the
 * example reads the destination directly after the call returns.
 */
#include "im_cache.h"
#include "im_dmacpy.h"
#include "im_log.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** @brief Transfer size in bytes, cache-line aligned. */
#define EXAMPLE_DMACPY_SIZE     4096U
/** @brief Number of repeated copies through the channel pool. */
#define EXAMPLE_DMACPY_ROUNDS   8U

static uint8_t s_example_dmacpy_src[EXAMPLE_DMACPY_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_example_dmacpy_dst[EXAMPLE_DMACPY_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

static void example_dmacpy_fill_src(uint32_t pattern)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_DMACPY_SIZE; index++) {
        s_example_dmacpy_src[index] =
            (uint8_t)((index * 17U) ^ pattern ^ (index >> 3U));
    }
}

static error_code_t example_dmacpy_verify(uint32_t round)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_DMACPY_SIZE; index++) {
        if (s_example_dmacpy_dst[index] != s_example_dmacpy_src[index]) {
            IM_LOGE("im dmacpy mismatch round=%lu index=%lu src=0x%02x dst=0x%02x",
                    (unsigned long)round,
                    (unsigned long)index,
                    (unsigned int)s_example_dmacpy_src[index],
                    (unsigned int)s_example_dmacpy_dst[index]);
            return IM_ERR_IO;
        }
    }

    return IM_OK;
}

static error_code_t example_dmacpy_run_copies(void)
{
    uint32_t round;
    void *copy_ret;

    for (round = 0U; round < EXAMPLE_DMACPY_ROUNDS; round++) {
        example_dmacpy_fill_src(round);
        (void)memset(s_example_dmacpy_dst, 0, EXAMPLE_DMACPY_SIZE);

        copy_ret = im_dmacpy(s_example_dmacpy_dst,
                             s_example_dmacpy_src,
                             EXAMPLE_DMACPY_SIZE);
        if (copy_ret != s_example_dmacpy_dst) {
            IM_LOGE("im dmacpy copy failed round=%lu", (unsigned long)round);
            return IM_ERR_IO;
        }
        if (example_dmacpy_verify(round) != IM_OK) {
            return IM_ERR_IO;
        }
    }

    return IM_OK;
}

static error_code_t example_dmacpy_run_alignment_reject(void)
{
    void *copy_ret;

    /*
     * im_dmacpy requires dest/src/len to be cache-line aligned. A misaligned
     * destination must be rejected with NULL and must not touch the buffer.
     */
    copy_ret = im_dmacpy(s_example_dmacpy_dst + 1U,
                         s_example_dmacpy_src + 1U,
                         EXAMPLE_DMACPY_SIZE);
    if (copy_ret != NULL) {
        IM_LOGE("im dmacpy accepted a misaligned buffer");
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

int main(void)
{
    error_code_t deinit_ret;
    error_code_t ret;

    IM_LOGI("---------------- im dmacpy ----------------");

    ret = im_dmacpy_init();
    if (ret != IM_OK) {
        IM_LOGE("im_dmacpy_init failed, ret=%d", (int)ret);
        return (int)ret;
    }

    IM_LOGI("im dmacpy normal copy test start");
    ret = example_dmacpy_run_copies();
    if (ret == IM_OK) {
        IM_LOGI("im dmacpy normal copy success, rounds=%lu",
                (unsigned long)EXAMPLE_DMACPY_ROUNDS);
        IM_LOGI("im dmacpy misaligned address test start (expected alignment error)");
        ret = example_dmacpy_run_alignment_reject();
    }

    deinit_ret = im_dmacpy_deinit();
    if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
        IM_LOGE("im_dmacpy_deinit failed, ret=%d", (int)deinit_ret);
        ret = deinit_ret;
    }

    if (ret != IM_OK) {
        IM_LOGE("im dmacpy example failed, ret=%d", (int)ret);
    } else {
        IM_LOGI("im dmacpy example success");
    }

    return (int)ret;
}
