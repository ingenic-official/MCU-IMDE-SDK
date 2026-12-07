/**
 * @file ll_aes.h
 * @brief Inline low-level helpers for the G32S10 AES register block.
 */
#ifndef LL_AES_H
#define LL_AES_H

#include "aes_regs.h"
#include "im_field.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to the supported AES instance.
 * @param aesx AES register block pointer.
 * @return true when @p aesx is the known AES instance, otherwise false.
 */
static inline bool ll_aes_is_instance(const aes_regs_t *aesx)
{
    return aesx == AES;
}

/**
 * @brief Configure page size field.
 * @param aesx AES register block pointer.
 * @param page_size Page size value.
 */
static inline void ll_aes_set_page_size(aes_regs_t *aesx, aes_ascr_page_size_t page_size)
{
    aesx->ascr = im_field_write_32(aesx->ascr, AES_ASCR_PS_MASK, AES_ASCR_PS_SHIFT, page_size);
}

/**
 * @brief Clear EFUSE key/chip-id state.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_clear_efuse_key(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_EKEY_CLR_MASK;
}

/**
 * @brief Select EFUSE key as AES key source.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_use_efuse_key(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_EKEY_USE_MASK;
}

/**
 * @brief Select software key FIFO as AES key source.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_use_software_key(aes_regs_t *aesx)
{
    aesx->ascr &= ~AES_ASCR_EKEY_USE_MASK;
}

/**
 * @brief Enable chip-id fusion.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable_id_fusion(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_ID_FUSION_MASK;
}

/**
 * @brief Disable chip-id fusion.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable_id_fusion(aes_regs_t *aesx)
{
    aesx->ascr &= ~AES_ASCR_ID_FUSION_MASK;
}

/**
 * @brief Configure EFUSE key mode.
 * @param aesx AES register block pointer.
 * @param mode EFUSE key mode value.
 */
static inline void ll_aes_set_efuse_key_mode(aes_regs_t *aesx, aes_ascr_efuse_key_mode_t mode)
{
    aesx->ascr = im_field_write_32(aesx->ascr, AES_ASCR_EKEY_MODE_MASK,
                                   AES_ASCR_EKEY_MODE_SHIFT, mode);
}

/**
 * @brief Start EFUSE chip-id read.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_start_efuse_id_read(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_EID_RD_MASK;
}

/**
 * @brief Start EFUSE user-key read.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_start_efuse_key_read(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_EKEY_RD_MASK;
}

/**
 * @brief Configure output data endian value.
 * @param aesx AES register block pointer.
 * @param endian Endian value, use AES_ENDIAN_*.
 */
static inline void ll_aes_set_output_endian(aes_regs_t *aesx, aes_endian_t endian)
{
    aesx->ascr = im_field_write_32(aesx->ascr, AES_ASCR_DOUT_ENDIAN_MASK,
                                   AES_ASCR_DOUT_ENDIAN_SHIFT, endian);
}

/**
 * @brief Read output data endian field.
 * @param aesx AES register block pointer.
 * @return Output endian value.
 */
static inline aes_endian_t ll_aes_get_output_endian(const aes_regs_t *aesx)
{
    return (aes_endian_t)im_field_read_32(aesx->ascr, AES_ASCR_DOUT_ENDIAN_MASK,
                                          AES_ASCR_DOUT_ENDIAN_SHIFT);
}

/**
 * @brief Configure input data endian value.
 * @param aesx AES register block pointer.
 * @param endian Endian value, use AES_ENDIAN_*.
 */
static inline void ll_aes_set_input_endian(aes_regs_t *aesx, aes_endian_t endian)
{
    aesx->ascr = im_field_write_32(aesx->ascr, AES_ASCR_DIN_ENDIAN_MASK,
                                   AES_ASCR_DIN_ENDIAN_SHIFT, endian);
}

/**
 * @brief Read input data endian field.
 * @param aesx AES register block pointer.
 * @return Input endian value.
 */
static inline aes_endian_t ll_aes_get_input_endian(const aes_regs_t *aesx)
{
    return (aes_endian_t)im_field_read_32(aesx->ascr, AES_ASCR_DIN_ENDIAN_MASK,
                                          AES_ASCR_DIN_ENDIAN_SHIFT);
}

/**
 * @brief Clear IV, key, input data, and output data inside AES hardware.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_clear(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_CLR_MASK;
}

/**
 * @brief Start DMA mode AES processing.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_start_dma(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_DMAS_MASK;
}

/**
 * @brief Enable DMA mode.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable_dma(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_DMAE_MASK;
}

/**
 * @brief Disable DMA mode.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable_dma(aes_regs_t *aesx)
{
    aesx->ascr &= ~AES_ASCR_DMAE_MASK;
}

/**
 * @brief Configure AES key length.
 * @param aesx AES register block pointer.
 * @param key_len Key length value, use AES_ASCR_KEYL_*.
 */
static inline void ll_aes_set_key_length(aes_regs_t *aesx, aes_ascr_key_length_t key_len)
{
    aesx->ascr = im_field_write_32(aesx->ascr, AES_ASCR_KEYL_MASK, AES_ASCR_KEYL_SHIFT, key_len);
}

/**
 * @brief Read AES key length field.
 * @param aesx AES register block pointer.
 * @return Key length value.
 */
static inline aes_ascr_key_length_t ll_aes_get_key_length(const aes_regs_t *aesx)
{
    return (aes_ascr_key_length_t)im_field_read_32(aesx->ascr, AES_ASCR_KEYL_MASK,
                                                   AES_ASCR_KEYL_SHIFT);
}

/**
 * @brief Configure AES ECB/CBC mode.
 * @param aesx AES register block pointer.
 * @param mode Mode value, use AES_ASCR_MODE_*.
 */
static inline void ll_aes_set_mode(aes_regs_t *aesx, aes_ascr_mode_t mode)
{
    aesx->ascr = im_field_write_32(aesx->ascr, AES_ASCR_MODE_MASK, AES_ASCR_MODE_SHIFT, mode);
}

/**
 * @brief Read AES ECB/CBC mode field.
 * @param aesx AES register block pointer.
 * @return Mode value.
 */
static inline aes_ascr_mode_t ll_aes_get_mode(const aes_regs_t *aesx)
{
    return (aes_ascr_mode_t)im_field_read_32(aesx->ascr, AES_ASCR_MODE_MASK,
                                             AES_ASCR_MODE_SHIFT);
}

/**
 * @brief Select AES encryption.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_select_encrypt(aes_regs_t *aesx)
{
    aesx->ascr &= ~AES_ASCR_DECE_MASK;
}

/**
 * @brief Select AES decryption.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_select_decrypt(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_DECE_MASK;
}

/**
 * @brief Start CPU mode AES processing.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_start_cpu(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_AESS_MASK;
}

/**
 * @brief Start key expansion.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_start_key_expansion(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_KEYS_MASK;
}

/**
 * @brief Initialize CBC IV from ASIV register FIFO content.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_init_iv(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_INIT_IV_MASK;
}

/**
 * @brief Enable the AES module.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable(aes_regs_t *aesx)
{
    aesx->ascr |= AES_ASCR_EN_MASK;
}

/**
 * @brief Disable the AES module.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable(aes_regs_t *aesx)
{
    aesx->ascr &= ~AES_ASCR_EN_MASK;
}

/**
 * @brief Check whether EFUSE key reset is done.
 * @param aesx AES register block pointer.
 * @return true when EFUSE key reset done status is set, otherwise false.
 */
static inline bool ll_aes_is_efuse_key_reset_done(const aes_regs_t *aesx)
{
    return (aesx->assr & AES_ASSR_EKEY_RSTD_MASK) != 0U;
}

/**
 * @brief Check whether EFUSE chip-id read is done.
 * @param aesx AES register block pointer.
 * @return true when EFUSE chip-id read done status is set, otherwise false.
 */
static inline bool ll_aes_is_efuse_id_read_done(const aes_regs_t *aesx)
{
    return (aesx->assr & AES_ASSR_EID_RDD_MASK) != 0U;
}

/**
 * @brief Clear EFUSE chip-id read done status.
 * @param aesx AES register block pointer.
 * @note The caller shall call this function only when ASSR.EID_RDD is 1.
 *       Writing 1 clears the status when it is 1; writing 1 when it is 0
 *       sets the status to 1 because the ASSR operation behaves as XOR.
 */
static inline void ll_aes_clear_efuse_id_read_done(aes_regs_t *aesx)
{
    aesx->assr = AES_ASSR_EID_RDD_MASK;
}

/**
 * @brief Check whether EFUSE user-key read is done.
 * @param aesx AES register block pointer.
 * @return true when EFUSE user-key read done status is set, otherwise false.
 */
static inline bool ll_aes_is_efuse_key_read_done(const aes_regs_t *aesx)
{
    return (aesx->assr & AES_ASSR_EKEY_RDD_MASK) != 0U;
}

/**
 * @brief Clear EFUSE user-key read done status.
 * @param aesx AES register block pointer.
 * @note The caller shall call this function only when ASSR.EKEY_RDD is 1.
 *       Writing 1 clears the status when it is 1; writing 1 when it is 0
 *       sets the status to 1 because the ASSR operation behaves as XOR.
 */
static inline void ll_aes_clear_efuse_key_read_done(aes_regs_t *aesx)
{
    aesx->assr = AES_ASSR_EKEY_RDD_MASK;
}

/**
 * @brief Check whether DMA mode AES processing is done.
 * @param aesx AES register block pointer.
 * @return true when DMA mode AES done status is set, otherwise false.
 */
static inline bool ll_aes_is_dma_done(const aes_regs_t *aesx)
{
    return (aesx->assr & AES_ASSR_DMAD_MASK) != 0U;
}

/**
 * @brief Clear DMA mode AES done status.
 * @param aesx AES register block pointer.
 * @note The caller shall call this function only when ASSR.DMAD is 1.
 *       Writing 1 clears the status when it is 1; writing 1 when it is 0
 *       sets the status to 1 because the ASSR operation behaves as XOR.
 */
static inline void ll_aes_clear_dma_done(aes_regs_t *aesx)
{
    aesx->assr = AES_ASSR_DMAD_MASK;
}

/**
 * @brief Check whether CPU mode AES processing is done.
 * @param aesx AES register block pointer.
 * @return true when CPU mode AES done status is set, otherwise false.
 */
static inline bool ll_aes_is_cpu_done(const aes_regs_t *aesx)
{
    return (aesx->assr & AES_ASSR_AESD_MASK) != 0U;
}

/**
 * @brief Clear CPU mode AES done status.
 * @param aesx AES register block pointer.
 * @note The caller shall call this function only when ASSR.AESD is 1.
 *       Writing 1 clears the status when it is 1; writing 1 when it is 0
 *       sets the status to 1 because the ASSR operation behaves as XOR.
 */
static inline void ll_aes_clear_cpu_done(aes_regs_t *aesx)
{
    aesx->assr = AES_ASSR_AESD_MASK;
}

/**
 * @brief Enable EFUSE chip-id read done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable_efuse_id_read_done_irq(aes_regs_t *aesx)
{
    aesx->asinten |= AES_ASINTEN_EIDRD_INT_EN_MASK;
}

/**
 * @brief Disable EFUSE chip-id read done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable_efuse_id_read_done_irq(aes_regs_t *aesx)
{
    aesx->asinten &= ~AES_ASINTEN_EIDRD_INT_EN_MASK;
}

/**
 * @brief Enable EFUSE user-key read done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable_efuse_key_read_done_irq(aes_regs_t *aesx)
{
    aesx->asinten |= AES_ASINTEN_EKEYRD_INT_EN_MASK;
}

/**
 * @brief Disable EFUSE user-key read done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable_efuse_key_read_done_irq(aes_regs_t *aesx)
{
    aesx->asinten &= ~AES_ASINTEN_EKEYRD_INT_EN_MASK;
}

/**
 * @brief Enable DMA-mode AES done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable_dma_done_irq(aes_regs_t *aesx)
{
    aesx->asinten |= AES_ASINTEN_DMA_INT_EN_MASK;
}

/**
 * @brief Disable DMA-mode AES done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable_dma_done_irq(aes_regs_t *aesx)
{
    aesx->asinten &= ~AES_ASINTEN_DMA_INT_EN_MASK;
}

/**
 * @brief Enable CPU-mode AES done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_enable_cpu_done_irq(aes_regs_t *aesx)
{
    aesx->asinten |= AES_ASINTEN_AES_INT_EN_MASK;
}

/**
 * @brief Disable CPU-mode AES done interrupt.
 * @param aesx AES register block pointer.
 */
static inline void ll_aes_disable_cpu_done_irq(aes_regs_t *aesx)
{
    aesx->asinten &= ~AES_ASINTEN_AES_INT_EN_MASK;
}

/**
 * @brief Read enabled AES interrupt status.
 * @param aesx AES register block pointer.
 * @return ASSR status masked by ASINTEN interrupt enable bits.
 * @note EKEY_RSTD has no corresponding ASINTEN enable bit, and hardware changes
 *       to this status bit do not generate an interrupt. Query it separately.
 */
static inline uint32_t ll_aes_get_enabled_irq_status(const aes_regs_t *aesx)
{
    return aesx->assr & aesx->asinten;
}

/**
 * @brief Configure DMA source address.
 * @param aesx AES register block pointer.
 * @param addr DMA source address.
 */
static inline void ll_aes_set_source_addr(aes_regs_t *aesx, uint32_t addr)
{
    aesx->assa = addr;
}

/**
 * @brief Read DMA source address register.
 * @param aesx AES register block pointer.
 * @return DMA source address.
 */
static inline uint32_t ll_aes_get_source_addr(const aes_regs_t *aesx)
{
    return aesx->assa;
}

/**
 * @brief Configure DMA source transfer count.
 * @param aesx AES register block pointer.
 * @param words Transfer count, unit is 32-bit word.
 */
static inline void ll_aes_set_source_transfer_count(aes_regs_t *aesx, uint32_t words)
{
    aesx->asstc = words;
}

/**
 * @brief Read DMA source transfer count register.
 * @param aesx AES register block pointer.
 * @return DMA source transfer count.
 */
static inline uint32_t ll_aes_get_source_transfer_count(const aes_regs_t *aesx)
{
    return aesx->asstc;
}

/**
 * @brief Configure DMA destination address.
 * @param aesx AES register block pointer.
 * @param addr DMA destination address.
 */
static inline void ll_aes_set_destination_addr(aes_regs_t *aesx, uint32_t addr)
{
    aesx->asda = addr;
}

/**
 * @brief Read DMA destination address register.
 * @param aesx AES register block pointer.
 * @return DMA destination address.
 */
static inline uint32_t ll_aes_get_destination_addr(const aes_regs_t *aesx)
{
    return aesx->asda;
}

/**
 * @brief Configure DMA destination transfer count.
 * @param aesx AES register block pointer.
 * @param words Transfer count, unit is 32-bit word.
 */
static inline void ll_aes_set_destination_transfer_count(aes_regs_t *aesx, uint32_t words)
{
    aesx->asdtc = words;
}

/**
 * @brief Read DMA destination transfer count register.
 * @param aesx AES register block pointer.
 * @return DMA destination transfer count.
 */
static inline uint32_t ll_aes_get_destination_transfer_count(const aes_regs_t *aesx)
{
    return aesx->asdtc;
}

/**
 * @brief Configure AES block count.
 * @param aesx AES register block pointer.
 * @param blocks Block count, unit is 128-bit AES block.
 * @note AES data block size is always 128-bit, including AES-192 key mode.
 *       Pad the unaligned tail of DIN with zeros to a 128-bit boundary.
 */
static inline void ll_aes_set_block_count(aes_regs_t *aesx, uint32_t blocks)
{
    aesx->asbnum = blocks;
}

/**
 * @brief Read AES block count register.
 * @param aesx AES register block pointer.
 * @return AES block count.
 */
static inline uint32_t ll_aes_get_block_count(const aes_regs_t *aesx)
{
    return aesx->asbnum;
}

/**
 * @brief Write one CPU-mode input data word.
 * @param aesx AES register block pointer.
 * @param word Input data word.
 */
static inline void ll_aes_write_data_input(aes_regs_t *aesx, uint32_t word)
{
    aesx->asdi = word;
}

/**
 * @brief Read one CPU-mode output data word.
 * @param aesx AES register block pointer.
 * @return Output data word.
 */
static inline uint32_t ll_aes_read_data_output(const aes_regs_t *aesx)
{
    return aesx->asdo;
}

/**
 * @brief Write one key word.
 * @param aesx AES register block pointer.
 * @param word Key word.
 */
static inline void ll_aes_write_key(aes_regs_t *aesx, uint32_t word)
{
    aesx->asky = word;
}

/**
 * @brief Write one IV word.
 * @param aesx AES register block pointer.
 * @param word IV word.
 */
static inline void ll_aes_write_iv(aes_regs_t *aesx, uint32_t word)
{
    aesx->asiv = word;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_AES_H */
