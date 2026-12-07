if(CONFIG_MIDDLEWARE_TNPU)
    imde_component_register(NAME im_tnpu
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/tnpu_task.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/tnpu_loader.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/src"
        PRIV_REQUIRES g32s10_tnpu
        DEFINITIONS CONFIG_SOC_SERIES_G32S10=1)
endif()
