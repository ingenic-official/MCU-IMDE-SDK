if(CONFIG_DRIVER_AON)
    set(_g32s10_aon_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_aon.c")

    imde_component_register(NAME g32s10_aon SRCS ${_g32s10_aon_sources})
    imde_component_register_v0(NAME g32s10_aon SRCS ${_g32s10_aon_sources})
endif()
