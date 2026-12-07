if(CONFIG_DRIVER_NEMC)
    imde_component_register(NAME g32s10_nemc SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_nemc.c")
endif()
