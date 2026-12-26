if(CONFIG_DEVICE_SENSOR_BF3067_DVP)
    imde_component_register(NAME dev_bf3067
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_bf3067.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
