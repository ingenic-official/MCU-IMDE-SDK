if(CONFIG_DRIVER_PLIC AND CONFIG_DRIVER_PLIC_V0)
    set(_g32s10_plic_v0_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_v0_plic.c")

    if(CONFIG_BUILD_CORE_V0 AND NOT CONFIG_BUILD_CORE_V1 AND TARGET ${SDK_FIRMWARE_TARGET})
        target_include_directories(${SDK_FIRMWARE_TARGET} BEFORE PRIVATE
            "${SDK_ROOT}/code/include/drivers/g32s10/plic/v0")
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            ${_g32s10_plic_v0_sources})
    endif()

    if(DEFINED SDK_V0_IMAGE_TARGET AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL ""
       AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL "${SDK_FIRMWARE_TARGET}"
       AND TARGET ${SDK_V0_IMAGE_TARGET})
        target_include_directories(${SDK_V0_IMAGE_TARGET} BEFORE PRIVATE
            "${SDK_ROOT}/code/include/drivers/g32s10/plic/v0")
        target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
            ${_g32s10_plic_v0_sources})
    endif()

    imde_component_register_v0(NAME g32s10_plic_hal
        INCLUDE_DIRS "${SDK_ROOT}/code/include/drivers/g32s10/plic/v0")
endif()
