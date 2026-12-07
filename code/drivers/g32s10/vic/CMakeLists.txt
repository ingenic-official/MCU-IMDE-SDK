if(CONFIG_DRIVER_VIC)
    imde_component_register(NAME g32s10_vic SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_ae.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_clock.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_dmsc.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_ipc.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_resp.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_top.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_isp_wdma.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_vic.c")
endif()
