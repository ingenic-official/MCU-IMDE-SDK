if(CONFIG_THIRD_PARTY_MINIH264E)
    if(NOT "${SDK_TARGET_SOC_NAME}" STREQUAL "g32s10" OR
       NOT "${SDK_TARGET_CORE_NAME}" STREQUAL "v1" OR CONFIG_OS_FREERTOS_USE_HEAP4)
        message(FATAL_ERROR "minih264e requires G32S10 V1 and the SDK newlib heap")
    endif()

    # Compile the single-header implementation once; consumers only include its declarations.
    set(_minih264e_source "${CMAKE_CURRENT_LIST_DIR}/minih264e.h")
    set_source_files_properties("${_minih264e_source}" PROPERTIES
        LANGUAGE C
        COMPILE_DEFINITIONS MINIH264_IMPLEMENTATION)

    imde_component_register(NAME tp_minih264e
        SRCS "${_minih264e_source}"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}")

    target_compile_definitions(imde_tp_minih264e_v1 PRIVATE
        H264E_PROFILE=0 MINIH264_DISABLE_ASSERT=1)

    if(CONFIG_THIRD_PARTY_MINIH264E_AIE128)
        if(NOT CONFIG_ENABLE_AIE OR NOT CONFIG_SAVE_AIE_CONTEXT OR
           NOT "${CONFIG_AIE_VECTOR_BITS}" STREQUAL "128")
            message(FATAL_ERROR "minih264e acceleration requires AIE128 with context saving enabled")
        endif()
        imde_component_register(NAME tp_minih264e
            SRCS "${CMAKE_CURRENT_LIST_DIR}/minih264_aie128.c"
            PRIV_REQUIRES soc_g32s10_cpu)
        target_compile_definitions(imde_tp_minih264e_v1 PRIVATE
            IM_SIMD_MINIH264_AIE128=1 IM_SIMD_MINIH264_AIE128_QPEL=1
            IM_SIMD_MINIH264_AIE128_ASSUME_SELFTEST=1)
        target_compile_options(imde_tp_minih264e_v1 PRIVATE
            -fno-tree-vectorize -flax-vector-conversions)
    endif()
endif()
