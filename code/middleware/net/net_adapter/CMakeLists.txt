if(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH)
    imde_component_register(NAME im_net_adapter
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/ethernet/im_net_eth.c"
            "${CMAKE_CURRENT_LIST_DIR}/ethernet/im_net_eth_phy.c"
        REQUIRES im_net im_net_lwip)
endif()

if(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI)
    include("${CMAKE_CURRENT_LIST_DIR}/wireless/wifi/CMakeLists.txt")
endif()

if(CONFIG_MIDDLEWARE_NET_ADAPTER_BLE)
    include("${CMAKE_CURRENT_LIST_DIR}/wireless/ble/CMakeLists.txt")
endif()

if(CONFIG_MIDDLEWARE_BT)
    include("${CMAKE_CURRENT_LIST_DIR}/wireless/bt/CMakeLists.txt")
endif()
