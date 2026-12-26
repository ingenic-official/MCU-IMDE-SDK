if(CONFIG_THIRD_PARTY_MBEDTLS)
    # Match the old freertos/third_party/mbedtls/Makefile source list.
    # md_wrap.c was commented out in that Makefile.
    file(GLOB _tp_mbedtls_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/library/*.c")
    list(REMOVE_ITEM _tp_mbedtls_sources
        "${CMAKE_CURRENT_LIST_DIR}/library/md_wrap.c")

    # net_sockets.c is the only file that includes lwIP headers
    # (<lwip/netdb.h>), so drop it, and the dependency, when lwIP is off.
    set(_tp_mbedtls_requires "")
    if(CONFIG_THIRD_PARTY_LWIP)
        list(APPEND _tp_mbedtls_requires tp_lwip)
    else()
        list(REMOVE_ITEM _tp_mbedtls_sources
            "${CMAKE_CURRENT_LIST_DIR}/library/net_sockets.c")
    endif()

    imde_component_register(NAME tp_mbedtls
        SRCS ${_tp_mbedtls_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES ${_tp_mbedtls_requires}
        DEFINITIONS JZ_FREERTOS)
endif()
