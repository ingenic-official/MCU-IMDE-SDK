# ATBM6031 (WiFi4 / ASMLITE) vendor driver build rules.
# Included by code/devices/wireless/CMakeLists.txt when
# CONFIG_WIRELESS_ATBM6031=y.

set(ATBM6031_DIR "${CMAKE_CURRENT_LIST_DIR}")

# --------------------------------------------------------------------------
#  Include paths — vendor SDK headers first, then proj platform headers
# --------------------------------------------------------------------------
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${ATBM6031_DIR}/include"
    "${ATBM6031_DIR}/os/include"
    "${ATBM6031_DIR}/os/Ingenic/include"
    "${ATBM6031_DIR}/os/Ingenic/user"
    "${ATBM6031_DIR}/hal/include"
    "${ATBM6031_DIR}/hal/sdio"
    "${ATBM6031_DIR}/hal/compress"
    "${ATBM6031_DIR}/api"
    "${ATBM6031_DIR}/net/include"
    "${ATBM6031_DIR}/net/include/proto"
    "${ATBM6031_DIR}/net/wpa"
    "${ATBM6031_DIR}/net/wpa/crypto/include"
    "${ATBM6031_DIR}/net/wpa/sae/include"
    "${ATBM6031_DIR}/net/wpa/wps/include"
    "${ATBM6031_DIR}/net/wpa/p2p/include"
)

# Proj wireless infrastructure (im_wireless.h and MSC SDIO APIs).
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/include"
    "${SDK_ROOT}/code/middleware/msc/protocol"
)

# --------------------------------------------------------------------------
#  Source files organised by layer
# --------------------------------------------------------------------------

# -- OS adaptation layer (proj platform wrappers) --
file(GLOB ATBM_OS_SOURCES
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_thread.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_mutex.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_timer.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_atomic.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_mem.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_msgQ.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_skbuf.c"
    "${ATBM6031_DIR}/os/Ingenic/atbm_os_api.c"
    "${ATBM6031_DIR}/os/Ingenic/sdio/atbm_os_sdio.c"
    "${ATBM6031_DIR}/os/Ingenic/user/dhcp_server_raw.c"
)

# -- API layer --
file(GLOB ATBM_API_SOURCES
    "${ATBM6031_DIR}/api/atbm_api.c"
)

# -- HAL layer (core driver) --
file(GLOB ATBM_HAL_SOURCES
    "${ATBM6031_DIR}/hal/atbm_main.c"
    "${ATBM6031_DIR}/hal/atbm_init.c"
    "${ATBM6031_DIR}/hal/atbm_sta.c"
    "${ATBM6031_DIR}/hal/atbm_ap.c"
    "${ATBM6031_DIR}/hal/atbm_task.c"
    "${ATBM6031_DIR}/hal/atbm_queue.c"
    "${ATBM6031_DIR}/hal/atbm_thread.c"
    "${ATBM6031_DIR}/hal/atbm_timer.c"
    "${ATBM6031_DIR}/hal/atbm_txrx.c"
    "${ATBM6031_DIR}/hal/atbm_wsm.c"
    "${ATBM6031_DIR}/hal/atbm_skbuf.c"
    "${ATBM6031_DIR}/hal/atbm_special.c"
    "${ATBM6031_DIR}/hal/atbm_config.c"
    "${ATBM6031_DIR}/hal/atbm_etf.c"
    "${ATBM6031_DIR}/hal/atbm_wifi_driver_api.c"
    "${ATBM6031_DIR}/hal/atbm_phy_reg.c"
    "${ATBM6031_DIR}/hal/smartconfig.c"
)

# -- HAL SDIO sub-layer --
file(GLOB ATBM_SDIO_SOURCES
    "${ATBM6031_DIR}/hal/sdio/atbm_sdio.c"
    "${ATBM6031_DIR}/hal/sdio/atbm_sdio_fwio.c"
    "${ATBM6031_DIR}/hal/sdio/atbm_sdio_hwio.c"
    "${ATBM6031_DIR}/hal/sdio/atbm_sdio_bh.c"
    "${ATBM6031_DIR}/hal/sdio/atbm_dcxo_dpll.c"
)

# -- Network layer --
file(GLOB ATBM_NET_SOURCES
    "${ATBM6031_DIR}/net/atbm_connect.c"
    "${ATBM6031_DIR}/net/atbm_mgmt.c"
    "${ATBM6031_DIR}/net/atbm_key.c"
    "${ATBM6031_DIR}/net/atbm_agg.c"
    "${ATBM6031_DIR}/net/atbm_ratectrl.c"
    "${ATBM6031_DIR}/net/atbm_rc80211_pid_algo.c"
    "${ATBM6031_DIR}/net/atbm_util.c"
    "${ATBM6031_DIR}/net/atbm_bridge.c"
)

# -- WPA supplicant / hostapd --
file(GLOB ATBM_WPA_SOURCES
    "${ATBM6031_DIR}/net/wpa/hostapd_main.c"
    "${ATBM6031_DIR}/net/wpa/wpa_common.c"
    "${ATBM6031_DIR}/net/wpa/wpa_debug.c"
    "${ATBM6031_DIR}/net/wpa/wpa_event.c"
    "${ATBM6031_DIR}/net/wpa/wpa_main.c"
    "${ATBM6031_DIR}/net/wpa/aes_core.c"
    "${ATBM6031_DIR}/net/wpa/sha1.c"
    "${ATBM6031_DIR}/net/wpa/wpabuf.c"
)

# -- Crypto --
file(GLOB ATBM_CRYPTO_SOURCES
    "${ATBM6031_DIR}/net/wpa/crypto/aes-cbc.c"
    "${ATBM6031_DIR}/net/wpa/crypto/sha256.c"
    "${ATBM6031_DIR}/net/wpa/crypto/sha256-internal.c"
    "${ATBM6031_DIR}/net/wpa/crypto/bignum.c"
    "${ATBM6031_DIR}/net/wpa/crypto/base64.c"
    "${ATBM6031_DIR}/net/wpa/crypto/dh_groups.c"
    "${ATBM6031_DIR}/net/wpa/crypto/dh_group5.c"
    "${ATBM6031_DIR}/net/wpa/crypto/crypto_internal-modexp.c"
)

# -- SAE (WPA3) --
file(GLOB ATBM_SAE_SOURCES
    "${ATBM6031_DIR}/net/wpa/sae/sae.c"
    "${ATBM6031_DIR}/net/wpa/sae/dragonfly.c"
    "${ATBM6031_DIR}/net/wpa/sae/ecp.c"
    "${ATBM6031_DIR}/net/wpa/sae/ecp_curves.c"
    "${ATBM6031_DIR}/net/wpa/sae/pmksa_cache.c"
    "${ATBM6031_DIR}/net/wpa/sae/crypto_mbedlts.c"
)

# -- WPS (Wi-Fi Protected Setup) --
file(GLOB ATBM_WPS_SOURCES
    "${ATBM6031_DIR}/net/wpa/wps/eap_common.c"
    "${ATBM6031_DIR}/net/wpa/wps/eap_register.c"
    "${ATBM6031_DIR}/net/wpa/wps/eap_server_wsc.c"
    "${ATBM6031_DIR}/net/wpa/wps/ieee802_11_common.c"
    "${ATBM6031_DIR}/net/wpa/wps/uuid.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_attr_build.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_attr_parse.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_attr_process.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_common.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_dev_attr.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_enrollee.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_hostapd.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_main.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_registrar.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_sta.c"
    "${ATBM6031_DIR}/net/wpa/wps/wps_validate.c"
)

# -- Compress (HAL compression helpers) --
file(GLOB ATBM_COMPRESS_SOURCES
    "${ATBM6031_DIR}/hal/compress/compress.c"
    "${ATBM6031_DIR}/hal/compress/pq.c"
)

# -- BLE (conditional on Kconfig) --
if(CONFIG_WIRELESS_ATBM6031_BLE)
    # The vendor combo stack keeps its BLE data path (hal/atbm_ble.c,
    # hal/atbm_ble_driver_api.c, atbm_wsm.c) and the firmware SRAM layout
    # behind CONFIG_WIFI_BT_COMB, and atbm_main.c brings the BLE device up
    # under the same macro.  Kconfig owns the decision, so mirror it as a
    # compile definition for the whole firmware target.
    target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
        CONFIG_WIFI_BT_COMB=1
    )

    # NimBLE host include paths
    set(ATBM_NIMBLE_INCLUDE_DIRS
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/ans/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/bas/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/gap/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/gatt/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/ias/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/lls/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/tps/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/store/ram/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/store/config/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/util/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/transport/ioctl"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/npl/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/include"
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/include"
    )

    # BLE backend adaptation layer (JZ im_ble_ops_t backend + vendor combo HAL)
    file(GLOB ATBM_BLE_BACKEND_SOURCES
        "${ATBM6031_DIR}/im_ble_atbm6031.c"
        "${ATBM6031_DIR}/hal/atbm_ble.c"
        "${ATBM6031_DIR}/hal/atbm_ble_driver_api.c"
    )

    # NimBLE Host protocol stack (matches old platform build)
    file(GLOB ATBM_NIMBLE_HOST_SOURCES
        # nimble/host/src
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_att.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_att_clt.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_att_cmd.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_att_svr.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_eddystone.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_gap.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_gattc.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_gatts.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_gatts_lcl.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_adv.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_atomic.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_cfg.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_conn.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_dbg.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_flow.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_hci.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_hci_cmd.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_hci_evt.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_hci_util.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_id.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_log.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_mbuf.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_mqueue.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_misc.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_pvcy.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_startup.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_hs_stop.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_ibeacon.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_l2cap.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_l2cap_coc.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_l2cap_sig.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_l2cap_sig_cmd.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_monitor.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_sm_alg.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_sm.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_sm_cmd.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_sm_lgcy.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_sm_sc.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_store.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_store_util.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/src/ble_uuid.c"
        # nimble/host/services
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/ans/src/ble_svc_ans.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/bas/src/ble_svc_bas.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/gap/src/ble_svc_gap.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/gatt/src/ble_svc_gatt.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/ias/src/ble_svc_ias.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/lls/src/ble_svc_lls.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/services/tps/src/ble_svc_tps.c"
        # nimble/host/store
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/store/ram/src/ble_store_ram.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/store/config/src/ble_store_config.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/store/config/src/ble_store_config_conf.c"
        # nimble/host/util
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/host/util/src/addr.c"
        # nimble/src
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/src/ble_util.c"
        # transport/ioctl — ATBM HIF: TX via atbm_ble_dev_tx(), RX via
        # ble_msg_func(); also provides ble_hci_ram_init() for nimble_port.c
        "${ATBM6031_DIR}/ble_host/nimble_v42/nimble/transport/ioctl/ble_hci_hif.c"
        # porting/npl
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/npl/src/nimble_port_os.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/npl/src/npl_os.c"
        # porting/nimble
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/src/nimble_port.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/src/endian.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/src/mem.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/src/os_mbuf.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/src/os_mempool.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/porting/nimble/src/os_msys_init.c"
        # ext/tinycrypt (selected files only)
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/src/aes_decrypt.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/src/aes_encrypt.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/src/cmac_mode.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/src/ecc.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/src/ecc_dh.c"
        "${ATBM6031_DIR}/ble_host/nimble_v42/ext/tinycrypt/src/utils.c"
    )

    set(ATBM_BLE_SOURCES
        ${ATBM_BLE_BACKEND_SOURCES}
        ${ATBM_NIMBLE_HOST_SOURCES}
    )

    # The SDK's code/include also provides os/os.h (the proj OS wrapper), and it
    # precedes our include directories on the command line.  NimBLE has its own
    # os/os.h under porting/nimble/include, so the host sources and the adapter
    # — and only those, the vendor HAL keeps using the proj os/os.h — get the
    # NimBLE directories prepended.
    set_source_files_properties(
        ${ATBM_NIMBLE_HOST_SOURCES}
        "${ATBM6031_DIR}/im_ble_atbm6031.c"
        PROPERTIES INCLUDE_DIRECTORIES "${ATBM_NIMBLE_INCLUDE_DIRS}"
    )
else()
    set(ATBM_BLE_SOURCES "")
endif()

# -- Main adaptation layer (im_wireless_ops_t bridge) --
list(APPEND ATBM_ADAPT_SOURCES
    "${ATBM6031_DIR}/im_wifi_atbm6031.c"
)

# --------------------------------------------------------------------------
#  Suppress warnings on vendor source code (follows fatfs / atbm6162)
# --------------------------------------------------------------------------
set_source_files_properties(
    ${ATBM_ADAPT_SOURCES}
    ${ATBM_OS_SOURCES}
    ${ATBM_API_SOURCES}
    ${ATBM_HAL_SOURCES}
    ${ATBM_SDIO_SOURCES}
    ${ATBM_NET_SOURCES}
    ${ATBM_WPA_SOURCES}
    ${ATBM_CRYPTO_SOURCES}
    ${ATBM_SAE_SOURCES}
    ${ATBM_WPS_SOURCES}
    ${ATBM_COMPRESS_SOURCES}
    PROPERTIES COMPILE_OPTIONS "-w"
)

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${ATBM_ADAPT_SOURCES}
    ${ATBM_OS_SOURCES}
    ${ATBM_API_SOURCES}
    ${ATBM_HAL_SOURCES}
    ${ATBM_SDIO_SOURCES}
    ${ATBM_NET_SOURCES}
    ${ATBM_WPA_SOURCES}
    ${ATBM_CRYPTO_SOURCES}
    ${ATBM_SAE_SOURCES}
    ${ATBM_WPS_SOURCES}
    ${ATBM_COMPRESS_SOURCES}
    ${ATBM_BLE_SOURCES}
)
