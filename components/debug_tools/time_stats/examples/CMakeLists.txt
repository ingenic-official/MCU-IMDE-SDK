# Timing statistics example application.
#
# Select this directory with -D SDK_APP_DIR=.../debug_tools/time_stats/examples
if(NOT CONFIG_DEBUG_TOOLS)
    message(FATAL_ERROR "time_stats example requires CONFIG_DEBUG_TOOLS=y")
endif()

if(NOT CONFIG_DEBUG_TOOLS_TIME_STATS)
    message(FATAL_ERROR
        "time_stats example requires CONFIG_DEBUG_TOOLS_TIME_STATS=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/time_stats_sample.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
