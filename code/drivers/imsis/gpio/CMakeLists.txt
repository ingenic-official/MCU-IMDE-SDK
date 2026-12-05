if(CONFIG_DRIVER_GPIO)
    set(_imsis_gpio_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_gpio.c")

    imde_component_register(NAME imsis_gpio SRCS ${_imsis_gpio_sources})
    imde_component_register_v0(NAME imsis_gpio SRCS ${_imsis_gpio_sources})
endif()
