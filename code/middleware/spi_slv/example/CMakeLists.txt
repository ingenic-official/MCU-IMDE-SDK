if(NOT CONFIG_MIDDLEWARE_SPI)
    message(FATAL_ERROR "The SPI_SLV example requires CONFIG_MIDDLEWARE_SPI=y")
endif()

if(NOT CONFIG_MIDDLEWARE_SPI_SLV)
    message(FATAL_ERROR "The SPI_SLV example requires CONFIG_MIDDLEWARE_SPI_SLV=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
