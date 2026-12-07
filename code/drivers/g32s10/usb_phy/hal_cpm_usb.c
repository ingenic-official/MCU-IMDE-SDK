#include "hal_cpm_usb.h"

#include "im_config.h"
#include "im_log.h"
#include "ll_cpm.h"
#include "ll_pm.h"

#define CPM_USB_LOG_PREFIX   "CPM USB HAL: "

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS)
static void hal_cpm_usb_phy_dump_reg(uint32_t offset, const char *reg_name, uint32_t value)
{
    IM_LOGI("CPM[0x%03x] %-24s = 0x%08x", (unsigned int)offset, reg_name, (unsigned int)value);
}
#endif

error_code_t hal_cpm_usb_phy_enable_refclk(void)
{
    ll_cpm_ungate_usbphy_refclk();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_disable_refclk(void)
{
    ll_cpm_gate_usbphy_refclk();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_set_suspend(bool suspend)
{
    if (suspend) {
        ll_cpm_enable_usb_phy_suspend();
    } else {
        ll_cpm_disable_usb_phy_suspend();
    }

    return IM_OK;
}

error_code_t hal_cpm_usb_phy_write_parameter_control(uint32_t value)
{
    ll_cpm_set_usbpcr(value);
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_read_parameter_control(uint32_t *value_out)
{
    if (value_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *value_out = ll_cpm_get_usbpcr();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_write_parameter_control1(uint32_t value)
{
    ll_cpm_set_usbpcr1(value);
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_read_parameter_control1(uint32_t *value_out)
{
    if (value_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *value_out = ll_cpm_get_usbpcr1();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_assert_utmi_reset(void)
{
    ll_cpm_assert_usb_utmi_reset();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_release_utmi_reset(void)
{
    ll_cpm_release_usb_utmi_reset();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_force_iddig(bool peripheral)
{
    ll_cpm_enable_usb_iddig_control();
    ll_cpm_set_usb_iddig(peripheral ? CPM_USB_IDDIG_MINI_B : CPM_USB_IDDIG_MINI_A);
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_release_iddig(void)
{
    ll_cpm_disable_usb_iddig_control();
    return IM_OK;
}

error_code_t hal_cpm_usb_phy_regs_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS)
    cpm_regs_t *cpmx = CPM;

    IM_LOGI(CPM_USB_LOG_PREFIX "register dump begin");
    IM_LOGI("CPM addr:       0x%08x", (unsigned int)(uintptr_t)cpmx);

    hal_cpm_usb_phy_dump_reg(0x024U, "OPCR", cpmx->opcr);
    hal_cpm_usb_phy_dump_reg(0x03CU, "USBPCR", cpmx->usbpcr);
    hal_cpm_usb_phy_dump_reg(0x040U, "USBRDT", cpmx->usbrdt);
    hal_cpm_usb_phy_dump_reg(0x048U, "USBPCR1", cpmx->usbpcr1);

    IM_LOGI(CPM_USB_LOG_PREFIX "register dump end");
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
