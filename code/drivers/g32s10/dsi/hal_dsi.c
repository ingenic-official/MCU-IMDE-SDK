/**
 * @file hal_dsi.c
 * @brief HAL implementation for the G32S10 MIPI DSI host and D-PHY TX.
 */
#include "hal_dsi.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "ll_dphy_tx.h"
#include "ll_dsi.h"

#define DSI_MIN_LANE_COUNT      1U
#define DSI_MAX_LANE_COUNT      2U
#define DSI_MAX_DPHY_FBDIV      0x1FFU
#define DSI_TIMEOUT_CLK_MAX     0x80U
#define DSI_TIMEOUT_COUNT_MAX   0xFFFFU
#define DSI_ESCAPE_CLK_LIMIT_HZ 20000000U
#define DSI_TX_ESC_CLK_DIV_MIN  2U
#define DSI_TX_ESC_CLK_DIV_MAX  0xFFU
#define DSI_VCID_MAX            3U
#define DSI_ULPM_TIMEOUT_US     1000U
#define DSI_PHY_LOCK_TIMEOUT_US 1000U
/** Upper bound for the PLL to lock after its reset is released. */
#define DSI_PHY_PLL_LOCK_TIMEOUT_US 100000U

#ifndef CONFIG_DSI_DPHY_PN_SWAP_CLK
#define CONFIG_DSI_DPHY_PN_SWAP_CLK 0
#endif
#ifndef CONFIG_DSI_DPHY_PN_SWAP_DATA0
#define CONFIG_DSI_DPHY_PN_SWAP_DATA0 0
#endif
#ifndef CONFIG_DSI_DPHY_PN_SWAP_DATA1
#define CONFIG_DSI_DPHY_PN_SWAP_DATA1 0
#endif

typedef struct {
    dsi_regs_t *dsix;
    dphy_tx_regs_t *phyx;
    uint32_t byte_clock_hz;
    uint32_t command_delay_us;
    uint8_t tx_escape_clk_div;
    uint8_t lane_count;
    bool initialized;
    bool ttl_mode_active;
} dsi_state_t;

static dsi_state_t s_dsi_state;

typedef struct {
    uint32_t freq_low_mhz;
    uint32_t freq_high_mhz;
    uint8_t value;
} dphy_timing_entry_t;

static const dphy_timing_entry_t s_hs_tlpx_table[] = {
    {80U, 110U, 0x02U},   {110U, 300U, 0x02U},  {300U, 600U, 0x03U},
    {600U, 1000U, 0x05U}, {1000U, 1200U, 0x06U}, {1200U, 1400U, 0x09U},
    {1400U, 1600U, 0x0DU}, {1600U, 1800U, 0x0EU}, {1800U, 2000U, 0x11U},
    {2000U, 2400U, 0x13U}, {2400U, 2500U, 0x15U},
};

static const dphy_timing_entry_t s_ths_prepare_table[] = {
    {80U, 300U, 0x7FU},   {300U, 400U, 0x7EU},  {400U, 500U, 0x7CU},
    {500U, 600U, 0x70U},  {600U, 700U, 0x40U},  {700U, 800U, 0x02U},
    {800U, 1000U, 0x08U}, {1000U, 1400U, 0x03U}, {1400U, 1600U, 0x42U},
    {1600U, 1800U, 0x47U}, {1800U, 2000U, 0x64U}, {2000U, 2200U, 0x64U},
    {2200U, 2400U, 0x33U}, {2400U, 2500U, 0x54U},
};

static const dphy_timing_entry_t s_ths_trail_table[] = {
    {80U, 110U, 0x02U},   {110U, 150U, 0x02U}, {150U, 200U, 0x02U},
    {200U, 250U, 0x04U},   {250U, 300U, 0x04U}, {300U, 400U, 0x04U},
    {400U, 500U, 0x08U},   {500U, 600U, 0x10U}, {600U, 700U, 0x30U},
    {700U, 800U, 0x30U},   {800U, 1000U, 0x30U}, {1000U, 1200U, 0x0FU},
    {1200U, 1400U, 0x0FU}, {1400U, 1600U, 0x0FU}, {1600U, 1800U, 0x0FU},
    {1800U, 2000U, 0x0BU}, {2000U, 2200U, 0x0BU}, {2200U, 2400U, 0x6AU},
    {2400U, 2500U, 0x6AU},
};

static const dphy_timing_entry_t s_clklane_ths_zero_table[] = {
    {80U, 110U, 0x16U},   {110U, 150U, 0x16U}, {150U, 200U, 0x17U},
    {200U, 250U, 0x17U},   {250U, 300U, 0x18U}, {300U, 400U, 0x19U},
    {400U, 500U, 0x1BU},   {500U, 600U, 0x1DU}, {600U, 700U, 0x1EU},
    {700U, 800U, 0x1FU},   {800U, 1000U, 0x20U}, {1000U, 1200U, 0x32U},
    {1200U, 1400U, 0x32U}, {1400U, 1600U, 0x36U}, {1600U, 1800U, 0x7AU},
    {1800U, 2000U, 0x7AU}, {2000U, 2200U, 0x7EU}, {2200U, 2400U, 0x7FU},
    {2400U, 2500U, 0x7FU},
};

static const dphy_timing_entry_t s_datalane_ths_zero_table[] = {
    {80U, 110U, 0x02U},   {110U, 150U, 0x03U}, {150U, 200U, 0x04U},
    {200U, 250U, 0x05U},   {250U, 300U, 0x06U}, {300U, 400U, 0x07U},
    {400U, 500U, 0x07U},   {500U, 600U, 0x08U}, {600U, 700U, 0x08U},
    {700U, 800U, 0x09U},   {800U, 1000U, 0x09U}, {1000U, 1200U, 0x14U},
    {1200U, 1400U, 0x14U}, {1400U, 1600U, 0x0EU}, {1600U, 1800U, 0x0EU},
    {1800U, 2000U, 0x0EU}, {2000U, 2200U, 0x15U}, {2200U, 2400U, 0x15U},
    {2400U, 2500U, 0x15U},
};

static bool dsi_panel_is_valid(const lcd_panel_t *panel)
{
    if (panel == NULL) {
        return false;
    }
    if (panel->interface != LCD_PANEL_IF_DSI) {
        return false;
    }
    if (panel->timing.hactive == 0U) {
        return false;
    }
    if (panel->timing.vactive == 0U) {
        return false;
    }
    if ((panel->dsi.lane_count < DSI_MIN_LANE_COUNT) ||
        (panel->dsi.lane_count > DSI_MAX_LANE_COUNT)) {
        return false;
    }
    if (panel->dsi.color_coding > LCD_PANEL_DSI_COLOR_24BIT) {
        return false;
    }
    if (panel->dsi.video_mode > LCD_PANEL_DSI_VIDEO_BURST_SYNC_PULSES) {
        return false;
    }
    if (panel->dsi.clk_mode > LCD_PANEL_DSI_CLK_NON_CONTINUOUS) {
        return false;
    }
    return true;
}

static uint32_t dsi_color_coding_bpp(lcd_panel_dsi_color_coding_t color_coding)
{
    switch (color_coding) {
    case LCD_PANEL_DSI_COLOR_16BIT_CONFIG1:
    case LCD_PANEL_DSI_COLOR_16BIT_CONFIG2:
    case LCD_PANEL_DSI_COLOR_16BIT_CONFIG3:
        return 16U;
    case LCD_PANEL_DSI_COLOR_18BIT_CONFIG1:
    case LCD_PANEL_DSI_COLOR_18BIT_CONFIG2:
        return 18U;
    case LCD_PANEL_DSI_COLOR_24BIT:
        return 24U;
    default:
        return 0U;
    }
}

/** @brief Horizontal total (active + all blanking), 0 when not configured. */
static uint32_t dsi_calc_htotal(const lcd_panel_t *panel)
{
    uint32_t htotal = (uint32_t)panel->timing.hactive + panel->timing.hfront_porch +
                      panel->timing.hback_porch + panel->timing.hsync_len;

    return (htotal > panel->timing.hactive) ? htotal : 0U;
}

static uint32_t dsi_calc_total_pixels(const lcd_panel_t *panel)
{
    uint64_t htotal;
    uint64_t vtotal;
    uint64_t total_pixels;

    htotal = (uint64_t)panel->timing.hactive + panel->timing.hfront_porch +
             panel->timing.hback_porch + panel->timing.hsync_len;
    vtotal = (uint64_t)panel->timing.vactive + panel->timing.vfront_porch +
             panel->timing.vback_porch + panel->timing.vsync_len;
    total_pixels = htotal * vtotal;
    if (total_pixels > UINT32_MAX) {
        return 0U;
    }
    return (uint32_t)total_pixels;
}

static uint32_t dsi_calc_pixel_clock_hz(const lcd_panel_t *panel)
{
    uint64_t pixel_clock_hz;
    uint32_t total_pixels;

    if (panel->timing.pixclock_hz != 0U) {
        return panel->timing.pixclock_hz;
    }
    if (panel->timing.refresh_hz == 0U) {
        return 0U;
    }

    total_pixels = dsi_calc_total_pixels(panel);
    if (total_pixels == 0U) {
        return 0U;
    }

    pixel_clock_hz = (uint64_t)total_pixels * panel->timing.refresh_hz;
    if (pixel_clock_hz > UINT32_MAX) {
        return 0U;
    }
    return (uint32_t)pixel_clock_hz;
}

/**
 * Calculate the byte clock for one D-PHY data lane.
 *
 * Convert the pixel payload to bytes and divide it across the data lanes.
 * The 6/5 factor provides an empirical margin; byte_clock_hz overrides the estimate.
 */
static uint32_t dsi_calc_byte_clock_hz(const lcd_panel_t *panel, uint32_t pixel_clock_hz)
{
    uint64_t byte_clock_hz;
    uint64_t payload_clock_hz;
    uint64_t min_clock_hz;
    uint32_t bits_per_pixel;
    uint32_t lanes;
    uint32_t htotal;

    bits_per_pixel = dsi_color_coding_bpp(panel->dsi.color_coding);
    if (bits_per_pixel == 0U) {
        return 0U;
    }

    lanes = (uint32_t)panel->dsi.lane_count;
    if (lanes == 0U) {
        return 0U;
    }

    payload_clock_hz = (uint64_t)pixel_clock_hz * bits_per_pixel;
    /* Round up when converting the pixel payload from bits to bytes (8 bits per byte). */
    payload_clock_hz = (payload_clock_hz + 7U) / 8U;
    payload_clock_hz = (payload_clock_hz + lanes - 1U) / lanes;

    /* Lowest byte clock that can still carry the active pixels: one line of
     * payload must fit into one line period, so the blanking ratio applies.
     * Below this the panel underruns whatever the video mode.  Without blanking
     * information the payload rate itself is the floor. */
    htotal = dsi_calc_htotal(panel);
    min_clock_hz = (htotal != 0U) ? ((payload_clock_hz * panel->timing.hactive) / htotal)
                                  : payload_clock_hz;

    if (panel->dsi.byte_clock_hz != 0U) {
        byte_clock_hz = panel->dsi.byte_clock_hz;
    } else {
        /* 20% headroom over the payload rate covers blanking and packet overhead. */
        byte_clock_hz = (payload_clock_hz * 6U) / 5U;
    }

    if (byte_clock_hz > UINT32_MAX) {
        return 0U;
    }

    /* The panel receiver has its own byte clock limit; the headroom above is a
     * preference, not a legal operating point.  Clamp and warn rather than run
     * the link faster than the panel is specified for. */
    if ((panel->dsi.max_byte_clock_hz != 0U) &&
        (byte_clock_hz > (uint64_t)panel->dsi.max_byte_clock_hz)) {
        IM_LOGW("dsi: byte clock %uHz clamped to panel limit %uHz",
                (unsigned int)byte_clock_hz, (unsigned int)panel->dsi.max_byte_clock_hz);
        byte_clock_hz = (uint64_t)panel->dsi.max_byte_clock_hz;

        /* Reject a limit that cannot even carry the active pixels: the panel
         * would underrun instead of failing visibly here. */
        if (byte_clock_hz < min_clock_hz) {
            IM_LOGE("dsi: panel limit %uHz below minimum %uHz for this timing",
                    (unsigned int)byte_clock_hz, (unsigned int)min_clock_hz);
            return 0U;
        }
    }

    return (uint32_t)byte_clock_hz;
}

static uint8_t dsi_calc_tx_escape_div(uint32_t byte_clock_hz)
{
    uint32_t div;

    /* Keep TX_ESC_CLK at or below 20 MHz; the 8-bit divider range is 2-255. */
    div = (byte_clock_hz + DSI_ESCAPE_CLK_LIMIT_HZ - 1U) / DSI_ESCAPE_CLK_LIMIT_HZ;
    if (div < DSI_TX_ESC_CLK_DIV_MIN) {
        div = DSI_TX_ESC_CLK_DIV_MIN;
    }
    if (div > DSI_TX_ESC_CLK_DIV_MAX) {
        return 0U;
    }
    return (uint8_t)div;
}

static bool dsi_find_timing_value(const dphy_timing_entry_t *table, size_t count,
                                  uint32_t freq_mhz, uint8_t *value_out)
{
    size_t i;

    for (i = 0U; i < count; i++) {
        if ((freq_mhz >= table[i].freq_low_mhz) && (freq_mhz < table[i].freq_high_mhz)) {
            *value_out = table[i].value;
            return true;
        }
    }

    return false;
}

static dphy_tx_lane_regs_t *dsi_get_lane(dphy_tx_regs_t *phyx, dphy_tx_lane_t lane)
{
    return ll_dphy_tx_get_lane(phyx, lane);
}

static uint32_t dsi_active_lane_stop_mask(uint8_t lane_count)
{
    uint32_t mask;

    mask = DSI_PHY_STATUS_STOPSTATECLKLANE_MASK | DSI_PHY_STATUS_STOPSTATE0LANE_MASK;
    if (lane_count > 1U) {
        mask |= DSI_PHY_STATUS_STOPSTATE1LANE_MASK;
    }
    return mask;
}

static uint32_t dsi_active_lane_ulps_not_mask(uint8_t lane_count)
{
    uint32_t mask;

    mask = DSI_PHY_STATUS_ULPSACTIVENOTCLK_MASK | DSI_PHY_STATUS_ULPSACTIVENOT0LANE_MASK;
    if (lane_count > 1U) {
        mask |= DSI_PHY_STATUS_ULPSACTIVENOT1LANE_MASK;
    }
    return mask;
}

static error_code_t dsi_wait_status(dsi_regs_t *dsix, uint32_t mask, uint32_t expected,
                                    uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    for (;;) {
        if ((ll_dsi_get_dphy_status(dsix) & mask) == expected) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(1U);
    }
}

static error_code_t dsi_wait_stop_state(dsi_regs_t *dsix, uint8_t lane_count)
{
    uint32_t mask;

    mask = dsi_active_lane_stop_mask(lane_count) | DSI_PHY_STATUS_LOCK_MASK;
    return dsi_wait_status(dsix, mask, mask, DSI_PHY_LOCK_TIMEOUT_US);
}

static void dsi_config_packet_handler(dsi_regs_t *dsix)
{
    ll_dsi_set_eotp_rx(dsix, true);
    ll_dsi_set_eotp_tx(dsix, false);
    ll_dsi_set_bta(dsix, true);
    ll_dsi_set_ecc_rx(dsix, true);
    ll_dsi_set_crc_rx(dsix, true);
}

static error_code_t dsi_enter_ulpm(dsi_regs_t *dsix, dphy_tx_regs_t *phyx, uint8_t lane_count)
{
    uint32_t ulps_not_mask;
    uint32_t reg;
    error_code_t ret;

    ulps_not_mask = dsi_active_lane_ulps_not_mask(lane_count);
    if ((ll_dsi_get_dphy_status(dsix) & ulps_not_mask) == 0U) {
        return IM_OK;
    }

    ll_dsi_set_dphy_ana_state(dsix, true);
    ll_dsi_set_dphy_dig_state(dsix, true);
    ll_dsi_set_dphy_clk_enable(dsix, true);
    ll_dsi_set_dphy_force_pll(dsix, true);
    ll_dsi_set_dphy_ulps_ctrl(dsix, 0U);
    ll_dsi_set_dphy_tx_triggers(dsix, 0U);

    ret = dsi_wait_stop_state(dsix, lane_count);
    if (ret != IM_OK) {
        return ret;
    }

    ll_dsi_set_dphy_ulps_clk_request(dsix, true);
    ll_dsi_set_dphy_ulps_clk_exit(dsix, false);
    ll_dsi_set_dphy_ulps_lane_request(dsix, true);
    ll_dsi_set_dphy_ulps_lane_exit(dsix, false);

    ret = dsi_wait_status(dsix, ulps_not_mask, 0U, DSI_ULPM_TIMEOUT_US);
    if (ret != IM_OK) {
        return ret;
    }

    ll_dsi_set_dphy_force_pll(dsix, false);
    ll_dphy_tx_set_ldo_1v2(phyx, 0xC2U);
    reg = ll_dphy_tx_read_ana_reg01(phyx);
    reg |= DPHY_TX_ANA_REG01_PLLPD_MASK | DPHY_TX_ANA_REG01_LDOPD_MASK;
    ll_dphy_tx_write_ana_reg01(phyx, reg);

    return IM_OK;
}

/**
 * @brief Leave D-PHY ULPS.
 * @param dsix         DSI controller instance.
 * @param lane_count   Number of enabled data lanes.
 * @param require_lock true at runtime, where the PLL must lock and the lanes
 *                     must reach stop state; false during init, where the
 *                     D-PHY has not been programmed yet.
 */
static error_code_t dsi_exit_ulpm(dsi_regs_t *dsix, uint8_t lane_count, bool require_lock)
{
    uint32_t ulps_not_mask;
    uint32_t stop_mask;
    error_code_t ret;

    ulps_not_mask = dsi_active_lane_ulps_not_mask(lane_count);
    if ((ll_dsi_get_dphy_status(dsix) & ulps_not_mask) != 0U) {
        return IM_OK;
    }

    /* MIPI DSI/D-PHY requires the PLL to be locked after leaving ULPS.  That
     * cannot hold before the D-PHY is programmed, hence require_lock. */
    ll_dsi_set_dphy_force_pll(dsix, true);
    ret = dsi_wait_status(dsix, DSI_PHY_STATUS_LOCK_MASK, DSI_PHY_STATUS_LOCK_MASK,
                          DSI_PHY_LOCK_TIMEOUT_US);
    if ((ret != IM_OK) && require_lock) {
        return ret;
    }

    ll_dsi_set_dphy_ulps_clk_request(dsix, true);
    ll_dsi_set_dphy_ulps_clk_exit(dsix, true);
    ll_dsi_set_dphy_ulps_lane_request(dsix, true);
    ll_dsi_set_dphy_ulps_lane_exit(dsix, true);
    sys_time_delay_ms(1U);
    ll_dsi_set_dphy_ulps_ctrl(dsix, 0U);

    stop_mask = dsi_active_lane_stop_mask(lane_count);
    ret = dsi_wait_status(dsix, stop_mask, stop_mask, DSI_PHY_LOCK_TIMEOUT_US);
    if ((ret != IM_OK) && require_lock) {
        return ret;
    }

    ll_dsi_set_dphy_force_pll(dsix, false);
    return IM_OK;
}

static error_code_t dsi_program_dphy_timing(dphy_tx_regs_t *phyx, uint8_t lane_count,
                                            uint32_t byte_clock_hz)
{
    const dphy_tx_lane_t lanes[] = {
        DPHY_TX_CLK_LANE,
        DPHY_TX_DATA_LANE0,
        DPHY_TX_DATA_LANE1,
    };
    dphy_tx_lane_regs_t *lane_regs;
    uint32_t freq_mhz;
    uint8_t value;
    size_t i;

    if ((lane_count < DSI_MIN_LANE_COUNT) || (lane_count > DSI_MAX_LANE_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }

    freq_mhz = (uint32_t)(((uint64_t)byte_clock_hz * 8U) / 1000000U);

    for (i = 0U; i < ((size_t)lane_count + 1U); i++) {
        lane_regs = dsi_get_lane(phyx, lanes[i]);
        if (lane_regs == NULL) {
            return IM_ERR_INVALID_PARAM;
        }

        if (!dsi_find_timing_value(s_hs_tlpx_table, ARRAY_SIZE(s_hs_tlpx_table), freq_mhz,
                                   &value)) {
            return IM_ERR_INVALID_PARAM;
        }
        ll_dphy_tx_set_lane_tlpx(lane_regs, value);

        if (!dsi_find_timing_value(s_ths_prepare_table, ARRAY_SIZE(s_ths_prepare_table),
                                   freq_mhz, &value)) {
            return IM_ERR_INVALID_PARAM;
        }
        ll_dphy_tx_set_lane_ths_prepare(lane_regs, value);

        if (!dsi_find_timing_value(s_ths_trail_table, ARRAY_SIZE(s_ths_trail_table), freq_mhz,
                                   &value)) {
            return IM_ERR_INVALID_PARAM;
        }
        ll_dphy_tx_set_lane_ths_trail(lane_regs, value);

        if (lanes[i] == DPHY_TX_CLK_LANE) {
            if (!dsi_find_timing_value(s_clklane_ths_zero_table,
                                       sizeof(s_clklane_ths_zero_table) /
                                           sizeof(s_clklane_ths_zero_table[0]),
                                       freq_mhz, &value)) {
                return IM_ERR_INVALID_PARAM;
            }
        } else {
            if (!dsi_find_timing_value(s_datalane_ths_zero_table,
                                       sizeof(s_datalane_ths_zero_table) /
                                           sizeof(s_datalane_ths_zero_table[0]),
                                       freq_mhz, &value)) {
                return IM_ERR_INVALID_PARAM;
            }
        }
        ll_dphy_tx_set_lane_ths_zero(lane_regs, value);
    }

    return IM_OK;
}

static void dsi_config_host_phy_if(dsi_regs_t *dsix, const lcd_panel_t *panel)
{
    ll_dsi_set_dphy_dig_state(dsix, false);
    ll_dsi_set_dphy_lane_count(dsix, panel->dsi.lane_count);
    ll_dsi_set_dphy_stop_wait_time(dsix, 0x1CU);
    ll_dsi_set_dphy_hs2lp_time(dsix, panel->dsi.max_hs_to_lp_cycles);
    ll_dsi_set_dphy_lp2hs_time(dsix, panel->dsi.max_lp_to_hs_cycles);
    ll_dsi_set_dphy_bta_time(dsix, panel->dsi.max_bta_cycles);
    ll_dsi_set_dphy_clk_enable(dsix, true);
    ll_dsi_set_dphy_ana_state(dsix, true);
    ll_dsi_set_dphy_dig_state(dsix, true);
}

static error_code_t dsi_config_dphy_pn_swap(dphy_tx_regs_t *phyx, uint8_t lane_count)
{
    dphy_tx_lane_regs_t *clk_lane;
    dphy_tx_lane_regs_t *data_lane0;
    dphy_tx_lane_regs_t *data_lane1 = NULL;

    if ((lane_count < DSI_MIN_LANE_COUNT) || (lane_count > DSI_MAX_LANE_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }

    clk_lane = dsi_get_lane(phyx, DPHY_TX_CLK_LANE);
    data_lane0 = dsi_get_lane(phyx, DPHY_TX_DATA_LANE0);
    if ((clk_lane == NULL) || (data_lane0 == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (lane_count > 1U) {
        data_lane1 = dsi_get_lane(phyx, DPHY_TX_DATA_LANE1);
        if (data_lane1 == NULL) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    ll_dphy_tx_set_lane_swap(clk_lane, CONFIG_DSI_DPHY_PN_SWAP_CLK != 0);
    ll_dphy_tx_set_lane_swap(data_lane0, CONFIG_DSI_DPHY_PN_SWAP_DATA0 != 0);
    if (data_lane1 != NULL) {
        ll_dphy_tx_set_lane_swap(data_lane1, CONFIG_DSI_DPHY_PN_SWAP_DATA1 != 0);
    }

    return IM_OK;
}

static error_code_t dsi_program_internal_dphy(dsi_regs_t *dsix, dphy_tx_regs_t *phyx,
                                              const lcd_panel_t *panel,
                                              uint32_t byte_clock_hz)
{
    dphy_tx_lane_regs_t *data_lane0;
    uint64_t bit_clock_hz;
    uint32_t fbdiv;
    uint32_t reg;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dphy_tx_is_instance(phyx));
    IM_HAL_PARAM_CHECK(panel != NULL);

    bit_clock_hz = (uint64_t)byte_clock_hz * 8U;
    fbdiv = (uint32_t)(((bit_clock_hz / 1000000U) * 2U) / 12U);
    IM_HAL_PARAM_CHECK(fbdiv <= DSI_MAX_DPHY_FBDIV);

    ll_dphy_tx_set_prediv(phyx, 1U);
    ll_dphy_tx_set_fbdiv(phyx, (uint16_t)fbdiv);

    /* Assert the analog reset until the dividers are written (legacy SDK
     * jz_dsih_dphy_cfg_mipi steps S3/S5), or the PLL may lock to the wrong
     * frequency or not lock at all. */
    reg = ll_dphy_tx_read_ana_reg01(phyx);
    reg |= DPHY_TX_ANA_REG01_SYNCRST_MASK;
    reg &= ~(DPHY_TX_ANA_REG01_PLLPD_MASK | DPHY_TX_ANA_REG01_LDOPD_MASK);
    ll_dphy_tx_write_ana_reg01(phyx, reg);

    /* BANDGAP_PD_EN is bit 7: clearing it enables the bandgap. */
    reg = DPHY_TX_ANA_REG00_POWER_WORK_MASK | DPHY_TX_ANA_REG00_LANE_EN_0_MASK |
          DPHY_TX_ANA_REG00_LANE_EN_CLK_MASK;
    if (panel->dsi.lane_count > 1U) {
        reg |= DPHY_TX_ANA_REG00_LANE_EN_1_MASK;
    }
    ll_dphy_tx_write_ana_reg00(phyx, reg);

    /* Release the analog reset: the PLL starts locking. */
    reg = ll_dphy_tx_read_ana_reg01(phyx);
    reg &= ~DPHY_TX_ANA_REG01_SYNCRST_MASK;
    ll_dphy_tx_write_ana_reg01(phyx, reg);

    sys_time_delay_ms(20U);

    ll_dphy_tx_set_digital_reset_release(phyx, false);
    sys_time_delay_ms(5U);
    ll_dphy_tx_set_digital_reset_release(phyx, true);

    ret = dsi_config_dphy_pn_swap(phyx, panel->dsi.lane_count);
    if (ret != IM_OK) {
        return ret;
    }

    reg = ll_dphy_tx_read_ttl_reg03(phyx);
    reg &= ~DPHY_TX_TTL_REG03_TTL_MODE_MASK;
    reg |= DPHY_TX_TTL_REG03_MIPI_MODE_MASK;
    ll_dphy_tx_write_ttl_reg03(phyx, reg);

    ll_dphy_tx_set_pll_mode(phyx, 1U);
    ll_dphy_tx_set_post_divider(phyx, 1U);
    data_lane0 = dsi_get_lane(phyx, DPHY_TX_DATA_LANE0);
    if (data_lane0 == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ll_dphy_tx_set_lane_ppi_sync_enable(data_lane0, true);
    ll_dphy_tx_set_clk_phase(phyx, 0U);
    ll_dphy_tx_set_data_lane_phase(phyx, 0U);
    ll_dphy_tx_set_ldo_ref_sel(phyx, 0U);
    ll_dphy_tx_set_data_lane_vod(phyx, 0x7U);
    ll_dphy_tx_set_clk_lane_vod(phyx, 0xFU);

    ret = dsi_program_dphy_timing(phyx, panel->dsi.lane_count, byte_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    /* The D-PHY is ready only once the PLL is locked and the clock lane is in
     * stop state; a fixed delay lets an unlocked PLL through and fails later
     * in the command/video transfer instead. */
    sys_time_delay_ms(1U);
    ret = dsi_wait_status(dsix, DSI_PHY_STATUS_LOCK_MASK, DSI_PHY_STATUS_LOCK_MASK,
                          DSI_PHY_PLL_LOCK_TIMEOUT_US);
    if (ret != IM_OK) {
        IM_LOGE("dsi: D-PHY PLL not locked after reset release");
        return ret;
    }

    ret = dsi_wait_status(dsix, DSI_PHY_STATUS_STOPSTATECLKLANE_MASK,
                          DSI_PHY_STATUS_STOPSTATECLKLANE_MASK, DSI_PHY_PLL_LOCK_TIMEOUT_US);
    if (ret != IM_OK) {
        IM_LOGE("dsi: clock lane did not reach stop state");
        return ret;
    }

    return IM_OK;
}

static error_code_t dsi_program_dphy(dsi_regs_t *dsix, dphy_tx_regs_t *phyx,
                                     const lcd_panel_t *panel, uint32_t byte_clock_hz)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(panel != NULL);

    dsi_config_host_phy_if(dsix, panel);
    return dsi_program_internal_dphy(dsix, phyx, panel, byte_clock_hz);
}

static void dsi_set_cmd_transfer_mode(dsi_regs_t *dsix, bool low_power)
{
    uint32_t value;

    value = ll_dsi_get_cmd_mode_config(dsix);
    value &= ~(DSI_CMD_MODE_CFG_MAX_RD_PKT_SIZE_MASK | DSI_CMD_MODE_CFG_DCS_SW_0P_TX_MASK |
               DSI_CMD_MODE_CFG_DCS_SW_1P_TX_MASK | DSI_CMD_MODE_CFG_DCS_SR_0P_TX_MASK |
               DSI_CMD_MODE_CFG_DCS_LW_TX_MASK | DSI_CMD_MODE_CFG_GEN_SW_0P_TX_MASK |
               DSI_CMD_MODE_CFG_GEN_SW_1P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SW_2P_TX_MASK |
               DSI_CMD_MODE_CFG_GEN_LW_TX_MASK | DSI_CMD_MODE_CFG_GEN_SR_0P_TX_MASK |
               DSI_CMD_MODE_CFG_GEN_SR_1P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SR_2P_TX_MASK);
    if (low_power) {
        value |= DSI_CMD_MODE_CFG_MAX_RD_PKT_SIZE_MASK | DSI_CMD_MODE_CFG_DCS_SW_0P_TX_MASK |
                 DSI_CMD_MODE_CFG_DCS_SW_1P_TX_MASK | DSI_CMD_MODE_CFG_DCS_SR_0P_TX_MASK |
                 DSI_CMD_MODE_CFG_DCS_LW_TX_MASK | DSI_CMD_MODE_CFG_GEN_SW_0P_TX_MASK |
                 DSI_CMD_MODE_CFG_GEN_SW_1P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SW_2P_TX_MASK |
                 DSI_CMD_MODE_CFG_GEN_LW_TX_MASK | DSI_CMD_MODE_CFG_GEN_SR_0P_TX_MASK |
                 DSI_CMD_MODE_CFG_GEN_SR_1P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SR_2P_TX_MASK;
    }
    ll_dsi_set_cmd_mode_config(dsix, value);
}

static error_code_t dsi_config_video_timing(dsi_regs_t *dsix, const lcd_panel_t *panel,
                                            uint32_t byte_clock_hz, uint32_t pixel_clock_hz)
{
    const lcd_panel_video_timing_t *timing;
    uint32_t h_total;
    uint32_t v_total;
    uint64_t hsa;
    uint64_t hbp;
    uint64_t hline;
    uint64_t ratio_num;
    uint32_t video_size;
    uint32_t lp_mask;
    uint32_t timeout_div;
    uint64_t timeout_cycles;
    uint32_t timeout_count;

    timing = &panel->timing;
    h_total = (uint32_t)timing->hactive + timing->hfront_porch + timing->hback_porch +
              timing->hsync_len;
    v_total = (uint32_t)timing->vactive + timing->vfront_porch + timing->vback_porch +
              timing->vsync_len;

    ratio_num = byte_clock_hz;
    hsa = ((uint64_t)timing->hsync_len * ratio_num) / pixel_clock_hz;
    hbp = ((uint64_t)timing->hback_porch * ratio_num) / pixel_clock_hz;
    hline = ((uint64_t)h_total * ratio_num) / pixel_clock_hz;

    IM_HAL_PARAM_CHECK(hsa <= DSI_VID_HSA_TIME_MASK);
    IM_HAL_PARAM_CHECK(hbp <= DSI_VID_HBP_TIME_MASK);
    IM_HAL_PARAM_CHECK(hline <= DSI_VID_HLINE_TIME_MASK);
    IM_HAL_PARAM_CHECK(timing->vsync_len <= DSI_VID_VSA_LINES_MASK);
    IM_HAL_PARAM_CHECK(timing->vback_porch <= DSI_VID_VBP_LINES_MASK);
    IM_HAL_PARAM_CHECK(timing->vfront_porch <= DSI_VID_VFP_LINES_MASK);
    IM_HAL_PARAM_CHECK(timing->vactive <= DSI_VID_VACTIVE_LINES_MASK);

    video_size = timing->hactive;
    if ((panel->dsi.color_coding == LCD_PANEL_DSI_COLOR_18BIT_CONFIG1) ||
        (panel->dsi.color_coding == LCD_PANEL_DSI_COLOR_18BIT_CONFIG2)) {
        if (panel->dsi.color_type_18bit == LCD_PANEL_DSI_18BIT_PACKED) {
            video_size = ALIGN_UP(video_size, 4U);
        }
    }
    IM_HAL_PARAM_CHECK(video_size <= DSI_VID_PKT_SIZE_MASK);

    ll_dsi_set_video_mode_type(dsix, (uint8_t)panel->dsi.video_mode);
    ll_dsi_set_video_packet_size(dsix, (uint16_t)video_size);
    ll_dsi_set_video_num_chunks(dsix, 0U);
    ll_dsi_set_video_null_size(dsix, 0U);
    ll_dsi_set_video_hsa_time(dsix, (uint16_t)hsa);
    ll_dsi_set_video_hbp_time(dsix, (uint16_t)hbp);
    ll_dsi_set_video_hline_time(dsix, (uint16_t)hline);
    ll_dsi_set_video_vsa_lines(dsix, timing->vsync_len);
    ll_dsi_set_video_vbp_lines(dsix, timing->vback_porch);
    ll_dsi_set_video_vfp_lines(dsix, timing->vfront_porch);
    ll_dsi_set_video_vactive_lines(dsix, timing->vactive);

    lp_mask = 0U;
    if ((panel->dsi.exit_lp_mode & LCD_PANEL_DSI_EXIT_LP_MODE_IN_VSA) == 0U) {
        lp_mask |= DSI_VID_MODE_CFG_LP_VSA_EN_MASK;
    }
    if ((panel->dsi.exit_lp_mode & LCD_PANEL_DSI_EXIT_LP_MODE_IN_VBP) == 0U) {
        lp_mask |= DSI_VID_MODE_CFG_LP_VBP_EN_MASK;
    }
    if ((panel->dsi.exit_lp_mode & LCD_PANEL_DSI_EXIT_LP_MODE_IN_VFP) == 0U) {
        lp_mask |= DSI_VID_MODE_CFG_LP_VFP_EN_MASK;
    }
    if ((panel->dsi.exit_lp_mode & LCD_PANEL_DSI_EXIT_LP_MODE_IN_VACT) == 0U) {
        lp_mask |= DSI_VID_MODE_CFG_LP_VACT_EN_MASK;
    }
    if ((panel->dsi.exit_lp_mode & LCD_PANEL_DSI_EXIT_LP_MODE_IN_HBP) == 0U) {
        lp_mask |= DSI_VID_MODE_CFG_LP_HBP_EN_MASK;
    }
    if ((panel->dsi.exit_lp_mode & LCD_PANEL_DSI_EXIT_LP_MODE_IN_HFP) == 0U) {
        lp_mask |= DSI_VID_MODE_CFG_LP_HFP_EN_MASK;
    }
    ll_dsi_set_video_lp_mask(dsix, lp_mask);
    ll_dsi_set_video_pattern_enable(dsix, false);
    ll_dsi_set_video_pattern_mode(dsix, false);
    ll_dsi_set_video_pattern_orientation(dsix, false);

    timeout_cycles = (uint64_t)h_total * v_total;
    timeout_cycles += (uint64_t)((dsi_color_coding_bpp(panel->dsi.color_coding) + 7U) / 8U) * 2U;
    timeout_div = DSI_TIMEOUT_CLK_MAX;
    while ((timeout_div > 2U) &&
           (((timeout_cycles + timeout_div - 1U) / timeout_div) > DSI_TIMEOUT_COUNT_MAX)) {
        timeout_div--;
    }
    timeout_count = (uint32_t)((timeout_cycles + timeout_div - 1U) / timeout_div);
    IM_HAL_PARAM_CHECK(timeout_count <= DSI_TIMEOUT_COUNT_MAX);
    ll_dsi_set_timeout_clk_division(dsix, (uint8_t)timeout_div);
    ll_dsi_set_timeout_counters(dsix, (uint16_t)timeout_count, (uint16_t)timeout_count);

    ll_dsi_set_dpi_vcid(dsix, panel->dsi.virtual_channel);
    ll_dsi_set_dpi_de_pol(dsix, panel->dsi.data_enable_polarity == LCD_PANEL_EDGE_FALLING);
    ll_dsi_set_dpi_hs_pol(dsix, panel->dsi.hsync_active == LCD_PANEL_LEVEL_LOW);
    ll_dsi_set_dpi_vs_pol(dsix, panel->dsi.vsync_active == LCD_PANEL_LEVEL_LOW);
    ll_dsi_set_dpi_colorm_pol(dsix, panel->dsi.color_mode_polarity == LCD_PANEL_EDGE_FALLING);
    ll_dsi_set_dpi_shutdown_pol(dsix, panel->dsi.shutdown_polarity == LCD_PANEL_EDGE_FALLING);
    ll_dsi_set_dpi_color_coding(dsix, (uint8_t)panel->dsi.color_coding);
    ll_dsi_set_dpi_18bpp_type(dsix, panel->dsi.color_type_18bit == LCD_PANEL_DSI_18BIT_LOOSELY);

    return IM_OK;
}

static error_code_t dsi_wait_payload_not_full(const dsi_regs_t *dsix, uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    for (;;) {
        if (!ll_dsi_get_payload_write_full(dsix)) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(1U);
    }
}

static error_code_t dsi_wait_cmd_not_full(const dsi_regs_t *dsix, uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    for (;;) {
        if (!ll_dsi_get_cmd_full(dsix)) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(1U);
    }
}

static error_code_t dsi_wait_read_not_busy(const dsi_regs_t *dsix, uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    for (;;) {
        if (!ll_dsi_get_read_command_busy(dsix)) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(1U);
    }
}

static error_code_t dsi_wait_read_payload_not_empty(const dsi_regs_t *dsix, uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    for (;;) {
        if (!ll_dsi_get_payload_read_empty(dsix)) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(1U);
    }
}

static bool dsi_packet_is_long(uint8_t packet_type)
{
    return (packet_type == HAL_DSI_PACKET_GEN_LONG_WRITE) ||
           (packet_type == HAL_DSI_PACKET_DCS_LONG_WRITE);
}

static bool dsi_packet_is_short(uint8_t packet_type)
{
    return (packet_type == HAL_DSI_PACKET_GEN_SHORT_WRITE_0_PARAM) ||
           (packet_type == HAL_DSI_PACKET_GEN_SHORT_WRITE_1_PARAM) ||
           (packet_type == HAL_DSI_PACKET_GEN_SHORT_WRITE_2_PARAM) ||
           (packet_type == HAL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM) ||
           (packet_type == HAL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM) ||
           (packet_type == HAL_DSI_PACKET_SET_MAX_RETURN_SIZE);
}

static bool dsi_packet_is_read(uint8_t packet_type)
{
    return (packet_type == HAL_DSI_PACKET_GEN_READ_0_PARAM) ||
           (packet_type == HAL_DSI_PACKET_GEN_READ_1_PARAM) ||
           (packet_type == HAL_DSI_PACKET_GEN_READ_2_PARAM) ||
           (packet_type == HAL_DSI_PACKET_DCS_READ_0_PARAM);
}

static error_code_t dsi_write_long_packet(dsi_regs_t *dsix, uint8_t vc,
                                          const lcd_panel_dsi_packet_t *packet,
                                          uint32_t timeout_us)
{
    uint32_t i;
    uint32_t word = 0U;
    uint32_t payload_len;
    uint16_t word_count;
    error_code_t ret;

    payload_len = packet->payload_len;
    IM_HAL_PARAM_CHECK(payload_len <= UINT16_MAX);
    IM_HAL_PARAM_CHECK(packet->payload != NULL);
    IM_HAL_PARAM_CHECK(payload_len != 0U);

    word_count = ((uint16_t)packet->cmd1_or_wc_msb << 8U) | packet->cmd0_or_wc_lsb;
    IM_HAL_PARAM_CHECK((uint32_t)word_count == payload_len);
    ret = dsi_wait_payload_not_full(dsix, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }

    word = 0U;
    for (i = 0U; i < payload_len; i++) {
        word |= ((uint32_t)packet->payload[i]) << ((i & 3U) * 8U);
        if (((i & 3U) == 3U) || (i + 1U == payload_len)) {
            ll_dsi_write_payload(dsix, word);
            word = 0U;
            if ((i + 1U) != payload_len) {
                ret = dsi_wait_payload_not_full(dsix, timeout_us);
                if (ret != IM_OK) {
                    return ret;
                }
            }
        }
    }

    ret = dsi_wait_cmd_not_full(dsix, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }

    ll_dsi_write_header(dsix, ll_dsi_pack_header(packet->packet_type, vc, word_count));
    return IM_OK;
}

static error_code_t dsi_write_short_packet(dsi_regs_t *dsix, uint8_t vc,
                                           const lcd_panel_dsi_packet_t *packet,
                                           uint32_t timeout_us)
{
    uint16_t word_count;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(packet->payload_len == 0U);
    word_count = ((uint16_t)packet->cmd1_or_wc_msb << 8U) | packet->cmd0_or_wc_lsb;

    ret = dsi_wait_cmd_not_full(dsix, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }

    ll_dsi_write_header(dsix, ll_dsi_pack_header(packet->packet_type, vc, word_count));
    return IM_OK;
}

static error_code_t dsi_read_packet_response(dsi_regs_t *dsix, uint8_t *data_out,
                                             uint32_t data_len, uint32_t timeout_us)
{
    uint32_t i;
    uint32_t word = 0U;
    error_code_t ret;

    ret = dsi_wait_read_not_busy(dsix, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }

    for (i = 0U; i < data_len; i++) {
        if ((i & 3U) == 0U) {
            ret = dsi_wait_read_payload_not_empty(dsix, timeout_us);
            if (ret != IM_OK) {
                return ret;
            }
            word = ll_dsi_read_payload(dsix);
        }
        data_out[i] = (uint8_t)((word >> ((i & 3U) * 8U)) & 0xFFU);
    }

    return IM_OK;
}

static error_code_t dsi_enter_command_mode(dsi_regs_t *dsix, uint8_t tx_escape_clk_div)
{
    ll_dsi_set_tx_escape_clk_division(dsix, tx_escape_clk_div);
    dsi_set_cmd_transfer_mode(dsix, true);
    ll_dsi_set_mode(dsix, DSI_MODE_COMMAND);
    ll_dsi_set_dphy_hs_clk_enable(dsix, false);
    return IM_OK;
}

static error_code_t dsi_enter_video_mode(dsi_regs_t *dsix, const lcd_panel_t *panel,
                                         uint32_t byte_clock_hz, uint32_t pixel_clock_hz)
{
    error_code_t ret;

    ret = dsi_config_video_timing(dsix, panel, byte_clock_hz, pixel_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    dsi_set_cmd_transfer_mode(dsix, false);
    ll_dsi_set_mode(dsix, DSI_MODE_VIDEO);
    ll_dsi_set_dphy_hs_clk_enable(dsix, true);
    ll_dsi_set_dphy_clk_auto_ctrl(dsix, panel->dsi.clk_mode == LCD_PANEL_DSI_CLK_NON_CONTINUOUS);
    return IM_OK;
}

error_code_t hal_dsi_init(dsi_regs_t *dsix, dphy_tx_regs_t *phyx, const lcd_panel_t *panel)
{
    uint32_t pixel_clock_hz;
    uint32_t byte_clock_hz;
    uint8_t tx_escape_clk_div;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(ll_dphy_tx_is_instance(phyx));
    IM_HAL_PARAM_CHECK(dsi_panel_is_valid(panel));

    if (s_dsi_state.initialized) {
        return IM_ERR_BUSY;
    }

    /* The pass-through owns the same D-PHY; programming it for a MIPI link now
     * would rewrite the TTL registers the parallel panel is being driven by. */
    if (s_dsi_state.ttl_mode_active) {
        return IM_ERR_BUSY;
    }

    pixel_clock_hz = dsi_calc_pixel_clock_hz(panel);
    IM_HAL_PARAM_CHECK(pixel_clock_hz != 0U);

    byte_clock_hz = dsi_calc_byte_clock_hz(panel, pixel_clock_hz);
    IM_HAL_PARAM_CHECK(byte_clock_hz != 0U);

    tx_escape_clk_div = dsi_calc_tx_escape_div(byte_clock_hz);
    IM_HAL_PARAM_CHECK(tx_escape_clk_div != 0U);

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_MIPI_DSI);
    if (ret != IM_OK) {
        return ret;
    }

    s_dsi_state.dsix = dsix;
    s_dsi_state.phyx = phyx;
    s_dsi_state.byte_clock_hz = byte_clock_hz;
    s_dsi_state.command_delay_us = panel->dsi.command_delay_us;
    s_dsi_state.tx_escape_clk_div = tx_escape_clk_div;
    s_dsi_state.lane_count = panel->dsi.lane_count;

    ret = dsi_exit_ulpm(dsix, panel->dsi.lane_count, false);
    if (ret != IM_OK) {
        goto fail;
    }
    ll_dsi_set_power(dsix, true);
    ll_dsi_set_dphy_hs_clk_enable(dsix, false);
    ll_dsi_set_dphy_clk_auto_ctrl(dsix, false);
    ll_dsi_set_irq_mask0(dsix, 0U);
    ll_dsi_set_irq_mask1(dsix, 0U);
    dsi_config_packet_handler(dsix);

    ret = dsi_program_dphy(dsix, phyx, panel, byte_clock_hz);
    if (ret != IM_OK) {
        goto fail;
    }

    ret = dsi_enter_command_mode(dsix, tx_escape_clk_div);
    if (ret != IM_OK) {
        goto fail;
    }

    s_dsi_state.initialized = true;
    return IM_OK;

fail:
    ll_dsi_set_dphy_hs_clk_enable(dsix, false);
    ll_dsi_set_dphy_clk_auto_ctrl(dsix, false);
    ll_dsi_set_dphy_ana_state(dsix, false);
    ll_dsi_set_dphy_dig_state(dsix, false);
    ll_dsi_set_power(dsix, false);
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MIPI_DSI);
    memset(&s_dsi_state, 0, sizeof(s_dsi_state));
    return ret;
}

error_code_t hal_dsi_deinit(dsi_regs_t *dsix)
{
    dsi_state_t *state = &s_dsi_state;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_STATE_CHECK_RETURN(state->initialized, IM_ERR_NOT_READY);

    ll_dsi_set_dphy_hs_clk_enable(dsix, false);
    ll_dsi_set_dphy_clk_auto_ctrl(dsix, false);
    ll_dsi_set_dphy_ana_state(dsix, false);
    ll_dsi_set_dphy_dig_state(dsix, false);
    ll_dsi_set_power(dsix, false);
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MIPI_DSI);

    memset(state, 0, sizeof(*state));
    return IM_OK;
}

error_code_t hal_dsi_ttl_mode_init(dsi_regs_t *dsix, dphy_tx_regs_t *phyx)
{
    dsi_state_t *state = &s_dsi_state;
    dphy_tx_lane_regs_t *data_lane0;
    uint64_t bit_clock_hz;
    uint32_t byte_clock_hz;
    uint32_t fbdiv;
    uint32_t reg;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(ll_dphy_tx_is_instance(phyx));

    /* Idempotent: the D-PHY power sequence must not run twice. */
    if (state->ttl_mode_active) {
        return IM_OK;
    }

    /* A MIPI link and the pass-through share the same D-PHY.  Rewriting its
     * analog registers under a running video link would kill the display, and
     * the matching deinit powers down a block hal_dsi_init() still owns. */
    if (state->initialized) {
        return IM_ERR_BUSY;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_MIPI_DSI);
    if (ret != IM_OK) {
        return ret;
    }

    /* Same analog power-up as a MIPI link: reset leaves PLL and LDO off.  The
     * pass-through carries no MIPI packets, so the PLL only has to clock the
     * D-PHY's own digital block and any byte clock inside its range will do. */
    byte_clock_hz = 13824000U;
    bit_clock_hz = (uint64_t)byte_clock_hz * 8U;
    fbdiv = (uint32_t)(((bit_clock_hz / 1000000U) * 2U) / 12U);
    if (fbdiv > DSI_MAX_DPHY_FBDIV) {
        ret = IM_ERR_INVALID_PARAM;
        goto fail;
    }

    sys_time_delay_us(1000U);
    ll_dsi_set_power(dsix, true);
    ll_dsi_set_dphy_dig_state(dsix, false);
    ll_dsi_set_dphy_clk_enable(dsix, true);
    ll_dsi_set_dphy_ana_state(dsix, true);
    ll_dsi_set_dphy_dig_state(dsix, true);

    ll_dphy_tx_set_prediv(phyx, 1U);
    ll_dphy_tx_set_fbdiv(phyx, (uint16_t)fbdiv);

    /* Assert the analog reset while clearing PLLPD/LDOPD (power up). */
    reg = ll_dphy_tx_read_ana_reg01(phyx);
    reg |= DPHY_TX_ANA_REG01_SYNCRST_MASK;
    reg &= ~(DPHY_TX_ANA_REG01_PLLPD_MASK | DPHY_TX_ANA_REG01_LDOPD_MASK);
    ll_dphy_tx_write_ana_reg01(phyx, reg);

    /* Power work, both data lanes and the clock lane on; bandgap enabled. */
    ll_dphy_tx_write_ana_reg00(phyx, DPHY_TX_ANA_REG00_POWER_WORK_MASK |
                                         DPHY_TX_ANA_REG00_LANE_EN_0_MASK |
                                         DPHY_TX_ANA_REG00_LANE_EN_1_MASK |
                                         DPHY_TX_ANA_REG00_LANE_EN_CLK_MASK);

    /* Release the analog reset: the PLL starts locking. */
    reg = ll_dphy_tx_read_ana_reg01(phyx);
    reg &= ~DPHY_TX_ANA_REG01_SYNCRST_MASK;
    ll_dphy_tx_write_ana_reg01(phyx, reg);

    sys_time_delay_ms(20U);

    ll_dphy_tx_set_digital_reset_release(phyx, false);
    sys_time_delay_ms(5U);
    ll_dphy_tx_set_digital_reset_release(phyx, true);

    /* Digital reset clears these, so they are written after it. */
    ll_dphy_tx_set_pll_mode(phyx, 1U);
    ll_dphy_tx_set_post_divider(phyx, 1U);
    data_lane0 = dsi_get_lane(phyx, DPHY_TX_DATA_LANE0);
    if (data_lane0 != NULL) {
        ll_dphy_tx_set_lane_ppi_sync_enable(data_lane0, true);
    }
    ll_dphy_tx_set_clk_phase(phyx, 0U);
    ll_dphy_tx_set_data_lane_phase(phyx, 0U);
    ll_dphy_tx_set_ldo_ref_sel(phyx, 0U);
    ll_dphy_tx_set_data_lane_vod(phyx, 0x7U);
    ll_dphy_tx_set_clk_lane_vod(phyx, 0xFU);

    ret = dsi_program_dphy_timing(phyx, 2U, byte_clock_hz);
    if (ret != IM_OK) {
        goto fail;
    }

    /* Reported, not fatal: the fixed delay alone already brought the
     * pass-through up with a clean picture on this board. */
    sys_time_delay_ms(10U);
    if (dsi_wait_status(dsix, DSI_PHY_STATUS_LOCK_MASK, DSI_PHY_STATUS_LOCK_MASK,
                        DSI_PHY_PLL_LOCK_TIMEOUT_US) != IM_OK) {
        IM_LOGW("dsi: D-PHY PLL not locked for pass-through, status=0x%08x",
                (unsigned int)ll_dsi_get_dphy_status(dsix));
    }

    /* Written last: the steps above can clear the mode bits.  Bit 2 of
     * TTL_REG0B has no field name in the register description, but the vendor
     * sequence sets it together with the lanes; leaving it out keeps the panel
     * dark. */
    ll_dphy_tx_write_ana_reg00(phyx, DPHY_TX_ANA_REG00_POWER_WORK_MASK |
                                         DPHY_TX_ANA_REG00_LANE_EN_0_MASK |
                                         DPHY_TX_ANA_REG00_LANE_EN_1_MASK |
                                         DPHY_TX_ANA_REG00_LANE_EN_CLK_MASK);
    ll_dphy_tx_write_ttl_reg03(phyx, DPHY_TX_TTL_REG03_TTL_MODE_MASK);
    ll_dphy_tx_write_ttl_reg0b(phyx, DPHY_TX_TTL_REG0B_CLK_LANE_MASK |
                                         DPHY_TX_TTL_REG0B_DATA_LANE1_MASK |
                                         DPHY_TX_TTL_REG0B_DATA_LANE0_MASK |
                                         ((uint32_t)1U << 2U));

    state->dsix = dsix;
    state->phyx = phyx;
    state->ttl_mode_active = true;

    return IM_OK;

fail:
    /* Undo the power sequence; ttl_mode_active stays false, so the next call
     * would otherwise re-run a sequence that may only run once. */
    ll_dsi_set_dphy_clk_enable(dsix, false);
    ll_dsi_set_dphy_ana_state(dsix, false);
    ll_dsi_set_dphy_dig_state(dsix, false);
    ll_dsi_set_power(dsix, false);
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MIPI_DSI);
    return ret;
}

error_code_t hal_dsi_ttl_mode_deinit(dsi_regs_t *dsix, dphy_tx_regs_t *phyx)
{
    dsi_state_t *state = &s_dsi_state;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(ll_dphy_tx_is_instance(phyx));

    if (!state->ttl_mode_active) {
        return IM_OK;
    }

    /* Refuse only when there is really something to tear down: returning BUSY
     * for a call that would have done nothing would break harmless cleanup. */
    if (state->initialized) {
        return IM_ERR_BUSY;
    }

    /* Drive the lines low before removing power, so the panel never sees an
     * undefined level while the rails collapse. */
    ll_dphy_tx_write_ttl_reg0b(phyx, 0U);
    ll_dphy_tx_write_ttl_reg03(phyx, 0U);
    ll_dsi_set_dphy_clk_enable(dsix, false);
    ll_dsi_set_dphy_ana_state(dsix, false);
    ll_dsi_set_dphy_dig_state(dsix, false);
    ll_dsi_set_power(dsix, false);
    sys_time_delay_us(1000U);
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MIPI_DSI);

    state->ttl_mode_active = false;

    return IM_OK;
}

error_code_t hal_dsi_enter_command_mode(dsi_regs_t *dsix)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    return dsi_enter_command_mode(dsix, s_dsi_state.tx_escape_clk_div);
}

error_code_t hal_dsi_enter_video_mode(dsi_regs_t *dsix, const lcd_panel_t *panel)
{
    uint32_t pixel_clock_hz;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(dsi_panel_is_valid(panel));
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    pixel_clock_hz = dsi_calc_pixel_clock_hz(panel);
    IM_HAL_PARAM_CHECK(pixel_clock_hz != 0U);

    return dsi_enter_video_mode(dsix, panel, s_dsi_state.byte_clock_hz, pixel_clock_hz);
}

error_code_t hal_dsi_send_packet(dsi_regs_t *dsix, uint8_t vc,
                                 const lcd_panel_dsi_packet_t *packet,
                                 uint32_t timeout_us)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(packet != NULL);
    IM_HAL_PARAM_CHECK(vc <= DSI_VCID_MAX);
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    if (dsi_packet_is_long(packet->packet_type)) {
        ret = dsi_write_long_packet(dsix, vc, packet, timeout_us);
    } else if (dsi_packet_is_short(packet->packet_type)) {
        ret = dsi_write_short_packet(dsix, vc, packet, timeout_us);
    } else {
        ret = IM_ERR_UNSUPPORTED;
    }

    if ((ret == IM_OK) && (s_dsi_state.command_delay_us != 0U)) {
        sys_time_delay_us(s_dsi_state.command_delay_us);
    }

    return ret;
}

error_code_t hal_dsi_read_packet(dsi_regs_t *dsix, uint8_t vc,
                                 const lcd_panel_dsi_packet_t *packet,
                                 uint8_t *data_out, uint32_t data_len,
                                 uint32_t timeout_us)
{
    uint16_t word_count;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(vc <= DSI_VCID_MAX);
    IM_HAL_PARAM_CHECK(packet != NULL);
    IM_HAL_PARAM_CHECK(data_out != NULL);
    IM_HAL_PARAM_CHECK(data_len != 0U);
    IM_HAL_PARAM_CHECK(dsi_packet_is_read(packet->packet_type));
    IM_HAL_PARAM_CHECK(packet->payload_len == 0U);
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    word_count = ((uint16_t)packet->cmd1_or_wc_msb << 8U) | packet->cmd0_or_wc_lsb;
    ll_dsi_set_generic_vcid(dsix, vc);

    ret = dsi_wait_cmd_not_full(dsix, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }
    ll_dsi_write_header(dsix, ll_dsi_pack_header(packet->packet_type, vc, word_count));

    return dsi_read_packet_response(dsix, data_out, data_len, timeout_us);
}

error_code_t hal_dsi_send_init_packets(dsi_regs_t *dsix, const lcd_panel_t *panel,
                                       uint32_t timeout_us)
{
    uint32_t i;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(panel != NULL);
    IM_HAL_PARAM_CHECK((panel->dsi_init_packet_count == 0U) ||
                       (panel->dsi_init_packets != NULL));
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    ret = hal_dsi_enter_command_mode(dsix);
    if (ret != IM_OK) {
        return ret;
    }

    for (i = 0U; i < panel->dsi_init_packet_count; i++) {
        const lcd_panel_dsi_packet_t *packet = &panel->dsi_init_packets[i];

        ret = hal_dsi_send_packet(dsix, panel->dsi.virtual_channel, packet, timeout_us);
        if (ret != IM_OK) {
            return ret;
        }
        if (packet->delay_after_us != 0U) {
            sys_time_delay_us(packet->delay_after_us);
        }
    }

    return IM_OK;
}

error_code_t hal_dsi_enter_ulpm(dsi_regs_t *dsix)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    return dsi_enter_ulpm(dsix, s_dsi_state.phyx, s_dsi_state.lane_count);
}

error_code_t hal_dsi_exit_ulpm(dsi_regs_t *dsix)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_STATE_CHECK_RETURN(s_dsi_state.initialized, IM_ERR_NOT_READY);

    return dsi_exit_ulpm(dsix, s_dsi_state.lane_count, true);
}

error_code_t hal_dsi_get_dphy_status(dsi_regs_t *dsix, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(status_out != NULL);

    *status_out = ll_dsi_get_dphy_status(dsix);
    return IM_OK;
}

error_code_t hal_dsi_get_command_status(dsi_regs_t *dsix, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(status_out != NULL);

    *status_out = ll_dsi_get_cmd_packet_status(dsix);
    return IM_OK;
}

error_code_t hal_dsi_get_irq_status(dsi_regs_t *dsix, uint32_t *status0_out,
                                    uint32_t *status1_out)
{
    IM_HAL_PARAM_CHECK(ll_dsi_is_instance(dsix));
    IM_HAL_PARAM_CHECK(status0_out != NULL);
    IM_HAL_PARAM_CHECK(status1_out != NULL);

    *status0_out = ll_dsi_get_irq_status0(dsix);
    *status1_out = ll_dsi_get_irq_status1(dsix);
    return IM_OK;
}

error_code_t hal_dsi_dump_regs(dsi_regs_t *dsix)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_DSI_ENABLE_DEBUG_HELPERS)
    IM_HAL_PARAM_CHECK_RETURN(ll_dsi_is_instance(dsix), IM_ERR_INVALID_PARAM);

    IM_LOGI("DSI register dump start");
    IM_LOGI("VERSION:             0x%08lx", (unsigned long)dsix->version);
    IM_LOGI("PWR_UP:              0x%08lx", (unsigned long)dsix->pwr_up);
    IM_LOGI("CLKMGR_CFG:          0x%08lx", (unsigned long)dsix->clkmgr_cfg);
    IM_LOGI("DPI_VCID:            0x%08lx", (unsigned long)dsix->dpi_vcid);
    IM_LOGI("DPI_COLOR_CODING:    0x%08lx", (unsigned long)dsix->dpi_color_coding);
    IM_LOGI("DPI_CFG_POL:         0x%08lx", (unsigned long)dsix->dpi_cfg_pol);
    IM_LOGI("DPI_LP_CMD_TIM:      0x%08lx", (unsigned long)dsix->dpi_lp_cmd_tim);
    IM_LOGI("PCKHDL_CFG:          0x%08lx", (unsigned long)dsix->pckhdl_cfg);
    IM_LOGI("GEN_VCID:            0x%08lx", (unsigned long)dsix->gen_vcid);
    IM_LOGI("MODE_CFG:            0x%08lx", (unsigned long)dsix->mode_cfg);
    IM_LOGI("VID_MODE_CFG:        0x%08lx", (unsigned long)dsix->vid_mode_cfg);
    IM_LOGI("VID_PKT_SIZE:        0x%08lx", (unsigned long)dsix->vid_pkt_size);
    IM_LOGI("VID_NUM_CHUNKS:      0x%08lx", (unsigned long)dsix->vid_num_chunks);
    IM_LOGI("VID_NULL_SIZE:       0x%08lx", (unsigned long)dsix->vid_null_size);
    IM_LOGI("VID_HSA_TIME:        0x%08lx", (unsigned long)dsix->vid_hsa_time);
    IM_LOGI("VID_HBP_TIME:        0x%08lx", (unsigned long)dsix->vid_hbp_time);
    IM_LOGI("VID_HLINE_TIME:      0x%08lx", (unsigned long)dsix->vid_hline_time);
    IM_LOGI("VID_VSA_LINES:       0x%08lx", (unsigned long)dsix->vid_vsa_lines);
    IM_LOGI("VID_VBP_LINES:       0x%08lx", (unsigned long)dsix->vid_vbp_lines);
    IM_LOGI("VID_VFP_LINES:       0x%08lx", (unsigned long)dsix->vid_vfp_lines);
    IM_LOGI("VID_VACTIVE_LINES:   0x%08lx", (unsigned long)dsix->vid_vactive_lines);
    IM_LOGI("EDPI_CMD_SIZE:       0x%08lx", (unsigned long)dsix->edpi_cmd_size);
    IM_LOGI("CMD_MODE_CFG:        0x%08lx", (unsigned long)dsix->cmd_mode_cfg);
    IM_LOGI("CMD_PKT_STATUS:      0x%08lx", (unsigned long)dsix->cmd_pkt_status);
    IM_LOGI("TO_CNT_CFG:          0x%08lx", (unsigned long)dsix->to_cnt_cfg);
    IM_LOGI("HS_RD_TO_CNT:        0x%08lx", (unsigned long)dsix->hs_rd_to_cnt);
    IM_LOGI("LP_RD_TO_CNT:        0x%08lx", (unsigned long)dsix->lp_rd_to_cnt);
    IM_LOGI("HS_WR_TO_CNT:        0x%08lx", (unsigned long)dsix->hs_wr_to_cnt);
    IM_LOGI("LP_WR_TO_CNT:        0x%08lx", (unsigned long)dsix->lp_wr_to_cnt);
    IM_LOGI("BTA_TO_CNT:          0x%08lx", (unsigned long)dsix->bta_to_cnt);
    IM_LOGI("SDF_3D:              0x%08lx", (unsigned long)dsix->sdf_3d);
    IM_LOGI("LPCLK_CTRL:          0x%08lx", (unsigned long)dsix->lpclk_ctrl);
    IM_LOGI("PHY_TMR_LPCLK_CFG:   0x%08lx", (unsigned long)dsix->phy_tmr_lpclk_cfg);
    IM_LOGI("PHY_TMR_CFG:         0x%08lx", (unsigned long)dsix->phy_tmr_cfg);
    IM_LOGI("PHY_RSTZ:            0x%08lx", (unsigned long)dsix->phy_rstz);
    IM_LOGI("PHY_IF_CFG:          0x%08lx", (unsigned long)dsix->phy_if_cfg);
    IM_LOGI("PHY_ULPS_CTRL:       0x%08lx", (unsigned long)dsix->phy_ulps_ctrl);
    IM_LOGI("PHY_TX_TRIGGERS:     0x%08lx", (unsigned long)dsix->phy_tx_triggers);
    IM_LOGI("PHY_STATUS:          0x%08lx", (unsigned long)dsix->phy_status);
    IM_LOGI("PHY_TST_CTRL0:       0x%08lx", (unsigned long)dsix->phy_tst_ctrl0);
    IM_LOGI("PHY_TST_CTRL1:       0x%08lx", (unsigned long)dsix->phy_tst_ctrl1);
    IM_LOGI("INT_ST0:             0x%08lx", (unsigned long)dsix->int_st0);
    IM_LOGI("INT_ST1:             0x%08lx", (unsigned long)dsix->int_st1);
    IM_LOGI("INT_MSK0:            0x%08lx", (unsigned long)dsix->int_msk0);
    IM_LOGI("INT_MSK1:            0x%08lx", (unsigned long)dsix->int_msk1);
    IM_LOGI("VID_SHADOW_CTRL:     0x%08lx", (unsigned long)dsix->vid_shadow_ctrl);
    IM_LOGI("DSI register dump end");
    return IM_OK;
#else
    (void)dsix;
    return IM_ERR_UNSUPPORTED;
#endif
}
