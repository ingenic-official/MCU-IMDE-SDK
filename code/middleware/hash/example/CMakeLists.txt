if(NOT CONFIG_MIDDLEWARE_HASH)
    message(FATAL_ERROR "The HASH example requires CONFIG_MIDDLEWARE_HASH=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
