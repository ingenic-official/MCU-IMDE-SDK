/*
 * wifi_hal_wire.h - 网络协议 wire 格式定义（自建，零 lwIP 依赖）
 *
 * 这些结构体是 IP/UDP/TCP/Ethernet 包头在网络上的固定布局，与 lwIP 内部
 * 头文件无关。wifi 预编译库（.a）通过本头文件完成对数据包的过滤/分类判断，
 * 从而彻底消除对 lwIP 内部结构体布局与宏取值的依赖。
 */
#ifndef __WIFI_HAL_WIRE_H__
#define __WIFI_HAL_WIRE_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 硬件地址长度 */
#ifndef ETH_HWADDR_LEN
#define ETH_HWADDR_LEN  6
#endif
#ifndef ETH_ALEN
#define ETH_ALEN        6
#endif

/* 以太网类型 */
#ifndef ETHTYPE_IP
#define ETHTYPE_IP      0x0800U
#endif
#ifndef ETHTYPE_ARP
#define ETHTYPE_ARP     0x0806U
#endif
#ifndef ETHTYPE_EAPOL
#define ETHTYPE_EAPOL   0x888EU
#endif

/* 以太网协议头 */
struct eth_addr {
    uint8_t addr[ETH_ALEN];
};

struct eth_hdr {
    struct eth_addr dest;
    struct eth_addr src;
    uint16_t type;
} __attribute__((packed));

#define SIZEOF_ETH_HDR  (sizeof(struct eth_hdr))

/* IPv4 协议头 */
struct ip_hdr {
    uint8_t  _v_hl;
    uint8_t  _tos;
    uint16_t _len;
    uint16_t _id;
    uint16_t _offset;
    uint8_t  _ttl;
    uint8_t  _proto;
    uint16_t _chksum;
    uint32_t src;
    uint32_t dest;
} __attribute__((packed));

#define IP_PROTO_UDP        17

#define IPH_HL_BYTES(iph)   (((iph)->_v_hl & 0x0f) << 2)
#define IPH_TOS(iph)        ((iph)->_tos)
#define IPH_PROTO(iph)      ((iph)->_proto)

/* UDP 协议头 */
struct udp_hdr {
    uint16_t src;
    uint16_t dest;
    uint16_t len;
    uint16_t chksum;
} __attribute__((packed));

/* 字节序转换（本项目 target 为小端；网络序 = 大端，即字节反转） */
static inline uint16_t wifi_hal_ntohs(uint16_t x)
{
    return (uint16_t)((x >> 8) | (x << 8));
}

static inline uint16_t wifi_hal_htons(uint16_t x)
{
    return wifi_hal_ntohs(x);
}

static inline uint32_t wifi_hal_ntohl(uint32_t x)
{
    return ((x & 0x000000ffUL) << 24) |
           ((x & 0x0000ff00UL) << 8)  |
           ((x & 0x00ff0000UL) >> 8)  |
           ((x & 0xff000000UL) >> 24);
}

static inline uint32_t wifi_hal_htonl(uint32_t x)
{
    return wifi_hal_ntohl(x);
}

/*
 * 保留常用名称，避免改动 wifi 侧所有调用点。
 * 若 lwIP 已定义（porting 层内部），则优先使用 lwIP 的实现。
 */
#ifndef ntohs
#define ntohs(x)  wifi_hal_ntohs(x)
#endif
#ifndef ntohl
#define ntohl(x)  wifi_hal_ntohl(x)
#endif
#ifndef htons
#define htons(x)  wifi_hal_htons(x)
#endif
#ifndef htonl
#define htonl(x)  wifi_hal_htonl(x)
#endif

#ifdef __cplusplus
}
#endif

#endif /* __WIFI_HAL_WIRE_H__ */