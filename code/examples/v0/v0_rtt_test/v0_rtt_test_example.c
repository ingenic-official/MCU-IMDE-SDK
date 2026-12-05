#include "SEGGER_RTT.h"
#include "im_error.h"
#include "im_time.h"

#define RTT_LOG_CHANNEL 0U
#define RTT_LOG_INTERVAL_MS 1000U

int main(void)
{
    unsigned int count = 0;

    if (!sys_time_is_initialized()) {
        return (int)IM_ERR_NOT_READY;
    }

    SEGGER_RTT_Init();
    SEGGER_RTT_WriteString(RTT_LOG_CHANNEL, "V0 RTT test started\r\n");

    for (;;) {
        SEGGER_RTT_printf(RTT_LOG_CHANNEL, "测试计数 decimal=%u hex=0x%08x\r\n",
                          count, count);
        SEGGER_RTT_WriteString(RTT_LOG_CHANNEL,
                               "测试长文本 ABCDEFGHIJKLMNOPQRSTUVWXYZ "
                               "abcdefghijklmnopqrstuvwxyz 0123456789\r\n");
        ++count;
        sys_time_delay_ms(RTT_LOG_INTERVAL_MS);
    }
}
