if(CONFIG_DEVICE_SENSOR_H130_MIPI)
    imde_component_register(NAME dev_h130_mipi
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_h130_mipi.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
