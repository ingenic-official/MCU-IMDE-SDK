#include "im_config.h"
#include <os/thread.h>

#include "im_vf.h"
#include "im_vf_example.h"

#if defined(CONFIG_MIDDLEWARE_MSC)
#include "board_msc.h"
#include "im_log.h"
#include "im_msc_device.h"
#endif

#ifndef IMVF_EXAMPLE_ENTRY
#error "IMVF_EXAMPLE_ENTRY is not defined"
#endif

#if defined(CONFIG_MIDDLEWARE_MSC)
static void imvf_example_msc_start(void)
{
    error_code_t ret = board_msc_register_devices();

    if (ret == IM_OK) {
        ret = im_msc_device_start_all();
    }
    if (ret != IM_OK) {
        IM_LOGE("board MSC startup failed ret=%d", (int)ret);
    } else {
        IM_LOGI("board MSC devices started");
    }
}
#endif

int main(void)
{
#if defined(CONFIG_MIDDLEWARE_MSC)
    imvf_example_msc_start();
#endif

    int ret = IMVF_EXAMPLE_ENTRY();

    if (ret != IM_VF_OK) {
        return ret;
    }

    /* The selected example owns the graph and its capture thread.  Keep the
     * application task alive for the lifetime of that graph. */
    for (;;) {
        os_msleep(1000U);
    }
}
