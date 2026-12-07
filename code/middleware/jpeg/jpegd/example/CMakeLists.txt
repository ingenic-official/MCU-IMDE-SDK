if(NOT CONFIG_MIDDLEWARE_JPEGD)
    message(FATAL_ERROR "The JPEGD example requires CONFIG_MIDDLEWARE_JPEGD=y")
endif()
if(NOT CONFIG_DRIVER_JPEGD)
    message(FATAL_ERROR "The JPEGD example requires CONFIG_DRIVER_JPEGD=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
