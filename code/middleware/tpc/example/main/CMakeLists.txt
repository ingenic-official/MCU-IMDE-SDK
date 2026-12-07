set(IM_TPC_EXAMPLE_SELECTION "multi_print" CACHE STRING
    "TPC MID example: single_print, multi_print, auto_non_align or auto_align")
set_property(CACHE IM_TPC_EXAMPLE_SELECTION PROPERTY STRINGS
             single_print multi_print auto_non_align auto_align)
if(IM_TPC_EXAMPLE_SELECTION STREQUAL "single_print")
    set(_im_tpc_example_selection 0)
elseif(IM_TPC_EXAMPLE_SELECTION STREQUAL "multi_print")
    set(_im_tpc_example_selection 1)
elseif(IM_TPC_EXAMPLE_SELECTION STREQUAL "auto_non_align")
    set(_im_tpc_example_selection 2)
elseif(IM_TPC_EXAMPLE_SELECTION STREQUAL "auto_align")
    set(_im_tpc_example_selection 3)
else()
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_SELECTION must be single_print, multi_print, "
        "auto_non_align or auto_align")
endif()

set(IM_TPC_EXAMPLE_USE_CPM "0" CACHE STRING
    "Configure the TPC clock through CPM before running the example")
if(NOT IM_TPC_EXAMPLE_USE_CPM MATCHES "^[01]$")
    message(FATAL_ERROR "IM_TPC_EXAMPLE_USE_CPM must be 0 or 1")
endif()
if(IM_TPC_EXAMPLE_USE_CPM AND NOT CONFIG_DRIVER_CPM)
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_USE_CPM=1 requires CONFIG_DRIVER_CPM=y")
endif()
if(IM_TPC_EXAMPLE_USE_CPM AND CONFIG_CPM_ENABLE_STUB)
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_USE_CPM=1 requires a real CPM driver")
endif()

set(IM_TPC_EXAMPLE_TPC_CLK_HZ "500000000" CACHE STRING
    "TPC functional clock requested when IM_TPC_EXAMPLE_USE_CPM=1")
if(NOT IM_TPC_EXAMPLE_TPC_CLK_HZ MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_TPC_CLK_HZ must be a positive integer")
endif()

set(IM_TPC_EXAMPLE_SHIFT_CLK_HZ "250000000" CACHE STRING
    "TPC Shift internal clock used when IM_TPC_EXAMPLE_USE_CPM=1")
if(NOT IM_TPC_EXAMPLE_SHIFT_CLK_HZ MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_SHIFT_CLK_HZ must be a positive integer")
endif()

set(IM_TPC_EXAMPLE_TPC_CLK_PARENT "MPLL" CACHE STRING
    "TPC clock parent when IM_TPC_EXAMPLE_USE_CPM=1: KEEP, SCLK_A or MPLL")
if(IM_TPC_EXAMPLE_TPC_CLK_PARENT STREQUAL "KEEP")
    set(_im_tpc_example_parent_sel 0)
elseif(IM_TPC_EXAMPLE_TPC_CLK_PARENT STREQUAL "SCLK_A")
    set(_im_tpc_example_parent_sel 1)
elseif(IM_TPC_EXAMPLE_TPC_CLK_PARENT STREQUAL "MPLL")
    set(_im_tpc_example_parent_sel 2)
else()
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_TPC_CLK_PARENT must be KEEP, SCLK_A or MPLL")
endif()

set(IM_TPC_EXAMPLE_GPIO_INIT "${IM_TPC_EXAMPLE_USE_CPM}" CACHE STRING
    "Initialize TPC pins from the example (normally required on the board image)")
if(NOT IM_TPC_EXAMPLE_GPIO_INIT MATCHES "^[01]$")
    message(FATAL_ERROR "IM_TPC_EXAMPLE_GPIO_INIT must be 0 or 1")
endif()
if(IM_TPC_EXAMPLE_GPIO_INIT AND NOT CONFIG_DRIVER_GPIO)
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_GPIO_INIT=1 requires CONFIG_DRIVER_GPIO=y")
endif()

if(IM_TPC_EXAMPLE_USE_CPM)
    set(_im_tpc_example_fpga_ctrl_high 0)
else()
    set(_im_tpc_example_fpga_ctrl_high 1)
endif()
set(IM_TPC_EXAMPLE_FPGA_CTRL_HIGH "${_im_tpc_example_fpga_ctrl_high}" CACHE STRING
    "Drive the FPGA-only PA23/PA24 control pins high")
if(NOT IM_TPC_EXAMPLE_FPGA_CTRL_HIGH MATCHES "^[01]$")
    message(FATAL_ERROR "IM_TPC_EXAMPLE_FPGA_CTRL_HIGH must be 0 or 1")
endif()
if(IM_TPC_EXAMPLE_FPGA_CTRL_HIGH AND NOT CONFIG_DRIVER_GPIO)
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_FPGA_CTRL_HIGH=1 requires CONFIG_DRIVER_GPIO=y")
endif()

set(IM_TPC_EXAMPLE_SYNC_FLOW "auto_non_align" CACHE STRING
    "Flow used by IM_TPC_EXAMPLE_SINGLE_PRINT: auto_non_align or auto_align")
if(IM_TPC_EXAMPLE_SYNC_FLOW STREQUAL "auto_non_align")
    set(_im_tpc_example_sync_non_align 1)
elseif(IM_TPC_EXAMPLE_SYNC_FLOW STREQUAL "auto_align")
    set(_im_tpc_example_sync_non_align 0)
else()
    message(FATAL_ERROR
        "IM_TPC_EXAMPLE_SYNC_FLOW must be auto_non_align or auto_align")
endif()

set(IM_TPC_EXAMPLE_NON_ALIGN_HEAT_US "3600" CACHE STRING
    "Heat pulse for automatic non-align image lines")
set(IM_TPC_EXAMPLE_NON_ALIGN_PRIME_HEAT_US "1000" CACHE STRING
    "Heat pulse for automatic non-align prime lines")
set(IM_TPC_EXAMPLE_ALIGN_HEAT_US "2800" CACHE STRING
    "Heat pulse for automatic align image lines")
set(IM_TPC_EXAMPLE_ALIGN_PRIME_HEAT_US "0" CACHE STRING
    "Heat pulse for automatic align prime lines")
set(IM_TPC_EXAMPLE_PRIME_LINES "32" CACHE STRING
    "Lines queued before the first bitmap line")
if(NOT IM_TPC_EXAMPLE_PRIME_LINES MATCHES "^[0-9]+$" OR
   IM_TPC_EXAMPLE_PRIME_LINES GREATER 32)
    message(FATAL_ERROR "IM_TPC_EXAMPLE_PRIME_LINES must be in range 0..32")
endif()
foreach(_im_tpc_example_heat_var
        IM_TPC_EXAMPLE_NON_ALIGN_HEAT_US
        IM_TPC_EXAMPLE_NON_ALIGN_PRIME_HEAT_US
        IM_TPC_EXAMPLE_ALIGN_HEAT_US
        IM_TPC_EXAMPLE_ALIGN_PRIME_HEAT_US)
    if(NOT ${_im_tpc_example_heat_var} MATCHES "^[0-9]+$" OR
       ${_im_tpc_example_heat_var} GREATER 15000)
        message(FATAL_ERROR
            "${_im_tpc_example_heat_var} must be in range 0..15000 us")
    endif()
endforeach()

if(IM_TPC_EXAMPLE_USE_CPM)
    set(_im_tpc_example_functional_hz "${IM_TPC_EXAMPLE_TPC_CLK_HZ}")
    set(_im_tpc_example_shift_hz "${IM_TPC_EXAMPLE_SHIFT_CLK_HZ}")
else()
    set(_im_tpc_example_functional_hz "24000000")
    set(_im_tpc_example_shift_hz "12000000")
endif()
math(EXPR _im_tpc_example_shift_remainder
     "${_im_tpc_example_functional_hz} % ${_im_tpc_example_shift_hz}")
math(EXPR _im_tpc_example_shift_divisor
     "${_im_tpc_example_functional_hz} / ${_im_tpc_example_shift_hz}")
if(NOT _im_tpc_example_shift_remainder EQUAL 0 OR
   _im_tpc_example_shift_divisor LESS 1 OR
   _im_tpc_example_shift_divisor GREATER 256)
    message(FATAL_ERROR
        "TPC Shift clock must divide the functional clock and fit "
        "PDSCD.PRESCALE (1..256)")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_tpc_example_single_print_sync.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_tpc_example_multi_print.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_tpc_example_single_print.c")

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IM_TPC_EXAMPLE_SELECTION=${_im_tpc_example_selection}"
    "IM_TPC_EXAMPLE_USE_CPM=${IM_TPC_EXAMPLE_USE_CPM}"
    "IM_TPC_EXAMPLE_TPC_CLK_HZ=${IM_TPC_EXAMPLE_TPC_CLK_HZ}"
    "IM_TPC_EXAMPLE_TPC_CLK_PARENT_SEL=${_im_tpc_example_parent_sel}"
    "IM_TPC_EXAMPLE_GPIO_INIT=${IM_TPC_EXAMPLE_GPIO_INIT}"
    "IM_TPC_EXAMPLE_FPGA_CTRL_HIGH=${IM_TPC_EXAMPLE_FPGA_CTRL_HIGH}"
    "TPC_EXAMPLE_SYNC_USE_AUTO_NON_ALIGN=${_im_tpc_example_sync_non_align}"
    "TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ=${_im_tpc_example_functional_hz}"
    "TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ=${_im_tpc_example_shift_hz}"
    "TPC_PRINT_NON_ALIGN_HEAT_US=${IM_TPC_EXAMPLE_NON_ALIGN_HEAT_US}"
    "TPC_PRINT_NON_ALIGN_PRIME_HEAT_US=${IM_TPC_EXAMPLE_NON_ALIGN_PRIME_HEAT_US}"
    "TPC_PRINT_ALIGN_HEAT_US=${IM_TPC_EXAMPLE_ALIGN_HEAT_US}"
    "TPC_PRINT_ALIGN_PRIME_HEAT_US=${IM_TPC_EXAMPLE_ALIGN_PRIME_HEAT_US}"
    "TPC_PRINT_PRIME_LINES=${IM_TPC_EXAMPLE_PRIME_LINES}")

if(IM_TPC_EXAMPLE_USE_CPM)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_tpc_example_cpm.c")
endif()
