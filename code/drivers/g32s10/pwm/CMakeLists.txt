if(CONFIG_DRIVER_PWM)
    imde_component_register(NAME g32s10_pwm SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_pwm.c")
    imde_component_register_v0(NAME g32s10_pwm SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_pwm.c")
endif()
