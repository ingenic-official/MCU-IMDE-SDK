if(CONFIG_THIRD_PARTY_MEDIATEK_APEDEC)
    imde_component_register(NAME tp_mediatek_apedec
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/ape_decoder_swip.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/inc"
        PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/port"
        PRIV_REQUIRES common)
endif()
