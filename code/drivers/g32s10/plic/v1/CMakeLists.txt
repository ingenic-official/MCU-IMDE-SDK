if(CONFIG_DRIVER_PLIC AND CONFIG_DRIVER_PLIC_V1)
    target_include_directories(${SDK_FIRMWARE_TARGET} BEFORE PRIVATE
        "${SDK_ROOT}/code/include/drivers/g32s10/plic/v1")
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/hal_v1_plic.c")

    imde_component_register(NAME g32s10_plic_hal
        INCLUDE_DIRS "${SDK_ROOT}/code/include/drivers/g32s10/plic/v1")
endif()
