if(CONFIG_MIDDLEWARE_NET_LWIP)
    set(_im_net_lwip_sources
        "${CMAKE_CURRENT_LIST_DIR}/arch/sys_arch.c"
        "${SDK_ROOT}/code/middleware/net/common/im_net_common.c"
        "${CMAKE_CURRENT_LIST_DIR}/metric/im_netif_metric.c")
    set(_im_net_lwip_requires im_net tp_lwip)

    if(CONFIG_MIDDLEWARE_NET_LWIP_TELNET)
        list(APPEND _im_net_lwip_sources
            "${CMAKE_CURRENT_LIST_DIR}/telnet/im_telnet.c")
    endif()

    if(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT OR CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
        list(APPEND _im_net_lwip_sources
            "${CMAKE_CURRENT_LIST_DIR}/tftp/im_tftp.c")
        list(APPEND _im_net_lwip_requires dfs)
    endif()

    imde_component_register(NAME im_net_lwip
        SRCS ${_im_net_lwip_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
            "${CMAKE_CURRENT_LIST_DIR}"
            "${SDK_ROOT}/code/third_party/freertos/include"
            "${SDK_ROOT}/code/os/freertos/port"
        REQUIRES ${_im_net_lwip_requires})
endif()
