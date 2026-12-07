#include "im_can_dma.h"

error_code_t im_can_dma_request_rx(im_dma_t *dma,
                                   const hal_can_handle_t *handle,
                                   uint32_t unit_size,
                                   im_dma_callback_t callback,
                                   void *user_data)
{
    hal_dma_request_t request;
    uint32_t instance_index;
    error_code_t ret;

    if ((dma == NULL) || (handle == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_can_instance_index_get(handle->instance, &instance_index);
    if (ret != IM_OK) {
        return ret;
    }

    switch (instance_index) {
    case 0U:
        request = HAL_DMA_REQUEST_CAN0_RX;
        break;
    case 1U:
        request = HAL_DMA_REQUEST_CAN1_RX;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return im_dma_request(dma,
                          request,
                          IM_DMA_BUS_WIDTH_32BIT,
                          unit_size,
                          callback,
                          user_data);
}
