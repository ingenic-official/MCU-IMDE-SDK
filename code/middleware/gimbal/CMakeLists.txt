if(CONFIG_MIDDLEWARE_GIMBAL)
    set(_gimbal_sensor_sources)
    set(_gimbal_sensor_includes)
    set(_gimbal_requires)
    if(CONFIG_MIDDLEWARE_SPI)
        list(APPEND _gimbal_sensor_sources "${CMAKE_CURRENT_LIST_DIR}/sensor/imu/icm42607c.c")
        list(APPEND _gimbal_sensor_includes "${CMAKE_CURRENT_LIST_DIR}/sensor/imu")
        list(APPEND _gimbal_requires im_spi)
    endif()

    imde_component_register(NAME im_gimbal
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/control/mc_foc.c"
            "${CMAKE_CURRENT_LIST_DIR}/control/yaw_position.c"
            "${CMAKE_CURRENT_LIST_DIR}/sensor/linear_hall/hall_angle.c"
            "${CMAKE_CURRENT_LIST_DIR}/driver/src/drv_gimbal_adc.c"
            "${CMAKE_CURRENT_LIST_DIR}/driver/src/drv_gimbal_pwm.c"
            ${_gimbal_sensor_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/control"
            "${CMAKE_CURRENT_LIST_DIR}/sensor/linear_hall"
            "${CMAKE_CURRENT_LIST_DIR}/lib/include"
            "${CMAKE_CURRENT_LIST_DIR}/driver/include"
            ${_gimbal_sensor_includes}
        REQUIRES ${_gimbal_requires}
        LIBS "${CMAKE_CURRENT_LIST_DIR}/lib/libimc.a")

    include("${CMAKE_CURRENT_LIST_DIR}/lib/CMakeLists.txt")
endif()
