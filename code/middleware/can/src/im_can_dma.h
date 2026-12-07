/**
 * @file im_can_dma.h
 * @brief Private CAN middleware platform DMA routing helpers.
 *
 * This interface is internal to the CAN middleware. It keeps CAN
 * instance-to-DMA-request mapping out of the public CAN HAL API.
 */
#ifndef IM_CAN_DMA_H
#define IM_CAN_DMA_H

#include "hal_can.h"
#include "im_dma.h"

/**
 * @brief Request the platform DMA service used by CAN RX.
 * @param dma Caller-owned IM DMA handle to initialize.
 * @param handle Initialized CAN HAL handle.
 * @param unit_size DMA transfer-unit size in bytes.
 * @param callback DMA completion callback.
 * @param user_data Callback context.
 * @return IM_OK on success, otherwise an error code.
 * @note The platform layer owns the mapping from a logical CAN instance to its
 *       DMA request source. Callers must not depend on the mapped source.
 */
error_code_t im_can_dma_request_rx(im_dma_t *dma,
                                   const hal_can_handle_t *handle,
                                   uint32_t unit_size,
                                   im_dma_callback_t callback,
                                   void *user_data);

#endif /* IM_CAN_DMA_H */
