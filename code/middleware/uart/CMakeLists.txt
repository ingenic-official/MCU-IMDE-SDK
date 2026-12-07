if(CONFIG_MIDDLEWARE_UART)
    if(NOT CONFIG_DRIVER_UART OR NOT CONFIG_OS_API)
        message(FATAL_ERROR "CONFIG_MIDDLEWARE_UART requires CONFIG_DRIVER_UART and CONFIG_OS_API.")
    endif()

    set(_im_uart_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_uart.c")

    imde_component_register(NAME im_uart
        SRCS ${_im_uart_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    imde_component_register_v0(NAME im_uart
        SRCS ${_im_uart_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
