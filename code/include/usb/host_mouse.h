#ifndef _HOST_MOUSE_H_
#define _HOST_MOUSE_H_

#include <common.h>
#include <usb/usb_errno_compat.h>
#include <os.h>

#ifdef CONFIG_USB_HOST_HID_MOUSE

typedef void (*mouse_notify_callback_t)(unsigned char btn_state,
					signed char rel_x,
					signed char rel_y,
					signed char rel_wheel);

void usb_mouse_register_callback(mouse_notify_callback_t callback);

#endif

#endif /* _HOST_MOUSE_H_ */
