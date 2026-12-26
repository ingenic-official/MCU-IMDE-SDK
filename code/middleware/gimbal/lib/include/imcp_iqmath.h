/**
 * @file       imcp_iqmath.h
 * @author     Motor Team
 * @brief      提供 IMCP Q15/Q31 基础定点运算接口
 *
 * @copyright 版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright Copyright (c) 2026 Ingenic Semiconductor Co.,Ltd
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 */

#ifndef IMCP_IQMATH_H
#define IMCP_IQMATH_H

#include "imcp_types.h"

/**
 * @addtogroup IMCP_Layer
 * @{
 */

/**
 * @addtogroup IMCP_IQMath
 * @{
 * @brief      IMCP Q15/Q31 基础定点运算模块
 */

/**
 * @defgroup IMCP_IQMath_exported_macros IMCP_IQMath 导出宏
 * @{
 */

/**
 * @defgroup IMCP_IQMath_exported_macros_group1 IMCP_IQMath 常量转换宏
 * @{
 * @brief      编译期浮点常量到定点数的转换
 */

/**
 * @def IMCP_IQMath_Q15
 * @brief      将编译期浮点常量转换为 Q1.15 定点值
 *
 * @param      x      无副作用的编译期浮点常量
 *
 * @return     饱和到 Q1.15 范围的定点值
 *
 * @note       不得用于运行时浮点数据转换。
 */
#define IMCP_IQMath_Q15(x)                                                      \
    ((IMCP_Q15_T)(((x) < 0.999969482421875) ?                                  \
        (((x) >= -1.0) ? ((x) * 32768.0) : INT16_MIN) : INT16_MAX))

/**
 * @def IMCP_IQMath_Q31
 * @brief      将编译期浮点常量转换为 Q1.31 定点值
 *
 * @param      x      无副作用的编译期浮点常量
 *
 * @return     饱和到 Q1.31 范围的定点值
 *
 * @note       不得用于运行时浮点数据转换。
 */
#define IMCP_IQMath_Q31(x)                                                      \
    ((IMCP_Q31_T)(((x) < 1.0) ?                                                \
        (((x) >= -1.0) ? ((x) * 2147483648.0) : INT32_MIN) : INT32_MAX))

/** @} */ /* IMCP_IQMath_exported_macros_group1 */
/** @} */ /* IMCP_IQMath_exported_macros */

/**
 * @defgroup IMCP_IQMath_exported_funcs IMCP_IQMath 导出函数
 * @{
 */

/**
 * @defgroup IMCP_IQMath_exported_funcs_group1 IMCP_IQMath 格式转换
 * @{
 * @brief      Q15/Q31 格式转换和饱和收窄
 */

/**
 * @function   IMCP_IQMath_Q15ToQ31
 *
 * @brief      将 Q1.15 定点值转换为 Q1.31 定点值
 *
 * @param[in]  value  Q1.15 输入值
 *
 * @return     数值等价的 Q1.31 定点值
 */
static inline IMCP_Q31_T IMCP_IQMath_Q15ToQ31(IMCP_Q15_T value)
{
    return (IMCP_Q31_T)((IMCP_Q31_T)value << 16U);
}

/**
 * @function   IMCP_IQMath_Q31ToQ15
 *
 * @brief      将 Q1.31 定点值截断为 Q1.15 定点值
 *
 * @param[in]  value  Q1.31 输入值
 *
 * @return     丢弃低 16 位后的 Q1.15 定点值
 */
static inline IMCP_Q15_T IMCP_IQMath_Q31ToQ15(IMCP_Q31_T value)
{
    return (IMCP_Q15_T)(value >> 16U);
}

/**
 * @function   IMCP_IQMath_SatQ15
 *
 * @brief      将 32 位 Q15 标度中间值饱和到 Q1.15 范围
 *
 * @param[in]  value  使用 32 位容器保存的 Q15 标度中间值
 *
 * @return     饱和到 [INT16_MIN, INT16_MAX] 的 Q1.15 定点值
 *
 * @note       输入不是 Q1.31 格式。
 */
static inline IMCP_Q15_T IMCP_IQMath_SatQ15(int32_t value)
{
    value = (value > (int32_t)INT16_MAX) ? (int32_t)INT16_MAX : value;
    value = (value < (int32_t)INT16_MIN) ? (int32_t)INT16_MIN : value;

    return (IMCP_Q15_T)value;
}

/** @} */ /* IMCP_IQMath_exported_funcs_group1 */

/**
 * @defgroup IMCP_IQMath_exported_funcs_group2 IMCP_IQMath Q15 运算
 * @{
 * @brief      Q15 普通运算和饱和运算
 */

/**
 * @function   IMCP_IQMath_NegQ15
 *
 * @brief      对 Q1.15 定点值取负，不进行饱和处理
 *
 * @param[in]  value  Q1.15 输入值
 *
 * @return     Q1.15 取负结果
 *
 * @warning    调用方必须保证输入不是 INT16_MIN。
 */
static inline IMCP_Q15_T IMCP_IQMath_NegQ15(IMCP_Q15_T value)
{
    return (IMCP_Q15_T)(-value);
}

/**
 * @function   IMCP_IQMath_NegSatQ15
 *
 * @brief      对 Q1.15 定点值执行饱和取负
 *
 * @param[in]  value  Q1.15 输入值
 *
 * @return     Q1.15 饱和取负结果
 */
static inline IMCP_Q15_T IMCP_IQMath_NegSatQ15(IMCP_Q15_T value)
{
    return (value == (IMCP_Q15_T)INT16_MIN) ?
           (IMCP_Q15_T)INT16_MAX : (IMCP_Q15_T)(-value);
}

/**
 * @function   IMCP_IQMath_AbsQ15
 *
 * @brief      计算 Q1.15 定点值的绝对值，不进行饱和处理
 *
 * @param[in]  value  Q1.15 输入值
 *
 * @return     Q1.15 绝对值
 *
 * @warning    调用方必须保证输入不是 INT16_MIN。
 */
static inline IMCP_Q15_T IMCP_IQMath_AbsQ15(IMCP_Q15_T value)
{
    return (value < 0) ? (IMCP_Q15_T)(-value) : value;
}

/**
 * @function   IMCP_IQMath_AbsSatQ15
 *
 * @brief      计算 Q1.15 定点值的饱和绝对值
 *
 * @param[in]  value  Q1.15 输入值
 *
 * @return     Q1.15 饱和绝对值
 */
static inline IMCP_Q15_T IMCP_IQMath_AbsSatQ15(IMCP_Q15_T value)
{
    return (value < 0) ? IMCP_IQMath_NegSatQ15(value) : value;
}

/**
 * @function   IMCP_IQMath_AddQ15
 *
 * @brief      两个 Q1.15 定点数相加，不进行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.15 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     Q1.15 加法结果
 *
 * @warning    调用方必须保证结果在 Q1.15 范围内。
 */
static inline IMCP_Q15_T IMCP_IQMath_AddQ15(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    return (IMCP_Q15_T)(lhs + rhs);
}

/**
 * @function   IMCP_IQMath_AddSatQ15
 *
 * @brief      两个 Q1.15 定点数相加，并对结果执行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.15 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     饱和到 [INT16_MIN, INT16_MAX] 的 Q1.15 加法结果
 */
static inline IMCP_Q15_T IMCP_IQMath_AddSatQ15(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    return IMCP_IQMath_SatQ15((int32_t)lhs + (int32_t)rhs);
}

/**
 * @function   IMCP_IQMath_SubQ15
 *
 * @brief      两个 Q1.15 定点数相减，不进行饱和处理
 *
 * @param[in]  lhs    被减数，Q1.15 格式
 * @param[in]  rhs    减数，Q1.15 格式
 *
 * @return     Q1.15 减法结果
 *
 * @warning    调用方必须保证结果在 Q1.15 范围内。
 */
static inline IMCP_Q15_T IMCP_IQMath_SubQ15(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    return (IMCP_Q15_T)(lhs - rhs);
}

/**
 * @function   IMCP_IQMath_SubSatQ15
 *
 * @brief      两个 Q1.15 定点数相减，并对结果执行饱和处理
 *
 * @param[in]  lhs    被减数，Q1.15 格式
 * @param[in]  rhs    减数，Q1.15 格式
 *
 * @return     饱和到 [INT16_MIN, INT16_MAX] 的 Q1.15 减法结果
 */
static inline IMCP_Q15_T IMCP_IQMath_SubSatQ15(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    return IMCP_IQMath_SatQ15((int32_t)lhs - (int32_t)rhs);
}

/**
 * @function   IMCP_IQMath_MulQ15
 *
 * @brief      两个 Q1.15 定点数相乘，不进行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.15 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     乘积截断低 15 位后的 Q1.15 结果
 *
 * @warning    调用方必须保证乘积在 Q1.15 范围内。
 */
static inline IMCP_Q15_T IMCP_IQMath_MulQ15(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    return (IMCP_Q15_T)(((int32_t)lhs * (int32_t)rhs) >> 15U);
}

/**
 * @function   IMCP_IQMath_MulSatQ15
 *
 * @brief      两个 Q1.15 定点数相乘，并对结果执行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.15 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     乘积截断低 15 位并饱和后的 Q1.15 结果
 */
static inline IMCP_Q15_T IMCP_IQMath_MulSatQ15(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    int32_t product = (int32_t)lhs * (int32_t)rhs;
    int32_t result = product >> 15U;

    return IMCP_IQMath_SatQ15(result);
}

/**
 * @function   IMCP_IQMath_MulQ15ToQ31
 *
 * @brief      两个 Q1.15 定点数相乘并输出 Q1.31 结果
 *
 * @param[in]  lhs    左操作数，Q1.15 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     Q1.31 乘法结果
 *
 * @warning    调用方必须保证乘积不超过 Q1.31 可表示范围。
 */
static inline IMCP_Q31_T IMCP_IQMath_MulQ15ToQ31(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    return (IMCP_Q31_T)(((int32_t)lhs * (int32_t)rhs) << 1U);
}

/**
 * @function   IMCP_IQMath_MulSatQ15ToQ31
 *
 * @brief      两个 Q1.15 定点数相乘并输出饱和 Q1.31 结果
 *
 * @param[in]  lhs    左操作数，Q1.15 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     Q1.31 饱和乘法结果
 */
static inline IMCP_Q31_T IMCP_IQMath_MulSatQ15ToQ31(IMCP_Q15_T lhs, IMCP_Q15_T rhs)
{
    IMCP_Q31_T result = IMCP_IQMath_MulQ15ToQ31(lhs, rhs);

    return (result == (IMCP_Q31_T)INT32_MIN) ?
           (IMCP_Q31_T)INT32_MAX : result;
}

/**
 * @function   IMCP_IQMath_ShLQ15
 *
 * @brief      对 Q1.15 定点值执行普通左移
 *
 * @param[in]  value  Q1.15 输入值
 * @param[in]  shift  左移位数；大于等于 16 时结果为零
 *
 * @return     未饱和的 Q1.15 左移结果
 *
 * @warning    调用方必须保证移位结果在 Q1.15 范围内。
 */
static inline IMCP_Q15_T IMCP_IQMath_ShLQ15(IMCP_Q15_T value, uint16_t shift)
{
    if (shift >= 16U) {
        return (IMCP_Q15_T)0;
    }

    return (IMCP_Q15_T)(value << shift);
}

/**
 * @function   IMCP_IQMath_ShLSatQ15
 *
 * @brief      对 Q1.15 定点值执行饱和左移
 *
 * @param[in]  value  Q1.15 输入值
 * @param[in]  shift  左移位数；大于等于 16 时非零输入按符号饱和
 *
 * @return     Q1.15 饱和左移结果
 */
static inline IMCP_Q15_T IMCP_IQMath_ShLSatQ15(IMCP_Q15_T value, uint16_t shift)
{
    IMCP_Q15_T result;
    IMCP_Q15_T max_input;
    IMCP_Q15_T min_input;

    if (shift >= 16U) {
        return (value == 0) ? (IMCP_Q15_T)0 :
               ((value < 0) ? (IMCP_Q15_T)INT16_MIN : (IMCP_Q15_T)INT16_MAX);
    }

    result = (IMCP_Q15_T)(value << shift);
    max_input = (IMCP_Q15_T)((IMCP_Q15_T)INT16_MAX >> shift);
    min_input = (IMCP_Q15_T)((IMCP_Q15_T)INT16_MIN >> shift);
    result = (value > max_input) ? (IMCP_Q15_T)INT16_MAX : result;
    result = (value <= min_input) ? (IMCP_Q15_T)INT16_MIN : result;

    return result;
}

/**
 * @function   IMCP_IQMath_ShRQ15
 *
 * @brief      对 Q1.15 定点值执行算术右移
 *
 * @param[in]  value  Q1.15 输入值
 * @param[in]  shift  右移位数；大于等于 16 时结果为符号扩展值
 *
 * @return     Q1.15 算术右移结果
 */
static inline IMCP_Q15_T IMCP_IQMath_ShRQ15(IMCP_Q15_T value, uint16_t shift)
{
    if (shift >= 16U) {
        return (value < 0) ? (IMCP_Q15_T) - 1 : (IMCP_Q15_T)0;
    }

    return (IMCP_Q15_T)(value >> shift);
}

/**
 * @function   IMCP_IQMath_ShLBiQ15
 *
 * @brief      对 Q1.15 定点值执行 MLIB 兼容的双向移位
 *
 * @param[in]  value  Q1.15 输入值
 * @param[in]  shift  有符号移位量；正值饱和左移，负值算术右移
 *
 * @return     移位后的 Q1.15 值
 */
static inline IMCP_Q15_T IMCP_IQMath_ShLBiQ15(IMCP_Q15_T value,
        int16_t shift)
{
    return (shift < 0) ?
           IMCP_IQMath_ShRQ15(value, (uint16_t)(-(int32_t)shift)) :
           IMCP_IQMath_ShLSatQ15(value, (uint16_t)shift);
}

/**
 * @function   IMCP_IQMath_ShRBiQ15
 *
 * @brief      对 Q1.15 定点值执行 MLIB 兼容的反向双向移位
 *
 * @param[in]  value  Q1.15 输入值
 * @param[in]  shift  有符号移位量；正值算术右移，负值饱和左移
 *
 * @return     移位后的 Q1.15 值
 */
static inline IMCP_Q15_T IMCP_IQMath_ShRBiQ15(IMCP_Q15_T value,
        int16_t shift)
{
    return (shift < 0) ?
           IMCP_IQMath_ShLSatQ15(value, (uint16_t)(-(int32_t)shift)) :
           IMCP_IQMath_ShRQ15(value, (uint16_t)shift);
}

/** @} */ /* IMCP_IQMath_exported_funcs_group2 */

/**
 * @defgroup IMCP_IQMath_exported_funcs_group3 IMCP_IQMath Q31 运算
 * @{
 * @brief      Q31 普通运算和饱和运算
 */

/**
 * @function   IMCP_IQMath_NegQ31
 *
 * @brief      对 Q1.31 定点值取负，不进行饱和处理
 *
 * @param[in]  value  Q1.31 输入值
 *
 * @return     Q1.31 取负结果
 *
 * @warning    调用方必须保证输入不是 INT32_MIN。
 */
static inline IMCP_Q31_T IMCP_IQMath_NegQ31(IMCP_Q31_T value)
{
    return (IMCP_Q31_T)(-value);
}

/**
 * @function   IMCP_IQMath_NegSatQ31
 *
 * @brief      对 Q1.31 定点值执行饱和取负
 *
 * @param[in]  value  Q1.31 输入值
 *
 * @return     Q1.31 饱和取负结果
 */
static inline IMCP_Q31_T IMCP_IQMath_NegSatQ31(IMCP_Q31_T value)
{
    return (value == (IMCP_Q31_T)INT32_MIN) ?
           (IMCP_Q31_T)INT32_MAX : (IMCP_Q31_T)(-value);
}

/**
 * @function   IMCP_IQMath_AbsQ31
 *
 * @brief      计算 Q1.31 定点值的绝对值，不进行饱和处理
 *
 * @param[in]  value  Q1.31 输入值
 *
 * @return     Q1.31 绝对值
 *
 * @warning    调用方必须保证输入不是 INT32_MIN。
 */
static inline IMCP_Q31_T IMCP_IQMath_AbsQ31(IMCP_Q31_T value)
{
    return (value < 0) ? (IMCP_Q31_T)(-value) : value;
}

/**
 * @function   IMCP_IQMath_AbsSatQ31
 *
 * @brief      计算 Q1.31 定点值的饱和绝对值
 *
 * @param[in]  value  Q1.31 输入值
 *
 * @return     Q1.31 饱和绝对值
 */
static inline IMCP_Q31_T IMCP_IQMath_AbsSatQ31(IMCP_Q31_T value)
{
    return (value < 0) ? IMCP_IQMath_NegSatQ31(value) : value;
}

/**
 * @function   IMCP_IQMath_AddQ31
 *
 * @brief      两个 Q1.31 定点数相加，不进行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.31 格式
 * @param[in]  rhs    右操作数，Q1.31 格式
 *
 * @return     Q1.31 加法结果
 *
 * @warning    调用方必须保证结果在 Q1.31 范围内。
 */
static inline IMCP_Q31_T IMCP_IQMath_AddQ31(IMCP_Q31_T lhs, IMCP_Q31_T rhs)
{
    return (IMCP_Q31_T)(lhs + rhs);
}

/**
 * @function   IMCP_IQMath_AddSatQ31
 *
 * @brief      两个 Q1.31 定点数相加，并对结果执行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.31 格式
 * @param[in]  rhs    右操作数，Q1.31 格式
 *
 * @return     饱和到 [INT32_MIN, INT32_MAX] 的 Q1.31 加法结果
 */
static inline IMCP_Q31_T IMCP_IQMath_AddSatQ31(IMCP_Q31_T lhs, IMCP_Q31_T rhs)
{
    IMCP_Q31_T result = (IMCP_Q31_T)((uint32_t)lhs + (uint32_t)rhs);
    IMCP_Q31_T sat_max = ~(lhs | rhs) & result;
    IMCP_Q31_T sat_min = (lhs & rhs) & ~result;

    result = (sat_min < 0) ? (IMCP_Q31_T)INT32_MIN : result;
    result = (sat_max < 0) ? (IMCP_Q31_T)INT32_MAX : result;

    return result;
}

/**
 * @function   IMCP_IQMath_SubQ31
 *
 * @brief      两个 Q1.31 定点数相减，不进行饱和处理
 *
 * @param[in]  lhs    被减数，Q1.31 格式
 * @param[in]  rhs    减数，Q1.31 格式
 *
 * @return     Q1.31 减法结果
 *
 * @warning    调用方必须保证结果在 Q1.31 范围内。
 */
static inline IMCP_Q31_T IMCP_IQMath_SubQ31(IMCP_Q31_T lhs, IMCP_Q31_T rhs)
{
    return (IMCP_Q31_T)(lhs - rhs);
}

/**
 * @function   IMCP_IQMath_SubSatQ31
 *
 * @brief      两个 Q1.31 定点数相减，并对结果执行饱和处理
 *
 * @param[in]  lhs    被减数，Q1.31 格式
 * @param[in]  rhs    减数，Q1.31 格式
 *
 * @return     饱和到 [INT32_MIN, INT32_MAX] 的 Q1.31 减法结果
 */
static inline IMCP_Q31_T IMCP_IQMath_SubSatQ31(IMCP_Q31_T lhs, IMCP_Q31_T rhs)
{
    IMCP_Q31_T result = (IMCP_Q31_T)((uint32_t)lhs - (uint32_t)rhs);
    IMCP_Q31_T sat_max = (~lhs & rhs) & result;
    IMCP_Q31_T sat_min = (lhs & ~rhs) & ~result;

    result = (sat_min < 0) ? (IMCP_Q31_T)INT32_MIN : result;
    result = (sat_max < 0) ? (IMCP_Q31_T)INT32_MAX : result;

    return result;
}

/**
 * @function   IMCP_IQMath_MulQ31
 *
 * @brief      两个 Q1.31 定点数相乘，不进行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.31 格式
 * @param[in]  rhs    右操作数，Q1.31 格式
 *
 * @return     与 MLIB_Mul_Q31 一致的截断 Q1.31 乘法结果
 *
 * @warning    调用方必须保证乘积不超过 Q1.31 可表示范围。
 */
static inline IMCP_Q31_T IMCP_IQMath_MulQ31(IMCP_Q31_T lhs, IMCP_Q31_T rhs)
{
    return ((((IMCP_Q31_T)(lhs >> 16U) * (IMCP_Q31_T)(rhs >> 16U)) << 1U) +
            (((IMCP_Q31_T)(lhs >> 16U) * (IMCP_Q31_T)(rhs & 0xffff)) >> 15U) +
            (((IMCP_Q31_T)(lhs & 0xffff) * (IMCP_Q31_T)(rhs >> 16U)) >> 15U));
}

/**
 * @function   IMCP_IQMath_MulSatQ31
 *
 * @brief      两个 Q1.31 定点数相乘，并对结果执行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.31 格式
 * @param[in]  rhs    右操作数，Q1.31 格式
 *
 * @return     与 MLIB_MulSat_Q31 一致的 Q1.31 饱和乘法结果
 */
static inline IMCP_Q31_T IMCP_IQMath_MulSatQ31(IMCP_Q31_T lhs, IMCP_Q31_T rhs)
{
    IMCP_Q31_T result = IMCP_IQMath_MulQ31(lhs, rhs);

    return (result == (IMCP_Q31_T)INT32_MIN) ?
           (IMCP_Q31_T)INT32_MAX : result;
}

/**
 * @function   IMCP_IQMath_MulQ31Q15
 *
 * @brief      Q1.31 与 Q1.15 定点数相乘，不进行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.31 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     与 MLIB_Mul_Q31ls 一致的截断 Q1.31 乘法结果
 *
 * @warning    调用方必须保证乘积不超过 Q1.31 可表示范围。
 */
static inline IMCP_Q31_T IMCP_IQMath_MulQ31Q15(IMCP_Q31_T lhs, IMCP_Q15_T rhs)
{
    return (IMCP_Q31_T)(((((int32_t)lhs & 0xffff) * (int32_t)rhs) >> 15U) +
                        ((((int32_t)lhs >> 16U) * (int32_t)rhs) << 1U));
}

/**
 * @function   IMCP_IQMath_MulSatQ31Q15
 *
 * @brief      Q1.31 与 Q1.15 定点数相乘，并对结果执行饱和处理
 *
 * @param[in]  lhs    左操作数，Q1.31 格式
 * @param[in]  rhs    右操作数，Q1.15 格式
 *
 * @return     Q1.31 饱和乘法结果
 */
static inline IMCP_Q31_T IMCP_IQMath_MulSatQ31Q15(IMCP_Q31_T lhs, IMCP_Q15_T rhs)
{
    IMCP_Q31_T result = IMCP_IQMath_MulQ31Q15(lhs, rhs);

    return (result == (IMCP_Q31_T)INT32_MIN) ?
           (IMCP_Q31_T)INT32_MAX : result;
}

/**
 * @function   IMCP_IQMath_ShLQ31
 *
 * @brief      对 Q1.31 定点值执行普通左移
 *
 * @param[in]  value  Q1.31 输入值
 * @param[in]  shift  左移位数；大于等于 32 时结果为零
 *
 * @return     未饱和的 Q1.31 左移结果
 *
 * @warning    调用方必须保证移位结果在 Q1.31 范围内。
 */
static inline IMCP_Q31_T IMCP_IQMath_ShLQ31(IMCP_Q31_T value, uint16_t shift)
{
    if (shift >= 32U) {
        return (IMCP_Q31_T)0;
    }

    return (IMCP_Q31_T)(value << shift);
}

/**
 * @function   IMCP_IQMath_ShLSatQ31
 *
 * @brief      对 Q1.31 定点值执行饱和左移
 *
 * @param[in]  value  Q1.31 输入值
 * @param[in]  shift  左移位数；大于等于 32 时非零输入按符号饱和
 *
 * @return     Q1.31 饱和左移结果
 */
static inline IMCP_Q31_T IMCP_IQMath_ShLSatQ31(IMCP_Q31_T value, uint16_t shift)
{
    IMCP_Q31_T result;
    IMCP_Q31_T max_input;
    IMCP_Q31_T min_input;

    if (shift >= 32U) {
        return (value == 0) ? (IMCP_Q31_T)0 :
               ((value < 0) ? (IMCP_Q31_T)INT32_MIN : (IMCP_Q31_T)INT32_MAX);
    }

    result = (IMCP_Q31_T)(value << shift);
    max_input = (IMCP_Q31_T)((IMCP_Q31_T)INT32_MAX >> shift);
    min_input = (IMCP_Q31_T)((IMCP_Q31_T)INT32_MIN >> shift);

    result = (value > max_input) ? (IMCP_Q31_T)INT32_MAX : result;
    result = (value <= min_input) ? (IMCP_Q31_T)INT32_MIN : result;

    return result;
}

/**
 * @function   IMCP_IQMath_ShRQ31
 *
 * @brief      对 Q1.31 定点值执行算术右移
 *
 * @param[in]  value  Q1.31 输入值
 * @param[in]  shift  右移位数；大于等于 32 时结果为符号扩展值
 *
 * @return     Q1.31 算术右移结果
 */
static inline IMCP_Q31_T IMCP_IQMath_ShRQ31(IMCP_Q31_T value, uint16_t shift)
{
    if (shift >= 32U) {
        return (value < 0) ? (IMCP_Q31_T) - 1 : (IMCP_Q31_T)0;
    }

    return (IMCP_Q31_T)(value >> shift);
}

/**
 * @function   IMCP_IQMath_ShLBiQ31
 *
 * @brief      对 Q1.31 定点值执行 MLIB 兼容的双向移位
 *
 * @param[in]  value  Q1.31 输入值
 * @param[in]  shift  有符号移位量；正值饱和左移，负值算术右移
 *
 * @return     移位后的 Q1.31 值
 */
static inline IMCP_Q31_T IMCP_IQMath_ShLBiQ31(IMCP_Q31_T value,
        int16_t shift)
{
    return (shift < 0) ?
           IMCP_IQMath_ShRQ31(value, (uint16_t)(-(int32_t)shift)) :
           IMCP_IQMath_ShLSatQ31(value, (uint16_t)shift);
}

/**
 * @function   IMCP_IQMath_ShRBiQ31
 *
 * @brief      对 Q1.31 定点值执行 MLIB 兼容的反向双向移位
 *
 * @param[in]  value  Q1.31 输入值
 * @param[in]  shift  有符号移位量；正值算术右移，负值饱和左移
 *
 * @return     移位后的 Q1.31 值
 */
static inline IMCP_Q31_T IMCP_IQMath_ShRBiQ31(IMCP_Q31_T value,
        int16_t shift)
{
    return (shift < 0) ?
           IMCP_IQMath_ShLSatQ31(value, (uint16_t)(-(int32_t)shift)) :
           IMCP_IQMath_ShRQ31(value, (uint16_t)shift);
}

/** @} */ /* IMCP_IQMath_exported_funcs_group3 */
/** @} */ /* IMCP_IQMath_exported_funcs */
/** @} */ /* IMCP_IQMath */
/** @} */ /* IMCP_Layer */

#endif /* IMCP_IQMATH_H */
