if(CONFIG_DRIVER_BUS_MONITOR)
    imde_component_register(NAME g32s10_bus_monitor SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_bus_monitor.c")
endif()
