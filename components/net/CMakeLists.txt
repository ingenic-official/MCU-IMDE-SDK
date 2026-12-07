if(CONFIG_NET_WIFI_SERVICE)
    imde_component_register(NAME net_wifi_service
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/wifi/src/im_net_wifi_config.c"
            "${CMAKE_CURRENT_LIST_DIR}/wifi/src/im_net_wifi_service.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/wifi/include"
        PRIV_INCLUDE_DIRS
            # im_net_wifi.h is not exported through im_net_adapter's component
            # interface, but this component is built as its own static library.
            "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/wifi"
        REQUIRES common im_net im_net_adapter
        PRIV_REQUIRES tp_cjson)
endif()

if(CONFIG_NET_BLE_SERVICE)
    set(_net_ble_sources
        "${CMAKE_CURRENT_LIST_DIR}/ble/src/im_net_ble_config.c"
        "${CMAKE_CURRENT_LIST_DIR}/ble/src/im_net_ble_proto.c"
        "${CMAKE_CURRENT_LIST_DIR}/ble/src/im_net_ble_service.c")
    set(_net_ble_requires common)

    if(CONFIG_NET_BLE_WIFI_PROV)
        list(APPEND _net_ble_sources
            "${CMAKE_CURRENT_LIST_DIR}/ble/src/im_net_ble_wifi_prov.c")
        list(APPEND _net_ble_requires net_wifi_service)
    endif()

    imde_component_register(NAME net_ble_service
        SRCS ${_net_ble_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/ble/include"
        PRIV_INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/ble/src"
            # im_ble.h is not exported through im_net_adapter's component
            # interface, but this component is built as its own static library.
            "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/ble"
        REQUIRES ${_net_ble_requires}
        PRIV_REQUIRES tp_cjson)
endif()
