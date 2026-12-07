/**
 * @file hal_cpm.h
 * @brief G32S10 CPM HAL clock and gate APIs.
 */
#ifndef HAL_CPM_H
#define HAL_CPM_H

#include "im_config.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Public CPM clock and gate resource identifiers.
 *
 * Clock ids occupy the range [0, HAL_CPM_ID_CLK_COUNT), split into base,
 * PLL, CGU, and I2S CGU sub-ranges. HAL_CPM_ID_CLK_NONE is a pseudo parent
 * id for muxes that support no clock output. Gate ids start at
 * HAL_CPM_ID_GATE_BASE and are also controlled through hal_cpm_clk_enable(),
 * hal_cpm_clk_disable(), and hal_cpm_clk_is_enabled().
 */
typedef enum {
    HAL_CPM_ID_CLK_BASE_BEGIN = 0,

    /* External, generated, main, and AON-selected clocks. */
    HAL_CPM_ID_CLK_EXTAL = HAL_CPM_ID_CLK_BASE_BEGIN,
    HAL_CPM_ID_CLK_ROSC2,
    HAL_CPM_ID_CLK_SCLK_A,
    HAL_CPM_ID_CLK_CCLK,
    HAL_CPM_ID_CLK_L2CLK,
    HAL_CPM_ID_CLK_H1CLK,
    HAL_CPM_ID_CLK_H2CLK,
    HAL_CPM_ID_CLK_PCLK,
    HAL_CPM_ID_CLK_HMCLK,
    HAL_CPM_ID_CLK_PMCLK,
    HAL_CPM_ID_CLK_CPU_V0,
    HAL_CPM_ID_CLK_LPCLK,
    HAL_CPM_ID_CLK_RTCLK,
    HAL_CPM_ID_CLK_BASE_END,

    HAL_CPM_ID_CLK_PLL_BEGIN = HAL_CPM_ID_CLK_BASE_END,

    /* PLL clocks. */
    HAL_CPM_ID_CLK_APLL = HAL_CPM_ID_CLK_PLL_BEGIN,
    HAL_CPM_ID_CLK_MPLL,
    HAL_CPM_ID_CLK_APLL_DIV8,
    HAL_CPM_ID_CLK_PLL_END,

    HAL_CPM_ID_CLK_CGU_BEGIN = HAL_CPM_ID_CLK_PLL_END,

    /* CGU clocks. */
    HAL_CPM_ID_CLK_CGU_PSRAM = HAL_CPM_ID_CLK_CGU_BEGIN,
    HAL_CPM_ID_CLK_CGU_RSA,
    HAL_CPM_ID_CLK_CGU_UART,
    HAL_CPM_ID_CLK_CGU_LP_UART,
    HAL_CPM_ID_CLK_CGU_MAC,
    HAL_CPM_ID_CLK_CGU_MAC_PTP,
    HAL_CPM_ID_CLK_CGU_SFC,
    HAL_CPM_ID_CLK_CGU_PWM,
    HAL_CPM_ID_CLK_CGU_PWMA,
    HAL_CPM_ID_CLK_CGU_SSI0,
    HAL_CPM_ID_CLK_CGU_SSI1,
    HAL_CPM_ID_CLK_CGU_SSI_SLV0,
    HAL_CPM_ID_CLK_CGU_SSI_SLV1,
    HAL_CPM_ID_CLK_CGU_LCD,
    HAL_CPM_ID_CLK_CGU_MSC0,
    HAL_CPM_ID_CLK_CGU_MSC1,
    HAL_CPM_ID_CLK_CGU_TPC,
    HAL_CPM_ID_CLK_CGU_CIM0,
    HAL_CPM_ID_CLK_CGU_CIM1,
    HAL_CPM_ID_CLK_CGU_CAN0,
    HAL_CPM_ID_CLK_CGU_CAN1,
    HAL_CPM_ID_CLK_CGU_SADC0,
    HAL_CPM_ID_CLK_CGU_SADC1,
    HAL_CPM_ID_CLK_CGU_JPEG,
    HAL_CPM_ID_CLK_CGU_MSCALER,
    HAL_CPM_ID_CLK_CGU_ISPM,
    HAL_CPM_ID_CLK_CGU_END,

    HAL_CPM_ID_CLK_I2S_CGU_BEGIN = HAL_CPM_ID_CLK_CGU_END,

    /* I2S CGU clocks. */
    HAL_CPM_ID_CLK_CGU_I2S_TX = HAL_CPM_ID_CLK_I2S_CGU_BEGIN,
    HAL_CPM_ID_CLK_CGU_I2S_RX,
    HAL_CPM_ID_CLK_I2S_CGU_END,
    HAL_CPM_ID_CLK_COUNT = HAL_CPM_ID_CLK_I2S_CGU_END,

    /** Base value for gate ids. */
    HAL_CPM_ID_GATE_BASE = 0x1000U,
    HAL_CPM_ID_GATE_LP = HAL_CPM_ID_GATE_BASE,
    HAL_CPM_ID_GATE_CPU_V0 = HAL_CPM_ID_GATE_LP + 0,
    HAL_CPM_ID_GATE_AHB_MCU = HAL_CPM_ID_GATE_LP + 1,
    HAL_CPM_ID_GATE_APB_MCU = HAL_CPM_ID_GATE_LP + 2,
    HAL_CPM_ID_GATE_DMA = HAL_CPM_ID_GATE_LP + 3,
    HAL_CPM_ID_GATE_WDT = HAL_CPM_ID_GATE_LP + 4,
    HAL_CPM_ID_GATE_UART0 = HAL_CPM_ID_GATE_LP + 5,
    HAL_CPM_ID_GATE_UART1 = HAL_CPM_ID_GATE_LP + 6,
    HAL_CPM_ID_GATE_SMB0 = HAL_CPM_ID_GATE_LP + 7,
    HAL_CPM_ID_GATE_SSI0 = HAL_CPM_ID_GATE_LP + 8,
    HAL_CPM_ID_GATE_SSI_SLV0 = HAL_CPM_ID_GATE_LP + 9,
    HAL_CPM_ID_GATE_AIC = HAL_CPM_ID_GATE_LP + 10,
    HAL_CPM_ID_GATE_ROSC_HP = HAL_CPM_ID_GATE_LP + 11,

    HAL_CPM_ID_GATE_HP0 = HAL_CPM_ID_GATE_BASE + 32,
    HAL_CPM_ID_GATE_NEMC = HAL_CPM_ID_GATE_HP0 + 0,
    HAL_CPM_ID_GATE_EFUSE = HAL_CPM_ID_GATE_HP0 + 1,
    HAL_CPM_ID_GATE_OTG = HAL_CPM_ID_GATE_HP0 + 2,
    HAL_CPM_ID_GATE_MSC0 = HAL_CPM_ID_GATE_HP0 + 3,
    HAL_CPM_ID_GATE_MSC1 = HAL_CPM_ID_GATE_HP0 + 4,
    HAL_CPM_ID_GATE_LP_EXCLK = HAL_CPM_ID_GATE_HP0 + 5,
    HAL_CPM_ID_GATE_SMB1 = HAL_CPM_ID_GATE_HP0 + 7,
    HAL_CPM_ID_GATE_SMB2 = HAL_CPM_ID_GATE_HP0 + 8,
    HAL_CPM_ID_GATE_SADC0 = HAL_CPM_ID_GATE_HP0 + 10,
    HAL_CPM_ID_GATE_TCU = HAL_CPM_ID_GATE_HP0 + 12,
    HAL_CPM_ID_GATE_UART2 = HAL_CPM_ID_GATE_HP0 + 13,
    HAL_CPM_ID_GATE_UART3 = HAL_CPM_ID_GATE_HP0 + 14,
    HAL_CPM_ID_GATE_SC_HASH = HAL_CPM_ID_GATE_HP0 + 15,
    HAL_CPM_ID_GATE_UART4 = HAL_CPM_ID_GATE_HP0 + 16,
    HAL_CPM_ID_GATE_UART5 = HAL_CPM_ID_GATE_HP0 + 17,
    HAL_CPM_ID_GATE_PDMA = HAL_CPM_ID_GATE_HP0 + 18,
    HAL_CPM_ID_GATE_UART6 = HAL_CPM_ID_GATE_HP0 + 19,
    HAL_CPM_ID_GATE_LCD = HAL_CPM_ID_GATE_HP0 + 20,
    HAL_CPM_ID_GATE_MIPI_CSI = HAL_CPM_ID_GATE_HP0 + 21,
    HAL_CPM_ID_GATE_UART7 = HAL_CPM_ID_GATE_HP0 + 22,
    HAL_CPM_ID_GATE_RSA = HAL_CPM_ID_GATE_HP0 + 23,
    HAL_CPM_ID_GATE_SSI1 = HAL_CPM_ID_GATE_HP0 + 24,
    HAL_CPM_ID_GATE_TNPU = HAL_CPM_ID_GATE_HP0 + 26,
    HAL_CPM_ID_GATE_MIPI_DSI = HAL_CPM_ID_GATE_HP0 + 27,
    HAL_CPM_ID_GATE_CAN0 = HAL_CPM_ID_GATE_HP0 + 28,
    HAL_CPM_ID_GATE_DTRNG = HAL_CPM_ID_GATE_HP0 + 29,
    HAL_CPM_ID_GATE_CAN1 = HAL_CPM_ID_GATE_HP0 + 30,
    HAL_CPM_ID_GATE_CIM = HAL_CPM_ID_GATE_HP0 + 31,

    HAL_CPM_ID_GATE_HP1 = HAL_CPM_ID_GATE_BASE + 64,
    HAL_CPM_ID_GATE_MAC = HAL_CPM_ID_GATE_HP1 + 0,
    HAL_CPM_ID_GATE_AES = HAL_CPM_ID_GATE_HP1 + 1,
    HAL_CPM_ID_GATE_JPEG_DEC = HAL_CPM_ID_GATE_HP1 + 2,
    HAL_CPM_ID_GATE_TPC = HAL_CPM_ID_GATE_HP1 + 3,
    HAL_CPM_ID_GATE_SADC1 = HAL_CPM_ID_GATE_HP1 + 4,
    HAL_CPM_ID_GATE_AHB1 = HAL_CPM_ID_GATE_HP1 + 6,
    HAL_CPM_ID_GATE_SSI_SLV1 = HAL_CPM_ID_GATE_HP1 + 7,
    HAL_CPM_ID_GATE_I2D = HAL_CPM_ID_GATE_HP1 + 8,
    HAL_CPM_ID_GATE_PWM = HAL_CPM_ID_GATE_HP1 + 9,
    HAL_CPM_ID_GATE_APB0 = HAL_CPM_ID_GATE_HP1 + 10,
    HAL_CPM_ID_GATE_PWMA = HAL_CPM_ID_GATE_HP1 + 11,
    HAL_CPM_ID_GATE_IPU = HAL_CPM_ID_GATE_HP1 + 12,
    HAL_CPM_ID_GATE_SFC = HAL_CPM_ID_GATE_HP1 + 14,
    HAL_CPM_ID_GATE_PSRAM = HAL_CPM_ID_GATE_HP1 + 15,
    HAL_CPM_ID_GATE_OST = HAL_CPM_ID_GATE_HP1 + 18,
    HAL_CPM_ID_GATE_JPEG = HAL_CPM_ID_GATE_HP1 + 19,
    HAL_CPM_ID_GATE_MSCALER = HAL_CPM_ID_GATE_HP1 + 20,
    /** One-past-the-end value for gate id range checks. */
    HAL_CPM_ID_GATE_END = HAL_CPM_ID_GATE_HP1 + 32U,

    /** Pseudo parent id for muxes that support no clock output. */
    HAL_CPM_ID_CLK_NONE = 0xFFFEU,

    /** Invalid CPM resource identifier. */
    HAL_CPM_ID_INVALID = 0xFFFFU,
} hal_cpm_id_t;

/**
 * @brief Initialize CPM HAL state from the current hardware clock tree.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_cpm_init(void);

/**
 * @brief Enable a CPM clock or open a CPM gate.
 * @param id Clock id or gate id.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_cpm_clk_enable(hal_cpm_id_t id);

/**
 * @brief Disable a CPM clock or close a CPM gate.
 * @param id Clock id or gate id.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_cpm_clk_disable(hal_cpm_id_t id);

/**
 * @brief Query whether a CPM clock is enabled or a CPM gate is open.
 * @param id Clock id or gate id.
 * @param is_enabled_out Output enable state. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note UART and LP_UART share one physical enable bit and report the same state.
 */
error_code_t hal_cpm_clk_is_enabled(hal_cpm_id_t id, bool *is_enabled_out);

/**
 * @brief Read the cached rate of a CPM clock.
 * @param id Clock id. Gate ids are not valid for rate queries.
 * @param rate_hz_out Output clock rate in Hz. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note LP_UART reports its effective rate, including the LPCLK bypass path.
 */
error_code_t hal_cpm_clk_get_rate_hz(hal_cpm_id_t id, uint32_t *rate_hz_out);

/**
 * @brief Request a CPM clock rate.
 * @param id Clock id. Gate ids are not valid for rate programming.
 * @param rate_hz Requested clock rate in Hz.
 * @return IM_OK on success, otherwise an error code.
 * @note UART and LP_UART share uartcdr when LP_UART is not on LPCLK; a
 *       successful update refreshes both cached rates.
 */
error_code_t hal_cpm_clk_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz);

/**
 * @brief Read the parent clock id of a CPM clock.
 * @param id Clock id. Gate ids do not have a parent clock.
 * @param parent_id_out Output parent clock id. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note LP_UART reports LPCLK when the LPCLK bypass is selected.
 */
error_code_t hal_cpm_clk_get_parent(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out);

/**
 * @brief Select the parent clock of a CPM clock.
 * @param id Clock id. Gate ids do not have a parent clock.
 * @param parent_id Parent clock id.
 * @return IM_OK on success, otherwise an error code.
 * @note LP_UART accepts LPCLK in addition to the shared uartcdr sources.
 *       A successful update refreshes both UART and LP_UART caches.
 */
error_code_t hal_cpm_clk_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id);

/**
 * @brief Calibrate the ROSC2 oscillator against the on-chip trim table.
 *
 * @note Selects the 24 MHz nominal setting, then measures the trim counter and
 *       writes ROSC2_TRIM until the applied trim matches the table entry for
 *       the measured count. The ROSC2 output frequency changes as a side
 *       effect, because the measurement runs at that setting.
 * @note Blocking: after a fixed 100 us busy-wait for the new frequency select,
 *       the measurement runs up to eight rounds, each holding TRIM_COUNT_EN low
 *       for 200 us and polling TRIMS for a ~1 ms counting window. Budget a few
 *       milliseconds per call and up to ~10 ms in the worst case; the delays
 *       spin and do not yield to the scheduler, so call this from task context
 *       only and never from interrupt context or other latency-sensitive
 *       paths.
 * @return IM_OK on success, IM_ERR_TIMEOUT when a measurement round does not
 *         settle, otherwise an error code.
 */
error_code_t hal_cpm_rosc2_trim(void);

typedef struct {
    uint32_t id;
    const char *name;
    const char *parent;
    bool enabled;
    bool gate_present;
    bool gate_enabled;
    bool busy;
    uint32_t enable_count;
    uint32_t rate_hz;
    uint32_t div_num;
    uint32_t div_den;
} hal_cpm_clk_info_t;

error_code_t hal_cpm_clk_get_count(uint32_t *count_out);
error_code_t hal_cpm_clk_get_info(uint32_t id, hal_cpm_clk_info_t *info_out);

/**
 * @brief Descriptor of one chip clock-gate control register.
 *
 * The gate-register set is chip specific: a part may expose fewer registers
 * and their addresses differ. Consumers enumerate descriptors with
 * hal_cpm_clk_get_gate_reg_count()/hal_cpm_clk_get_gate_reg_info() instead of
 * assuming a fixed LPCLKGR/HPCLKGR0/HPCLKGR1 layout.
 */
typedef struct {
    /** Register name, for example "AON_LPCLKGR". */
    const char *name;
    /** Absolute register address. */
    uintptr_t address;
    /** Current register value. */
    uint32_t value;
} hal_cpm_gate_reg_info_t;

/** @brief Number of clock-gate control registers exposed by this chip. */
error_code_t hal_cpm_clk_get_gate_reg_count(uint32_t *count_out);

/**
 * @brief Read one clock-gate control register descriptor.
 * @param index Register index in the range [0, count).
 * @param info_out Receives the register descriptor.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_cpm_clk_get_gate_reg_info(uint32_t index,
                                           hal_cpm_gate_reg_info_t *info_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_CPM_H */
