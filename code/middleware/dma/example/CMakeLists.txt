if(NOT CONFIG_MIDDLEWARE_DMA)
    message(FATAL_ERROR "The DMA middleware example requires CONFIG_MIDDLEWARE_DMA=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
