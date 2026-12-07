if(NOT CONFIG_MIDDLEWARE_PWM)
    message(FATAL_ERROR "The PWM example requires CONFIG_MIDDLEWARE_PWM=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
