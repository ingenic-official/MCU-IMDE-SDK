if(CONFIG_MIDDLEWARE_IPU)
    set(_g32s10_im_ipu_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_ipu.c")

    imde_component_register(NAME im_ipu
        SRCS ${_g32s10_im_ipu_sources}
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
