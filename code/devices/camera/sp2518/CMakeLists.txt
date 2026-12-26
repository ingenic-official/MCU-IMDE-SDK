if(CONFIG_DEVICE_SENSOR_SP2518_DVP)
    imde_component_register(NAME dev_sp2518
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_sp2518.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
