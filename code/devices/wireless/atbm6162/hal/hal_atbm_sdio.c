#include <driver/network/hal_atbm_sdio.h>

#include <errno.h>
#include <string.h>

#include <systick.h>

#include "atbm_hal.h"
#include "atbm_sdio.h"
#include "atbm_sdio_hwio.h"

extern struct atbmwifi_common g_hw_prv;

int hal_atbm_sdio_validate(uint32_t count, hal_atbm_sdio_result_t *result_out)
{
    uint32_t i;
    uint32_t value = 0;
    uint64_t start_ms;
    int ret;

    if (result_out == NULL)
        return -EINVAL;

    memset(result_out, 0, sizeof(*result_out));
    if (count == 0)
        return -EINVAL;

    result_out->requested_count = count;
    if (!g_hw_prv.init_done || g_hw_prv.sbus_ops == NULL ||
        g_hw_prv.sbus_priv == NULL) {
        return -ENODEV;
    }

    start_ms = systick_get_time_ms();
    for (i = 0; i < count; i++) {
        ret = atbm_reg_read_32(&g_hw_prv, ATBM_HIFREG_CONFIG_REG_ID, &value);
        if (ret != 0) {
            if (result_out->failure_count == 0)
                result_out->first_error = (ret < 0) ? ret : -EIO;
            result_out->failure_count++;
            continue;
        }

        if (result_out->success_count == 0)
            result_out->first_value = value;
        result_out->last_value = value;
        result_out->success_count++;
    }

    result_out->elapsed_ms = (uint32_t)(systick_get_time_ms() - start_ms);
    if (result_out->failure_count != 0)
        return result_out->first_error;

    return 0;
}
