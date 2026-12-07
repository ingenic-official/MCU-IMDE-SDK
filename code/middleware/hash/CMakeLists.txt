if(CONFIG_MIDDLEWARE_HASH)
    imde_component_register(NAME im_hash
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_hash.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
