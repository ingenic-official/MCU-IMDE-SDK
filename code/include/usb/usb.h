#ifndef _USB_H_
#define _USB_H_

#ifdef CONFIG_USB_DRIVER

#include <usb/ch9.h>
#include <stdbool.h>

extern int usb_core_init(void);
extern void usb_core_exit(void);
extern void usb_core_suspend(void);
extern void usb_core_resume(void);

extern bool usb_core_is_host_mode(void);
extern bool usb_core_is_device_mode(void);

#ifdef CONFIG_USB_HOST_FAST_ENUM
/* 断开所有根集线器下的下游设备，供重新枚举前清空拓扑使用。
 * 上下文要求：线程上下文（内部持 usb_bus_list_lock，并调用可能睡眠的
 * usb_disconnect()），禁止在中断上下文调用。 */
extern void usb_host_fast_disconnect_all_devices(void);
#endif

#ifdef CONFIG_USB_IS_HOST
extern void usb_host_init(void);
#endif

#ifdef CONFIG_USB_IS_DEVICE
/* 注意： 需要在usb_core_init之前设置callback */
typedef void (*usb_state_callback_t)(enum usb_device_state state);
typedef void (*usb_power_callback_t)(enum usb_device_power type, unsigned mA);

extern void usb_device_set_state_callback(usb_state_callback_t state_cb);
extern void usb_device_set_power_callback(usb_power_callback_t power_cb);
extern const char *usb_state_string(enum usb_device_state state);
extern const char *usb_power_string(enum usb_device_power type);

extern void usb_device_vbus_status_update(int status);

#endif

#endif
#endif
