if(CONFIG_DRIVER_SPI)
    imde_component_register(NAME g32s10_spi SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_spi.c")
endif()
