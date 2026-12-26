if(NOT CONFIG_MIDDLEWARE_PM)
    message(FATAL_ERROR
        "The AON cycle test requires CONFIG_MIDDLEWARE_PM=y (it selects "
        "DRIVER_PM, DRIVER_AON and DRIVER_CPM)")
endif()

# The two core entries share only the editable configuration header and public
# declarations. Each core owns its sequential control flow.
# The application entry of the V0 image replaces main/core_v0/main.c.
set(SDK_V0_APP_SOURCE "${CMAKE_CURRENT_LIST_DIR}/v0/v0_main.c")

if(CONFIG_BUILD_CORE_V1)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/v1/main.c"
        "${CMAKE_CURRENT_LIST_DIR}/v1/aon_cycle_v1.c")

    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

endif()

if(DEFINED SDK_V0_IMAGE_TARGET
        AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL ""
        AND TARGET ${SDK_V0_IMAGE_TARGET})
    target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/v0/aon_cycle_v0.c")

    target_include_directories(${SDK_V0_IMAGE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

endif()
