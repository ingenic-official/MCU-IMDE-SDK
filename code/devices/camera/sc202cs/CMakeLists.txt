if(CONFIG_DEVICE_SENSOR_SC202CS_MIPI)
    imde_component_register(NAME dev_sc202cs
        SRCS "${CMAKE_CURRENT_LIST_DIR}/sensor_sc202cs.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        REQUIRES im_camera)
endif()
