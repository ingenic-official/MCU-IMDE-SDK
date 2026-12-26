/* G32S105 EVB V1.0 (20261026A): TF card on MSC0. */
#include "board_msc.h"
#include "board_pins.h"
#include "im_msc_device.h"

error_code_t board_msc_register_devices(void)
{
    static const im_msc_device_config_t tf = {
        .type = IM_MSC_DEVICE_SD,
        .ocr_avail = IM_MSC_OCR_32_33 | IM_MSC_OCR_33_34,
        .max_frequency_hz = 50000000U,
        .bus_pins = &g32s10_msc0_pb1_pins,
        /* Q3 is driven by card detect, so there is no software power GPIO. */
        .variant.sd = {
            .bus_width = 4U,
            .speed_mode = IM_MSC_SPEED_SD_HS,
            .detect = BOARD_MSC_CD,
            .detect_pull = IM_GPIO_PULL_NONE,
        },
    };
    error_code_t ret = im_msc_device_register(0U, &tf);

    return ret == IM_ERR_ALREADY_REGISTERED ? IM_OK : ret;
}
