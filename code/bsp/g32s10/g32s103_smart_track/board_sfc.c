/**
 * @file board_sfc.c
 * @brief Board-specific SFC values for g32s10/g32s103_smart_track.
 *
 * The board carries a ZB25VQ128DSJG 128 Mbit (16 MiB) SPI NOR on the SFC bus
 * (PB00-PB05). SDK bring-up timing is used until the delays have been
 * measured on this PCB at the actual operating SFC clock. When the SFC
 * middleware is enabled, select MIDDLEWARE_SFC_NOR for this board.
 */
#include "board_sfc.h"
#include "im_sfc_device.h"

static const im_sfc_device_config_t s_board_sfc_config = {
    /* SDK bring-up defaults, not measured timing values for this PCB.
     * Calibrate both delays on silicon at the actual operating SFC clocks. */
    .board = {
        .sample_delay_init = 4U,
        .sample_delay_work = 4U,
        .ce_inactive_level = HAL_SFC_LEVEL_HIGH,
        .hold_inactive_level = HAL_SFC_LEVEL_HIGH,
        .wp_inactive_level = HAL_SFC_LEVEL_HIGH,
    },
    .clock_rate_hz = 0U,
    .param_offset = 0U,
};

error_code_t board_sfc_register_devices(void)
{
    error_code_t ret = im_sfc_device_register(IM_SFC_DEVICE_ID_DEFAULT,
                                              &s_board_sfc_config);

    return (ret == IM_ERR_ALREADY_REGISTERED) ? IM_OK : ret;
}
