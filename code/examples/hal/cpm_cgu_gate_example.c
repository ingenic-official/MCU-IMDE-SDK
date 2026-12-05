/*
 * G32S10 CPM CGU / gate HAL example.
 *
 * This example exercises the public CPM clock HAL:
 * - save parent, rate, and enable state for each clock under test;
 * - select MPLL, program a target rate, enable the clock, and read it back;
 * - open each gate, close and reopen closable gates, and read state back;
 * - hold a capture window and restore the original clock-tree state.
 *
 * PASS means the HAL call returned IM_OK and the read-back state was valid.
 * SKIP covers critical clocks and non-programmable rates. FAIL covers any
 * error, mismatched read-back, or restore failure. Target and actual rates are
 * logged but not required to match exactly.
 */

#include <stdbool.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "ll_msc.h"
#include "msc_regs.h"

/* Set to 1 only in a dedicated test image when critical clocks/gates must be exercised. */
#ifndef EXAMPLE_CPM_TOGGLE_CRITICAL
#define EXAMPLE_CPM_TOGGLE_CRITICAL    (0U)
#endif

/* ERROR prints failures only; INFO prints every case; DEBUG needs compile-time level >= 4. */
#ifndef EXAMPLE_CPM_LOG_LEVEL
#define EXAMPLE_CPM_LOG_LEVEL   IM_LOG_LEVEL_ERROR
#endif

/* Capture-window hold count; this is a raw loop, not a time-based delay. */
#ifndef EXAMPLE_CPM_HOLD_LOOPS
#define EXAMPLE_CPM_HOLD_LOOPS     (10000UL)
#endif

#define EXAMPLE_CPM_ARRAY_SIZE(array)  (sizeof(array) / sizeof((array)[0]))

#define EXAMPLE_CPM_LOG_STATS(tag, s)                                            \
    IM_LOGI("CPM HAL example: %-4s total=%lu pass=%lu fail=%lu skip=%lu", (tag),     \
            (unsigned long)(s).total, (unsigned long)(s).pass,                \
            (unsigned long)(s).fail, (unsigned long)(s).skip)

typedef enum {
    EXAMPLE_CPM_RESULT_PASS = 0,
    EXAMPLE_CPM_RESULT_FAIL,
    EXAMPLE_CPM_RESULT_SKIP,
} example_cpm_result_t;

typedef struct {
    uint32_t total;
    uint32_t pass;
    uint32_t fail;
    uint32_t skip;
} example_cpm_stats_t;

typedef struct {
    hal_cpm_id_t id;
    const char *name;
    bool use_mpll_parent;   /* Select MPLL first, then derive the target from divider * coefficient. */
    uint16_t divider;
    uint8_t coefficient;
    uint32_t rate_hz;       /* Programmed directly when use_mpll_parent is false. */
    bool critical;
} example_cpm_clk_case_t;

typedef struct {
    hal_cpm_id_t id;
    const char *name;
    bool close_allowed;     /* Critical gates are opened but never closed. */
} example_cpm_gate_case_t;

#define EXAMPLE_CPM_CLK_CGU(s, d, c)      { HAL_CPM_ID_CLK_CGU_##s, "CGU_" #s, true, (uint16_t)(d), (uint8_t)(c), 0U, false }
#define EXAMPLE_CPM_CLK_CGU_CRIT(s, d, c) { HAL_CPM_ID_CLK_CGU_##s, "CGU_" #s, true, (uint16_t)(d), (uint8_t)(c), 0U, true }
#define EXAMPLE_CPM_CLK_I2S(s, r)         { HAL_CPM_ID_CLK_CGU_I2S_##s, "CGU_I2S_" #s, false, 0U, 0U, (r), false }

static const example_cpm_clk_case_t s_example_cpm_clks[] = {
    /* PSRAM carries code/data and UART is the console; both are critical here. */
    EXAMPLE_CPM_CLK_CGU_CRIT(PSRAM, 2U, 1U),
    EXAMPLE_CPM_CLK_CGU(RSA, 3U, 1U),
    EXAMPLE_CPM_CLK_CGU_CRIT(UART, 8U, 1U),
    EXAMPLE_CPM_CLK_CGU_CRIT(LP_UART, 8U, 1U),
    EXAMPLE_CPM_CLK_CGU(MAC, 9U, 1U),
    EXAMPLE_CPM_CLK_CGU(MAC_PTP, 10U, 1U),
    /*
     * SFC clock changes are not glitch-free. This non-critical case is safe
     * only when code is executing from PSRAM/SRAM, not from SFC external Flash XIP.
     */
    EXAMPLE_CPM_CLK_CGU(SFC, 11U, 1U),
    EXAMPLE_CPM_CLK_CGU(PWM, 12U, 1U),
    EXAMPLE_CPM_CLK_CGU(PWMA, 13U, 1U),
    EXAMPLE_CPM_CLK_CGU(SSI0, 14U, 1U),
    EXAMPLE_CPM_CLK_CGU(SSI1, 15U, 1U),
    EXAMPLE_CPM_CLK_CGU(SSI_SLV0, 16U, 1U),
    EXAMPLE_CPM_CLK_CGU(SSI_SLV1, 17U, 1U),
    EXAMPLE_CPM_CLK_CGU(LCD, 18U, 1U),
    EXAMPLE_CPM_CLK_CGU(MSC0, 8U, 4U),
    EXAMPLE_CPM_CLK_CGU(MSC1, 9U, 4U),
    EXAMPLE_CPM_CLK_CGU(TPC, 4U, 1U),
    EXAMPLE_CPM_CLK_CGU(CIM0, 19U, 1U),
    EXAMPLE_CPM_CLK_CGU(CIM1, 20U, 1U),
    EXAMPLE_CPM_CLK_CGU(CAN0, 21U, 1U),
    EXAMPLE_CPM_CLK_CGU(CAN1, 22U, 1U),
    EXAMPLE_CPM_CLK_CGU(SADC0, 23U, 1U),
    EXAMPLE_CPM_CLK_CGU(SADC1, 24U, 1U),
    EXAMPLE_CPM_CLK_CGU(JPEG, 5U, 1U),
    EXAMPLE_CPM_CLK_CGU(MSCALER, 6U, 1U),
    EXAMPLE_CPM_CLK_CGU(ISPM, 7U, 1U),
    /* I2S uses common audio rates expressed directly in Hz. */
    EXAMPLE_CPM_CLK_I2S(TX, 12288000U),
    EXAMPLE_CPM_CLK_I2S(RX, 11289600U),
};

#define EXAMPLE_CPM_GATE(s, close) { HAL_CPM_ID_GATE_##s, "GATE_" #s, (close) }

static const example_cpm_gate_case_t s_example_cpm_gates[] = {
    EXAMPLE_CPM_GATE(CPU_V0, false),
    EXAMPLE_CPM_GATE(AHB_MCU, false),
    EXAMPLE_CPM_GATE(APB_MCU, false),
    EXAMPLE_CPM_GATE(DMA, false),
    EXAMPLE_CPM_GATE(WDT, false),
    EXAMPLE_CPM_GATE(UART0, false),
    EXAMPLE_CPM_GATE(UART1, false),
    EXAMPLE_CPM_GATE(SMB0, true),
    EXAMPLE_CPM_GATE(SSI0, true),
    EXAMPLE_CPM_GATE(SSI_SLV0, true),
    EXAMPLE_CPM_GATE(AIC, true),
    EXAMPLE_CPM_GATE(ROSC_HP, false),
    EXAMPLE_CPM_GATE(NEMC, false),
    EXAMPLE_CPM_GATE(EFUSE, true),
    EXAMPLE_CPM_GATE(OTG, true),
    EXAMPLE_CPM_GATE(MSC0, true),
    EXAMPLE_CPM_GATE(MSC1, true),
    EXAMPLE_CPM_GATE(LP_EXCLK, false),
    EXAMPLE_CPM_GATE(SMB1, true),
    EXAMPLE_CPM_GATE(SMB2, true),
    EXAMPLE_CPM_GATE(SADC0, true),
    EXAMPLE_CPM_GATE(TCU, true),
    EXAMPLE_CPM_GATE(UART2, true),
    EXAMPLE_CPM_GATE(UART3, true),
    EXAMPLE_CPM_GATE(SC_HASH, true),
    EXAMPLE_CPM_GATE(UART4, true),
    EXAMPLE_CPM_GATE(UART5, true),
    EXAMPLE_CPM_GATE(PDMA, false),
    EXAMPLE_CPM_GATE(UART6, true),
    EXAMPLE_CPM_GATE(LCD, true),
    EXAMPLE_CPM_GATE(MIPI_CSI, true),
    EXAMPLE_CPM_GATE(UART7, true),
    EXAMPLE_CPM_GATE(RSA, true),
    EXAMPLE_CPM_GATE(SSI1, true),
    EXAMPLE_CPM_GATE(TNPU, true),
    EXAMPLE_CPM_GATE(MIPI_DSI, true),
    EXAMPLE_CPM_GATE(CAN0, true),
    EXAMPLE_CPM_GATE(DTRNG, true),
    EXAMPLE_CPM_GATE(CAN1, true),
    EXAMPLE_CPM_GATE(CIM, true),
    EXAMPLE_CPM_GATE(MAC, true),
    EXAMPLE_CPM_GATE(AES, true),
    EXAMPLE_CPM_GATE(JPEG_DEC, true),
    EXAMPLE_CPM_GATE(TPC, true),
    EXAMPLE_CPM_GATE(SADC1, true),
    EXAMPLE_CPM_GATE(AHB1, false),
    EXAMPLE_CPM_GATE(SSI_SLV1, true),
    EXAMPLE_CPM_GATE(I2D, true),
    EXAMPLE_CPM_GATE(PWM, true),
    EXAMPLE_CPM_GATE(APB0, false),
    EXAMPLE_CPM_GATE(PWMA, true),
    EXAMPLE_CPM_GATE(IPU, true),
    EXAMPLE_CPM_GATE(SFC, false),
    EXAMPLE_CPM_GATE(PSRAM, false),
    EXAMPLE_CPM_GATE(OST, false),
    EXAMPLE_CPM_GATE(JPEG, true),
    EXAMPLE_CPM_GATE(MSCALER, true),
};

static void example_cpm_record(example_cpm_stats_t *stats, example_cpm_result_t result)
{
    stats->total++;

    if (result == EXAMPLE_CPM_RESULT_FAIL) {
        stats->fail++;
    } else if (result == EXAMPLE_CPM_RESULT_SKIP) {
        stats->skip++;
    } else {
        stats->pass++;
    }
}

typedef struct {
    bool valid;
    hal_cpm_id_t parent;
    uint32_t rate_hz;
    bool enabled;
} example_cpm_clk_saved_t;

typedef struct {
    bool valid;
    bool opened;
} example_cpm_gate_saved_t;

static example_cpm_clk_saved_t s_example_cpm_clk_saved[EXAMPLE_CPM_ARRAY_SIZE(s_example_cpm_clks)];
static example_cpm_gate_saved_t s_example_cpm_gate_saved[EXAMPLE_CPM_ARRAY_SIZE(s_example_cpm_gates)];

static void example_cpm_hold_window(void)
{
#if EXAMPLE_CPM_HOLD_LOOPS > 0
    /* Leave the configured state stable long enough to observe waveforms. */
    volatile uint32_t count = (uint32_t)EXAMPLE_CPM_HOLD_LOOPS;

    // im_log_set_level((im_log_level_t)IM_LOG_LEVEL_INFO);
    // IM_LOGI("CPM HAL example: ---- capture window begin (all cases applied) ----");
    while (count != 0U) {
        count--;
    }
    // IM_LOGI("CPM HAL example: ---- capture window end (restoring) ----");
    // im_log_set_level((im_log_level_t)EXAMPLE_CPM_LOG_LEVEL);
#endif
}

/* Save the original clock state, apply the case, and defer restore. */
static example_cpm_result_t example_cpm_apply_clk(const example_cpm_clk_case_t *test,
                                            example_cpm_clk_saved_t *saved)
{
    hal_cpm_id_t parent = HAL_CPM_ID_INVALID;
    uint32_t parent_rate_hz = 0U;
    uint32_t target_rate_hz = 0U;
    uint32_t actual_rate_hz = 0U;
    uint32_t divider = 0U;
    bool is_enabled = false;
    error_code_t ret;

    /* Save parent, rate, and enable state before changing the clock. */
    ret = hal_cpm_clk_get_parent(test->id, &saved->parent);
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(test->id, &saved->rate_hz);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_is_enabled(test->id, &saved->enabled);
    }
    saved->valid = (ret == IM_OK);
    if (!saved->valid) {
        IM_LOGE("CPM HAL example: %-16s save state failed ret=%d", test->name, (int)ret);
        return EXAMPLE_CPM_RESULT_FAIL;
    }

    /* A fixed parent such as UART/EXTAL may reject set_parent; keep the old parent. */
    if (test->use_mpll_parent) {
        parent = HAL_CPM_ID_CLK_MPLL;
        ret = hal_cpm_clk_set_parent(test->id, parent);
        if (ret == IM_ERR_UNSUPPORTED) {
            parent = saved->parent;
            ret = IM_OK;
            IM_LOGI("CPM HAL example: %-16s parent is fixed, keep %u", test->name,
                    (unsigned int)parent);
        }

        ret = (ret == IM_OK) ? hal_cpm_clk_get_rate_hz(parent, &parent_rate_hz) : ret;
        if ((ret == IM_OK) && (parent_rate_hz == 0U)) {
            ret = IM_ERR_NOT_READY;
        }
        if (ret != IM_OK) {
            IM_LOGE("CPM HAL example: %-16s read parent rate failed ret=%d", test->name, (int)ret);
            return EXAMPLE_CPM_RESULT_FAIL;
        }

        divider = (uint32_t)test->divider * (uint32_t)test->coefficient;
        target_rate_hz = (parent_rate_hz + divider - 1U) / divider;
    } else {
        target_rate_hz = test->rate_hz;
    }

    /* Program the rate, enable the clock, and read it back; restore is deferred. */
    ret = hal_cpm_clk_set_rate_hz(test->id, target_rate_hz);
    if (ret == IM_ERR_UNSUPPORTED) {
        IM_LOGI("CPM HAL example: %-16s skipped, rate %lu is not programmable", test->name,
                (unsigned long)target_rate_hz);
        return EXAMPLE_CPM_RESULT_SKIP;
    }

    ret = (ret == IM_OK) ? hal_cpm_clk_enable(test->id) : ret;
    if (ret == IM_OK) {
        ret = hal_cpm_clk_is_enabled(test->id, &is_enabled);
        if ((ret == IM_OK) && !is_enabled) {
            ret = IM_ERR_NOT_READY;
        }
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(test->id, &actual_rate_hz);
        if ((ret == IM_OK) && !actual_rate_hz) {
            ret = IM_ERR_NOT_READY;
        }
    }

    if (ret == IM_OK) {
        IM_LOGI("CPM HAL example: %-16s pass parent=%lu divider=%lu target=%lu actual=%lu",
                test->name, (unsigned long)parent_rate_hz, (unsigned long)divider,
                (unsigned long)target_rate_hz, (unsigned long)actual_rate_hz);
        return EXAMPLE_CPM_RESULT_PASS;
    }

    IM_LOGE("CPM HAL example: %-16s fail ret=%d target=%lu actual=%lu enabled=%u",
            test->name, (int)ret, (unsigned long)target_rate_hz,
            (unsigned long)actual_rate_hz, (unsigned int)is_enabled);

    return EXAMPLE_CPM_RESULT_FAIL;
}

/* Program a gate and verify the resulting state by read-back. */
static error_code_t example_cpm_gate_write(hal_cpm_id_t id, bool enable)
{
    bool actual = false;
    error_code_t ret = enable ? hal_cpm_clk_enable(id) : hal_cpm_clk_disable(id);

    if (ret == IM_OK) {
        ret = hal_cpm_clk_is_enabled(id, &actual);
        if ((ret == IM_OK) && (actual != enable)) {
            ret = IM_ERR_NOT_READY;
        }
    }

    return ret;
}

/* Save the original gate state, apply the case, and defer restore. */
static example_cpm_result_t example_cpm_apply_gate(const example_cpm_gate_case_t *test,
                                             example_cpm_gate_saved_t *saved)
{
    error_code_t ret = hal_cpm_clk_is_enabled(test->id, &saved->opened);

    saved->valid = (ret == IM_OK);
    if (!saved->valid) {
        IM_LOGE("CPM HAL example: %-18s save state failed ret=%d", test->name, (int)ret);
        return EXAMPLE_CPM_RESULT_FAIL;
    }

    /* Never open a critical gate that was initially closed. */
    if (!saved->opened && !test->close_allowed) {
        IM_LOGI("CPM HAL example: %-18s skipped, keep critical gate closed", test->name);
        return EXAMPLE_CPM_RESULT_SKIP;
    }

    /* A closable gate is opened, closed, then reopened for the capture window. */
    ret = example_cpm_gate_write(test->id, true);
    if ((ret == IM_OK) && test->close_allowed) {
        ret = example_cpm_gate_write(test->id, false);
        if (ret == IM_OK) {
            ret = example_cpm_gate_write(test->id, true);
        }
    }

    if (ret == IM_OK) {
        IM_LOGI("CPM HAL example: %-18s pass, %s", test->name,
                test->close_allowed ? "open/close, held open" : "open only");
        return EXAMPLE_CPM_RESULT_PASS;
    }

    IM_LOGE("CPM HAL example: %-18s fail ret=%d", test->name, (int)ret);
    return EXAMPLE_CPM_RESULT_FAIL;
}

/*
 * MSC needs its internal clock enabled before changing the CGU divider.
 * Save the original state here and restore it after the clock tree is restored.
 */
typedef struct {
    bool msc0_enabled;
    bool msc1_enabled;
} example_cpm_msc_state_t;

static void example_cpm_msc_clk_prepare(example_cpm_msc_state_t *state)
{
    state->msc0_enabled = ll_msc_is_internal_clock_enabled(MSC0);
    state->msc1_enabled = ll_msc_is_internal_clock_enabled(MSC1);

    ll_msc_internal_clock_enable(MSC0);
    ll_msc_internal_clock_enable(MSC1);

    IM_LOGI("CPM HAL example: MSC internal clock on (was msc0=%u msc1=%u)",
            (unsigned int)state->msc0_enabled,
            (unsigned int)state->msc1_enabled);
}

static void example_cpm_msc_clk_restore(const example_cpm_msc_state_t *state)
{
    if (!state->msc0_enabled) {
        ll_msc_internal_clock_disable(MSC0);
    }
    if (!state->msc1_enabled) {
        ll_msc_internal_clock_disable(MSC1);
    }
}

error_code_t example_cpm_hal_cgu_gate_run(void)
{
    example_cpm_stats_t clk_stats = {0};
    example_cpm_stats_t gate_stats = {0};
    uint32_t index;
    error_code_t ret;
    example_cpm_msc_state_t msc_state = {false, false};
    im_log_level_t saved_level;
    int fail_count;

    /* The log level is compile-time selected and restored before returning. */
    saved_level = im_log_get_level();

    IM_LOGI("CPM HAL example: start, critical cases %s",
            (EXAMPLE_CPM_TOGGLE_CRITICAL != 0U) ? "enabled" : "skipped");

    im_log_set_level((im_log_level_t)EXAMPLE_CPM_LOG_LEVEL);

    ret = hal_cpm_init();
    if (ret != IM_OK) {
        IM_LOGE("CPM HAL example: hal_cpm_init failed ret=%d", (int)ret);
        im_log_set_level(saved_level);
        return ret;
    }

    /*
     * Phase 1: apply every case after saving its original state. Each case
     * changes only its own parent/divider/enable settings; restore is deferred.
     */
    example_cpm_msc_clk_prepare(&msc_state);

    for (index = 0U; index < EXAMPLE_CPM_ARRAY_SIZE(s_example_cpm_clks); index++) {
        const example_cpm_clk_case_t *test = &s_example_cpm_clks[index];

        if (test->critical && (EXAMPLE_CPM_TOGGLE_CRITICAL == 0U)) {
            IM_LOGI("CPM HAL example: %-16s skipped (critical)", test->name);
            example_cpm_record(&clk_stats, EXAMPLE_CPM_RESULT_SKIP);
            continue;
        }

        example_cpm_record(&clk_stats,
                        example_cpm_apply_clk(test, &s_example_cpm_clk_saved[index]));
    }

    for (index = 0U; index < EXAMPLE_CPM_ARRAY_SIZE(s_example_cpm_gates); index++) {
        example_cpm_record(&gate_stats,
                        example_cpm_apply_gate(&s_example_cpm_gates[index],
                                            &s_example_cpm_gate_saved[index]));
    }

    /* Phase 2: hold the fully applied configuration for waveform capture. */
    example_cpm_hold_window();

    /* Phase 3: restore gates and clocks in reverse order. */
    for (index = EXAMPLE_CPM_ARRAY_SIZE(s_example_cpm_gates); index > 0U; index--) {
        const example_cpm_gate_case_t *test = &s_example_cpm_gates[index - 1U];

        if (!s_example_cpm_gate_saved[index - 1U].valid) {
            continue;
        }
        ret = example_cpm_gate_write(test->id, s_example_cpm_gate_saved[index - 1U].opened);
        if (ret != IM_OK) {
            IM_LOGE("CPM HAL example: %-18s restore failed ret=%d", test->name, (int)ret);
            example_cpm_record(&gate_stats, EXAMPLE_CPM_RESULT_FAIL);
        }
    }

    for (index = EXAMPLE_CPM_ARRAY_SIZE(s_example_cpm_clks); index > 0U; index--) {
        const example_cpm_clk_case_t *test = &s_example_cpm_clks[index - 1U];
        const example_cpm_clk_saved_t *saved = &s_example_cpm_clk_saved[index - 1U];

        if (!saved->valid) {
            continue;
        }

        /* A fixed parent or rate may legitimately return IM_ERR_UNSUPPORTED. */
        ret = hal_cpm_clk_set_parent(test->id, saved->parent);
        if (ret == IM_ERR_UNSUPPORTED) {
            ret = IM_OK;
        }
        if ((ret == IM_OK) && (saved->rate_hz != 0U)) {
            ret = hal_cpm_clk_set_rate_hz(test->id, saved->rate_hz);
            if (ret == IM_ERR_UNSUPPORTED) {
                ret = IM_OK;
            }
        }
        if (ret == IM_OK) {
            ret = saved->enabled ? hal_cpm_clk_enable(test->id)
                                 : hal_cpm_clk_disable(test->id);
        }
        if (ret != IM_OK) {
            IM_LOGE("CPM HAL example: %-16s restore failed ret=%d", test->name, (int)ret);
            example_cpm_record(&clk_stats, EXAMPLE_CPM_RESULT_FAIL);
        }
    }

    example_cpm_msc_clk_restore(&msc_state);

    im_log_set_level(saved_level);

    EXAMPLE_CPM_LOG_STATS("clk", clk_stats);
    EXAMPLE_CPM_LOG_STATS("gate", gate_stats);

#if CONFIG_CPM_ENABLE_DEBUG_HELPERS
    /* The dump is emitted only when the SDK and CPM debug helpers are enabled. */
    hal_cpm_dump_clock_info();
#endif

    if ((clk_stats.fail == 0U) && (gate_stats.fail == 0U)) {
        IM_LOGI("CPM HAL example: all cases passed");
        fail_count = 0;
    } else {
        fail_count = (int)(clk_stats.fail + gate_stats.fail);
        IM_LOGE("CPM HAL example: %lu case(s) failed",
                (unsigned long)fail_count);
    }

    return (fail_count == 0) ? IM_OK : IM_ERR_NOT_READY;
}
