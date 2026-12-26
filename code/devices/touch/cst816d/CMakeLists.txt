if(CONFIG_DEVICE_TOUCH_CST816D)
    imde_component_register(NAME dev_cst816d
        SRCS "${CMAKE_CURRENT_LIST_DIR}/touch_cst816d.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_i2c im_input
        PRIV_REQUIRES imsis_gpio imsis_irq)
endif()
