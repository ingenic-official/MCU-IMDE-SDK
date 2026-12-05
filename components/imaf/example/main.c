/*
 * Shared entry point for the IMAF example applications.
 *
 * CMake selects one example through the CONFIG_IMAF_EXAMPLE_* choice and
 * passes its entry point as IMAF_EXAMPLE_ENTRY. The board SD-card hook is set
 * up here so the file-based examples do not each repeat it.
 */

#include <os.h>

#include "im_af_example_board.h"
#include "im_af_examples.h"
#include "im_log.h"

#ifndef IMAF_EXAMPLE_ENTRY
#error "IMAF_EXAMPLE_ENTRY is not defined"
#endif

int main(void)
{
#if defined(CONFIG_MIDDLEWARE_MSC)
    if (im_af_example_sd_init() != IM_OK) {
        IM_LOGE("imaf example: SD card init failed");
    }
#endif

    int ret = IMAF_EXAMPLE_ENTRY();

    if (ret != IM_OK) {
        IM_LOGE("imaf example: entry returned %d", ret);
    }

    return ret;
}
