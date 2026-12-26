#include "hal_usb_phy.h"

#include "hal_cpm_usb.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_usb_phy.h"
#include "os/thread.h"

#define USB_PHY_LOG_PREFIX                 "USB PHY HAL: "
#define USB_PHY_POWER_DETECT_DELAY_MS      20U
#define USB_PHY_POR_DELAY_US               10U
#define USB_PHY_UTMI_RESET_DELAY_US        550U
#define USB_PHY_RESET_STABLE_DELAY_MS      550U
#define USB_PHY_HOST_MODE_DELAY_MS          20U

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS)
static void hal_usb_phy_dump_reg(uint32_t offset, const char *reg_name, uint32_t value)
{
    IM_LOGI("USB_PHY[0x%03x] %-24s = 0x%08x",
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}
#endif

static error_code_t hal_usb_phy_set_mode_internal(enum otg_phy_mode mode)
{
    switch (mode) {
    case OTG_PHY_MODE_PERIPHERAL:
        return hal_cpm_usb_phy_force_iddig(true);
    case OTG_PHY_MODE_HOST:
        os_msleep(USB_PHY_HOST_MODE_DELAY_MS);
        return hal_cpm_usb_phy_force_iddig(false);
    case OTG_PHY_MODE_OTG:
        return hal_cpm_usb_phy_release_iddig();
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t hal_usb_phy_apply_default_mode(void)
{
    enum otg_phy_mode mode;

#if defined(CONFIG_USB_DUAL_ROLE) || defined(CONFIG_USB_PERIPHERAL)
    mode = OTG_PHY_MODE_PERIPHERAL;
#else
    mode = OTG_PHY_MODE_HOST;
#endif

    return hal_usb_phy_set_mode_internal(mode);
}

static void hal_usb_phy_apply_board_parameters(void)
{
    /* Configure HS transmit pre-emphasis and eye height. */
    ll_usb_phy_set_tx_pre_emphasis(USB_PHY, USB_PHY_TX_PRE_EMPHASIS_ALWAYS);
    ll_usb_phy_set_tx_hs_pre_emphasis_strength(
        USB_PHY, USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_6);
    ll_usb_phy_set_hs_eye_height(USB_PHY, USB_PHY_HS_EYE_HEIGHT_475MV);

    /* Force valid VBUS/session signals and power down voltage detection. */
    ll_usb_phy_force_vbus_valid(USB_PHY);
    ll_usb_phy_force_a_b_session_valid(USB_PHY);
    ll_usb_phy_enable_vbus_detect_power_down(USB_PHY);

    /* Filter host disconnect indications and select the 675 mV threshold. */
    ll_usb_phy_enable_host_disconnect_debounce(USB_PHY);
    ll_usb_phy_set_host_disconnect_trigger(USB_PHY,
                                           USB_PHY_DISCONNECT_TRIGGER_675MV);
}

enum usb_device_power hal_usb_phy_power_detect(void)
{
    enum usb_device_power type = USB_POWER_UNKNOWN;

    ll_usb_phy_write_bc_detect_control(USB_PHY,  USB_PHY_BC_DETECT_CONTROL_DATA_CONTACT);
    sys_time_delay_ms(USB_PHY_POWER_DETECT_DELAY_MS);

    if (ll_usb_phy_bc_data_contact_detected(USB_PHY)) {
        ll_usb_phy_write_bc_detect_control(USB_PHY, USB_PHY_BC_DETECT_CONTROL_PRIMARY);
        sys_time_delay_ms(USB_PHY_POWER_DETECT_DELAY_MS);

        if (ll_usb_phy_bc_primary_detected(USB_PHY)) {
            ll_usb_phy_write_bc_detect_control(USB_PHY, USB_PHY_BC_DETECT_CONTROL_SECONDARY);
            sys_time_delay_ms(USB_PHY_POWER_DETECT_DELAY_MS);

            if (ll_usb_phy_bc_secondary_detected(USB_PHY)) {
                type = USB_POWER_DCP;
            } else {
                type = USB_POWER_CDP;
            }
        } else {
            type = USB_POWER_SDP;
        }
    }

    ll_usb_phy_write_bc_detect_control(USB_PHY, USB_PHY_BC_DETECT_CONTROL_IDLE);
    return type;
}

void hal_usb_phy_suspend(int suspend, int wakeup)
{
    error_code_t ret;

    (void)wakeup;

    if (suspend != 0) {
        ll_usb_phy_disable_legacy_receiver_driver(USB_PHY);
        ret = hal_cpm_usb_phy_set_suspend(true);
        if (ret != IM_OK) {
            IM_LOGE(USB_PHY_LOG_PREFIX
                    "hal_cpm_usb_phy_set_suspend(suspend=%u) failed, ret=%d",
                    1U,
                    ret);
        }
        return;
    }

    ret = hal_cpm_usb_phy_set_suspend(false);
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_set_suspend(suspend=%u) failed, ret=%d",
                0U,
                ret);
        return;
    }

    ll_usb_phy_enable_legacy_receiver_driver(USB_PHY);
}

int hal_usb_phy_resume_status(void)
{
    return 0;
}

void hal_usb_phy_reset(void)
{
    error_code_t disable_ret;
    error_code_t ret;

    ret = hal_cpm_usb_phy_enable_refclk();
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_enable_refclk() failed, ret=%d",
                ret);
        return;
    }

    ret = hal_cpm_usb_phy_set_suspend(false);
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_set_suspend(suspend=%u) failed, ret=%d",
                0U,
                ret);
        disable_ret = hal_cpm_usb_phy_disable_refclk();
        if (disable_ret != IM_OK) {
            IM_LOGE(USB_PHY_LOG_PREFIX
                    "hal_cpm_usb_phy_disable_refclk() failed, ret=%d",
                    disable_ret);
        }
        return;
    }

    sys_time_delay_ms(USB_PHY_RESET_STABLE_DELAY_MS);
}

int hal_usb_phy_set_mode(enum otg_phy_mode mode)
{
    error_code_t ret = hal_usb_phy_set_mode_internal(mode);

    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_usb_phy_set_mode_internal(mode=%u) failed, ret=%d",
                (unsigned int)mode,
                ret);
        return -1;
    }

    return 0;
}

error_code_t hal_usb_phy_regs_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS)
    usb_phy_regs_t *usb_phyx = USB_PHY;

    IM_LOGI("USB_PHY register dump begin");
    IM_LOGI("USB_PHY addr:   0x%08x", (unsigned int)(uintptr_t)usb_phyx);

    hal_usb_phy_dump_reg(0x030U, "TX_PRE_EMPHASIS", usb_phyx->tx_pre_emphasis);
    hal_usb_phy_dump_reg(0x040U, "TX_HS_PRE_EMPHASIS", usb_phyx->tx_hs_pre_emphasis);
    hal_usb_phy_dump_reg(0x044U, "RX_CLOCK_PHASE", usb_phyx->rx_clock_phase);
    hal_usb_phy_dump_reg(0x048U, "TX_CLOCK_PHASE", usb_phyx->tx_clock_phase);
    hal_usb_phy_dump_reg(0x060U, "DISCONNECT_TRIGGER", usb_phyx->disconnect_trigger);
    hal_usb_phy_dump_reg(0x064U, "RX_SQUELCH_TRIGGER", usb_phyx->rx_squelch_trigger);
    hal_usb_phy_dump_reg(0x068U, "DISCONNECT_TRIGGER_EXT", usb_phyx->disconnect_trigger_ext);
    hal_usb_phy_dump_reg(0x070U, "PHY_DETECT", usb_phyx->phy_detect);
    hal_usb_phy_dump_reg(0x078U, "OTG_SESSION", usb_phyx->otg_session);
    hal_usb_phy_dump_reg(0x0A0U, "BG_CONTROL", usb_phyx->bg_control);
    hal_usb_phy_dump_reg(0x100U, "PLL_CONTROL0", usb_phyx->pll_control0);
    hal_usb_phy_dump_reg(0x104U, "PLL_CONTROL1", usb_phyx->pll_control1);
    hal_usb_phy_dump_reg(0x108U, "VBUS_CONTROL", usb_phyx->vbus_control);
    hal_usb_phy_dump_reg(0x10CU, "SESSION_VALID_CONTROL", usb_phyx->session_valid_control);
    hal_usb_phy_dump_reg(0x110U, "VBUS_VALID_CONTROL", usb_phyx->vbus_valid_control);
    hal_usb_phy_dump_reg(0x114U, "CLOCK_ENABLE", usb_phyx->clock_enable);
    hal_usb_phy_dump_reg(0x11CU, "HS_ODT_FSLS_STRENGTH", usb_phyx->hs_odt_fsls_strength);
    hal_usb_phy_dump_reg(0x120U, "SQUELCH_SLEW_TUNING", usb_phyx->squelch_slew_tuning);
    hal_usb_phy_dump_reg(0x124U, "HS_EYE_HEIGHT", usb_phyx->hs_eye_height);
    hal_usb_phy_dump_reg(0x1C0U, "DPDM_PULLDOWN_CONTROL", usb_phyx->dpdm_pulldown_control);
    hal_usb_phy_dump_reg(0x1C4U, "PLL_WAVE_FILTER", usb_phyx->pll_wave_filter);
    hal_usb_phy_dump_reg(0x1CCU, "SOF_DISCONNECT_CONTROL", usb_phyx->sof_disconnect_control);

    IM_LOGI("USB_PHY register dump end");
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

void hal_usb_phy_init(void)
{
    error_code_t ret;

    ret = hal_cpm_usb_phy_write_parameter_control1(0x00000000U);
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_write_parameter_control1(value=0x%08x) "
                "failed, ret=%d",
                0x00000000U,
                ret);
        return;
    }

    ret = hal_cpm_usb_phy_write_parameter_control(0x00400000U);
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_write_parameter_control(value=0x%08x) "
                "failed, ret=%d",
                0x00400000U,
                ret);
        return;
    }

    sys_time_delay_us(USB_PHY_POR_DELAY_US);

    ret = hal_cpm_usb_phy_write_parameter_control(0x00000000U);
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_write_parameter_control(value=0x%08x) "
                "failed, ret=%d",
                0x00000000U,
                ret);
        return;
    }

    ret = hal_cpm_usb_phy_write_parameter_control1(0x30000000U);
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_write_parameter_control1(value=0x%08x) "
                "failed, ret=%d",
                0x30000000U,
                ret);
        return;
    }

    ret = hal_cpm_usb_phy_assert_utmi_reset();
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_assert_utmi_reset() failed, ret=%d",
                ret);
        return;
    }

    sys_time_delay_us(USB_PHY_UTMI_RESET_DELAY_US);

    ret = hal_cpm_usb_phy_release_utmi_reset();
    if (ret != IM_OK) {
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_cpm_usb_phy_release_utmi_reset() failed, ret=%d",
                ret);
        return;
    }

    ret = hal_usb_phy_apply_default_mode();
    if (ret != IM_OK) {
#if defined(CONFIG_USB_DUAL_ROLE) || defined(CONFIG_USB_PERIPHERAL)
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_usb_phy_set_mode_internal(mode=%u) failed, ret=%d",
                (unsigned int)OTG_PHY_MODE_PERIPHERAL,
                ret);
#else
        IM_LOGE(USB_PHY_LOG_PREFIX
                "hal_usb_phy_set_mode_internal(mode=%u) failed, ret=%d",
                (unsigned int)OTG_PHY_MODE_HOST,
                ret);
#endif
        return;
    }

    sys_time_delay_us(USB_PHY_POR_DELAY_US);

    ll_usb_phy_set_rx_squelch_trigger(USB_PHY,
                                    USB_PHY_RX_SQUELCH_TRIGGER_112_5MV);
    ll_usb_phy_enable_io_high_z(USB_PHY);
    ll_usb_phy_clear_legacy_detect_config(USB_PHY);
    hal_usb_phy_apply_board_parameters();

    return;
}
