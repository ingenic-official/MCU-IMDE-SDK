if(NOT CONFIG_MIDDLEWARE_MSC)
    message(FATAL_ERROR "The MSC example requires CONFIG_MIDDLEWARE_MSC=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
