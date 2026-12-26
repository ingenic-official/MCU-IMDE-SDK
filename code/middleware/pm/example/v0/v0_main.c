/**
 * @file v0_main.c
 * @brief V0 entry of the AON cycle test: hand over to the V0 example.
 */
#include "aon_cycle.h"

#include "im_time.h"
#include "im_log.h"

int main(void)
{
    error_code_t ret = aon_cycle_v0_run();

    /* aon_cycle_v0_run() only returns when the example could not start. */
    IM_LOGE("AON cycle test stopped ret=%d", (int)ret);
    for (;;) {
        sys_time_delay_ms(100000);
        IM_LOGE("running");
    }
}
