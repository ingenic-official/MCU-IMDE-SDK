if(CONFIG_TIME_SERVICE)
    set(_time_service_requires common im_net_lwip)
    set(_time_service_priv_includes "${CMAKE_CURRENT_LIST_DIR}/src")

    # im_time_service.c asks the Wi-Fi netif adapter whether the link is up
    # before each sync. That adapter is optional; the header is not exported
    # through its component interface, so add it privately here.
    if(CONFIG_NET_WIFI_SERVICE)
        list(APPEND _time_service_requires im_net_adapter)
        list(APPEND _time_service_priv_includes
            "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/wifi")
    endif()

    imde_component_register(NAME time_service
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/im_time_config.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/im_time_ntp.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/im_time.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/im_time_service.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
        PRIV_INCLUDE_DIRS
            ${_time_service_priv_includes}
        REQUIRES ${_time_service_requires}
        PRIV_REQUIRES tp_cjson)
endif()
