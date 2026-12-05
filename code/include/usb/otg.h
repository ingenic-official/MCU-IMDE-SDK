#ifndef _USB_OTG_H
#define _USB_OTG_H

#include "im_types.h"
#include <usb/usb_errno_compat.h>
#include <stdbool.h>
#include <common.h>

#ifdef __cplusplus
extern "C" {
#endif

/* OTG defines lots of enumeration states before device reset */
enum usb_otg_state {
    OTG_STATE_UNDEFINED = 0,

    /* single-role peripheral, and dual-role default-b */
    OTG_STATE_B_IDLE,
    OTG_STATE_B_SRP_INIT,
    OTG_STATE_B_PERIPHERAL,
    /* extra dual-role default-b states */
    OTG_STATE_B_WAIT_ACON,
    OTG_STATE_B_HOST,

    /* dual-role default-a */
    OTG_STATE_A_IDLE,
    OTG_STATE_A_WAIT_VRISE,
    OTG_STATE_A_WAIT_BCON,
    OTG_STATE_A_HOST,
    OTG_STATE_A_SUSPEND,
    OTG_STATE_A_PERIPHERAL,
    OTG_STATE_A_WAIT_VFALL,
    OTG_STATE_A_VBUS_ERR,
};

struct usb_otg {
    uint8_t default_a;
    struct usb_bus *host;
    struct usb_gadget *gadget;
    enum usb_otg_state state;
    /* bind/unbind the host controller */
    int (*set_host)(struct usb_otg *otg, struct usb_bus *host);
    /* bind/unbind the peripheral controller */
    int (*set_peripheral)(struct usb_otg *otg, struct usb_gadget *gadget);
    /* effective for A-peripheral, ignored for B devices */
    int (*set_vbus)(struct usb_otg *otg, bool enabled);
    /* for B devices only:  start session with A-Host */
    int (*start_srp)(struct usb_otg *otg);
    /* start or continue HNP role switch */
    int (*start_hnp)(struct usb_otg *otg);
};

/**
 * struct usb_otg_caps - describes the otg capabilities of the device
 * @otg_rev: The OTG revision number the device is compliant with, it's
 *    in binary-coded decimal (i.e. 2.0 is 0200H).
 * @hnp_support: Indicates if the device supports HNP.
 * @srp_support: Indicates if the device supports SRP.
 * @adp_support: Indicates if the device supports ADP.
 */
struct usb_otg_caps {
    uint16_t otg_rev;
    bool hnp_support;
    bool srp_support;
    bool adp_support;
};

extern const char *usb_otg_state_string(enum usb_otg_state state);

/* Context: can sleep */
static inline int otg_start_hnp(struct usb_otg *otg)
{
    if ((otg != NULL) && (otg->start_hnp != NULL)) {
        return otg->start_hnp(otg);
    }

    return -1;
}

/* Context: can sleep */
static inline int otg_set_vbus(struct usb_otg *otg, bool enabled)
{
    if ((otg != NULL) && (otg->set_vbus != NULL)) {
        return otg->set_vbus(otg, enabled);
    }

    return -1;
}

/* for HCDs */
static inline int otg_set_host(struct usb_otg *otg, struct usb_bus *host)
{
    if ((otg != NULL) && (otg->set_host != NULL)) {
        return otg->set_host(otg, host);
    }

    return -1;
}

/* for usb peripheral controller drivers */

/* Context: can sleep */
static inline int otg_set_peripheral(struct usb_otg *otg,
                                     struct usb_gadget *periph)
{
    if ((otg != NULL) && (otg->set_peripheral != NULL)) {
        return otg->set_peripheral(otg, periph);
    }

    return -1;
}

static inline int otg_start_srp(struct usb_otg *otg)
{
    if ((otg != NULL) && (otg->start_srp != NULL)) {
        return otg->start_srp(otg);
    }

    return -1;
}

enum usb_dr_mode {
    USB_DR_MODE_UNKNOWN,
    USB_DR_MODE_HOST,
    USB_DR_MODE_PERIPHERAL,
    USB_DR_MODE_OTG,
};

#ifdef __cplusplus
}
#endif

#endif /* _USB_OTG_H */
