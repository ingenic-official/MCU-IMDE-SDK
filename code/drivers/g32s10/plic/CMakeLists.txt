if(CONFIG_DRIVER_PLIC)
    set(_g32s10_plic_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_irq_port.c")

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        ${_g32s10_plic_sources})

    if(CONFIG_BUILD_CORE_V1 AND CONFIG_IRQ_OWNER_SYNC)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/im_irq_owner.c")
    endif()

    if(DEFINED SDK_V0_IMAGE_TARGET AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL ""
       AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL "${SDK_FIRMWARE_TARGET}"
       AND TARGET ${SDK_V0_IMAGE_TARGET})
        target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
            ${_g32s10_plic_sources})
    endif()

    include("${CMAKE_CURRENT_LIST_DIR}/v0/CMakeLists.txt")
    include("${CMAKE_CURRENT_LIST_DIR}/v1/CMakeLists.txt")
endif()
