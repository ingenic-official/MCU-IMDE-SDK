if(CONFIG_MIDDLEWARE_RSA)
    imde_component_register(NAME im_rsa
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_rsa.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
