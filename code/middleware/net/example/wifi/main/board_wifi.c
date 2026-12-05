/*
 * WiFi example board bring-up.
 *
 * Self-contained replacement for the BSP board_wifi.c so the example can be
 * built without selecting a BSP board. It owns the board-specific pieces of
 * the WiFi power-on sequence:
 *   - the WLAN_REG_ON / module power GPIO descriptions
 *   - the MSC0 SDIO controller registration required by the vendor driver
 *
 * The pin definitions below are the G32S107 EVB wiring; adjust them for the
 * target board.
 */
#include "board_wifi.h"

#include <stddef.h>

#include "im_config.h"
#include "im_log.h"
#include "devices/wireless/im_wireless_power.h"
#include "im_msc_device.h"

static bool s_net_wifi_initialized;

static const im_wireless_power_config_t s_net_wifi_power_config = {
    .bt_wifi_power = IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 18U, false), /* active-low */
    .wlan_reg_on = IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 19U, true),    /* active-high */
};

static error_code_t net_wifi_msc_register(void)
{
    static const im_msc_device_config_t s_wifi_sdio = {
        .type = IM_MSC_DEVICE_SDIO,
        .ocr_avail = IM_MSC_OCR_32_33 | IM_MSC_OCR_33_34,
        .max_frequency_hz = 50000000U,
#if !defined(CONFIG_BSP_PINMUX)
        /* No BSP pinmux: the MSC driver claims and releases PB8..PB13. */
        .bus_pins = &g32s10_msc0_pb1_pins,
#else
        /* The board pinmux already configured the SDIO bus pins. */
        .bus_pins = NULL,
#endif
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

    ret = im_msc_device_register(0U, &s_wifi_sdio);
    if (ret != IM_OK && ret != IM_ERR_ALREADY_REGISTERED) {
        IM_LOGE("net wifi example: MSC0 SDIO register failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}

error_code_t net_wifi_board_init(void)
{
    error_code_t ret;

    if (s_net_wifi_initialized)
        return IM_OK;

    /* The shared power module only drives these signals; it does not
     * configure the pads, which the board pinmux would normally own. */
    ret = im_gpio_signal_init(&s_net_wifi_power_config.bt_wifi_power);
    if (ret != IM_OK)
        return ret;

    ret = im_gpio_signal_init(&s_net_wifi_power_config.wlan_reg_on);
    if (ret != IM_OK)
        return ret;

    ret = im_wireless_power_config_set(&s_net_wifi_power_config);
    if (ret != IM_OK) {
        IM_LOGE("net wifi example: power GPIO registration failed ret=%d",
                (int)ret);
        return ret;
    }

    ret = net_wifi_msc_register();
    if (ret != IM_OK)
        return ret;

    s_net_wifi_initialized = true;
    return IM_OK;
}
