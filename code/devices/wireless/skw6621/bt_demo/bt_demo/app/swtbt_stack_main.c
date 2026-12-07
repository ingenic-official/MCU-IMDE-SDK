/*
 * Demo policy around the reusable libbtstack_swt.a runtime.
 * The application owns driver load/unload; the stack only binds host hooks.
 */

#define BTSTACK_FILE__ "swtbt_stack_main.c"

#include <stdio.h>

#include "btstack_port.h"
#if defined(CONFIG_WIRELESS_SKW6621_BT)
#include "hci_log.h"
#endif
#include "skw6621_bt_id.h"
#include "swtbt_stack_main.h"

void swtbt_stack_main(swtbt_stack_main_app_init_fn app_init)
{
    /* Embedded NV and driver defaults.  fs_ops stays NULL: this product does
     * not provide filesystem storage, so btsnoop/cplog cannot write files.
     * bd_addr makes the controller public address stable per chip; NULL when
     * no chip-unique identity is available. */
    swtbt_drv_load_cfg_t cfg = {
        .nvds_source = SWTBT_NVDS_SOURCE_EMBEDDED,
        .bd_addr     = skw6621_bt_id_get_public_addr(),
        .rx_mode     = SWTBT_RX_QUEUED, /* overwritten by bind_drv_cfg */
    };

#if defined(CONFIG_WIRELESS_SKW6621_BT)
    hci_log_init();
#endif

    /* Fills rx_mode=QUEUED and the BTstack rx/wake callbacks. */
    swtbt_stack_port_bind_drv_cfg(&cfg);
    if (swtbt_drv_load(&cfg) != 0)
    {
        printf("[swtbt_stack] swtbt_drv_load failed\n");
        return;
    }

    swtbt_stack_port_run(app_init);
}
