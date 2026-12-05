/*
 * Board hooks for the IMAF examples.
 *
 * The board BSP owns the SD/eMMC wiring; this file only asks it to publish the
 * devices and starts the controllers before the examples touch the card.
 */

#include "im_af_example_board.h"

#include <im_config.h>

#if defined(CONFIG_MIDDLEWARE_MSC)
#include "board_msc.h"
#include "im_log.h"
#include "im_msc_device.h"
#endif

error_code_t im_af_example_sd_init(void)
{
#if defined(CONFIG_MIDDLEWARE_MSC)
    error_code_t ret;

    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        IM_LOGE("imaf example: board MSC register failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_msc_device_start_all();
    if (ret != IM_OK) {
        IM_LOGE("imaf example: MSC start failed ret=%d", (int)ret);
        return ret;
    }
#endif

    return IM_OK;
}
