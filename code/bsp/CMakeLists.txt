include("${CMAKE_CURRENT_LIST_DIR}/common/CMakeLists.txt")

if(CONFIG_SOC_SERIES_G32S10)
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/g32s10/CMakeLists.txt")
        include("${CMAKE_CURRENT_LIST_DIR}/g32s10/CMakeLists.txt")
    endif()
endif()
