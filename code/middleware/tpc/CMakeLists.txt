if(CONFIG_MIDDLEWARE_TPC)
    imde_component_register(NAME im_tpc
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_tpc.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
