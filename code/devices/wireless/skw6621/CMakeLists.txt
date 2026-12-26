# SKW6621 WiFi vendor driver build rules
# This file is included by code/devices/wireless/CMakeLists.txt
# when CONFIG_WIRELESS_SKW6621=y.
#
# The SKW6621 driver is distributed as a set of precompiled .a libraries.
# We compile the thin vendor glue layer (compat shims) and
# the adaptation bridge (im_wifi_skw6621.c).

set(SKW6621_DIR "${CMAKE_CURRENT_LIST_DIR}")

# --------------------------------------------------------------------------
#  Include paths — vendor headers + porting layer + proj infrastructure
# --------------------------------------------------------------------------
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SKW6621_DIR}"
    "${SKW6621_DIR}/porting"
)

# --------------------------------------------------------------------------
#  Proj wireless infrastructure (for im_wireless.h and MSC SDIO APIs)
# --------------------------------------------------------------------------
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/include"
    "${SDK_ROOT}/code/middleware/msc/protocol"
)

# --------------------------------------------------------------------------
#  Vendor glue sources (compiled from source)
# --------------------------------------------------------------------------
set(SKW6621_SOURCES
    # -- Linux-kernel-style SDIO/GPIO/IRQ compat shims --
    "${SKW6621_DIR}/vendor/skw6621_compat.c"

    # -- Proj adaptation layer (Phase 5.3) --
    "${SKW6621_DIR}/im_wifi_skw6621.c"
    "${SKW6621_DIR}/porting/wifi_hal.c"
    "${SKW6621_DIR}/porting/wifi_hal_dhcpd.c"
)

# --------------------------------------------------------------------------
#  Suppress warnings on vendor source code (follows fatfs precedent)
# --------------------------------------------------------------------------
set_source_files_properties(
    ${SKW6621_SOURCES}
    PROPERTIES COMPILE_OPTIONS "-w"
)

# --------------------------------------------------------------------------
#  Register sources with the firmware target
# --------------------------------------------------------------------------
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${SKW6621_SOURCES}
)

# --------------------------------------------------------------------------
#  Dual-mode BTstack host
#
#  bt_demo/bt_demo/app is the SeekWave reference application and
#  bt_demo/swtbt_sdk holds libbtstack_swt.a (BR/EDR + BLE) plus its fixed
#  configuration headers.  The sources are compiled into the firmware target
#  directly; only the stack itself comes from the prebuilt archive.
#
#  The host is shared: WIRELESS_SKW6621_BT adds the classic-Bluetooth product
#  path, WIRELESS_SKW6621_BLE adds the LE provisioning backend, and both may
#  be enabled at the same time.  Classic sources are only compiled for the BT
#  option, so a BLE-only build never initialises classic Bluetooth.
#
#  SWTBT_SHELL_IM_SHELL selects the im_shell backend in app/shell_macro.h and
#  CONFIG_BT_BTSTACK_SDIO matches the configuration libbtstack_swt.a was
#  built with.
# --------------------------------------------------------------------------
if(CONFIG_WIRELESS_SKW6621_BT OR CONFIG_WIRELESS_SKW6621_BLE)
    set(SKW6621_BT_DIR "${SKW6621_DIR}/bt_demo")
    set(SKW6621_BT_SDK_DIR "${SKW6621_BT_DIR}/swtbt_sdk")
    set(SKW6621_BT_APP_DIR "${SKW6621_BT_DIR}/bt_demo/app")

    # Host task, run loop and request dispatch: needed by both backends.
    set(SKW6621_BT_SOURCES
        "${SKW6621_DIR}/skw6621_bt_id.c"
        "${SKW6621_BT_APP_DIR}/swtbt_stack_main.c"
        "${SKW6621_BT_APP_DIR}/swtbt_stack_host.c"
        "${SKW6621_BT_APP_DIR}/demo/swtbt_stack_demos.c"
        "${SKW6621_BT_APP_DIR}/demo/common/swtbt_stack_demo_dispatch.c"
    )

    if(CONFIG_WIRELESS_SKW6621_BT)
        list(APPEND SKW6621_BT_SOURCES
            "${SKW6621_DIR}/im_bt_skw6621.c"
            "${SKW6621_BT_APP_DIR}/swtbt_stack_shell.c"
            "${SKW6621_BT_APP_DIR}/hci_log/hci_log.c"
            "${SKW6621_BT_APP_DIR}/hci_log/hci_log_shell.c"
            "${SKW6621_BT_APP_DIR}/demo/common/swtbt_stack_demo_gap.c"
            "${SKW6621_BT_APP_DIR}/demo/classic/swtbt_stack_classic.c"
            "${SKW6621_BT_APP_DIR}/demo/classic/swtbt_stack_classic_shell.c"
            "${SKW6621_BT_APP_DIR}/demo/avrcp/swtbt_stack_avrcp.c"
            "${SKW6621_BT_APP_DIR}/demo/scan/swtbt_stack_scan.c"
            "${SKW6621_BT_APP_DIR}/demo/scan/swtbt_stack_scan_shell.c"
            "${SKW6621_BT_APP_DIR}/demo/scan/ble/swtbt_stack_ble_scan.c"
            "${SKW6621_BT_APP_DIR}/demo/scan/classic/swtbt_stack_classic_scan.c"
            "${SKW6621_BT_APP_DIR}/demo/scan/classic/swtbt_stack_classic_scan_shell.c"
        )
        # Both vendor GATT demos call att_server_init() with their own
        # database, which would replace the provisioning DB.  They are only
        # dead demo code (their shell is never registered), but keep them out
        # when the BLE backend owns the ATT server.
        if(NOT CONFIG_WIRELESS_SKW6621_BLE)
            list(APPEND SKW6621_BT_SOURCES
                "${SKW6621_BT_APP_DIR}/demo/gatt_server/swtbt_stack_gatts.c"
                "${SKW6621_BT_APP_DIR}/demo/gatt_client/swtbt_stack_gattc.c")
        endif()

        # Both A2DP roles are compiled; the adapter registers exactly one
        # stream endpoint at a time and swaps it on a runtime role change.
        list(APPEND SKW6621_BT_SOURCES
            "${SKW6621_BT_APP_DIR}/demo/a2dp_sink/swtbt_stack_a2dp_sink.c"
            "${SKW6621_BT_APP_DIR}/demo/a2dp_sink/swtbt_stack_a2dp_sink_shell.c"
            "${SKW6621_BT_APP_DIR}/demo/a2dp_sink/swtbt_stack_sbc_decode.c")

        # Apache-2.0 Bluedroid/Open Interface SBC decoder.  libbtstack_swt.a
        # does not contain a decoder, only the encoder.
        set(_skw6621_oi_codec_dir
            "${SKW6621_BT_APP_DIR}/demo/a2dp_sink/oi_codec")
        list(APPEND SKW6621_BT_SOURCES
            "${_skw6621_oi_codec_dir}/srce/alloc.c"
            "${_skw6621_oi_codec_dir}/srce/bitalloc.c"
            "${_skw6621_oi_codec_dir}/srce/bitalloc-sbc.c"
            "${_skw6621_oi_codec_dir}/srce/bitstream-decode.c"
            "${_skw6621_oi_codec_dir}/srce/decoder-oina.c"
            "${_skw6621_oi_codec_dir}/srce/decoder-private.c"
            "${_skw6621_oi_codec_dir}/srce/decoder-sbc.c"
            "${_skw6621_oi_codec_dir}/srce/dequant.c"
            "${_skw6621_oi_codec_dir}/srce/framing.c"
            "${_skw6621_oi_codec_dir}/srce/framing-sbc.c"
            "${_skw6621_oi_codec_dir}/srce/oi_codec_version.c"
            "${_skw6621_oi_codec_dir}/srce/synthesis-sbc.c"
            "${_skw6621_oi_codec_dir}/srce/synthesis-dct8.c"
            "${_skw6621_oi_codec_dir}/srce/synthesis-8-generated.c")
        list(APPEND SKW6621_BT_SOURCES
            "${SKW6621_BT_APP_DIR}/demo/a2dp_source/swtbt_stack_a2dp_source.c"
            "${SKW6621_BT_APP_DIR}/demo/a2dp_source/swtbt_stack_a2dp_shell.c"
            "${SKW6621_BT_APP_DIR}/demo/a2dp_source/swtbt_stack_a2dp_media.c")
    endif()

    if(CONFIG_WIRELESS_SKW6621_BLE)
        list(APPEND SKW6621_BT_SOURCES "${SKW6621_DIR}/im_ble_skw6621.c")
    endif()

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${SKW6621_BT_SOURCES})

    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/bt"
        "${SKW6621_BT_APP_DIR}"
        "${SKW6621_BT_APP_DIR}/hci_log"
        "${SKW6621_BT_APP_DIR}/demo/common"
        "${SKW6621_BT_APP_DIR}/demo/classic"
        "${SKW6621_BT_APP_DIR}/demo/a2dp_source"
        "${SKW6621_BT_APP_DIR}/demo/a2dp_sink"
        "${SKW6621_BT_APP_DIR}/demo/a2dp_sink/oi_codec/include"
        "${SKW6621_BT_APP_DIR}/demo/avrcp"
        "${SKW6621_BT_APP_DIR}/demo/audio_link"
        "${SKW6621_BT_APP_DIR}/demo/scan"
        "${SKW6621_BT_APP_DIR}/demo/scan/ble"
        "${SKW6621_BT_APP_DIR}/demo/scan/classic"
        "${SKW6621_BT_APP_DIR}/demo/gatt_server"
        "${SKW6621_BT_APP_DIR}/demo/gatt_client"
        "${SKW6621_BT_SDK_DIR}/include/port"
        "${SKW6621_BT_SDK_DIR}/include/btstack/src"
        "${SKW6621_BT_SDK_DIR}/include/btstack/src/ble"
        "${SKW6621_BT_SDK_DIR}/include/btstack/src/classic"
        "${SKW6621_BT_SDK_DIR}/include/driver"
    )

    set(_skw6621_bt_demo_defs "CONFIG_BT_BTSTACK_SDIO=1")
    if(CONFIG_WIRELESS_SKW6621_BT)
        list(APPEND _skw6621_bt_demo_defs
            "CONFIG_WIRELESS_SKW6621_BT=1;SWTBT_SHELL_IM_SHELL=1")
        if(CONFIG_WIRELESS_SKW6621_BT_DEBUG)
            list(APPEND _skw6621_bt_demo_defs
                "CONFIG_WIRELESS_SKW6621_BT_DEBUG=1")
        endif()
    endif()
    if(CONFIG_WIRELESS_SKW6621_BLE)
        list(APPEND _skw6621_bt_demo_defs "CONFIG_WIRELESS_SKW6621_BLE=1")
    endif()

    # Only the vendor demo sources get -w and the printf-suppressing header.
    # Our adapters keep normal warnings and use im_log.h, but still need the
    # backend/config defines (CONFIG_WIRELESS_SKW6621_*).
    set(_skw6621_bt_adapter_sources
        "${SKW6621_DIR}/skw6621_bt_id.c"
        "${SKW6621_DIR}/im_bt_skw6621.c"
        "${SKW6621_DIR}/im_ble_skw6621.c")

    set(_skw6621_bt_vendor_sources ${SKW6621_BT_SOURCES})
    list(REMOVE_ITEM _skw6621_bt_vendor_sources ${_skw6621_bt_adapter_sources})

    # swtbt_log.h turns the demo's plain printf() into a no-op unless debug is
    # enabled. Forced in rather than included by every vendor file.
    set_source_files_properties(${_skw6621_bt_vendor_sources}
        PROPERTIES
        COMPILE_OPTIONS "-w;-include;${SKW6621_BT_APP_DIR}/swtbt_log.h"
        COMPILE_DEFINITIONS "${_skw6621_bt_demo_defs}")

    set_source_files_properties(${_skw6621_bt_adapter_sources}
        PROPERTIES
        COMPILE_DEFINITIONS "${_skw6621_bt_demo_defs}")

    # libbtstack_swt.a was built against a pre-10.4 FreeRTOS, where
    # xTaskGenericNotify()/xTaskGenericNotifyFromISR() had no notification
    # array index.  The firmware runs FreeRTOS V11, whose second argument is
    # the index, so the raw calls would index into the notification array with
    # the old ulValue.  Rename just this archive's references and forward them
    # to index 0 from vendor/skw6621_compat.c, alongside the legacy
    # xTaskNotifyWait bridge, without changing the firmware's FreeRTOS ABI.
    set(SKW6621_BT_STACK_SOURCE_ARCHIVE
        "${SKW6621_BT_SDK_DIR}/lib/libbtstack_swt.a")
    set(SKW6621_BT_STACK_ARCHIVE
        "${CMAKE_CURRENT_BINARY_DIR}/libbtstack_swt_freertos11.a")

    # The archive is only ever linked, never a compile source, so a
    # custom-command output would not get a build rule.  Generate it while
    # configuring and re-configure when the delivered archive changes.
    execute_process(
        COMMAND ${CMAKE_OBJCOPY}
            "--redefine-sym=xTaskGenericNotify=swtbt_oldabi_xTaskGenericNotify"
            "--redefine-sym=xTaskGenericNotifyFromISR=swtbt_oldabi_xTaskGenericNotifyFromISR"
            "${SKW6621_BT_STACK_SOURCE_ARCHIVE}"
            "${SKW6621_BT_STACK_ARCHIVE}"
        RESULT_VARIABLE _skw6621_bt_objcopy_result)
    if(NOT _skw6621_bt_objcopy_result EQUAL 0)
        message(FATAL_ERROR
            "failed to adapt libbtstack_swt.a notify symbols (${_skw6621_bt_objcopy_result})")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${SKW6621_BT_STACK_SOURCE_ARCHIVE}")
endif()

# --------------------------------------------------------------------------
#  Link precompiled vendor libraries
# --------------------------------------------------------------------------
# The vendor SDIO archive defines its own im_shell_custom_commands_register
# (registering the skw_sdio_lite test command).  The application layer owns
# that hook, so rename the archive's symbol and let the app call it instead.
set(SKW6621_SDIO_SOURCE_ARCHIVE
    "${SKW6621_DIR}/lib/libskw_sdio.a")
set(SKW6621_SDIO_ARCHIVE
    "${CMAKE_CURRENT_BINARY_DIR}/libskw_sdio_shell.a")
execute_process(
    COMMAND ${CMAKE_OBJCOPY}
        "--redefine-sym=im_shell_custom_commands_register=skw6621_shell_commands_register"
        "${SKW6621_SDIO_SOURCE_ARCHIVE}"
        "${SKW6621_SDIO_ARCHIVE}"
    RESULT_VARIABLE _skw6621_sdio_objcopy_result)
if(NOT _skw6621_sdio_objcopy_result EQUAL 0)
    message(FATAL_ERROR
        "failed to rename im_shell_custom_commands_register in libskw_sdio.a (${_skw6621_sdio_objcopy_result})")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${SKW6621_SDIO_SOURCE_ARCHIVE}")

set(SKW6621_LIBS
    "${SKW6621_SDIO_ARCHIVE}"
    "${SKW6621_DIR}/lib/libskw_wifi.a"
    "${SKW6621_DIR}/lib/libwpa_supplicant.a"
)

if(CONFIG_WIRELESS_SKW6621_BT OR CONFIG_WIRELESS_SKW6621_BLE)
    list(APPEND SKW6621_LIBS "${SKW6621_BT_STACK_ARCHIVE}")
endif()

target_link_libraries(${SDK_FIRMWARE_TARGET} PRIVATE
    -Wl,--start-group
    ${SKW6621_LIBS}
    -Wl,--end-group
    m
)

target_link_options(${SDK_FIRMWARE_TARGET} PRIVATE
    "-Wl,--wrap=xTaskCreate"
)

# Stacktrace generation first links a separate executable cloned from the
# firmware target.  Record non-library link options that clone must inherit.
set_property(GLOBAL APPEND PROPERTY SDK_PRELINK_EXTRA_LINK_OPTIONS
    "-Wl,--wrap=xTaskCreate"
)
