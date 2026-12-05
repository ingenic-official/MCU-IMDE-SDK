/*
 * wifi_hal_priv.h - porting 层内部共享定义（仅 porting 目录内源码使用）
 *
 * 该头文件包含对 lwIP 结构体的直接引用，wifi 预编译库（.a）不得包含本文件。
 */
#ifndef __WIFI_HAL_PRIV_H__
#define __WIFI_HAL_PRIV_H__

#include "lwip/netif.h"
#include "wifi_hal.h"

/* 内部 netif 实现：netif 必须是第一个成员，保证不透明指针可直接强转 */
struct wifi_hal_netif {
    struct netif netif;
    wifi_hal_linkoutput_fn linkoutput;
};

/* 从不透明句柄取回 lwIP netif 指针（仅 porting 内部使用） */
static inline struct netif *wifi_hal_netif_to_lwip(wifi_hal_netif_t *nif)
{
    return &nif->netif;
}

/* porting 内部调试日志（默认关闭） */
#ifndef WIFI_HAL_DEBUG
#define WIFI_HAL_DEBUG 0
#endif

#define WIFI_HAL_DBG(fmt, ...) \
    do { if (WIFI_HAL_DEBUG) printf(fmt, ##__VA_ARGS__); } while (0)

#endif /* __WIFI_HAL_PRIV_H__ */