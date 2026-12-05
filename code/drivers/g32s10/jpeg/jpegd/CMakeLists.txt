if(CONFIG_DRIVER_JPEGD)
    imde_component_register(NAME g32s10_jpegd SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_jpegd.c")
endif()
