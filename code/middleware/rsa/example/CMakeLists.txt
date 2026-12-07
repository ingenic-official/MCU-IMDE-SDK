if(NOT CONFIG_MIDDLEWARE_RSA)
    message(FATAL_ERROR "The RSA example requires CONFIG_MIDDLEWARE_RSA=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
