set(_board_sources)
set(_board_requires)
if(CONFIG_BSP_PINMUX)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_pinmux.c"
        "${CMAKE_CURRENT_LIST_DIR}/board_led.c"
        "${CMAKE_CURRENT_LIST_DIR}/board_power.c"
        "${CMAKE_CURRENT_LIST_DIR}/board_adc.c")
endif()

# Describe the ZB25VQ128 SPI NOR attached to the SFC bus to the device layer.
if(CONFIG_MIDDLEWARE_SFC)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_sfc.c")
    list(APPEND _board_requires im_sfc_device)
endif()

# Single 8-bit GC032A DVP sensor on CIM1, controlled over I2C1.
if(CONFIG_DEVICE_SENSOR_GC032A_DVP AND CONFIG_MIDDLEWARE_CAMERA)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_camera.c")
    list(APPEND _board_requires im_i2c im_camera)
    # The board picks the fitted sensor's ops, so it needs that driver's header.
    list(APPEND _board_requires dev_gc032a)
endif()

# ULN2802 step-motor routing on PWM0-PWM3.
if(CONFIG_MIDDLEWARE_STEP_MOTOR)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_motor.c")
    list(APPEND _board_requires im_step_motor)
endif()

imde_component_register(NAME bsp_g32s10_g32s103_gimbal
    SRCS ${_board_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
    REQUIRES bsp_common ${_board_requires})
