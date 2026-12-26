if(CONFIG_DRIVER_ADC)
    imde_component_register(NAME g32s10_adc SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_adc.c")
endif()
