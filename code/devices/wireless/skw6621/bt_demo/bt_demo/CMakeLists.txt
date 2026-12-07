# Standalone business demo. All Bluetooth headers and binaries come from an external SDK.
cmake_minimum_required(VERSION 3.13)
project(bt_demo C)

set(BTSTACK_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../swtbt_sdk"
    CACHE PATH "Independent BTstack SDK directory containing cmake, include and lib")
if(DEFINED BTSTACK_DEMO_LIBRARY AND NOT "${BTSTACK_DEMO_LIBRARY}" STREQUAL "")
    message(FATAL_ERROR
        "BTSTACK_DEMO_LIBRARY is no longer supported. Move the archive and its matching headers "
        "into an independent SDK, set BTSTACK_SDK_ROOT, and remove the old cache entry "
        "with cmake -U BTSTACK_DEMO_LIBRARY.")
endif()
get_filename_component(BTSTACK_SDK_ROOT "${BTSTACK_SDK_ROOT}" ABSOLUTE
    BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
get_filename_component(_btstack_old_sdk "${CMAKE_CURRENT_SOURCE_DIR}/../btstack_sdk" ABSOLUTE)
if(BTSTACK_SDK_ROOT STREQUAL _btstack_old_sdk AND NOT EXISTS "${BTSTACK_SDK_ROOT}/cmake/BTstackSdkConfig.cmake")
    get_filename_component(BTSTACK_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../swtbt_sdk" ABSOLUTE)
    set(BTSTACK_SDK_ROOT "${BTSTACK_SDK_ROOT}" CACHE PATH "Independent SDK directory" FORCE)
endif()
# Pin the package directory so changing ROOT cannot reuse a cached previous SDK.
set(BTstackSdk_DIR "${BTSTACK_SDK_ROOT}/cmake")
if(NOT EXISTS "${BTstackSdk_DIR}/BTstackSdkConfig.cmake")
    message(FATAL_ERROR
        "BTstack SDK package configuration is missing: ${BTstackSdk_DIR}/BTstackSdkConfig.cmake\n"
        "Set BTSTACK_SDK_ROOT to an independent complete BTstack SDK directory.")
endif()
find_package(BTstackSdk CONFIG REQUIRED
    PATHS "${BTSTACK_SDK_ROOT}/cmake" NO_DEFAULT_PATH)
if(NOT BTSTACK_SDK_API_NAMESPACE STREQUAL "swtbt_stack")
    message(FATAL_ERROR "SDK namespace mismatch: install the rebuilt swtbt_stack SDK before building the demo.")
endif()

set(BTSTACK_PLATFORM_INCLUDE_DIRS "" CACHE STRING
    "Additional firmware RTOS/BSP include directories (semicolon separated)")
if(NOT RTOS_TOPDIR)
    get_filename_component(_btstack_rtos_topdir "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
    set(RTOS_TOPDIR "${_btstack_rtos_topdir}" CACHE PATH "Target firmware FreeRTOS root" FORCE)
endif()
if(NOT BTSTACK_DEMO_OUTPUT_DIR)
    set(BTSTACK_DEMO_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}")
endif()

set(_btstack_app "${CMAKE_CURRENT_SOURCE_DIR}/app")
set(BTSTACK_LIB_DEMO_APP_SRC
    ${_btstack_app}/swtbt_stack_main.c
    ${_btstack_app}/swtbt_stack_host.c
    ${_btstack_app}/swtbt_stack_shell.c
    ${_btstack_app}/demo/swtbt_stack_demos.c
    ${_btstack_app}/hci_log/hci_log.c
    ${_btstack_app}/hci_log/hci_log_shell.c
    ${_btstack_app}/demo/common/swtbt_stack_demo_dispatch.c
    ${_btstack_app}/demo/common/swtbt_stack_demo_gap.c
    ${_btstack_app}/demo/classic/swtbt_stack_classic.c
    ${_btstack_app}/demo/classic/swtbt_stack_classic_shell.c
    ${_btstack_app}/demo/a2dp_source/swtbt_stack_a2dp_source.c
    ${_btstack_app}/demo/a2dp_source/swtbt_stack_a2dp_shell.c
    ${_btstack_app}/demo/a2dp_source/swtbt_stack_a2dp_media.c
    ${_btstack_app}/demo/avrcp/swtbt_stack_avrcp.c
    ${_btstack_app}/demo/audio_link/swtbt_stack_audio_link.c
    ${_btstack_app}/demo/audio_link/swtbt_stack_audio_shell.c
    ${_btstack_app}/demo/scan/swtbt_stack_scan.c
    ${_btstack_app}/demo/scan/swtbt_stack_scan_shell.c
    ${_btstack_app}/demo/scan/ble/swtbt_stack_ble_scan.c
    ${_btstack_app}/demo/scan/classic/swtbt_stack_classic_scan.c
    ${_btstack_app}/demo/scan/classic/swtbt_stack_classic_scan_shell.c
    ${_btstack_app}/demo/gatt_server/swtbt_stack_gatts.c
    ${_btstack_app}/demo/gatt_client/swtbt_stack_gattc.c
)
add_library(btstack_skw_app STATIC ${BTSTACK_LIB_DEMO_APP_SRC})
set_target_properties(btstack_skw_app PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${BTSTACK_DEMO_OUTPUT_DIR}")
target_include_directories(btstack_skw_app PRIVATE
    ${_btstack_app}
    ${_btstack_app}/hci_log
    ${_btstack_app}/demo/common
    ${_btstack_app}/demo/classic
    ${_btstack_app}/demo/a2dp_source
    ${_btstack_app}/demo/avrcp
    ${_btstack_app}/demo/audio_link
    ${_btstack_app}/demo/scan
    ${_btstack_app}/demo/scan/ble
    ${_btstack_app}/demo/scan/classic
    ${_btstack_app}/demo/gatt_server
    ${_btstack_app}/demo/gatt_client
    ${BTSTACK_PLATFORM_INCLUDE_DIRS}
    ${RTOS_TOPDIR}/os/freertos/include
    ${RTOS_TOPDIR}/include
    ${RTOS_TOPDIR}/xburst2/include
    ${RTOS_TOPDIR}/riscv1/include
    ${RTOS_TOPDIR}/newlib_riscv/include
    ${RTOS_TOPDIR}/riscv1/soc_g32s10x/include
    ${RTOS_TOPDIR}/filesystem/include
    ${RTOS_TOPDIR}
)
target_link_libraries(btstack_skw_app PUBLIC BTstack::SDK)
