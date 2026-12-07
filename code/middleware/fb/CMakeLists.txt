if(CONFIG_MIDDLEWARE_FB)
    imde_component_register(NAME im_fb
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/fb.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()

if(CONFIG_MIDDLEWARE_FB AND CONFIG_SOC_SERIES_G32S10 AND CONFIG_DRIVER_DPU)
    imde_component_register(NAME im_fb
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/fb_dpu_g32s10.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
