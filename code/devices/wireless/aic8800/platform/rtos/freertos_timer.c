/*
 * FreeRTOS Timer API implementation for AIC8800 platform porting.
 *
 * Ingenic SDK's FreeRTOS V10.0.1 does not enable configUSE_TIMERS (no timers.c
 * compiled), so xTimerCreate and xTimerGenericCommand are missing from the build.
 *
 * This file provides minimal timer service implementation using FreeRTOS task +
 semaphore
 * primitives that ARE available in the Ingenic SDK build.
 */




#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include <timers.h>
#include <portmacro.h>
#include <string.h>
#include <stdlib.h>

/* ------------------------------------------------------------------ * 
 * Timer internal representation 
 * ------------------------------------------------------------------ */

typedef struct aic_timer_inst {
    char               name[32];
    TickType_t          period;          /* timer period in ticks */
    UBaseType_t         auto_reload;    /* 1 = periodic, 0 = one-shot */
    void              * timer_id;        /* user-provided ID passed to callback */
    TimerCallbackFunction_t callback;   /* user callback function */
    TaskHandle_t        task_handle;     /* handle of the timer task */
    SemaphoreHandle_t   cmd_sem;        /* semaphore to wake timer task */
    volatile UBaseType_t active;        /* 1 = running, 0 = stopped */
    volatile UBaseType_t expired;       /* 1 = expired, needs callback */
    volatile UBaseType_t change_period; /* 1 = period change pending */
    TickType_t          new_period;     /* new period if change pending */
    volatile UBaseType_t pending_delete;/* 1 = delete requested */
} aic_timer_inst_t;

/* ------------------------------------------------------------------ * 
 * Timer command task — processes timer commands one at a time 
 * ------------------------------------------------------------------ */

static void aic_timer_task(void *arg)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)arg;

    for (;;) {
        /* Wait for a command or timer expiry */
        if (xSemaphoreTake(inst->cmd_sem, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        /* Check if deletion is requested */
        if (inst->pending_delete) {
            /* Self-delete: clean up and kill our own task */
            vSemaphoreDelete(inst->cmd_sem);
            vTaskDelete(NULL);
            /* We never return here, but just in case */
            return;
        }

        /* Check for period change */
        if (inst->change_period) {
            inst->period = inst->new_period;
            inst->change_period = 0;
            if (inst->active) {
                /* Restart the timer with new period */
                vTaskDelay(inst->period);
            }
        }

        /* Check if timer expired (for active timers) */
        if (inst->active || inst->expired) {
            inst->expired = 0;

            /* Call the user callback */
            if (inst->callback) {
                inst->callback(inst->timer_id);
            }

            /* For auto-reload, re-delay; for one-shot, stop */
            if (inst->auto_reload && inst->active) {
                vTaskDelay(inst->period);
                /* Signal ourselves to process the expiry */
                xSemaphoreGive(inst->cmd_sem);
            }
        }
    }
}

/* ------------------------------------------------------------------ * 
 * xTimerCreate — create a timer instance 
 * ------------------------------------------------------------------ */

TimerHandle_t xTimerCreate(const char *pcTimerName,
                            TickType_t xTimerPeriodInTicks,
                            UBaseType_t uxAutoReload,
                            void *pvTimerID,
                            TimerCallbackFunction_t pxCallbackFunction)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)pvPortMalloc(sizeof(aic_timer_inst_t));
    if (!inst) {
        return NULL;
    }

    memset(inst, 0, sizeof(aic_timer_inst_t));

    /* Copy name */
    if (pcTimerName) {
        strncpy(inst->name, pcTimerName, sizeof(inst->name) - 1);
        inst->name[sizeof(inst->name) - 1] = '\0';
    }

    inst->period       = xTimerPeriodInTicks;
    inst->auto_reload  = uxAutoReload;
    inst->timer_id     = pvTimerID;
    inst->callback     = pxCallbackFunction;
    inst->active       = 0;
    inst->expired      = 0;
    inst->change_period = 0;
    inst->pending_delete = 0;

    /* Create command semaphore */
    inst->cmd_sem = xSemaphoreCreateBinary();
    if (!inst->cmd_sem) {
        vPortFree(inst);
        return NULL;
    }

    /* Create timer command task */
    BaseType_t ret = xTaskCreate(aic_timer_task,
                                  inst->name,
                                  configMINIMAL_STACK_SIZE,
                                  inst,
                                  tskIDLE_PRIORITY + 1,
                                  &inst->task_handle);
    if (ret != pdPASS) {
        vSemaphoreDelete(inst->cmd_sem);
        vPortFree(inst);
        return NULL;
    }

    return (TimerHandle_t)inst;
}

/* ------------------------------------------------------------------ * 
 * xTimerGenericCommand — unified timer command handler 
 * ------------------------------------------------------------------ */

BaseType_t xTimerGenericCommand(TimerHandle_t xTimer,
                                const BaseType_t xCommandID,
                                const TickType_t xOptionalValue,
                                BaseType_t * const pxHigherPriorityTaskWoken,
                                const TickType_t xTicksToWait)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    if (!inst) {
        return pdFAIL;
    }

    switch (xCommandID) {
    case tmrCOMMAND_START:
    case tmrCOMMAND_START_FROM_ISR:
        inst->active = 1;
        inst->expired = 0;
        /* Kick the timer task to start delaying */
        xSemaphoreGive(inst->cmd_sem);
        break;

    case tmrCOMMAND_STOP:
    case tmrCOMMAND_STOP_FROM_ISR:
        inst->active = 0;
        /* No need to wake the task; it will see active=0 on next wake */
        break;

    case tmrCOMMAND_DELETE:
        inst->pending_delete = 1;
        /* Wake the task so it can self-delete */
        xSemaphoreGive(inst->cmd_sem);
        /* Suspend the task immediately to prevent further callbacks.
         * The task will clean up when it processes the delete command. */
        vTaskSuspend(inst->task_handle);
        break;

    case tmrCOMMAND_CHANGE_PERIOD:
    case tmrCOMMAND_CHANGE_PERIOD_FROM_ISR:
        inst->new_period   = xOptionalValue;
        inst->change_period = 1;
        inst->active = 1;
        xSemaphoreGive(inst->cmd_sem);
        break;

    case tmrCOMMAND_RESET:
    case tmrCOMMAND_RESET_FROM_ISR:
        /* Reset = start again from zero */
        inst->active = 1;
        inst->expired = 0;
        xSemaphoreGive(inst->cmd_sem);
        break;

    default:
        return pdFAIL;
    }

    /* For ISR calls, yield if needed */
    if (pxHigherPriorityTaskWoken && *pxHigherPriorityTaskWoken == pdTRUE) {
        portYIELD_FROM_ISR(pdTRUE);
    }

    return pdPASS;
}

/* ------------------------------------------------------------------ * 
 * Additional timer utility functions 
 * ------------------------------------------------------------------ */

void *pvTimerGetTimerID(const TimerHandle_t xTimer)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    return inst ? inst->timer_id : NULL;
}

void vTimerSetTimerID(TimerHandle_t xTimer, void *pvNewID)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    if (inst) {
        inst->timer_id = pvNewID;
    }
}

const char *pcTimerGetName(TimerHandle_t xTimer)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    return inst ? inst->name : NULL;
}

TickType_t xTimerGetPeriod(TimerHandle_t xTimer)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    return inst ? inst->period : 0;
}

TickType_t xTimerGetExpiryTime(TimerHandle_t xTimer)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    return inst ? inst->period : 0;
}

UBaseType_t uxTimerGetAutoReload(TimerHandle_t xTimer)
{
    aic_timer_inst_t *inst = (aic_timer_inst_t *)xTimer;
    return inst ? inst->auto_reload : 0;
}