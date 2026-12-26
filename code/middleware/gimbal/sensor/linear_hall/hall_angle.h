/**
 * @file       hall_angle.h
 * @author     武汉MCU产品线团队
 * @brief      双线性霍尔扫转拟合和实时电角接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef HALL_ANGLE_H
#define HALL_ANGLE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t u16Hall1; /*!< 第一路霍尔 ADC 原始码。 */
    uint16_t u16Hall2; /*!< 第二路霍尔 ADC 原始码。 */
} gimbal_hall_sample_t;

typedef struct {
    uint16_t u16Center1; /*!< HAL1 中点，ADC 计数。 */
    uint16_t u16Center2; /*!< HAL2 中点，ADC 计数。 */
    int16_t s16X1Gain;   /*!< HAL1 到 X 的增益，Q15/计数。 */
    int16_t s16Y1Gain;   /*!< HAL1 到 Y 的增益，Q15/计数。 */
    int16_t s16Y2Gain;   /*!< HAL2 到 Y 的增益，Q15/计数。 */
} gimbal_hall_cal_t;

typedef struct {
    bool bHasPrevious;     /*!< 已有上一帧有效相位。 */
    uint16_t u16Previous;  /*!< 上一帧回绕电角。 */
    int64_t s64Travel;     /*!< 有符号累计行程，相位码。 */
} gimbal_hall_track_t;

typedef struct {
    gimbal_hall_sample_t sMin; /*!< 两路 ADC 最小值。 */
    gimbal_hall_sample_t sMax; /*!< 两路 ADC 最大值。 */
    uint16_t u16Anchor;        /*!< 首样本电角。 */
    int32_t s32MinDelta;       /*!< 最小电角偏差。 */
    int32_t s32MaxDelta;       /*!< 最大电角偏差。 */
    int64_t s64DeltaSum;       /*!< 相对首样本的电角偏差之和。 */
    unsigned int uCount;      /*!< 有效样本数。 */
} gimbal_hall_window_t;

typedef struct {
    gimbal_hall_sample_t sAdcSpan; /*!< 两路 ADC 峰峰值。 */
    uint16_t u16PhaseSpan;         /*!< 电角峰峰值，相位码。 */
    uint16_t u16MeanPhase;         /*!< 平均回绕电角。 */
} gimbal_hall_window_result_t;

/**
 * @brief 把双路霍尔 ADC 计数校正为回绕电角，供前台任务调用。
 * @param cal 椭圆校正参数，不能为空。
 * @param hall1 HAL1 原始 ADC 计数。
 * @param hall2 HAL2 原始 ADC 计数。
 * @param phase_out 有效时输出电角，一整圈为 65536 计数，不能为空。
 * @retval true 已输出有效电角。
 * @retval false 参数无效或校正向量超出有效范围。
 */
bool im_gimbal_hall_get_phase(const gimbal_hall_cal_t *cal,
                              uint16_t hall1, uint16_t hall2, uint16_t *phase_out);

/**
 * @brief 用停机后的扫转样本求校正系数，并检查轨迹。
 * @param samples 按时间排列的双路 ADC 数据，不能为空。
 * @param sample_count 样本数量。
 * @param adc_max_count 当前 ADC 的满量程原始码。
 * @param cal_out 成功时输出校正系数，不能为空。
 * @param travel_phase_out 成功时输出有符号电角行程，不能为空。
 * @retval true 拟合和轨迹检查通过。
 * @retval false 参数、样本或轨迹无效。
 */
bool im_gimbal_hall_fit(const gimbal_hall_sample_t *samples, unsigned int sample_count, uint16_t adc_max_count,
                        gimbal_hall_cal_t *cal_out, int64_t *travel_phase_out);

/**
 * @brief 跟踪连续观测的电角行程。
 * @param track 跟踪状态，首次调用前清零。
 * @param valid 当前电角是否有效。无效时断开相邻样本的连续性，保留累计行程。
 * @param phase 当前回绕电角，无效时忽略。
 */
void im_gimbal_hall_track_update(gimbal_hall_track_t *track, bool valid, uint16_t phase);

/**
 * @brief 用已标定的方向和零位校正电角。
 * @param phase 原始回绕电角。
 * @param zero_phase 标定的原始零位电角。
 * @param direction 校正方向，取 +1 或 -1。
 * @retval 校正后的回绕电角。
 */
uint16_t im_gimbal_hall_correct_phase(uint16_t phase, uint16_t zero_phase, int16_t direction);

/**
 * @brief 累计稳定窗口内的双路 ADC 和可选电角。
 * @param window 窗口状态，每次对齐前清零。
 * @param sample 本次双路 ADC 样本。
 * @param cal 计算电角所用的参数。整个窗口传 NULL 时仅统计 ADC。
 * @retval true 已加入样本。
 * @retval false 电角无效，样本未加入。
 */
bool im_gimbal_hall_window_add(gimbal_hall_window_t *window,
                               const gimbal_hall_sample_t *sample, const gimbal_hall_cal_t *cal);

/**
 * @brief 计算窗口峰峰值和环绕电角平均值。
 * @param window 已有有效样本的窗口。
 * @param result 输出统计结果。
 */
void im_gimbal_hall_window_result(const gimbal_hall_window_t *window, gimbal_hall_window_result_t *result);

#endif /* HALL_ANGLE_H */
