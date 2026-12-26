/**
 * @file       motor_tasks.c
 * @author     武汉MCU产品线团队
 * @brief      调度云台开环运行、霍尔采样和位置环。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "motor_tasks.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "driver_console.h"
#include "drv_gimbal_adc.h"
#include "board.h"
#include "mc_motor_hw.h"
#include "drv_gimbal_pwm.h"
#include "hall_nvm.h"
#include "hall_angle.h"
#include "mc_foc.h"
#include "mc_para.h"
#include "yaw_position.h"
#include "im_log.h"
#include "im_time.h"
#include "icm42607c.h"
#include "task_scheduler.h"

#define SYSTICK_FREQ (1000U / OPENLOOP_PERIOD_MS) /*!< 调度时基频率，Hz。 */

#define IMU_POLL_PERIOD_MS  2U  /*!< 前台轮询 IMU 就绪状态的周期，ms。 */
#define IMU_PRINT_PERIOD_MS 50U /*!< 待机时的六轴与姿态串口输出间隔，ms。 */
#define IMU_YAW_BIAS_SAMPLES   200U   /*!< 零偏估计使用的静止样本数。 */
#define IMU_YAW_STILL_MAX_RAW  262    /*!< 零偏采样允许的原始幅值，约 2 °/s。 */
#define IMU_YAW_MAX_GAP_US     20000U /*!< 跨过长间隔时暂停积分，us。 */
#define IMU_YAW_UNITS_PER_DEG  (32768LL * 1000000LL) /*!< 每度的积分尺度。 */

_Static_assert(IMU_YAW_AXIS < 3U, "IMU yaw axis must select X, Y or Z");
_Static_assert(IMU_YAW_SIGN == 1 || IMU_YAW_SIGN == -1, "IMU yaw sign must be +1 or -1");

/* 按键消抖与手动开环对齐。 */
#define OPENLOOP_DEBOUNCE_SAMPLES (OPENLOOP_DEBOUNCE_MS / OPENLOOP_PERIOD_MS) /*!< 连续稳定采样次数。 */

/* 霍尔扫转与记录分频。 */
#define HALL_PHASE_PER_ELEC_TURN 65536 /*!< 一圈电角的相位码数。 */
#define HALL_PHASE_PER_MECH_TURN \
    (HALL_PHASE_PER_ELEC_TURN * (int32_t)MOTOR_POLE_PAIRS) /*!< 一圈机械角对应的相位码数。 */
#define HALL_SWEEP_ELEC_TICKS \
    (60000U / (HALL_SWEEP_SPEED_RPM * MOTOR_POLE_PAIRS * OPENLOOP_PERIOD_MS)) /*!< 一圈电角的时基拍数。 */
#define HALL_SWEEP_STEPS \
    (HALL_SWEEP_ELEC_TICKS * MOTOR_POLE_PAIRS) /*!< 一圈机械角的时基拍数。 */
#define HALL_SWEEP_SAMPLE_DIV \
    (HALL_SWEEP_SAMPLE_MS / OPENLOOP_PERIOD_MS) /*!< 两次拟合采样入缓存之间的时基拍数。 */
#define HALL_CAPTURE_FRAME_COUNT \
    (HALL_SWEEP_ENABLE ? (HALL_SWEEP_STEPS / HALL_SWEEP_SAMPLE_DIV + 2U) : \
     (HALL_ALIGN_HOLD_MS / HALL_PRINT_PERIOD_MS + 1U)) /*!< 当前观测模式的最大记录数。 */

typedef enum {
    GIMBAL_WAIT_RELEASE = 0, /*!< 等待所有按键稳定释放。 */
    GIMBAL_IDLE,             /*!< 停机并等待方向键。 */
    GIMBAL_ALIGN,            /*!< 按后续状态执行固定电压矢量对齐。 */
    GIMBAL_RUNNING,              /*!< 按固定步长旋转电压矢量。 */
    GIMBAL_HALL_SWEEP,           /*!< 自动扫一圈机械角并记录采样。 */
    GIMBAL_HALL_FIT,             /*!< 停机计算霍尔校正系数。 */
    GIMBAL_HALL_SAVE,            /*!< 停机保存完整标定参数。 */
} GimbalRunState_t;

typedef struct {
    GimbalRunState_t eState;  /*!< 当前开环运行状态。 */
    GimbalRunState_t eAfterAlign; /*!< 对齐完成后要进入的状态。 */
    uint32_t u32StartedAtMs; /*!< 对齐开始时的系统时间，ms。 */
    uint8_t u8CandidateKeys; /*!< 当前消抖候选位图。 */
    uint16_t u16StableTicks; /*!< 候选位图连续采样次数。 */
    int8_t i8StepDirection; /*!< 手动开环步进方向，+1 正转、-1 反转。 */
    bool bStopPending;       /*!< GPIO 停机遇到错误，需要重试。 */
} GimbalRun_t;

typedef struct {
    gimbal_hall_sample_t sAdc; /*!< 双路 ADC 原始值。 */
    int16_t s16Angle;       /*!< 回绕霍尔角，0.1°，-1 表示无效。 */
    int32_t s32RelAngle;    /*!< 连续霍尔角，0.1°。 */
    int16_t s16FocAngle;    /*!< 修正后 FOC 电角，0.1°，-1 表示无效。 */
} GimbalHallFrame_t;

/* 启动时装配，运行时只由前台电机任务访问。 */
static gimbal_motor_t s_yaw_motor;
static GimbalRun_t s_run;
static bool s_bHallReady;
static gimbal_hall_track_t s_hallTrack;
static uint32_t s_u32HallPrintedAtMs;
static bool s_bHallBootPending;
static bool s_bHallCalValid;
static bool s_bHallFocReady;
static uint32_t s_u32HallSweepStep;
static gimbal_hall_window_t s_hallHold;
static gimbal_hall_sample_t s_asHallCapture[HALL_CAPTURE_FRAME_COUNT];
static unsigned int s_uHallCaptured;
static unsigned int s_uHallReplayed;
static bool s_bHallLiveSent;
static GimbalHallFrame_t s_sLastHallLive;
static gimbal_hall_calibration_t s_hallCal;

static void GimbalRun_Stop(GimbalRun_t *pRun);

/**
 * @fn     GimbalRun_SendHallFrame
 * @brief  将一帧霍尔数据发送到 VOFA+。
 * @param  pFrame 已采集的原始值和霍尔角。
 * @retval IM_OK 发送成功，其余为串口错误码。
 */
static error_code_t GimbalRun_SendHallFrame(const GimbalHallFrame_t *pFrame)
{
    char acFrame[64];
    error_code_t ret;

    (void)snprintf(acFrame, sizeof(acFrame), "Hall:%u,%u,%d,%ld,%u,%d\n",
                   (unsigned int)pFrame->sAdc.u16Hall1, (unsigned int)pFrame->sAdc.u16Hall2,
                   (int)pFrame->s16Angle, (long)pFrame->s32RelAngle,
                   pFrame->s16Angle >= 0 ? 1U : 0U, (int)pFrame->s16FocAngle);
    ret = driver_console_write(acFrame);
    return ret;
}

/**
 * @fn     GimbalRun_HallFrameChanged
 * @brief  比较实时采样和上次成功发送的实时帧。
 * @param  pFrame 本次观测帧。
 * @retval true 任一路 ADC 或连续电角超出阈值，或角度有效状态改变。
 * @retval false 本次采样在阈值范围内。
 */
static bool GimbalRun_HallFrameChanged(const GimbalHallFrame_t *pFrame)
{
    int iHall1Delta = (int)pFrame->sAdc.u16Hall1 - s_sLastHallLive.sAdc.u16Hall1;
    int iHall2Delta = (int)pFrame->sAdc.u16Hall2 - s_sLastHallLive.sAdc.u16Hall2;
    int64_t s64AngleDelta = (int64_t)pFrame->s32RelAngle - s_sLastHallLive.s32RelAngle;
    bool bValidityChanged = (pFrame->s16Angle >= 0) != (s_sLastHallLive.s16Angle >= 0);

    /* 用连续电角比较，避免回绕时把小变化误判为接近 360° 的跳变。 */
    bool bChanged = abs(iHall1Delta) > HALL_PRINT_DEADBAND ||
                    abs(iHall2Delta) > HALL_PRINT_DEADBAND ||
                    s64AngleDelta > HALL_PRINT_DEADBAND || s64AngleDelta < -HALL_PRINT_DEADBAND ||
                    bValidityChanged;
    return bChanged;
}

/**
 * @fn     GimbalRun_DecodeHall
 * @brief  用有效标定参数更新显示电角和连续电角。
 * @param  pFrame 已填入 ADC 数据的观测帧。
 * @retval None
 */
static void GimbalRun_DecodeHall(GimbalHallFrame_t *pFrame)
{
    uint16_t u16Phase = 0U;
    bool bPhaseValid = s_bHallCalValid &&
                       im_gimbal_hall_get_phase(&s_hallCal.sHall, pFrame->sAdc.u16Hall1,
                                               pFrame->sAdc.u16Hall2, &u16Phase);

    /* 1. 更新连续电角。 */
    im_gimbal_hall_track_update(&s_hallTrack, bPhaseValid, u16Phase);

    /* 2. 转换为 VOFA+ 使用的 0.1° 单位。 */
    pFrame->s16Angle = bPhaseValid ? (int16_t)((uint32_t)u16Phase * 3600U / 65536U) : -1;
    pFrame->s32RelAngle = (int32_t)(s_hallTrack.s64Travel * 3600 / 65536);
    pFrame->s16FocAngle = -1;
    if (bPhaseValid && s_bHallFocReady) {
        uint16_t u16FocPhase = im_gimbal_hall_correct_phase(u16Phase, s_hallCal.u16ZeroPhase,
                                                            s_hallCal.s16Direction);

        pFrame->s16FocAngle = (int16_t)((uint32_t)u16FocPhase * 3600U / 65536U);
    }
}

/**
 * @fn     GimbalRun_FitHall
 * @brief  停机拟合霍尔参数，并用首扫实测行程判定方向。
 * @retval None
 */
static void GimbalRun_FitHall(void)
{
    int64_t s64TravelPhase;
    unsigned long uMechTravelDeg10;

    /* 1. 求校正系数并验证同一批样本的轨迹。 */
    s_bHallCalValid = im_gimbal_hall_fit(s_asHallCapture, s_uHallCaptured, GIMBAL_ADC_MAX_COUNT,
                                        &s_hallCal.sHall,
                                    &s64TravelPhase);
    if (!s_bHallCalValid) {
        IM_LOGW("Hall fit rejected; check ADC amplitude and sweep coverage");
        return;
    }

    /* 2. 首扫的开环给定为正向，用霍尔行程的符号确定传感器方向。 */
    if (s64TravelPhase > 0) {
        s_hallCal.s16Direction = 1;
    } else {
        s_hallCal.s16Direction = -1;
    }

    /* 3. 按机械一圈的相位码换算为 0.1°，加半个分母用于四舍五入。 */
    int64_t s64TravelScaled = llabs(s64TravelPhase) * 3600;
    uMechTravelDeg10 = (unsigned long)((s64TravelScaled + HALL_PHASE_PER_MECH_TURN / 2) /
                                      HALL_PHASE_PER_MECH_TURN);
    IM_LOGI("Hall fit OK: HAL1_CENTER_ADC=%u HAL2_CENTER_ADC=%u "
            "HALL_X1_GAIN_Q15=%d HALL_Y1_GAIN_Q15=%d HALL_Y2_GAIN_Q15=%d",
            (unsigned int)s_hallCal.sHall.u16Center1, (unsigned int)s_hallCal.sHall.u16Center2,
            (int)s_hallCal.sHall.s16X1Gain, (int)s_hallCal.sHall.s16Y1Gain, (int)s_hallCal.sHall.s16Y2Gain);
    IM_LOGI("Hall sweep: samples=%u direction=%d mechanical_deg10=%lu",
            s_uHallCaptured, (int)s_hallCal.s16Direction, uMechTravelDeg10);
}

/**
 * @fn     GimbalRun_SampleHall
 * @brief  上报实时霍尔读数，预定位观测模式可回放记录。
 * @retval None
 */
static void GimbalRun_SampleHall(void)
{
    GimbalHallFrame_t sFrame;
    uint32_t u32NowMs = sys_time_get_ms();
    bool bReplay = HALL_PRINT_ENABLE && !HALL_SWEEP_ENABLE && s_uHallReplayed < s_uHallCaptured;
    error_code_t ret = IM_OK;

    /* 1. 回放期间保留历史采样顺序，其他时候跟踪当前电角。 */
    if (bReplay) {
        sFrame.sAdc = s_asHallCapture[s_uHallReplayed];
    } else {
        ret = bsp_board_read_hall(&sFrame.sAdc);
        if (ret == IM_OK) {
            GimbalRun_DecodeHall(&sFrame);
        } else {
            im_gimbal_hall_track_update(&s_hallTrack, false, 0U);
        }
    }

    /* 2. 根据观测开关与打印间隔决定是否发帧。 */
    if (HALL_PRINT_ENABLE == 0U) {
        return;
    }
    if (s_bHallBootPending || s_run.eState == GIMBAL_ALIGN || s_run.eState == GIMBAL_RUNNING ||
        s_run.bStopPending || (u32NowMs - s_u32HallPrintedAtMs) < HALL_PRINT_PERIOD_MS) {
        return;
    }
    s_u32HallPrintedAtMs = u32NowMs;
    if (bReplay) {
        GimbalRun_DecodeHall(&sFrame);
        if (GimbalRun_SendHallFrame(&sFrame) == IM_OK) {
            ++s_uHallReplayed;
        }
    } else if (ret != IM_OK) {
        IM_LOGW("Hall ADC read failed: %d", (int)ret);
    } else if (!s_bHallLiveSent || GimbalRun_HallFrameChanged(&sFrame)) {
        if (GimbalRun_SendHallFrame(&sFrame) == IM_OK) {
            s_sLastHallLive = sFrame;
            s_bHallLiveSent = true;
        }
    }
}

/**
 * @fn     GimbalRun_Debounce
 * @brief  统计同一按键位图的连续采样次数。
 * @param  pRun 当前开环运行状态。
 * @param  u8Keys 本拍的原始按键位图。
 * @retval None
 */
static void GimbalRun_Debounce(GimbalRun_t *pRun, uint8_t u8Keys)
{
    if (u8Keys != pRun->u8CandidateKeys) {
        pRun->u8CandidateKeys = u8Keys;
        pRun->u16StableTicks = 0U;
    }
    if (pRun->u16StableTicks < OPENLOOP_DEBOUNCE_SAMPLES) {
        ++pRun->u16StableTicks;
    }
}

/**
 * @fn     GimbalRun_Stop
 * @brief  请求停机并重新等待所有按键释放。
 * @param  pRun 当前开环运行状态。
 * @retval None
 */
static void GimbalRun_Stop(GimbalRun_t *pRun)
{
    error_code_t ret = im_gimbal_motor_stop_pwm();

    if (ret != IM_OK && !pRun->bStopPending) {
        IM_LOGE("gimbal PWM stop failed: %d", (int)ret);
    }
    pRun->bStopPending = ret != IM_OK;
    pRun->eState = GIMBAL_WAIT_RELEASE;
    pRun->u16StableTicks = 0U;
}

/**
 * @fn     GimbalRun_BeginAlign
 * @brief  提交固定矢量，进入手动运行或标定所需的对齐。
 * @param  pRun 当前开环运行状态。
 * @param  eAfterAlign 对齐完成后进入的状态。
 * @param  bAlreadyDriving PWM 已在输出时更新比较值，否则启动输出。
 * @retval None
 */
static void GimbalRun_BeginAlign(GimbalRun_t *pRun, GimbalRunState_t eAfterAlign, bool bAlreadyDriving)
{
    const IMCP_PWMC_HandleType *pSvm = &s_yaw_motor.pwm.svm;
    uint16_t u16Phase = s_yaw_motor.user.u16HallAlignPhase;
    const IMCP_DQ_Q15_T *pVoltageDq = &s_yaw_motor.user.sHallAlignVoltageDq;
    error_code_t ret;

    /* 1. 选择对齐所需的矢量并提交三相输出。 */
    if (eAfterAlign == GIMBAL_RUNNING) {
        im_gimbal_vf_reset(&s_yaw_motor);
        u16Phase = s_yaw_motor.user.u16StartPhase;
        pVoltageDq = &s_yaw_motor.user.sOpenLoopVoltageDq;
    }
    s_bHallBootPending = false;
    ret = im_gimbal_svm_update(&s_yaw_motor, u16Phase, pVoltageDq);

    if (ret == IM_OK) {
        if (bAlreadyDriving) {
            ret = im_gimbal_motor_update_pwm(pSvm->CntPhA, pSvm->CntPhB, pSvm->CntPhC);
        } else {
            ret = im_gimbal_motor_start_pwm(pSvm->CntPhA, pSvm->CntPhB, pSvm->CntPhC);
        }
    }

    if (ret != IM_OK) {
        GimbalRun_Stop(pRun);
        IM_LOGE("gimbal alignment PWM failed: next=%u error=%d",
                (unsigned int)eAfterAlign, (int)ret);
        return;
    }
    /* 2. 记录对齐后的状态，并开启稳定窗口。 */
    pRun->u32StartedAtMs = sys_time_get_ms();
    pRun->eAfterAlign = eAfterAlign;
    pRun->eState = GIMBAL_ALIGN;
    s_hallHold = (gimbal_hall_window_t){0};
}

/**
 * @fn     GimbalRun_ReadHallSample
 * @brief  读取一组标定样本，读数失败时停机。
 * @param  pRun 当前运行状态。
 * @param  pSample 返回本拍原始 ADC。
 * @retval true 读取成功。
 * @retval false 读取失败并请求停机。
 */
static bool GimbalRun_ReadHallSample(GimbalRun_t *pRun, gimbal_hall_sample_t *pSample)
{
    error_code_t ret = bsp_board_read_hall(pSample);

    if (ret != IM_OK) {
        unsigned int uState = (unsigned int)pRun->eState;
        GimbalRun_Stop(pRun);
        IM_LOGW("Hall capture ADC failed at state=%u: %d", uState, (int)ret);
    }
    return ret == IM_OK;
}

/**
 * @fn     GimbalRun_HallHoldReady
 * @brief  检查固定矢量保持时间和末段霍尔稳定性。
 * @param  pRun 当前运行状态。
 * @param  bZero 是否同时采集零位电角。
 * @param  bCapture 是否缓存预定位观测帧。
 * @param  pWindow 对齐结束时输出窗口统计值。
 * @retval true 保持结束且采样稳定。
 * @retval false 继续等待或测量失败。
 */
static bool GimbalRun_HallHoldReady(GimbalRun_t *pRun, bool bZero, bool bCapture,
                                     gimbal_hall_window_result_t *pWindow)
{
    gimbal_hall_sample_t sSample;
    const gimbal_hall_cal_t *pCal = NULL;
    uint32_t u32ElapsedMs;

    if (bZero) {
        pCal = &s_hallCal.sHall;
    }

    /* 1. 只用保持末段的数据判断稳定性，保留预定位观测模式。 */
    if (!GimbalRun_ReadHallSample(pRun, &sSample)) {
        return false;
    }
    u32ElapsedMs = sys_time_get_ms() - pRun->u32StartedAtMs;
    if (bCapture && s_uHallCaptured < HALL_CAPTURE_FRAME_COUNT &&
        u32ElapsedMs / HALL_PRINT_PERIOD_MS >= s_uHallCaptured) {
        s_asHallCapture[s_uHallCaptured++] = sSample;
    }
    if (u32ElapsedMs >= HALL_ALIGN_HOLD_MS - HALL_ALIGN_STABLE_MS &&
        !im_gimbal_hall_window_add(&s_hallHold, &sSample, pCal)) {
        GimbalRun_Stop(pRun);
        IM_LOGW("Hall zero alignment angle invalid");
        return false;
    }
    if (u32ElapsedMs < HALL_ALIGN_HOLD_MS) {
        return false;
    }

    /* 2. 窗口稳定后才起步或接受零位。 */
    im_gimbal_hall_window_result(&s_hallHold, pWindow);
    if (s_hallHold.uCount < HALL_ALIGN_STABLE_MS / (2U * OPENLOOP_PERIOD_MS) ||
        pWindow->sAdcSpan.u16Hall1 > HALL_ALIGN_ADC_SPAN ||
        pWindow->sAdcSpan.u16Hall2 > HALL_ALIGN_ADC_SPAN || pWindow->u16PhaseSpan > HALL_ZERO_SPAN_PHASE) {
        GimbalRun_Stop(pRun);
        IM_LOGW("Hall alignment unstable: next=%u ADC span=%u,%u",
                (unsigned int)pRun->eAfterAlign, (unsigned int)pWindow->sAdcSpan.u16Hall1,
                (unsigned int)pWindow->sAdcSpan.u16Hall2);
        return false;
    }
    return true;
}

/**
 * @fn     GimbalRun_CompleteHallZero
 * @brief  记录已计算的零位，停机后转入保存。
 * @param  pRun 当前运行状态。
 * @param  u16ZeroPhase 稳定窗口的平均回绕电角。
 * @retval None
 */
static void GimbalRun_CompleteHallZero(GimbalRun_t *pRun, uint16_t u16ZeroPhase)
{
    s_hallCal.u16ZeroPhase = u16ZeroPhase;
    GimbalRun_Stop(pRun);
    if (!pRun->bStopPending) {
        pRun->eState = GIMBAL_HALL_SAVE;
    }
}

/**
 * @fn     GimbalRun_StepHallSweep
 * @brief  沿正方向推进一拍霍尔标定矢量。
 * @param  pRun 当前运行状态。
 * @retval None
 */
static void GimbalRun_StepHallSweep(GimbalRun_t *pRun)
{
    const IMCP_PWMC_HandleType *pSvm = &s_yaw_motor.pwm.svm;
    int32_t s32PhaseDelta;
    uint16_t u16Phase;
    error_code_t ret;

    ++s_u32HallSweepStep;
    s32PhaseDelta = (int32_t)((s_u32HallSweepStep % HALL_SWEEP_ELEC_TICKS) *
                              (uint32_t)HALL_PHASE_PER_ELEC_TURN / HALL_SWEEP_ELEC_TICKS);
    u16Phase = (uint16_t)((int32_t)s_yaw_motor.user.u16HallAlignPhase + s32PhaseDelta);
    ret = im_gimbal_svm_update(&s_yaw_motor, u16Phase, &s_yaw_motor.user.sHallSweepVoltageDq);
    if (ret == IM_OK) {
        ret = im_gimbal_motor_update_pwm(pSvm->CntPhA, pSvm->CntPhB, pSvm->CntPhC);
    }
    if (ret != IM_OK) {
        GimbalRun_Stop(pRun);
        IM_LOGE("Hall sweep PWM failed: %d", (int)ret);
    }
}

/**
 * @fn     GimbalRun_HallSweepSlice
 * @brief  缓存拟合轨迹，扫满一圈机械角后停机。
 * @param  pRun 当前运行状态。
 * @retval None
 */
static void GimbalRun_HallSweepSlice(GimbalRun_t *pRun)
{
    gimbal_hall_sample_t sSample;

    /* 1. 记录整圈采样，包括首末两点。 */
    if (!GimbalRun_ReadHallSample(pRun, &sSample)) {
        return;
    }
    if (s_uHallCaptured < HALL_CAPTURE_FRAME_COUNT &&
        (s_u32HallSweepStep % HALL_SWEEP_SAMPLE_DIV == 0U || s_u32HallSweepStep == HALL_SWEEP_STEPS)) {
        s_asHallCapture[s_uHallCaptured++] = sSample;
    }

    /* 2. 扫完后先关闭输出，再进入拟合。 */
    if (s_u32HallSweepStep < HALL_SWEEP_STEPS) {
        GimbalRun_StepHallSweep(pRun);
        return;
    }
    GimbalRun_Stop(pRun);
    if (!pRun->bStopPending) {
        pRun->eState = GIMBAL_HALL_FIT;
    }
}

/**
 * @fn     GimbalRun_HallFitSlice
 * @brief  停机拟合并确认方向，成功后进入零位对齐。
 * @param  pRun 当前运行状态。
 * @retval None
 */
static void GimbalRun_HallFitSlice(GimbalRun_t *pRun)
{
    GimbalRun_FitHall();
    if (s_bHallCalValid) {
        GimbalRun_BeginAlign(pRun, GIMBAL_HALL_SAVE, false);
    } else {
        pRun->eState = GIMBAL_WAIT_RELEASE;
    }
}

/**
 * @fn     GimbalRun_HallSaveSlice
 * @brief  在停机状态报告标定结果并保存。
 * @param  pRun 当前运行状态。
 * @retval None
 */
static void GimbalRun_HallSaveSlice(GimbalRun_t *pRun)
{
    error_code_t ret;

    IM_LOGI("Hall zero: phase=%u deg10=%u",
            (unsigned int)s_hallCal.u16ZeroPhase,
            (unsigned int)((uint32_t)s_hallCal.u16ZeroPhase * 3600U / 65536U));

    ret = im_gimbal_hall_nvm_save(&s_hallCal);
    s_bHallFocReady = ret == IM_OK;
    if (s_bHallFocReady) {
        IM_LOGI("Hall calibration saved and verified");
    } else {
        IM_LOGW("Hall calibration save failed: %d", (int)ret);
    }
    pRun->eState = GIMBAL_WAIT_RELEASE;
}

/**
 * @fn     GimbalRun_Rotate
 * @brief  按所选方向推进一拍电角，并更新三相 PWM。
 * @param  pRun 当前开环运行状态。
 * @retval None
 */
static void GimbalRun_Rotate(GimbalRun_t *pRun)
{
    const IMCP_PWMC_HandleType *pSvm = &s_yaw_motor.pwm.svm;
    error_code_t ret;

    ret = im_gimbal_vf_step(&s_yaw_motor, pRun->i8StepDirection);
    if (ret == IM_OK) {
        ret = im_gimbal_motor_update_pwm(pSvm->CntPhA, pSvm->CntPhB, pSvm->CntPhC);
    }
    if (ret != IM_OK) {
        GimbalRun_Stop(pRun);
        IM_LOGE("gimbal PWM update failed: %d", (int)ret);
    }
}

/**
 * @fn     GimbalRun_IsCalibrating
 * @brief  判断当前是否在执行霍尔标定。
 * @param  pRun 当前运行状态。
 * @retval true 正在测量或处理霍尔标定。
 * @retval false 处于手动运行或待机流程。
 */
static bool GimbalRun_IsCalibrating(const GimbalRun_t *pRun)
{
    return pRun->eState >= GIMBAL_HALL_SWEEP ||
           (pRun->eState == GIMBAL_ALIGN && pRun->eAfterAlign != GIMBAL_RUNNING);
}

/**
 * @fn     GimbalRun_ReadRunKeys
 * @brief  读取运行按键，优先处理停机请求。
 * @param  pRun 当前开环运行状态。
 * @param  pu8Keys 返回本拍按键位图。
 * @retval true 本拍可继续执行状态处理。
 * @retval false 本拍已处理停机。
 */
static bool GimbalRun_ReadRunKeys(GimbalRun_t *pRun, uint8_t *pu8Keys)
{
    /* 1. 优先重试上次未完成的停机。 */
    if (pRun->bStopPending || Board_ReadKeys(pu8Keys) != IM_OK) {
        s_bHallBootPending = false;
        GimbalRun_Stop(pRun);
        return false;
    }

    /* 2. POWER 和双方向键触发停机，无需等待消抖。 */
    if ((*pu8Keys & KEY_POWER_MASK) != 0U || *pu8Keys == (KEY_UP_MASK | KEY_DOWN_MASK)) {
        s_bHallBootPending = false;
        if (pRun->eState != GIMBAL_WAIT_RELEASE) {
            bool bCalibrating = GimbalRun_IsCalibrating(pRun);

            GimbalRun_Stop(pRun);
            if (bCalibrating) {
                IM_LOGI("Hall calibration cancelled");
            }
        }
        pRun->u16StableTicks = 0U;
        return false;
    }
    return true;
}

/**
 * @fn     GimbalRun_UpdateDirection
 * @brief  对按键消抖，更新手动状态下的步进方向。
 * @param  pRun 当前开环运行状态。
 * @param  u8Keys 本拍按键位图。
 * @retval true 只有一个方向键达到消抖门槛。
 * @retval false 方向键尚未稳定或未按下。
 */
static bool GimbalRun_UpdateDirection(GimbalRun_t *pRun, uint8_t u8Keys)
{
    /* 1. 确认单个方向键已稳定按下。 */
    GimbalRun_Debounce(pRun, u8Keys);
    if (u8Keys != KEY_UP_MASK && u8Keys != KEY_DOWN_MASK) {
        return false;
    }
    if (pRun->u16StableTicks < OPENLOOP_DEBOUNCE_SAMPLES) {
        return false;
    }

    /* 2. 方向键已就绪，等待释放或标定期间保留原方向。 */
    if (pRun->eState == GIMBAL_WAIT_RELEASE || GimbalRun_IsCalibrating(pRun)) {
        return true;
    }

    if (u8Keys == KEY_UP_MASK) {
        pRun->i8StepDirection = 1;
    } else {
        pRun->i8StepDirection = -1;
    }
    return true;
}

/**
 * @fn     GimbalRun_WaitReleaseSlice
 * @brief  全部按键稳定释放后开放手动启动或启动上电标定。
 * @param  pRun 当前开环运行状态。
 * @param  u8Keys 本拍按键位图。
 * @retval None
 */
static void GimbalRun_WaitReleaseSlice(GimbalRun_t *pRun, uint8_t u8Keys)
{
    if (u8Keys != 0U || pRun->u16StableTicks < OPENLOOP_DEBOUNCE_SAMPLES) {
        return;
    }
    pRun->eState = GIMBAL_IDLE;
    if (s_bHallBootPending) {
        GimbalRun_BeginAlign(pRun, GIMBAL_HALL_SWEEP, false);
    }
}

/**
 * @fn     GimbalRun_IdleSlice
 * @brief  等待稳定的方向键来启动手动开环。
 * @param  pRun 当前开环运行状态。
 * @param  bDirectionReady 方向键已稳定按下。
 * @retval None
 */
static void GimbalRun_IdleSlice(GimbalRun_t *pRun, bool bDirectionReady)
{
    if (bDirectionReady) {
        GimbalRun_BeginAlign(pRun, GIMBAL_RUNNING, false);
    }
}

/**
 * @fn     GimbalRun_AlignSlice
 * @brief  完成对齐计时或霍尔稳定测量，再进入对应的后续状态。
 * @param  pRun 当前开环运行状态。
 * @retval None
 */
static void GimbalRun_AlignSlice(GimbalRun_t *pRun)
{
    gimbal_hall_window_result_t sWindow;
    GimbalRunState_t eAfterAlign = pRun->eAfterAlign;
    bool bZero = eAfterAlign == GIMBAL_HALL_SAVE;
    bool bCaptureOnly = !HALL_SWEEP_ENABLE && eAfterAlign == GIMBAL_HALL_SWEEP;

    /* 1. 手动开环对齐到时即执行首拍。 */
    if (eAfterAlign == GIMBAL_RUNNING) {
        if (sys_time_get_ms() - pRun->u32StartedAtMs >= s_yaw_motor.user.u32AlignTimeMs) {
            pRun->eState = GIMBAL_RUNNING;
            GimbalRun_Rotate(pRun);
        }
        return;
    }

    /* 2. 标定对齐使用同一个霍尔稳定窗口。 */
    if (!GimbalRun_HallHoldReady(pRun, bZero, bCaptureOnly, &sWindow)) {
        return;
    }
    if (bZero) {
        GimbalRun_CompleteHallZero(pRun, sWindow.u16MeanPhase);
    } else if (bCaptureOnly) {
        GimbalRun_Stop(pRun);
        IM_LOGI("Hall align finished, captured %u frames", s_uHallCaptured);
    } else {
        s_u32HallSweepStep = 0U;
        pRun->eState = eAfterAlign;
    }
}

/**
 * @fn     GimbalRun_RunSlice
 * @brief  处理一拍按键并调用当前状态的处理函数。
 * @param  pRun 当前开环运行状态。
 * @retval None
 */
static void GimbalRun_RunSlice(GimbalRun_t *pRun)
{
    uint8_t u8Keys;
    bool bDirectionReady;

    /* 1. 读取按键并处理停机。 */
    if (!GimbalRun_ReadRunKeys(pRun, &u8Keys)) {
        return;
    }
    bDirectionReady = GimbalRun_UpdateDirection(pRun, u8Keys);

    /* 2. 根据当前状态执行启动、对齐、转动或标定。 */
    switch (pRun->eState) {
    case GIMBAL_WAIT_RELEASE:
        GimbalRun_WaitReleaseSlice(pRun, u8Keys);
        break;
    case GIMBAL_IDLE:
        GimbalRun_IdleSlice(pRun, bDirectionReady);
        break;
    case GIMBAL_ALIGN:
        GimbalRun_AlignSlice(pRun);
        break;
    case GIMBAL_RUNNING:
        GimbalRun_Rotate(pRun);
        break;
    case GIMBAL_HALL_SWEEP:
        GimbalRun_HallSweepSlice(pRun);
        break;
    case GIMBAL_HALL_FIT:
        GimbalRun_HallFitSlice(pRun);
        break;
    case GIMBAL_HALL_SAVE:
        GimbalRun_HallSaveSlice(pRun);
        break;
    default:
        IM_LOGE("gimbal invalid motor state: %u", (unsigned int)pRun->eState);
        GimbalRun_Stop(pRun);
        break;
    }
}

/**
 * @fn     TaskOpenLoop
 * @brief  处理一拍按键、开环状态和霍尔采样。
 * @retval None
 */
static void TaskOpenLoop(void)
{
    GimbalRun_RunSlice(&s_run);
    if (s_bHallReady && !GimbalRun_IsCalibrating(&s_run)) {
        GimbalRun_SampleHall();
    }
}

/**
 * @fn     GimbalRun_LoadHallCalibration
 * @brief  加载霍尔标定记录，记录空白或无效时请求上电标定。
 * @retval None
 */
static void GimbalRun_LoadHallCalibration(void)
{
    uint32_t u32JedecId = 0U;
    error_code_t ret = im_gimbal_hall_nvm_load(&s_hallCal, &u32JedecId);

    /* 1. 有效记录可以直接用于解角。 */
    if (ret == IM_OK) {
        s_bHallCalValid = true;
        s_bHallFocReady = true;
        IM_LOGI("Hall calibration loaded, NOR ID=%06lx direction=%d zero_phase=%u",
                (unsigned long)u32JedecId, (int)s_hallCal.s16Direction,
                (unsigned int)s_hallCal.u16ZeroPhase);
        return;
    }

    /* 2. 仅在记录空白或无效时启动自动标定。 */
    if (ret == IM_ERR_NOT_FOUND || ret == IM_ERR_BAD_FILE) {
        s_bHallBootPending = true;
        IM_LOGI("Hall calibration %s, NOR ID=%06lx",
                ret == IM_ERR_NOT_FOUND ? "blank" : "invalid", (unsigned long)u32JedecId);
        return;
    }
    IM_LOGW("Hall calibration read failed: %d, NOR ID=%06lx",
            (int)ret, (unsigned long)u32JedecId);
}

typedef struct {
    uint64_t u64PrevUs;      /*!< 上一帧的采样时刻，us。 */
    int64_t s64AngleScaled;  /*!< 带定点尺度的相对 Yaw。 */
    int32_t s32BiasSum;      /*!< 静止原始计数和。 */
    int32_t s32BiasRaw;      /*!< 此次启动的静止零偏。 */
    uint16_t u16BiasCount;   /*!< 已采集的静止样本数。 */
} ImuYawState_t;

static ImuYawState_t s_imuYaw;

/**
 * @fn     ImuYaw_Update
 * @brief  估计静止零偏，并按实际采样间隔积分相对 Yaw。
 * @param  pSample IMU 新样本。
 * @retval None
 */
static void ImuYaw_Update(const icm42607c_sample_t *pSample)
{
    int32_t s32Raw = pSample->as16GyroRaw[IMU_YAW_AXIS];
    uint64_t u64DtUs = pSample->u64SampleUs - s_imuYaw.u64PrevUs;
    s_imuYaw.u64PrevUs = pSample->u64SampleUs;

    /* 1. 待机时采集零偏，采样中断或角速度过大时重新累计。 */
    if (s_imuYaw.u16BiasCount < IMU_YAW_BIAS_SAMPLES) {
        if (u64DtUs > IMU_YAW_MAX_GAP_US) {
            s_imuYaw.s32BiasSum = 0;
            s_imuYaw.u16BiasCount = 0U;
        }
        if (s_run.eState != GIMBAL_IDLE || abs(s32Raw) > IMU_YAW_STILL_MAX_RAW) {
            s_imuYaw.s32BiasSum = 0;
            s_imuYaw.u16BiasCount = 0U;
            return;
        }
        s_imuYaw.s32BiasSum += s32Raw;
        ++s_imuYaw.u16BiasCount;
        if (s_imuYaw.u16BiasCount == IMU_YAW_BIAS_SAMPLES) {
            s_imuYaw.s32BiasRaw = s_imuYaw.s32BiasSum / (int32_t)IMU_YAW_BIAS_SAMPLES;
            IM_LOGI("IMU yaw bias ready: axis=%u bias=%d",
                    (unsigned int)IMU_YAW_AXIS, (int)s_imuYaw.s32BiasRaw);
        }
        return;
    }

    /* 2. 按实际时间差积分，并回绕到 [-180, 180) 度。 */
    if (u64DtUs > IMU_YAW_MAX_GAP_US) {
        return;
    }
    s_imuYaw.s64AngleScaled += (int64_t)(s32Raw - s_imuYaw.s32BiasRaw) * IMU_YAW_SIGN *
                              IMU_GYRO_RANGE_DPS * (int64_t)u64DtUs;
    if (s_imuYaw.s64AngleScaled >= 180LL * IMU_YAW_UNITS_PER_DEG) {
        s_imuYaw.s64AngleScaled -= 360LL * IMU_YAW_UNITS_PER_DEG;
    } else if (s_imuYaw.s64AngleScaled < -180LL * IMU_YAW_UNITS_PER_DEG) {
        s_imuYaw.s64AngleScaled += 360LL * IMU_YAW_UNITS_PER_DEG;
    }
}

/**
 * @fn     TaskImu
 * @brief  采集 IMU 并在待机时输出六轴和相对 Yaw。
 * @retval None
 */
static void TaskImu(void)
{
    static uint64_t s_u64LastPrintUs;
    icm42607c_sample_t sSample;
    char acFrame[112];
    int iLength;

    /* 1. 霍尔扫转期间让出 SPI 轮询时间。 */
    if (GimbalRun_IsCalibrating(&s_run)) {
        return;
    }
    if (icm42607c_read_sample(&sSample) != IM_OK) {
        return;
    }

    ImuYaw_Update(&sSample);

    /* 2. 待机时限频输出原始数据和姿态。 */
    if (s_run.eState != GIMBAL_IDLE ||
        sSample.u64SampleUs - s_u64LastPrintUs < IMU_PRINT_PERIOD_MS * 1000ULL) {
        return;
    }
    s_u64LastPrintUs = sSample.u64SampleUs;
    iLength = snprintf(acFrame, sizeof(acFrame), "IMU:%d,%d,%d,%d,%d,%d,%d",
                   (int)sSample.as16AccelRaw[0], (int)sSample.as16AccelRaw[1],
                   (int)sSample.as16AccelRaw[2], (int)sSample.as16GyroRaw[0],
                   (int)sSample.as16GyroRaw[1], (int)sSample.as16GyroRaw[2],
                   (int)sSample.s16TempRaw);
    if (iLength < 0 || (size_t)iLength >= sizeof(acFrame) - 1U) {
        return;
    }
    if (s_imuYaw.u16BiasCount == IMU_YAW_BIAS_SAMPLES) {
        long lYawDeg10 = (long)(s_imuYaw.s64AngleScaled / (IMU_YAW_UNITS_PER_DEG / 10));
        const char *pSign = "";
        if (lYawDeg10 < 0) {
            pSign = "-";
            lYawDeg10 = -lYawDeg10;
        }
        int iAngleLength = snprintf(&acFrame[iLength], sizeof(acFrame) - (size_t)iLength,
                                    ",0,0,%s%ld.%ld", pSign, lYawDeg10 / 10, lYawDeg10 % 10);
        if (iAngleLength < 0 || (size_t)iAngleLength >= sizeof(acFrame) - (size_t)iLength - 1U) {
            return;
        }
        iLength += iAngleLength;
    }
    acFrame[iLength++] = '\n';
    acFrame[iLength] = '\0';
    (void)driver_console_write(acFrame);
}

/**
 * @fn     im_gimbal_tasks_init
 * @brief  初始化运行状态和注册任务，在板级初始化之后、启动节拍之前调用。
 * @retval IM_OK 成功，其余为时基、调制或任务注册错误。
 */
error_code_t im_gimbal_tasks_init(void)
{
    error_code_t ret;

    /* 1. 初始化调度器，默认进入待机观测。 */
    ret = im_gimbal_scheduler_init(SYSTICK_FREQ);
    if (ret != IM_OK) {
        return ret;
    }
    s_run = (GimbalRun_t){ .eState = GIMBAL_IDLE };

    /* 2. 使用板级 PWM 周期初始化调制，再装载霍尔标定和注册任务。 */
    if (MOTOR_ENABLE != 0U) {
        ret = im_gimbal_init_parameter(&s_yaw_motor, im_gimbal_pwm_get_period_ticks());
        if (ret != IM_OK) {
            return ret;
        }
        s_run.eState = GIMBAL_WAIT_RELEASE;
        const gimbal_position_config_t position_config = {
            .feedback_timeout_ms = POS_FEEDBACK_TIMEOUT_MS,
            .kp_q15 = POS_KP_Q15,
            .kp_shift = POS_KP_SHIFT,
            .ki_step_q15 = POS_KI_STEP_Q15,
            .ki_shift = POS_KI_SHIFT,
            .speed_limit_q15 = POS_SPEED_LIMIT_Q15,
        };
        ret = im_gimbal_position_init(&position_config);
        if (ret != IM_OK) {
            return ret;
        }
        s_bHallReady = im_gimbal_adc_is_ready();
        if (s_bHallReady) {
            GimbalRun_LoadHallCalibration();
        }
        ret = im_gimbal_scheduler_create_task(TaskOpenLoop, OPENLOOP_PERIOD_MS);
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_gimbal_scheduler_create_task(GimbalPosition_RunSlice, POS_PERIOD_MS);
        if (ret != IM_OK) {
            return ret;
        }
    }

    /* 3. 按配置注册 IMU 采样任务。 */
    if (IMU_ENABLE != 0U) {
        s_imuYaw = (ImuYawState_t){0};
        ret = im_gimbal_scheduler_create_task(TaskImu, IMU_POLL_PERIOD_MS);
    }
    return ret;
}
