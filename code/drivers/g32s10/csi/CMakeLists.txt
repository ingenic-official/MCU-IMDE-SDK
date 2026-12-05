if(CONFIG_DRIVER_CSI)
    imde_component_register(NAME g32s10_csi SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_csi.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_dphy_rx.c")
endif()
