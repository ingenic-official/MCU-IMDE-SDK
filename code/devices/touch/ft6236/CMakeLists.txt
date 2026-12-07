if(CONFIG_DEVICE_TOUCH_FT6236)
    imde_component_register(NAME dev_ft6236
        SRCS "${CMAKE_CURRENT_LIST_DIR}/touch_ft6236.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_i2c im_input)
endif()
