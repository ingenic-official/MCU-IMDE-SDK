if(CONFIG_DEVICE_SENSOR_SC200AI_MIPI)
    imde_component_register(NAME dev_sc200ai
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_sc200ai.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
