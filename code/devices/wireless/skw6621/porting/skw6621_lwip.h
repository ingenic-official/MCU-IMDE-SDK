/*
 * SKW6621 porting-internal lwIP bridge.
 *
 * Not part of the vendor library's wifi_hal.h ABI and not an SDK HAL-layer
 * interface: the only consumer is im_wifi_skw6621.c, which already holds the
 * vendor lwIP netif.
 */
#ifndef SKW6621_LWIP_H
#define SKW6621_LWIP_H

#include "im_error.h"

struct netif;

/* Stop this netif's DHCP server synchronously in lwIP core context.
 * Call from task context without holding the lwIP core lock. If no server
 * exists, leave the netif (including any STA address) unchanged. */
error_code_t skw6621_lwip_dhcpd_stop(struct netif *netif);

#endif /* SKW6621_LWIP_H */
