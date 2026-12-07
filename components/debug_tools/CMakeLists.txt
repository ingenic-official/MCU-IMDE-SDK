# Debug tools: middle layer.
#
# Each module owns its sources, include directories and dependencies in its own
# CMakeLists.txt; this file only decides which modules are built.
if(CONFIG_DEBUG_TOOLS)
    include("${CMAKE_CURRENT_LIST_DIR}/mem_mgmt/CMakeLists.txt")
    include("${CMAKE_CURRENT_LIST_DIR}/time_stats/CMakeLists.txt")
endif()
