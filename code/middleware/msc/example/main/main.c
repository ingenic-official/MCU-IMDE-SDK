/*
 * MSC middleware example entry.
 */

#include "board_msc.h"

#include <im_msc_device.h>

int main(void)
{
    error_code_t status;

    status = msc_register_devices();
    if (status != IM_OK)
        return -(int)status;

    status = im_msc_device_start_all();
    if (status != IM_OK)
        return -(int)status;

    return 0;
}
