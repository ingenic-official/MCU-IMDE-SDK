if(NOT CONFIG_MIDDLEWARE_SPI)
    message(FATAL_ERROR "The SPI example requires CONFIG_MIDDLEWARE_SPI=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
