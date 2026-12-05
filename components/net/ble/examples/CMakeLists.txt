if(NOT CONFIG_NET_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "Network service examples require CONFIG_NET_BUILD_EXAMPLES=y")
endif()

if(NOT CONFIG_NET_EXAMPLE_BLE)
    message(FATAL_ERROR
        "The BLE example directory is the application but "
        "CONFIG_NET_EXAMPLE_BLE is not set")
endif()

set(_net_example_sources
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_net_ble_example.c")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_net_example_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
