if(CONFIG_DEVICE_SENSOR_GC032A_DVP)
    imde_component_register(NAME dev_gc032a
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_gc032a.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera im_i2c)
endif()
