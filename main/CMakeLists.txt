if(CONFIG_BUILD_CORE_V1)
    include("${CMAKE_CURRENT_LIST_DIR}/core_v1/CMakeLists.txt")
endif()

if(CONFIG_BUILD_CORE_V0)
    include("${CMAKE_CURRENT_LIST_DIR}/core_v0/CMakeLists.txt")
endif()

if(NOT CONFIG_BUILD_CORE_V1 AND NOT CONFIG_BUILD_CORE_V0)
    message(FATAL_ERROR "Select one main core entry.")
endif()
