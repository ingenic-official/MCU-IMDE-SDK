if(CONFIG_DRIVER_MSC)
    imde_component_register(NAME g32s10_msc SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_msc.c")
endif()
