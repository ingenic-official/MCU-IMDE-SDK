if(NOT CONFIG_MIDDLEWARE_I2C)
    message(FATAL_ERROR "The I2C example requires CONFIG_MIDDLEWARE_I2C=y")
endif()
if(NOT CONFIG_BSP_PINMUX)
    message(FATAL_ERROR "The I2C example requires BSP pinmux configuration")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
