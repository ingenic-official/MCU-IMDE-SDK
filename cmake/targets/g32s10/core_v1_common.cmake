# Shared V1 image configuration for core_v1.cmake and core_v1_v0.cmake.
#
# Callers must define SDK_TARGET_BUILD_V0_IMAGE and
# SDK_TARGET_INCLUDE_V0_DRIVER before including this file.

if(NOT DEFINED SDK_TARGET_BUILD_V0_IMAGE OR
   NOT DEFINED SDK_TARGET_INCLUDE_V0_DRIVER)
    message(FATAL_ERROR
        "core_v1_common.cmake requires SDK_TARGET_BUILD_V0_IMAGE and "
        "SDK_TARGET_INCLUDE_V0_DRIVER.")
endif()

set(SDK_TARGET_SOC_NAME "g32s10")
set(SDK_TARGET_CORE_NAME "v1")
set(SDK_TARGET_OUTPUT_PREFIX "${SDK_TARGET_SOC_NAME}_${SDK_TARGET_CORE_NAME}")

set(SDK_TARGET_MARCH "rv32imac")
set(SDK_TARGET_MABI "ilp32")
set(SDK_TARGET_AIE_VECTOR_FLAGS "")

if(CONFIG_ENABLE_FPU)
    set(SDK_TARGET_MARCH "rv32imafc")
    set(SDK_TARGET_MABI "ilp32f")
endif()

if(CONFIG_ENABLE_AIE)
    set(SDK_TARGET_MARCH "${SDK_TARGET_MARCH}_xingenicaie")
    set(SDK_TARGET_AIE_VECTOR_BITS "${CONFIG_AIE_VECTOR_BITS}")
    if("${SDK_TARGET_AIE_VECTOR_BITS}" STREQUAL "")
        set(SDK_TARGET_AIE_VECTOR_BITS 128)
    endif()
    set(SDK_TARGET_AIE_VECTOR_FLAGS
        "-maie-vector-bits=${SDK_TARGET_AIE_VECTOR_BITS}")
endif()

if(CONFIG_SAVE_FPU_CONTEXT)
    set(SDK_TARGET_COMPILE_DEFINITIONS configENABLE_FPU=1)
else()
    set(SDK_TARGET_COMPILE_DEFINITIONS configENABLE_FPU=0)
endif()

set(SDK_TARGET_LINKER_SCRIPT_TEMPLATE
    "${SDK_ROOT}/code/soc/g32s10/linker/v1/linker.ld.in")
set(SDK_TARGET_LINKER_SCRIPT
    "${CMAKE_CURRENT_BINARY_DIR}/generated/linker/g32s10_v1.ld")
set(SDK_TARGET_SOURCE_LISTS
    "${SDK_ROOT}/code/CMakeLists.txt")
if(SDK_TARGET_INCLUDE_V0_DRIVER)
    list(APPEND SDK_TARGET_SOURCE_LISTS
        "${SDK_ROOT}/code/drivers/g32s10/v0/CMakeLists.txt")
endif()

set(SDK_COMPONENTS_CMAKE
    "${SDK_ROOT}/components/CMakeLists.txt")
if(IS_DIRECTORY "${SDK_ROOT}/components" AND
   EXISTS "${SDK_COMPONENTS_CMAKE}")
    list(APPEND SDK_TARGET_SOURCE_LISTS "${SDK_COMPONENTS_CMAKE}")
endif()

list(APPEND SDK_TARGET_SOURCE_LISTS
    "${SDK_ROOT}/main/CMakeLists.txt")

set(SDK_TARGET_ENABLE_SPL_PACK ON)
set(SDK_TARGET_PACKED_BIN_NAME "spl_with_zero.bin")
set(SDK_TARGET_STACKTRACE_SYMBOLS_NAME
    "${SDK_TARGET_OUTPUT_PREFIX}_stacktrace_symbols.c")
set(SDK_TARGET_EMBED_V0_IMAGE "${CONFIG_G32S10_V1_BOOT_V0}")

include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
