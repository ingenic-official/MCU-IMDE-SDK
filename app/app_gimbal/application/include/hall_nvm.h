/**
 * @file       hall_nvm.h
 * @author     武汉MCU产品线团队
 * @brief      启动 NOR 上的双霍尔标定参数读写。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef HALL_NVM_H
#define HALL_NVM_H

#include "hall_angle.h"
#include "im_error.h"

typedef struct {
    gimbal_hall_cal_t sHall;  /*!< 两路中点和三个 Q15 校正系数。 */
    uint16_t u16ZeroPhase;  /*!< 未修正方向的霍尔零位相位码。 */
    int16_t s16Direction;   /*!< 霍尔角到 FOC 电角的方向，取 +1 或 -1。 */
} gimbal_hall_calibration_t;

/**
 * @brief 在前台读取并校验 NOR 标定记录，传入的输出指针必须有效。
 * @param cal_out 校验通过时输出标定参数。
 * @param jedec_id_out 输出 NOR JEDEC ID，未读到时为 0。
 * @retval IM_OK 成功，IM_ERR_NOT_FOUND 表示无记录，其他值为参数、记录或存储错误。
 */
error_code_t im_gimbal_hall_nvm_load(gimbal_hall_calibration_t *cal_out, uint32_t *jedec_id_out);

/**
 * @brief 在前台停机状态下保存标定参数并回读校验。
 * @param cal 有效标定参数，不能为空。
 * @retval IM_OK 成功，其余为参数或存储错误。
 */
error_code_t im_gimbal_hall_nvm_save(const gimbal_hall_calibration_t *cal);

#endif /* HALL_NVM_H */
