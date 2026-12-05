if(CONFIG_DRIVER_DSI)
    imde_component_register(NAME g32s10_dsi SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_dsi.c"
        PRIV_INCLUDE_DIRS
        "${SDK_ROOT}/code/middleware/fb/include")
endif()
