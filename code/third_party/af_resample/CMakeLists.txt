if(CONFIG_THIRD_PARTY_AF_RESAMPLE)
    imde_component_register(NAME tp_af_resample
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/af_resample.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}")
endif()
