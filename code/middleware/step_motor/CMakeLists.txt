if(CONFIG_MIDDLEWARE_STEP_MOTOR)
    set(_step_motor_srcs "${CMAKE_CURRENT_LIST_DIR}/src/im_step_motor.c")
    set(_step_motor_private "${CMAKE_CURRENT_LIST_DIR}/src")
    if(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
        list(APPEND _step_motor_srcs
            "${CMAKE_CURRENT_LIST_DIR}/src/backends/gpio/im_step_motor_gpio.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/backends/gpio/im_step_motor_gpio_port.c")
        list(APPEND _step_motor_private "${CMAKE_CURRENT_LIST_DIR}/src/backends/gpio")
    else()
        list(APPEND _step_motor_srcs
            "${CMAKE_CURRENT_LIST_DIR}/src/backends/pwm/im_step_motor_pwm.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/backends/pwm/im_step_motor_pwm_port.c")
        list(APPEND _step_motor_private "${CMAKE_CURRENT_LIST_DIR}/src/backends/pwm")
    endif()
    imde_component_register(NAME im_step_motor
        SRCS ${_step_motor_srcs}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        PRIV_INCLUDE_DIRS ${_step_motor_private})
endif()
