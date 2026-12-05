/*
 * wifi_hal.h - WiFi 驱动与 lwIP 之间的抽象层接口（稳定 ABI，零 lwIP 依赖）
 *
 * 该头文件是 wifi 预编译库（.a）访问网络协议栈的唯一入口。
 * 所有与 lwIP 相关的内容（头文件、结构体、API 调用）都被隔离在
 * porting 层的实现文件（wifi_hal.c / wifi_hal_dhcpd.c）中，交付给客户
 * 后以源码形式在客户 SDK 上编译。
 *
 * 约束：wifi 目录下进入 .a 的源文件，只能依赖本头文件定义的稳定接口。
 */
#ifndef __WIFI_HAL_H__
#define __WIFI_HAL_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- ABI 版本 ---- */
#define WIFI_HAL_ABI_VERSION  1

/* ---- 基础类型 ---- */
typedef int   wifi_hal_err_t;

typedef struct wifi_hal_pkt   wifi_hal_pkt_t;
typedef struct wifi_hal_netif wifi_hal_netif_t;
typedef struct wifi_hal_dhcpd wifi_hal_dhcpd_t;

/* pbuf 类型（语义对齐 lwIP PBUF_*） */
typedef enum {
    WIFI_HAL_PKT_REF  = 0,
    WIFI_HAL_PKT_POOL = 1,
    WIFI_HAL_PKT_RAM  = 2,
    WIFI_HAL_PKT_ROM  = 3,
} wifi_hal_pkt_type_t;

/* pbuf 层（语义对齐 lwIP PBUF_*_LAYER） */
typedef enum {
    WIFI_HAL_PKT_RAW       = 0,
    WIFI_HAL_PKT_TRANSPORT = 1,
    WIFI_HAL_PKT_IP        = 2,
    WIFI_HAL_PKT_LINK      = 3,
} wifi_hal_pkt_layer_t;

/* zero-copy 数据包释放回调：由调用方提供，用于释放 pbuf 外的数据缓冲 */
typedef void (*wifi_hal_pkt_free_cb)(void *data);

/* 链路层输出回调：wifi 把以太网帧交回协议栈 */
typedef int (*wifi_hal_linkoutput_fn)(wifi_hal_netif_t *netif, wifi_hal_pkt_t *p);

/* ---- ABI 版本校验 ---- */
uint32_t wifi_hal_abi_version(void);

/* ---- 初始化（RX 内存池等） ---- */
void wifi_hal_init(void);

/* ---- 数据包操作 ---- */
wifi_hal_pkt_t *wifi_hal_pkt_alloc(wifi_hal_pkt_layer_t layer,
                                   uint16_t len, wifi_hal_pkt_type_t type);
wifi_hal_pkt_t *wifi_hal_pkt_alloc_custom(void *data, uint16_t len,
                                          wifi_hal_pkt_free_cb free_cb);
void            wifi_hal_pkt_free(wifi_hal_pkt_t *p);
void            wifi_hal_pkt_ref(wifi_hal_pkt_t *p);
void           *wifi_hal_pkt_payload(wifi_hal_pkt_t *p);
uint16_t        wifi_hal_pkt_len(wifi_hal_pkt_t *p);
uint16_t        wifi_hal_pkt_tot_len(wifi_hal_pkt_t *p);
wifi_hal_pkt_t *wifi_hal_pkt_next(wifi_hal_pkt_t *p);
int             wifi_hal_pkt_add_header(wifi_hal_pkt_t *p, int16_t len);
int             wifi_hal_pkt_add_header_force(wifi_hal_pkt_t *p, int16_t len);
int             wifi_hal_pkt_remove_header(wifi_hal_pkt_t *p, uint16_t len);
wifi_hal_pkt_t *wifi_hal_pkt_clone(wifi_hal_pkt_layer_t layer,
                                   wifi_hal_pkt_type_t type, wifi_hal_pkt_t *p);
wifi_hal_pkt_t *wifi_hal_pkt_coalesce(wifi_hal_pkt_t *p, wifi_hal_pkt_layer_t layer);
int             wifi_hal_pkt_take(wifi_hal_pkt_t *p, const void *data, uint16_t len);

/* ---- netif 操作 ---- */
wifi_hal_netif_t *wifi_hal_netif_create(void *state, const uint8_t mac[6],
                                        wifi_hal_linkoutput_fn linkoutput);
void              wifi_hal_netif_destroy(wifi_hal_netif_t *nif);
void             *wifi_hal_netif_state(wifi_hal_netif_t *nif);
int               wifi_hal_netif_link_up(wifi_hal_netif_t *nif);
int               wifi_hal_netif_link_down(wifi_hal_netif_t *nif);
const char       *wifi_hal_netif_name(wifi_hal_netif_t *nif, char *buf,
                                      unsigned int len);

/* 协议包输入（对应 lwIP tcpip_inpkt + ethernet_input），返回 0 表示被接管 */
int wifi_hal_eth_input(wifi_hal_netif_t *nif, wifi_hal_pkt_t *p);

/* ---- DHCP client ---- */
int  wifi_hal_dhcp_client_start(wifi_hal_netif_t *nif);
void wifi_hal_dhcp_client_stop(wifi_hal_netif_t *nif);

/* ---- DHCP server（实现位于 wifi_hal_dhcpd.c）---- */
/*
 * 启动 DHCP server，参数为空字符串/NULL 时使用默认值。
 * 内部会先设置网卡 IP/掩码/网关并 link up。
 */
int  wifi_hal_dhcpd_start(wifi_hal_netif_t *nif,
                          const char *server_ip, const char *netmask,
                          const char *pool_start, const char *pool_end,
                          unsigned int lease_time_sec);
void wifi_hal_dhcpd_stop(wifi_hal_netif_t *nif);

#ifdef __cplusplus
}
#endif

#endif /* __WIFI_HAL_H__ */