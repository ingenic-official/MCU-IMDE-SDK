if(CONFIG_DRIVER_SPI_SLV)
    imde_component_register(NAME g32s10_spi_slv SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_spi_slv.c")
endif()
