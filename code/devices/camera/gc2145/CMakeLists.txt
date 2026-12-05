if(CONFIG_DEVICE_SENSOR_GC2145_DVP)
    imde_component_register(NAME dev_gc2145
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_gc2145.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
