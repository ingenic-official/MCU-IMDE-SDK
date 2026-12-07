if(NOT CONFIG_MIDDLEWARE_IPU)
    message(FATAL_ERROR "The IPU example requires CONFIG_MIDDLEWARE_IPU=y")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
