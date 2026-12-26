/**
 * @file     imcp_pwmc_curr.h
 * @author   Motor Team
 * @brief    This file provides for PWM and Currtnt Feedback component for Motor SDK.
 */

#ifndef __IMCP_PWMC_CURR_H
#define __IMCP_PWMC_CURR_H
#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include "imcp_types.h"
#include "imcp_math.h"



#define SECTOR_1           0U
#define SECTOR_2           1U
#define SECTOR_3           2U
#define SECTOR_4           3U
#define SECTOR_5           4U
#define SECTOR_6           5U

#define SQRT3FACTOR        ((uint16_t)0xDDB4)           /* (32767) * 1.732051 */

/**
* @addtogroup IMCP_MCP_Layer
* @{
*/

/**
 * @addtogroup PWMC
 * @{
 * @brief PWM控制模块
 */

/**
* @defgroup IMCP_PWMC_exported_types  IMCP_PWMC 导出类型 (Exported Types)
* @{
*/

/** @defgroup IMCP_PWMC_exported_types_group1 IMCP_PWMC 结构体定义
 * @{
 * @brief PWMC 结构体定义
 */
/** @brief PWM & Current Sensing component handle type */
typedef struct PWMC_Handle IMCP_PWMC_HandleType;

/**
 * @brief SVPWM 三相输出中间数据
 */
typedef struct {
    int16_t    s16U_Alpha;
    int16_t    s16U_Beta;
    int16_t    t_1;
    int16_t    t_2;
    uint16_t   u16sector;
    int16_t    s16DutyA;
    int16_t    s16DutyB;
    int16_t    s16DutyC;
} IMCP_SvmType;

/**
 * @brief ADC 采样结果
 */
typedef struct {
    int16_t s16Ia;
    int16_t s16Ib;
    int16_t s16Ic;
    int16_t s16IBus;
    int16_t s16Ia_offset;
    int16_t s16Ib_offset;
    int16_t s16Ic_offset;
    int16_t s16Idc_offset;
    int16_t s16Vbus;
    int16_t s16VspCmd;
    int16_t s16BemfU;
    int16_t s16BemfV;
    int16_t s16BemfW;
    uint16_t u16sector_pre;
} IMCP_ADC_ResultType;

/**
 * @brief Pointer on callback functions used by PWMC components
 *
 * This type is needed because the actual functions to use can change at run-time.
 *
 * See the following items:
 * - PWMC_Handle::pFctSwitchOffPwm
 * - PWMC_Handle::pFctSwitchOnPwm
 * - PWMC_Handle::pFctCurrReadingCalib
 *
 */
typedef void (*PWMC_Generic_Cb_t)();

/**
  * @brief Pointer on the function provided by the PMWC component instance to get the phase current.
  *
  * This type is needed because the actual function to use can change at run-time
  * (See PWMC_Handle::pFctGetPhaseCurrents).
  *
  */
typedef void (*PWMC_GetADCResult_Cb_t)(IMCP_ADC_ResultType *ADC);

/**
  * @brief Pointer on the function provided by the PMWC component instance to set low sides ON.
  *
  * This type is needed because the actual function to use can change at run-time
  * (See PWMC_Handle::pFctTurnOnLowSides).
  *
  */
typedef void (*PWMC_TurnOnLowSides_Cb_t)(uint32_t ticks);


/**
  * @brief Pointer on the functions provided by the PMWC component instance to set the ADC sampling
  *        point for each sectors.
  *
  * This type is needed because the actual function to use can change at run-time. See:
  * - PWMC_Handle::pFctSetADCSampPointSect1
  * - PWMC_Handle::pFctSetADCSampPointSect2
  * - PWMC_Handle::pFctSetADCSampPointSect3
  * - PWMC_Handle::pFctSetADCSampPointSect4
  * - PWMC_Handle::pFctSetADCSampPointSect5
  * - PWMC_Handle::pFctSetADCSampPointSect6
  *
  */

typedef uint16_t (*PWMC_SetSampPointSectX_Cb_t)(uint16_t u16CntPhA, uint16_t u16CntPhB, uint16_t u16CntPhC);


/**
 * @brief This structure is used to handle the data of an instance to limit dq voltage
 */
typedef struct {
    uint16_t u16MaxModule;                                                  /* 最大占空比 */
    uint16_t u16MaxVd;                                                      /* vd 最大值 */
} IMCP_CircleLimitationType;


/**
 * @brief struct of single shunt sample componet
 */
typedef struct {
    int16_t                 s16MinWidth;
    Q15_t                   s16Shift_t1;
    Q15_t                   s16Shift_t2;
    Q15_t                   CCR1;
    Q15_t                   CCR2;
    Q15_t                   CCR3;
    Q15_t                   CCR1FALL;
    Q15_t                   CCR2FALL;
    Q15_t                   CCR3FALL;
    Q15_t                   s16ADC_Trig_Point[2];
    int16_t                 s16Trig_Delay;
    Q15_t                   s16DutyATmp;
    Q15_t                   s16DutyBTmp;
    Q15_t                   s16DutyCTmp;
    int16_t                 s16t1Tmp;
    int16_t                 s16t2Tmp;
    uint16_t                u16sector;
} IMCP_SingleSamplePwm_Type;

/**
 * @brief This structure is used to handle the data of an instance of the PWM & Current Feedback component
 *
 */
struct PWMC_Handle {
    /** @{ */
    PWMC_GetADCResult_Cb_t
    pFctGetADCResults;                                  /**< Pointer on the function the component instance uses to retrieve phase currents. */
    PWMC_Generic_Cb_t
    pFctSwitchOffPwm;                                    /**< Pointer on the function the component instance uses to switch PWM off. */
    PWMC_Generic_Cb_t
    pFctSwitchOnPwm;                                     /**< Pointer on the function the component instance uses to switch PWM on. */
    PWMC_Generic_Cb_t
    pFctCurrReadingCalib;                                /**< Pointer on the fct the component instance uses to calibrate the current reading ADC(s). */
    PWMC_TurnOnLowSides_Cb_t
    pFctTurnOnLowSides;                                  /**< Pointer on the function the component instance uses to turn low sides on. */
    PWMC_SetSampPointSectX_Cb_t
    pFctSetADCSampPointSectX;                            /**< Pointer on the function the component instance uses to set the ADC sampling point. */
    /** @} */

    IMCP_ADC_ResultType *ADC_Result;
    IMCP_CircleLimitationType *CircleLimitation;

    int32_t   LPFIqBuf;                                  /**< Low Pass Filter buffer used for averaged @f$ I_q @f$ value computation. */
    int32_t   LPFIdBuf;                                  /**< Low Pass Filter Buffer used for averaged @f$ I_d @f$ value computation. */
    uint16_t  hT_Sqrt3;                                  /**< Constant used by PWM algorithm (@f$\sqrt{3}@f$). */
    uint16_t  CntPhA;                                    /**< PWM Duty cycle for phase A. */
    uint16_t  CntPhB;                                    /**< PWM Duty cycle for phase B. */
    uint16_t  CntPhC;                                    /**< PWM Duty cycle for phase C. */

    uint16_t  OffCalibrWaitTimeCounter;                  /**< Counter to wait fixed time before motor
                                                            current measurement offset calibration. */
    uint16_t PWMperiod;                                  /**< PWM period expressed in timer clock cycles unit:
                                                         *  @f$hPWMPeriod = TimerFreq_{CLK} / F_{PWM}@f$    */
    uint8_t   Motor;                                     /**< Motor reference number. */
    //uint8_t   AlignFlag;                                 /**< Phase current 0 is reliable, 1 is not. */
    uint8_t   Sector;                                    /**< Space vector sector number. */
    bool      DPWM_Mode;                                 /**< Discontinuous PWM mode activation. */
    bool      offsetCalibStatus;

    bool SingleShuntTopology;                            /*!< This flag is set when Single Shunt topology is used */
    IMCP_SingleSamplePwm_Type sSingleShunt;
};

/**
  * @brief  Current reading calibration definition.
  */
typedef enum {
    IMCP_CRC_START, /**< Initializes the current reading calibration. */
    IMCP_CRC_EXEC   /**< Executes the current reading calibration. */
} IMCP_CRCAction_t;
/**
  * @}
  */

/**
  * @}
  */

/* 5. 导出函数申明 Exported Funcs --------------------------------------- */
/**
 * @defgroup IMCP_PWMC_exported_funcs  IMCP_PWMC 导出函数申明 (Exported Funcs)
 * @{
 *
 */
/**
 * @defgroup IMCP_PWMC_exported_funcs_group1  IMCP_PWMC 函数申明
 * @{
 * @brief PWMC 接口说明
 */
/**
 * @function IMCP_PWMC_Clear
 * @brief  Used to clear variables in CPWMC.
 *
 * @param pHandle: Handler of the current instance of the PWM component.
 */
void IMCP_PWMC_Clear(IMCP_PWMC_HandleType *pHandle);

uint16_t IMCP_PWMC_UpdateSVM(IMCP_PWMC_HandleType *pHandle, IMCP_ALBE_Q15_T s16Valfa_beta);

void IMCP_PWMC_SwitchOffPWM(IMCP_PWMC_HandleType *pHandle);

void IMCP_PWMC_SwitchOnPWM(IMCP_PWMC_HandleType *pHandle);
void IMCP_PWMC_TurnOnLowSides(IMCP_PWMC_HandleType *pHandle, uint32_t ticks);

/**
 * @brief  单电阻采样PWM移相算法 - 初始化函数
 * @param  max_pwm: 最大PWM占空比限制（防止移相后超过PWM周期）
 * @param  min_t1:  最小采样窗口时间（确保ADC有足够采样时间）
 * @param  delay:   ADC触发延迟时间（避开MOS管开关噪声）
 * @retval 无
 *
 * @note
 * - 该函数用于配置单电阻采样模式下的关键参数
 * - max_pwm 通常设置为PWM周期的95%左右，预留移相空间
 * - min_t1 需满足ADC采样保持时间 + MOS管导通稳定时间
 * - delay 用于避开MOS管开关瞬态噪声，通常在死区时间之后
 */
void IMCP_PWMC_Singleshunt_Init(uint16_t max_pwm, uint16_t min_t1, uint16_t delay);

/**
 * @brief  单电阻采样PWM移相算法 - 核心计算函数
 * @param  ptr: 指向 IMCP_SingleSamplePwm_Type 结构体的指针，包含输入占空比和扇区信息
 * @retval 无（结果直接写入ptr结构体的CCR寄存器值和ADC触发点）
 *
 * @brief  算法说明：
 * 在单电阻采样FOC中，需要通过母线单电阻采样来重构三相电流。由于三相PWM占空比可能
 * 非常接近，导致电流采样窗口不足。本函数通过PWM移相（Shift）技术，在不改变平均电压
 * 的前提下，扩大电流采样窗口。
 *
 * @brief  移相原理：
 * 1. 根据当前扇区（u16sector）确定三相PWM的高低关系
 * 2. 检查相邻两相占空比差值是否小于 min_t1（最小采样窗口）
 * 3. 如窗口不足，计算移相量 s16Shift_t1 和 s16Shift_t2：
 *    - 对最大占空比相：向上移相（增加高电平时间）
 *    - 对最小占空比相：向下移相（减少高电平时间）
 *    - 移相后平均电压不变，因为上升沿和下降沿对称移动
 * 4. 确保移相后的占空比不超过 max_pwm 限制，且不低于最小值（50）
 * 5. 计算ADC触发点：在PWM高电平稳定后、下降沿之前触发采样
 *
 * @brief  扇区定义（SVPWM-PWM1）：
 * - SECTOR_1: A相最大，C相最小 (A>B>C)
 * - SECTOR_2: B相最大，C相最小 (B>A>C)
 * - SECTOR_3: B相最大，A相最小 (B>C>A)
 * - SECTOR_4: C相最大，A相最小 (C>B>A)
 * - SECTOR_5: C相最大，B相最小 (C>A>B)
 * - SECTOR_6: A相最大，B相最小 (A>C>B)
 *
 * @brief  输出参数（写入ptr结构体）：
 * - CCR1/CCR2/CCR3: 三相PWM上升沿比较值（移相后）
 * - CCR1FALL/CCR2FALL/CCR3FALL: 三相PWM下降沿比较值（移相后）
 * - s16ADC_Trig_Point[0]/[1]: 两个ADC采样触发点（对应两次母线电流采样）
 * - s16Shift_t1/s16Shift_t2: 移相量（调试用）
 *
 * @note   使用条件：
 * - 必须在SVPWM计算后调用，确保 s16DutyATmp/BTmp/CTmp 和 u16sector 已更新
 * - 本函数在每个PWM周期调用一次，实时更新移相参数
 * - 移相会略微增加电流纹波，但使单电阻采样成为可能
 */
void IMCP_PWMC_Singleshunt(IMCP_SingleSamplePwm_Type *ptr);
/**
  * @brief  Returns the saturated @f$v_q, v_d@f$ component values
  * @param  pHandle Handler of the CircleLimitation component
  * @param  Vqd @f$v_q, v_d@f$ values
  * @retval Saturated @f$v_q, v_d@f$ values
  *
  * This function implements the CircleLimitation feature described CircleLimitation component.
  *
  *  @f$v_d = \min(v_d^*, v_d MAX) @f$
  *
  *  @f$v_q = \sqrt(MaxModule^2-v_d^2\ ) @f$

  *
  */
IMCP_DQ_Q15_T IMCP_Circle_Limitation(const IMCP_CircleLimitationType *pHandle, IMCP_DQ_Q15_T Vqd);

/**
  * @brief  Calibrates ADC current conversions by reading the offset voltage
  *         present on ADC pins when no motor current is flowing in.
  *
  * This function should be called before each motor start-up.
  *
  * @param  pHandle: Handler of the current instance of the PWM component.
  * @param  action: Can be #IMCP_CRC_START to initialize the offset calibration or
  *         #IMCP_CRC_EXEC to execute the offset calibration.
  * @retval true if the current calibration has been completed, **false** if it is
  *         still ongoing.
  */
bool IMCP_PWMC_CurrentReadingCalibr(IMCP_PWMC_HandleType *pHandle, IMCP_CRCAction_t action);


static inline void IMCP_PWMC_GetADCResults(IMCP_PWMC_HandleType *pHandle)
{
#ifdef NULL_PTR_CHECK_PWR_CUR_FDB
    if (MC_NULL == pHandle) {
        /* Nothing to do */
    } else {
#endif
        pHandle->pFctGetADCResults(pHandle->ADC_Result);
#ifdef NULL_PTR_CHECK_PWR_CUR_FDB
    }
#endif
}
/**
  * @}
  */

/**
  * @}
  */


/**
  * @}
  */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif /* __cpluplus */

#endif
