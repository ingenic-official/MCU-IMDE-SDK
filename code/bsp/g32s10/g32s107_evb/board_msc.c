/**
 * @file board_msc.c
 * @brief G32S107 EVB microSD card on MSC1.
 *
 * The TF socket is wired to MSC1 (PC09-PC14, 4-bit) with card detect on PC08
 * (TF_DET, active low, pulled up on the board).
 */
#include "board_msc.h"

#include "board_pins.h"
#include "im_msc_device.h"

error_code_t board_msc_register_devices(void)
{
    error_code_t status;

    const im_msc_device_config_t sd = {
        .type = IM_MSC_DEVICE_SD,
        .ocr_avail = IM_MSC_OCR_165_195 |
                     IM_MSC_OCR_32_33 |
                     IM_MSC_OCR_33_34,
        .max_frequency_hz = 50000000U,
        .bus_pins = NULL,
        .variant.sd = {
            .bus_width = 4U,
            .speed_mode = IM_MSC_SPEED_SD_HS,
            .dma_mode = HAL_MSC_DMA_SDMA_IRQ,
            .detect = BOARD_MSC_CD,
            .detect_pull = IM_GPIO_PULL_UP,
        },
    };

    status = im_msc_device_register(1U, &sd);
    return status == IM_ERR_ALREADY_REGISTERED ? IM_OK : status;
}
