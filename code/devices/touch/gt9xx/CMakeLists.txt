if(CONFIG_DEVICE_TOUCH_GT9XX)
    imde_component_register(NAME dev_gt9xx
        SRCS "${CMAKE_CURRENT_LIST_DIR}/touch_gt9xx.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_i2c im_input)
endif()
