if(CONFIG_DRIVER_WDT)
    imde_component_register(NAME g32s10_wdt SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_wdt.c")
endif()
