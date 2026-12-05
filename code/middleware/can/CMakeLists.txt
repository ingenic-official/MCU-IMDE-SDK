if(CONFIG_MIDDLEWARE_CAN)
    imde_component_register(NAME im_can
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/im_can_dma.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_can.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_can_protocol.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_dma)
endif()
