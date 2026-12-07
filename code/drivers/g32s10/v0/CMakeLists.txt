set(G32S10_V0_DRIVER_DIR "${SDK_ROOT}/code/drivers/g32s10/v0")
set(G32S10_V0_IPC_REGS_HAL_SOURCE "${G32S10_V0_DRIVER_DIR}/hal_ipc_regs.c")
set(G32S10_V0_CORE_HAL_SOURCE "${G32S10_V0_DRIVER_DIR}/hal_v0_core.c")
set(G32S10_V0_PMA_HAL_SOURCE "${G32S10_V0_DRIVER_DIR}/hal_v0_pma.c")
set(G32S10_V0_IPC_MSG_HAL_SOURCE "${G32S10_V0_DRIVER_DIR}/hal_ipc_msg.c")
set(G32S10_V0_DRIVER_HAL_SOURCES
    "${G32S10_V0_IPC_REGS_HAL_SOURCE}"
    "${G32S10_V0_CORE_HAL_SOURCE}"
    "${G32S10_V0_IPC_MSG_HAL_SOURCE}")
set(G32S10_V0_DRIVER_PRIVATE_INCLUDE_DIRS
    "${SDK_ROOT}/code/include/drivers/g32s10/v0")

# Private V0 driver headers (hal_ipc_*, hal_v0_*, v0_regs.h, ...) are consumed
# by soc glue (ipc, systick) that now lives in component libraries. Expose the
# directory as a header-only component per image context.
imde_component_register(NAME g32s10_v0_driver_priv
    INCLUDE_DIRS ${G32S10_V0_DRIVER_PRIVATE_INCLUDE_DIRS})
imde_component_register_v0(NAME g32s10_v0_driver_priv
    INCLUDE_DIRS ${G32S10_V0_DRIVER_PRIVATE_INCLUDE_DIRS})

function(g32s10_v0_driver_add_private_includes target_name)
    if(TARGET ${target_name})
        target_include_directories(${target_name} PRIVATE
            ${G32S10_V0_DRIVER_PRIVATE_INCLUDE_DIRS})
    endif()
endfunction()

if(CONFIG_BUILD_CORE_V0 AND
   NOT DEFINED CONFIG_G32S10_V0_FRAMEWORK)
    set(CONFIG_G32S10_V0_FRAMEWORK ON)
endif()

if(CONFIG_G32S10_V0_FRAMEWORK AND NOT DEFINED CONFIG_G32S10_V0_IPC)
    set(CONFIG_G32S10_V0_IPC ON)
endif()

if(CONFIG_G32S10_V0_FRAMEWORK AND NOT DEFINED CONFIG_G32S10_V0_TIMER)
    set(CONFIG_G32S10_V0_TIMER ON)
endif()

if(TARGET ${SDK_V0_IMAGE_TARGET})
    target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
        ${G32S10_V0_DRIVER_HAL_SOURCES})
endif()

if(CONFIG_G32S10_V0_IPC)
    if(TARGET ${SDK_V0_IMAGE_TARGET})
        g32s10_v0_driver_add_private_includes(${SDK_V0_IMAGE_TARGET})
    endif()

    if(CONFIG_G32S10_V1_BOOT_V0 AND TARGET ${SDK_FIRMWARE_TARGET})
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            ${G32S10_V0_DRIVER_HAL_SOURCES})
    endif()
endif()

if(CONFIG_G32S10_V1_BOOT_V0 AND TARGET ${SDK_FIRMWARE_TARGET})
    if(CONFIG_G32S10_V0_IPC OR CONFIG_G32S10_V1_BOOT_V0)
        g32s10_v0_driver_add_private_includes(${SDK_FIRMWARE_TARGET})
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${G32S10_V0_PMA_HAL_SOURCE}")
    endif()
endif()

if(CONFIG_G32S10_V1_BOOT_V0 AND TARGET ${SDK_FIRMWARE_TARGET})
    set(G32S10_V0_IMAGE_ASM
        "${CMAKE_CURRENT_BINARY_DIR}/generated/v0_boot/g32s10_v0_image.S")
    set(G32S10_V0_IMAGE_PRELINK_STUB_ASM
        "${G32S10_V0_DRIVER_DIR}/g32s10_v0_image_prelink_stub.S")
    set_property(GLOBAL APPEND PROPERTY
        SDK_PRELINK_EXCLUDE_SOURCES "${G32S10_V0_IMAGE_ASM}")
    set_property(GLOBAL APPEND PROPERTY
        SDK_PRELINK_EXTRA_SOURCES "${G32S10_V0_IMAGE_PRELINK_STUB_ASM}")

    configure_file(
        "${G32S10_V0_DRIVER_DIR}/g32s10_v0_image.S.in"
        "${G32S10_V0_IMAGE_ASM}"
        @ONLY)

    set_source_files_properties("${G32S10_V0_IMAGE_ASM}"
        PROPERTIES
            OBJECT_DEPENDS "${G32S10_V0_BIN}")

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${G32S10_V0_DRIVER_DIR}/hal_v0_boot.c"
        "${G32S10_V0_IMAGE_ASM}")
endif()

if(CONFIG_DRIVER_PLIC AND CONFIG_DRIVER_PLIC_V0 AND TARGET ${SDK_V0_IMAGE_TARGET})
    target_include_directories(${SDK_V0_IMAGE_TARGET} BEFORE PRIVATE
        "${SDK_ROOT}/code/include/drivers/g32s10/plic/v0"
        "${SDK_ROOT}/code/include/drivers/g32s10/plic/v1")
    target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
        "${SDK_ROOT}/code/drivers/g32s10/plic/im_irq_port.c"
        "${SDK_ROOT}/code/drivers/g32s10/plic/v0/hal_v0_plic.c")
endif()
