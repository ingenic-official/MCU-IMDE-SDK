if(NOT CONFIG_MIDDLEWARE_MSCALER)
    message(FATAL_ERROR "The MSCALER example requires CONFIG_MIDDLEWARE_MSCALER=y")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
