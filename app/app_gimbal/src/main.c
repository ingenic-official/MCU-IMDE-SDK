/**
 * @file       main.c
 * @author     武汉MCU产品线团队
 * @brief      单轴云台应用入口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "board.h"
#include "mc_para.h"
#include "im_log.h"
#include "motor_tasks.h"
#include "systemIrq.h"
#include "task_scheduler.h"

/**
 * @fn     gimbal_start
 * @brief  配置板级硬件并启动调度时基。
 * @retval IM_OK 成功，其余为启动错误。
 */
static error_code_t gimbal_start(void)
{
    error_code_t ret;

    /* 1. 初始化硬件和前台任务，失败时保持输出关闭。 */
    ret = bsp_board_init(MOTOR_ENABLE != 0U, IMU_ENABLE != 0U, BOARD_PWM_TARGET_HZ);
    if (ret != IM_OK) {
        IM_LOGE("gimbal board init failed: %d", (int)ret);
        return ret;
    }
    ret = im_gimbal_tasks_init();
    if (ret != IM_OK) {
        IM_LOGE("gimbal task init failed: %d", (int)ret);
        return ret;
    }

    /* 2. 外设和任务就绪后使能中断并启动时基。 */
    ret = im_gimbal_irq_init();
    if (ret != IM_OK) {
        IM_LOGE("gimbal IRQ init failed: %d", (int)ret);
        return ret;
    }
    ret = im_gimbal_scheduler_start();
    if (ret != IM_OK) {
        IM_LOGE("gimbal scheduler start failed: %d", (int)ret);
    }
    return ret;
}

/**
 * @fn     main
 * @brief  初始化板级硬件后进入裸机前台轮询。
 * @retval IM_ERR_NOT_READY 启动失败。
 */
int main(void)
{
    if (gimbal_start() != IM_OK) {
        return (int)IM_ERR_NOT_READY;
    }
    for (;;) {
        im_gimbal_scheduler_run();
    }
}
