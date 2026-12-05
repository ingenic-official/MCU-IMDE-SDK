if(NOT CONFIG_MIDDLEWARE_STEP_MOTOR)
    message(FATAL_ERROR "The step motor example requires CONFIG_MIDDLEWARE_STEP_MOTOR=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
