#ifndef SDKCONFIG_H
#define SDKCONFIG_H

/* Must match CONFIG_OS_FREERTOS_MAX_PRIORITIES in the SDK FreeRTOS config.
 * The vendor default (100) exceeds the SDK's Kconfig range (4..32) and made
 * BTC/BTU/HCI/alarm tasks assert in xTaskCreate(). */
#define configMAX_PRIORITIES 32
#ifndef TRUE
#define TRUE  1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define CONFIG_BT_ENABLED 1
#define CONFIG_BT_BLUEDROID_ENABLED 1
#define CONFIG_BT_BLE_ENABLED 1
/* Board AIC8800D80 firmware is LE-only (BR/EDR not supported, 0x1004/0x1005
 * rejected).  Classic must stay off or controller.c stalls during start-up. */
#define CONFIG_BT_CLASSIC_ENABLED 0
#define CONFIG_BT_SSP_ENABLED 0
#define CONFIG_BT_SMP_ENABLE 1
#define CONFIG_BT_SPP_ENABLED 0
#define CONFIG_BT_GATTS_ENABLE 1
#define CONFIG_BT_GATTC_ENABLE 1
#define CONFIG_BT_BLE_42_FEATURES_SUPPORTED 1
#define CONFIG_BT_STACK_NO_LOG 1
#define UC_BT_BLUEDROID_MEM_DEBUG 0
#define UC_HEAP_ALLOCATION_FROM_SPIRAM_FIRST 0
#define UC_BT_BLE_DYNAMIC_ENV_MEMORY 0
#define BT_HCI_LOG_INCLUDED FALSE

#endif
