if(NOT CONFIG_MIDDLEWARE_TNPU)
    message(FATAL_ERROR
        "The TNPU example requires CONFIG_MIDDLEWARE_TNPU=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
