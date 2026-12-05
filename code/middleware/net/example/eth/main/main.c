/**
 * @file main.c
 * @brief Self-contained Ethernet middleware startup example.
 */

#include "board_mac.h"
#include "im_error.h"
#include "im_log.h"
#include "im_net_eth_adapter.h"

int main(void)
{
    error_code_t ret;

    ret = net_eth_board_init();
    if (ret != IM_OK) {
        IM_LOGE("network example: board MAC init failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = im_net_eth_start();
    if (ret != IM_OK) {
        IM_LOGE("network example: Ethernet start failed ret=%d", (int)ret);
        return (int)ret;
    }

    IM_LOGI("network example: Ethernet started");
    return 0;
}
