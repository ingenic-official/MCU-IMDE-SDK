set(_g32s10_interrupt_common_sources
    "${CMAKE_CURRENT_LIST_DIR}/vectors.S"
    "${CMAKE_CURRENT_LIST_DIR}/irq_acc.c")
set(_g32s10_interrupt_freertos_sources
    "${CMAKE_CURRENT_LIST_DIR}/exception/os/exception_entry_freertos.S"
    "${CMAKE_CURRENT_LIST_DIR}/exception/os/exception_freertos.c")
set(_g32s10_interrupt_baremetal_sources
    "${CMAKE_CURRENT_LIST_DIR}/exception/baremetal/exception_entry_baremetal.S"
    "${CMAKE_CURRENT_LIST_DIR}/exception/baremetal/exception_baremetal.c")
set(_g32s10_interrupt_acc_sources
    "${CMAKE_CURRENT_LIST_DIR}/exception/acc_irq_handlers.S")
set(_g32s10_interrupt_freertos_acc_sources
    "${CMAKE_CURRENT_LIST_DIR}/exception/os/exception_entry_freertos_acc.S")

function(g32s10_interrupt_add_common target use_freertos)
    target_sources(${target} PRIVATE
        ${_g32s10_interrupt_common_sources})

    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/portcontext")

    if(use_freertos)
        target_sources(${target} PRIVATE
            ${_g32s10_interrupt_freertos_sources})
        target_include_directories(${target} PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/portcontext/os")
    else()
        target_sources(${target} PRIVATE
            ${_g32s10_interrupt_baremetal_sources})
    endif()
endfunction()

set(_g32s10_firmware_uses_freertos OFF)
if(CONFIG_OS_BACKEND_FREERTOS)
    set(_g32s10_firmware_uses_freertos ON)
endif()
g32s10_interrupt_add_common(${SDK_FIRMWARE_TARGET} ${_g32s10_firmware_uses_freertos})

if(CONFIG_BUILD_CORE_V0 AND "${SDK_TARGET_CORE_NAME}" STREQUAL "v0" AND CONFIG_IRQ_ACC_MODE)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        ${_g32s10_interrupt_acc_sources})

    if(CONFIG_OS_BACKEND_FREERTOS)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            ${_g32s10_interrupt_freertos_acc_sources})
    endif()
endif()

if(DEFINED SDK_V0_IMAGE_TARGET
   AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL ""
   AND NOT "${SDK_V0_IMAGE_TARGET}" STREQUAL "${SDK_FIRMWARE_TARGET}"
   AND TARGET ${SDK_V0_IMAGE_TARGET})
    set(_g32s10_v0_uses_freertos OFF)
    if(CONFIG_OS_BACKEND_FREERTOS)
        set(_g32s10_v0_uses_freertos ON)
    endif()
    g32s10_interrupt_add_common(${SDK_V0_IMAGE_TARGET} ${_g32s10_v0_uses_freertos})

    target_include_directories(${SDK_V0_IMAGE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

    if(CONFIG_IRQ_ACC_MODE)
        target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
            ${_g32s10_interrupt_acc_sources})

        if(CONFIG_OS_BACKEND_FREERTOS)
            target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
                ${_g32s10_interrupt_freertos_acc_sources})
        endif()
    endif()
endif()

# Port-context headers are shared between the interrupt glue, the OS port,
# and middleware (pm). Expose them as a header-only component so those
# component libraries can declare the dependency instead of inheriting the
# image-level include directories.
imde_component_register(NAME g32s10_portcontext
    INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/portcontext"
        "${CMAKE_CURRENT_LIST_DIR}/portcontext/os")
imde_component_register_v0(NAME g32s10_portcontext
    INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/portcontext"
        "${CMAKE_CURRENT_LIST_DIR}/portcontext/os")
