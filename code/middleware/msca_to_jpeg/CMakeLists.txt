if(CONFIG_MIDDLEWARE_MSCA_TO_JPEG)
    imde_component_register(NAME im_msca_to_jpeg
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_msca_to_jpeg.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_jpege im_mscaler)
endif()
