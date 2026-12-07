#include "im_error.h"
#include "im_log.h"
#include "ll_cpm.h"

/*
 * LL CPM CDR/gate example.
 *
 * This example demonstrates only two LL operations:
 * - program one module CDR clock;
 * - open and close one AON clock gate.
 *
 * The example uses PWM because PWMCDR has the common CDR layout and its gate is
 * in HPCLKGR1. Change EXAMPLE_CPM_LL_CDR, EXAMPLE_CPM_LL_CDR_DIV_MASK, and
 * EXAMPLE_CPM_LL_GATE_MASK together when using another module.
 */

#define EXAMPLE_CPM_LL_CDR              (&CPM->pwmcdr)
#define EXAMPLE_CPM_LL_CDR_DIV_MASK     MODULE_CLOCK_DIV_8BIT_MASK
#define EXAMPLE_CPM_LL_CDR_SOURCE       CPM_MODULE_SRC_MPLL
#define EXAMPLE_CPM_LL_CDR_DIVIDER      8U
#define EXAMPLE_CPM_LL_GATE_MASK        AON_CLKGR_STOP_MASK(AON_HPCLKGR1_PWM_BIT)

static void example_cpm_ll_cdr_latch(volatile uint32_t *cdr)
{
    /* 写 CDR 的 source/divider/stop 后，需要拉高再清掉 CE 让硬件锁存。 */
    ll_cpm_cdr_set_ce(cdr);
    ll_cpm_cdr_clear_ce(cdr);
}

static error_code_t example_cpm_ll_write_pwm_cdr(uint32_t divider)
{
    uint32_t divider_max;

    divider_max = EXAMPLE_CPM_LL_CDR_DIV_MASK;
    if ((divider == 0U) || (divider > divider_max)) {
        return IM_ERR_INVALID_PARAM;
    }

    /*
     * LL uses register field values:
     * source 0 = SCLK_A, 1 = MPLL.
     * divider 0 = divide by 1, 1 = divide by 2, and so on.
     *
     * LL 直接使用寄存器字段值：
     * source 0 表示 SCLK_A，1 表示 MPLL。
     * divider 字段 0 表示 1 分频，1 表示 2 分频，依此类推。
     */
    ll_cpm_cdr_set_source(EXAMPLE_CPM_LL_CDR, EXAMPLE_CPM_LL_CDR_SOURCE);
    ll_cpm_cdr_set_divider(EXAMPLE_CPM_LL_CDR,
                           EXAMPLE_CPM_LL_CDR_DIV_MASK,
                           divider - 1U);
    ll_cpm_cdr_clear_stop(EXAMPLE_CPM_LL_CDR);
    example_cpm_ll_cdr_latch(EXAMPLE_CPM_LL_CDR);

    return IM_OK;
}

static void example_cpm_ll_open_pwm_gate(void)
{
    /*
     * AON gate registers use stop bits:
     * clear stop bit = clock can run, set stop bit = clock is stopped.
     *
     * AON gate 寄存器使用 stop bit：
     * 清 stop bit 表示允许时钟运行，置 stop bit 表示停止时钟。
     */
    ll_aon_hpclkgr1_clear_stop_mask(EXAMPLE_CPM_LL_GATE_MASK);
}

static void example_cpm_ll_close_pwm_gate(void)
{
    ll_aon_hpclkgr1_set_stop_mask(EXAMPLE_CPM_LL_GATE_MASK);
}

static bool example_cpm_ll_is_pwm_gate_open(void)
{
    return !ll_aon_hpclkgr1_is_stop_mask_set(EXAMPLE_CPM_LL_GATE_MASK);
}

error_code_t example_cpm_ll_cdr_gate_run(void)
{
    uint32_t saved_cdr;
    bool saved_gate_open;
    error_code_t ret;

    saved_cdr = ll_cpm_cdr_get_value(EXAMPLE_CPM_LL_CDR);
    saved_gate_open = example_cpm_ll_is_pwm_gate_open();

    /* 配置 PWM CDR：选择 MPLL，设置分频，清 STOP，并通过 CE 锁存。 */
    ret = example_cpm_ll_write_pwm_cdr(EXAMPLE_CPM_LL_CDR_DIVIDER);
    if (ret != IM_OK) {
        return ret;
    }

    /* 打开 gate 后，PWM CDR 输出的时钟才真正送到 PWM 模块。 */
    example_cpm_ll_open_pwm_gate();
    IM_LOGI("CPM LL example: PWM CDR=0x%08x gate=open",
            (unsigned int)ll_cpm_cdr_get_value(EXAMPLE_CPM_LL_CDR));

    /* 关闭 gate 只停止模块门控，不会自动改回 CDR 的 source/divider。 */
    example_cpm_ll_close_pwm_gate();
    IM_LOGI("CPM LL example: PWM gate=closed");

    /* 示例结束后恢复原始寄存器值，避免影响板级已有时钟配置。 */
    ll_cpm_cdr_set_value(EXAMPLE_CPM_LL_CDR, saved_cdr);
    example_cpm_ll_cdr_latch(EXAMPLE_CPM_LL_CDR);

    if (saved_gate_open) {
        example_cpm_ll_open_pwm_gate();
    } else {
        example_cpm_ll_close_pwm_gate();
    }

    return IM_OK;
}
