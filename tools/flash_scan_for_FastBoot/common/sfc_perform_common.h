/**
 * @file sfc_perform_common.h
 * @brief Shared transfer-size tiers and measured bandwidth conversion (MB/s).
 *        Shared by the NOR and NAND performance applications.
 *
 * Change the requested clock in only one place: SFC_CLOCK_REPORT_DEV_CLK_HZ above.
 *   - Real silicon: set the target sfc_dev_clk (for example, 100 MHz). The scan application
 *     writes this value to CPM once at startup. Set it to 0 to leave the clock
 *     configured by the board or boot code unchanged.
 *   - FPGA (where CPM is a stub and cannot be programmed): this value is only
 *     descriptive and must match the clock plan (40 MHz by default on image8).
 *   - After changing the clock, the scanner reads back the CPM parent, divider,
 *     and FLASH SCLK and logs the actual values. Use an oscilloscope to verify
 *     the SFC_CLK pin waveform independently.
 *
 * This header contains only static inline functions. Board settings are queried
 * through im_sfc_device_config_get(); the header does not depend directly on a BSP.
 */

#ifndef SFC_PERFORM_COMMON_H
#define SFC_PERFORM_COMMON_H

#include <stdbool.h>
#include <stdint.h>

#include <base.h>
#include <hal_cpm.h>
#include <im_log.h>
#include <im_sfc.h>
#include <im_sfc_device.h>
#include <ll_cpm.h>

/**
 * @brief Apply the selected board's SFC timing to a local middleware config.
 *
 * The performance applications drive im_sfc directly so they can own the controller
 * and time im_sfc_direct_transfer() themselves. They query the configuration
 * already registered by the selected BSP and use the same board timing as the
 * normal im_sfc_device_start() path.
 */
static inline error_code_t sfc_perform_apply_board_timing(im_sfc_config_t *config)
{
    im_sfc_device_config_t device_config;
    error_code_t ret;

    ret = im_sfc_device_config_get(IM_SFC_DEVICE_ID_DEFAULT, &device_config);
    if (ret != IM_OK) {
        return ret;
    }

    config->device_config.sample_delay = device_config.board.sample_delay_init;
    config->device_config.ce_inactive_level =
        device_config.board.ce_inactive_level;
    config->device_config.hold_inactive_level =
        device_config.board.hold_inactive_level;
    config->device_config.wp_inactive_level =
        device_config.board.wp_inactive_level;

    return IM_OK;
}

/**
 * @brief The only clock setting: this run's SFC sfc_dev_clk (SFC module clock).
 *
 * Set this macro to the desired frequency (FLASH pin SCLK = this value / 2
 * when ORI_SEL=1):
 *
 *   - Real silicon (CONFIG_CPM_ENABLE_STUB=n):
 *       Nonzero: at startup, call hal_cpm_clk_set_rate_hz() to request this
 *                sfc_dev_clk. NOR sets it directly; NAND uses the default
 *                frequency in im_sfc_init(). FLASH SCLK is half this value;
 *                use an oscilloscope to verify SFC_CLK.
 *       Zero: leave the clock configured by the board or boot code unchanged.
 *       Example: set 100 MHz here to request a 50 MHz FLASH SCLK.
 *   - FPGA (CPM is a stub and cannot be programmed; the FPGA CLKGEN output is
 *     fixed by SFC_CDR[9:8]): this value is descriptive only and must match the
 *     clock plan or the log will be inaccurate. For image8, S2CCLK_3 is 50 MHz
 *     and SFC_CDR[9:8] (sfc_ori_sel) defaults to 01, giving a 40 MHz sfc_dev_clk
 *     and a 20 MHz FLASH SCLK (40 / 2).
 */
#ifndef SFC_CLOCK_REPORT_DEV_CLK_HZ
#if defined(CONFIG_BOARD_FPGA_IMAGE8) && (CONFIG_BOARD_FPGA_IMAGE8 == 1)
#define SFC_CLOCK_REPORT_DEV_CLK_HZ (40U * 1000000U)
#else
/* Default real-silicon point: 250 MHz sfc_dev_clk -> 125 MHz FLASH SCLK.
 * The prepended SPL fixes MPLL at 1000 MHz; CPM divides it by 4 to get 250 MHz.
 * To request 266 MHz, override this through the CMake cache. The parent
 * selector will use SCLK_A (APLL 800 MHz / 3, about 266.67 MHz) rather than
 * rounding down from the 1000 MHz MPLL. */
#define SFC_CLOCK_REPORT_DEV_CLK_HZ (250U * 1000000U)
#endif
#endif

/**
 * @brief Return the requested sfc_dev_clk for CPM (0 means do not write it).
 * @note The FPGA stub CPM cannot be programmed, so return 0 and preserve the
 *       FPGA clock. On real silicon, callers program nonzero requests with
 *       hal_cpm_clk_set_rate_hz() or im_sfc's clock.default_rate_hz.
 */
static inline uint32_t sfc_clock_report_request_rate(void)
{
#if defined(CONFIG_CPM_ENABLE_STUB) && (CONFIG_CPM_ENABLE_STUB == 1)
    return 0U;
#else
    return (uint32_t)SFC_CLOCK_REPORT_DEV_CLK_HZ;
#endif
}

/* ==========================================================================
 * SFC clock source selection (used by the legacy NOR performance routine;
 * applies only to real CPM).
 * ========================================================================== */

/**
 * @brief Select the SFC clock source whose divided rate is closest to the request
 *        (MPLL or SCLK_A).
 * @param clock_id   SFC CGU clock ID (hal_sfc_default_clock.clock_id).
 * @param request_hz Requested sfc_dev_clk (nonzero).
 * @return Source ID; HAL_CPM_ID_CLK_NONE preserves the current source when CPM
 *         is stubbed or neither source rate can be read.
 * @note The source determines which rates can be reached: MPLL is fixed at
 *       1000 MHz by the prepended SPL and provides 1000 / N (1000/500/250/...);
 *       SCLK_A (APLL 800 MHz) provides 800 / N (400/266.67/...). This selects
 *       the source with the smallest error and preserves the current source on ties.
 */
static inline hal_cpm_id_t sfc_clock_report_pick_parent(hal_cpm_id_t clock_id,
                                                        uint32_t request_hz)
{
#if defined(CONFIG_CPM_ENABLE_STUB) && (CONFIG_CPM_ENABLE_STUB == 1)
    (void)clock_id;
    (void)request_hz;
    return HAL_CPM_ID_CLK_NONE;
#else
    const hal_cpm_id_t candidates[2] = {
        HAL_CPM_ID_CLK_SCLK_A,
        HAL_CPM_ID_CLK_MPLL,
    };
    hal_cpm_id_t current = HAL_CPM_ID_CLK_NONE;
    hal_cpm_id_t best = HAL_CPM_ID_CLK_NONE;
    uint32_t best_diff = 0U;
    uint32_t index;

    if (request_hz == 0U) {
        return HAL_CPM_ID_CLK_NONE;
    }

    (void)hal_cpm_clk_get_parent(clock_id, &current);

    for (index = 0U; index < 2U; ++index) {
        uint32_t parent_hz = 0U;
        uint32_t divider;
        uint32_t diff;

        if (hal_cpm_clk_get_rate_hz(candidates[index], &parent_hz) != IM_OK) {
            continue;
        }
        if (parent_hz == 0U) {
            continue;
        }

        /* The hardware divider rounds down and is 8 bits wide (maximum 256). */
        divider = (parent_hz + request_hz - 1U) / request_hz;
        if ((divider == 0U) || (divider > 256U)) {
            continue;
        }

        parent_hz /= divider;
        diff = (parent_hz >= request_hz) ? (parent_hz - request_hz)
                                         : (request_hz - parent_hz);

        if ((best == HAL_CPM_ID_CLK_NONE) || (diff < best_diff) ||
            ((diff == best_diff) && (candidates[index] == current))) {
            best = candidates[index];
            best_diff = diff;
        }
    }

    return best;
#endif
}

/**
 * @brief Return a short clock-source name for logging.
 */
static inline const char *sfc_clock_report_parent_name(hal_cpm_id_t parent_id)
{
    switch (parent_id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        return "sclk_a";
    case HAL_CPM_ID_CLK_MPLL:
        return "mpll";
    case HAL_CPM_ID_CLK_EXTAL:
        return "extal";
    default:
        return "?";
    }
}

/* ==========================================================================
 * Data-size tiers for the NOR and NAND performance applications.
 * ========================================================================== */

/* Four data sizes: 4KB / 8KB / 16KB / 32KB. Each case and size is timed and its
 * rate printed separately to show how larger transfers amortize fixed overhead. */
#define SFC_PERFORM_SIZE_4K           (4096U)
#define SFC_PERFORM_SIZE_8K           (8192U)
#define SFC_PERFORM_SIZE_16K          (16384U)
#define SFC_PERFORM_SIZE_32K          (32768U)
/* Allocate pattern and data buffers using the largest tier. */
#define SFC_PERFORM_SIZE_MAX          (SFC_PERFORM_SIZE_32K)

static const uint32_t sfc_perform_sizes[] = {
    SFC_PERFORM_SIZE_4K,
    SFC_PERFORM_SIZE_8K,
    SFC_PERFORM_SIZE_16K,
    SFC_PERFORM_SIZE_32K,
};

#define SFC_PERFORM_SIZE_COUNT \
    (sizeof(sfc_perform_sizes) / sizeof(sfc_perform_sizes[0]))

/* Total bytes timed for each case and data size. Smaller tiers use more rounds
 * so the total byte count remains constant and results can be compared across
 * tiers and between single-line and quad-line transfers. */
#define SFC_PERFORM_BUDGET_BYTES      (262144U)

/**
 * @brief Convert measured data to bandwidth in decimal MB/s (1 MB = 1e6 bytes).
 * @param bytes      Number of bytes transferred during the timed interval.
 * @param elapsed_us Timed interval in microseconds (delta from sys_time_get_us()).
 * @return Bandwidth multiplied by 100 (hundredths of MB/s) for printing two
 *         decimal places using integer formatting.
 * @note Both cases share this conversion to avoid inconsistent scales:
 *         MB/s = bytes / elapsed_us
 *       Bytes and microseconds cancel the 1e6 conversion factor.
 */
static inline uint32_t sfc_perform_mbps_x100(uint64_t bytes,
                                             uint64_t elapsed_us)
{
    if (elapsed_us == 0ULL) {
        return 0U;
    }

    return (uint32_t)((bytes * 100ULL) / elapsed_us);
}

#endif /* SFC_PERFORM_COMMON_H */
