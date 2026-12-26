/**
 * @file imcp_math.h
 * @author IV 泛视频产品线团队
 * @brief 包含了imcp math 运算相关
 *
 * @copyright 版权所有 (北京君正集成电路股份有限公司) {2025}
 * @copyright Copyright© 2025 Ingenic Semiconductor Co.,Ltd
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#ifndef __IMCP_MATH_H
#define __IMCP_MATH_H

/**
* @addtogroup IMCP_Layer
* @{
*/

/**
 * @addtogroup IMCP_Math IMCP_Math 运算
 * @{
 * @brief IMCP 数学运算模块
 */

/* 1. 头文件 (Includes)----------------------------------------------- */
#include "imcp_types.h"
#include "imcp_iqmath.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 2. 导出的类型 (Exported Types)--------------------------------------- */

/**
 * @defgroup IMCP_Math_exported_types  IMCP_Math 导出类型 (Exported Types)
 * @{
 */

/** @defgroup IMCP_Math_exported_types_group1 IMCP_Math 数据类型定义
 * @{
 */

/** @brief 电角度正余弦 Q15 数据 */
typedef struct {
    Q15_t s16Cos;
    Q15_t s16Sin;
} IMCP_sAngle_T;

/**
 * @brief 三相静止坐标系 Q15 数据
 */
typedef struct {
    Q15_t s16A;
    Q15_t s16B;
    Q15_t s16C;
} IMCP_ABC_Q15_T;

/**
 * @brief 两相静止坐标系 Q15 数据
 */
typedef struct {
    Q15_t s16Alpha;
    Q15_t s16Beta;
} IMCP_ALBE_Q15_T;

/**
 * @brief 两相旋转坐标系 Q15 数据
 */
typedef struct {
    Q15_t s16D;
    Q15_t s16Q;
} IMCP_DQ_Q15_T;

/**
 * @brief 两相旋转坐标系 Q31 数据
 */
typedef struct {
    Q31_t s32D;
    Q31_t s32Q;
} IMCP_DQ_Q31_T;

/**
 * @brief 两相静止坐标系 Q31 数据
 */
typedef struct {
    Q31_t s32Alpha;
    Q31_t s32Beta;
} IMCP_ALBE_Q31_T;

/** @brief Clark/Park 运算使用的 Q15 常量 */
#define IMCP_1_SQRT3_s16    (Q15_t)18919
#define IMCP_SQRT3_2_s16    (Q15_t)28378
#define IMCP_SQRT3_s16      (Q15_t)56756

/**
  * @brief  IMCP 滤波参数设置
  */
typedef struct {
    int32_t  s32Acc;                                            /*!<Filter accumulator. */
    uint16_t u16Sh;                                             /*!< Number of samples for averaging, filter sample window [0,15].*/
} IMCP_FILTER_MA_T;


/**
  * @brief  IMCP 低通滤波参数设置
  */
typedef struct {
    int16_t s16Alpha;                                           /*!< LPF alpha [0, 100] */
    int16_t s16PrevOutput;                                      /*!< Prev Output*/
} IMCP_LowPassFilter_T;

/**
 * @}
 */

/**
 * @}
 */


/**
 * @defgroup IMCP_Math_exported_funcs  IMCP_Math 导出函数申明 (Exported Funcs)
 * @{
 */

/** @defgroup IMCP_Math_exported_funcs_group2 IMCP_Math 滤波接口
 * @{
 * @brief IMCP 基础定点兼容接口和滤波运算接口
 */

/**
 * @function   IMCP_Mul_Q15
 *
 * @brief      兼容旧接口，执行 Q15 乘法
 *
 * @param[in]  s16Mult1  左操作数
 * @param[in]  s16Mult2  右操作数
 *
 * @return     Q15 乘法结果
 */
static inline Q15_t IMCP_Mul_Q15(register Q15_t s16Mult1, register Q15_t s16Mult2)
{
    return IMCP_IQMath_MulQ15(s16Mult1, s16Mult2);
}

/**
 * @function   IMCP_Mul_Q31ss
 *
 * @brief      兼容旧接口，执行 Q15 乘 Q15 并输出 Q31
 *
 * @param[in]  s16Mult1  左操作数
 * @param[in]  s16Mult2  右操作数
 *
 * @return     Q31 乘法结果
 */
static inline Q31_t IMCP_Mul_Q31ss(register Q15_t s16Mult1, register Q15_t s16Mult2)
{
    return IMCP_IQMath_MulQ15ToQ31(s16Mult1, s16Mult2);
}

/**
 * @function   IMCP_ABS_Q15
 *
 * @brief      兼容旧接口，执行饱和 Q15 绝对值
 *
 * @param[in]  s16Val  Q15 输入值
 *
 * @return     Q15 饱和绝对值
 */
static inline Q15_t IMCP_ABS_Q15(register Q15_t s16Val)
{
    return IMCP_IQMath_AbsSatQ15(s16Val);
}

/**
 * @function   IMCP_ABS_Q31
 *
 * @brief      兼容旧接口，执行饱和 Q31 绝对值
 *
 * @param[in]  s32Val  Q31 输入值
 *
 * @return     Q31 饱和绝对值
 */
static inline Q31_t IMCP_ABS_Q31(register Q31_t s32Val)
{
    return IMCP_IQMath_AbsSatQ31(s32Val);
}

/**
 * @function   IMCP_Sat_Q15
 *
 * @brief      兼容旧接口，将 Q15 标度中间值饱和收窄
 *
 * @param[in]  s32Accum  Q15 标度中间值
 *
 * @return     Q15 饱和结果
 */
static inline Q15_t IMCP_Sat_Q15(register int32_t s32Accum)
{
    return IMCP_IQMath_SatQ15(s32Accum);
}

/**
 * @function   IMCP_Conv_Q31s
 *
 * @brief      兼容旧接口，将 Q15 转换为 Q31
 *
 * @param[in]  s16Val  Q15 输入值
 *
 * @return     数值等价的 Q31 结果
 */
static inline Q31_t IMCP_Conv_Q31s(register Q15_t s16Val)
{
    return IMCP_IQMath_Q15ToQ31(s16Val);
}

/**
 * @function   IMCP_Conv_Q15l
 *
 * @brief      兼容旧接口，将 Q31 截断转换为 Q15
 *
 * @param[in]  s32Val  Q31 输入值
 *
 * @return     截断后的 Q15 结果
 */
static inline Q15_t IMCP_Conv_Q15l(register Q31_t s32Val)
{
    return IMCP_IQMath_Q31ToQ15(s32Val);
}

/**
 * @function   IMCP_Add_Q15
 *
 * @brief      兼容旧接口，执行普通 Q15 加法
 *
 * @param[in]  s16Add1  左操作数
 * @param[in]  s16Add2  右操作数
 *
 * @return     Q15 加法结果
 */
static inline Q15_t IMCP_Add_Q15(register Q15_t s16Add1, register Q15_t s16Add2)
{
    return IMCP_IQMath_AddQ15(s16Add1, s16Add2);
}

/**
 * @function   IMCP_AddSat_Q31
 *
 * @brief      兼容旧接口，执行饱和 Q31 加法
 *
 * @param[in]  s32Add1  左操作数
 * @param[in]  s32Add2  右操作数
 *
 * @return     Q31 饱和加法结果
 */
static inline Q31_t IMCP_AddSat_Q31(register Q31_t s32Add1, register Q31_t s32Add2)
{
    return IMCP_IQMath_AddSatQ31(s32Add1, s32Add2);
}

/**
 * @function   IMCP_ShL_Q15
 *
 * @brief      兼容旧接口，执行普通 Q15 左移
 *
 * @param[in]  s16Val  Q15 输入值
 * @param[in]  u16Sh   左移位数
 *
 * @return     Q15 左移结果
 */
static inline Q15_t IMCP_ShL_Q15(register Q15_t s16Val, register uint16_t u16Sh)
{
    return IMCP_IQMath_ShLQ15(s16Val, u16Sh);
}

/**
 * @function   IMCP_ShR_Q15
 *
 * @brief      兼容旧接口，执行普通 Q15 右移
 *
 * @param[in]  s16Val  Q15 输入值
 * @param[in]  u16Sh   右移位数
 *
 * @return     Q15 右移结果
 */
static inline Q15_t IMCP_ShR_Q15(register Q15_t s16Val, register uint16_t u16Sh)
{
    return IMCP_IQMath_ShRQ15(s16Val, u16Sh);
}

/**
 * @function   IMCP_ShL_Q31
 *
 * @brief      兼容旧接口，执行普通 Q31 左移
 *
 * @param[in]  s32Val  Q31 输入值
 * @param[in]  u16Sh   左移位数
 *
 * @return     Q31 左移结果
 */
static inline Q31_t IMCP_ShL_Q31(register Q31_t s32Val, register uint16_t u16Sh)
{
    return IMCP_IQMath_ShLQ31(s32Val, u16Sh);
}

/**
 * @function   IMCP_ShR_Q31
 *
 * @brief      兼容旧接口，执行普通 Q31 右移
 *
 * @param[in]  s32Val  Q31 输入值
 * @param[in]  u16Sh   右移位数
 *
 * @return     Q31 右移结果
 */
static inline Q31_t IMCP_ShR_Q31(register Q31_t s32Val, register uint16_t u16Sh)
{
    return IMCP_IQMath_ShRQ31(s32Val, u16Sh);
}

/**
 * @function   IMCP_SubSat_Q15
 *
 * @brief      兼容旧接口，执行饱和 Q15 减法
 *
 * @param[in]  s16Min  被减数
 * @param[in]  s16Sub  减数
 *
 * @return     Q15 饱和减法结果
 */
static inline Q15_t IMCP_SubSat_Q15(register Q15_t s16Min, register Q15_t s16Sub)
{
    return IMCP_IQMath_SubSatQ15(s16Min, s16Sub);
}

/**
 * @function   IMCP_SubSat_Q31
 *
 * @brief      兼容旧接口，执行饱和 Q31 减法
 *
 * @param[in]  s32Min  被减数
 * @param[in]  s32Sub  减数
 *
 * @return     Q31 饱和减法结果
 */
static inline Q31_t IMCP_SubSat_Q31(register Q31_t s32Min, register Q31_t s32Sub)
{
    return IMCP_IQMath_SubSatQ31(s32Min, s32Sub);
}

/***************************************************************************//*!
*
* @brief  The function calculates recursive form of moving average filter
* @param  ptr   GDFLIB_FILTER_MA_T_A32 * psParam
*               - Pointer to filter structure
*               structure:
*               - a32Acc - accumulator of the filter
*               - u16Sh - 2 ^ u16Sh is the number of values
*
* @param s16InX
*
* @remarks
*
* Filter Equation:
*
* sum(k)   = sum(k-1) + input
* out(k)   = sum(k)/N
* sum(k-1) = sum(k) - out(k)
*
****************************************************************************/
static inline Q15_t IMCP_FilterMA_Q15(Q15_t s16InX, IMCP_FILTER_MA_T *psParam)
{
    register int32_t s32Temp;
    register int32_t s32Acc;

    /* Input scaled such as to avoid saturation of the algorithm */
    s32Acc  = IMCP_IQMath_AddSatQ31(psParam->s32Acc, (Q31_t)s16InX);
    s32Temp = IMCP_IQMath_ShRQ31(s32Acc, psParam->u16Sh);
    s32Acc  = IMCP_IQMath_SubSatQ31(s32Acc, s32Temp);

    /* Store new accumulator state */
    psParam->s32Acc = s32Acc;

    return IMCP_IQMath_SatQ15(s32Temp);
}

static inline Q15_t IMCP_LowPassFilter_Q15(Q15_t s16Input, IMCP_LowPassFilter_T *psParam)
{
    register int32_t s32Term1;
    register int32_t s32Term2;
    register int16_t output;

    /* α·x[n] */
    s32Term1 = psParam->s16Alpha * s16Input;

    /*  (1-α)·y[n-1] */
    s32Term2 = psParam->s16PrevOutput * (100 - psParam->s16Alpha);

    /* α·x[n] + (1-α)·y[n-1] */
    s32Term2 += s32Term1;
    s32Term2 /= 100;

    output = CLAMP(s32Term2, INT16_MIN, INT16_MAX);

    psParam->s16PrevOutput = output;

    return output;

}


int32_t IMCP_Sqrt(int32_t wInput);


/**
 * @}
 */

/** @defgroup IMCP_Math_exported_funcs_group3 Clark/Park 变换
 * @{
 * @brief Clark,Park, 三角函数定点运算(Q15 格式)
 */
/**
  *
  * @function IMCP_Clark_Q15
  * @brief    Clark Caculation for s16
  * @remarks  Modifies the structure pointed by psOut pointer
  *           according to the following equations:
  *
  *           alpha = a
  *           beta  = b * 1 / sqrt(3)  - c * 1 / sqrt(3)
  * @param    Input[psIn]: stator values a and b int IMCP_ABC_Q15_T format
  *           Output[psOut]：stator values alpha and beta in IMCP_ALBE_Q15_T
  * @return   no
  *
  */
void IMCP_Clark_Q15(const IMCP_ABC_Q15_T *psIn, IMCP_ALBE_Q15_T *psOut);

/**
  * @function  IMCP_InvClark_Q15
  * @brief     Inv Calrk Caculation for S16.
  *
  *            a = alpha
  *            b = -0.5 * alpha + sgrt(3) / 2 * beta
  *            c = -0.5 * alpha - sgrt(3) / 2 * beta
  * @param     Input[psIn]: stator values alpha and beta in IMCP_ALBE_Q15_T
  *            Output[psOut]：stator values a and b int IMCP_ABC_Q15_T format
  * @return    no
  *
  */
void IMCP_InvClark_Q15(const IMCP_ALBE_Q15_T *psIn, IMCP_ABC_Q15_T *psOut);

/**
  *
  * @function    IMCP_Park_Q15
  * @brief       Park Caculation for s16
  *
  * @param       Input[psIn]:   stator values alpha and beta in IMCP_ALBE_Q15_T
  *              Input[theta]:  rotor Electrical Angle
  *              Output[psOut]: stator values a and b int IMCP_DQ_Q15_T format
  *
  * @remarks
  *
  *              d = alpha * cos(theta) + beta  * sin(theta)
  *              q = beta  * cos(theta) - alpha * sin(theta)
  * @return      no
  *
  */
void IMCP_Park_Q15(const IMCP_ALBE_Q15_T *psIn, Q15_t theta, IMCP_DQ_Q15_T *psOut);

/**
  * @function     IMCP_InvPark_Q15
  * @brief        Inv Park Caculation
  *
  * @param        Input[psIn]:   stator values d and q int IMCP_DQ_Q15_T format
  *               Input[theta]:  rotor Electrical Angle
  *               Output[psOut]: stator values alpha and beta int IMCP_ALBE_Q15_T format
  *
  * @return
  *               alpha = d * cos(theta) - q * sin(theta)
  *               beta  = d * sin(theta) + q * cos(theta)
  *
  */
void IMCP_InvPark_Q15(const IMCP_DQ_Q15_T *psIn, Q15_t theta, IMCP_ALBE_Q15_T *psOut);


IMCP_sAngle_T IQSin_Cos_Cale(int16_t theta);

/**
* @}
*/

/** @defgroup IMCP_Math_exported_funcs_group4 IMCP_Get_Version
 * @{
 * @brief IMCP_Get_Version
 */

/**
 * @function     IMCP_Get_Version
 * @brief        Get IMCP Version
 *
 * @param        char* array[16]
 *
 * @remarks
 *
 *******************************************************************************/
void IMCP_Get_Version(char *ver);
/**
 * @}
 */

/**
 * @}
 */



// /* 3. 导出常量定义 Exported Constants ----------------------------------- */
// /**
//  * @defgroup IMCP_Math_exported_constants  IMCP_Math 导出常量 (Exported Constants)
//  * @{
//  */



// /**
//  * @}
//  */



/* 4. 导出宏定义 Exported Macros --------------------------------------- */
/**
 * @defgroup IMCP_Math_exported_macros  IMCP_Math 导出宏 (Exported Macros)
 * @{
 */
/**
 * @defgroup IMCP_Math_exported_macros_group1  IMCP_Math 对数运算
 * @{
 * @brief log2 对数运算
 */

/**
  * @brief  Macro to compute logarithm of two
  */
#define LOG2(x) \
  (((x) == 65535 ) ? 16 : \
   (((x) == (2*2*2*2*2*2*2*2*2*2*2*2*2*2*2)) ? 15 : \
    (((x) == (2*2*2*2*2*2*2*2*2*2*2*2*2*2)) ? 14 : \
     (((x) == (2*2*2*2*2*2*2*2*2*2*2*2*2)) ? 13 : \
      (((x) == (2*2*2*2*2*2*2*2*2*2*2*2)) ? 12 : \
       (((x) == (2*2*2*2*2*2*2*2*2*2*2)) ? 11 : \
        (((x) == (2*2*2*2*2*2*2*2*2*2)) ? 10 : \
         (((x) == (2*2*2*2*2*2*2*2*2)) ? 9 : \
          (((x) == (2*2*2*2*2*2*2*2)) ? 8 : \
           (((x) == (2*2*2*2*2*2*2)) ? 7 : \
            (((x) == (2*2*2*2*2*2)) ? 6 : \
             (((x) == (2*2*2*2*2)) ? 5 : \
              (((x) == (2*2*2*2)) ? 4 : \
               (((x) == (2*2*2)) ? 3 : \
                (((x) == (2*2)) ? 2 : \
                 (((x) == 2) ? 1 : \
                  (((x) == 1) ? 0 : -1)))))))))))))))))

/**
 * @}
 */

/**
 * @}
 */

// /* 5. 导出函数申明 Exported Funcs --------------------------------------- */
// // /**
// //  * @defgroup IMCP_Math_exported_funcs  IMCP_Math 导出函数申明 (Exported Funcs)
// //  * @{
// //  */
// // /**
// //  * @}
// //  */

// /* 6. 导出变量申明 (Exported Variables) --------------------------------- */
// /**
//  * @defgroup IMCP_Math_exported_var  IMCP_Math 导出变量申明 (Exported Variables)
//  * @{
//  */
// /**
//  * @}
//  */

// /* 7. 私有类型定义 (Private Types) -------------------------------------- */
// /**
//  * @defgroup IMCP_Math_private_types  IMCP_Math 私有类型定义 (Private Types)
//  * @{
//  */
// /**
//  * @}
//  */

// /* 8. 私有常量定义Private Constants ------------------------------------- */
// /**
//  * @defgroup IMCP_Math_private_constants  IMCP_Math 私有常量定义 (Private Constants)
//  * @{
//  */
// /**
//  * @}
//  */

// /* 9. 私有宏定义 (Private Macros) -------------------------------------- */
// /**
//  * @defgroup IMCP_Math_private_macros  IMCP_Math 私有函数申明 (Private Funcs)
//  * @{
//  */
// /**
//  * @}
//  */

// /* 10. 私有函数申明 (Private Funcs) ------------------------------------- */
// /**
//  * @defgroup IMCP_Math_private_funcs  IMCP_Math 私有函数申明 (Private Funcs)
//  * @{
//  */
// /**
//  * @}
//  */

// /* 11. 私有变量申明 Private Variables ----------------------------------- */

// /**
//  * @defgroup IMCP_Math_private_var  IMCP_Math 私有变量申明 (Private Variables)
//  * @{
//  */
// /**
//  * @}
//  */

/**
  * @}
*/

/**
  * @}
*/

#ifdef __cplusplus
}
#endif

#endif
