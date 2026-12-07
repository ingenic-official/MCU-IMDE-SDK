/**
 * @file ll_hash.h
 * @brief Inline low-level helpers for the G32S10 HASH register block.
 * @note LL helpers access the HASH register block supplied by hashx and do not
 *       validate field values.
 * @note Read-modify-write helpers do not provide concurrency protection.
 *       Callers must serialize HASH control and interrupt-enable register access.
 */
#ifndef LL_HASH_H
#define LL_HASH_H

#include "hash_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @name Instance helpers
 *  @{ */
/**
 * @brief Check whether a HASH register block pointer is supported by this SoC.
 * @param hashx HASH register block pointer.
 * @return true when hashx is a supported HASH instance, otherwise false.
 */
static inline bool ll_hash_is_supported_instance(const hash_regs_t *hashx)
{
    return hashx == HASH;
}
/** @} */

/** @name HSCR(0x0000) control helpers
 *  @{ */
/**
 * @brief Configure HSDO words as little-endian byte order.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_set_output_little_endian(hash_regs_t *hashx)
{
    hashx->hscr |= HASH_HSCR_DORVS_MASK;
}

/**
 * @brief Configure HSDO words as big-endian byte order.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_set_output_big_endian(hash_regs_t *hashx)
{
    hashx->hscr &= ~HASH_HSCR_DORVS_MASK;
}

/**
 * @brief Configure HSDI words as big-endian byte order.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_set_input_big_endian(hash_regs_t *hashx)
{
    hashx->hscr |= HASH_HSCR_DIRVS_MASK;
}

/**
 * @brief Configure HSDI words as little-endian byte order.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_set_input_little_endian(hash_regs_t *hashx)
{
    hashx->hscr &= ~HASH_HSCR_DIRVS_MASK;
}

/**
 * @brief Start HASH internal DMA transfer.
 * @param hashx HASH register block pointer.
 * @note This helper only sets HSCR.DMAS. Callers must enable DMA mode, program
 *       HSBNUM, HSSA, and HSTC, and handle cache maintenance before starting
 *       the transfer.
 * @note HSCR.DMAS is cleared by hardware automatically and reads as 0.
 */
static inline void ll_hash_start_dma_transfer(hash_regs_t *hashx)
{
    hashx->hscr |= HASH_HSCR_DMAS_MASK;
}

/**
 * @brief Enable HASH DMA mode selection.
 * @param hashx HASH register block pointer.
 * @note This bit only selects the HASH DMA path; it does not start a DMA transfer.
 */
static inline void ll_hash_enable_dma(hash_regs_t *hashx)
{
    hashx->hscr |= HASH_HSCR_DMAE_MASK;
}

/**
 * @brief Disable HASH DMA mode selection.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_disable_dma(hash_regs_t *hashx)
{
    hashx->hscr &= ~HASH_HSCR_DMAE_MASK;
}

/**
 * @brief Set HSCR.INIT to start a new HASH operation.
 * @param hashx HASH register block pointer.
 * @note HSCR.INIT is cleared by hardware automatically and reads as 0.
 */
static inline void ll_hash_start_new_round(hash_regs_t *hashx)
{
    hashx->hscr |= HASH_HSCR_INIT_MASK;
}

/**
 * @brief Program the HASH algorithm selection field.
 * @param hashx HASH register block pointer.
 * @param alg_sel HSCR.SEL field value; use HASH_HSCR_SEL_MD5 through
 *        HASH_HSCR_SEL_SHA512.
 * @note LL does not validate alg_sel. Callers must not pass reserved values
 *       0x6 or 0x7.
 */
static inline void ll_hash_set_algorithm(hash_regs_t *hashx, hash_hscr_sel_t alg_sel)
{
    hashx->hscr = im_field_write_32(hashx->hscr,
                                    HASH_HSCR_SEL_MASK,
                                    HASH_HSCR_SEL_SHIFT,
                                    (uint32_t)alg_sel);
}

/**
 * @brief Enable the HASH controller.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_enable(hash_regs_t *hashx)
{
    hashx->hscr |= HASH_HSCR_EN_MASK;
}

/**
 * @brief Disable the HASH controller.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_disable(hash_regs_t *hashx)
{
    hashx->hscr &= ~HASH_HSCR_EN_MASK;
}
/** @} */

/** @name HSSR(0x0004) status helpers
 *  @{ */
/**
 * @brief Read valid HASH status flags.
 * @param hashx HASH register block pointer.
 * @return HSSR status value masked by HASH_HSSR_DONE_MASK.
 */
static inline uint32_t ll_hash_get_status(const hash_regs_t *hashx)
{
    return hashx->hssr & HASH_HSSR_DONE_MASK;
}

/**
 * @brief Clear HASH status flags that are cleared by writing one.
 * @param hashx HASH register block pointer.
 * @param status_mask HSSR write-one-to-clear mask; only HASH_HSSR_DONE_MASK
 *        bits are written.
 */
static inline void ll_hash_clear_status(hash_regs_t *hashx, uint32_t status_mask)
{
    hashx->hssr = status_mask & HASH_HSSR_DONE_MASK;
}

/**
 * @brief Check whether DMA read done status is set.
 * @param hashx HASH register block pointer.
 * @return true when HSSR.MRD is set, otherwise false.
 */
static inline bool ll_hash_is_mrd_set(const hash_regs_t *hashx)
{
    return (hashx->hssr & HASH_HSSR_MRD_MASK) != 0U;
}

/**
 * @brief Clear DMA read done status.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_clear_mrd(hash_regs_t *hashx)
{
    ll_hash_clear_status(hashx, HASH_HSSR_MRD_MASK);
}

/**
 * @brief Check whether CPU output/read done status is set.
 * @param hashx HASH register block pointer.
 * @return true when HSSR.ORD is set, otherwise false.
 */
static inline bool ll_hash_is_ord_set(const hash_regs_t *hashx)
{
    return (hashx->hssr & HASH_HSSR_ORD_MASK) != 0U;
}

/**
 * @brief Clear CPU output/read done status.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_clear_ord(hash_regs_t *hashx)
{
    ll_hash_clear_status(hashx, HASH_HSSR_ORD_MASK);
}
/** @} */

/** @name HSINTEN(0x0008) interrupt enable helpers
 *  @note These helpers update HSINTEN with read-modify-write operations.
 *        Callers must serialize HASH interrupt-enable register access.
 *  @{ */
/**
 * @brief Enable DMA read-done interrupt.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_enable_mrd_interrupt(hash_regs_t *hashx)
{
    hashx->hsinten |= HASH_HSINTEN_MR_INT_EN_MASK;
}

/**
 * @brief Disable DMA read-done interrupt.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_disable_mrd_interrupt(hash_regs_t *hashx)
{
    hashx->hsinten &= ~HASH_HSINTEN_MR_INT_EN_MASK;
}

/**
 * @brief Enable CPU output/read-done interrupt.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_enable_ord_interrupt(hash_regs_t *hashx)
{
    hashx->hsinten |= HASH_HSINTEN_OR_INT_EN_MASK;
}

/**
 * @brief Disable CPU output/read-done interrupt.
 * @param hashx HASH register block pointer.
 */
static inline void ll_hash_disable_ord_interrupt(hash_regs_t *hashx)
{
    hashx->hsinten &= ~HASH_HSINTEN_OR_INT_EN_MASK;
}
/** @} */

/** @name HSSA(0x000C), HSTC(0x0010), and HSBNUM(0x0014) DMA parameter helpers
 *  @{ */
/**
 * @brief Set HASH DMA source physical address.
 * @param hashx HASH register block pointer.
 * @param src_phys_addr Source physical address used by HSSA.
 */
static inline void ll_hash_set_dma_source_addr(hash_regs_t *hashx, uint32_t src_phys_addr)
{
    hashx->hssa = src_phys_addr;
}

/**
 * @brief Set HASH single DMA transfer word count.
 * @param hashx HASH register block pointer.
 * @note The count unit is one 32-bit word and applies to the current HSSA
 *       source address. Program HSSA before HSTC for the same DMA segment.
 * @param word_count Number of 32-bit words transferred under current HSSA.
 */
static inline void ll_hash_set_dma_transfer_words(hash_regs_t *hashx, uint32_t word_count)
{
    hashx->hstc = word_count;
}

/**
 * @brief Set HASH DMA block count.
 * @param hashx HASH register block pointer.
 * @note The register manual defines one DMA block as 512 bits. For SHA384 and
 *       SHA512, block_count must be even because one algorithm block is 1024 bits.
 * @param block_count Number of 512-bit blocks transferred in DMA mode.
 */
static inline void ll_hash_set_dma_block_count(hash_regs_t *hashx, uint32_t block_count)
{
    hashx->hsbnum = block_count;
}
/** @} */

/** @name HSDI(0x0018) and HSDO(0x001C) data helpers
 *  @{ */
/**
 * @brief Write one 32-bit input word to the HASH data input register.
 * @param hashx HASH register block pointer.
 * @note This helper does not check DMAE. Call this function only after HASH is
 *       enabled, DMA mode is disabled, and a new round has been started with
 *       ll_hash_start_new_round(hashx).
 * @param word Input word to write to HSDI.
 */
static inline void ll_hash_write_data(hash_regs_t *hashx, uint32_t word)
{
    hashx->hsdi = word;
}

/**
 * @brief Read one 32-bit digest word from the HASH data output register.
 * @param hashx HASH register block pointer.
 * @note In CPU mode, call this function only after ll_hash_is_ord_set(hashx)
 *       returns true. In DMA mode, call it only after ll_hash_is_mrd_set(hashx)
 *       returns true. Otherwise, the returned value is invalid.
 * @note Callers must read the digest word count required by the selected
 *       algorithm: MD5 128 bits/4 words, SHA1 160 bits/5 words,
 *       SHA224 224 bits/7 words, SHA256 256 bits/8 words,
 *       SHA384 384 bits/12 words, SHA512 512 bits/16 words.
 * @return One valid HSDO output word.
 */
static inline uint32_t ll_hash_read_digest_word(const hash_regs_t *hashx)
{
    return hashx->hsdo;
}
/** @} */

/** @name HSCG(0x0020) clock gate helpers
 *  @{ */
/**
 * @brief Enable HASH clock gate.
 * @param hashx HASH register block pointer.
 * @note HSCG is write-only; this helper writes CLK_EN value 1.
 */
static inline void ll_hash_enable_clock_gate(hash_regs_t *hashx)
{
    hashx->hscg = (uint32_t)HASH_HSCG_CLK_GATE_ENABLE;
}

/**
 * @brief Disable HASH clock gate.
 * @param hashx HASH register block pointer.
 * @note HSCG is write-only; this helper writes CLK_EN value 0.
 */
static inline void ll_hash_disable_clock_gate(hash_regs_t *hashx)
{
    hashx->hscg = (uint32_t)HASH_HSCG_CLK_GATE_DISABLE;
}
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* LL_HASH_H */
