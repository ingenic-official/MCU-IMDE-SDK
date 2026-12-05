if(CONFIG_DEVICE_SENSOR_TC6036_DVP)
    imde_component_register(NAME dev_tc6036
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_tc6036.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera im_i2c)
endif()
