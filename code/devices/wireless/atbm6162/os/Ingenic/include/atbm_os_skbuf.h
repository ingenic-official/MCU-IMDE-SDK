/**
 * @file atbm_os_skbuf.h
 * @brief ATBM network buffer / device types — Phase 6 lwIP netif integration.
 *
 * Forward declarations and function prototypes for the ATBM net-device
 * abstraction.  The full struct definitions live in the vendor headers
 * (atbm_hal.h / atbm_skbuf.h).
 */
#ifndef ATBM_OS_SKBUFF_H
#define ATBM_OS_SKBUFF_H

#include "atbm_type.h"

/* Forward declaration — lwIP struct netif */
struct netif;
typedef struct netif ATBM_NETIF;

/* Forward declaration for ATBM private net device */
struct atbm_net_device;

struct atbm_net_device *atbm_alloc_netdev(atbm_int32 size);
atbm_void               atbm_skbbuffer_init(void);
atbm_void              *netdev_drv_priv(struct atbm_net_device *ndev);
atbm_void                atbm_free_netdev(struct atbm_net_device *netdev);

/*
 * Phase 6 netif integration — called from the ATBM driver init and the
 * tcp_opt callback table.  Declarations live here so os/Ingenic/ callers
 * don't need to include the full atbm_wifi_driver_api.h.
 */
int       atbm_wifi_netif_init(struct atbm_net_device *dev);
void      atbm_wifi_netif_deinit(struct atbm_net_device *dev);

/*
 * TX datapath — linkoutput callback registered on the netif.  Declared
 * here because the .c file forward-declares it; external callers that
 * need the prototype (e.g. unit tests) can include this header.
 */
struct pbuf;
int       atbm_wifi_tx_pkt_netvif(struct netif *netif, struct pbuf *p);

#endif /* ATBM_OS_SKBUFF_H */
