if(CONFIG_DRIVER_EFUSE)
    imde_component_register(NAME g32s10_efuse SRCS
        "${SDK_ROOT}/code/drivers/g32s10/efuse/hal_efuse.c")
endif()
