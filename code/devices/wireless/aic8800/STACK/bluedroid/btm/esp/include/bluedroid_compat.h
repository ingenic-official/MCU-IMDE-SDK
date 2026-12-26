/* --preinclude: BTA_INCLUDED / BIT / no sdkconfig.h here (TRUE vs BLE_42 types). */
#ifndef BLUEDROID_COMPAT_H
#define BLUEDROID_COMPAT_H

#include <stddef.h>

#ifndef _Static_assert
#define _Static_assert(expr, msg) ((void)0)
#endif

#ifndef BT_TASK_EXTRA_STACK_SIZE
#define BT_TASK_EXTRA_STACK_SIZE 0
#endif

/* Must precede bt_target.h (#ifndef BTA_INCLUDED / BTM_OOB_INCLUDED). */
#ifndef BTA_INCLUDED
#define BTA_INCLUDED TRUE
#endif

/* ESP soc.h BIT(); OOB callouts stay off (BTM_OOB_INCLUDED FALSE). */
#ifndef BIT
#define BIT(n) (1UL << (n))
#endif
#ifndef BTM_OOB_INCLUDED
#define BTM_OOB_INCLUDED FALSE
#endif

/* Do not #include sdkconfig.h here (TRUE=1 would hide BLE 4.2 types). */

#include "freertos_semphr.h"

#endif
