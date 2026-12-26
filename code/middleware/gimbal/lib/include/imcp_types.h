/**
 * @file       imcp_types.h
 * @author     Motor Team
 * @brief      提供 IMCP 基础数据类型定义
 *
 * @copyright 版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright Copyright (c) 2026 Ingenic Semiconductor Co.,Ltd
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 */

#ifndef IMCP_TYPES_H
#define IMCP_TYPES_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @addtogroup IMCP_Layer
 * @{
 */

/**
 * @addtogroup IMCP_Types
 * @{
 * @brief      IMCP 基础数据类型
 */

/**
 * @defgroup IMCP_Types_exported_types IMCP_Types 导出类型
 * @{
 */

/**
 * @defgroup IMCP_Types_exported_types_group1 IMCP 定点基础类型
 * @{
 * @brief      IQMath 使用的 Q15 和 Q31 定点类型
 */

/**
 * @brief      有符号 Q1.15 定点数类型
 *
 * @details    使用 16 位有符号整数存储，数值范围为
 *             [-1.0, 1.0 - 2^-15]。
 */
typedef int16_t IMCP_Q15_T;

/**
 * @brief      有符号 Q1.31 定点数类型
 *
 * @details    使用 32 位有符号整数存储，数值范围为
 *             [-1.0, 1.0 - 2^-31]。
 */
typedef int32_t IMCP_Q31_T;

/** @} */ /* IMCP_Types_exported_types_group1 */

/**
 * @defgroup IMCP_Types_exported_types_group2 IMCP 兼容基础类型
 * @{
 * @brief      现有算法接口使用的基础类型别名
 */

/** @brief      兼容旧接口的 Q1.7 定点数类型 */
typedef int8_t Q7_t;

/** @brief      兼容旧接口的 Q1.63 定点数类型 */
typedef int64_t Q63_t;

/**
 * @brief      兼容旧接口的 Q1.15 定点数类型
 *
 * @note       新接口优先使用 IMCP_Q15_T。
 */
typedef IMCP_Q15_T Q15_t;

/**
 * @brief      兼容旧接口的 Q1.31 定点数类型
 *
 * @note       新接口优先使用 IMCP_Q31_T。
 */
typedef IMCP_Q31_T Q31_t;

/** @brief      兼容旧接口的单精度浮点类型 */
typedef float float32_t;

/** @brief      兼容旧接口的双精度浮点类型 */
typedef double float64_t;

/** @brief      IMCP 旧接口使用的布尔基础类型 */
typedef unsigned char bool_t;

/** @} */ /* IMCP_Types_exported_types_group2 */

/**
 * @defgroup IMCP_Types_exported_macros IMCP 兼容基础宏
 * @{
 * @brief      现有模块共享的平台和空指针定义
 */

#ifdef __cplusplus
    #define __I volatile
#else
    #define __I volatile const
#endif
#define __O volatile
#define __IO volatile

#ifndef FALSE
    #define FALSE ((bool_t)0)
#endif

#ifndef TRUE
    #define TRUE ((bool_t)1)
#endif

#ifndef MC_NULL
    #define MC_NULL ((void *)0x0)
#endif

#ifndef MAX
    #define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif

#ifndef MIN
    #define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif

#ifndef CLAMP
    #define CLAMP(x, min, max) ((x) < (min) ? (min) : ((x) > (max) ? (max) : (x)))
#endif

#ifndef ABS
    #define ABS(x) (((x) >= 0) ? (x) : (-(x)))
#endif

#if !defined(Q7)
    #define Q7(x) ((Q7_t)((x) < 0.9921875 ? ((x) >= -1 ? (x) * 0x80 : 0x80) : 0x7F))
#endif

#if !defined(Q10)
    #define Q10(x) ((Q15_t)((x) < 31.9990234375 ? ((x) >= -32 ? (x) * 0x400 : 0x400) : 0x3FF))
#endif

#if !defined(Q14)
    #define Q14(x) ((Q15_t)((x) < 1.99996948242 ? ((x) >= -2 ? (x) * 0x4000 : 0x4000) : 0x3FFF))
#endif

#if !defined(Q15)
    #define Q15(x) ((Q15_t)((x) < 0.999969482421875 ? ((x) >= -1 ? (x) * 0x8000 : 0x8000) : 0x7FFF))
#endif

#if !defined(Q31)
    #define Q31(x) ((Q31_t)((x) < 1 ? ((x) >= -1 ? (x) * 0x80000000 : 0x80000000) : 0x7FFFFFFF))
#endif

#if !defined(Q63)
    #define Q63(x) ((Q63_t)((x) < 1 ? ((x) >= -1 ? (x) * 0x8000000000000000 : 0x8000000000000000) : 0x7FFFFFFFFFFFFFFF))
#endif

#if !defined(Q8_7)
    #define Q8_7(x) ((int16_t)((x) < 255.9921875 ? ((x) >= -256 ? (x) * 0x80 : 0x8000) : 0x7FFF))
#endif

#if !defined(Q16_15)
    #define Q16_15(x) ((int32_t)((x) < 65535.999969482421875 ? ((x) >= -65536 ? (x) * 0x8000 : 0x80000000) : 0x7FFFFFFF))
#endif

/** @} */ /* IMCP_Types_exported_macros */
/** @} */ /* IMCP_Types_exported_types */
/** @} */ /* IMCP_Types */
/** @} */ /* IMCP_Layer */

#endif /* IMCP_TYPES_H */
