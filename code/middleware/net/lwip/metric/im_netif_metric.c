/**
 * @file im_netif_metric.c
 * @brief lwIP netif metric selection middleware.
 */
#include "im_netif_metric.h"

#include <string.h>

#include "im_check.h"
#include "lwip/def.h"
#include "lwip/ip4.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"

#define IM_NETIF_METRIC_MAX_NETIFS 5U

typedef struct {
    /** Entry is occupied by a registered netif. */
    bool used;
    /** lwIP netif associated with this metric entry. */
    struct netif *netif;
    /** Route metric metadata for the netif. */
    im_netif_metric_info_t info;
} im_netif_metric_entry_t;

static im_netif_metric_entry_t s_metric_entries[IM_NETIF_METRIC_MAX_NETIFS];
static netif_ext_callback_t s_metric_netif_callback;
static bool s_metric_initialized;

static im_netif_metric_entry_t *im_netif_metric_entry_find(const struct netif *netif)
{
    uint32_t i;

    for (i = 0U; i < IM_NETIF_METRIC_MAX_NETIFS; i++) {
        if (s_metric_entries[i].used && (s_metric_entries[i].netif == netif)) {
            return &s_metric_entries[i];
        }
    }

    return NULL;
}

static im_netif_metric_entry_t *im_netif_metric_entry_add(struct netif *netif)
{
    uint32_t i;

    for (i = 0U; i < IM_NETIF_METRIC_MAX_NETIFS; i++) {
        if (!s_metric_entries[i].used) {
            s_metric_entries[i].used = true;
            s_metric_entries[i].netif = netif;
            s_metric_entries[i].info.type = IM_NETIF_TYPE_INVALID;
            s_metric_entries[i].info.metric = IM_NETIF_METRIC_INVALID;
            return &s_metric_entries[i];
        }
    }

    return NULL;
}

static bool im_netif_metric_is_routable(const struct netif *netif)
{
    const im_netif_metric_entry_t *entry;

    if ((netif == NULL) || !netif_is_up(netif) || !netif_is_link_up(netif)) {
        return false;
    }

    entry = im_netif_metric_entry_find(netif);
    if ((entry == NULL) || (entry->info.metric == IM_NETIF_METRIC_LOOPBACK) ||
        (entry->info.metric == IM_NETIF_METRIC_INVALID)) {
        return false;
    }

    return true;
}

static uint8_t im_netif_metric_value_get(const struct netif *netif)
{
    const im_netif_metric_entry_t *entry = im_netif_metric_entry_find(netif);

    if (entry == NULL) {
        return IM_NETIF_METRIC_INVALID;
    }

    return entry->info.metric;
}

static void im_netif_metric_ext_callback(struct netif *netif, netif_nsc_reason_t reason,
                                         const netif_ext_callback_args_t *args)
{
    LWIP_UNUSED_ARG(args);

    if ((reason & (LWIP_NSC_NETIF_REMOVED | LWIP_NSC_LINK_CHANGED | LWIP_NSC_STATUS_CHANGED |
                   LWIP_NSC_IPV4_SETTINGS_CHANGED)) != 0U) {
        if ((reason & LWIP_NSC_NETIF_REMOVED) != 0U) {
            (void)im_netif_metric_clear(netif);
        }
        im_netif_metric_update_default();
    }
}

error_code_t im_netif_metric_init(void)
{
    LOCK_TCPIP_CORE();
    if (!s_metric_initialized) {
        (void)memset(s_metric_entries, 0, sizeof(s_metric_entries));
        netif_add_ext_callback(&s_metric_netif_callback, im_netif_metric_ext_callback);
        s_metric_initialized = true;
    }
    UNLOCK_TCPIP_CORE();

    im_netif_metric_update_default();
    return IM_OK;
}

error_code_t im_netif_metric_set(struct netif *netif, im_netif_type_t type, uint8_t metric)
{
    im_netif_metric_entry_t *entry;
    error_code_t ret = IM_OK;

    IM_PARAM_CHECK(netif != NULL);
    IM_PARAM_CHECK(type < IM_NETIF_TYPE_INVALID);

    LOCK_TCPIP_CORE();
    if (!s_metric_initialized) {
        (void)memset(s_metric_entries, 0, sizeof(s_metric_entries));
        netif_add_ext_callback(&s_metric_netif_callback, im_netif_metric_ext_callback);
        s_metric_initialized = true;
    }

    entry = im_netif_metric_entry_find(netif);
    if (entry == NULL) {
        entry = im_netif_metric_entry_add(netif);
    }
    if (entry == NULL) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    entry->info.type = type;
    entry->info.metric = metric;

out:
    UNLOCK_TCPIP_CORE();
    if (ret == IM_OK) {
        im_netif_metric_update_default();
    }
    return ret;
}

error_code_t im_netif_metric_get(const struct netif *netif, im_netif_metric_info_t *info_out)
{
    im_netif_metric_entry_t *entry;
    error_code_t ret = IM_OK;

    IM_PARAM_CHECK(netif != NULL);
    IM_PARAM_CHECK(info_out != NULL);

    LOCK_TCPIP_CORE();
    entry = im_netif_metric_entry_find(netif);
    if (entry == NULL) {
        info_out->type = IM_NETIF_TYPE_INVALID;
        info_out->metric = IM_NETIF_METRIC_INVALID;
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    *info_out = entry->info;

out:
    UNLOCK_TCPIP_CORE();
    return ret;
}

error_code_t im_netif_metric_clear(struct netif *netif)
{
    im_netif_metric_entry_t *entry;
    error_code_t ret;

    IM_PARAM_CHECK(netif != NULL);

    LOCK_TCPIP_CORE();
    entry = im_netif_metric_entry_find(netif);
    if (entry == NULL) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    (void)memset(entry, 0, sizeof(*entry));
    ret = IM_OK;

out:
    UNLOCK_TCPIP_CORE();
    if (ret == IM_OK) {
        im_netif_metric_update_default();
    }
    return ret;
}

void im_netif_metric_update_default(void)
{
    struct netif *netif;
    struct netif *best_netif = NULL;
    uint8_t best_metric = IM_NETIF_METRIC_INVALID;

    LOCK_TCPIP_CORE();
    if (!s_metric_initialized) {
        goto out;
    }

    NETIF_FOREACH(netif) {
        uint8_t metric;

        if (!im_netif_metric_is_routable(netif)) {
            continue;
        }

        metric = im_netif_metric_value_get(netif);
        if (metric < best_metric) {
            best_metric = metric;
            best_netif = netif;
        }
    }

    netif_set_default(best_netif);

out:
    UNLOCK_TCPIP_CORE();
}

struct netif *im_netif_metric_route_select(const ip4_addr_t *dest)
{
    struct netif *netif;
    struct netif *best_netif = NULL;
    uint8_t best_metric = IM_NETIF_METRIC_INVALID;

    if (!s_metric_initialized || (dest == NULL)) {
        return NULL;
    }

    NETIF_FOREACH(netif) {
        uint8_t metric;

        if (!im_netif_metric_is_routable(netif) || ip4_addr_isany_val(*netif_ip4_addr(netif))) {
            continue;
        }

        if (!ip4_addr_net_eq(dest, netif_ip4_addr(netif), netif_ip4_netmask(netif)) &&
            (((netif->flags & NETIF_FLAG_BROADCAST) != 0U) ||
             !ip4_addr_eq(dest, netif_ip4_gw(netif)))) {
            continue;
        }

        metric = im_netif_metric_value_get(netif);
        if (metric < best_metric) {
            best_metric = metric;
            best_netif = netif;
        }
    }

    return best_netif;
}
