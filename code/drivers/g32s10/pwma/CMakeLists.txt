if(CONFIG_DRIVER_PWMA)
    imde_component_register(NAME g32s10_pwma SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_pwma.c"
        REQUIRES g32s10_cpm)
endif()
