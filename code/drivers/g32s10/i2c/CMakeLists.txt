if(CONFIG_DRIVER_I2C)
    set(_g32s10_i2c_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_i2c.c")

    imde_component_register(NAME g32s10_i2c SRCS ${_g32s10_i2c_sources})
    imde_component_register_v0(NAME g32s10_i2c SRCS ${_g32s10_i2c_sources})
endif()
