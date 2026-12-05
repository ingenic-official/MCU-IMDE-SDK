if(NOT CONFIG_MIDDLEWARE_UART)
    message(FATAL_ERROR "The UART example requires CONFIG_MIDDLEWARE_UART=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
