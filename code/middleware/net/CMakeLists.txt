if(CONFIG_MIDDLEWARE_NET_ADAPTER OR CONFIG_MIDDLEWARE_NET_LWIP)
    imde_component_register(NAME im_net
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/lwip/CMakeLists.txt")
include("${CMAKE_CURRENT_LIST_DIR}/net_adapter/CMakeLists.txt")
