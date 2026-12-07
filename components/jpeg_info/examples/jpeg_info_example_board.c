/*
 * Board hooks for the JPEG info examples.
 *
 * The board BSP owns the SD/eMMC wiring; this file only asks it to publish the
 * devices and starts the controllers before the examples touch the card.
 */

#include "jpeg_info_example_board.h"

#include "board_msc.h"
#include "im_log.h"
#include "im_msc_device.h"

error_code_t jpeg_info_example_sd_init(void)
{
    error_code_t ret;

    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        IM_LOGE("jpeg_info example: board MSC register failed ret=%d",
                (int)ret);
        return ret;
    }

    ret = im_msc_device_start_all();
    if (ret != IM_OK) {
        IM_LOGE("jpeg_info example: MSC start failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}
