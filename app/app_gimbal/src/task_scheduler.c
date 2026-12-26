/**
 * @file       task_scheduler.c
 * @author     武汉MCU产品线团队
 * @brief      由系统时基触发、在前台运行的裸机任务调度。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "task_scheduler.h"

#include <stddef.h>

#include "im_time.h"
#include "irqflags.h"
#include "systick.h"

#define SCHEDULER_MAX_TASKS 4U /*!< 可注册的周期任务数。 */

typedef struct {
    gimbal_scheduler_task_t task;   /*!< 前台任务入口。 */
    uint32_t u32PeriodTicks; /*!< 两次到期之间的节拍数。 */
    uint32_t u32TicksLeft;   /*!< 距下一次到期的节拍数。 */
} SchedulerEntry_t;

static SchedulerEntry_t s_asTasks[SCHEDULER_MAX_TASKS];
static uint8_t s_u8TaskCount;
static volatile uint8_t s_u8DueTasks;
static uint32_t s_u32TickHz;
static uint32_t s_u32TickUs;
static uint64_t s_u64NextTickUs;

/**
 * @fn     Scheduler_Tick
 * @brief  在中断中标记到期任务并预约下一拍。
 * @retval None
 */
static void Scheduler_Tick(void)
{
    uint64_t u64NowUs = sys_time_get_us();

    /* 1. 到期置位，前台尚未执行时合并重复到期。 */
    for (uint8_t i = 0U; i < s_u8TaskCount; ++i) {
        SchedulerEntry_t *pEntry = &s_asTasks[i];
        if (--pEntry->u32TicksLeft == 0U) {
            pEntry->u32TicksLeft = pEntry->u32PeriodTicks;
            s_u8DueTasks |= (uint8_t)(1U << i);
        }
    }

    /* 2. 按计划时间预约下一拍，超期时从当前时间重新预约。 */
    s_u64NextTickUs += s_u32TickUs;
    if (s_u64NextTickUs <= u64NowUs) {
        s_u64NextTickUs = u64NowUs + s_u32TickUs;
    }
    systick_set_next_time(s_u64NextTickUs);
}

/**
 * @fn     im_gimbal_scheduler_init
 * @brief  在时基启动前清空任务并设置节拍频率。
 * @param  tick_hz 非零节拍频率，Hz，须能整除 1000000。
 * @retval IM_OK 成功，IM_ERR_INVALID_PARAM 表示频率不支持。
 */
error_code_t im_gimbal_scheduler_init(uint32_t tick_hz)
{
    if (tick_hz == 0U || 1000000U % tick_hz != 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    s_u8TaskCount = 0U;
    s_u8DueTasks = 0U;
    s_u32TickHz = tick_hz;
    s_u32TickUs = 1000000U / tick_hz;
    return IM_OK;
}

/**
 * @fn     im_gimbal_scheduler_create_task
 * @brief  在启动时基前注册前台周期任务。
 * @param  task 前台任务入口。
 * @param  period_ms 任务周期，ms，须为节拍的整数倍。
 * @retval IM_OK 成功，其余为参数、状态或容量错误。
 */
error_code_t im_gimbal_scheduler_create_task(gimbal_scheduler_task_t task, uint32_t period_ms)
{
    uint64_t period_milli_ticks;

    if (task == NULL || period_ms == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_u32TickHz == 0U) {
        return IM_ERR_NOT_READY;
    }
    if (s_u8TaskCount >= SCHEDULER_MAX_TASKS) {
        return IM_ERR_NO_SPACE;
    }
    period_milli_ticks = (uint64_t)period_ms * s_u32TickHz;
    uint64_t period_ticks = period_milli_ticks / 1000U;
    if (period_milli_ticks % 1000U != 0U || period_ticks > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    s_asTasks[s_u8TaskCount] = (SchedulerEntry_t){
        .task = task,
        .u32PeriodTicks = (uint32_t)period_ticks,
        .u32TicksLeft = (uint32_t)period_ticks,
    };
    ++s_u8TaskCount;
    return IM_OK;
}

/**
 * @fn     im_gimbal_scheduler_start
 * @brief  在任务注册和中断配置完成后启动首拍。
 * @retval IM_OK 成功，IM_ERR_NOT_READY 表示调度器尚未初始化。
 */
error_code_t im_gimbal_scheduler_start(void)
{
    if (s_u32TickUs == 0U) {
        return IM_ERR_NOT_READY;
    }
    s_u64NextTickUs = sys_time_get_us() + s_u32TickUs;
    systick_set_event_callback(Scheduler_Tick);
    systick_set_next_time(s_u64NextTickUs);
    return IM_OK;
}

/**
 * @fn     im_gimbal_scheduler_run
 * @brief  在前台按注册顺序执行到期任务。
 * @retval None
 */
void im_gimbal_scheduler_run(void)
{
    irq_flags_t uFlags;
    uint8_t u8DueTasks;

    /* 1. 取走到期标志，保留取走后中断置位的新任务。 */
    if (s_u8DueTasks == 0U) {
        return;
    }
    local_irq_save(uFlags);
    u8DueTasks = s_u8DueTasks;
    s_u8DueTasks = 0U;
    local_irq_restore(uFlags);

    /* 2. 按注册顺序执行同一拍到期的任务。 */
    for (uint8_t i = 0U; i < s_u8TaskCount; ++i) {
        if ((u8DueTasks & (1U << i)) != 0U) {
            s_asTasks[i].task();
        }
    }
}
