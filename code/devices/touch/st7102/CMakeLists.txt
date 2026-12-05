if(CONFIG_DEVICE_TOUCH_ST7102)
    imde_component_register(NAME dev_st7102_touch
        SRCS "${CMAKE_CURRENT_LIST_DIR}/touch_st7102.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_i2c im_input
        PRIV_REQUIRES imsis_gpio imsis_irq)
endif()
