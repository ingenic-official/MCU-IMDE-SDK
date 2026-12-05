if(NOT CONFIG_MIDDLEWARE_WDT)
    message(FATAL_ERROR "The WDT middleware example requires CONFIG_MIDDLEWARE_WDT=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
