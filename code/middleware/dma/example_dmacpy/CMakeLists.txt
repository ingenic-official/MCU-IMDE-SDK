if(NOT CONFIG_MIDDLEWARE_DMACPY)
    message(FATAL_ERROR "The DMA memcpy service example requires CONFIG_MIDDLEWARE_DMACPY=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
