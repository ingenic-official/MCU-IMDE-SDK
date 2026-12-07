/**
 * @file platform.h
 * @brief Platform glue types for the DWC2 USB middleware.
 */
#ifndef USB_PLATFORM_H
#define USB_PLATFORM_H

#include "im_types.h"
#include "im_gpio.h"
#include "hal_cpm.h"
#include "usb/ch9.h"
#include "usb/otg.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef DWC2_SPEED_PARAM_HIGH
#define DWC2_SPEED_PARAM_HIGH 0
#define DWC2_SPEED_PARAM_FULL 1
#define DWC2_SPEED_PARAM_LOW  2
#endif

enum otg_phy_mode {
    OTG_PHY_MODE_PERIPHERAL = 0,
    OTG_PHY_MODE_HOST,
    OTG_PHY_MODE_OTG,
};

struct usb_phy_ops {
    void (*phy_init)(void);
    void (*phy_reset)(void);

    void (*phy_suspend)(int suspend, int wakeup);
    int (*phy_resume_status)(void);

    enum usb_device_power (*phy_power_detect)(void);
};

struct usb_driver_info {
    void *regs;
    hal_cpm_id_t gate_id;
    int irq;
    struct usb_phy_ops *phy_ops;
};

struct user_config_info {
    enum usb_dr_mode dr_mode;
    im_gpio_signal_t vbus_power;
    bool disable_vbus;
    int speed;
};

struct platform_info {
    struct usb_driver_info driver_info;
    struct user_config_info config_info;
};

extern const struct platform_info soc_usb_info[];

int get_soc_usb_num(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_PLATFORM_H */
