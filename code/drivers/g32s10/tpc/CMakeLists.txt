if(CONFIG_DRIVER_TPC)
    imde_component_register(NAME g32s10_tpc SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_tpc.c")
endif()
