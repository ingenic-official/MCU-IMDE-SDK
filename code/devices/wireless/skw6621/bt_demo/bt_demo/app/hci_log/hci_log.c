/*
 * App-layer HCI log bring-up for the new driver public API (swtbt_hci.h).
 *
 * Console verbosity uses swtbt_set_debug_level(). File capture (snoop/cplog)
 * is enabled after swtbt_drv_load() via swtbt_log_set_*(); paths/fs_ops must
 * be supplied in the load config (port currently uses defaults).
 */

#if defined(CONFIG_BT_BTSTACK_SDIO)

#include <stdio.h>

#include "swtbt_hci.h"
#include "hci_log.h"

static int hci_log_inited;

void hci_log_init(void)
{
    if (hci_log_inited)
    {
        return;
    }
    hci_log_inited = 1;

    (void)swtbt_set_debug_level(SWTBT_DEBUG_WARN);
    printf("[hci_log] console default=WARN (swtbt_set_debug_level)\n");
    printf("[hci_log] file capture: use shell snoop/cplog after Host start\n");
}

#endif /* CONFIG_BT_BTSTACK_SDIO */
