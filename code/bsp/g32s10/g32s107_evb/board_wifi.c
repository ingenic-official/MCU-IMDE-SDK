/*
 * WiFi example board bring-up.
 *
 * Owns the board-specific pieces of the WiFi power-on sequence:
 *   - the WLAN_REG_ON GPIO description used by the shared power control
 *   - the SDIO MSC controller registration required by the SKW6621 vendor
 *     driver before SDIO enumeration
 *
 * The vendor driver's drv_init() (reached through im_net_wifi_init())
 * performs the actual power-on, SDIO enumeration, and firmware download.
 */
#include "board_wifi.h"
#include "board_pins.h"

#include "im_config.h"
#include "im_log.h"
#include "devices/wireless/im_wireless_power.h"

#if defined(CONFIG_DEVICE_WIRELESS)
#include "im_msc_device.h"
#endif

static const im_wireless_power_config_t s_board_wifi_power_config = {
    .bt_wifi_power = BOARD_WIFI_PWR_EN,
    .wlan_reg_on = BOARD_WIFI_CS,
};

static error_code_t board_wifi_msc_register(void)
{
    static const im_msc_device_config_t s_wifi_sdio = {
        .type = IM_MSC_DEVICE_SDIO,
        .ocr_avail = IM_MSC_OCR_32_33 | IM_MSC_OCR_33_34,
        .max_frequency_hz = 50000000U,
        .bus_pins = NULL,
        .variant.sdio = {
            .bus_width = 4U,
            .high_speed = true,
#ifdef CONFIG_WIRELESS_SKW6621
            .dma_mode = HAL_MSC_DMA_ADMA2_IRQ,
#else
            .dma_mode = HAL_MSC_DMA_SDMA_IRQ,
#endif
            /* Invalid signal -> controller-native SDIO IRQ. */
            .irq_gpio = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
        },
    };
    error_code_t ret;

    ret = im_msc_device_register(0, &s_wifi_sdio);
    if (ret != IM_OK && ret != IM_ERR_ALREADY_REGISTERED) {
        IM_LOGE("board wifi: MSC0 SDIO register failed ret=%d", (int)ret);
        return ret;
    }
    return IM_OK;
}

error_code_t board_wifi_init(void)
{
    error_code_t ret;

    ret = im_wireless_power_config_set(&s_board_wifi_power_config);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        IM_LOGE("board wifi: power GPIO registration failed ret=%d", (int)ret);
        return ret;
    }

    /* Idempotent: another application may already have brought the board up.
     * The MSC registration below also tolerates a repeat. */

    ret = board_wifi_msc_register();
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
