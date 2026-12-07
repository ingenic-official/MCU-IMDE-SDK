if(NOT CONFIG_MIDDLEWARE_JPEGE)
    message(FATAL_ERROR "The JPEGE example requires CONFIG_MIDDLEWARE_JPEGE=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
