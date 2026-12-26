if(CONFIG_DEVICE_SENSOR_SC030IOT_MIPI)
    imde_component_register(NAME dev_sc030iot_mipi
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_sc030iot_mipi.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
