if(CONFIG_DRIVER_AIC)
    imde_component_register(NAME g32s10_aic SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_aic.c"
        REQUIRES g32s10_cpm)
endif()
