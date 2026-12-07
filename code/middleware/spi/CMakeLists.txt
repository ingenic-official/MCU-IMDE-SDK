if(CONFIG_MIDDLEWARE_SPI)
    set(_im_spi_requires "")
    set(_im_spi_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_spi_bus.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_spi_dev.c")

    if(CONFIG_DRIVER_SPI)
        list(APPEND _im_spi_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_spi.c")
        list(APPEND _im_spi_requires im_dma)
    endif()

    if(CONFIG_DRIVER_GPIO_SPI)
        list(APPEND _im_spi_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_gpio_spi_bus.c")
    endif()

    imde_component_register(NAME im_spi
        SRCS ${_im_spi_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES ${_im_spi_requires})
endif()
