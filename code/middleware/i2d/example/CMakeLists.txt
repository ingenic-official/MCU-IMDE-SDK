if(NOT CONFIG_MIDDLEWARE_I2D)
    message(FATAL_ERROR "The I2D example requires CONFIG_MIDDLEWARE_I2D=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
