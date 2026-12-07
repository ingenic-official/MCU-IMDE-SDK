if(NOT CONFIG_MIDDLEWARE_SHELL)
    message(FATAL_ERROR
        "The shell middleware example requires CONFIG_MIDDLEWARE_SHELL=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
