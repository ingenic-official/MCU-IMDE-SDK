/*
 * Copyright (C) 2018-2024 AICSemi Ltd.
 *
 * All Rights Reserved
 *
 * Stub implementations for host-library symbols not present in the
 * open-source host tree. These symbols are referenced by
 * libaic8800_driver.a (compiled from host/) but their implementations
 * reside in proprietary closed-source components.
 *
 * NOTE: htons() and inet_aton() wrappers are now provided by
 *       platform/netif/netif_port.c (synced from baseline).
 */

#include "wifi_api.h"
#include "aic_log.h"
#include <string.h>
#include <stdio.h>

/* ============================================================
 * Closed-source stubs — symbols from proprietary host components
 * ============================================================ */

/* NOTE: The following previously-stubbed symbols are now implemented
 * in the open-source host driver (synced from baseline):
 *   - rwnx_send_get_sta_info_req  →  rwnx_msg_tx.c
 *   - fhost_super_scan            →  fhost.c
 *   - fhost_search_itf_idx        →  wlan_if.c
 *   - htons / inet_aton           →  netif_port.c
 */

/* All other host driver stubs removed — the recompiled host library now
 * provides all previously-stubbed symbols (rwnx_hw_wifi_mode_get/set,
 * wlan_if_super_scan, etc.).
 *
 * Platform feature stubs (iperf, bt_uart, FSC BT) also removed —
 * these features are controlled by compile-time macros:
 *   - iperf:    #ifdef CONFIG_IPERF in wifi_port_cmd.c
 *   - BT UART:  #ifdef AIC_FEATURE_BT in wifi_port_cmd.c
 *   - FSC BT:   excluded from fsc/Makefile (AIC8800 RTOS does not use FSC BT)
 */
