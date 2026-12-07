if(CONFIG_MIDDLEWARE_I2D)
    imde_component_register(NAME im_i2d
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_i2d.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
