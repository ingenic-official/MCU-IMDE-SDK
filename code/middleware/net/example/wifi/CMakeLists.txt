if(NOT CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI)
    message(FATAL_ERROR
        "The WiFi example requires CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
