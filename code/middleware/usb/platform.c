#include "base.h"
#include <assert.h>
#include "hal_cpm.h"
#include "im_irq.h"
#include "im_hrtimer.h"
#include <usb/usb.h>
#include <usb/platform.h>

#include "hal_usb_phy.h"

#include "core.h"
#include "hcd.h"
#include "gadget.h"
#include "im_time.h"
#ifdef CONFIG_USB_IRQ_THREAD_MODE
#include "im_irq_port.h"
#endif

static struct usb_phy_ops usb0_phy_ops = {
	.phy_init = hal_usb_phy_init,
	.phy_reset = hal_usb_phy_reset,
	.phy_suspend = hal_usb_phy_suspend,
	.phy_resume_status = hal_usb_phy_resume_status,
	.phy_power_detect = hal_usb_phy_power_detect,
};

#if defined(CONFIG_USB_HOST_VBUS_POWER_GPIOA)
#define USB_HOST_VBUS_POWER_PORT IM_GPIO_PORT_A
#elif defined(CONFIG_USB_HOST_VBUS_POWER_GPIOB)
#define USB_HOST_VBUS_POWER_PORT IM_GPIO_PORT_B
#elif defined(CONFIG_USB_HOST_VBUS_POWER_GPIOC)
#define USB_HOST_VBUS_POWER_PORT IM_GPIO_PORT_C
#elif defined(CONFIG_USB_HOST_VBUS_POWER_GPIOD)
#define USB_HOST_VBUS_POWER_PORT IM_GPIO_PORT_D
#elif defined(CONFIG_USB_HOST_VBUS_POWER_GPIOE)
#define USB_HOST_VBUS_POWER_PORT IM_GPIO_PORT_E
#endif

const struct platform_info soc_usb_info[] = {
#ifdef CONFIG_USB0
	{
		.driver_info.regs = (void *)OTG_IOBASE,
		.driver_info.gate_id = HAL_CPM_ID_GATE_OTG,
		.driver_info.irq = IRQ_OTG,
		.driver_info.phy_ops = &usb0_phy_ops,

#if defined(CONFIG_USB_HOST)
		.config_info.dr_mode = USB_DR_MODE_HOST,
#if defined(USB_HOST_VBUS_POWER_PORT) && \
	defined(CONFIG_USB_HOST_VBUS_POWER_PIN) && \
	(CONFIG_USB_HOST_VBUS_POWER_PIN >= 0)
		.config_info.vbus_power = {
			.port = USB_HOST_VBUS_POWER_PORT,
			.pin_index = CONFIG_USB_HOST_VBUS_POWER_PIN,
#ifdef CONFIG_USB_HOST_VBUS_POWER_ACTIVE_LOW
			.active_level = false,
#else
			.active_level = true,
#endif
		},
#endif
#elif defined(CONFIG_USB_PERIPHERAL)
		.config_info.dr_mode = USB_DR_MODE_PERIPHERAL,
#else
		.config_info.dr_mode = USB_DR_MODE_OTG,
#if defined(USB_HOST_VBUS_POWER_PORT) && \
	defined(CONFIG_USB_HOST_VBUS_POWER_PIN) && \
	(CONFIG_USB_HOST_VBUS_POWER_PIN >= 0)
		.config_info.vbus_power = {
			.port = USB_HOST_VBUS_POWER_PORT,
			.pin_index = CONFIG_USB_HOST_VBUS_POWER_PIN,
#ifdef CONFIG_USB_HOST_VBUS_POWER_ACTIVE_LOW
			.active_level = false,
#else
			.active_level = true,
#endif
		},
#endif
#endif

#ifdef CONFIG_USB_DISABLE_VBUS
		.config_info.disable_vbus = true,
#endif

#ifdef CONFIG_USB_FORCE_FULL_SPEED
		.config_info.speed = DWC2_SPEED_PARAM_FULL,
#else
		.config_info.speed = DWC2_SPEED_PARAM_HIGH,
#endif
	},
#endif
};

int get_soc_usb_num(void)
{
	return (int)(sizeof(soc_usb_info) / sizeof(soc_usb_info[0]));
}

static void dwc2_get_dr_mode(struct dwc2_hsotg *hsotg)
{
	switch (hsotg->usb_info->config_info.dr_mode) {
	case USB_DR_MODE_HOST: {
		hsotg->dr_mode = USB_DR_MODE_HOST;
		break;
	}
	case USB_DR_MODE_PERIPHERAL: {
		hsotg->dr_mode = USB_DR_MODE_PERIPHERAL;
		break;
	}
	default:{
		hsotg->dr_mode = USB_DR_MODE_OTG;
		break;
	}
	}
}

static void __dwc2_lowlevel_hw_enable(struct dwc2_hsotg *hsotg)
{
	struct usb_phy_ops *phy_ops = hsotg->usb_info->driver_info.phy_ops;

	(void)hal_cpm_clk_enable(hsotg->gate_id);

	if (phy_ops->phy_init)
		phy_ops->phy_init();
}

/**
 * dwc2_lowlevel_hw_enable - enable platform lowlevel hw resources
 * @hsotg: The driver state
 *
 * A wrapper for platform code responsible for controlling
 * low-level USB platform resources (phy, clock, regulators)
 */
void dwc2_lowlevel_hw_enable(struct dwc2_hsotg *hsotg)
{
	__dwc2_lowlevel_hw_enable(hsotg);
	hsotg->ll_hw_enabled = true;
}

static void __dwc2_lowlevel_hw_disable(struct dwc2_hsotg *hsotg)
{
	(void)hal_cpm_clk_disable(hsotg->gate_id);
}

/**
 * dwc2_lowlevel_hw_disable - disable platform lowlevel hw resources
 * @hsotg: The driver state
 *
 * A wrapper for platform code responsible for controlling
 * low-level USB platform resources (phy, clock, regulators)
 */
void dwc2_lowlevel_hw_disable(struct dwc2_hsotg *hsotg)
{
	__dwc2_lowlevel_hw_disable(hsotg);
	hsotg->ll_hw_enabled = false;
}

static void dwc2_lowlevel_hw_init(struct dwc2_hsotg *hsotg)
{
	struct usb_phy_ops *phy_ops = hsotg->usb_info->driver_info.phy_ops;

	hsotg->gate_id = hsotg->usb_info->driver_info.gate_id;

	if (phy_ops->phy_reset)
		phy_ops->phy_reset();
}

/**
 * dwc2_driver_remove() - Called when the DWC_otg core is unregistered with the
 * DWC_otg driver
 */
int dwc2_driver_remove(struct dwc2_hsotg *hsotg)
{
	struct dwc2_gregs_backup *gr;

	gr = &hsotg->gr_backup;
	/* Exit Hibernation when driver is removed. */
	if (hsotg->hibernated) {
		if (gr->gotgctl & GOTGCTL_CURMODE_HOST)
			dwc2_exit_hibernation(hsotg, 0, 0, 1);
		else
			dwc2_exit_hibernation(hsotg, 0, 0, 0);
	}

	/* Exit Partial Power Down when driver is removed. */
	if (hsotg->in_ppd) {
		dwc2_exit_partial_power_down(hsotg, 0, true);
	}

	/* Exit clock gating when driver is removed. */
	if (hsotg->params.power_down == DWC2_POWER_DOWN_PARAM_NONE &&
	    hsotg->bus_suspended) {
		if (dwc2_is_device_mode(hsotg))
			dwc2_gadget_exit_clock_gating(hsotg, 0);
		else
			dwc2_host_exit_clock_gating(hsotg, 0);
	}

	if (hsotg->hcd_enabled)
		dwc2_hcd_remove(hsotg);
	if (hsotg->gadget_enabled)
		dwc2_hsotg_remove(hsotg);

	destroy_workqueue(&hsotg->wq_otg);

	if (hsotg->ll_hw_enabled)
		dwc2_lowlevel_hw_disable(hsotg);

#ifdef CONFIG_USB_IRQ_THREAD_MODE
	hsotg->irq_handle_running = 0;
	os_thread_wakeup(hsotg->irq_handle);
	os_thread_join(hsotg->irq_handle, NULL);
#endif

	(void)sys_irq_disable((uint32_t)hsotg->usb_info->driver_info.irq);
	(void)sys_irq_release((uint32_t)hsotg->usb_info->driver_info.irq);

	return 0;
}

void usb_common_irq(struct dwc2_hsotg *hsotg)
{
	if (dwc2_handle_common_intr(hsotg) == IRQ_HANDLED)
		return;

#ifdef CONFIG_USB_IS_DEVICE
	if (dwc2_hsotg_irq(hsotg) == IRQ_HANDLED)
		return;
#endif

#ifdef CONFIG_USB_IS_HOST
	if (dwc2_handle_hcd_intr(hsotg) == IRQ_HANDLED)
		return;
#endif
}

void usb_irq_handle(uint32_t irq, void *data)
{
	struct dwc2_hsotg *hsotg = (struct dwc2_hsotg *)data;

#ifdef CONFIG_USB_IRQ_THREAD_MODE
	(void)sys_irq_disable(irq);
	os_thread_wakeup(hsotg->irq_handle);
#else
	(void)irq;
	usb_common_irq(hsotg);
#endif
}

#ifdef CONFIG_USB_IRQ_THREAD_MODE
int intc_irq_get_src(int irq)
{
    bool pending = false;

    if (im_irq_port_is_irq_pending((uint32_t)irq, &pending) != IM_OK)
        return 0;

    return pending ? 1 : 0;
}

void usb_irq_thread(void *data)
{
	struct dwc2_hsotg *hsotg = (struct dwc2_hsotg *)data;

	while (hsotg->irq_handle_running) {
		os_thread_wait();

		if (!hsotg->irq_handle_running)
			break;

		while (intc_irq_get_src(IRQ_OTG))
			usb_common_irq(hsotg);

		(void)sys_irq_enable(IRQ_OTG);
	}
}
#endif

int dwc2_driver_probe(struct dwc2_hsotg *hsotg)
{
	int retval;

	spin_lock_init_recursive(&hsotg->lock);

	dwc2_lowlevel_hw_init(hsotg);

	dwc2_lowlevel_hw_enable(hsotg);

	dwc2_get_dr_mode(hsotg);

	/*
	 * Reset before dwc2_get_hwparams() then it could get power-on real
	 * reset value form registers.
	 */
	dwc2_core_reset(hsotg, false);

	/* Detect config values from hardware */
	dwc2_get_hwparams(hsotg);

	/*
	 * For OTG cores, set the force mode bits to reflect the value
	 * of dr_mode. Force mode bits should not be touched at any
	 * other time after this.
	 */
	dwc2_force_dr_mode(hsotg);

	dwc2_init_params(hsotg);

	create_workqueue(&hsotg->wq_otg);

	if (hsotg->dr_mode != USB_DR_MODE_HOST) {
		retval = dwc2_gadget_init(hsotg);
		if (retval)
			goto error;
		hsotg->gadget_enabled = 1;
	}

	if (hsotg->dr_mode != USB_DR_MODE_PERIPHERAL) {
		retval = dwc2_hcd_init(hsotg);
		if (retval) {
			if (hsotg->gadget_enabled)
				dwc2_hsotg_remove(hsotg);
			goto error;
		}
		hsotg->hcd_enabled = 1;
	}

	hsotg->hibernated = 0;

	/* Gadget code manages lowlevel hw on its own */
	if (hsotg->dr_mode == USB_DR_MODE_PERIPHERAL)
		dwc2_lowlevel_hw_disable(hsotg);

#ifdef CONFIG_USB_IRQ_THREAD_MODE
	hsotg->irq_handle_running = 1;
	hsotg->irq_handle = os_thread_create("usb irq thread", 8192, usb_irq_thread, hsotg);
	//os_thread_set_priority(hsotg->irq_handle, OS_priority_high);
#endif
	retval = sys_irq_request((uint32_t)hsotg->usb_info->driver_info.irq,
				usb_irq_handle,
				"USB_IRQ_HANDLE",
				hsotg);
	if (retval != IM_OK)
		goto error;

	retval = sys_irq_enable((uint32_t)hsotg->usb_info->driver_info.irq);
	if (retval != IM_OK)
		goto error_release_irq;

	(void)im_cpu_irq_enable_mexternal();

	return 0;

error_release_irq:
	(void)sys_irq_release((uint32_t)hsotg->usb_info->driver_info.irq);
error:
	dwc2_lowlevel_hw_disable(hsotg);
	return retval;
}

void dwc2_suspend(struct dwc2_hsotg *dwc2)
{
	struct usb_phy_ops *phy_ops = dwc2->usb_info->driver_info.phy_ops;

	if (dwc2_is_device_mode(dwc2) && get_gadget_enabled(dwc2)) {
		dwc2->wakeup_enable = 1;
		if (phy_ops->phy_suspend)
			phy_ops->phy_suspend(1, 1);
	} else {
		if (phy_ops->phy_suspend)
			phy_ops->phy_suspend(1, 0);
	}

	if (dwc2->ll_hw_enabled){
		__dwc2_lowlevel_hw_disable(dwc2);
		dwc2->phy_off_for_suspend = true;
	}
}

void dwc2_resume(struct dwc2_hsotg *dwc2)
{
	struct usb_phy_ops *phy_ops = dwc2->usb_info->driver_info.phy_ops;

	if (dwc2->phy_off_for_suspend) {
		dwc2->phy_off_for_suspend = false;

		if (dwc2->ll_hw_enabled)
			__dwc2_lowlevel_hw_enable(dwc2);
	}

	if (dwc2->wakeup_enable) {
		if (phy_ops->phy_suspend)
			phy_ops->phy_suspend(0, 1);

		dwc2->wakeup_enable = 0;
	} else {
		if (phy_ops->phy_suspend)
			phy_ops->phy_suspend(0, 0);
	}

	if (dwc2_is_host_mode(dwc2)) {
		if (get_host_connect_status(dwc2) == 0)
			dwc2_vbus_supply_init(dwc2);
	}
}


/*-------------------------------------------------------------------------*/

static struct dwc2_hsotg *soc_hsotg;
static int soc_usb_num;

#ifdef CONFIG_USB_IS_DEVICE
static usb_power_callback_t soc_usb_power_callback;
static usb_state_callback_t soc_usb_state_callback;
#endif

int usb_core_init(void)
{
	int ret = 0, i = 0;

	if (soc_hsotg)
		return -EBUSY;

	soc_usb_num = get_soc_usb_num();

	assert(soc_usb_num);
	soc_hsotg = (struct dwc2_hsotg *)malloc(soc_usb_num * sizeof(struct dwc2_hsotg));

	assert(soc_hsotg);
	memset(soc_hsotg, 0, soc_usb_num * sizeof(struct dwc2_hsotg));

#ifdef CONFIG_USB_IS_DEVICE
	/* Currently, only the USB0 supports device mode. */
	soc_hsotg[0].gadget.power_callback = soc_usb_power_callback;
	soc_hsotg[0].gadget.state_callback = soc_usb_state_callback;
#endif

	for (i = 0; i < soc_usb_num; i++) {
		assert(soc_usb_info[i].driver_info.phy_ops);

		soc_hsotg[i].regs = soc_usb_info[i].driver_info.regs;
		soc_hsotg[i].usb_info = &soc_usb_info[i];

		ret = dwc2_driver_probe(&soc_hsotg[i]);
		assert(!ret);
	}

	return ret;
}

void usb_core_exit(void)
{
	int i = 0;

	assert(soc_hsotg);

	for (i = 0; i < soc_usb_num; i++) {
		dwc2_driver_remove(&soc_hsotg[i]);
	}

	free(soc_hsotg);
	soc_hsotg = NULL;

#ifdef CONFIG_USB_IS_DEVICE
	soc_usb_power_callback = NULL;
	soc_usb_state_callback = NULL;
#endif
}

bool usb_core_is_host_mode(void)
{
	if (!soc_hsotg)
		return false;

	return dwc2_is_host_mode(&soc_hsotg[0]);
}

bool usb_core_is_device_mode(void)
{
	if (!soc_hsotg)
		return false;

	return dwc2_is_device_mode(&soc_hsotg[0]);
}

void usb_core_suspend(void)
{
	int i = 0;

	assert(soc_hsotg);

	for (i = 0; i < soc_usb_num; i++) {
		dwc2_suspend(&soc_hsotg[i]);
	}
}

void usb_core_resume(void)
{
	int i = 0;

	assert(soc_hsotg);

	for (i = 0; i < soc_usb_num; i++) {
		dwc2_resume(&soc_hsotg[i]);
	}
}


#ifdef CONFIG_USB_IS_DEVICE

void usb_device_set_state_callback(usb_state_callback_t state_cb)
{
	soc_usb_state_callback = state_cb;
	if (soc_hsotg)
		soc_hsotg[0].gadget.state_callback = state_cb;
}
void usb_device_set_power_callback(usb_power_callback_t power_cb)
{
	soc_usb_power_callback = power_cb;
	if (soc_hsotg)
		soc_hsotg[0].gadget.power_callback = power_cb;
}

void usb_device_vbus_status_update(int status)
{
	if (!soc_hsotg)
		return;

	if (!dwc2_is_device_mode(&soc_hsotg[0]))
		return;

	usb_udc_vbus_handler(&soc_hsotg[0].gadget, status);
}

#endif
