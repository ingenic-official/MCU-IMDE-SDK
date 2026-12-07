if(CONFIG_MIDDLEWARE_I2C)
    set(_g32s10_im_i2c_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_i2c_dev.c")

    if(CONFIG_DRIVER_GPIO_I2C)
        list(APPEND _g32s10_im_i2c_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_gpio_i2c_bus.c")
    endif()

    if(CONFIG_DRIVER_I2C)
        list(APPEND _g32s10_im_i2c_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_i2c.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/im_hal_i2c_bus.c")
    endif()

    imde_component_register(NAME im_i2c
        SRCS ${_g32s10_im_i2c_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    imde_component_register_v0(NAME im_i2c
        SRCS ${_g32s10_im_i2c_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
