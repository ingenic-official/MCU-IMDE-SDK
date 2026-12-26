/**************************************************************************************************************
 * altobeam RTOS wifi hmac source code
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed,
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/


#ifndef ATBM_OS_API_H
#define ATBM_OS_API_H

#include "atbm_type.h"
#include "atbm_os_sdio.h"
#include "os/thread.h"
#define HZ  1000

#define atbm_mdelay(ms) os_msleep(ms)

/* Freestanding build: a few vendor files use POSIX errno names. */
#ifndef EINVAL
#define EINVAL        ATBM_EINVAL
#endif
#ifndef EOPNOTSUPP
#define EOPNOTSUPP    ATBM_EOPNOTSUPP
#endif

#ifndef atbm_packed
#define atbm_packed __attribute__ ((packed))
#endif //__packed

struct __una_u16 { atbm_uint16 x; } atbm_packed ;
struct __una_u32  { atbm_uint32 x; } atbm_packed ;

static __INLINE  atbm_uint32 __get_unaligned_cpu32 (const atbm_void *p)
{
	 const struct __una_u32  *ptr = (const struct __una_u32  *)p;
	 return ptr->x;
}

static __INLINE atbm_uint32 get_unaligned_le32(const atbm_void *p)
{
	return __get_unaligned_cpu32 ((const atbm_uint8 *)p);
}
#define atbm_strdup  strdup
int atbmwifi_event_OsCallback(atbm_void *prv,int eventid,atbm_void *param);

/*
 * BLE/Wi-Fi coexistence: ble_msg_func() is defined in
 * ble_host/nimble_v42/nimble/transport/ioctl/ble_hci_hif.c.  It hands BLE
 * HCI packets from the Wi-Fi firmware RX path to the NimBLE host and is only
 * referenced by hal/atbm_ble_driver_api.c, which is built when
 * CONFIG_WIRELESS_ATBM6031_BLE is enabled.
 */
void ble_msg_func(atbm_uint8 *buffer);

#endif //ATBM_OS_API_H
