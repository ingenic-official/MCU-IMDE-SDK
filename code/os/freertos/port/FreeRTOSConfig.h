#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "im_config.h"
#include "base.h"
#include "clint.h"
#include "im_time.h"

void freertos_assert_failed(const char *file, uint32_t line);
void freertos_task_return_handler(void);

#define configMTIME_BASE_ADDRESS          (CLINT_BASE + CLINT_MTIMEL_OFFSET)
#define configMTIMECMP_BASE_ADDRESS       (CLINT_BASE + CLINT_MTIMECMPL_OFFSET(0U))
#define configTASK_RETURN_ADDRESS         freertos_task_return_handler

#ifndef configENABLE_FPU
    #ifdef CONFIG_SAVE_FPU_CONTEXT
        #define configENABLE_FPU          1
    #else
        #define configENABLE_FPU          0
    #endif
#endif

#define configUSE_PREEMPTION              1
#define configUSE_IDLE_HOOK               1
#define configUSE_TICK_HOOK               0
#define configCPU_CLOCK_HZ                (EXTAL_CLOCK_HZ)
#define configTICK_RATE_HZ                ((TickType_t)CONFIG_OS_FREERTOS_TICK_HZ)
#define configMAX_PRIORITIES              (CONFIG_OS_FREERTOS_MAX_PRIORITIES)
#define configMINIMAL_STACK_SIZE          ((uint16_t)CONFIG_OS_FREERTOS_MINIMAL_STACK_WORDS)
#define configTOTAL_HEAP_SIZE             ((size_t)CONFIG_OS_FREERTOS_TOTAL_HEAP_SIZE)
#define configMAX_TASK_NAME_LEN           (CONFIG_OS_FREERTOS_MAX_TASK_NAME_LEN)
#define configUSE_TRACE_FACILITY          1
#define configUSE_STATS_FORMATTING_FUNCTIONS 0
#define configGENERATE_RUN_TIME_STATS     1
#define configRUN_TIME_COUNTER_TYPE       uint64_t
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS()
#define portGET_RUN_TIME_COUNTER_VALUE()  sys_time_get_us()
#define configUSE_16_BIT_TICKS            0
#define configIDLE_SHOULD_YIELD           1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configQUEUE_REGISTRY_SIZE         0
#define configCHECK_FOR_STACK_OVERFLOW    0
#define configUSE_MALLOC_FAILED_HOOK      0
#define configUSE_APPLICATION_TASK_TAG    0
#define configUSE_RECURSIVE_MUTEXES       1
#define configUSE_MUTEXES                 1
#define configUSE_COUNTING_SEMAPHORES     1

#ifdef CONFIG_OS_FREERTOS_USE_EVENT_GROUPS
    #define configUSE_EVENT_GROUPS            1
#else
    #define configUSE_EVENT_GROUPS            0
#endif

#ifdef CONFIG_OS_FREERTOS_USE_TIMERS
    #define configUSE_TIMERS               1
    #define configTIMER_TASK_PRIORITY     (CONFIG_OS_FREERTOS_TIMER_TASK_PRIORITY)
    #define configTIMER_QUEUE_LENGTH      (CONFIG_OS_FREERTOS_TIMER_QUEUE_LENGTH)
    #define configTIMER_TASK_STACK_DEPTH  (CONFIG_OS_FREERTOS_TIMER_TASK_STACK_WORDS)
    #define INCLUDE_xTimerPendFunctionCall 1
#else
    #define configUSE_TIMERS               0
#endif

#define configUSE_NEWLIB_REENTRANT        1
#define configSUPPORT_DYNAMIC_ALLOCATION  1
#define configSUPPORT_STATIC_ALLOCATION   1
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#define configENABLE_BACKWARD_COMPATIBILITY 0
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 2
#define configUSE_TASK_NOTIFICATIONS      1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 1
#define configRECORD_STACK_HIGH_ADDRESS   1
#define INCLUDE_vTaskPrioritySet          1
#define INCLUDE_uxTaskPriorityGet         1
#define INCLUDE_vTaskDelete               1
#define INCLUDE_vTaskSuspend              1
#define INCLUDE_xTaskDelayUntil           1
#define INCLUDE_vTaskDelay                1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_xTaskGetSchedulerState    1
#define INCLUDE_xTaskGetHandle            0
#define INCLUDE_xResumeFromISR            1
#define INCLUDE_xTaskResumeFromISR        1
#define INCLUDE_xTaskAbortDelay           0
#define INCLUDE_xTaskGetIdleTaskHandle    1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_eTaskGetState             1

#define configASSERT(x)                                        \
    do {                                                       \
        if ((x) == 0) {                                        \
            freertos_assert_failed(__FILE__, (uint32_t)__LINE__); \
        }                                                      \
    } while (0)

#endif /* FREERTOS_CONFIG_H */
