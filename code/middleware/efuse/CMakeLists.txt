if(CONFIG_MIDDLEWARE_EFUSE)
    imde_component_register(NAME im_efuse
        SRCS "${CMAKE_CURRENT_LIST_DIR}/im_efuse.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
