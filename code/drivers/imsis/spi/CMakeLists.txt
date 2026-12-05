if(CONFIG_DRIVER_GPIO_SPI)
    imde_component_register(NAME imsis_gpio_spi SRCS
        "${CMAKE_CURRENT_LIST_DIR}/gpio_spi/im_gpio_spi.c")
endif()
