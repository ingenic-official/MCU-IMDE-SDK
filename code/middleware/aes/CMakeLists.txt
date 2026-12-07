if(CONFIG_MIDDLEWARE_AES)
    set(_aes_requires)
    if(CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA)
        list(APPEND _aes_requires im_dma)
    endif()

    imde_component_register(NAME im_aes
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_aes.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES ${_aes_requires})
endif()
