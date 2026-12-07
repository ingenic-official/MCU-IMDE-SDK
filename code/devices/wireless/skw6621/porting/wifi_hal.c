/*
 * wifi_hal.c - WiFi HAL 层实现（netif / pbuf / 收包 / DHCP client）
 *
 * 本文件是 porting 层的一部分，内部包含并调用 lwIP 的全部头文件、结构体与 API。
 * 本文件以源码形式交付客户，在客户 SDK 上编译，wifi 预编译库（.a）不包含本文件。
 *
 * 注意：此文件直接依赖 lwIP，属于声明的例外范围（porting 目录）。
 */
#include "wifi_hal.h"
#include "wifi_hal_priv.h"

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/pbuf.h"
#include "lwip/mem.h"
#include "lwip/memp.h"
#include "lwip/netif.h"
#include "lwip/netifapi.h"
#include "lwip/ip.h"
#include "lwip/inet_chksum.h"
#include "lwip/dhcp.h"
#include "lwip/tcpip.h"
#include "lwip/etharp.h"
#if LWIP_IPV6
#include "lwip/ethip6.h"
#endif
#include "netif/ethernet.h"

#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------------ */
/* ABI 版本                                                            */
/* ------------------------------------------------------------------ */
uint32_t wifi_hal_abi_version(void)
{
    return WIFI_HAL_ABI_VERSION;
}

/* ------------------------------------------------------------------ */
/* RX zero-copy 内存池                                                 */
/* ------------------------------------------------------------------ */
typedef struct {
    struct pbuf_custom custom;
    void *data;
    wifi_hal_pkt_free_cb free_cb;
} wifi_hal_pkt_custom_t;

LWIP_MEMPOOL_DECLARE(WIFI_HAL_RX_POOL, 1024, sizeof(wifi_hal_pkt_custom_t),
                     "wifi hal zero-copy rx pool");

static volatile uint8_t wifi_hal_inited = 0;

void wifi_hal_init(void)
{
    if (wifi_hal_inited)
        return;

    LWIP_MEMPOOL_INIT(WIFI_HAL_RX_POOL);
    wifi_hal_inited = 1;
}

/* ------------------------------------------------------------------ */
/* 类型映射                                                            */
/* ------------------------------------------------------------------ */
static pbuf_layer wifi_hal_to_layer(wifi_hal_pkt_layer_t l)
{
    switch (l) {
    case WIFI_HAL_PKT_TRANSPORT: return PBUF_TRANSPORT;
    case WIFI_HAL_PKT_IP:        return PBUF_IP;
    case WIFI_HAL_PKT_LINK:      return PBUF_LINK;
    case WIFI_HAL_PKT_RAW:
    default:                     return PBUF_RAW;
    }
}

static pbuf_type wifi_hal_to_type(wifi_hal_pkt_type_t t)
{
    switch (t) {
    case WIFI_HAL_PKT_REF:  return PBUF_REF;
    case WIFI_HAL_PKT_POOL: return PBUF_POOL;
    case WIFI_HAL_PKT_ROM:  return PBUF_ROM;
    case WIFI_HAL_PKT_RAM:
    default:                return PBUF_RAM;
    }
}

/* ------------------------------------------------------------------ */
/* 数据包操作                                                          */
/* ------------------------------------------------------------------ */
wifi_hal_pkt_t *wifi_hal_pkt_alloc(wifi_hal_pkt_layer_t layer,
                                   uint16_t len, wifi_hal_pkt_type_t type)
{
    return (wifi_hal_pkt_t *)pbuf_alloc(wifi_hal_to_layer(layer), len,
                                        wifi_hal_to_type(type));
}

static void wifi_hal_pkt_custom_free(struct pbuf *p)
{
    wifi_hal_pkt_custom_t *wrapper = (wifi_hal_pkt_custom_t *)p;

    if (wrapper->data && wrapper->free_cb)
        wrapper->free_cb(wrapper->data);

    LWIP_MEMPOOL_FREE(WIFI_HAL_RX_POOL, wrapper);
}

wifi_hal_pkt_t *wifi_hal_pkt_alloc_custom(void *data, uint16_t len,
                                          wifi_hal_pkt_free_cb free_cb)
{
    struct pbuf *p;
    wifi_hal_pkt_custom_t *wrapper;

    wrapper = (wifi_hal_pkt_custom_t *)LWIP_MEMPOOL_ALLOC(WIFI_HAL_RX_POOL);
    if (!wrapper)
        return NULL;

    wrapper->custom.custom_free_function = wifi_hal_pkt_custom_free;
    wrapper->data = data;
    wrapper->free_cb = free_cb;

    p = pbuf_alloced_custom(PBUF_RAW, len, PBUF_REF, &wrapper->custom, data, len);
    if (!p) {
        if (wrapper->data && wrapper->free_cb)
            wrapper->free_cb(wrapper->data);
        LWIP_MEMPOOL_FREE(WIFI_HAL_RX_POOL, wrapper);
        return NULL;
    }

    return (wifi_hal_pkt_t *)p;
}

void wifi_hal_pkt_free(wifi_hal_pkt_t *p)
{
    pbuf_free((struct pbuf *)p);
}

void wifi_hal_pkt_ref(wifi_hal_pkt_t *p)
{
    pbuf_ref((struct pbuf *)p);
}

void *wifi_hal_pkt_payload(wifi_hal_pkt_t *p)
{
    return ((struct pbuf *)p)->payload;
}

uint16_t wifi_hal_pkt_len(wifi_hal_pkt_t *p)
{
    return ((struct pbuf *)p)->len;
}

uint16_t wifi_hal_pkt_tot_len(wifi_hal_pkt_t *p)
{
    return ((struct pbuf *)p)->tot_len;
}

wifi_hal_pkt_t *wifi_hal_pkt_next(wifi_hal_pkt_t *p)
{
    return (wifi_hal_pkt_t *)((struct pbuf *)p)->next;
}

int wifi_hal_pkt_add_header(wifi_hal_pkt_t *p, int16_t len)
{
    return pbuf_add_header((struct pbuf *)p, len) ? -1 : 0;
}

int wifi_hal_pkt_add_header_force(wifi_hal_pkt_t *p, int16_t len)
{
    return pbuf_add_header_force((struct pbuf *)p, len) ? -1 : 0;
}

int wifi_hal_pkt_remove_header(wifi_hal_pkt_t *p, uint16_t len)
{
    return pbuf_remove_header((struct pbuf *)p, len) ? -1 : 0;
}

wifi_hal_pkt_t *wifi_hal_pkt_clone(wifi_hal_pkt_layer_t layer,
                                   wifi_hal_pkt_type_t type, wifi_hal_pkt_t *p)
{
    return (wifi_hal_pkt_t *)pbuf_clone(wifi_hal_to_layer(layer),
                                        wifi_hal_to_type(type),
                                        (struct pbuf *)p);
}

wifi_hal_pkt_t *wifi_hal_pkt_coalesce(wifi_hal_pkt_t *p, wifi_hal_pkt_layer_t layer)
{
    return (wifi_hal_pkt_t *)pbuf_coalesce((struct pbuf *)p,
                                           wifi_hal_to_layer(layer));
}

int wifi_hal_pkt_take(wifi_hal_pkt_t *p, const void *data, uint16_t len)
{
    return pbuf_take((struct pbuf *)p, data, len) ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* netif 操作                                                          */
/* ------------------------------------------------------------------ */
static err_t wifi_hal_linkoutput_shim(struct netif *netif, struct pbuf *p)
{
    wifi_hal_netif_t *n = (wifi_hal_netif_t *)netif;

    return (err_t)n->linkoutput(n, (wifi_hal_pkt_t *)p);
}

static err_t wifi_hal_netif_init_cb(struct netif *netif)
{
#if LWIP_NETIF_HOSTNAME
    netif->hostname = "seekwave";
#endif /* LWIP_NETIF_HOSTNAME */

    netif->name[0] = 'w';
    netif->name[1] = 'l';

    netif->hwaddr_len = ETH_HWADDR_LEN;
    netif->mtu        = 1500;

    netif->linkoutput = wifi_hal_linkoutput_shim;

    NETIF_SET_CHECKSUM_CTRL(netif,
                            NETIF_CHECKSUM_ENABLE_ALL & ~NETIF_CHECKSUM_CHECK_TCP);

#if LWIP_IPV6
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_LINK_UP
        | NETIF_FLAG_ETHERNET | NETIF_FLAG_IGMP | NETIF_FLAG_MLD6;
    netif->output_ip6 = ethip6_output;
#else
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_LINK_UP;
#endif

#if LWIP_IGMP
    netif->flags |= NETIF_FLAG_IGMP;
#endif

    netif->output = etharp_output;

    if (netif_default == NULL)
        netif_set_default(netif);

    netif_set_up(netif);

    return ERR_OK;
}

wifi_hal_netif_t *wifi_hal_netif_create(void *state, const uint8_t mac[6],
                                        wifi_hal_linkoutput_fn linkoutput)
{
    wifi_hal_netif_t *n;

    if (!linkoutput)
        return NULL;

    n = (wifi_hal_netif_t *)mem_malloc(sizeof(*n));
    if (!n)
        return NULL;
    memset(n, 0, sizeof(*n));

    n->linkoutput = linkoutput;

    if (netifapi_netif_add(&n->netif, NULL, NULL, NULL, state,
                           wifi_hal_netif_init_cb, NULL) != ERR_OK) {
        mem_free(n);
        return NULL;
    }

    memcpy(n->netif.hwaddr, mac, ETH_HWADDR_LEN);

    return n;
}

void wifi_hal_netif_destroy(wifi_hal_netif_t *nif)
{
    if (!nif)
        return;

    netifapi_netif_remove(&nif->netif);
    mem_free(nif);
}

void *wifi_hal_netif_state(wifi_hal_netif_t *nif)
{
    return nif->netif.state;
}

int wifi_hal_netif_link_up(wifi_hal_netif_t *nif)
{
    netif_set_link_up(&nif->netif);
    return 0;
}

int wifi_hal_netif_link_down(wifi_hal_netif_t *nif)
{
    netif_set_link_down(&nif->netif);
    return 0;
}

const char *wifi_hal_netif_name(wifi_hal_netif_t *nif, char *buf,
                                unsigned int len)
{
    if (!nif || !buf || len < 3)
        return NULL;

    /* 拼接 netif 名字：前缀（name[0..1]）+ lwIP 分配的序号（num），
     * 例如 "wl" + 1 = "wl1"。这是数据面唯一真实的接口名。 */
    if (snprintf(buf, len, "%c%c%u", nif->netif.name[0], nif->netif.name[1],
                 (unsigned int)nif->netif.num) < 0)
        return NULL;

    return buf;
}

int wifi_hal_eth_input(wifi_hal_netif_t *nif, wifi_hal_pkt_t *p)
{
    err_t err;

    err = tcpip_inpkt((struct pbuf *)p, &nif->netif, ethernet_input);

    return (err == ERR_OK) ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* DHCP client                                                         */
/* ------------------------------------------------------------------ */
int wifi_hal_dhcp_client_start(wifi_hal_netif_t *nif)
{
    return (int)dhcp_start(&nif->netif);
}

void wifi_hal_dhcp_client_stop(wifi_hal_netif_t *nif)
{
    dhcp_stop(&nif->netif);
}