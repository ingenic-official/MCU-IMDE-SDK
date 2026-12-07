#include "cdc-ncm.h"

#if LWIP_IPV6
#include <lwip/ethip6.h>
#endif

static err_t cdc_ncm_netif_linkoutput(struct netif *netif, struct pbuf *p)
{
    struct cdc_ncm_ctx *ctx = netif->state;

    if (!ctx || !ctx->running || ctx->io_state != CDC_NCM_IO_RUNNING ||
        !ctx->tx_accepting) {
        if (ctx)
            ctx->stats.tx_drop++;
        return ERR_CONN;
    }

    return cdc_ncm_tx_async_xmit(ctx, p);
}

static err_t cdc_ncm_netif_init(struct netif *netif)
{
    struct cdc_ncm_ctx *ctx = netif->state;

#if LWIP_NETIF_HOSTNAME
    netif->hostname = "cdc-ncm";
#endif

    netif->name[0] = 'n';
    netif->name[1] = 'c';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, ctx->host_mac, 6);
    netif->mtu = CDC_NCM_MTU;
    netif->output = etharp_output;
    netif->linkoutput = cdc_ncm_netif_linkoutput;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;

#if LWIP_IGMP
    netif->flags |= NETIF_FLAG_IGMP;
#endif

#if LWIP_IPV6
    netif->output_ip6 = ethip6_output;
    netif_set_ip6_autoconfig_enabled(netif, 1);
    netif_create_ip6_linklocal_address(netif, 1);
#if LWIP_IPV6_MLD
    netif->flags |= NETIF_FLAG_MLD6;
#endif
#endif

#ifdef CONFIG_NET_MANAGE
    netif->type = NETIF_TYPE_ETHERNET;
#endif

    if (netif_default == NULL)
        netif_set_default(netif);

    netif_set_up(netif);
    return ERR_OK;
}

int cdc_ncm_netif_register(struct cdc_ncm_ctx *ctx)
{
    ip4_addr_t ipaddr;
    ip4_addr_t netmask;
    ip4_addr_t gw;
    err_t err;

    IP4_ADDR(&ipaddr, 0, 0, 0, 0);
    IP4_ADDR(&netmask, 0, 0, 0, 0);
    IP4_ADDR(&gw, 0, 0, 0, 0);

    err = netifapi_netif_add(&ctx->netif, &ipaddr, &netmask, &gw,
                 ctx, cdc_ncm_netif_init, tcpip_input);
    if (err != ERR_OK)
        return -ENOMEM;

    ctx->netif_registered = true;
    netifapi_netif_set_link_down(&ctx->netif);

    return 0;
}

void cdc_ncm_netif_unregister(struct cdc_ncm_ctx *ctx)
{
    if (!ctx->netif_registered)
        return;

    netifapi_netif_set_link_down(&ctx->netif);
    netifapi_netif_remove(&ctx->netif);
    ctx->netif_registered = false;
}

#if LWIP_IPV6
int cdc_ncm_netif_set_ipv6(struct netif *netif, const ip6_addr_t *addr,
               int prefix_len)
{
    if (!netif || !addr)
        return -EINVAL;

    if (prefix_len != 64)
        return -EINVAL;

    netif_ip6_addr_set(netif, 1, addr);
#if LWIP_IPV6_ADDRESS_LIFETIMES
    netif_ip6_addr_set_valid_life(netif, 1, IP6_ADDR_LIFE_STATIC);
    netif_ip6_addr_set_pref_life(netif, 1, IP6_ADDR_LIFE_STATIC);
#endif
    netif_ip6_addr_set_state(netif, 1, IP6_ADDR_PREFERRED);
    netifapi_netif_set_up(netif);
    netifapi_netif_set_link_up(netif);

    return 0;
}

int cdc_ncm_netif_clear_ipv6(struct netif *netif)
{
    ip6_addr_t zero;

    if (!netif)
        return -EINVAL;

    ip6_addr_set_zero(&zero);
    netif_ip6_addr_set_state(netif, 1, IP6_ADDR_INVALID);
    netif_ip6_addr_set(netif, 1, &zero);
#if LWIP_IPV6_ADDRESS_LIFETIMES
    netif_ip6_addr_set_valid_life(netif, 1, IP6_ADDR_LIFE_STATIC);
    netif_ip6_addr_set_pref_life(netif, 1, IP6_ADDR_LIFE_STATIC);
#endif

    return 0;
}
#endif
