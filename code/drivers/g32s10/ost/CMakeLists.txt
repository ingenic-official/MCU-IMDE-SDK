if(CONFIG_DRIVER_OST)
    imde_component_register(NAME g32s10_ost SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_ost.c")
endif()
