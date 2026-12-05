if(CONFIG_DRIVER_GPIO)
    set(_g32s10_gpio_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_gpio.c")

    imde_component_register(NAME g32s10_gpio SRCS ${_g32s10_gpio_sources})
    imde_component_register_v0(NAME g32s10_gpio SRCS ${_g32s10_gpio_sources})
endif()
