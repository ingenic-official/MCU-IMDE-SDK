if(CONFIG_DEVICE_SENSOR_SC035_DVP)
    imde_component_register(NAME dev_sc035_dvp
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_sc035_dvp.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
