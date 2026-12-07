set(SDK_TARGET_SOC_NAME "g32s10")
set(SDK_TARGET_CORE_NAME "v0")
set(SDK_TARGET_OUTPUT_PREFIX "${SDK_TARGET_SOC_NAME}_${SDK_TARGET_CORE_NAME}")

set(SDK_TARGET_MARCH "rv32imc")
set(SDK_TARGET_MABI "ilp32")
set(SDK_TARGET_AIE_VECTOR_FLAGS "")
if(CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
    set(SDK_TARGET_LINKER_SCRIPT_TEMPLATE
        "${SDK_ROOT}/code/soc/g32s10/linker/v0/linker_sram_only.ld.in")
else()
    if(CONFIG_G32S10_V0_RUN_IN_SRAM)
        list(APPEND SDK_TARGET_COMPILE_DEFINITIONS APP_libmcu_sram_text_section=1)
    endif()
    set(SDK_TARGET_LINKER_SCRIPT_TEMPLATE
        "${SDK_ROOT}/code/soc/g32s10/linker/v0/linker.ld.in")
endif()
set(SDK_TARGET_LINKER_SCRIPT
    "${CMAKE_CURRENT_BINARY_DIR}/generated/linker/g32s10_v0.ld")
set(SDK_TARGET_SOURCE_LISTS
    "${SDK_ROOT}/code/common/CMakeLists.txt"
    "${SDK_ROOT}/code/third_party/segger_rtt/CMakeLists.txt"
    "${SDK_ROOT}/code/os/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/imsis/CMakeLists.txt"
    "${SDK_ROOT}/code/soc/g32s10/startup/v0/CMakeLists.txt"
    "${SDK_ROOT}/code/soc/g32s10/system/cpu/CMakeLists.txt"
    "${SDK_ROOT}/code/soc/g32s10/system/cache/CMakeLists.txt"
    "${SDK_ROOT}/code/soc/g32s10/system/interrupt/CMakeLists.txt"
    "${SDK_ROOT}/code/soc/g32s10/system/timer/systick_v0/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/cpm/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/aon/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/pm/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/dma/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/gpio/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/pwm/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/tcu/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/adc/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/uart/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/plic/v0/CMakeLists.txt"
    "${SDK_ROOT}/code/drivers/g32s10/v0/CMakeLists.txt"
    "${SDK_ROOT}/code/soc/g32s10/system/ipc/CMakeLists.txt"
    "${SDK_ROOT}/main/core_v0/CMakeLists.txt")

set(SDK_MIDDLEWARE_CMAKE
    "${SDK_ROOT}/code/middleware/CMakeLists.txt")
if(EXISTS "${SDK_MIDDLEWARE_CMAKE}")
    list(APPEND SDK_TARGET_SOURCE_LISTS "${SDK_MIDDLEWARE_CMAKE}")
endif()

set(SDK_TARGET_ENABLE_SPL_PACK OFF)
set(SDK_TARGET_BUILD_V0_IMAGE OFF)

include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
