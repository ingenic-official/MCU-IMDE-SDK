if(CONFIG_DEVICE_SENSOR_GC0328_DVP)
    imde_component_register(NAME dev_gc0328
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_gc0328.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera im_i2c)
endif()
