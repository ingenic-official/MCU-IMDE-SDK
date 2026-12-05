#ifndef USB_F_ACCESSORY_H
#define USB_F_ACCESSORY_H

#include <usb/gadget_accessory.h>

struct usb_function;
struct accessory_config;

struct usb_function *accessory_function_alloc(struct accessory_config *config);
void accessory_function_free(struct usb_function *function);

#endif /* USB_F_ACCESSORY_H */
