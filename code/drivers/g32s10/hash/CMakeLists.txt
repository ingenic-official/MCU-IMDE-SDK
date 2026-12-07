if(CONFIG_DRIVER_HASH)
    imde_component_register(NAME g32s10_hash SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_hash.c")
endif()
