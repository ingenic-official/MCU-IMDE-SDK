if(CONFIG_DRIVER_CPM)
    if(CONFIG_CPM_ENABLE_STUB)
        set(_g32s10_cpm_sources
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_stub.c")
    else()
        set(_g32s10_cpm_sources
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_i2s_cgu.c"
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_cgu.c"
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_clk.c"
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_core.c"
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_gate.c"
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_pll.c"
            "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_summary.c")
    endif()

    list(APPEND _g32s10_cpm_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_pm.c")

    imde_component_register(NAME g32s10_cpm SRCS ${_g32s10_cpm_sources})
    imde_component_register_v0(NAME g32s10_cpm SRCS ${_g32s10_cpm_sources})
endif()
