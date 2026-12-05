if(NOT CONFIG_MIDDLEWARE_SFC)
    message(FATAL_ERROR "The SFC example requires CONFIG_MIDDLEWARE_SFC=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
