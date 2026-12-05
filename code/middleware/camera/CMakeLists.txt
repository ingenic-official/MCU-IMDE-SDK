if(CONFIG_MIDDLEWARE_CAMERA)
    imde_component_register(NAME im_camera
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/im_camera_vic.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_camera_sensor.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_camera_frame.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_camera_config.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_camera_ae.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_i2c)
endif()
