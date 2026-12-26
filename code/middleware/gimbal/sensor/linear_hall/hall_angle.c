/**
 * @file       hall_angle.c
 * @author     武汉MCU产品线团队
 * @brief      双线性霍尔定点电角解算和扫转校正。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "hall_angle.h"

#include <stdlib.h>


#define FIT_COORD_ONE      4096            /*!< 归一化坐标的 Q12 单位。 */
#define FIT_ONE            1048576LL       /*!< 方程求解的 Q20 单位。 */
#define FIT_TARGET_Q15      24576           /*!< 校正后圆的目标半径，0.75 pu。 */
#define FIT_MIN_SPAN_ADC    128             /*!< 单路拟合所需的最小 ADC 峰峰值。 */
#define FIT_MIN_POINTS      32U             /*!< 拟合所需的最少双路采样点。 */
#define FIT_MIN_PIVOT       (FIT_ONE / 1024) /*!< 低于此主元时视为方程退化。 */
#define FIT_MIN_TRAVEL      57344           /*!< 检查实际走过的电角，至少 7/8 圈。 */

#define HALL_MIN_VECTOR_Q15 4096 /*!< 无有效角度时的最小轴幅值门槛。 */

static const uint16_t s_au16AtanPhase[] = {
    8192U, 4836U, 2555U, 1297U, 651U, 326U, 163U, 81U,
    41U, 20U, 10U, 5U, 3U, 1U, 1U,
};

/**
 * @fn     im_gimbal_hall_get_phase
 * @brief  校正双路霍尔向量并用定点 CORDIC 计算环绕电角。
 * @param  cal 椭圆校正参数。
 * @param  hall1 HAL1 原始 ADC 计数。
 * @param  hall2 HAL2 原始 ADC 计数。
 * @param  phase_out 输出电角，一整圈为 65536 计数。
 * @retval true 角度有效。
 * @retval false 校正后向量过小或超出 Q15 范围。
 */
bool im_gimbal_hall_get_phase(const gimbal_hall_cal_t *cal,
                         uint16_t hall1, uint16_t hall2, uint16_t *phase_out)
{
    if (cal == NULL || phase_out == NULL) {
        return false;
    }

    int32_t s32Hall1 = (int32_t)hall1 - cal->u16Center1;
    int32_t s32Hall2 = (int32_t)hall2 - cal->u16Center2;
    int32_t s32X = s32Hall1 * cal->s16X1Gain;
    int64_t s64Y = (int64_t)s32Hall1 * cal->s16Y1Gain + s32Hall2 * cal->s16Y2Gain;
    int32_t s32Y;
    int32_t s32Phase = 0;

    /* 1. 检查校正后向量，再转到 CORDIC 的收敛区间。 */
    if (s32X < INT16_MIN || s32X > INT16_MAX || s64Y < INT16_MIN || s64Y > INT16_MAX) {
        return false;
    }
    s32Y = (int32_t)s64Y;
    if (s32X > -HALL_MIN_VECTOR_Q15 && s32X < HALL_MIN_VECTOR_Q15 &&
        s32Y > -HALL_MIN_VECTOR_Q15 && s32Y < HALL_MIN_VECTOR_Q15) {
        return false;
    }
    if (s32X < 0) {
        s32X = -s32X;
        s32Y = -s32Y;
        s32Phase = 32768;
    }

    /* 2. 将向量旋到 X 轴，累计每步相位。 */
    for (unsigned int i = 0U; i < sizeof(s_au16AtanPhase) / sizeof(s_au16AtanPhase[0]); ++i) {
        int32_t s32XStep = s32X >> i;
        int32_t s32YStep = s32Y >> i;

        if (s32Y > 0) {
            s32X += s32YStep;
            s32Y -= s32XStep;
            s32Phase += s_au16AtanPhase[i];
        } else if (s32Y < 0) {
            s32X -= s32YStep;
            s32Y += s32XStep;
            s32Phase -= s_au16AtanPhase[i];
        } else {
            break;
        }
    }
    *phase_out = (uint16_t)s32Phase;
    return true;
}

/**
 * @fn     GimbalHallFit_Solve
 * @brief  通过带主元选择的消元求三个 Q20 椭圆系数。
 * @param  aMatrix 三行四列的增广矩阵，解原地放在最后一列。
 * @retval true 得到有效解。
 * @retval false 方程退化或系数超出范围。
 */
static bool GimbalHallFit_Solve(int64_t aMatrix[3][4])
{
    /* 1. 逐列选择主元并消去下方各行的未知量。 */
    for (unsigned int col = 0U; col < 3U; ++col) {
        unsigned int pivot = col;
        int64_t s64Divisor;

        /* 在当前行及其下方选取绝对值最大的主元。 */
        for (unsigned int row = col + 1U; row < 3U; ++row) {
            if (llabs(aMatrix[row][col]) > llabs(aMatrix[pivot][col])) {
                pivot = row;
            }
        }

        /* 主元绝对值过小时，方程退化或接近奇异。 */
        s64Divisor = aMatrix[pivot][col];
        if (llabs(s64Divisor) < FIT_MIN_PIVOT) {
            return false;
        }

        /* 交换两行中从当前列到右侧常数列的部分。 */
        for (unsigned int j = col; j < 4U; ++j) {
            int64_t s64Cell = aMatrix[col][j];

            aMatrix[col][j] = aMatrix[pivot][j];
            aMatrix[pivot][j] = s64Cell;
        }

        /* 用主元行更新下方各行的剩余系数和右侧常数项。 */
        for (unsigned int row = col + 1U; row < 3U; ++row) {
            /* 消元比例使用 Q20 表示。 */
            int64_t s64Factor = aMatrix[row][col] * FIT_ONE / s64Divisor;

            /* 乘积除以 FIT_ONE 后回到 Q20，已消去的列由后续步骤跳过。 */
            for (unsigned int j = col + 1U; j < 4U; ++j) {
                aMatrix[row][j] -= s64Factor * aMatrix[col][j] / FIT_ONE;
            }
        }
    }

    /* 2. 从最后一行向上回代，检查系数并将解写回常数列。 */
    for (int row = 2; row >= 0; --row) {
        /* 用当前行的常数项减去已经求得的项。 */
        int64_t s64Rhs = aMatrix[row][3];

        /* 已求得的未知量存放在对应行的常数列。 */
        for (int col = row + 1; col < 3; ++col) {
            s64Rhs -= aMatrix[row][col] * aMatrix[col][3] / FIT_ONE;
        }

        /* 除以对角线元素并保留结果的 Q20 格式。 */
        aMatrix[row][3] = s64Rhs * FIT_ONE / aMatrix[row][row];

        /* 系数绝对值超过 32.0 时判拟合失败。 */
        if (llabs(aMatrix[row][3]) > 32 * FIT_ONE) {
            return false;
        }
    }

    /* 常数列从上到下保存 A、B、C。 */
    return true;
}

/**
 * @fn     GimbalHallFit_Sqrt
 * @brief  对非负 Q20 值求 Q20 平方根。
 * @param  u64Value 非负 Q20 输入。
 * @retval Q20 平方根。
 */
static int64_t GimbalHallFit_Sqrt(uint64_t u64Value)
{
    uint64_t u64Remainder = u64Value * FIT_ONE;
    uint64_t u64Root = 0U;
    uint64_t u64Bit = 1ULL << 62U;

    for (; u64Bit != 0U; u64Bit >>= 2U) {
        if (u64Remainder >= u64Root + u64Bit) {
            u64Remainder -= u64Root + u64Bit;
            u64Root = (u64Root >> 1U) + u64Bit;
        } else {
            u64Root >>= 1U;
        }
    }
    return (int64_t)u64Root;
}

/**
 * @fn     GimbalHall_PhaseDelta
 * @brief  求两相位间的最短有符号增量。
 * @param  phase 当前电角。
 * @param  previous 参考电角。
 * @retval 增量，范围为 -32768 至 32767。
 */
static int32_t GimbalHall_PhaseDelta(uint16_t phase, uint16_t previous)
{
    int32_t delta = (uint16_t)(phase - previous);

    if (delta >= 32768) {
        delta -= 65536;
    }
    return delta;
}

/**
 * @fn     im_gimbal_hall_track_update
 * @brief  累计相邻有效样本的最短电角增量。
 * @param  track 跟踪状态。
 * @param  valid 本次电角是否有效。
 * @param  phase 当前回绕电角。
 */
void im_gimbal_hall_track_update(gimbal_hall_track_t *track, bool valid, uint16_t phase)
{
    if (valid) {
        if (track->bHasPrevious) {
            track->s64Travel += GimbalHall_PhaseDelta(phase, track->u16Previous);
        }
        track->u16Previous = phase;
    }
    track->bHasPrevious = valid;
}

/**
 * @fn     im_gimbal_hall_correct_phase
 * @brief  以标定零位为原点，统一霍尔电角方向。
 * @param  phase 原始回绕电角。
 * @param  zero_phase 标定的原始零位电角。
 * @param  direction 校正方向，取 +1 或 -1。
 * @retval 校正后的回绕电角。
 */
uint16_t im_gimbal_hall_correct_phase(uint16_t phase, uint16_t zero_phase, int16_t direction)
{
    return (uint16_t)(direction * ((int32_t)phase - zero_phase));
}

/**
 * @fn     im_gimbal_hall_window_add
 * @brief  更新 ADC 极值和以首相位为基准的电角统计值。
 * @param  window 窗口状态。
 * @param  sample 本次双路 ADC 样本。
 * @param  cal 电角校正参数，NULL 时仅统计 ADC。
 * @retval true 已加入样本。
 * @retval false 电角无效。
 */
bool im_gimbal_hall_window_add(gimbal_hall_window_t *window,
                               const gimbal_hall_sample_t *sample, const gimbal_hall_cal_t *cal)
{
    uint16_t phase = 0U;
    int32_t delta;

    /* 1. 求当前电角，首个样本建立 ADC 和电角参考。 */
    if (cal != NULL && !im_gimbal_hall_get_phase(cal, sample->u16Hall1, sample->u16Hall2, &phase)) {
        return false;
    }
    if (window->uCount == 0U) {
        window->sMin = *sample;
        window->sMax = *sample;
        window->u16Anchor = phase;
    }

    /* 2. 更新两路 ADC 极值。 */
    if (sample->u16Hall1 < window->sMin.u16Hall1) {
        window->sMin.u16Hall1 = sample->u16Hall1;
    }
    if (sample->u16Hall1 > window->sMax.u16Hall1) {
        window->sMax.u16Hall1 = sample->u16Hall1;
    }
    if (sample->u16Hall2 < window->sMin.u16Hall2) {
        window->sMin.u16Hall2 = sample->u16Hall2;
    }
    if (sample->u16Hall2 > window->sMax.u16Hall2) {
        window->sMax.u16Hall2 = sample->u16Hall2;
    }

    /* 3. 累加相对首相位的偏差，避免直接平均跨越 0° 的相位码。 */
    delta = GimbalHall_PhaseDelta(phase, window->u16Anchor);
    if (delta < window->s32MinDelta) {
        window->s32MinDelta = delta;
    }
    if (delta > window->s32MaxDelta) {
        window->s32MaxDelta = delta;
    }
    window->s64DeltaSum += delta;
    ++window->uCount;
    return true;
}

/**
 * @fn     im_gimbal_hall_window_result
 * @brief  计算两路 ADC 峰峰值、电角峰峰值和平均电角。
 * @param  window 窗口状态。
 * @param  result 输出统计结果，空窗口时清零。
 */
void im_gimbal_hall_window_result(const gimbal_hall_window_t *window, gimbal_hall_window_result_t *result)
{
    *result = (gimbal_hall_window_result_t){0};
    if (window->uCount == 0U) {
        return;
    }

    result->sAdcSpan.u16Hall1 = window->sMax.u16Hall1 - window->sMin.u16Hall1;
    result->sAdcSpan.u16Hall2 = window->sMax.u16Hall2 - window->sMin.u16Hall2;
    result->u16PhaseSpan = (uint16_t)(window->s32MaxDelta - window->s32MinDelta);
    result->u16MeanPhase = (uint16_t)(window->u16Anchor + window->s64DeltaSum / window->uCount);
}

/**
 * @fn     GimbalHallFit_Check
 * @brief  检查校正轨迹的幅值、象限覆盖和实际电角行程。
 * @param  pSamples 扫转期间按时序采集的 ADC 数据。
 * @param  uCount 样本数量。
 * @param  pCal 本次拟合得到的候选系数。
 * @param  ps64TravelPhase 检查通过后接收首扫有符号电角行程，单位为相位码。
 * @retval true 轨迹覆盖完整且各点可以正常解角。
 * @retval false 轨迹过短、幅值异常或出现跳变。
 */
static bool GimbalHallFit_Check(const gimbal_hall_sample_t *pSamples, unsigned int uCount,
                                const gimbal_hall_cal_t *pCal, int64_t *ps64TravelPhase)
{
    uint16_t u16PrevPhase = 0U;
    uint8_t u8Sectors = 0U;
    int64_t s64Travel = 0;

    /* 1. 用全部记录验证，其中奇数下标的点未参加拟合。 */
    for (unsigned int i = 0U; i < uCount; ++i) {
        int32_t s32A = (int32_t)pSamples[i].u16Hall1 - pCal->u16Center1;
        int32_t s32B = (int32_t)pSamples[i].u16Hall2 - pCal->u16Center2;
        int32_t s32X = s32A * pCal->s16X1Gain;
        int32_t s32Y = s32A * pCal->s16Y1Gain + s32B * pCal->s16Y2Gain;
        int64_t s64RadiusSq = (int64_t)s32X * s32X + (int64_t)s32Y * s32Y;
        uint16_t u16Phase;

        if (s64RadiusSq < 16384LL * 16384LL || s64RadiusSq > 32767LL * 32767LL ||
            !im_gimbal_hall_get_phase(pCal, pSamples[i].u16Hall1, pSamples[i].u16Hall2, &u16Phase)) {
            return false;
        }
        u8Sectors |= (uint8_t)(1U << (u16Phase >> 13U));

        /* 2. 按相邻角度的最短方向累计实际走过的电角。 */
        if (i != 0U) {
            int32_t s32Delta = GimbalHall_PhaseDelta(u16Phase, u16PrevPhase);

            if (abs(s32Delta) > 16384) {
                return false;
            }
            s64Travel += s32Delta;
        }
        u16PrevPhase = u16Phase;
    }
    /* 3. 检查八个扇区的覆盖和净电角行程。 */
    if (u8Sectors != UINT8_MAX) {
        return false;
    }
    if (llabs(s64Travel) < FIT_MIN_TRAVEL) {
        return false;
    }

    *ps64TravelPhase = s64Travel;
    return true;
}

/**
 * @fn     im_gimbal_hall_fit
 * @brief  用本次实测数据计算双路中点和 Q15 椭圆校正系数。
 * @param  samples 扫转期间按时序采集的 ADC 数据。
 * @param  sample_count 样本数量。
 * @param  adc_max_count 当前 ADC 的满量程原始码。
 * @param  cal_out 拟合通过后接收新的校正系数。
 * @param  travel_phase_out 拟合通过后接收首扫有符号电角行程，单位为相位码。
 * @retval true 拟合和轨迹检查均通过。
 * @retval false 采样覆盖或椭圆质量不足。
 */
bool im_gimbal_hall_fit(const gimbal_hall_sample_t *samples, unsigned int sample_count, uint16_t adc_max_count,
                    gimbal_hall_cal_t *cal_out, int64_t *travel_phase_out)
{
    uint16_t u16Min1 = UINT16_MAX;
    uint16_t u16Min2 = UINT16_MAX;
    uint16_t u16Max1 = 0U;
    uint16_t u16Max2 = 0U;
    gimbal_hall_cal_t sCandidate;
    int32_t s32Span1;
    int32_t s32Span2;
    int32_t s32Scale;
    int64_t aMatrix[3][4] = {{0}};
    int64_t s64A;
    int64_t s64HalfB;
    int64_t s64C;
    int64_t s64X;
    int64_t s64Y1;
    int64_t s64Y2;
    int64_t s64Denom;

    /* 1. 统计双路霍尔 ADC 峰谷与幅值跨度，检查样本数量、摆幅及饱和边界，计算中点与统一缩放量。 */
    if (samples == NULL || cal_out == NULL || travel_phase_out == NULL ||
        sample_count < FIT_MIN_POINTS || adc_max_count == 0U) {
        return false;
    }
    for (unsigned int i = 0U; i < sample_count; ++i) {
        uint16_t u16A = samples[i].u16Hall1;
        uint16_t u16B = samples[i].u16Hall2;

        /* 更新第 1 路霍尔采样最小值。 */
        if (u16A < u16Min1) {
            u16Min1 = u16A;
        }
        /* 更新第 1 路霍尔采样最大值。 */
        if (u16A > u16Max1) {
            u16Max1 = u16A;
        }
        /* 更新第 2 路霍尔采样最小值。 */
        if (u16B < u16Min2) {
            u16Min2 = u16B;
        }
        /* 更新第 2 路霍尔采样最大值。 */
        if (u16B > u16Max2) {
            u16Max2 = u16B;
        }
    }
    /* 计算两路 ADC 峰峰值跨度。 */
    s32Span1 = (int32_t)u16Max1 - u16Min1;
    s32Span2 = (int32_t)u16Max2 - u16Min2;
    /* 摆幅过小或触及 0 / ADC 满量程饱和边界时，认为扫转覆盖不足或信号限幅，判拟合失败。 */
    if (s32Span1 < FIT_MIN_SPAN_ADC || s32Span2 < FIT_MIN_SPAN_ADC ||
        u16Min1 == 0U || u16Min2 == 0U || u16Max1 >= adc_max_count || u16Max2 >= adc_max_count) {
        return false;
    }
    /* 四舍五入取双路峰谷中点作为去偏中心。 */
    sCandidate.u16Center1 = (uint16_t)(((uint32_t)u16Max1 + u16Min1 + 1U) / 2U);
    sCandidate.u16Center2 = (uint16_t)(((uint32_t)u16Max2 + u16Min2 + 1U) / 2U);
    /* 取两路较大跨度的一半作为统一归一化尺度（四舍五入），将去偏坐标映射到 FIT_COORD_ONE 量级。 */
    s32Scale = ((s32Span1 > s32Span2 ? s32Span1 : s32Span2) + 1) / 2;

    /* 2. 隔点抽取偶数下标样本构造正规方程组，求解椭圆二次型系数 A、B、C。 */
    for (unsigned int i = 0U; i < sample_count; i += 2U) {
        /* 将当前样本去中点并按统一比例缩放到拟合坐标尺度。 */
        int32_t s32X = ((int32_t)samples[i].u16Hall1 - sCandidate.u16Center1) * FIT_COORD_ONE / s32Scale;
        int32_t s32Y = ((int32_t)samples[i].u16Hall2 - sCandidate.u16Center2) * FIT_COORD_ONE / s32Scale;
        /* 构造二次项特征向量 [x^2, x*y, y^2]，均缩放回 FIT_COORD_ONE 定标。 */
        const int32_t aFeat[3] = {
            s32X * s32X / FIT_COORD_ONE, s32X * s32Y / FIT_COORD_ONE, s32Y * s32Y / FIT_COORD_ONE,
        };

        /* 累加正规方程左侧 3x3 协方差/Gram 矩阵及右侧常数列（右端项目标为 1，对应 FIT_COORD_ONE）。 */
        for (unsigned int row = 0U; row < 3U; ++row) {
            for (unsigned int col = 0U; col < 3U; ++col) {
                aMatrix[row][col] += (int64_t)aFeat[row] * aFeat[col];
            }
            aMatrix[row][3] += (int64_t)aFeat[row] * FIT_COORD_ONE;
        }
    }
    /* 统一除掉抽取样本数与特征定标缩放因子，使增广矩阵量级对齐到 FIT_ONE。 */
    s64Denom = (((int64_t)sample_count + 1) / 2) * (FIT_COORD_ONE * FIT_COORD_ONE / FIT_ONE);
    for (unsigned int row = 0U; row < 3U; ++row) {
        for (unsigned int col = 0U; col < 4U; ++col) {
            aMatrix[row][col] /= s64Denom;
        }
    }
    /* 调用列主元高斯消元求解 [A, B, C]；若矩阵奇异或解超限则返回 false。 */
    if (!GimbalHallFit_Solve(aMatrix)) {
        return false;
    }

    /* 3. 校验椭圆正定性，分解出正交/斜交轴向增益并量化为 Q15 候选参数，再做轨迹检查。 */
    /* 提取拟合得到的二次型系数 A、B/2、C（对应 A*x^2 + 2*(B/2)*x*y + C*y^2 = 1）。 */
    s64A = aMatrix[0][3];
    s64HalfB = aMatrix[1][3] / 2;
    s64C = aMatrix[2][3];
    /* 正定椭圆需满足 A > 0、C > 0 且判别式 A*C > (B/2)^2，否则不是有效闭合椭圆。 */
    if (s64A <= 0 || s64C <= 0 || s64A * s64C <= s64HalfB * s64HalfB) {
        return false;
    }
    /* 计算分解后的第一轴增益中间量（开方前先消去耦合项 (B/2)^2 / C）。 */
    s64X = GimbalHallFit_Sqrt((uint64_t)(s64A - s64HalfB * s64HalfB / s64C));
    /* 计算第二轴主增益中间量。 */
    s64Y2 = GimbalHallFit_Sqrt((uint64_t)s64C);
    /* 计算交叉耦合增益中间量。 */
    s64Y1 = s64Y2 * s64HalfB / s64C;
    /* 合并定点数缩放因子 FIT_ONE 与坐标缩放量 s32Scale，准备转换到 Q15 增益。 */
    s64Denom = FIT_ONE * s32Scale;
    /* 四舍五入量化为 Q15 格式。 */
    s64X = (s64X * FIT_TARGET_Q15 + s64Denom / 2) / s64Denom;
    s64Y2 = (s64Y2 * FIT_TARGET_Q15 + s64Denom / 2) / s64Denom;
    /* 有符号交叉耦合项按正负方向分别做四舍五入，量化为 Q15。 */
    s64Y1 = (s64Y1 * FIT_TARGET_Q15 + (s64Y1 < 0 ? -s64Denom / 2 : s64Denom / 2)) / s64Denom;
    /* 检查量化后的 Q15 增益是否在 int16_t 合法范围内，且两路主增益均大于 0。 */
    if (s64X <= 0 || s64X > INT16_MAX || s64Y2 <= 0 || s64Y2 > INT16_MAX ||
        s64Y1 < INT16_MIN || s64Y1 > INT16_MAX) {
        return false;
    }
    /* 写入候选 Q15 校正系数。 */
    sCandidate.s16X1Gain = (int16_t)s64X;
    sCandidate.s16Y1Gain = (int16_t)s64Y1;
    sCandidate.s16Y2Gain = (int16_t)s64Y2;
    /* 校验整段扫转轨迹在当前候选参数下的质量与首扫电角行程。 */
    if (!GimbalHallFit_Check(samples, sample_count, &sCandidate, travel_phase_out)) {
        return false;
    }
    /* 全部检查通过，提交新的校正系数结构体。 */
    *cal_out = sCandidate;
    return true;
}
