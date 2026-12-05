/**
 * @file ll_msc.h
 * @brief Inline low-level helpers for the G32S10 MSC register block.
 * @note These LL helpers only perform direct register access or simple bit
 *       packing. They do not validate arguments, serialize command sequences,
 *       or protect reserved bits for full-register writes.
 */
#ifndef LL_MSC_H
#define LL_MSC_H

#include "im_field.h"
#include "im_mmio.h"
#include "msc_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer selects MSC0 or MSC1.
 * @param mscx MSC register block pointer to test.
 * @return true for MSC0 or MSC1, false for any other pointer.
 */
static inline bool ll_msc_is_instance(const msc_regs_t *mscx)
{
    return (mscx == MSC0) || (mscx == MSC1);
}

/**
 * @brief Write an 8-bit MSC register by byte offset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param offset Byte offset within msc_regs_t for an 8-bit accessible register.
 * @param value Raw byte. The caller must follow the target register access
 *        semantics, including reserved bits, read-only fields, and W1C/W1S bits.
 * @note This raw-offset helper is intended for bring-up, debug, or register
 *       tables. Prefer named field helpers in normal driver code.
 */
static inline void ll_msc_reg8_write(msc_regs_t *mscx, uint32_t offset, uint8_t value)
{
    im_mmio_write_8((uintptr_t)mscx + offset, value);
}

/**
 * @brief Read an 8-bit MSC register by byte offset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param offset Byte offset within msc_regs_t for an 8-bit accessible register.
 * @return Raw byte read from the selected register offset.
 * @note This raw-offset helper is intended for bring-up, debug, or register
 *       tables. Prefer named field helpers in normal driver code.
 */
static inline uint8_t ll_msc_reg8_read(const msc_regs_t *mscx, uint32_t offset)
{
    return im_mmio_read_8((uintptr_t)mscx + offset);
}

/**
 * @brief Write a 16-bit MSC register by byte offset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param offset Halfword-aligned byte offset within msc_regs_t.
 * @param value Raw halfword. The caller must follow the target register access
 *        semantics, including reserved bits, read-only fields, and W1C/W1S bits.
 * @note This raw-offset helper is intended for bring-up, debug, or register
 *       tables. Prefer named field helpers in normal driver code.
 */
static inline void ll_msc_reg16_write(msc_regs_t *mscx, uint32_t offset, uint16_t value)
{
    im_mmio_write_16((uintptr_t)mscx + offset, value);
}

/**
 * @brief Read a 16-bit MSC register by byte offset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param offset Halfword-aligned byte offset within msc_regs_t.
 * @return Raw halfword read from the selected register offset.
 * @note This raw-offset helper is intended for bring-up, debug, or register
 *       tables. Prefer named field helpers in normal driver code.
 */
static inline uint16_t ll_msc_reg16_read(const msc_regs_t *mscx, uint32_t offset)
{
    return im_mmio_read_16((uintptr_t)mscx + offset);
}

/**
 * @brief Write a 32-bit MSC register by byte offset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param offset Word-aligned byte offset within msc_regs_t.
 * @param value Raw word. The caller must follow the target register access
 *        semantics, including reserved bits, read-only fields, and W1C/W1S bits.
 * @note This raw-offset helper is intended for bring-up, debug, or register
 *       tables. Prefer named field helpers in normal driver code.
 */
static inline void ll_msc_reg32_write(msc_regs_t *mscx, uint32_t offset, uint32_t value)
{
    im_mmio_write_32((uintptr_t)mscx + offset, value);
}

/**
 * @brief Read a 32-bit MSC register by byte offset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param offset Word-aligned byte offset within msc_regs_t.
 * @return Raw word read from the selected register offset.
 * @note This raw-offset helper is intended for bring-up, debug, or register
 *       tables. Prefer named field helpers in normal driver code.
 */
static inline uint32_t ll_msc_reg32_read(const msc_regs_t *mscx, uint32_t offset)
{
    return im_mmio_read_32((uintptr_t)mscx + offset);
}

/**
 * @brief Set the SDMA buffer address in SDMASA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param address System memory address consumed by the SDMA engine. The caller
 *        must supply an address aligned as required by the selected transfer.
 * @note SDMASA_R is an SDMA address only when Host Version 4 mode is disabled.
 *       In Host Version 4 mode, use ll_msc_32bit_block_count_set().
 */
static inline void ll_msc_sdma_address_set(msc_regs_t *mscx, uint32_t address)
{
    mscx->sdmasa_r = address;
}

/**
 * @brief Return the SDMA buffer address from SDMASA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return SDMA system address programmed in SDMASA_R.
 * @note SDMASA_R is an SDMA address only when Host Version 4 mode is disabled.
 *       In Host Version 4 mode, use ll_msc_32bit_block_count_get().
 */
static inline uint32_t ll_msc_sdma_address_get(const msc_regs_t *mscx)
{
    return mscx->sdmasa_r;
}

/**
 * @brief Set the Host Version 4 32-bit block count in SDMASA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param block_count 32-bit block count for Host Version 4 mode. Use a nonzero
 *        value when selecting the 32-bit block count path.
 * @note SDMASA_R is redefined as BLOCKCNT_SDMASA when HOST_CTRL2_R.HOST_V4_EN
 *       is set. To select this 32-bit block count, BLOCKCOUNT_R should be 0.
 */
static inline void ll_msc_32bit_block_count_set(msc_regs_t *mscx, uint32_t block_count)
{
    mscx->sdmasa_r = block_count;
}

/**
 * @brief Return the Host Version 4 32-bit block count from SDMASA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return 32-bit block count from SDMASA_R in Host Version 4 mode.
 * @note SDMASA_R is redefined as BLOCKCNT_SDMASA when HOST_CTRL2_R.HOST_V4_EN
 *       is set. During an active transfer, hardware may return an invalid value.
 */
static inline uint32_t ll_msc_32bit_block_count_get(const msc_regs_t *mscx)
{
    return mscx->sdmasa_r;
}

/**
 * @brief Set the SDMA buffer boundary size.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param boundary SDMA buffer boundary selector.
 * @note During SDMA transfers, hardware waits at each programmed boundary and
 *       raises DMA_INT so software can update SDMASA_R.
 */
static inline void ll_msc_sdma_buffer_boundary_set(msc_regs_t *mscx,
                                                   msc_sdma_boundary_t boundary)
{
    im_mmio_field_write_16((uintptr_t)&mscx->blocksize_r,
                           MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_MASK,
                           MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_SHIFT,
                           boundary);
}

/**
 * @brief Return BLOCKSIZE_R.SDMA_BUF_BDARY.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Selected SDMA buffer boundary size.
 */
static inline msc_sdma_boundary_t ll_msc_sdma_buffer_boundary_get(const msc_regs_t *mscx)
{
    return (msc_sdma_boundary_t)im_mmio_field_read_16((uintptr_t)&mscx->blocksize_r,
                                                      MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_MASK,
                                                      MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_SHIFT);
}

/**
 * @brief Set the transfer block length in BLOCKSIZE_R.XFER_BLOCK_SIZE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param block_size Block length field value, 0 through 0x800 bytes.
 *        0 means no data transfer; data transfer requires a nonzero value.
 *        Memory cards should use 512 bytes.
 */
static inline void ll_msc_block_size_set(msc_regs_t *mscx, uint16_t block_size)
{
    im_mmio_field_write_16((uintptr_t)&mscx->blocksize_r,
                           MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_MASK,
                           MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_SHIFT,
                           block_size);
}

/**
 * @brief Return BLOCKSIZE_R.XFER_BLOCK_SIZE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Block length field value, 0 through 0x800 bytes. 0 means no data
 *         transfer; memory cards should use 512 bytes.
 */
static inline uint16_t ll_msc_block_size_get(const msc_regs_t *mscx)
{
    return im_mmio_field_read_16((uintptr_t)&mscx->blocksize_r,
                                 MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_MASK,
                                 MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_SHIFT);
}

/**
 * @brief Set the transfer block count in BLOCKCOUNT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param block_count Block count, 0 through 0xFFFF blocks; 0 stops count.
 *        In Host v4 mode, 0 can pair with 32-bit block count/SDMASA_R semantics.
 */
static inline void ll_msc_block_count_set(msc_regs_t *mscx, uint16_t block_count)
{
    mscx->blockcount_r = block_count;
}

/**
 * @brief Return the transfer block count from BLOCKCOUNT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Block count, 0 through 0xFFFF blocks; 0 stops count. In Host v4
 *         mode, 0 can pair with 32-bit block count/SDMASA_R semantics.
 */
static inline uint16_t ll_msc_block_count_get(const msc_regs_t *mscx)
{
    return mscx->blockcount_r;
}

/**
 * @brief Set ARGUMENT_R for the next command.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param argument Command argument bits [39:8] from the SD/eMMC command frame.
 */
static inline void ll_msc_argument_set(msc_regs_t *mscx, uint32_t argument)
{
    mscx->argument_r = argument;
}

/**
 * @brief Return the current command argument from ARGUMENT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return 32-bit command argument currently latched in ARGUMENT_R.
 */
static inline uint32_t ll_msc_argument_get(const msc_regs_t *mscx)
{
    return mscx->argument_r;
}

/**
 * @brief Write the complete transfer-mode word to XFER_MODE_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param mode Complete XFER_MODE_R bitmap. Preserve reserved and unrelated bits
 *        when composing this value.
 */
static inline void ll_msc_transfer_mode_set(msc_regs_t *mscx, uint16_t mode)
{
    mscx->xfer_mode_r = mode;
}

/**
 * @brief Return the current transfer-mode word from XFER_MODE_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return XFER_MODE_R bitmap used by command issue.
 */
static inline uint16_t ll_msc_transfer_mode_get(const msc_regs_t *mscx)
{
    return mscx->xfer_mode_r;
}

/**
 * @brief Build XFER_MODE_R control bits without touching hardware.
 * @param response_interrupt_disable true to suppress command-complete interrupt.
 * @param response_error_check true to let hardware check R1/R5 response error bits.
 * @param response_check_type R1/R5 selector for hardware response error checking.
 * @param multi_block true for multi-block transfers, false for a single block.
 * @param read_direction true for card-to-host data, false for host-to-card data.
 * @param auto_command Automatic command selector for multi-block transfers.
 * @param block_count_enable true to stop the transfer after BLOCKCOUNT_R blocks.
 * @param dma_enable true to start the selected DMA engine with the command.
 * @note Response error checking is only valid for R1/R5 responses and should
 *       not be enabled for tuning commands.
 * @return XFER_MODE_R bitmap for ll_msc_transfer_mode_set().
 */
static inline uint16_t ll_msc_transfer_mode_make(bool response_interrupt_disable,
                                                 bool response_error_check,
                                                 msc_response_check_type_t response_check_type,
                                                 bool multi_block,
                                                 bool read_direction,
                                                 msc_auto_command_t auto_command,
                                                 bool block_count_enable,
                                                 bool dma_enable)
{
    uint16_t mode = 0U;

    mode |= response_interrupt_disable ? MSC_XFER_MODE_R_RESP_INT_DIS_MASK : 0U;
    mode |= response_error_check ? MSC_XFER_MODE_R_RESP_ERR_CHK_EN_MASK : 0U;
    mode |= (uint16_t)(((uint16_t)response_check_type << MSC_XFER_MODE_R_RESP_TYPE_SHIFT) &
                       MSC_XFER_MODE_R_RESP_TYPE_MASK);
    mode |= multi_block ? MSC_XFER_MODE_R_MULTI_BLK_SEL_MASK : 0U;
    mode |= read_direction ? MSC_XFER_MODE_R_DATA_XFER_DIR_MASK : 0U;
    mode |= (uint16_t)(((uint16_t)auto_command << MSC_XFER_MODE_R_AUTO_CMD_EN_SHIFT) &
                       MSC_XFER_MODE_R_AUTO_CMD_EN_MASK);
    mode |= block_count_enable ? MSC_XFER_MODE_R_BLK_CNT_EN_MASK : 0U;
    mode |= dma_enable ? MSC_XFER_MODE_R_DMA_EN_MASK : 0U;

    return mode;
}

/**
 * @brief Suppress response-complete interrupt by setting XFER_MODE_R.RESP_INT_DIS.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_response_interrupt_disable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r |= MSC_XFER_MODE_R_RESP_INT_DIS_MASK;
}

/**
 * @brief Allow response-complete interrupt by clearing XFER_MODE_R.RESP_INT_DIS.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_response_interrupt_enable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r &= (uint16_t)(~MSC_XFER_MODE_R_RESP_INT_DIS_MASK);
}

/**
 * @brief Check whether XFER_MODE_R.RESP_INT_DIS suppresses response interrupt.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when response interrupt is disabled.
 */
static inline bool ll_msc_is_response_interrupt_disabled(const msc_regs_t *mscx)
{
    return (mscx->xfer_mode_r & MSC_XFER_MODE_R_RESP_INT_DIS_MASK) != 0U;
}

/**
 * @brief Enable R1/R5 response error checking by setting XFER_MODE_R.RESP_ERR_CHK_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_response_error_check_enable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r |= MSC_XFER_MODE_R_RESP_ERR_CHK_EN_MASK;
}

/**
 * @brief Disable response error checking by clearing XFER_MODE_R.RESP_ERR_CHK_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_response_error_check_disable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r &= (uint16_t)(~MSC_XFER_MODE_R_RESP_ERR_CHK_EN_MASK);
}

/**
 * @brief Check whether XFER_MODE_R.RESP_ERR_CHK_EN enables response error checking.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when hardware checks R1/R5 response error bits.
 */
static inline bool ll_msc_is_response_error_check_enabled(const msc_regs_t *mscx)
{
    return (mscx->xfer_mode_r & MSC_XFER_MODE_R_RESP_ERR_CHK_EN_MASK) != 0U;
}

/**
 * @brief Select XFER_MODE_R.RESP_TYPE for response error checking.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param response_check_type R1/R5 selector.
 */
static inline void ll_msc_response_check_type_set(msc_regs_t *mscx,
                                                  msc_response_check_type_t response_check_type)
{
    im_mmio_field_write_16((uintptr_t)&mscx->xfer_mode_r,
                           MSC_XFER_MODE_R_RESP_TYPE_MASK,
                           MSC_XFER_MODE_R_RESP_TYPE_SHIFT,
                           response_check_type);
}

/**
 * @brief Return XFER_MODE_R.RESP_TYPE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return R1/R5 selector used by response error checking.
 */
static inline msc_response_check_type_t ll_msc_response_check_type_get(const msc_regs_t *mscx)
{
    return (msc_response_check_type_t)im_mmio_field_read_16((uintptr_t)&mscx->xfer_mode_r,
                                                            MSC_XFER_MODE_R_RESP_TYPE_MASK,
                                                            MSC_XFER_MODE_R_RESP_TYPE_SHIFT);
}

/**
 * @brief Select multi-block mode by setting XFER_MODE_R.MULTI_BLK_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_multi_block_select(msc_regs_t *mscx)
{
    mscx->xfer_mode_r |= MSC_XFER_MODE_R_MULTI_BLK_SEL_MASK;
}

/**
 * @brief Select single-block mode by clearing XFER_MODE_R.MULTI_BLK_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_single_block_select(msc_regs_t *mscx)
{
    mscx->xfer_mode_r &= (uint16_t)(~MSC_XFER_MODE_R_MULTI_BLK_SEL_MASK);
}

/**
 * @brief Check whether XFER_MODE_R.MULTI_BLK_SEL selects multi-block mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for multi-block mode, false for single-block mode.
 */
static inline bool ll_msc_is_multi_block_selected(const msc_regs_t *mscx)
{
    return (mscx->xfer_mode_r & MSC_XFER_MODE_R_MULTI_BLK_SEL_MASK) != 0U;
}

/**
 * @brief Select card-to-host data by setting XFER_MODE_R.DATA_XFER_DIR.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_to_host_direction_select(msc_regs_t *mscx)
{
    mscx->xfer_mode_r |= MSC_XFER_MODE_R_DATA_XFER_DIR_MASK;
}

/**
 * @brief Select host-to-card or non-data by clearing XFER_MODE_R.DATA_XFER_DIR.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_host_to_card_direction_select(msc_regs_t *mscx)
{
    mscx->xfer_mode_r &= (uint16_t)(~MSC_XFER_MODE_R_DATA_XFER_DIR_MASK);
}

/**
 * @brief Check whether XFER_MODE_R.DATA_XFER_DIR selects card-to-host data.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for card-to-host reads, false for host-to-card writes or no data.
 */
static inline bool ll_msc_is_card_to_host_direction_selected(const msc_regs_t *mscx)
{
    return (mscx->xfer_mode_r & MSC_XFER_MODE_R_DATA_XFER_DIR_MASK) != 0U;
}

/**
 * @brief Select the automatic command in XFER_MODE_R.AUTO_CMD_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param auto_command Automatic command selector.
 * @note SDIO transfers should use MSC_AUTO_COMMAND_DISABLED.
 */
static inline void ll_msc_auto_command_set(msc_regs_t *mscx,
                                           msc_auto_command_t auto_command)
{
    im_mmio_field_write_16((uintptr_t)&mscx->xfer_mode_r,
                           MSC_XFER_MODE_R_AUTO_CMD_EN_MASK,
                           MSC_XFER_MODE_R_AUTO_CMD_EN_SHIFT,
                           auto_command);
}

/**
 * @brief Return XFER_MODE_R.AUTO_CMD_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Automatic command selector used for the next transfer.
 */
static inline msc_auto_command_t ll_msc_auto_command_get(const msc_regs_t *mscx)
{
    return (msc_auto_command_t)im_mmio_field_read_16((uintptr_t)&mscx->xfer_mode_r,
                                                     MSC_XFER_MODE_R_AUTO_CMD_EN_MASK,
                                                     MSC_XFER_MODE_R_AUTO_CMD_EN_SHIFT);
}

/**
 * @brief Use BLOCKCOUNT_R by setting XFER_MODE_R.BLK_CNT_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_block_count_enable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r |= MSC_XFER_MODE_R_BLK_CNT_EN_MASK;
}

/**
 * @brief Ignore BLOCKCOUNT_R by clearing XFER_MODE_R.BLK_CNT_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_block_count_disable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r &= (uint16_t)(~MSC_XFER_MODE_R_BLK_CNT_EN_MASK);
}

/**
 * @brief Check whether XFER_MODE_R.BLK_CNT_EN uses BLOCKCOUNT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when hardware stops after BLOCKCOUNT_R blocks.
 */
static inline bool ll_msc_is_block_count_enabled(const msc_regs_t *mscx)
{
    return (mscx->xfer_mode_r & MSC_XFER_MODE_R_BLK_CNT_EN_MASK) != 0U;
}

/**
 * @brief Enable DMA by setting XFER_MODE_R.DMA_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_dma_enable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r |= MSC_XFER_MODE_R_DMA_EN_MASK;
}

/**
 * @brief Disable DMA by clearing XFER_MODE_R.DMA_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_dma_disable(msc_regs_t *mscx)
{
    mscx->xfer_mode_r &= (uint16_t)(~MSC_XFER_MODE_R_DMA_EN_MASK);
}

/**
 * @brief Check whether XFER_MODE_R.DMA_EN starts DMA with the transfer.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when DMA is enabled for the transfer.
 */
static inline bool ll_msc_is_dma_enabled(const msc_regs_t *mscx)
{
    return (mscx->xfer_mode_r & MSC_XFER_MODE_R_DMA_EN_MASK) != 0U;
}

/**
 * @brief Issue the encoded command by writing CMD_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param command Complete CMD_R bitmap, usually from ll_msc_command_make().
 *        Writing this register issues the command when command inhibit allows it.
 * @note CMD_R is issue-on-write, so LL does not provide single-field write
 *       helpers. Build the full word first, then write CMD_R once.
 */
static inline void ll_msc_command_set(msc_regs_t *mscx, uint16_t command)
{
    mscx->cmd_r = command;
}

/**
 * @brief Return the current command control word from CMD_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return CMD_R bitmap currently visible in the command register; this is not a
 *         command-completion status.
 */
static inline uint16_t ll_msc_command_get(const msc_regs_t *mscx)
{
    return mscx->cmd_r;
}

/**
 * @brief Build CMD_R control bits without touching hardware.
 * @param command_index Card command index, 0 through 63; maps to command
 *        frame bits [45:40].
 * @param command_type Normal, suspend, resume, or abort command selector.
 * @param data_present true when the command has a DAT-line data phase, false
 *        when it has no data phase.
 * @param index_check true to compare the response index against @p command_index,
 *        false to disable response index checking.
 * @param crc_check true to check the response CRC field, false to disable CRC checking.
 * @param sub_command true for a sub-command, false for a main command.
 * @param response_type Response selector: none, 136-bit, 48-bit, or 48-bit busy.
 * @return CMD_R bitmap for ll_msc_command_set().
 */
static inline uint16_t ll_msc_command_make(uint8_t command_index,
                                           msc_command_type_t command_type,
                                           bool data_present,
                                           bool index_check,
                                           bool crc_check,
                                           bool sub_command,
                                           msc_response_type_t response_type)
{
    uint16_t command = 0U;

    command |= (uint16_t)(((uint16_t)command_index << MSC_CMD_R_CMD_INDEX_SHIFT) &
                          MSC_CMD_R_CMD_INDEX_MASK);
    command |= (uint16_t)(((uint16_t)command_type << MSC_CMD_R_CMD_TYPE_SHIFT) &
                          MSC_CMD_R_CMD_TYPE_MASK);
    command |= data_present ? MSC_CMD_R_DATA_PRES_SEL_MASK : 0U;
    command |= index_check ? MSC_CMD_R_CMD_IDX_CHK_EN_MASK : 0U;
    command |= crc_check ? MSC_CMD_R_CMD_CRC_CHK_EN_MASK : 0U;
    command |= sub_command ? MSC_CMD_R_SUB_CMD_FLAG_MASK : 0U;
    command |= (uint16_t)(((uint16_t)response_type << MSC_CMD_R_RESP_TYPE_SEL_SHIFT) &
                          MSC_CMD_R_RESP_TYPE_SEL_MASK);

    return command;
}

/**
 * @brief Return CMD_R.CMD_INDEX.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Command index field encoding, 0 through 63; this is the command
 *         number from command frame bits [45:40].
 */
static inline uint8_t ll_msc_command_index_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_16((uintptr_t)&mscx->cmd_r,
                                          MSC_CMD_R_CMD_INDEX_MASK,
                                          MSC_CMD_R_CMD_INDEX_SHIFT);
}

/**
 * @brief Return CMD_R.CMD_TYPE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Command type selector.
 */
static inline msc_command_type_t ll_msc_command_type_get(const msc_regs_t *mscx)
{
    return (msc_command_type_t)im_mmio_field_read_16((uintptr_t)&mscx->cmd_r,
                                                     MSC_CMD_R_CMD_TYPE_MASK,
                                                     MSC_CMD_R_CMD_TYPE_SHIFT);
}

/**
 * @brief Check whether CMD_R.DATA_PRES_SEL marks a DAT-line data phase.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the command has a data phase.
 */
static inline bool ll_msc_is_command_data_present(const msc_regs_t *mscx)
{
    return (mscx->cmd_r & MSC_CMD_R_DATA_PRES_SEL_MASK) != 0U;
}

/**
 * @brief Check whether CMD_R.CMD_IDX_CHK_EN enables response index checking.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when response index checking is enabled.
 */
static inline bool ll_msc_is_command_index_check_enabled(const msc_regs_t *mscx)
{
    return (mscx->cmd_r & MSC_CMD_R_CMD_IDX_CHK_EN_MASK) != 0U;
}

/**
 * @brief Check whether CMD_R.CMD_CRC_CHK_EN enables response CRC checking.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when response CRC checking is enabled.
 */
static inline bool ll_msc_is_command_crc_check_enabled(const msc_regs_t *mscx)
{
    return (mscx->cmd_r & MSC_CMD_R_CMD_CRC_CHK_EN_MASK) != 0U;
}

/**
 * @brief Check whether CMD_R.SUB_CMD_FLAG marks this as a sub-command.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the command is marked as a sub-command, false for a main command.
 */
static inline bool ll_msc_is_sub_command(const msc_regs_t *mscx)
{
    return (mscx->cmd_r & MSC_CMD_R_SUB_CMD_FLAG_MASK) != 0U;
}

/**
 * @brief Return CMD_R.RESP_TYPE_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Response selector: none, 136-bit, 48-bit, or 48-bit busy.
 */
static inline msc_response_type_t ll_msc_command_response_type_get(const msc_regs_t *mscx)
{
    return (msc_response_type_t)im_mmio_field_read_16((uintptr_t)&mscx->cmd_r,
                                                      MSC_CMD_R_RESP_TYPE_SEL_MASK,
                                                      MSC_CMD_R_RESP_TYPE_SEL_SHIFT);
}

/**
 * @brief Return the low captured response word.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return RESP01_R word, reflecting response field bits [39:8]. For automatic
 *         CMD, the 32-bit response is captured in RESP67_R instead.
 */
static inline uint32_t ll_msc_response01_get(const msc_regs_t *mscx)
{
    return mscx->resp01_r;
}

/**
 * @brief Return the second captured response word.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return RESP23_R word, reflecting response field bits [71:40].
 */
static inline uint32_t ll_msc_response23_get(const msc_regs_t *mscx)
{
    return mscx->resp23_r;
}

/**
 * @brief Return the third captured response word.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return RESP45_R word, reflecting response field bits [103:72].
 */
static inline uint32_t ll_msc_response45_get(const msc_regs_t *mscx)
{
    return mscx->resp45_r;
}

/**
 * @brief Return the high captured response word.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return RESP67_R word, reflecting response field bits [135:104]. For
 *         automatic CMD, it reflects response field bits [39:8].
 */
static inline uint32_t ll_msc_response67_get(const msc_regs_t *mscx)
{
    return mscx->resp67_r;
}

/**
 * @brief Return one captured response word by index.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param index Response word selector.
 * @note A value outside msc_response_word_t falls back to RESP67_R. Response
 *       word bit ranges are documented on the per-register getters above.
 * @return Selected response word.
 */
static inline uint32_t ll_msc_response_get(const msc_regs_t *mscx,
                                           msc_response_word_t index)
{
    uint32_t response;

    switch (index) {
    case MSC_RESPONSE_WORD_01:
        response = mscx->resp01_r;
        break;
    case MSC_RESPONSE_WORD_23:
        response = mscx->resp23_r;
        break;
    case MSC_RESPONSE_WORD_45:
        response = mscx->resp45_r;
        break;
    case MSC_RESPONSE_WORD_67:
    default:
        response = mscx->resp67_r;
        break;
    }

    return response;
}

/**
 * @brief Write one non-DMA data word to BUF_DATA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param data Raw data word for the controller buffer port.
 */
static inline void ll_msc_buffer_data_write(msc_regs_t *mscx, uint32_t data)
{
    mscx->buf_data_r = data;
}

/**
 * @brief Read one non-DMA data word from BUF_DATA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Data word popped from the controller buffer port.
 */
static inline uint32_t ll_msc_buffer_data_read(const msc_regs_t *mscx)
{
    return mscx->buf_data_r;
}

/**
 * @brief Return the hardware state snapshot from PSTATE_REG.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return PSTATE_REG bitmap for command, DAT, buffer, and line state.
 */
static inline uint32_t ll_msc_present_state_get(const msc_regs_t *mscx)
{
    return mscx->pstate_reg;
}

/**
 * @brief Check PSTATE_REG.SUB_CMD_STAT for sub-command status.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for sub-command status, false for main-command status.
 */
static inline bool ll_msc_is_sub_command_active(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_SUB_CMD_STAT_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.CMD_ISSU_ERR for command issue error status.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when hardware detected a command issue error.
 */
static inline bool ll_msc_is_command_issue_error(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_CMD_ISSU_ERR_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.HOST_REG_VOL for host regulated-voltage status.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the host regulated voltage is reported stable.
 */
static inline bool ll_msc_is_host_regulated_voltage_stable(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_HOST_REG_VOL_MASK) != 0U;
}

/**
 * @brief Return sampled SD/eMMC CMD-line level from PSTATE_REG.CMD_LINE_L.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when sd_cmd_in is sampled high. UHS-II mode is unrelated and
 *         returns false.
 */
static inline bool ll_msc_command_line_level_get(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_CMD_LINE_L_MASK) != 0U;
}

/**
 * @brief Return sampled DAT[7:0] levels from PSTATE_REG.DAT_3_0 & PSTATE_REG.DAT_7_4.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return DAT input-level bitmap, bit 0 for DAT0 through bit 7 for DAT7.
 */
static inline uint8_t ll_msc_data_line_level_get(const msc_regs_t *mscx)
{
    uint32_t state = mscx->pstate_reg;
    uint32_t dat_3_0 = (state & MSC_PSTATE_REG_DAT_3_0_MASK) >>
                       MSC_PSTATE_REG_DAT_3_0_SHIFT;
    uint32_t dat_7_4 = (state & MSC_PSTATE_REG_DAT_7_4_MASK) >>
                       MSC_PSTATE_REG_DAT_7_4_SHIFT;

    return (uint8_t)(dat_3_0 | (dat_7_4 << 4U));
}

/**
 * @brief Check PSTATE_REG.BUF_RD_EN before reading BUF_DATA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when BUF_DATA_R contains a non-DMA read word.
 */
static inline bool ll_msc_is_read_buffer_ready(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_BUF_RD_EN_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.BUF_WR_EN before writing BUF_DATA_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when BUF_DATA_R can accept a non-DMA write word.
 */
static inline bool ll_msc_is_write_buffer_ready(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_BUF_WR_EN_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.RD_XFER_ACT for active read transfer.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while a card-to-host transfer is active.
 */
static inline bool ll_msc_is_read_transfer_active(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_RD_XFER_ACT_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.WR_XFER_ACT for active write transfer.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while a host-to-card transfer is active.
 */
static inline bool ll_msc_is_write_transfer_active(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_WR_XFER_ACT_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.RE_TUNE_REQ for a retuning request.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the controller requests retuning.
 */
static inline bool ll_msc_is_retune_requested(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_RE_TUNE_REQ_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.DAT_LINE_ACT for active DAT lines.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while any DAT line is active for transfer or busy signaling.
 */
static inline bool ll_msc_is_data_line_active(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_DAT_LINE_ACT_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.CMD_INH_DAT for DAT command inhibit.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while DAT-line commands are inhibited, otherwise false.
 */
static inline bool ll_msc_is_data_command_inhibited(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_CMD_INH_DAT_MASK) != 0U;
}

/**
 * @brief Check PSTATE_REG.CMD_INH for command issue inhibit.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while CMD_R command issue is inhibited, otherwise false.
 */
static inline bool ll_msc_is_command_inhibited(const msc_regs_t *mscx)
{
    return (mscx->pstate_reg & MSC_PSTATE_REG_CMD_INH_MASK) != 0U;
}

/**
 * @brief Write the complete host-control byte to HOST_CTRL1_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete HOST_CTRL1_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_host_control1_set(msc_regs_t *mscx, uint8_t control)
{
    mscx->host_ctrl1_r = control;
}

/**
 * @brief Return the current host-control byte from HOST_CTRL1_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return HOST_CTRL1_R bitmap.
 */
static inline uint8_t ll_msc_host_control1_get(const msc_regs_t *mscx)
{
    return mscx->host_ctrl1_r;
}

/**
 * @brief Select the card-detect signal source by setting HOST_CTRL1_R.CARD_DETECT_SIG_LVL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Hardware uses CARD_DETECT_TEST_LVL as the card-detect signal level.
 */
static inline void ll_msc_card_detect_test_level_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r |= MSC_HOST_CTRL1_R_CARD_DETECT_SIG_LVL_MASK;
}

/**
 * @brief Select the card-detect input pin by clearing HOST_CTRL1_R.CARD_DETECT_SIG_LVL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_detect_pin_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r &= (uint8_t)(~MSC_HOST_CTRL1_R_CARD_DETECT_SIG_LVL_MASK);
}

/**
 * @brief Check whether HOST_CTRL1_R.CARD_DETECT_SIG_LVL selects the test level.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when CARD_DETECT_TEST_LVL is used as the card-detect signal
 *         level, false when the card-detect input pin is used.
 */
static inline bool ll_msc_is_card_detect_test_level_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl1_r & MSC_HOST_CTRL1_R_CARD_DETECT_SIG_LVL_MASK) != 0U;
}

/**
 * @brief Set HOST_CTRL1_R.CARD_DETECT_TEST_LVL to report card inserted.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note This level is used only when CARD_DETECT_SIG_LVL selects the test level.
 */
static inline void ll_msc_card_detect_test_level_inserted_set(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r |= MSC_HOST_CTRL1_R_CARD_DETECT_TEST_LVL_MASK;
}

/**
 * @brief Clear HOST_CTRL1_R.CARD_DETECT_TEST_LVL to report card removed.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note This level is used only when CARD_DETECT_SIG_LVL selects the test level.
 */
static inline void ll_msc_card_detect_test_level_removed_set(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r &= (uint8_t)(~MSC_HOST_CTRL1_R_CARD_DETECT_TEST_LVL_MASK);
}

/**
 * @brief Return HOST_CTRL1_R.CARD_DETECT_TEST_LVL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the card-detect test level reports card inserted.
 */
static inline bool ll_msc_is_card_detect_test_level_inserted(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl1_r & MSC_HOST_CTRL1_R_CARD_DETECT_TEST_LVL_MASK) != 0U;
}

/**
 * @brief Select 8-bit DAT[7:0] by setting HOST_CTRL1_R.EXT_DAT_XFER.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_8bit_bus_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r |= MSC_HOST_CTRL1_R_EXT_DAT_XFER_MASK;
}

/**
 * @brief Return the DAT bus width selected in HOST_CTRL1_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return 8-bit when EXT_DAT_XFER is set, otherwise 4-bit or 1-bit from DAT_XFER_W.
 */
static inline msc_bus_width_t ll_msc_bus_width_get(const msc_regs_t *mscx)
{
    if ((mscx->host_ctrl1_r & MSC_HOST_CTRL1_R_EXT_DAT_XFER_MASK) != 0U) {
        return MSC_BUS_WIDTH_8BIT;
    }

    return ((mscx->host_ctrl1_r & MSC_HOST_CTRL1_R_DAT_XFER_W_MASK) != 0U) ?
           MSC_BUS_WIDTH_4BIT : MSC_BUS_WIDTH_1BIT;
}

/**
 * @brief Select the DMA mode in HOST_CTRL1_R.DMA_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param dma_select DMA engine selector; value 1 is reserved by hardware.
 * @note HOST_V4_EN changes the meaning of selector value 3 from 64-bit ADMA2
 *       to ADMA2/ADMA3 selection.
 */
static inline void ll_msc_dma_select_set(msc_regs_t *mscx,
                                         msc_dma_select_t dma_select)
{
    im_mmio_field_write_8((uintptr_t)&mscx->host_ctrl1_r,
                          MSC_HOST_CTRL1_R_DMA_SEL_MASK,
                          MSC_HOST_CTRL1_R_DMA_SEL_SHIFT,
                          dma_select);
}

/**
 * @brief Return HOST_CTRL1_R.DMA_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Selected DMA engine encoding; value 1 is reserved by hardware.
 */
static inline msc_dma_select_t ll_msc_dma_select_get(const msc_regs_t *mscx)
{
    return (msc_dma_select_t)im_mmio_field_read_8((uintptr_t)&mscx->host_ctrl1_r,
                                                  MSC_HOST_CTRL1_R_DMA_SEL_MASK,
                                                  MSC_HOST_CTRL1_R_DMA_SEL_SHIFT);
}

/**
 * @brief Select high-speed timing by setting HOST_CTRL1_R.HS_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_high_speed_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r |= MSC_HOST_CTRL1_R_HS_EN_MASK;
}

/**
 * @brief Select normal-speed timing by clearing HOST_CTRL1_R.HS_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_normal_speed_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r &= (uint8_t)(~MSC_HOST_CTRL1_R_HS_EN_MASK);
}

/**
 * @brief Check whether HOST_CTRL1_R.HS_EN selects high-speed timing.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for high-speed timing, false for normal-speed timing.
 */
static inline bool ll_msc_is_high_speed_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl1_r & MSC_HOST_CTRL1_R_HS_EN_MASK) != 0U;
}

/**
 * @brief Select 4-bit DAT[3:0] mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears HOST_CTRL1_R.EXT_DAT_XFER and sets HOST_CTRL1_R.DAT_XFER_W.
 */
static inline void ll_msc_4bit_bus_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r &= (uint8_t)(~MSC_HOST_CTRL1_R_EXT_DAT_XFER_MASK);
    mscx->host_ctrl1_r |= MSC_HOST_CTRL1_R_DAT_XFER_W_MASK;
}

/**
 * @brief Select 1-bit DAT0 mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears HOST_CTRL1_R.EXT_DAT_XFER and HOST_CTRL1_R.DAT_XFER_W.
 */
static inline void ll_msc_1bit_bus_select(msc_regs_t *mscx)
{
    mscx->host_ctrl1_r &= (uint8_t)(~MSC_HOST_CTRL1_R_EXT_DAT_XFER_MASK);
    mscx->host_ctrl1_r &= (uint8_t)(~MSC_HOST_CTRL1_R_DAT_XFER_W_MASK);
}

/**
 * @brief Write the complete bus-power control byte to PWR_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete PWR_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_power_control_set(msc_regs_t *mscx, uint8_t control)
{
    mscx->pwr_ctrl_r = control;
}

/**
 * @brief Return the current bus-power control byte from PWR_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return PWR_CTRL_R bitmap.
 */
static inline uint8_t ll_msc_power_control_get(const msc_regs_t *mscx)
{
    return mscx->pwr_ctrl_r;
}

/**
 * @brief Select the UHS-II VDD2 voltage in PWR_CTRL_R.SD_BUS_VOL_VDD2.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param voltage VDD2 voltage selector for UHS-II mode.
 * @note VDD2 supports 1.8 V when the matching capability bit is set; other
 *       hardware encodings are reserved or unused.
 */
static inline void ll_msc_vdd2_voltage_set(msc_regs_t *mscx,
                                           msc_vdd2_voltage_t voltage)
{
    im_mmio_field_write_8((uintptr_t)&mscx->pwr_ctrl_r,
                          MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_MASK,
                          MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_SHIFT,
                          voltage);
}

/**
 * @brief Return PWR_CTRL_R.SD_BUS_VOL_VDD2.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Selected UHS-II VDD2 voltage encoding.
 */
static inline msc_vdd2_voltage_t ll_msc_vdd2_voltage_get(const msc_regs_t *mscx)
{
    return (msc_vdd2_voltage_t)im_mmio_field_read_8((uintptr_t)&mscx->pwr_ctrl_r,
                                                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_MASK,
                                                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_SHIFT);
}

/**
 * @brief Enable UHS-II VDD2 bus power by setting PWR_CTRL_R.SD_BUS_PWR_VDD2.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_vdd2_power_enable(msc_regs_t *mscx)
{
    mscx->pwr_ctrl_r |= MSC_PWR_CTRL_R_SD_BUS_PWR_VDD2_MASK;
}

/**
 * @brief Disable UHS-II VDD2 bus power by clearing PWR_CTRL_R.SD_BUS_PWR_VDD2.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_vdd2_power_disable(msc_regs_t *mscx)
{
    mscx->pwr_ctrl_r &= (uint8_t)(~MSC_PWR_CTRL_R_SD_BUS_PWR_VDD2_MASK);
}

/**
 * @brief Check whether PWR_CTRL_R.SD_BUS_PWR_VDD2 enables VDD2 bus power.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when UHS-II VDD2 bus power is requested, false when disabled.
 */
static inline bool ll_msc_is_vdd2_power_enabled(const msc_regs_t *mscx)
{
    return (mscx->pwr_ctrl_r & MSC_PWR_CTRL_R_SD_BUS_PWR_VDD2_MASK) != 0U;
}

/**
 * @brief Select the VDD1 voltage in PWR_CTRL_R.SD_BUS_VOL_VDD1.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param voltage VDD1 voltage selector for the active SD or eMMC mode.
 * @note Check CAPABILITIES1_R voltage support before enabling VDD1 power.
 *       Unsupported voltage selections do not provide SD bus voltage.
 */
static inline void ll_msc_vdd1_voltage_set(msc_regs_t *mscx,
                                           msc_vdd1_voltage_t voltage)
{
    im_mmio_field_write_8((uintptr_t)&mscx->pwr_ctrl_r,
                          MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_MASK,
                          MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT,
                          voltage);
}

/**
 * @brief Return PWR_CTRL_R.SD_BUS_VOL_VDD1.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Selected VDD1 voltage encoding for the active SD or eMMC mode.
 */
static inline msc_vdd1_voltage_t ll_msc_vdd1_voltage_get(const msc_regs_t *mscx)
{
    return (msc_vdd1_voltage_t)im_mmio_field_read_8((uintptr_t)&mscx->pwr_ctrl_r,
                                                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_MASK,
                                                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT);
}

/**
 * @brief Enable VDD1 bus power by setting PWR_CTRL_R.SD_BUS_PWR_VDD1.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_vdd1_power_enable(msc_regs_t *mscx)
{
    mscx->pwr_ctrl_r |= MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_MASK;
}

/**
 * @brief Disable VDD1 bus power by clearing PWR_CTRL_R.SD_BUS_PWR_VDD1.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_vdd1_power_disable(msc_regs_t *mscx)
{
    mscx->pwr_ctrl_r &= (uint8_t)(~MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_MASK);
}

/**
 * @brief Check whether PWR_CTRL_R.SD_BUS_PWR_VDD1 enables VDD1 bus power.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when VDD1 bus power is requested.
 */
static inline bool ll_msc_is_vdd1_power_enabled(const msc_regs_t *mscx)
{
    return (mscx->pwr_ctrl_r & MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_MASK) != 0U;
}

/**
 * @brief Write the complete block-gap control byte to BGAP_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete BGAP_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_block_gap_control_set(msc_regs_t *mscx, uint8_t control)
{
    mscx->bgap_ctrl_r = control;
}

/**
 * @brief Return the current block-gap control byte from BGAP_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return BGAP_CTRL_R bitmap, including request bits.
 */
static inline uint8_t ll_msc_block_gap_control_get(const msc_regs_t *mscx)
{
    return mscx->bgap_ctrl_r;
}

/**
 * @brief Enable interrupt at block gap by setting BGAP_CTRL_R.INT_AT_BGAP.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_block_gap_interrupt_enable(msc_regs_t *mscx)
{
    mscx->bgap_ctrl_r |= MSC_BGAP_CTRL_R_INT_AT_BGAP_MASK;
}

/**
 * @brief Disable interrupt at block gap by clearing BGAP_CTRL_R.INT_AT_BGAP.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_block_gap_interrupt_disable(msc_regs_t *mscx)
{
    mscx->bgap_ctrl_r &= (uint8_t)(~MSC_BGAP_CTRL_R_INT_AT_BGAP_MASK);
}

/**
 * @brief Check whether BGAP_CTRL_R.INT_AT_BGAP enables interrupt at block gap.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when block-gap interrupt generation is enabled.
 */
static inline bool ll_msc_is_block_gap_interrupt_enabled(const msc_regs_t *mscx)
{
    return (mscx->bgap_ctrl_r & MSC_BGAP_CTRL_R_INT_AT_BGAP_MASK) != 0U;
}

/**
 * @brief Enable SD read-wait by setting BGAP_CTRL_R.RD_WAIT_CTRL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_read_wait_enable(msc_regs_t *mscx)
{
    mscx->bgap_ctrl_r |= MSC_BGAP_CTRL_R_RD_WAIT_CTRL_MASK;
}

/**
 * @brief Disable SD read-wait by clearing BGAP_CTRL_R.RD_WAIT_CTRL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_read_wait_disable(msc_regs_t *mscx)
{
    mscx->bgap_ctrl_r &= (uint8_t)(~MSC_BGAP_CTRL_R_RD_WAIT_CTRL_MASK);
}

/**
 * @brief Check whether BGAP_CTRL_R.RD_WAIT_CTRL enables SD read-wait.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when read-wait control is enabled.
 */
static inline bool ll_msc_is_read_wait_enabled(const msc_regs_t *mscx)
{
    return (mscx->bgap_ctrl_r & MSC_BGAP_CTRL_R_RD_WAIT_CTRL_MASK) != 0U;
}

/**
 * @brief Continue after a block gap by setting BGAP_CTRL_R.CONT_REQ.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_continue_request(msc_regs_t *mscx)
{
    mscx->bgap_ctrl_r |= MSC_BGAP_CTRL_R_CONT_REQ_MASK;
}

/**
 * @brief Check whether BGAP_CTRL_R.CONT_REQ is still pending.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while the continue request bit remains set.
 */
static inline bool ll_msc_is_continue_request_pending(const msc_regs_t *mscx)
{
    return (mscx->bgap_ctrl_r & MSC_BGAP_CTRL_R_CONT_REQ_MASK) != 0U;
}

/**
 * @brief Request stop at the next block gap by setting BGAP_CTRL_R.STOP_BG_REQ.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_stop_at_block_gap_request(msc_regs_t *mscx)
{
    mscx->bgap_ctrl_r |= MSC_BGAP_CTRL_R_STOP_BG_REQ_MASK;
}

/**
 * @brief Check whether BGAP_CTRL_R.STOP_BG_REQ is still pending.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while the stop-at-block-gap request bit remains set.
 */
static inline bool ll_msc_is_stop_at_block_gap_request_pending(const msc_regs_t *mscx)
{
    return (mscx->bgap_ctrl_r & MSC_BGAP_CTRL_R_STOP_BG_REQ_MASK) != 0U;
}

/**
 * @brief Write the wakeup-event enable bitmap to WUP_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete WUP_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_wakeup_control_set(msc_regs_t *mscx, uint8_t control)
{
    mscx->wup_ctrl_r = control;
}

/**
 * @brief Return the wakeup-event enable bitmap from WUP_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return WUP_CTRL_R bitmap.
 */
static inline uint8_t ll_msc_wakeup_control_get(const msc_regs_t *mscx)
{
    return mscx->wup_ctrl_r;
}

/**
 * @brief Enable card-removal wakeup by setting WUP_CTRL_R.CARD_REMOVAL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_removal_wakeup_enable(msc_regs_t *mscx)
{
    mscx->wup_ctrl_r |= MSC_WUP_CTRL_R_CARD_REMOVAL_MASK;
}

/**
 * @brief Disable card-removal wakeup by clearing WUP_CTRL_R.CARD_REMOVAL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_removal_wakeup_disable(msc_regs_t *mscx)
{
    mscx->wup_ctrl_r &= (uint8_t)(~MSC_WUP_CTRL_R_CARD_REMOVAL_MASK);
}

/**
 * @brief Check whether WUP_CTRL_R.CARD_REMOVAL enables card-removal wakeup.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when card-removal wakeup is enabled.
 */
static inline bool ll_msc_is_card_removal_wakeup_enabled(const msc_regs_t *mscx)
{
    return (mscx->wup_ctrl_r & MSC_WUP_CTRL_R_CARD_REMOVAL_MASK) != 0U;
}

/**
 * @brief Enable card-insert wakeup by setting WUP_CTRL_R.CARD_INSERT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_insert_wakeup_enable(msc_regs_t *mscx)
{
    mscx->wup_ctrl_r |= MSC_WUP_CTRL_R_CARD_INSERT_MASK;
}

/**
 * @brief Disable card-insert wakeup by clearing WUP_CTRL_R.CARD_INSERT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_insert_wakeup_disable(msc_regs_t *mscx)
{
    mscx->wup_ctrl_r &= (uint8_t)(~MSC_WUP_CTRL_R_CARD_INSERT_MASK);
}

/**
 * @brief Check whether WUP_CTRL_R.CARD_INSERT enables card-insert wakeup.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when card-insert wakeup is enabled.
 */
static inline bool ll_msc_is_card_insert_wakeup_enabled(const msc_regs_t *mscx)
{
    return (mscx->wup_ctrl_r & MSC_WUP_CTRL_R_CARD_INSERT_MASK) != 0U;
}

/**
 * @brief Enable card-interrupt wakeup by setting WUP_CTRL_R.CARD_INIT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Despite the field name, CARD_INIT enables wakeup from
 *       NORMAL_INT_STAT_R.CARD_INTERRUPT assertion.
 */
static inline void ll_msc_card_init_wakeup_enable(msc_regs_t *mscx)
{
    mscx->wup_ctrl_r |= MSC_WUP_CTRL_R_CARD_INIT_MASK;
}

/**
 * @brief Disable card-interrupt wakeup by clearing WUP_CTRL_R.CARD_INIT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_init_wakeup_disable(msc_regs_t *mscx)
{
    mscx->wup_ctrl_r &= (uint8_t)(~MSC_WUP_CTRL_R_CARD_INIT_MASK);
}

/**
 * @brief Check whether WUP_CTRL_R.CARD_INIT enables card-interrupt wakeup.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when wakeup from NORMAL_INT_STAT_R.CARD_INTERRUPT is enabled.
 */
static inline bool ll_msc_is_card_init_wakeup_enabled(const msc_regs_t *mscx)
{
    return (mscx->wup_ctrl_r & MSC_WUP_CTRL_R_CARD_INIT_MASK) != 0U;
}

/**
 * @brief Write the complete clock-control word to CLK_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete CLK_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_clock_control_set(msc_regs_t *mscx, uint16_t control)
{
    mscx->clk_ctrl_r = control;
}

/**
 * @brief Return the current clock-control word from CLK_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return CLK_CTRL_R bitmap. INTERNAL_CLK_STABLE is a status bit, while the
 *         enable bits request clock generation and output.
 */
static inline uint16_t ll_msc_clock_control_get(const msc_regs_t *mscx)
{
    return mscx->clk_ctrl_r;
}

/**
 * @brief Enable idle card-clock gating by setting CLK_CTRL_R.CARD_LP_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_clock_low_power_enable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r |= MSC_CLK_CTRL_R_CARD_LP_EN_MASK;
}

/**
 * @brief Disable idle card-clock gating by clearing CLK_CTRL_R.CARD_LP_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_card_clock_low_power_disable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r &= (uint16_t)(~MSC_CLK_CTRL_R_CARD_LP_EN_MASK);
}

/**
 * @brief Check whether CLK_CTRL_R.CARD_LP_EN allows idle card-clock gating.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when idle card-clock low-power gating is enabled.
 */
static inline bool ll_msc_is_card_clock_low_power_enabled(const msc_regs_t *mscx)
{
    return (mscx->clk_ctrl_r & MSC_CLK_CTRL_R_CARD_LP_EN_MASK) != 0U;
}

/**
 * @brief Enable the clock PLL by setting CLK_CTRL_R.PLL_ENABLE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_pll_enable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r |= MSC_CLK_CTRL_R_PLL_ENABLE_MASK;
}

/**
 * @brief Disable the clock PLL by clearing CLK_CTRL_R.PLL_ENABLE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_pll_disable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r &= (uint16_t)(~MSC_CLK_CTRL_R_PLL_ENABLE_MASK);
}

/**
 * @brief Check whether CLK_CTRL_R.PLL_ENABLE requests the clock PLL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the clock PLL is enabled.
 */
static inline bool ll_msc_is_pll_enabled(const msc_regs_t *mscx)
{
    return (mscx->clk_ctrl_r & MSC_CLK_CTRL_R_PLL_ENABLE_MASK) != 0U;
}

/**
 * @brief Drive SDCLK/RCLK by setting CLK_CTRL_R.SD_CLK_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_sd_clock_enable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r |= MSC_CLK_CTRL_R_SD_CLK_EN_MASK;
}

/**
 * @brief Stop SDCLK/RCLK by clearing CLK_CTRL_R.SD_CLK_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_sd_clock_disable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r &= (uint16_t)(~MSC_CLK_CTRL_R_SD_CLK_EN_MASK);
}

/**
 * @brief Check whether CLK_CTRL_R.SD_CLK_EN drives SDCLK/RCLK.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the card clock output is enabled.
 */
static inline bool ll_msc_is_sd_clock_enabled(const msc_regs_t *mscx)
{
    return (mscx->clk_ctrl_r & MSC_CLK_CTRL_R_SD_CLK_EN_MASK) != 0U;
}

/**
 * @brief Check CLK_CTRL_R.INTERNAL_CLK_STABLE for clock stability.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the internal/card clock path reports stable.
 */
static inline bool ll_msc_is_internal_clock_stable(const msc_regs_t *mscx)
{
    return (mscx->clk_ctrl_r & MSC_CLK_CTRL_R_INTERNAL_CLK_STABLE_MASK) != 0U;
}

/**
 * @brief Start the internal clock path by setting CLK_CTRL_R.INTERNAL_CLK_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_internal_clock_enable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r |= MSC_CLK_CTRL_R_INTERNAL_CLK_EN_MASK;
}

/**
 * @brief Stop the internal clock path by clearing CLK_CTRL_R.INTERNAL_CLK_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_internal_clock_disable(msc_regs_t *mscx)
{
    mscx->clk_ctrl_r &= (uint16_t)(~MSC_CLK_CTRL_R_INTERNAL_CLK_EN_MASK);
}

/**
 * @brief Check whether CLK_CTRL_R.INTERNAL_CLK_EN starts the internal clock.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the internal clock path is enabled.
 */
static inline bool ll_msc_is_internal_clock_enabled(const msc_regs_t *mscx)
{
    return (mscx->clk_ctrl_r & MSC_CLK_CTRL_R_INTERNAL_CLK_EN_MASK) != 0U;
}

/**
 * @brief Set the DAT timeout encoding in TOUT_CTRL_R.TOUT_CNT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param timeout_count DAT timeout encoding, 0 through 14; 0xF is reserved.
 * @note 0 maps to TMCLK x 2^13; 14 maps to TMCLK x 2^27.
 */
static inline void ll_msc_timeout_count_set(msc_regs_t *mscx, uint8_t timeout_count)
{
    im_mmio_field_write_8((uintptr_t)&mscx->tout_ctrl_r,
                          MSC_TOUT_CTRL_R_TOUT_CNT_MASK,
                          MSC_TOUT_CTRL_R_TOUT_CNT_SHIFT,
                          timeout_count);
}

/**
 * @brief Return TOUT_CTRL_R.TOUT_CNT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return DAT timeout encoding, 0 through 14; 0xF is reserved.
 * @note 0 maps to TMCLK x 2^13; 14 maps to TMCLK x 2^27.
 */
static inline uint8_t ll_msc_timeout_count_get(const msc_regs_t *mscx)
{
    return im_mmio_field_read_8((uintptr_t)&mscx->tout_ctrl_r,
                                MSC_TOUT_CTRL_R_TOUT_CNT_MASK,
                                MSC_TOUT_CTRL_R_TOUT_CNT_SHIFT);
}

/**
 * @brief Return pending reset requests from SW_RST_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Reset-request bitmap, bit 2 DAT, bit 1 CMD, bit 0 ALL. A set bit
 *         means reset is pending; a cleared bit means working state.
 * @note No full SW_RST_R write helper is provided because writing 1 requests
 *       reset and writing 0 does not clear a pending reset. Use
 *       ll_msc_software_reset() to request resets by mask.
 */
static inline uint8_t ll_msc_software_reset_get(const msc_regs_t *mscx)
{
    return mscx->sw_rst_r;
}

/**
 * @brief Request SW_RST_R resets.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param reset_mask Reset mask made from MSC_SOFTWARE_RESET_DAT,
 *        MSC_SOFTWARE_RESET_CMD, and MSC_SOFTWARE_RESET_ALL. Values may be ORed.
 * @note SW_RST_R bits are self-cleared by hardware. This helper writes only
 *       selected bits that are not already pending. Use
 *       ll_msc_software_reset_get() or ll_msc_is_software_reset_pending() to
 *       check completion.
 */
static inline void ll_msc_software_reset(msc_regs_t *mscx, uint8_t reset_mask)
{
    uint8_t requested = reset_mask;
    uint8_t pending = mscx->sw_rst_r & requested;
    uint8_t request_mask = requested & (uint8_t)(~pending);

    if (request_mask != 0U) {
        mscx->sw_rst_r = request_mask;
    }
}

/**
 * @brief Check whether selected SW_RST_R reset bits are still pending.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param reset_mask Reset mask made from MSC_SOFTWARE_RESET_DAT,
 *        MSC_SOFTWARE_RESET_CMD, and MSC_SOFTWARE_RESET_ALL. Values may be ORed.
 * @return true while any selected reset bit remains set, false when all
 *         selected reset domains are in working state.
 */
static inline bool ll_msc_is_software_reset_pending(const msc_regs_t *mscx, uint8_t reset_mask)
{
    return (mscx->sw_rst_r & reset_mask) != 0U;
}

/**
 * @brief Return normal interrupt status from NORMAL_INT_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Latched normal status bitmap. Bits: ERR_INT[15], CQE_EVNT[14],
 *         FX_EVNT[13], RE_TUNE_EVNT[12], CARD_INTERRUPT[8], BUF_RD_RDY[5],
 *         BUF_WR_RDY[4], DMA_INT[3], BGAP_EVNT[2], XFER_CMPLT[1], CMD_CMPLT[0].
 *         ERR_INT, FX_EVNT, RE_TUNE_EVNT, and CARD_INTERRUPT are read-only
 *         status bits; the remaining listed event bits are W1C latches.
 */
static inline uint16_t ll_msc_normal_interrupt_status_get(const msc_regs_t *mscx)
{
    return mscx->normal_int_stat_r;
}

/**
 * @brief Clear NORMAL_INT_STAT_R W1C status latches.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param interrupt_mask W1C bitmap for CQE_EVNT[14], BUF_RD_RDY[5],
 *        BUF_WR_RDY[4], DMA_INT[3], BGAP_EVNT[2], XFER_CMPLT[1], and
 *        CMD_CMPLT[0]. Writing 1 clears the matching latched bit, 0 leaves it
 *        unchanged. ERR_INT[15] is cleared by clearing ERROR_INT_STAT_R sources.
 */
static inline void ll_msc_normal_interrupt_status_clear(msc_regs_t *mscx, uint16_t interrupt_mask)
{
    mscx->normal_int_stat_r = interrupt_mask;
}

/**
 * @brief Return W1C error interrupt status latches from ERROR_INT_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Latched error bitmap. Bits: VENDOR_ERR3[15], VENDOR_ERR2[14],
 *         VENDOR_ERR1[13], BOOT_ACK_ERR[12], RESP_ERR[11], TUNING_ERR[10],
 *         ADMA_ERR[9], AUTO_CMD_ERR[8], CUR_LMT_ERR[7], DAT_END_BIT_ERR[6],
 *         DATA_CRC_ERR[5], DATA_TOUT_ERR[4], CMD_IDX_ERR[3],
 *         CMD_END_BIT_ERR[2], CMD_CRC_ERR[1], CMD_TOUT_ERR[0].
 */
static inline uint16_t ll_msc_error_interrupt_status_get(const msc_regs_t *mscx)
{
    return mscx->error_int_stat_r;
}

/**
 * @brief Clear ERROR_INT_STAT_R W1C status latches.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param interrupt_mask W1C bitmap using ERROR_INT_STAT_R bit positions; 1
 *        clears the matching latched bit, 0 leaves it unchanged.
 */
static inline void ll_msc_error_interrupt_status_clear(msc_regs_t *mscx, uint16_t interrupt_mask)
{
    mscx->error_int_stat_r = interrupt_mask;
}

/**
 * @brief Return NORMAL_INT_STAT_R and ERROR_INT_STAT_R latches as one word.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return ERROR_INT_STAT_R in bits 31:16 and NORMAL_INT_STAT_R in bits 15:0.
 */
static inline uint32_t ll_msc_interrupt_status_get(const msc_regs_t *mscx)
{
    return ((uint32_t)mscx->error_int_stat_r << 16U) | mscx->normal_int_stat_r;
}

/**
 * @brief Clear selected NORMAL_INT_STAT_R and ERROR_INT_STAT_R W1C latches.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param normal_mask W1C bitmap for NORMAL_INT_STAT_R; 1 clears, 0 unchanged.
 * @param error_mask W1C bitmap for ERROR_INT_STAT_R; 1 clears, 0 unchanged.
 */
static inline void ll_msc_interrupt_status_clear(msc_regs_t *mscx,
                                                 uint16_t normal_mask,
                                                 uint16_t error_mask)
{
    mscx->normal_int_stat_r = normal_mask;
    mscx->error_int_stat_r = error_mask;
}

/**
 * @brief Write the complete NORMAL_INT_STAT_EN_R status-latch enable bitmap.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param value Full register bitmap for CQE_EVNT_ST_EN[14],
 *        FX_EVNT_ST_EN[13], RE_TUNE_EVNT_ST_EN[12], BUF_RD_RDY_ST_EN[5],
 *        BUF_WR_RDY_ST_EN[4], DMA_INT_ST_EN[3], BGAP_EVNT_ST_EN[2],
 *        XFER_CMPLT_ST_EN[1], and CMD_CMPLT_ST_EN[0]. Bits set to 1 enable
 *        the matching status latch; bits set to 0 disable it. This helper
 *        writes the whole register, so callers must supply the complete
 *        desired enable mask rather than a set-only delta.
 *        CARD_INTERRUPT[8] has no status-enable bit.
 */
static inline void ll_msc_normal_interrupt_status_enable_set(msc_regs_t *mscx, uint16_t value)
{
    mscx->normal_int_stat_en_r = value;
}

/**
 * @brief Return NORMAL_INT_STAT_EN_R status-latch enables.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Status-latch enable bitmap for CQE_EVNT_ST_EN[14],
 *         FX_EVNT_ST_EN[13], RE_TUNE_EVNT_ST_EN[12],
 *         BUF_RD_RDY_ST_EN[5], BUF_WR_RDY_ST_EN[4], DMA_INT_ST_EN[3],
 *         BGAP_EVNT_ST_EN[2], XFER_CMPLT_ST_EN[1], and CMD_CMPLT_ST_EN[0].
 */
static inline uint16_t ll_msc_normal_interrupt_status_enable_get(const msc_regs_t *mscx)
{
    return mscx->normal_int_stat_en_r;
}

/**
 * @brief Write the complete ERROR_INT_STAT_EN_R status-latch enable bitmap.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param value Full register bitmap for VENDOR_ERR_ST_EN3[15],
 *        VENDOR_ERR_ST_EN2[14], VENDOR_ERR_ST_EN1[13],
 *        BOOT_ACK_ERR_ST_EN[12], RESP_ERR_ST_EN[11], TUNING_ERR_ST_EN[10],
 *        ADMA_ERR_ST_EN[9], AUTO_CMD_ERR_ST_EN[8], CUR_LMT_ERR_ST_EN[7],
 *        DAT_END_BIT_ERR_ST_EN[6], DAT_CRC_ERR_ST_EN[5],
 *        DAT_TOUT_ERR_ST_EN[4], CMD_IDX_ERR_ST_EN[3],
 *        CMD_END_BIT_ERR_ST_EN[2], CMD_CRC_ERR_ST_EN[1],
 *        CMD_TOUT_ERR_ST_EN[0]. Bits set to 1 enable the matching status
 *        latch; bits set to 0 disable it. This helper writes the whole
 *        register, so callers must supply the complete desired enable mask.
 */
static inline void ll_msc_error_interrupt_status_enable_set(msc_regs_t *mscx, uint16_t value)
{
    mscx->error_int_stat_en_r = value;
}

/**
 * @brief Return ERROR_INT_STAT_EN_R status-latch enables.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Status-latch enable bitmap for VENDOR_ERR_ST_EN3[15],
 *         VENDOR_ERR_ST_EN2[14], VENDOR_ERR_ST_EN1[13],
 *         BOOT_ACK_ERR_ST_EN[12], RESP_ERR_ST_EN[11], TUNING_ERR_ST_EN[10],
 *         ADMA_ERR_ST_EN[9], AUTO_CMD_ERR_ST_EN[8], CUR_LMT_ERR_ST_EN[7],
 *         DAT_END_BIT_ERR_ST_EN[6], DAT_CRC_ERR_ST_EN[5],
 *         DAT_TOUT_ERR_ST_EN[4], CMD_IDX_ERR_ST_EN[3],
 *         CMD_END_BIT_ERR_ST_EN[2], CMD_CRC_ERR_ST_EN[1],
 *         CMD_TOUT_ERR_ST_EN[0].
 */
static inline uint16_t ll_msc_error_interrupt_status_enable_get(const msc_regs_t *mscx)
{
    return mscx->error_int_stat_en_r;
}

/**
 * @brief Write the complete NORMAL_INT_SIGNAL_EN_R IRQ signal enable bitmap.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param value Full register bitmap for CQE_EVNT_SIG_EN[14],
 *        FX_EVNT_SIG_EN[13], RE_TUNE_EVNT_SIG_EN[12],
 *        CARD_INTERRUPT_SIG_EN[8], BUF_RD_RDY_SIG_EN[5],
 *        BUF_WR_RDY_SIG_EN[4], DMA_INT_SIG_EN[3], BGAP_EVNT_SIG_EN[2],
 *        XFER_CMPLT_SIG_EN[1], and CMD_CMPLT_SIG_EN[0]. Bits set to 1 route
 *        the matching latched status to the IRQ output; bits set to 0 do not
 *        route it. This helper writes the whole register, so callers must
 *        supply the complete desired enable mask.
 *        These bits do not enable status latching.
 */
static inline void ll_msc_normal_interrupt_signal_enable_set(msc_regs_t *mscx, uint16_t value)
{
    mscx->normal_int_signal_en_r = value;
}

/**
 * @brief Return NORMAL_INT_SIGNAL_EN_R IRQ signal enables.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return IRQ signal enable bitmap for CQE_EVNT_SIG_EN[14],
 *         FX_EVNT_SIG_EN[13], RE_TUNE_EVNT_SIG_EN[12],
 *         CARD_INTERRUPT_SIG_EN[8], BUF_RD_RDY_SIG_EN[5],
 *         BUF_WR_RDY_SIG_EN[4], DMA_INT_SIG_EN[3], BGAP_EVNT_SIG_EN[2],
 *         XFER_CMPLT_SIG_EN[1], and CMD_CMPLT_SIG_EN[0].
 */
static inline uint16_t ll_msc_normal_interrupt_signal_enable_get(const msc_regs_t *mscx)
{
    return mscx->normal_int_signal_en_r;
}

/**
 * @brief Write the complete ERROR_INT_SIGNAL_EN_R IRQ signal enable bitmap.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param value Full register bitmap for VENDOR_ERR_SIG_EN3[15],
 *        VENDOR_ERR_SIG_EN2[14], VENDOR_ERR_SIG_EN1[13],
 *        BOOT_ACK_ERR_SIG_EN[12], RESP_ERR_SIG_EN[11],
 *        TUNING_ERR_SIG_EN[10], ADMA_ERR_SIG_EN[9], AUTO_CMD_ERR_SIG_EN[8],
 *        CUR_LMT_ERR_SIG_EN[7], DAT_END_BIT_ERR_SIG_EN[6],
 *        DAT_CRC_ERR_SIG_EN[5], DAT_TOUT_ERR_SIG_EN[4],
 *        CMD_IDX_ERR_SIG_EN[3], CMD_END_BIT_ERR_SIG_EN[2],
 *        CMD_CRC_ERR_SIG_EN[1], CMD_TOUT_ERR_SIG_EN[0]. Bits set to 1 route
 *        the matching latched status to the IRQ output; bits set to 0 do not
 *        route it. This helper writes the whole register, so callers must
 *        supply the complete desired enable mask.
 *        These bits do not enable status latching.
 */
static inline void ll_msc_error_interrupt_signal_enable_set(msc_regs_t *mscx, uint16_t value)
{
    mscx->error_int_signal_en_r = value;
}

/**
 * @brief Return ERROR_INT_SIGNAL_EN_R IRQ signal enables.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return IRQ signal enable bitmap for VENDOR_ERR_SIG_EN3[15],
 *         VENDOR_ERR_SIG_EN2[14], VENDOR_ERR_SIG_EN1[13],
 *         BOOT_ACK_ERR_SIG_EN[12], RESP_ERR_SIG_EN[11],
 *         TUNING_ERR_SIG_EN[10], ADMA_ERR_SIG_EN[9], AUTO_CMD_ERR_SIG_EN[8],
 *         CUR_LMT_ERR_SIG_EN[7], DAT_END_BIT_ERR_SIG_EN[6],
 *         DAT_CRC_ERR_SIG_EN[5], DAT_TOUT_ERR_SIG_EN[4],
 *         CMD_IDX_ERR_SIG_EN[3], CMD_END_BIT_ERR_SIG_EN[2],
 *         CMD_CRC_ERR_SIG_EN[1], CMD_TOUT_ERR_SIG_EN[0].
 */
static inline uint16_t ll_msc_error_interrupt_signal_enable_get(const msc_regs_t *mscx)
{
    return mscx->error_int_signal_en_r;
}

/**
 * @brief Return auto-command error details from AUTO_CMD_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Auto-command error bitmap. Bits: C_NOT_A_C12[7], A_C_RESP_ERR[5],
 *         A_C_IDX_ERR[4], A_C_EBIT_ERR[3], A_C_CRC_ERR[2], A_C_TOUT_ERR[1],
 *         A_C12_NOT_EXEC[0].
 */
static inline uint16_t ll_msc_auto_command_status_get(const msc_regs_t *mscx)
{
    return mscx->auto_cmd_stat_r;
}

/**
 * @brief Write the complete host-control 2 word to HOST_CTRL2_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete HOST_CTRL2_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 * @note This helper clears MSC_HOST_CTRL2_R_RSVD_KEEP_0_MASK before writing.
 */
static inline void ll_msc_host_control2_set(msc_regs_t *mscx, uint16_t control)
{
    mscx->host_ctrl2_r = control & ~MSC_HOST_CTRL2_R_RSVD_KEEP_0_MASK;
}

/**
 * @brief Return the current host-control 2 word from HOST_CTRL2_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return HOST_CTRL2_R bitmap.
 */
static inline uint16_t ll_msc_host_control2_get(const msc_regs_t *mscx)
{
    return mscx->host_ctrl2_r;
}

/**
 * @brief Enable asynchronous interrupt support by setting HOST_CTRL2_R.ASYNC_INT_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Use this field only when the selected card and host mode support async interrupts.
 */
static inline void ll_msc_async_interrupt_enable(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_ASYNC_INT_EN_MASK;
}

/**
 * @brief Disable asynchronous interrupts by clearing HOST_CTRL2_R.ASYNC_INT_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_async_interrupt_disable(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_ASYNC_INT_EN_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.ASYNC_INT_EN enables asynchronous interrupts.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when asynchronous interrupt handling is enabled.
 */
static inline bool ll_msc_is_async_interrupt_enabled(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_ASYNC_INT_EN_MASK) != 0U;
}

/**
 * @brief Select 64-bit system addressing by setting HOST_CTRL2_R.ADDRESSING.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note HOST_V4_EN must be selected before using this address mode.
 */
static inline void ll_msc_64bit_addressing_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_ADDRESSING_MASK;
}

/**
 * @brief Select 32-bit system addressing by clearing HOST_CTRL2_R.ADDRESSING.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_32bit_addressing_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_ADDRESSING_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.ADDRESSING selects 64-bit system addressing.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for 64-bit addressing, false for 32-bit addressing.
 */
static inline bool ll_msc_is_64bit_addressing_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_ADDRESSING_MASK) != 0U;
}

/**
 * @brief Select SDHCI host version 4 mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Sets HOST_CTRL2_R.HOST_V4_EN. Version 4 mode changes SDMA address,
 *       ADMA selection, system addressing, and 32-bit block-count behavior.
 */
static inline void ll_msc_host_v4_mode_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_HOST_V4_EN_MASK;
}

/**
 * @brief Select SDHCI 3.00 compatible mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears HOST_CTRL2_R.HOST_V4_EN and uses legacy SDMA/ADMA2 behavior.
 */
static inline void ll_msc_host_v3_compatible_mode_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_HOST_V4_EN_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.HOST_V4_EN selects SDHCI v4 mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for SDHCI v4 mode, false for v3 compatible mode.
 */
static inline bool ll_msc_is_host_v4_mode_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_HOST_V4_EN_MASK) != 0U;
}

/**
 * @brief Select automatic CMD23 for ADMA3 transfers.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Sets HOST_CTRL2_R.CMD23_EN.
 */
static inline void ll_msc_adma3_auto_cmd23_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_CMD23_EN_MASK;
}

/**
 * @brief Select automatic CMD12 for ADMA3 transfers.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears HOST_CTRL2_R.CMD23_EN.
 */
static inline void ll_msc_adma3_auto_cmd12_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_CMD23_EN_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.CMD23_EN selects automatic CMD23.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for automatic CMD23, false for automatic CMD12.
 */
static inline bool ll_msc_is_adma3_auto_cmd23_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_CMD23_EN_MASK) != 0U;
}

/**
 * @brief Select 26-bit data length fields for ADMA2 descriptors.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Sets HOST_CTRL2_R.ADMA2_LEN_MD. Use this only with ADMA2 descriptor
 *       tables built for the 26-bit length format.
 */
static inline void ll_msc_adma2_length_26bit_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_ADMA2_LEN_MD_MASK;
}

/**
 * @brief Select 16-bit data length fields for ADMA2 descriptors.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears HOST_CTRL2_R.ADMA2_LEN_MD. This matches the legacy ADMA2 length
 *       format used by the existing descriptor builder.
 */
static inline void ll_msc_adma2_length_16bit_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_ADMA2_LEN_MD_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.ADMA2_LEN_MD selects 26-bit ADMA2 lengths.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for 26-bit length fields, false for legacy 16-bit length fields.
 */
static inline bool ll_msc_is_adma2_length_26bit_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_ADMA2_LEN_MD_MASK) != 0U;
}

/**
 * @brief Select the tuned sampling clock for CMD and DAT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Sets HOST_CTRL2_R.SMP_CLK_SEL. After tuning, this bit also indicates
 *       that hardware found a valid sampling clock.
 */
static inline void ll_msc_tuned_sample_clock_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_SMP_CLK_SEL_MASK;
}

/**
 * @brief Select the fixed sampling clock for CMD and DAT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears HOST_CTRL2_R.SMP_CLK_SEL.
 */
static inline void ll_msc_fixed_sample_clock_select(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_SMP_CLK_SEL_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.SMP_CLK_SEL selects the tuned sample clock.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for the tuned sample clock, false for the fixed sample clock.
 */
static inline bool ll_msc_is_tuned_sample_clock_selected(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_SMP_CLK_SEL_MASK) != 0U;
}

/**
 * @brief Start tuning by setting HOST_CTRL2_R.EXEC_TUNING.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Hardware clears EXEC_TUNING when the tuning sequence completes.
 */
static inline void ll_msc_execute_tuning_start(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_EXEC_TUNING_MASK;
}

/**
 * @brief Clear HOST_CTRL2_R.EXEC_TUNING.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note This does not wait for tuning to finish.
 */
static inline void ll_msc_execute_tuning_clear(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_EXEC_TUNING_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.EXEC_TUNING is still active.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true while tuning is running or the execute-tuning bit remains set.
 */
static inline bool ll_msc_is_execute_tuning_active(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_EXEC_TUNING_MASK) != 0U;
}

/**
 * @brief Enable 1.8 V signaling by setting HOST_CTRL2_R.SIGNALING_1V8_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note This is the legacy SDHCI bit 3 used during SD/eMMC voltage signaling
 *       changes. Do not confuse it with SMP_CLK_SEL bit 7, which selects the
 *       tuned sampling clock.
 */
static inline void ll_msc_1v8_signaling_enable(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r |= MSC_HOST_CTRL2_R_SIGNALING_1V8_EN_MASK;
}

/**
 * @brief Disable 1.8 V signaling by clearing HOST_CTRL2_R.SIGNALING_1V8_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_1v8_signaling_disable(msc_regs_t *mscx)
{
    mscx->host_ctrl2_r &= (uint16_t)(~MSC_HOST_CTRL2_R_SIGNALING_1V8_EN_MASK);
}

/**
 * @brief Check whether HOST_CTRL2_R.SIGNALING_1V8_EN is set.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when 1.8 V signaling is enabled.
 */
static inline bool ll_msc_is_1v8_signaling_enabled(const msc_regs_t *mscx)
{
    return (mscx->host_ctrl2_r & MSC_HOST_CTRL2_R_SIGNALING_1V8_EN_MASK) != 0U;
}

/**
 * @brief Select the speed mode in HOST_CTRL2_R.UHS_MODE_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param mode SD or eMMC speed mode selector.
 * @note The same field encoding has different names in SD and eMMC modes;
 *       values 5 through 7 are reserved by the hardware.
 */
static inline void ll_msc_uhs_mode_set(msc_regs_t *mscx,
                                       msc_speed_mode_t mode)
{
    im_mmio_field_write_16((uintptr_t)&mscx->host_ctrl2_r,
                           MSC_HOST_CTRL2_R_UHS_MODE_SEL_MASK,
                           MSC_HOST_CTRL2_R_UHS_MODE_SEL_SHIFT,
                           mode);
}

/**
 * @brief Return HOST_CTRL2_R.UHS_MODE_SEL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Selected SD or eMMC speed mode encoding.
 */
static inline msc_speed_mode_t ll_msc_uhs_mode_get(const msc_regs_t *mscx)
{
    return (msc_speed_mode_t)im_mmio_field_read_16((uintptr_t)&mscx->host_ctrl2_r,
                                                   MSC_HOST_CTRL2_R_UHS_MODE_SEL_MASK,
                                                   MSC_HOST_CTRL2_R_UHS_MODE_SEL_SHIFT);
}

/**
 * @brief Return fixed host capabilities from CAPABILITIES1_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Fixed capability bitmap for DMA, speed, voltage, and bus-width support.
 */
static inline uint32_t ll_msc_capabilities1_get(const msc_regs_t *mscx)
{
    return mscx->capabilities1_r;
}

/**
 * @brief Check CAPABILITIES1_R.ASYNC_INT_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when asynchronous interrupts are supported in SD card mode,
 *         false when not supported.
 */
static inline bool ll_msc_is_async_interrupt_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_ASYNC_INT_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.SYS_ADDR_64_V3.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when 64-bit system addressing is supported in v3 mode.
 */
static inline bool ll_msc_is_64bit_system_address_v3_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_SYS_ADDR_64_V3_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.SYS_ADDR_64_V4.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when 64-bit system addressing is supported in v4 mode.
 */
static inline bool ll_msc_is_64bit_system_address_v4_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_SYS_ADDR_64_V4_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.SUS_RES_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when suspend/resume commands are supported.
 */
static inline bool ll_msc_is_suspend_resume_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_SUS_RES_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.SDMA_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when SDMA is supported.
 */
static inline bool ll_msc_is_sdma_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_SDMA_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.HIGH_SPEED_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when high-speed timing is supported.
 */
static inline bool ll_msc_is_high_speed_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_HIGH_SPEED_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.ADMA2_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when ADMA2 is supported.
 */
static inline bool ll_msc_is_adma2_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_ADMA2_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES1_R.EMBEDDED_8_BIT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when embedded 8-bit bus mode is supported.
 */
static inline bool ll_msc_is_embedded_8bit_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities1_r & MSC_CAPABILITIES1_R_EMBEDDED_8_BIT_MASK) != 0U;
}

/**
 * @brief Return CAPABILITIES1_R.MAX_BLK_LEN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Maximum block length encoding, 0 through 2; 3 is reserved.
 *         0 = 512, 1 = 1024, 2 = 2048 bytes.
 */
static inline uint8_t ll_msc_max_block_length_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->capabilities1_r,
                                          MSC_CAPABILITIES1_R_MAX_BLK_LEN_MASK,
                                          MSC_CAPABILITIES1_R_MAX_BLK_LEN_SHIFT);
}

/**
 * @brief Return extended host capabilities from CAPABILITIES2_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Extended capability bitmap for SDR/DDR, tuning, retuning, and ADMA3.
 */
static inline uint32_t ll_msc_capabilities2_get(const msc_regs_t *mscx)
{
    return mscx->capabilities2_r;
}

/**
 * @brief Check CAPABILITIES2_R.ADMA3_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when ADMA3 is supported.
 */
static inline bool ll_msc_is_adma3_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities2_r & MSC_CAPABILITIES2_R_ADMA3_SUPPORT_MASK) != 0U;
}

/**
 * @brief Return CAPABILITIES2_R.RE_TUNING_MODES.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return UHS-I retuning mode: 0 timer mode, 1 timer plus retuning request
 *         mode (not supported), 2 automatic retuning during transfer; 3 is
 *         reserved.
 */
static inline uint8_t ll_msc_retuning_mode_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->capabilities2_r,
                                          MSC_CAPABILITIES2_R_RE_TUNING_MODES_MASK,
                                          MSC_CAPABILITIES2_R_RE_TUNING_MODES_SHIFT);
}

/**
 * @brief Check CAPABILITIES2_R.USE_TUNING_SDR50.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when UHS-I SDR50 requires tuning, false when it does not.
 */
static inline bool ll_msc_is_sdr50_tuning_required(const msc_regs_t *mscx)
{
    return (mscx->capabilities2_r & MSC_CAPABILITIES2_R_USE_TUNING_SDR50_MASK) != 0U;
}

/**
 * @brief Return CAPABILITIES2_R.RETUNE_CNT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return UHS-I retuning timer count: 0 disables timer, 1 is 1 s, 2 is 2 s,
 *         3 is 4 s, up to 0xB for 1024 s; 0xC..0xE are reserved, 0xF means
 *         information comes from another source.
 */
static inline uint8_t ll_msc_retune_count_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->capabilities2_r,
                                          MSC_CAPABILITIES2_R_RETUNE_CNT_MASK,
                                          MSC_CAPABILITIES2_R_RETUNE_CNT_SHIFT);
}

/**
 * @brief Check CAPABILITIES2_R.DDR50_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when UHS-I DDR50 is supported, false when not supported.
 */
static inline bool ll_msc_is_ddr50_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities2_r & MSC_CAPABILITIES2_R_DDR50_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES2_R.SDR104_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when UHS-I SDR104 is supported, false when not supported.
 */
static inline bool ll_msc_is_sdr104_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities2_r & MSC_CAPABILITIES2_R_SDR104_SUPPORT_MASK) != 0U;
}

/**
 * @brief Check CAPABILITIES2_R.SDR50_SUPPORT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when UHS-I SDR50 is supported, false when not supported.
 */
static inline bool ll_msc_is_sdr50_supported(const msc_regs_t *mscx)
{
    return (mscx->capabilities2_r & MSC_CAPABILITIES2_R_SDR50_SUPPORT_MASK) != 0U;
}

/**
 * @brief Return VDD1 current fields from CURR_CAPABILITIES1_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return VDD1 current capability bitmap: MAX_CUR_18V[23:16],
 *         MAX_CUR_30V[15:8], and MAX_CUR_33V[7:0]. Each field uses the
 *         SDHCI current encoding: 0 means another source, 1 means 4 mA,
 *         2 means 8 mA, 3 means 13 mA, and 255 means 1020 mA.
 */
static inline uint32_t ll_msc_current_capabilities1_get(const msc_regs_t *mscx)
{
    return mscx->curr_capabilities1_r;
}

/**
 * @brief Return CURR_CAPABILITIES1_R.MAX_CUR_18V.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return VDD1 1.8 V maximum-current encoding: 0 means another source,
 *         1 means 4 mA, 2 means 8 mA, 3 means 13 mA, and 255 means 1020 mA.
 */
static inline uint8_t ll_msc_max_current_1v8_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->curr_capabilities1_r,
                                          MSC_CURR_CAPABILITIES1_R_MAX_CUR_18V_MASK,
                                          MSC_CURR_CAPABILITIES1_R_MAX_CUR_18V_SHIFT);
}

/**
 * @brief Return CURR_CAPABILITIES1_R.MAX_CUR_30V.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return VDD1 3.0 V maximum-current encoding: 0 means another source,
 *         1 means 4 mA, 2 means 8 mA, 3 means 13 mA, and 255 means 1020 mA.
 */
static inline uint8_t ll_msc_max_current_3v0_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->curr_capabilities1_r,
                                          MSC_CURR_CAPABILITIES1_R_MAX_CUR_30V_MASK,
                                          MSC_CURR_CAPABILITIES1_R_MAX_CUR_30V_SHIFT);
}

/**
 * @brief Return CURR_CAPABILITIES1_R.MAX_CUR_33V.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return VDD1 3.3 V maximum-current encoding: 0 means another source,
 *         1 means 4 mA, 2 means 8 mA, 3 means 13 mA, and 255 means 1020 mA.
 */
static inline uint8_t ll_msc_max_current_3v3_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->curr_capabilities1_r,
                                          MSC_CURR_CAPABILITIES1_R_MAX_CUR_33V_MASK,
                                          MSC_CURR_CAPABILITIES1_R_MAX_CUR_33V_SHIFT);
}

/**
 * @brief Return VDD2 current fields from CURR_CAPABILITIES2_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return UHS-II VDD2 current capability bitmap containing
 *         MAX_CUR_VDD2_18V[7:0]. The field uses the SDHCI current encoding:
 *         0 means another source, 1 means 4 mA, 2 means 8 mA,
 *         3 means 13 mA, and 255 means 1020 mA.
 */
static inline uint32_t ll_msc_current_capabilities2_get(const msc_regs_t *mscx)
{
    return mscx->curr_capabilities2_r;
}

/**
 * @brief Return CURR_CAPABILITIES2_R.MAX_CUR_VDD2_18V.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return UHS-II VDD2 1.8 V maximum-current encoding: 0 means another source,
 *         1 means 4 mA, 2 means 8 mA, 3 means 13 mA, and 255 means 1020 mA.
 */
static inline uint8_t ll_msc_max_current_vdd2_1v8_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->curr_capabilities2_r,
                                          MSC_CURR_CAPABILITIES2_R_MAX_CUR_VDD2_18V_MASK,
                                          MSC_CURR_CAPABILITIES2_R_MAX_CUR_VDD2_18V_SHIFT);
}

/**
 * @brief Force auto-command error events through FORCE_AUTO_CMD_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param force_mask W1S bitmap for AUTO_CMD_STAT_R bits C_NOT_A_C12[7],
 *        A_C_RESP_ERR[5], A_C_IDX_ERR[4], A_C_EBIT_ERR[3], A_C_CRC_ERR[2],
 *        A_C_TOUT_ERR[1], and A_C12_NOT_EXEC[0]. Writing 1 sets the matching
 *        event; writing 0 has no effect.
 */
static inline void ll_msc_force_auto_command_status(msc_regs_t *mscx, uint16_t force_mask)
{
    mscx->force_auto_cmd_stat_r = force_mask;
}

/**
 * @brief Force error interrupt events through FORCE_ERROR_INT_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param force_mask W1S bitmap using ERROR_INT_STAT_R bit positions; writing
 *        1 forces the matching error event, writing 0 has no effect.
 */
static inline void ll_msc_force_error_interrupt_status(msc_regs_t *mscx, uint16_t force_mask)
{
    mscx->force_error_int_stat_r = force_mask;
}

/**
 * @brief Return ADMA error status from ADMA_ERR_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return ADMA error-state and length-error field bitmap.
 */
static inline uint32_t ll_msc_adma_error_status_get(const msc_regs_t *mscx)
{
    return mscx->adma_err_stat_r;
}

/**
 * @brief Check ADMA_ERR_STAT_R.ADMA_LEN_ERR.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when an ADMA length mismatch was detected.
 */
static inline bool ll_msc_is_adma_length_error(const msc_regs_t *mscx)
{
    return (mscx->adma_err_stat_r & MSC_ADMA_ERR_STAT_R_ADMA_LEN_ERR_MASK) != 0U;
}

/**
 * @brief Return ADMA_ERR_STAT_R.ADMA_ERR_STA.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return ADMA state encoding: 0 stopped DMA, 1 fetching descriptor,
 *         2 unused or not set, 3 transferring data. State 1 points the ADMA
 *         system address to the error descriptor; states 0 and 3 point it to
 *         the next error descriptor location.
 */
static inline uint8_t ll_msc_adma_error_state_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->adma_err_stat_r,
                                          MSC_ADMA_ERR_STAT_R_ADMA_ERR_STA_MASK,
                                          MSC_ADMA_ERR_STAT_R_ADMA_ERR_STA_SHIFT);
}

/**
 * @brief Set the 64-bit ADMA address in ADMA_SA_LOW_R/HIGH_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param address 64-bit ADMA system address split into low/high words. The
 *        caller must meet the ADMA table or transfer alignment requirements.
 */
static inline void ll_msc_adma_address_set(msc_regs_t *mscx, uint64_t address)
{
    mscx->adma_sa_low_r = (uint32_t)address;
    mscx->adma_sa_high_r = (uint32_t)(address >> 32U);
}

/**
 * @brief Return the 64-bit ADMA address from ADMA_SA_LOW_R/HIGH_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return 64-bit ADMA address combined from high and low registers.
 */
static inline uint64_t ll_msc_adma_address_get(const msc_regs_t *mscx)
{
    return ((uint64_t)mscx->adma_sa_high_r << 32U) | mscx->adma_sa_low_r;
}

/**
 * @brief Set the 64-bit ADMA3 descriptor address in ADMA_ID_LOW_R/HIGH_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param address 64-bit ADMA3 integrated descriptor address. The caller must
 *        meet the descriptor alignment requirements.
 */
static inline void ll_msc_adma_id_address_set(msc_regs_t *mscx, uint64_t address)
{
    mscx->adma_id_low_r = (uint32_t)address;
    mscx->adma_id_high_r = (uint32_t)(address >> 32U);
}

/**
 * @brief Return the 64-bit ADMA3 descriptor address from ADMA_ID_LOW_R/HIGH_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return 64-bit ADMA3 integrated descriptor address.
 */
static inline uint64_t ll_msc_adma_id_address_get(const msc_regs_t *mscx)
{
    return ((uint64_t)mscx->adma_id_high_r << 32U) | mscx->adma_id_low_r;
}

/**
 * @brief Return a preset value register selected by speed-mode index.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param preset_index Preset register selector.
 * @note A value outside msc_preset_index_t falls back to PRESET_UHS2_R.
 * @return Preset register bitmap containing frequency, clock generator, and driver.
 */
static inline uint16_t ll_msc_preset_value_get(const msc_regs_t *mscx,
                                               msc_preset_index_t preset_index)
{
    uint16_t preset;

    switch (preset_index) {
    case MSC_PRESET_INIT:
        preset = mscx->preset_init_r;
        break;
    case MSC_PRESET_DS:
        preset = mscx->preset_ds_r;
        break;
    case MSC_PRESET_HS:
        preset = mscx->preset_hs_r;
        break;
    case MSC_PRESET_SDR12:
        preset = mscx->preset_sdr12_r;
        break;
    case MSC_PRESET_SDR25:
        preset = mscx->preset_sdr25_r;
        break;
    case MSC_PRESET_SDR50:
        preset = mscx->preset_sdr50_r;
        break;
    case MSC_PRESET_SDR104_HS200:
        preset = mscx->preset_sdr104_r;
        break;
    case MSC_PRESET_DDR50:
        preset = mscx->preset_ddr50_r;
        break;
    case MSC_PRESET_UHS2_HS400:
    default:
        preset = mscx->preset_uhs2_r;
        break;
    }

    return preset;
}

/**
 * @brief Return PRESET_R.DRV_SEL_VAL from a preset register.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param preset_index Preset register selector.
 * @return Driver strength encoding: 0 TYPEB, 1 TYPEA, 2 TYPEC, 3 TYPED.
 *         The field is meaningful for 1.8 V signaling and meaningless for
 *         3.3 V signaling.
 */
static inline uint8_t ll_msc_preset_driver_strength_get(const msc_regs_t *mscx,
                                                        msc_preset_index_t preset_index)
{
    uint16_t preset = ll_msc_preset_value_get(mscx, preset_index);

    return (uint8_t)((preset & MSC_PRESET_R_DRV_SEL_VAL_MASK) >> MSC_PRESET_R_DRV_SEL_VAL_SHIFT);
}

/**
 * @brief Return PRESET_R.CLK_GEN_SEL_VAL from a preset register.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param preset_index Preset register selector.
 * @return true when the programmable clock generator is selected, false when
 *         the fixed clock generator is selected.
 */
static inline bool ll_msc_preset_clock_generator_select_get(const msc_regs_t *mscx,
                                                            msc_preset_index_t preset_index)
{
    uint16_t preset = ll_msc_preset_value_get(mscx, preset_index);

    return (preset & MSC_PRESET_R_CLK_GEN_SEL_VAL_MASK) != 0U;
}

/**
 * @brief Return PRESET_R.FREQ_SEL_VAL from a preset register.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param preset_index Preset register selector.
 * @return Frequency select field.
 */
static inline uint16_t ll_msc_preset_frequency_select_get(const msc_regs_t *mscx,
                                                          msc_preset_index_t preset_index)
{
    uint16_t preset = ll_msc_preset_value_get(mscx, preset_index);

    return (uint16_t)((preset & MSC_PRESET_R_FREQ_SEL_VAL_MASK) >> MSC_PRESET_R_FREQ_SEL_VAL_SHIFT);
}

/**
 * @brief Return slot interrupt status from SLOT_INTR_STATUS_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Slot interrupt status bitmap.
 */
static inline uint16_t ll_msc_slot_interrupt_status_get(const msc_regs_t *mscx)
{
    return mscx->slot_intr_status_r;
}

/**
 * @brief Return SLOT_INTR_STATUS_R.INTR_SLOT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Interrupting slot bitmap; bit0 is slot 1, bit1 is slot 2, up to
 *         bit7 for slot 8.
 */
static inline uint8_t ll_msc_interrupting_slot_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_16((uintptr_t)&mscx->slot_intr_status_r,
                                          MSC_SLOT_INTR_STATUS_R_INTR_SLOT_MASK,
                                          MSC_SLOT_INTR_STATUS_R_INTR_SLOT_SHIFT);
}

/**
 * @brief Return the host controller version from HOST_CNTRL_VERS_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Host controller version bitmap with vendor and specification fields.
 */
static inline uint16_t ll_msc_host_version_get(const msc_regs_t *mscx)
{
    return mscx->host_cntrl_vers_r;
}

/**
 * @brief Return HOST_CNTRL_VERS_R.VENDOR_VERSION_NUM.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Vendor version number field encoding.
 */
static inline uint8_t ll_msc_host_vendor_version_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_16((uintptr_t)&mscx->host_cntrl_vers_r,
                                          MSC_HOST_CNTRL_VERS_R_VENDOR_VERSION_NUM_MASK,
                                          MSC_HOST_CNTRL_VERS_R_VENDOR_VERSION_NUM_SHIFT);
}

/**
 * @brief Return HOST_CNTRL_VERS_R.SPEC_VERSION_NUM.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Specification version number field encoding.
 */
static inline uint8_t ll_msc_host_spec_version_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_16((uintptr_t)&mscx->host_cntrl_vers_r,
                                          MSC_HOST_CNTRL_VERS_R_SPEC_VERSION_NUM_MASK,
                                          MSC_HOST_CNTRL_VERS_R_SPEC_VERSION_NUM_SHIFT);
}

/**
 * @brief Return the MSHC version ID from MSHC_VER_ID_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return MSHC version ID register value.
 */
static inline uint32_t ll_msc_mshc_version_id_get(const msc_regs_t *mscx)
{
    return mscx->mshc_ver_id_r;
}

/**
 * @brief Return MSHC_VER_ID_R.VALUE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return MSHC version ID value field.
 */
static inline uint32_t ll_msc_mshc_version_id_value_get(const msc_regs_t *mscx)
{
    return im_mmio_field_read_32((uintptr_t)&mscx->mshc_ver_id_r,
                                 MSC_MSHC_VER_R_VALUE_MASK,
                                 MSC_MSHC_VER_R_VALUE_SHIFT);
}

/**
 * @brief Return the MSHC version type from MSHC_VER_TYPE_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return MSHC version type register value.
 */
static inline uint32_t ll_msc_mshc_version_type_get(const msc_regs_t *mscx)
{
    return mscx->mshc_ver_type_r;
}

/**
 * @brief Return MSHC_VER_TYPE_R.VALUE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return MSHC version type value field.
 */
static inline uint32_t ll_msc_mshc_version_type_value_get(const msc_regs_t *mscx)
{
    return im_mmio_field_read_32((uintptr_t)&mscx->mshc_ver_type_r,
                                 MSC_MSHC_VER_R_VALUE_MASK,
                                 MSC_MSHC_VER_R_VALUE_SHIFT);
}

/**
 * @brief Write the complete vendor control word to MSHC_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete MSHC_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_mshc_control_set(msc_regs_t *mscx, uint32_t control)
{
    mscx->mshc_ctrl_r = control;
}

/**
 * @brief Return the current vendor control word from MSHC_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return MSHC_CTRL_R bitmap.
 */
static inline uint32_t ll_msc_mshc_control_get(const msc_regs_t *mscx)
{
    return mscx->mshc_ctrl_r;
}

/**
 * @brief Disable software clock gating by setting MSHC_CTRL_R.SW_CG_DIS.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_software_clock_gating_disable(msc_regs_t *mscx)
{
    mscx->mshc_ctrl_r |= MSC_MSHC_CTRL_R_SW_CG_DIS_MASK;
}

/**
 * @brief Allow software clock gating by clearing MSHC_CTRL_R.SW_CG_DIS.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_software_clock_gating_enable(msc_regs_t *mscx)
{
    mscx->mshc_ctrl_r &= ~MSC_MSHC_CTRL_R_SW_CG_DIS_MASK;
}

/**
 * @brief Check whether MSHC_CTRL_R.SW_CG_DIS disables software clock gating.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when software clock gating is disabled.
 */
static inline bool ll_msc_is_software_clock_gating_disabled(const msc_regs_t *mscx)
{
    return (mscx->mshc_ctrl_r & MSC_MSHC_CTRL_R_SW_CG_DIS_MASK) != 0U;
}

/**
 * @brief Enable command conflict checking by setting MSHC_CTRL_R.CMD_CONFLICT_CHECK.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_command_conflict_check_enable(msc_regs_t *mscx)
{
    mscx->mshc_ctrl_r |= MSC_MSHC_CTRL_R_CMD_CONFLICT_CHECK_MASK;
}

/**
 * @brief Disable command conflict checking by clearing MSHC_CTRL_R.CMD_CONFLICT_CHECK.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_command_conflict_check_disable(msc_regs_t *mscx)
{
    mscx->mshc_ctrl_r &= ~MSC_MSHC_CTRL_R_CMD_CONFLICT_CHECK_MASK;
}

/**
 * @brief Check whether MSHC_CTRL_R.CMD_CONFLICT_CHECK is enabled.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when command conflict checking is enabled.
 */
static inline bool ll_msc_is_command_conflict_check_enabled(const msc_regs_t *mscx)
{
    return (mscx->mshc_ctrl_r & MSC_MSHC_CTRL_R_CMD_CONFLICT_CHECK_MASK) != 0U;
}

/**
 * @brief Write the complete eMMC control word to EMMC_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete EMMC_CTRL_R bitmap. Preserve reserved bits; RST_N is
 *        active-low and DISABLE_* fields use inverse enable semantics.
 */
static inline void ll_msc_emmc_control_set(msc_regs_t *mscx, uint32_t control)
{
    mscx->emmc_ctrl_r = control;
}

/**
 * @brief Return the current eMMC control word from EMMC_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return EMMC_CTRL_R bitmap.
 */
static inline uint32_t ll_msc_emmc_control_get(const msc_regs_t *mscx)
{
    return mscx->emmc_ctrl_r;
}

/**
 * @brief Disable CQE data prefetch by setting EMMC_CTRL_R.CQE_PREFETCH_DISABLE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_cqe_prefetch_disable(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r |= MSC_EMMC_CTRL_R_CQE_PREFETCH_DISABLE_MASK;
}

/**
 * @brief Enable CQE data prefetch by clearing EMMC_CTRL_R.CQE_PREFETCH_DISABLE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_cqe_prefetch_enable(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r &= ~MSC_EMMC_CTRL_R_CQE_PREFETCH_DISABLE_MASK;
}

/**
 * @brief Check whether EMMC_CTRL_R.CQE_PREFETCH_DISABLE disables CQE prefetch.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when CQE data prefetch is disabled.
 */
static inline bool ll_msc_is_cqe_prefetch_disabled(const msc_regs_t *mscx)
{
    return (mscx->emmc_ctrl_r & MSC_EMMC_CTRL_R_CQE_PREFETCH_DISABLE_MASK) != 0U;
}

/**
 * @brief Select the alternate CQE task arbitration algorithm.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Sets EMMC_CTRL_R.CQE_ALGO_SEL. Configure this field while CQE is disabled.
 */
static inline void ll_msc_cqe_alternate_algorithm_select(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r |= MSC_EMMC_CTRL_R_CQE_ALGO_SEL_MASK;
}

/**
 * @brief Select the default CQE task arbitration algorithm.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @note Clears EMMC_CTRL_R.CQE_ALGO_SEL. Configure this field while CQE is disabled.
 */
static inline void ll_msc_cqe_default_algorithm_select(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r &= ~MSC_EMMC_CTRL_R_CQE_ALGO_SEL_MASK;
}

/**
 * @brief Check whether EMMC_CTRL_R.CQE_ALGO_SEL selects the alternate CQE algorithm.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the alternate CQE task arbitration algorithm is selected.
 */
static inline bool ll_msc_is_cqe_alternate_algorithm_selected(const msc_regs_t *mscx)
{
    return (mscx->emmc_ctrl_r & MSC_EMMC_CTRL_R_CQE_ALGO_SEL_MASK) != 0U;
}

/**
 * @brief Drive the eMMC reset pad by setting EMMC_CTRL_R.EMMC_RST_N_OE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_emmc_reset_output_enable(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r |= MSC_EMMC_CTRL_R_EMMC_RST_N_OE_MASK;
}

/**
 * @brief Stop driving the eMMC reset pad by clearing EMMC_CTRL_R.EMMC_RST_N_OE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_emmc_reset_output_disable(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r &= ~MSC_EMMC_CTRL_R_EMMC_RST_N_OE_MASK;
}

/**
 * @brief Check whether EMMC_CTRL_R.EMMC_RST_N_OE drives the reset pad.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the controller drives EMMC_RST_N.
 */
static inline bool ll_msc_is_emmc_reset_output_enabled(const msc_regs_t *mscx)
{
    return (mscx->emmc_ctrl_r & MSC_EMMC_CTRL_R_EMMC_RST_N_OE_MASK) != 0U;
}

/**
 * @brief Deassert active-low reset by setting EMMC_CTRL_R.EMMC_RST_N.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_emmc_reset_release(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r |= MSC_EMMC_CTRL_R_EMMC_RST_N_MASK;
}

/**
 * @brief Assert active-low reset by clearing EMMC_CTRL_R.EMMC_RST_N.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_emmc_reset_assert(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r &= ~MSC_EMMC_CTRL_R_EMMC_RST_N_MASK;
}

/**
 * @brief Check whether EMMC_CTRL_R.EMMC_RST_N releases active-low reset.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when eMMC reset is deasserted.
 */
static inline bool ll_msc_is_emmc_reset_released(const msc_regs_t *mscx)
{
    return (mscx->emmc_ctrl_r & MSC_EMMC_CTRL_R_EMMC_RST_N_MASK) != 0U;
}

/**
 * @brief Mask eMMC write-data CRC errors by setting EMMC_CTRL_R.DISABLE_DATA_CRC_CHK.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_data_crc_check_disable(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r |= MSC_EMMC_CTRL_R_DISABLE_DATA_CRC_CHK_MASK;
}

/**
 * @brief Enable eMMC CRC checking by clearing EMMC_CTRL_R.DISABLE_DATA_CRC_CHK.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_data_crc_check_enable(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r &= ~MSC_EMMC_CTRL_R_DISABLE_DATA_CRC_CHK_MASK;
}

/**
 * @brief Check whether EMMC_CTRL_R.DISABLE_DATA_CRC_CHK masks data CRC checks.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when data CRC checking is disabled.
 */
static inline bool ll_msc_is_data_crc_check_disabled(const msc_regs_t *mscx)
{
    return (mscx->emmc_ctrl_r & MSC_EMMC_CTRL_R_DISABLE_DATA_CRC_CHK_MASK) != 0U;
}

/**
 * @brief Select eMMC mode by setting EMMC_CTRL_R.CARD_IS_EMMC.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_emmc_card_select(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r |= MSC_EMMC_CTRL_R_CARD_IS_EMMC_MASK;
}

/**
 * @brief Select non-eMMC mode by clearing EMMC_CTRL_R.CARD_IS_EMMC.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_non_emmc_card_select(msc_regs_t *mscx)
{
    mscx->emmc_ctrl_r &= ~MSC_EMMC_CTRL_R_CARD_IS_EMMC_MASK;
}

/**
 * @brief Check whether EMMC_CTRL_R.CARD_IS_EMMC selects eMMC mode.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for eMMC mode, false for non-eMMC mode.
 */
static inline bool ll_msc_is_emmc_card_selected(const msc_regs_t *mscx)
{
    return (mscx->emmc_ctrl_r & MSC_EMMC_CTRL_R_CARD_IS_EMMC_MASK) != 0U;
}

/**
 * @brief Write the complete tuning control word to AT_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete AT_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_auto_tuning_control_set(msc_regs_t *mscx, uint32_t control)
{
    mscx->at_ctrl_r = control;
}

/**
 * @brief Return the current tuning control word from AT_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return AT_CTRL_R bitmap.
 */
static inline uint32_t ll_msc_auto_tuning_control_get(const msc_regs_t *mscx)
{
    return mscx->at_ctrl_r;
}

/**
 * @brief Set the tuning window threshold in AT_CTRL_R.SWIN_TH_VAL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param threshold Sampling-window threshold field, 0 through 255; active with
 *        SWIN_TH_EN and programmable only when SAMPLE_CLK_SEL is 0.
 */
static inline void ll_msc_tuning_window_threshold_set(msc_regs_t *mscx, uint8_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&mscx->at_ctrl_r,
                           MSC_AT_CTRL_R_SWIN_TH_VAL_MASK,
                           MSC_AT_CTRL_R_SWIN_TH_VAL_SHIFT,
                           threshold);
}

/**
 * @brief Return AT_CTRL_R.SWIN_TH_VAL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Sampling-window threshold field, 0 through 255.
 */
static inline uint8_t ll_msc_tuning_window_threshold_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->at_ctrl_r,
                                          MSC_AT_CTRL_R_SWIN_TH_VAL_MASK,
                                          MSC_AT_CTRL_R_SWIN_TH_VAL_SHIFT);
}

/**
 * @brief Set AT_CTRL_R.POST_CHANGE_DLY after tuning phase changes.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param delay Post-change delay field, 0 through 3, in cclk cycles.
 */
static inline void ll_msc_tuning_post_change_delay_set(msc_regs_t *mscx, uint8_t delay)
{
    im_mmio_field_write_32((uintptr_t)&mscx->at_ctrl_r,
                           MSC_AT_CTRL_R_POST_CHANGE_DLY_MASK,
                           MSC_AT_CTRL_R_POST_CHANGE_DLY_SHIFT,
                           delay);
}

/**
 * @brief Return AT_CTRL_R.POST_CHANGE_DLY.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Post-change delay field, 0 through 3, in cclk cycles.
 */
static inline uint8_t ll_msc_tuning_post_change_delay_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->at_ctrl_r,
                                          MSC_AT_CTRL_R_POST_CHANGE_DLY_MASK,
                                          MSC_AT_CTRL_R_POST_CHANGE_DLY_SHIFT);
}

/**
 * @brief Set AT_CTRL_R.PRE_CHANGE_DLY before tuning phase changes.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param delay Pre-change delay field, 0 through 3, in cclk cycles.
 */
static inline void ll_msc_tuning_pre_change_delay_set(msc_regs_t *mscx, uint8_t delay)
{
    im_mmio_field_write_32((uintptr_t)&mscx->at_ctrl_r,
                           MSC_AT_CTRL_R_PRE_CHANGE_DLY_MASK,
                           MSC_AT_CTRL_R_PRE_CHANGE_DLY_SHIFT,
                           delay);
}

/**
 * @brief Return AT_CTRL_R.PRE_CHANGE_DLY.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Pre-change delay field, 0 through 3, in cclk cycles.
 */
static inline uint8_t ll_msc_tuning_pre_change_delay_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->at_ctrl_r,
                                          MSC_AT_CTRL_R_PRE_CHANGE_DLY_MASK,
                                          MSC_AT_CTRL_R_PRE_CHANGE_DLY_SHIFT);
}

/**
 * @brief Stop card clock during phase changes by setting AT_CTRL_R.TUNE_CLK_STOP_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_tuning_clock_stop_enable(msc_regs_t *mscx)
{
    mscx->at_ctrl_r |= MSC_AT_CTRL_R_TUNE_CLK_STOP_EN_MASK;
}

/**
 * @brief Keep card clock running by clearing AT_CTRL_R.TUNE_CLK_STOP_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_tuning_clock_stop_disable(msc_regs_t *mscx)
{
    mscx->at_ctrl_r &= ~MSC_AT_CTRL_R_TUNE_CLK_STOP_EN_MASK;
}

/**
 * @brief Check whether AT_CTRL_R.TUNE_CLK_STOP_EN stops the clock during tuning changes.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when card clock stop is enabled for phase changes.
 */
static inline bool ll_msc_is_tuning_clock_stop_enabled(const msc_regs_t *mscx)
{
    return (mscx->at_ctrl_r & MSC_AT_CTRL_R_TUNE_CLK_STOP_EN_MASK) != 0U;
}

/**
 * @brief Enable software-managed tuning by setting AT_CTRL_R.SW_TUNE_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_software_tuning_enable(msc_regs_t *mscx)
{
    mscx->at_ctrl_r |= MSC_AT_CTRL_R_SW_TUNE_EN_MASK;
}

/**
 * @brief Use default tuning by clearing AT_CTRL_R.SW_TUNE_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_software_tuning_disable(msc_regs_t *mscx)
{
    mscx->at_ctrl_r &= ~MSC_AT_CTRL_R_SW_TUNE_EN_MASK;
}

/**
 * @brief Check whether AT_CTRL_R.SW_TUNE_EN enables software-managed tuning.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when software tuning is enabled.
 */
static inline bool ll_msc_is_software_tuning_enabled(const msc_regs_t *mscx)
{
    return (mscx->at_ctrl_r & MSC_AT_CTRL_R_SW_TUNE_EN_MASK) != 0U;
}

/**
 * @brief Enable tuning-error reporting by setting AT_CTRL_R.RPT_TUNE_ERR.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_tuning_error_report_enable(msc_regs_t *mscx)
{
    mscx->at_ctrl_r |= MSC_AT_CTRL_R_RPT_TUNE_ERR_MASK;
}

/**
 * @brief Disable tuning-error reporting by clearing AT_CTRL_R.RPT_TUNE_ERR.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_tuning_error_report_disable(msc_regs_t *mscx)
{
    mscx->at_ctrl_r &= ~MSC_AT_CTRL_R_RPT_TUNE_ERR_MASK;
}

/**
 * @brief Check whether AT_CTRL_R.RPT_TUNE_ERR enables tuning-error reporting.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when tuning-error reporting is enabled.
 */
static inline bool ll_msc_is_tuning_error_report_enabled(const msc_regs_t *mscx)
{
    return (mscx->at_ctrl_r & MSC_AT_CTRL_R_RPT_TUNE_ERR_MASK) != 0U;
}

/**
 * @brief Select first matching window by setting AT_CTRL_R.SWIN_TH_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_first_matching_tuning_window_select(msc_regs_t *mscx)
{
    mscx->at_ctrl_r |= MSC_AT_CTRL_R_SWIN_TH_EN_MASK;
}

/**
 * @brief Select the widest tuning window by clearing AT_CTRL_R.SWIN_TH_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_widest_tuning_window_select(msc_regs_t *mscx)
{
    mscx->at_ctrl_r &= ~MSC_AT_CTRL_R_SWIN_TH_EN_MASK;
}

/**
 * @brief Check whether AT_CTRL_R.SWIN_TH_EN selects the first matching window.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true for first matching window, false for widest tuning window.
 */
static inline bool ll_msc_is_first_matching_tuning_window_selected(const msc_regs_t *mscx)
{
    return (mscx->at_ctrl_r & MSC_AT_CTRL_R_SWIN_TH_EN_MASK) != 0U;
}

/**
 * @brief Return tuning status from AT_STAT_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return AT_STAT_R bitmap containing PH_SEL_CODE.
 */
static inline uint32_t ll_msc_auto_tuning_status_get(const msc_regs_t *mscx)
{
    return mscx->at_stat_r;
}

/**
 * @brief Set the software-selected sampling phase in AT_STAT_R.PH_SEL_CODE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param phase_code Sampling phase code, 0 through 7. Write this field only
 *        when software tuning is enabled by AT_CTRL_R.SW_TUNE_EN.
 */
static inline void ll_msc_phase_select_code_set(msc_regs_t *mscx, uint8_t phase_code)
{
    im_mmio_field_write_32((uintptr_t)&mscx->at_stat_r,
                           MSC_AT_STAT_R_PH_SEL_CODE_MASK,
                           MSC_AT_STAT_R_PH_SEL_CODE_SHIFT,
                           phase_code);
}

/**
 * @brief Return the selected sampling phase from AT_STAT_R.PH_SEL_CODE.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Sampling phase code field encoding, 0 through 7.
 */
static inline uint8_t ll_msc_phase_select_code_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->at_stat_r,
                                          MSC_AT_STAT_R_PH_SEL_CODE_MASK,
                                          MSC_AT_STAT_R_PH_SEL_CODE_SHIFT);
}

/**
 * @brief Write the complete low-power control word to LP_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param control Complete LP_CTRL_R bitmap. Preserve reserved and unrelated
 *        bits when composing this value.
 */
static inline void ll_msc_low_power_control_set(msc_regs_t *mscx, uint32_t control)
{
    mscx->lp_ctrl_r = control;
}

/**
 * @brief Return the current low-power control word from LP_CTRL_R.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return LP_CTRL_R bitmap.
 */
static inline uint32_t ll_msc_low_power_control_get(const msc_regs_t *mscx)
{
    return mscx->lp_ctrl_r;
}

/**
 * @brief Set the buffered-write low-power threshold in LP_CTRL_R.LP_TH_VAL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param threshold Threshold field, 0 through 255; compared with
 *        XFER_BLOCK_SIZE - LP_TH_VAL for buffered write data; active when
 *        LP_TH_EN is set.
 */
static inline void ll_msc_low_power_threshold_set(msc_regs_t *mscx, uint8_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&mscx->lp_ctrl_r,
                           MSC_LP_CTRL_R_LP_TH_VAL_MASK,
                           MSC_LP_CTRL_R_LP_TH_VAL_SHIFT,
                           threshold);
}

/**
 * @brief Return LP_CTRL_R.LP_TH_VAL.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Threshold field, 0 through 255; compared with
 *         XFER_BLOCK_SIZE - LP_TH_VAL for buffered write data; active when
 *         LP_TH_EN is set.
 */
static inline uint8_t ll_msc_low_power_threshold_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->lp_ctrl_r,
                                          MSC_LP_CTRL_R_LP_TH_VAL_MASK,
                                          MSC_LP_CTRL_R_LP_TH_VAL_SHIFT);
}

/**
 * @brief Enable write-wait low-power threshold by setting LP_CTRL_R.LP_TH_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_low_power_threshold_enable(msc_regs_t *mscx)
{
    mscx->lp_ctrl_r |= MSC_LP_CTRL_R_LP_TH_EN_MASK;
}

/**
 * @brief Disable write-wait low-power threshold by clearing LP_CTRL_R.LP_TH_EN.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 */
static inline void ll_msc_low_power_threshold_disable(msc_regs_t *mscx)
{
    mscx->lp_ctrl_r &= ~MSC_LP_CTRL_R_LP_TH_EN_MASK;
}

/**
 * @brief Check whether LP_CTRL_R.LP_TH_EN enables the low-power threshold.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return true when the write-wait low-power threshold is enabled.
 */
static inline bool ll_msc_is_low_power_threshold_enabled(const msc_regs_t *mscx)
{
    return (mscx->lp_ctrl_r & MSC_LP_CTRL_R_LP_TH_EN_MASK) != 0U;
}

/**
 * @brief Set the idle card-clock gating delay in LP_CTRL_R.LP_CNT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @param count Idle-cycle count field, 0 through 127 clocks; used when
 *        CARD_LP_EN is set.
 */
static inline void ll_msc_low_power_count_set(msc_regs_t *mscx, uint8_t count)
{
    im_mmio_field_write_32((uintptr_t)&mscx->lp_ctrl_r,
                           MSC_LP_CTRL_R_LP_CNT_MASK,
                           MSC_LP_CTRL_R_LP_CNT_SHIFT,
                           count);
}

/**
 * @brief Return LP_CTRL_R.LP_CNT.
 * @param mscx Valid MSC register block pointer; must not be NULL.
 * @return Idle-cycle count field, 0 through 127 clocks.
 */
static inline uint8_t ll_msc_low_power_count_get(const msc_regs_t *mscx)
{
    return (uint8_t)im_mmio_field_read_32((uintptr_t)&mscx->lp_ctrl_r,
                                          MSC_LP_CTRL_R_LP_CNT_MASK,
                                          MSC_LP_CTRL_R_LP_CNT_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_MSC_H */
