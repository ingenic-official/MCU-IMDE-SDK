if(CONFIG_MIDDLEWARE_PWM)
    imde_component_register(NAME im_pwm
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_pwm.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
