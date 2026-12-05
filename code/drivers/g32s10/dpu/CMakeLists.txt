if(CONFIG_DRIVER_DPU)
    imde_component_register(NAME g32s10_dpu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_dpu.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_dpu_clock.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_dpu_pinmux.c"
        PRIV_INCLUDE_DIRS
        "${SDK_ROOT}/code/middleware/fb/include")
endif()
