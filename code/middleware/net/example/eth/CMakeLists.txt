if(NOT CONFIG_MIDDLEWARE_NET_ADAPTER_ETH)
    message(FATAL_ERROR
        "The Ethernet example requires CONFIG_MIDDLEWARE_NET_ADAPTER_ETH=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
