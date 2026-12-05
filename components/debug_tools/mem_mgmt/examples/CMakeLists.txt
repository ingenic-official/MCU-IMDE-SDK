# Memory accounting example application.
#
# Select this directory with -D SDK_APP_DIR=.../debug_tools/mem_mgmt/examples
if(NOT CONFIG_DEBUG_TOOLS)
    message(FATAL_ERROR "mem_mgmt example requires CONFIG_DEBUG_TOOLS=y")
endif()

if(NOT CONFIG_DEBUG_TOOLS_MEM_MGMT)
    message(FATAL_ERROR
        "mem_mgmt example requires CONFIG_DEBUG_TOOLS_MEM_MGMT=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/mem_mgmt_sample.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
