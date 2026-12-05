/**
 * @file atbm_os_debug.h
 * @brief ATBM OS debug/logging — mapped to proj printf.
 *
 * The ATBM vendor code defines its own wifi_printk() macro in atbm_debug.h.
 * We only provide iot_printf() here which is the low-level printf used by
 * the vendor SDK's atbm_debug.h implementation.
 */
#ifndef ATBM_OS_DEBUG_H
#define ATBM_OS_DEBUG_H

#include <stdio.h>

/*
 * iot_printf is used extensively throughout the ATBM vendor code.
 * Map it to printf for bare-metal / FreeRTOS compatibility.
 */
#define iot_printf(...)   do { printf(__VA_ARGS__); } while (0)

#define __ATBM_FUNCTION__ __func__

#endif /* ATBM_OS_DEBUG_H */
