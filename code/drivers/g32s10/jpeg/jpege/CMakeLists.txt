if(CONFIG_DRIVER_JPEGE)
    imde_component_register(NAME g32s10_jpege SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_jpege.c")
endif()
