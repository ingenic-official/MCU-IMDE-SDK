#include "board_msc.h"

#include "msc_pinmux.h"
#include "im_gpio.h"
#include "im_msc_device.h"

static const im_gpio_signal_t s_msc_emmc_reset =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 0U, false);
static const im_gpio_signal_t s_msc_sd_power =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 2U, true);
static const im_gpio_signal_t s_msc_sd_voltage_1v8 =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 3U, true);
static const im_gpio_signal_t s_msc_sd_detect =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 15U, false);

error_code_t msc_register_devices(void)
{
    error_code_t status;

    const im_msc_device_config_t emmc = {
        .type = IM_MSC_DEVICE_EMMC,
        .ocr_avail = IM_MSC_OCR_32_33 | IM_MSC_OCR_33_34,
        .max_frequency_hz = 50000000U,
        .bus_pins = &g32s10_msc0_pb1_pins,
        .reset = s_msc_emmc_reset,
        .variant.emmc = {
            .bus_width = 4U,
            .speed_mode = IM_MSC_SPEED_EMMC_HS,
            .io_voltage = IM_MSC_SIGNAL_VOLTAGE_3V3,
            .dma_mode = HAL_MSC_DMA_SDMA_IRQ,
        },
    };

    const im_msc_device_config_t sd = {
        .type = IM_MSC_DEVICE_SD,
        .ocr_avail = IM_MSC_OCR_165_195 |
                     IM_MSC_OCR_32_33 |
                     IM_MSC_OCR_33_34,
        .max_frequency_hz = 50000000U,
        .bus_pins = &g32s10_msc1_pc_pins,
        .power = s_msc_sd_power,
        .variant.sd = {
            .bus_width = 4U,
            .speed_mode = IM_MSC_SPEED_SD_HS,
            .dma_mode = HAL_MSC_DMA_SDMA_IRQ,
            .detect = s_msc_sd_detect,
            .detect_pull = IM_GPIO_PULL_UP,
            .voltage_1v8 = s_msc_sd_voltage_1v8,
        },
    };

    status = im_msc_device_register(0U, &emmc);
    if (status != IM_OK && status != IM_ERR_ALREADY_REGISTERED)
        return status;

    status = im_msc_device_register(1U, &sd);
    return status == IM_ERR_ALREADY_REGISTERED ? IM_OK : status;
}
