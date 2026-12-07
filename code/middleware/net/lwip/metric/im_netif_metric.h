/**
 * @file im_netif_metric.h
 * @brief lwIP netif metric middleware.
 */
#ifndef IM_NETIF_METRIC_H
#define IM_NETIF_METRIC_H

#include "im_error.h"
#include "im_types.h"
#include "lwip/ip4_addr.h"
#include "im_net_common_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

struct netif;

/** @brief Metric routing information attached to an lwIP netif. */
typedef struct {
    /** Route metric. Lower values are preferred. */
    uint8_t metric;
    /** Network-interface type used by adapter middleware. */
    im_netif_type_t type;
} im_netif_metric_info_t;

/**
 * @brief Initialize the netif metric routing middleware.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_netif_metric_init(void);

/**
 * @brief Set or update metric routing information for an lwIP netif.
 * @param netif lwIP netif to register.
 * @param type Network-interface type.
 * @param metric Route metric. Lower values are preferred.
 * @return IM_OK on success, IM_ERR_BUSY when the metric table is full, otherwise an error code.
 */
error_code_t im_netif_metric_set(struct netif *netif,
                                 im_netif_type_t type,
                                 uint8_t metric);

/**
 * @brief Get metric routing information for an lwIP netif.
 * @param netif lwIP netif to query.
 * @param info_out Output metric routing information.
 * @return IM_OK on success, IM_ERR_NOT_READY when @p netif is not registered, otherwise an error
 *         code.
 */
error_code_t im_netif_metric_get(const struct netif *netif,
                                 im_netif_metric_info_t *info_out);

/**
 * @brief Clear metric routing information for an lwIP netif.
 * @param netif lwIP netif to unregister.
 * @return IM_OK on success, IM_ERR_NOT_READY when @p netif is not registered, otherwise an error
 *         code.
 */
error_code_t im_netif_metric_clear(struct netif *netif);

/**
 * @brief Recompute the default lwIP netif from current metric candidates.
 */
void im_netif_metric_update_default(void);

/**
 * @brief Select an IPv4 route netif for lwIP's LWIP_HOOK_IP4_ROUTE hook.
 * @param dest Destination IPv4 address.
 * @return Selected lwIP netif, or NULL to let lwIP continue its default routing logic.
 */
struct netif *im_netif_metric_route_select(const ip4_addr_t *dest);

#ifdef __cplusplus
}
#endif

#endif /* IM_NETIF_METRIC_H */
