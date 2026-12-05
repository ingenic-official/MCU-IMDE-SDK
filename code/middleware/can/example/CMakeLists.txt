if(NOT CONFIG_MIDDLEWARE_CAN)
    message(FATAL_ERROR "The CAN example requires CONFIG_MIDDLEWARE_CAN=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
