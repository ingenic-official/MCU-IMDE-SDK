if(CONFIG_MIDDLEWARE_JPEGE)
    imde_component_register(NAME im_jpege
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_jpege.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
