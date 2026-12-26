/*
 * wifi_hal_dhcpd.c - DHCP server 实现（从 wifi 侧整体迁移到 porting 层）
 *
 * 本文件内部使用 lwIP 的 UDP/DHCP 结构体与 API，属于声明的例外范围（porting 目录）。
 * wifi 预编译库（.a）只调用 wifi_hal_dhcpd_start() / wifi_hal_dhcpd_stop() 两个稳定接口。
 */
#include <stdio.h>
#include <string.h>

#include "wifi_hal.h"
#include "wifi_hal_priv.h"

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/pbuf.h"
#include "lwip/mem.h"
#include "lwip/ip.h"
#include "lwip/ip_addr.h"
#include "lwip/ip4_addr.h"
#include "lwip/inet.h"
#include "lwip/udp.h"
#include "lwip/netif.h"
#include "lwip/init.h"
#include "lwip/inet_chksum.h"
#include "lwip/prot/dhcp.h"
#include "lwip/sys.h"
#include "netif/etharp.h"

/* 复用 lwIP 的 DHCP（客户端）内部结构/宏 */
#undef  LWIP_DHCP
#define LWIP_DHCP 1
#include "lwip/dhcp.h"

#ifndef DHCPD_SERVER_IP
#define DHCPD_SERVER_IP     "192.168.1.1"
#endif
#ifndef DHCPD_SUBNET_MASK
#define DHCPD_SUBNET_MASK   "255.255.255.0"
#endif
#ifndef DHCPD_CLIENT_IP_MIN
#define DHCPD_CLIENT_IP_MIN 2
#endif
#ifndef DHCPD_CLIENT_IP_MAX
#define DHCPD_CLIENT_IP_MAX 254
#endif

#define DHCP_MAX_HLEN            6
#define DHCP_DEFAULT_LIVE_SECS   86400U                    /* 默认租期 24 小时 */
#define DHCP_MAX_LEASE_SECS      (24U * 24U * 60U * 60U)   /* 上限 24 天：2.0736e9 ms < 2^31，兼容 32 位 ms 回绕 */
#define DHCP_MIN_REQUEST_LEN     44

#ifndef DHCP_SERVER_PORT
#define DHCP_SERVER_PORT 67
#endif

struct dhcp_client_node
{
    struct dhcp_client_node *next;
    u8_t chaddr[DHCP_MAX_HLEN];
    ip4_addr_t ipaddr;
    u32_t lease_end;   /* 到期时间（ms，基于 sys_now()） */
};

struct dhcp_server
{
    struct dhcp_server *next;
    struct netif *netif;
    struct udp_pcb *pcb;
    struct dhcp_client_node *node_list;
    ip4_addr_t start;
    ip4_addr_t end;
    ip4_addr_t current;
    u32_t lease_secs;   /* 主机序，秒；用于租约过期和 option 51 */
};

static u8_t *dhcp_server_option_find(u8_t *buf, u16_t len, u8_t option);

static void set_if_addr(struct netif *netif, char *ip_addr, char *gw_addr, char *nm_addr)
{
    ip4_addr_t addr;

    WIFI_HAL_DBG("netif %c%c%d set ip:%s gw:%s mask:%s\n",
            netif->name[0], netif->name[1], netif->num,
            ip_addr, gw_addr, nm_addr);

    inet_aton(ip_addr, &addr);
    netif_set_ipaddr(netif, &addr);

    inet_aton(gw_addr, &addr);
    netif_set_gw(netif, &addr);

    inet_aton(nm_addr, &addr);
    netif_set_netmask(netif, &addr);

    WIFI_HAL_DBG("netif %c%c%d after set flags:0x%x\n",
            netif->name[0], netif->name[1], netif->num, netif->flags);
}

/* DHCP server 链表头（按网卡建立，一个网卡一个 server） */
static struct dhcp_server *lw_dhcp_server;

static struct dhcp_client_node *
dhcp_client_find_by_mac(struct dhcp_server *dhcpserver, const u8_t *chaddr, u8_t hlen)
{
    struct dhcp_client_node *node;

    if (hlen == 0 || hlen > DHCP_MAX_HLEN)
        return NULL;

    for (node = dhcpserver->node_list; node != NULL; node = node->next)
        if (memcmp(node->chaddr, chaddr, hlen) == 0)
            return node;

    return NULL;
}

static struct dhcp_client_node *
dhcp_client_find_by_ip(struct dhcp_server *dhcpserver, const ip4_addr_t *ip)
{
    struct dhcp_client_node *node;

    for (node = dhcpserver->node_list; node != NULL; node = node->next)
        if (ip4_addr_cmp(&node->ipaddr, ip))
            return node;

    return NULL;
}

static struct dhcp_client_node *
dhcp_client_find(struct dhcp_server *dhcpserver, struct dhcp_msg *msg,
                 u8_t *opt_buf, u16_t len)
{
    u8_t *opt;
    struct dhcp_client_node *node;

    node = dhcp_client_find_by_mac(dhcpserver, msg->chaddr, msg->hlen);
    if (node != NULL)
        return node;

    opt = dhcp_server_option_find(opt_buf, len, DHCP_OPTION_REQUESTED_IP);
    if (opt != NULL && opt[1] == sizeof(ip4_addr_t))
    {
        ip4_addr_t requested_ip;

        memcpy(&requested_ip, &opt[2], sizeof(requested_ip));
        node = dhcp_client_find_by_ip(dhcpserver, &requested_ip);
        /* 只有同一 MAC 才能复用该租约；否则返回 NULL，由调用方回 NAK */
        if (node != NULL && msg->hlen > 0 &&
            memcmp(node->chaddr, msg->chaddr, msg->hlen) == 0)
            return node;
    }

    return NULL;
}

static struct dhcp_client_node *
dhcp_client_alloc(struct dhcp_server *dhcpserver, struct dhcp_msg *msg,
                  u8_t *opt_buf, u16_t len)
{
    u8_t *opt;
    u32_t ipaddr;
    u32_t scanned = 0;
    u32_t pool_size;
    u32_t pool_start;
    u32_t pool_end;
    struct dhcp_client_node *node;

    node = dhcp_client_find_by_mac(dhcpserver, msg->chaddr, msg->hlen);
    if (node != NULL)
        return node;

    opt = dhcp_server_option_find(opt_buf, len, DHCP_OPTION_REQUESTED_IP);
    if (opt != NULL && opt[1] == sizeof(ip4_addr_t))
    {
        ip4_addr_t requested_ip;

        memcpy(&requested_ip, &opt[2], sizeof(requested_ip));
        node = dhcp_client_find_by_ip(dhcpserver, &requested_ip);
        /* 只有同一 MAC 才能复用该租约；否则忽略请求地址，继续分配空闲地址 */
        if (node != NULL && msg->hlen > 0 &&
            memcmp(node->chaddr, msg->chaddr, msg->hlen) == 0)
            return node;
    }

    pool_start = ntohl(dhcpserver->start.addr);
    pool_end = ntohl(dhcpserver->end.addr);
    pool_size = (pool_end >= pool_start) ? (pool_end - pool_start + 1U) : 0U;
    if (pool_size == 0)
        return NULL;

dhcp_alloc_again:
    if (scanned++ >= pool_size)
        return NULL;
    node = dhcp_client_find_by_ip(dhcpserver, &dhcpserver->current);
    if (node != NULL)
    {
        ipaddr = (ntohl(dhcpserver->current.addr) + 1);
        if (ipaddr > ntohl(dhcpserver->end.addr))
            ipaddr = ntohl(dhcpserver->start.addr);
        dhcpserver->current.addr = htonl(ipaddr);
        goto dhcp_alloc_again;
    }

    node = (struct dhcp_client_node *)mem_malloc(sizeof(struct dhcp_client_node));
    if (node == NULL)
        return NULL;

    SMEMCPY(node->chaddr, msg->chaddr, msg->hlen);
    node->ipaddr = dhcpserver->current;
    node->next = dhcpserver->node_list;
    dhcpserver->node_list = node;

    return node;
}

/* 取生效租期（秒）：0 用默认值，超上限截断，保证 option 51 与过期时间一致 */
static u32_t dhcp_lease_secs(const struct dhcp_server *dhcpserver)
{
    u32_t secs = dhcpserver->lease_secs;

    if (secs == 0)
        secs = DHCP_DEFAULT_LIVE_SECS;
    if (secs > DHCP_MAX_LEASE_SECS)
        secs = DHCP_MAX_LEASE_SECS;
    return secs;
}

static u32_t dhcp_lease_ms(const struct dhcp_server *dhcpserver)
{
    return dhcp_lease_secs(dhcpserver) * 1000U;
}

/* 更新节点到期时间（ms；租期 <= 24 天 = 2.0736e9 ms < 2^31，兼容 ms 回绕） */
static void dhcp_client_renew(struct dhcp_server *dhcpserver,
                              struct dhcp_client_node *node)
{
    node->lease_end = sys_now() + dhcp_lease_ms(dhcpserver);
}

/* 清理过期租约；只在 DHCP 回调（lwIP 线程）中调用 */
static void dhcp_client_purge_expired(struct dhcp_server *dhcpserver)
{
    struct dhcp_client_node **pp = &dhcpserver->node_list;
    u32_t now = sys_now();

    while (*pp != NULL)
    {
        struct dhcp_client_node *node = *pp;

        if ((s32_t)(now - node->lease_end) >= 0)
        {
            *pp = node->next;
            mem_free(node);
        }
        else
        {
            pp = &node->next;
        }
    }
}

static u8_t *
dhcp_server_option_find(u8_t *buf, u16_t len, u8_t option)
{
    u8_t *end = buf + len;

    while (buf < end && *buf != DHCP_OPTION_END)
    {
        u16_t remaining = (u16_t)(end - buf);
        u8_t opt_len;

        if (remaining < 2U)
            return NULL;
        opt_len = buf[1];
        if (remaining < (u16_t)(opt_len + 2U))
            return NULL;
        if (*buf == option)
            return buf;
        buf += opt_len + 2U;
    }
    return NULL;
}

static void
dhcp_server_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                 const ip_addr_t *recv_addr, u16_t port)
{
    struct dhcp_server *dhcp_server = (struct dhcp_server *)arg;
    struct dhcp_msg *msg;
    struct pbuf *q;
    u8_t *opt_buf;
    u8_t *opt;
    struct dhcp_client_node *node;
    u8_t msg_type;
    u16_t length;
    u16_t pkt_len;
    ip_addr_t addr = *recv_addr;
    u32_t tmp;

    LWIP_UNUSED_ARG(pcb);
    LWIP_UNUSED_ARG(addr);
    LWIP_UNUSED_ARG(port);

    if (p->len < DHCP_MIN_REQUEST_LEN)
    {
        pbuf_free(p);
        return;
    }

    pkt_len = p->tot_len;
    if (pkt_len < DHCP_OPTIONS_OFS)
    {
        pbuf_free(p);
        return;
    }

    q = pbuf_alloc(PBUF_TRANSPORT, 1500, PBUF_RAM);
    if (q == NULL || q->tot_len < pkt_len)
    {
        if (q != NULL)
            pbuf_free(q);
        pbuf_free(p);
        return;
    }

    pbuf_copy(q, p);
    pbuf_free(p);

    /* 注意：不要 pbuf_realloc(q, pkt_len)。lwIP 的 pbuf_realloc 只能缩小，
     * 缩到请求长度后响应（OFFER/ACK 274 字节、NAK 250 字节）无法扩回，
     * 会被 udp_sendto_if() 截断。option 扫描上界用实际 pkt_len。 */

    msg = (struct dhcp_msg *)q->payload;
    if (msg->op != DHCP_BOOTREQUEST)
        goto free_pbuf_and_return;
    if (msg->cookie != PP_HTONL(DHCP_MAGIC_COOKIE))
        goto free_pbuf_and_return;
    if (msg->hlen == 0 || msg->hlen > DHCP_MAX_HLEN)
        goto free_pbuf_and_return;

    opt_buf = (u8_t *)msg + DHCP_OPTIONS_OFS;
    length = (u16_t)(pkt_len - DHCP_OPTIONS_OFS);
    opt = dhcp_server_option_find(opt_buf, length, DHCP_OPTION_MESSAGE_TYPE);
    if (!opt)
        goto free_pbuf_and_return;

    msg_type = *(opt + 2);

    /* 先回收过期租约，避免地址池被长期占用 */
    dhcp_client_purge_expired(dhcp_server);

    if (msg_type == DHCP_DISCOVER)
    {
        node = dhcp_client_alloc(dhcp_server, msg, opt_buf, length);
        if (node == NULL)
            goto free_pbuf_and_return;
        dhcp_client_renew(dhcp_server, node);

        msg->op = DHCP_BOOTREPLY;
        msg->hops = 0;
        msg->secs = 0;
        SMEMCPY(&msg->siaddr, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4);
        msg->sname[0] = '\0';
        msg->file[0] = '\0';
        msg->cookie = PP_HTONL(DHCP_MAGIC_COOKIE);
        SMEMCPY(&msg->yiaddr, &node->ipaddr, 4);

        opt_buf = (u8_t *)msg + DHCP_OPTIONS_OFS;
        *opt_buf++ = DHCP_OPTION_MESSAGE_TYPE; *opt_buf++ = 1; *opt_buf++ = DHCP_OFFER;
        *opt_buf++ = DHCP_OPTION_SERVER_ID;   *opt_buf++ = 4;
        SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
        *opt_buf++ = DHCP_OPTION_LEASE_TIME;  *opt_buf++ = 4;
        tmp = PP_HTONL(dhcp_lease_secs(dhcp_server));
        SMEMCPY(opt_buf, &tmp, 4); opt_buf += 4;
        *opt_buf++ = DHCP_OPTION_SUBNET_MASK; *opt_buf++ = 4;
        SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->netmask)->addr, 4); opt_buf += 4;
        *opt_buf++ = DHCP_OPTION_DNS_SERVER;  *opt_buf++ = 4;
        SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
        *opt_buf++ = DHCP_OPTION_ROUTER;      *opt_buf++ = 4;
        SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
        *opt_buf++ = DHCP_OPTION_END;

        length = (u32_t)opt_buf - (u32_t)msg;
        if (length < q->tot_len)
            pbuf_realloc(q, length);
        ip_2_ip4(&addr)->addr = INADDR_BROADCAST;
        udp_sendto_if(pcb, q, &addr, port, dhcp_server->netif);
    }
    else if (msg_type == DHCP_REQUEST)
    {
        node = dhcp_client_find(dhcp_server, msg, opt_buf, length);
        if (node != NULL)
        {
            dhcp_client_renew(dhcp_server, node);
            msg->op = DHCP_BOOTREPLY;
            msg->hops = 0;
            msg->secs = 0;
            SMEMCPY(&msg->siaddr, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4);
            msg->sname[0] = '\0';
            msg->file[0] = '\0';
            msg->cookie = PP_HTONL(DHCP_MAGIC_COOKIE);
            SMEMCPY(&msg->yiaddr, &node->ipaddr, 4);
            opt_buf = (u8_t *)msg + DHCP_OPTIONS_OFS;

            *opt_buf++ = DHCP_OPTION_MESSAGE_TYPE; *opt_buf++ = 1; *opt_buf++ = DHCP_ACK;
            *opt_buf++ = DHCP_OPTION_SERVER_ID;   *opt_buf++ = 4;
            SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
            *opt_buf++ = DHCP_OPTION_LEASE_TIME;  *opt_buf++ = 4;
            tmp = PP_HTONL(dhcp_lease_secs(dhcp_server));
            SMEMCPY(opt_buf, &tmp, 4); opt_buf += 4;
            *opt_buf++ = DHCP_OPTION_SUBNET_MASK; *opt_buf++ = 4;
            SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->netmask)->addr, 4); opt_buf += 4;
            *opt_buf++ = DHCP_OPTION_DNS_SERVER;  *opt_buf++ = 4;
            SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
            *opt_buf++ = DHCP_OPTION_ROUTER;      *opt_buf++ = 4;
            SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
            *opt_buf++ = DHCP_OPTION_END;

            length = (u32_t)opt_buf - (u32_t)msg;
            if (length < q->tot_len)
                pbuf_realloc(q, length);
            ip_2_ip4(&addr)->addr = INADDR_BROADCAST;
            udp_sendto_if(pcb, q, &addr, port, dhcp_server->netif);
        }
        else
        {
            msg->op = DHCP_BOOTREPLY;
            msg->hops = 0;
            msg->secs = 0;
            SMEMCPY(&msg->siaddr, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4);
            msg->sname[0] = '\0';
            msg->file[0] = '\0';
            msg->cookie = PP_HTONL(DHCP_MAGIC_COOKIE);
            memset(&msg->yiaddr, 0, 4);
            opt_buf = (u8_t *)msg + DHCP_OPTIONS_OFS;

            *opt_buf++ = DHCP_OPTION_MESSAGE_TYPE; *opt_buf++ = 1; *opt_buf++ = DHCP_NAK;
            *opt_buf++ = DHCP_OPTION_SERVER_ID;   *opt_buf++ = 4;
            SMEMCPY(opt_buf, &ip_2_ip4(&dhcp_server->netif->ip_addr)->addr, 4); opt_buf += 4;
            *opt_buf++ = DHCP_OPTION_END;

            length = (u32_t)opt_buf - (u32_t)msg;
            if (length < q->tot_len)
                pbuf_realloc(q, length);
            ip_2_ip4(&addr)->addr = INADDR_BROADCAST;
            udp_sendto_if(pcb, q, &addr, port, dhcp_server->netif);
        }
    }
    else if (msg_type == DHCP_RELEASE)
    {
        struct dhcp_client_node *node_prev = NULL;

        for (node = dhcp_server->node_list; node != NULL; node = node->next)
        {
            if (memcmp(node->chaddr, msg->chaddr, msg->hlen) == 0)
            {
                if (node == dhcp_server->node_list)
                    dhcp_server->node_list = node->next;
                else
                    node_prev->next = node->next;
                break;
            }
            node_prev = node;
        }
        if (node != NULL)
            mem_free(node);
    }
    /* DHCP_DECLINE / DHCP_INFORM 暂不处理 */

free_pbuf_and_return:
    pbuf_free(q);
}

static err_t
dhcp_server_start(struct netif *netif, ip4_addr_t *start, ip4_addr_t *end)
{
    struct dhcp_server *dhcp_server;

    WIFI_HAL_DBG("start pool %d.%d.%d.%d - %d.%d.%d.%d\n",
            ip4_addr1(start), ip4_addr2(start), ip4_addr3(start), ip4_addr4(start),
            ip4_addr1(end), ip4_addr2(end), ip4_addr3(end), ip4_addr4(end));

    for (dhcp_server = lw_dhcp_server; dhcp_server != NULL; dhcp_server = dhcp_server->next)
    {
        if (dhcp_server->netif == netif)
        {
            dhcp_server->start = *start;
            dhcp_server->end = *end;
            dhcp_server->current = *start;
            return ERR_OK;
        }
    }

    dhcp_server = (struct dhcp_server *)mem_malloc(sizeof(struct dhcp_server));
    if (dhcp_server == NULL)
        return ERR_MEM;

    memset(dhcp_server, 0, sizeof(struct dhcp_server));
    dhcp_server->next = lw_dhcp_server;
    lw_dhcp_server = dhcp_server;
    dhcp_server->netif = netif;
    dhcp_server->node_list = NULL;
    dhcp_server->start = *start;
    dhcp_server->end = *end;
    dhcp_server->current = *start;
    dhcp_server->lease_secs = DHCP_DEFAULT_LIVE_SECS;

    dhcp_server->pcb = udp_new();
    if (dhcp_server->pcb == NULL)
        return ERR_MEM;

    ip_set_option(dhcp_server->pcb, SOF_BROADCAST);
    udp_bind(dhcp_server->pcb, IP_ADDR_ANY, DHCP_SERVER_PORT);
    udp_recv(dhcp_server->pcb, dhcp_server_recv, dhcp_server);

    return ERR_OK;
}

static int dhcpd_start_cfg(struct netif *netif,
                           const char *server_ip, const char *netmask,
                           const char *pool_start, const char *pool_end,
                           unsigned int lease_time_sec)
{
    const char *srv = (server_ip && server_ip[0]) ? server_ip : DHCPD_SERVER_IP;
    const char *nm  = (netmask && netmask[0])   ? netmask   : DHCPD_SUBNET_MASK;
    ip4_addr_t ip_start, ip_end;
    struct dhcp_server *server;

    if (!netif)
        return -1;

    dhcp_stop(netif);   /* 清掉本网卡上可能残留的 DHCP client 状态 */

    set_if_addr(netif, (char *)srv, (char *)srv, (char *)nm);
    netif_set_up(netif);

    if (pool_start && pool_start[0] && pool_end && pool_end[0])
    {
        ip4addr_aton(pool_start, &ip_start);
        ip4addr_aton(pool_end, &ip_end);
    }
    else
    {
        char str_tmp[4 * 4 + 4] = DHCPD_SERVER_IP;
        char *p = str_tmp;

        p = strchr(str_tmp, '.');
        if (p)
        {
            p = strchr(p + 1, '.');
            if (p)
                p = strchr(p + 1, '.');
        }
        if (!p)
            return -1;
        p = p + 1;

        sprintf(p, "%d", DHCPD_CLIENT_IP_MIN);
        ip4addr_aton(str_tmp, &ip_start);
        sprintf(p, "%d", DHCPD_CLIENT_IP_MAX);
        ip4addr_aton(str_tmp, &ip_end);
    }

    dhcp_server_start(netif, &ip_start, &ip_end);

    /* 设置租期（找到刚创建/更新的 server） */
    for (server = lw_dhcp_server; server != NULL; server = server->next)
    {
        if (server->netif == netif)
        {
            server->lease_secs = lease_time_sec ? lease_time_sec
                                                : DHCP_DEFAULT_LIVE_SECS;
            break;
        }
    }

    return 0;
}

int wifi_hal_dhcpd_start(wifi_hal_netif_t *nif,
                         const char *server_ip, const char *netmask,
                         const char *pool_start, const char *pool_end,
                         unsigned int lease_time_sec)
{
    struct netif *netif = wifi_hal_netif_to_lwip(nif);

    return dhcpd_start_cfg(netif, server_ip, netmask, pool_start, pool_end,
                           lease_time_sec);
}

void wifi_hal_dhcpd_stop(wifi_hal_netif_t *nif)
{
    struct netif *netif = wifi_hal_netif_to_lwip(nif);
    struct dhcp_server *dhcp_server, *server_node;
    struct dhcp_client_node *node, *next;

    if (!netif)
        return;

    for (dhcp_server = lw_dhcp_server; dhcp_server != NULL; dhcp_server = dhcp_server->next)
    {
        if (dhcp_server->netif == netif)
            break;
    }
    if (dhcp_server == NULL)
        return;

    if (dhcp_server == lw_dhcp_server)
    {
        lw_dhcp_server = lw_dhcp_server->next;
    }
    else
    {
        server_node = lw_dhcp_server;
        while (server_node->next && server_node->next != dhcp_server)
            server_node = server_node->next;
        if (server_node->next != NULL)
            server_node->next = server_node->next->next;
    }

    udp_disconnect(dhcp_server->pcb);
    udp_remove(dhcp_server->pcb);

    for (node = dhcp_server->node_list; node != NULL; node = next)
    {
        next = node->next;
        mem_free(node);
    }

    mem_free(dhcp_server);
    set_if_addr(netif, "0.0.0.0", "0.0.0.0", "0.0.0.0");
}