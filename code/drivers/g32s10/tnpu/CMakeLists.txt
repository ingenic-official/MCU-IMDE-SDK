if(CONFIG_DRIVER_TNPU)
    imde_component_register(NAME g32s10_tnpu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_tnpu_ctl.c"
        INCLUDE_DIRS "${SDK_ROOT}/code/include/drivers/g32s10/tnpu"
        PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        DEFINITIONS CONFIG_SOC_SERIES_G32S10=1)
endif()
