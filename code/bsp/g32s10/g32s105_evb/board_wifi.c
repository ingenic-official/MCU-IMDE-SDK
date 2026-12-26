/* G32S105 EVB V1.0 (20261026A): SKW6621 Wi-Fi on MSC1. */
#include "board_wifi.h"
#include "im_config.h"

#if defined(CONFIG_WIRELESS_SKW6621)
#include "board_pins.h"
#include "devices/wireless/im_wireless_power.h"
#include "im_msc_device.h"

#define BOARD_WIFI_MSC_ID 1U

static const im_wireless_power_config_t s_wifi_power = {
    .bt_wifi_power = BOARD_WIFI_PWR_EN,
    .wlan_reg_on = BOARD_WIFI_CS,
};

/* PA23..PA28 connect to the radio when SEL is in the Wi-Fi/BLE position. */
static const im_msc_device_config_t s_wifi_sdio = {
    .type = IM_MSC_DEVICE_SDIO,
    .ocr_avail = IM_MSC_OCR_32_33 | IM_MSC_OCR_33_34,
    .max_frequency_hz = 50000000U,
    .bus_pins = &g32s10_msc1_pa_pins,
    .variant.sdio = {
        .bus_width = 4U,
        .high_speed = true,
        .dma_mode = HAL_MSC_DMA_ADMA2_IRQ,
        /* DAT1 carries the SDIO IRQ; PD00 is WL_WAKE_HOST, not SDIO IRQ. */
        .irq_gpio = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
    },
};
#endif

error_code_t board_wifi_init(void)
{
#if defined(CONFIG_WIRELESS_SKW6621)
    error_code_t ret;

    if (CONFIG_WIRELESS_SKW6621_BUSNUM != BOARD_WIFI_MSC_ID) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_wireless_power_config_set(&s_wifi_power);
    if (ret != IM_OK && ret != IM_ERR_ALREADY_EXISTS) {
        return ret;
    }

    /* The SKW6621 driver powers the module before starting the SDIO host. */
    ret = im_msc_device_register(BOARD_WIFI_MSC_ID, &s_wifi_sdio);
    return ret == IM_ERR_ALREADY_REGISTERED ? IM_OK : ret;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
