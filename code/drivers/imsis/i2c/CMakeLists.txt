if(CONFIG_DRIVER_GPIO_I2C)
    imde_component_register(NAME imsis_gpio_i2c SRCS
        "${CMAKE_CURRENT_LIST_DIR}/gpio_i2c/im_gpio_i2c.c")
endif()
