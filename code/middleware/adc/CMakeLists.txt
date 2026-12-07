if(CONFIG_MIDDLEWARE_ADC)
    imde_component_register(NAME im_adc
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_adc.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
