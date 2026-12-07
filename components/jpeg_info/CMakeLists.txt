if(CONFIG_JPEG_INFO_PROTO)
    imde_component_register(NAME jpeg_info
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/im_jpeg_info_proto.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES common)
endif()

if(CONFIG_PIC_STORE)
    imde_component_register(NAME pic_store
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/im_pic_store.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES common dfs os_freertos soc_g32s10_systick)
endif()
