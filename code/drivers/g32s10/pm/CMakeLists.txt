if(CONFIG_DRIVER_PM)
    set(_g32s10_pm_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_pm.c")

    imde_component_register(NAME g32s10_pm SRCS ${_g32s10_pm_sources})
    imde_component_register_v0(NAME g32s10_pm SRCS
        ${_g32s10_pm_sources}
        "${CMAKE_CURRENT_LIST_DIR}/retention_stub.c"
        "${CMAKE_CURRENT_LIST_DIR}/retention_stub.S")
endif()
