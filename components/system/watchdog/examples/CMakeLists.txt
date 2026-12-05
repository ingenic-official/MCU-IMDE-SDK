if(NOT CONFIG_SYSTEM_WATCHDOG_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "Watchdog examples require CONFIG_SYSTEM_WATCHDOG_BUILD_EXAMPLES=y")
endif()

set(_watchdog_example_sources
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_system_watchdog_example.c")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_watchdog_example_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IM_SYSTEM_WATCHDOG_EXAMPLE_ENTRY=im_system_watchdog_example_start")
