if(CONFIG_MIDDLEWARE_MSCALER)
    imde_component_register(NAME im_mscaler
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_mscaler.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
