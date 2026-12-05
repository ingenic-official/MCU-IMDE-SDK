if(CONFIG_BUILD_CORE_V0)
    include("${CMAKE_CURRENT_LIST_DIR}/systick_v0/CMakeLists.txt")
endif()

if(CONFIG_BUILD_CORE_V1)
    include("${CMAKE_CURRENT_LIST_DIR}/systick_v1/CMakeLists.txt")
endif()
