/**
 * @file ll_isp_wdma.h
 * @brief Inline low-level helpers for the G32S10 GPL_WDMA block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and register-encoded values within field
 *       range.
 */
#ifndef LL_ISP_WDMA_H
#define LL_ISP_WDMA_H

#include "isp_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read GPL_WDMA software version register.
 * @param ispx ISP register block pointer.
 * @return GPL_WDMA software version register value.
 */
static inline uint32_t ll_isp_wdma_read_soft_version(
    const isp_regs_t *ispx)
{
    return ispx->wdma.soft_version;
}

/**
 * @brief Read GPL_WDMA hardware version register.
 * @param ispx ISP register block pointer.
 * @return GPL_WDMA hardware version register value.
 */
static inline uint32_t ll_isp_wdma_read_hard_version(
    const isp_regs_t *ispx)
{
    return ispx->wdma.hard_version;
}

/**
 * @brief Request GPL_WDMA software reset.
 * @param ispx ISP register block pointer.
 * @note Set SOFT_RESET to 1. Hardware stops and resets GPL_WDMA after the bus
 *       becomes idle.
 */
static inline void ll_isp_wdma_request_soft_reset(isp_regs_t *ispx)
{
    ispx->wdma.soft_reset |= LL_ISP_WDMA_SOFT_RESET_MASK;
}

/**
 * @brief Clear GPL_WDMA software reset request bit.
 * @param ispx ISP register block pointer.
 * @note Clear SOFT_RESET to 0 after the required reset delay when software
 *       wants the reset request bit to read back 0.
 */
static inline void ll_isp_wdma_clear_soft_reset(isp_regs_t *ispx)
{
    ispx->wdma.soft_reset &= ~LL_ISP_WDMA_SOFT_RESET_MASK;
}

/**
 * @brief Check whether GPL_WDMA software reset request is set.
 * @param ispx ISP register block pointer.
 * @return true when SOFT_RESET is 1, otherwise false.
 */
static inline bool ll_isp_wdma_is_soft_reset_requested(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.soft_reset,
                            LL_ISP_WDMA_SOFT_RESET_MASK,
                            LL_ISP_WDMA_SOFT_RESET_SHIFT) != 0U;
}

/**
 * @brief Program GPL_WDMA dump source selector.
 * @param ispx ISP register block pointer.
 * @param mux_sel MUX_SEL value selecting the pipeline position to dump.
 */
static inline void ll_isp_wdma_set_mux_sel(isp_regs_t *ispx,
                                           uint8_t mux_sel)
{
    ispx->wdma.mux_sel = im_field_write_32(ispx->wdma.mux_sel,
                                           LL_ISP_WDMA_MUX_SEL_MASK,
                                           LL_ISP_WDMA_MUX_SEL_SHIFT,
                                           mux_sel);
}

/**
 * @brief Read GPL_WDMA dump source selector.
 * @param ispx ISP register block pointer.
 * @return MUX_SEL value selecting the pipeline position to dump.
 */
static inline uint32_t ll_isp_wdma_get_mux_sel(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.mux_sel,
                            LL_ISP_WDMA_MUX_SEL_MASK,
                            LL_ISP_WDMA_MUX_SEL_SHIFT);
}

/**
 * @brief Program GPL_WDMA dump data type.
 * @param ispx ISP register block pointer.
 * @param data_type DUMP_DATA_TYPE value: 0 for RAW8/Y, 1 for RAW10/12/16/UV,
 *        2 for RAW32/RGB888, 4 for dual YUV420, 5 for dual DOL_RAW16, 6 for
 *        dual YUV422.
 */
static inline void ll_isp_wdma_set_dump_data_type(
    isp_regs_t *ispx,
    uint8_t data_type)
{
    ispx->wdma.mux_sel = im_field_write_32(ispx->wdma.mux_sel,
                                           LL_ISP_WDMA_DUMP_DATA_TYPE_MASK,
                                           LL_ISP_WDMA_DUMP_DATA_TYPE_SHIFT,
                                           data_type);
}

/**
 * @brief Read GPL_WDMA dump data type.
 * @param ispx ISP register block pointer.
 * @return DUMP_DATA_TYPE value: 0 for RAW8/Y, 1 for RAW10/12/16/UV, 2 for
 *         RAW32/RGB888, 4 for dual YUV420, 5 for dual DOL_RAW16, 6 for dual
 *         YUV422.
 */
static inline uint32_t ll_isp_wdma_get_dump_data_type(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.mux_sel,
                            LL_ISP_WDMA_DUMP_DATA_TYPE_MASK,
                            LL_ISP_WDMA_DUMP_DATA_TYPE_SHIFT);
}

/**
 * @brief Program GPL_WDMA dump data order.
 * @param ispx ISP register block pointer.
 * @param data_order DUMP_DATA_ORDER value selecting UV or RGB byte order for
 *        data types that support reordering.
 */
static inline void ll_isp_wdma_set_dump_data_order(
    isp_regs_t *ispx,
    uint8_t data_order)
{
    ispx->wdma.mux_sel = im_field_write_32(ispx->wdma.mux_sel,
                                           LL_ISP_WDMA_DUMP_DATA_ORDER_MASK,
                                           LL_ISP_WDMA_DUMP_DATA_ORDER_SHIFT,
                                           data_order);
}

/**
 * @brief Read GPL_WDMA dump data order.
 * @param ispx ISP register block pointer.
 * @return DUMP_DATA_ORDER value selecting UV or RGB byte order for data types
 *         that support reordering.
 */
static inline uint32_t ll_isp_wdma_get_dump_data_order(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.mux_sel,
                            LL_ISP_WDMA_DUMP_DATA_ORDER_MASK,
                            LL_ISP_WDMA_DUMP_DATA_ORDER_SHIFT);
}

/**
 * @brief Program GPL_WDMA Y or single-plane start address.
 * @param ispx ISP register block pointer.
 * @param address START_ADDR physical address. The address must be 8-byte
 *        aligned because hardware stores bits 28:3.
 * @note Writing START_ADDR provides the next Y/single-plane buffer address and
 *       starts WDMA work when the internal address FIFO accepts it.
 */
static inline void ll_isp_wdma_set_start_address(
    isp_regs_t *ispx,
    uint32_t address)
{
    ispx->wdma.start_addr = im_field_write_32(ispx->wdma.start_addr,
                                              LL_ISP_WDMA_START_ADDR_MASK,
                                              LL_ISP_WDMA_START_ADDR_SHIFT,
                                              address >> LL_ISP_WDMA_START_ADDR_SHIFT);
}

/**
 * @brief Read GPL_WDMA Y or single-plane start address.
 * @param ispx ISP register block pointer.
 * @return START_ADDR physical address reconstructed from bits 28:3.
 */
static inline uint32_t ll_isp_wdma_get_start_address(
    const isp_regs_t *ispx)
{
    uint32_t address = im_field_read_32(ispx->wdma.start_addr,
                                        LL_ISP_WDMA_START_ADDR_MASK,
                                        LL_ISP_WDMA_START_ADDR_SHIFT);

    return address << LL_ISP_WDMA_START_ADDR_SHIFT;
}

/**
 * @brief Program GPL_WDMA UV start address.
 * @param ispx ISP register block pointer.
 * @param address C_START_ADDR physical address. The address must be 8-byte
 *        aligned because hardware stores bits 28:3.
 * @note This field is used by dual-channel modes such as YUV420/YUV422.
 */
static inline void ll_isp_wdma_set_chroma_start_address(
    isp_regs_t *ispx,
    uint32_t address)
{
    ispx->wdma.c_start_addr = im_field_write_32(ispx->wdma.c_start_addr,
                                                LL_ISP_WDMA_C_START_ADDR_MASK,
                                                LL_ISP_WDMA_C_START_ADDR_SHIFT,
                                                address >> LL_ISP_WDMA_C_START_ADDR_SHIFT);
}

/**
 * @brief Read GPL_WDMA UV start address.
 * @param ispx ISP register block pointer.
 * @return C_START_ADDR physical address reconstructed from bits 28:3.
 */
static inline uint32_t ll_isp_wdma_get_chroma_start_address(
    const isp_regs_t *ispx)
{
    uint32_t address = im_field_read_32(ispx->wdma.c_start_addr,
                                        LL_ISP_WDMA_C_START_ADDR_MASK,
                                        LL_ISP_WDMA_C_START_ADDR_SHIFT);

    return address << LL_ISP_WDMA_C_START_ADDR_SHIFT;
}

/**
 * @brief Program GPL_WDMA Y or single-plane line stride.
 * @param ispx ISP register block pointer.
 * @param stride_bytes STRIDE value in bytes. The value must be 8-byte aligned
 *        because hardware stores stride_bytes >> 3.
 */
static inline void ll_isp_wdma_set_stride(isp_regs_t *ispx,
                                          uint32_t stride_bytes)
{
    ispx->wdma.stride = im_field_write_32(ispx->wdma.stride,
                                          LL_ISP_WDMA_STRIDE_MASK,
                                          LL_ISP_WDMA_STRIDE_SHIFT,
                                          stride_bytes >> LL_ISP_WDMA_STRIDE_SHIFT);
}

/**
 * @brief Read GPL_WDMA Y or single-plane line stride.
 * @param ispx ISP register block pointer.
 * @return STRIDE value in bytes reconstructed from bits 15:3.
 */
static inline uint32_t ll_isp_wdma_get_stride(
    const isp_regs_t *ispx)
{
    uint32_t stride = im_field_read_32(ispx->wdma.stride,
                                       LL_ISP_WDMA_STRIDE_MASK,
                                       LL_ISP_WDMA_STRIDE_SHIFT);

    return stride << LL_ISP_WDMA_STRIDE_SHIFT;
}

/**
 * @brief Program GPL_WDMA UV line stride.
 * @param ispx ISP register block pointer.
 * @param stride_bytes C_STRIDE value in bytes. The value must be 8-byte
 *        aligned because hardware stores stride_bytes >> 3.
 */
static inline void ll_isp_wdma_set_chroma_stride(
    isp_regs_t *ispx,
    uint32_t stride_bytes)
{
    ispx->wdma.stride = im_field_write_32(ispx->wdma.stride,
                                          LL_ISP_WDMA_C_STRIDE_MASK,
                                          LL_ISP_WDMA_C_STRIDE_SHIFT,
                                          stride_bytes >> LL_ISP_WDMA_STRIDE_SHIFT);
}

/**
 * @brief Read GPL_WDMA UV line stride.
 * @param ispx ISP register block pointer.
 * @return C_STRIDE value in bytes reconstructed from bits 31:19.
 */
static inline uint32_t ll_isp_wdma_get_chroma_stride(
    const isp_regs_t *ispx)
{
    uint32_t stride = im_field_read_32(ispx->wdma.stride,
                                       LL_ISP_WDMA_C_STRIDE_MASK,
                                       LL_ISP_WDMA_C_STRIDE_SHIFT);

    return stride << LL_ISP_WDMA_STRIDE_SHIFT;
}

/**
 * @brief Read GPL_WDMA Y or single-plane transfer done address.
 * @param ispx ISP register block pointer.
 * @return DONE_ADDR value reported by hardware after transfer completion.
 * @note Software can compare this value with START_ADDR to identify the
 *       completed buffer.
 */
static inline uint32_t ll_isp_wdma_read_done_address(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.done_addr,
                            LL_ISP_WDMA_DONE_ADDR_MASK,
                            LL_ISP_WDMA_DONE_ADDR_SHIFT);
}

/**
 * @brief Read GPL_WDMA UV transfer done address.
 * @param ispx ISP register block pointer.
 * @return C_DONE_ADDR value reported by hardware after transfer completion.
 * @note Software can compare this value with C_START_ADDR to identify the
 *       completed UV buffer in dual-channel modes.
 */
static inline uint32_t ll_isp_wdma_read_chroma_done_address(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.c_done_addr,
                            LL_ISP_WDMA_C_DONE_ADDR_MASK,
                            LL_ISP_WDMA_C_DONE_ADDR_SHIFT);
}

/**
 * @brief Check whether GPL_WDMA has started dump work.
 * @param ispx ISP register block pointer.
 * @return true when DUMP_EN bit0 is 1, otherwise false.
 * @note DUMP_EN is read-only and controlled by the internal address FIFO.
 */
static inline bool ll_isp_wdma_is_dump_enabled(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.dump_en,
                            LL_ISP_WDMA_DUMP_EN_MASK,
                            LL_ISP_WDMA_DUMP_EN_SHIFT) != 0U;
}

/**
 * @brief Read raw DBG_00_00 register.
 * @param ispx ISP register block pointer.
 * @return Raw Y start-address FIFO debug value.
 */
static inline uint32_t ll_isp_wdma_read_y_start_address_debug_raw(
    const isp_regs_t *ispx)
{
    return ispx->wdma.dbg_00_00;
}

/**
 * @brief Read raw DBG_01_01 register.
 * @param ispx ISP register block pointer.
 * @return Raw C start-address FIFO debug value.
 */
static inline uint32_t ll_isp_wdma_read_chroma_start_address_debug_raw(
    const isp_regs_t *ispx)
{
    return ispx->wdma.dbg_01_01;
}

/**
 * @brief Read raw DBG_02_02 register.
 * @param ispx ISP register block pointer.
 * @return Raw Y end-address FIFO debug value.
 */
static inline uint32_t ll_isp_wdma_read_y_end_address_debug_raw(
    const isp_regs_t *ispx)
{
    return ispx->wdma.dbg_02_02;
}

/**
 * @brief Read raw DBG_03_03 register.
 * @param ispx ISP register block pointer.
 * @return Raw C end-address FIFO debug value.
 */
static inline uint32_t ll_isp_wdma_read_chroma_end_address_debug_raw(
    const isp_regs_t *ispx)
{
    return ispx->wdma.dbg_03_03;
}

/**
 * @brief Get address FIFO free-entry count from a raw DBG_0x_0x value.
 * @param raw Raw DBG_00_00~DBG_03_03 register value.
 * @return addr_free_num_w field value, 0 through 4.
 */
static inline uint32_t ll_isp_wdma_get_address_fifo_free_count_from_raw(uint32_t raw)
{
    return im_field_read_32(raw,
                            LL_ISP_WDMA_ADDR_FREE_NUM_W_MASK,
                            LL_ISP_WDMA_ADDR_FREE_NUM_W_SHIFT);
}

/**
 * @brief Get address FIFO stored-data count from a raw DBG_0x_0x value.
 * @param raw Raw DBG_00_00~DBG_03_03 register value.
 * @return addr_data_num_w field value, 0 through 4.
 */
static inline uint32_t ll_isp_wdma_get_address_fifo_data_count_from_raw(uint32_t raw)
{
    return im_field_read_32(raw,
                            LL_ISP_WDMA_ADDR_DATA_NUM_W_MASK,
                            LL_ISP_WDMA_ADDR_DATA_NUM_W_SHIFT);
}

/**
 * @brief Check whether raw DBG_0x_0x reports the address FIFO full.
 * @param raw Raw DBG_00_00~DBG_03_03 register value.
 * @return true when addr_full_w is set, otherwise false.
 */
static inline bool ll_isp_wdma_is_address_fifo_full_from_raw(uint32_t raw)
{
    return im_field_read_32(raw,
                            LL_ISP_WDMA_ADDR_FULL_W_MASK,
                            LL_ISP_WDMA_ADDR_FULL_W_SHIFT) != 0U;
}

/**
 * @brief Check whether raw DBG_0x_0x reports the address FIFO empty.
 * @param raw Raw DBG_00_00~DBG_03_03 register value.
 * @return true when addr_empty_w is set, otherwise false.
 */
static inline bool ll_isp_wdma_is_address_fifo_empty_from_raw(uint32_t raw)
{
    return im_field_read_32(raw,
                            LL_ISP_WDMA_ADDR_EMPTY_W_MASK,
                            LL_ISP_WDMA_ADDR_EMPTY_W_SHIFT) != 0U;
}

/**
 * @brief Program GPL_WDMA Y or single-plane write priority level.
 * @param ispx ISP register block pointer.
 * @param level Y_PRIO_LVL value.
 * @note This field selects the DMA write priority level for Y data in
 *       dual-channel mode, or for single-plane data in single-channel mode.
 */
static inline void ll_isp_wdma_set_y_priority_level(
    isp_regs_t *ispx,
    uint8_t level)
{
    ispx->wdma.ext_prio = im_field_write_32(ispx->wdma.ext_prio,
                                            LL_ISP_WDMA_Y_PRIO_LVL_MASK,
                                            LL_ISP_WDMA_Y_PRIO_LVL_SHIFT,
                                            level);
}

/**
 * @brief Read GPL_WDMA Y or single-plane write priority level.
 * @param ispx ISP register block pointer.
 * @return Y_PRIO_LVL value.
 */
static inline uint32_t ll_isp_wdma_get_y_priority_level(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.ext_prio,
                            LL_ISP_WDMA_Y_PRIO_LVL_MASK,
                            LL_ISP_WDMA_Y_PRIO_LVL_SHIFT);
}

/**
 * @brief Program GPL_WDMA Y or single-plane write priority limit.
 * @param ispx ISP register block pointer.
 * @param limit Y_PRIO_LIMIT value.
 * @note This field selects the DMA write priority limit for Y data in
 *       dual-channel mode, or for single-plane data in single-channel mode.
 */
static inline void ll_isp_wdma_set_y_priority_limit(
    isp_regs_t *ispx,
    uint32_t limit)
{
    ispx->wdma.ext_prio = im_field_write_32(ispx->wdma.ext_prio,
                                            LL_ISP_WDMA_Y_PRIO_LIMIT_MASK,
                                            LL_ISP_WDMA_Y_PRIO_LIMIT_SHIFT,
                                            limit);
}

/**
 * @brief Read GPL_WDMA Y or single-plane write priority limit.
 * @param ispx ISP register block pointer.
 * @return Y_PRIO_LIMIT value.
 */
static inline uint32_t ll_isp_wdma_get_y_priority_limit(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.ext_prio,
                            LL_ISP_WDMA_Y_PRIO_LIMIT_MASK,
                            LL_ISP_WDMA_Y_PRIO_LIMIT_SHIFT);
}

/**
 * @brief Program GPL_WDMA UV write priority level.
 * @param ispx ISP register block pointer.
 * @param level C_PRIO_LVL value.
 * @note This field selects the DMA write priority level for UV data in
 *       dual-channel modes.
 */
static inline void ll_isp_wdma_set_chroma_priority_level(
    isp_regs_t *ispx,
    uint8_t level)
{
    ispx->wdma.ext_prio = im_field_write_32(ispx->wdma.ext_prio,
                                            LL_ISP_WDMA_C_PRIO_LVL_MASK,
                                            LL_ISP_WDMA_C_PRIO_LVL_SHIFT,
                                            level);
}

/**
 * @brief Read GPL_WDMA UV write priority level.
 * @param ispx ISP register block pointer.
 * @return C_PRIO_LVL value.
 */
static inline uint32_t ll_isp_wdma_get_chroma_priority_level(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.ext_prio,
                            LL_ISP_WDMA_C_PRIO_LVL_MASK,
                            LL_ISP_WDMA_C_PRIO_LVL_SHIFT);
}

/**
 * @brief Program GPL_WDMA UV write priority limit.
 * @param ispx ISP register block pointer.
 * @param limit C_PRIO_LIMIT value.
 * @note This field selects the DMA write priority limit for UV data in
 *       dual-channel modes.
 */
static inline void ll_isp_wdma_set_chroma_priority_limit(
    isp_regs_t *ispx,
    uint32_t limit)
{
    ispx->wdma.ext_prio = im_field_write_32(ispx->wdma.ext_prio,
                                            LL_ISP_WDMA_C_PRIO_LIMIT_MASK,
                                            LL_ISP_WDMA_C_PRIO_LIMIT_SHIFT,
                                            limit);
}

/**
 * @brief Read GPL_WDMA UV write priority limit.
 * @param ispx ISP register block pointer.
 * @return C_PRIO_LIMIT value.
 */
static inline uint32_t ll_isp_wdma_get_chroma_priority_limit(
    const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->wdma.ext_prio,
                            LL_ISP_WDMA_C_PRIO_LIMIT_MASK,
                            LL_ISP_WDMA_C_PRIO_LIMIT_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ISP_WDMA_H */
