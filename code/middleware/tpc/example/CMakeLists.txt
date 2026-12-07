if(NOT CONFIG_MIDDLEWARE_TPC)
    message(FATAL_ERROR "The TPC example requires CONFIG_MIDDLEWARE_TPC=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
