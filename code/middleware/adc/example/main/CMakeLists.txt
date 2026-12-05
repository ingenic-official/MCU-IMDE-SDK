set(IM_ADC_EXAMPLE_USE_CPM "0" CACHE STRING
    "Configure the SADC clock through CPM before running the example (0=keep the current clock)")
if(NOT IM_ADC_EXAMPLE_USE_CPM MATCHES "^[01]$")
    message(FATAL_ERROR "IM_ADC_EXAMPLE_USE_CPM must be 0 or 1")
endif()
if(IM_ADC_EXAMPLE_USE_CPM AND NOT CONFIG_DRIVER_CPM)
    message(FATAL_ERROR
        "IM_ADC_EXAMPLE_USE_CPM=1 requires CONFIG_DRIVER_CPM=y")
endif()

set(IM_ADC_EXAMPLE_SADC_CLK_HZ "24000000" CACHE STRING
    "SADC module clock requested when IM_ADC_EXAMPLE_USE_CPM=1")
if(NOT IM_ADC_EXAMPLE_SADC_CLK_HZ MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR
        "IM_ADC_EXAMPLE_SADC_CLK_HZ must be a positive integer")
endif()

set(IM_ADC_EXAMPLE_SADC_CLK_PARENT "EXTAL" CACHE STRING
    "SADC clock parent when IM_ADC_EXAMPLE_USE_CPM=1: KEEP, EXTAL, SCLK_A or MPLL")
if(IM_ADC_EXAMPLE_SADC_CLK_PARENT STREQUAL "KEEP")
    set(_im_adc_example_clk_parent_sel 0)
elseif(IM_ADC_EXAMPLE_SADC_CLK_PARENT STREQUAL "EXTAL")
    set(_im_adc_example_clk_parent_sel 1)
elseif(IM_ADC_EXAMPLE_SADC_CLK_PARENT STREQUAL "SCLK_A")
    set(_im_adc_example_clk_parent_sel 2)
elseif(IM_ADC_EXAMPLE_SADC_CLK_PARENT STREQUAL "MPLL")
    set(_im_adc_example_clk_parent_sel 3)
else()
    message(FATAL_ERROR
        "IM_ADC_EXAMPLE_SADC_CLK_PARENT must be KEEP, EXTAL, SCLK_A or MPLL")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_functional_test.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_polling_single.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_polling_finite.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_irq_single.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_irq_finite.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_dma_single.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_dma_finite.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_dma_continuous.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_dma_continuous_stress.c")

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IM_ADC_EXAMPLE_USE_CPM=${IM_ADC_EXAMPLE_USE_CPM}"
    "IM_ADC_EXAMPLE_SADC_CLK_HZ=${IM_ADC_EXAMPLE_SADC_CLK_HZ}"
    "IM_ADC_EXAMPLE_SADC_CLK_PARENT_SEL=${_im_adc_example_clk_parent_sel}")

if(IM_ADC_EXAMPLE_USE_CPM)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_adc_example_cpm.c")
endif()
