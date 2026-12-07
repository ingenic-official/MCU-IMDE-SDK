if(CONFIG_DEVICE_SENSOR_TC603A_DVP)
    imde_component_register(NAME dev_tc603a
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_tc603a.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera im_i2c)
endif()
