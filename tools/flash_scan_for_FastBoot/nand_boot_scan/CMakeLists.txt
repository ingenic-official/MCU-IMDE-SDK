if(NOT CONFIG_DRIVER_SFC OR NOT CONFIG_DRIVER_CPM OR NOT CONFIG_MIDDLEWARE_SFC_NAND
   OR CONFIG_CPM_ENABLE_STUB OR CONFIG_DFS)
    message(FATAL_ERROR "NAND boot scan requires real CPM/SFC/NAND, no stub or DFS")
endif()

set(NAND_BOOT_SCAN_DIVIDERS "20,8,5,4,3" CACHE STRING
    "Shared ROM/SPL dividers; SCLK=APLL792MHz/(2*divider)")
set(ROM_SCAN_ROUNDS "3" CACHE STRING "Full NAND ROM SPL+64-page pattern reads per SMP")
set(ROM_SCAN_PASSES "2" CACHE STRING "NAND ROM SMP sweeps: ascending, then descending")
set(SPL_SCAN_ROUNDS "${ROM_SCAN_ROUNDS}" CACHE STRING "Full NAND RTOS DMA reads per SMP")
set(SPL_SCAN_PASSES "${ROM_SCAN_PASSES}" CACHE STRING "NAND SPL SMP sweeps: ascending, then descending")

foreach(_pass_var ROM_SCAN_PASSES SPL_SCAN_PASSES)
    if(NOT ${_pass_var} MATCHES "^[12]$")
        message(FATAL_ERROR "${_pass_var} must be 1 or 2")
    endif()
endforeach()
foreach(_round_var ROM_SCAN_ROUNDS SPL_SCAN_ROUNDS)
    if(NOT "${${_round_var}}" MATCHES "^[1-9][0-9]*$" OR ${${_round_var}} GREATER 10)
        message(FATAL_ERROR "${_round_var} must be 1..10")
    endif()
endforeach()
if(NOT ROM_SCAN_PASSES STREQUAL SPL_SCAN_PASSES OR
   NOT ROM_SCAN_ROUNDS STREQUAL SPL_SCAN_ROUNDS)
    message(FATAL_ERROR "ROM and SPL scan passes/rounds must match for one qualified joint table")
endif()
if(NOT NAND_BOOT_SCAN_DIVIDERS MATCHES "^[1-9][0-9]*(,[1-9][0-9]*)*$")
    message(FATAL_ERROR "NAND_BOOT_SCAN_DIVIDERS must be comma-separated positive integers")
endif()
string(REPLACE "," ";" _dividers "${NAND_BOOT_SCAN_DIVIDERS}")
set(_seen "")
foreach(_divider IN LISTS _dividers)
    if(_divider LESS 3 OR _divider GREATER 256 OR _divider IN_LIST _seen)
        message(FATAL_ERROR "Choose unique NAND dividers in 3..256")
    endif()
    list(APPEND _seen "${_divider}")
endforeach()
list(LENGTH _seen _frequency_count)
if(_frequency_count GREATER 16)
    message(FATAL_ERROR "At most 16 NAND boot-scan frequencies are supported")
endif()

# One binary runs the ROM single-line screen first, then the SPL 4-line DMA
# screen. The SPL engine is deliberately fixed to direct DMA.
set(_reader "${CMAKE_CURRENT_LIST_DIR}/scan_reader.c")
set(_has_cdt 0)

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/rom_stage.c"
    "${CMAKE_CURRENT_LIST_DIR}/spl_stage.c"
    "${CMAKE_CURRENT_LIST_DIR}/rom_reader.c"
    "${_reader}"
    "${CMAKE_CURRENT_LIST_DIR}/nand_identity.c")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/rom_stage.c"
    "${CMAKE_CURRENT_LIST_DIR}/spl_stage.c"
    "${CMAKE_CURRENT_LIST_DIR}/rom_reader.c"
    "${_reader}"
    "${CMAKE_CURRENT_LIST_DIR}/nand_identity.c"
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-fstack-usage")

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "NAND_BOOT_SCAN_DIVIDERS=${NAND_BOOT_SCAN_DIVIDERS}"
    "ROM_SCAN_PASSES=${ROM_SCAN_PASSES}U"
    "ROM_SCAN_ROUNDS=${ROM_SCAN_ROUNDS}U"
    "SPL_SCAN_PASSES=${SPL_SCAN_PASSES}U"
    "SPL_SCAN_ROUNDS=${SPL_SCAN_ROUNDS}U"
    "SPL_SCAN_HAS_CDT=${_has_cdt}"
    "SPL_SCAN_ENGINE_VALUES=SS_DMA"
    "SPL_SCAN_ENGINE_NAMES=\"DMA\"")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../common")

# defconfig selects the SPL. Its bytes and any existing ENV remain unchanged.
set(NAND_BOOT_SCAN_REFERENCE_RTOS "" CACHE FILEPATH "Optional RTOS dataset; empty uses this build's raw RTOS")
set(NAND_BOOT_SCAN_SEED_PROFILE "efuse" CACHE STRING "PSRAM source of the selected SPL: efuse or no-efuse")
set_property(CACHE NAND_BOOT_SCAN_SEED_PROFILE PROPERTY STRINGS efuse no-efuse)
if(NOT NAND_BOOT_SCAN_SEED_PROFILE MATCHES "^(efuse|no-efuse)$")
    message(FATAL_ERROR "NAND_BOOT_SCAN_SEED_PROFILE must be efuse or no-efuse")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../common/scan_image.cmake")
fastboot_scan_configure_image(nand "${NAND_BOOT_SCAN_REFERENCE_RTOS}" 0 "${NAND_BOOT_SCAN_SEED_PROFILE}")
