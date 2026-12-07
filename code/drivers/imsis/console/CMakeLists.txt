if(CONFIG_DRIVER_CONSOLE)
    set(_imsis_console_sources
        "${CMAKE_CURRENT_LIST_DIR}/driver_console.c")

    if(CONFIG_MIDDLEWARE_UART)
        set(_imsis_console_requires im_uart)
    else()
        set(_imsis_console_requires)
    endif()

    imde_component_register(NAME imsis_console
        SRCS ${_imsis_console_sources}
        REQUIRES ${_imsis_console_requires})
    imde_component_register_v0(NAME imsis_console
        SRCS ${_imsis_console_sources}
        REQUIRES ${_imsis_console_requires})
endif()
