if(CONFIG_DEVICE_SENSOR_GC0308_DVP)
    imde_component_register(NAME dev_gc0308
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_gc0308.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
