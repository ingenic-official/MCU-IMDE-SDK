# HMI example application.
#
# Select this directory with -D SDK_APP_DIR=.../components/hmi/examples
if(NOT CONFIG_COMPONENT_HMI)
    message(FATAL_ERROR "hmi example requires CONFIG_COMPONENT_HMI=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/hmi_example.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
