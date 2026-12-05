if(CONFIG_DRIVER_UART)
    set(_g32s10_uart_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_uart.c")

    imde_component_register(NAME g32s10_uart SRCS ${_g32s10_uart_sources})
    imde_component_register_v0(NAME g32s10_uart SRCS ${_g32s10_uart_sources})
endif()
