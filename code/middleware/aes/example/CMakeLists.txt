if(NOT CONFIG_MIDDLEWARE_AES)
    message(FATAL_ERROR "The AES example requires CONFIG_MIDDLEWARE_AES=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
