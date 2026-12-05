if(CONFIG_DRIVER_I2D)
    imde_component_register(NAME g32s10_i2d SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_i2d.c")
endif()
