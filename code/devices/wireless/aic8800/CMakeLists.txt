# AIC8800 WiFi vendor driver build rules
# This file is included by code/devices/wireless/CMakeLists.txt
# when CONFIG_WIRELESS_AIC8800=y.
#
# The AIC8800 vendor driver is distributed as precompiled .a libraries.  We
# compile only the thin platform adaptation layer (platform/) and the main
# adaptation bridge (im_wifi_aic8800.c).
#
# The vendor ships a single unified library, lib/libaic8800_driver.a, with no
# model suffix: per-model differences are resolved at runtime from the
# aic_chip_desc data table indexed by chipid.  That table is implemented by
# platform/fmac/aic_chip_desc_port.c, which MUST be compiled here — the library
# carries an undefined reference to aic_chip_desc_lookup.

set(AIC8800_DIR "${CMAKE_CURRENT_LIST_DIR}")

# --------------------------------------------------------------------------
#  Include paths — port layer headers + platform headers
# --------------------------------------------------------------------------
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${AIC8800_DIR}/include"
    "${AIC8800_DIR}/include/drv_api"
    "${AIC8800_DIR}/include/drv_api/inc"
    "${AIC8800_DIR}/include/drv_wifi"
    "${AIC8800_DIR}/include/utils"
    "${AIC8800_DIR}/include/utils/inc"
    "${AIC8800_DIR}/port/inc"
    "${AIC8800_DIR}/platform"
    "${AIC8800_DIR}/platform/include"
    "${AIC8800_DIR}/platform/hal"
    "${AIC8800_DIR}/platform/fmac"
    "${AIC8800_DIR}/platform/fmac/fw"
    "${AIC8800_DIR}/platform/wifi"
    "${AIC8800_DIR}/platform/bt"
    "${AIC8800_DIR}/platform/uapapi/inc"
    "${AIC8800_DIR}/platform/netif"
    "${AIC8800_DIR}/platform/iperf"
    "${AIC8800_DIR}/platform/rtos"
)

# --------------------------------------------------------------------------
#  Proj wireless infrastructure (for im_wireless.h, im_wifi_sdio_transport.h)
# --------------------------------------------------------------------------
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/include"
    "${SDK_ROOT}/code/middleware/msc/protocol"
)

# --------------------------------------------------------------------------
#  Platform adaptation sources (compiled from source)
# --------------------------------------------------------------------------
set(AIC_PLATFORM_SOURCES
    # -- Port stubs (SDIO, OS, network, WLAN) --
    "${AIC8800_DIR}/platform/port_stubs.c"
    "${AIC8800_DIR}/platform/platform_init.c"
    "${AIC8800_DIR}/platform/dhcp_server.c"

    # -- HAL port (SDIO bus access) --
    "${AIC8800_DIR}/platform/hal/plat_port.c"
    "${AIC8800_DIR}/platform/hal/sdio_bus.c"
    "${AIC8800_DIR}/platform/hal/sdio_port.c"

    # -- FMAC (firmware download, init) --
    "${AIC8800_DIR}/platform/fmac/aic_fw_port.c"
    "${AIC8800_DIR}/platform/fmac/userconfig.c"
    # -- 单库统一: 型号差异数据表 (aic_chip_desc_lookup), 统一库对它有无定义引用 --
    "${AIC8800_DIR}/platform/fmac/aic_chip_desc_port.c"

    # -- RTOS abstraction (FreeRTOS port) --
    # Timers and event groups come from the SDK's FreeRTOS
    # (third_party/freertos/timers.c, event_groups.c), enabled by
    # CONFIG_OS_FREERTOS_USE_TIMERS.  The port layer must not shadow them.
    "${AIC8800_DIR}/platform/rtos/rtos_freertos.c"

    # -- WiFi port (scan, connect, AP, P2P, WPS, command) --
    "${AIC8800_DIR}/platform/wifi/wifi_port.c"
    "${AIC8800_DIR}/platform/wifi/wifi_port_sta.c"
    "${AIC8800_DIR}/platform/wifi/wifi_port_ap.c"
    "${AIC8800_DIR}/platform/wifi/wifi_port_p2p.c"
    "${AIC8800_DIR}/platform/wifi/wifi_port_wps.c"
    "${AIC8800_DIR}/platform/wifi/wifi_port_cmd.c"
    "${AIC8800_DIR}/platform/wifi/wifi_port_plt.c"

    # -- BT host unified entry (self-gating: empty impl without a BT stack) --
    # wifi_port.c / wifi_port_plt.c call aic_bt_host_start() unconditionally;
    # the .c compiles the Bluedroid path only when AIC_BT_HOST_BLUEDROID is set.
    "${AIC8800_DIR}/platform/bt/aic_bt_host.c"

    # -- Network interface port (lwIP binding; requires lwIP) --
    # netif_port.c: compiled only when CONFIG_MIDDLEWARE_NET_LWIP=y
)

if(CONFIG_MIDDLEWARE_NET_LWIP)
    list(APPEND AIC_PLATFORM_SOURCES
        "${AIC8800_DIR}/platform/netif/netif_port.c"
    )
endif()

list(APPEND AIC_PLATFORM_SOURCES
    # -- Proj adaptation layer (Phase 4.3) --
    "${AIC8800_DIR}/im_wifi_aic8800.c"
)

# Conditionally include optional features
# BT UART/USB layer: omitted — depends on uart.h compat headers (not ported yet)
# TODO: Phase 4.5 — add UART compat layer for BT support
#if(CONFIG_WIRELESS_AIC_BT)
#    list(APPEND AIC_PLATFORM_SOURCES
#        "${AIC8800_DIR}/platform/bt/aic_bt_uart.c"
#        "${AIC8800_DIR}/platform/bt/aic_btusb.c"
#    )
#endif()

if(CONFIG_WIRELESS_AIC_IPERF)
    list(APPEND AIC_PLATFORM_SOURCES
        "${AIC8800_DIR}/platform/iperf/iperf.c"
    )
endif()

# --------------------------------------------------------------------------
#  BLE host (conditional on Kconfig)
# --------------------------------------------------------------------------
if(CONFIG_WIRELESS_AIC8800_BLE)
    # AIC_FEATURE_BT makes aicbt_init load the BT patch, feeds
    # aic_chip_desc.bt_support and selects the SDIO-mailbox HCI port in
    # userconfig.  The host-stack choice below selects the dispatcher branch
    # in platform/bt/aic_bt_host.c.
    target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
        AIC_FEATURE_BT
        AIC_HCI_OVER_SDIO
    )

    list(APPEND AIC_PLATFORM_SOURCES
        # HCI wrapper (RX queue/task) + SDIO mailbox transport
        "${AIC8800_DIR}/platform/bt/aic_hci.c"
        "${AIC8800_DIR}/platform/bt/aic_bt_sdio.c"
    )

    set(AIC_BLUEDROID_DIR "${AIC8800_DIR}/STACK/bluedroid")
    if(NOT EXISTS "${AIC_BLUEDROID_DIR}/sources.list")
        message(FATAL_ERROR
            "AIC Bluedroid stack missing: ${AIC_BLUEDROID_DIR} "
            "(extract the vendor diff package into STACK/)")
    endif()

    target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
        AIC_FEATURE_BLUEDROID
        AIC_BT_HOST_BLUEDROID)
    # wifi_port_cmd.c includes the BLE glue header under
    # AIC_FEATURE_BLUEDROID (blescan command).
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${AIC_BLUEDROID_DIR}/btm/aic/app")

    list(APPEND AIC_PLATFORM_SOURCES
        # im_ble_ops_t backend (JZ provisioning service)
        "${AIC8800_DIR}/im_ble_aic8800_bluedroid.c"
        # Vendor BLE glue: advertising + provisioning GATT service
        "${AIC_BLUEDROID_DIR}/btm/aic/app/aic_bt_gap.c"
        "${AIC_BLUEDROID_DIR}/btm/aic/app/aic_bt_gatt.c")

    set(AIC_BLUEDROID_INCLUDE_DIRS
        "${AIC_BLUEDROID_DIR}/btm/aic/include"
        "${AIC_BLUEDROID_DIR}/btm/aic/app"
        "${AIC_BLUEDROID_DIR}/btm/esp/include"
        "${AIC_BLUEDROID_DIR}/idf_common/include"
        "${AIC_BLUEDROID_DIR}/idf_common/osi/include"
        "${AIC_BLUEDROID_DIR}/idf_common/hci_log/include"
        "${AIC_BLUEDROID_DIR}/hci/include"
        "${AIC_BLUEDROID_DIR}/common/include"
        "${AIC_BLUEDROID_DIR}/stack/include"
        "${AIC_BLUEDROID_DIR}/stack/l2cap/include"
        "${AIC_BLUEDROID_DIR}/stack/btm/include"
        "${AIC_BLUEDROID_DIR}/stack/gatt/include"
        "${AIC_BLUEDROID_DIR}/stack/gap/include"
        "${AIC_BLUEDROID_DIR}/stack/sdp/include"
        "${AIC_BLUEDROID_DIR}/stack/smp/include"
        "${AIC_BLUEDROID_DIR}/stack/rfcomm/include"
        "${AIC_BLUEDROID_DIR}/device/include"
        "${AIC_BLUEDROID_DIR}/btm/esp/api/include/api"
        "${AIC_BLUEDROID_DIR}/idf_common/api/include/api"
        "${AIC_BLUEDROID_DIR}/btc/include"
        "${AIC_BLUEDROID_DIR}/btc/profile/std/include"
        "${AIC_BLUEDROID_DIR}/idf_common/btc/include"
        "${AIC_BLUEDROID_DIR}/idf_common/btc/profile/esp/include"
        "${AIC_BLUEDROID_DIR}/idf_common/btc/profile/esp/blufi/include"
        "${AIC_BLUEDROID_DIR}/bta/include"
        "${AIC_BLUEDROID_DIR}/bta/sys/include"
        "${AIC_BLUEDROID_DIR}/bta/dm/include"
        "${AIC_BLUEDROID_DIR}/bta/gatt/include"
        "${AIC_BLUEDROID_DIR}/bta/sdp/include"
        "${AIC_BLUEDROID_DIR}/bta/jv/include"
        "${AIC_BLUEDROID_DIR}/bta/hh/include"
        "${AIC8800_DIR}/port/inc"
        "${AIC8800_DIR}/platform"
        "${AIC8800_DIR}/platform/include"
        "${AIC8800_DIR}/platform/bt"
        "${AIC8800_DIR}/lib/include"
        "${AIC8800_DIR}/lib/include/drv_api"
        "${AIC8800_DIR}/lib/include/drv_api/inc"
        "${AIC8800_DIR}/lib/include/utils"
        "${AIC8800_DIR}/lib/include/utils/inc"
        "${AIC8800_DIR}/include"
        "${AIC8800_DIR}/include/drv_api"
        "${AIC8800_DIR}/include/drv_api/inc"
        "${AIC8800_DIR}/include/drv_wifi"
        "${AIC8800_DIR}/include/utils"
        "${AIC8800_DIR}/include/utils/inc")

    # The vendor sources.list is the single source of truth for the stack.
    file(STRINGS "${AIC_BLUEDROID_DIR}/sources.list" _AIC_BLUEDROID_REL)
    set(_AIC_BLUEDROID_SOURCES "")
    foreach(_aic_src IN LISTS _AIC_BLUEDROID_REL)
        string(STRIP "${_aic_src}" _aic_src)
        if(NOT _aic_src STREQUAL "" AND NOT _aic_src MATCHES "^#")
            list(APPEND _AIC_BLUEDROID_SOURCES
                "${AIC_BLUEDROID_DIR}/${_aic_src}")
        endif()
    endforeach()

    # Separate static library: the ESP-IDF shims in btm/esp/include must
    # not leak into the SDK headers of unrelated translation units.
    add_library(aic_bluedroid STATIC ${_AIC_BLUEDROID_SOURCES})
    target_link_libraries(aic_bluedroid PRIVATE
        imde_flags_${SDK_TARGET_CORE_NAME})
    target_include_directories(aic_bluedroid PRIVATE
        ${AIC_BLUEDROID_INCLUDE_DIRS})
    target_compile_definitions(aic_bluedroid PRIVATE
        AIC_FEATURE_BT
        AIC_FEATURE_BLUEDROID
        AIC_BT_HOST_BLUEDROID
        AIC_HCI_OVER_SDIO)
    target_compile_options(aic_bluedroid PRIVATE
        -w
        -std=gnu99
        -ffunction-sections
        -fdata-sections
        -include "${AIC_BLUEDROID_DIR}/btm/esp/include/bluedroid_compat.h")

    # The glue, backend and shared HCI sources need the stack headers too.
    set_source_files_properties(
        "${AIC8800_DIR}/platform/bt/aic_hci.c"
        "${AIC8800_DIR}/platform/bt/aic_bt_sdio.c"
        "${AIC8800_DIR}/platform/bt/aic_bt_host.c"
        "${AIC8800_DIR}/im_ble_aic8800_bluedroid.c"
        "${AIC_BLUEDROID_DIR}/btm/aic/app/aic_bt_gap.c"
        "${AIC_BLUEDROID_DIR}/btm/aic/app/aic_bt_gatt.c"
        PROPERTIES INCLUDE_DIRECTORIES "${AIC_BLUEDROID_INCLUDE_DIRS}")
endif()

# --------------------------------------------------------------------------
#  Suppress warnings on vendor source code (follows fatfs precedent)
# --------------------------------------------------------------------------
set_source_files_properties(
    ${AIC_PLATFORM_SOURCES}
    PROPERTIES COMPILE_OPTIONS "-w"
)

# --------------------------------------------------------------------------
#  Register platform sources with the firmware target
# --------------------------------------------------------------------------
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${AIC_PLATFORM_SOURCES}
)

# --------------------------------------------------------------------------
#  Chip model → vendor compile macros + precompiled library binding
# --------------------------------------------------------------------------
# The vendor source (port/inc/aic_cfg.h, platform/fmac/aic_fw_port.c) selects
# the firmware arrays by the CONFIG_AIC8800* compile macros.  These MUST match
# the precompiled driver library linked below; otherwise the linked archive and
# the compiled firmware diverge (chip model vs firmware mismatch).
#
#   D80 → CONFIG_AIC8800D80 + CONFIG_AIC8800D80_H + USE_5G  (H-revision D80)
#   DC  → CONFIG_AIC8800DC
#   DL  → CONFIG_AIC8800DC + CONFIG_NO_SDIO_FUNC_RELEASE   (DC variant)
#   DW  → CONFIG_AIC8800DW
# SDIO is the only bus supported by this port → CONFIG_SDIO_SUPPORT.
#
# Unknown values fail configuration rather than silently falling back to the
# generic firmware, so a typo can never produce a mismatched firmware image.
#
# Note the D80 row is equivalent to the Makefile's comment-out of
# -DCONFIG_AIC8800D80: aic_cfg.h falls back to defining it whenever none of
# D80/DW/DC/D80N/D80X2 is set (the "_H" macro is not one of the five it tests).
set(AIC_CHIP "${CONFIG_WIRELESS_AIC8800_CHIP}")

if(AIC_CHIP STREQUAL "D80")
    set(AIC_CHIP_DEFS CONFIG_AIC8800D80 CONFIG_AIC8800D80_H USE_5G)
elseif(AIC_CHIP STREQUAL "DC")
    set(AIC_CHIP_DEFS CONFIG_AIC8800DC)
elseif(AIC_CHIP STREQUAL "DL")
    set(AIC_CHIP_DEFS CONFIG_AIC8800DC CONFIG_NO_SDIO_FUNC_RELEASE)
elseif(AIC_CHIP STREQUAL "DW")
    set(AIC_CHIP_DEFS CONFIG_AIC8800DW)
else()
    message(FATAL_ERROR
        "Invalid CONFIG_WIRELESS_AIC8800_CHIP=\"${AIC_CHIP}\". "
        "Valid values: D80, DC, DL, DW.")
endif()

# 单库统一: host 产物恒为 libaic8800_driver.a (无型号后缀), 型号差异由
# aic_chip_desc 数据表运行时分发, 不再按 family 分库。磁盘上遗留的
# libaic8800_driver_D80/DC/DL/DW.a 是旧的分库产物, 已不再使用。
set(AIC_CHIP_LIB_PATH "${AIC8800_DIR}/lib/libaic8800_driver.a")
if(NOT EXISTS "${AIC_CHIP_LIB_PATH}")
    message(FATAL_ERROR
        "AIC driver library missing: ${AIC_CHIP_LIB_PATH}")
endif()

# --------------------------------------------------------------------------
#  Link precompiled vendor libraries
# --------------------------------------------------------------------------
if(TARGET aic_bluedroid)
    set(_AIC_BLUEDROID_LINK aic_bluedroid)
else()
    set(_AIC_BLUEDROID_LINK)
endif()

target_link_libraries(${SDK_FIRMWARE_TARGET} PRIVATE
    -Wl,--start-group
    "${AIC_CHIP_LIB_PATH}"
    "${AIC8800_DIR}/lib/libaic_mbedtls.a"
    ${_AIC_BLUEDROID_LINK}
    m
    -Wl,--end-group
)


# NOTE: the FreeRTOS timer settings (configUSE_TIMERS, configTIMER_TASK_*,
# INCLUDE_xTimerPendFunctionCall) deliberately do NOT appear here.  They belong
# in FreeRTOSConfig.h, which every translation unit includes; PRIVATE defines
# on this target would only reach the sources compiled here, leaving the
# FreeRTOS library's timers.c with configUSE_TIMERS=0 and its symbols undefined.
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    # CONFIG_NO_WPA_MSG       # aic_cfg.mk:129
    SYS_SOCK_DEFINE         # platform_config.mk:50 — 平台已提供 POSIX socket 类型
    SYS_NET_DEFINE          # platform_config.mk:51 — 平台已提供 netif 类型体系
    PLATFORM_NO_FILE        # platform_config.mk:52 — 平台无 stdio FILE 类型
    CONFIG_SDIO_SUPPORT     # aic_cfg.mk:93
    CONFIG_LOAD_FW=2        # platform_config.mk:60 — innermode, aic_fw_port.c 守护内嵌固件数组
    WPA_TYPES_DEFINED       # platform_config.mk:67 — 复用 SDK types.h, 避免 u8/u16/... 重复 typedef
    AIC_FEATURE_P2P         # aic_cfg.mk:114 — AIC_FEATURE_P2P 默认 1
    CONFIG_P2P_SUPPORT      # aic_cfg.mk:115
    CONFIG_RX_NOCOPY        # aic_cfg.mk:146 — 默认 1; 平台未开 LWIP_SUPPORT_CUSTOM_PBUF 时自动降级
    ${AIC_CHIP_DEFS}
)
