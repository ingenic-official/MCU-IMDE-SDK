/**
 * @file main.c
 * @brief V1 entry of the AON cycle test: hand over to the V1 example.
 */
#include "aon_cycle.h"
#include "im_time.h"

#include "im_log.h"
#include "v1_cpu.h"
#include "os/thread.h"

int main(void)
{
    IM_LOGI("risc-v mcu @ %s %s", __DATE__, __TIME__);
    error_code_t ret = aon_cycle_v1_run();

    /* aon_cycle_v1_run() only returns when the example could not start. */
    IM_LOGE("AON cycle test stopped ret=%d", (int)ret);
    for (;;) {
        sys_time_delay_ms(100000);
        IM_LOGE("running");
    }
}
