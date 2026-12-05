if(NOT CONFIG_NET_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "Network service examples require CONFIG_NET_BUILD_EXAMPLES=y")
endif()

if(CONFIG_NET_EXAMPLE_WIFI)
    set(_net_example_source im_net_wifi_example.c)
    set(_net_example_entry im_net_example_wifi_start)
    set(_net_example_needs_adapter FALSE)
elseif(CONFIG_NET_EXAMPLE_WIFI_DRIVER)
    set(_net_example_source im_net_wifi_driver_example.c)
    set(_net_example_entry im_net_example_wifi_driver_start)
    # This example calls the netif adapter directly.
    set(_net_example_needs_adapter TRUE)
else()
    message(FATAL_ERROR
        "The Wi-Fi example directory is the application but neither "
        "CONFIG_NET_EXAMPLE_WIFI nor CONFIG_NET_EXAMPLE_WIFI_DRIVER is set")
endif()

set(_net_example_sources
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/${_net_example_source}")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_net_example_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")

# im_net_wifi.h is not exported through the adapter's component interface.
if(_net_example_needs_adapter)
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/wifi")
endif()

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IM_NET_EXAMPLE_ENTRY=${_net_example_entry}")
