if(CONFIG_THIRD_PARTY_X264)
    if(NOT "${SDK_TARGET_CORE_NAME}" STREQUAL "v1")
        message(FATAL_ERROR "The x264 SDK port currently supports only the V1 image")
    endif()
    if(CONFIG_OS_FREERTOS_USE_HEAP4)
        message(FATAL_ERROR "x264 requires the SDK newlib heap; disable CONFIG_OS_FREERTOS_USE_HEAP4")
    endif()

    set(_x264_sources
        "${CMAKE_CURRENT_LIST_DIR}/common/osdep.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/base.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/cpu.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/tables.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/api.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/mc.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/predict.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/pixel.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/macroblock.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/frame.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/dct.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/cabac.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/common.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/rectangle.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/set.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/quant.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/deblock.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/vlc.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/mvpred.c"
        "${CMAKE_CURRENT_LIST_DIR}/common/bitstream.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/analyse.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/me.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/ratecontrol.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/set.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/macroblock.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/cabac.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/cavlc.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/encoder.c"
        "${CMAKE_CURRENT_LIST_DIR}/encoder/lookahead.c")

    set(_x264_aie 0)
    if(CONFIG_ENABLE_AIE)
        if(NOT "${CONFIG_AIE_VECTOR_BITS}" STREQUAL "128")
            message(FATAL_ERROR "x264 AIE acceleration requires CONFIG_AIE_VECTOR_BITS=128")
        endif()
        set(_x264_aie 1)
        list(APPEND _x264_sources
            "${CMAKE_CURRENT_LIST_DIR}/common/risc-v/g32s10/dct-c.c"
            "${CMAKE_CURRENT_LIST_DIR}/common/risc-v/g32s10/pixel-c.c"
            "${CMAKE_CURRENT_LIST_DIR}/common/risc-v/g32s10/quant-c.c"
            "${CMAKE_CURRENT_LIST_DIR}/common/risc-v/g32s10/predict-c.c")
    endif()

    imde_component_register(NAME tp_x264
        SRCS ${_x264_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        LIBS m nosys)

    target_compile_definitions(imde_tp_x264_v1 PRIVATE
        BIT_DEPTH=8 HIGH_BIT_DEPTH=0 HAVE_IM_SIMD_X264=${_x264_aie})
    target_compile_options(imde_tp_x264_v1 PRIVATE -fsigned-char)
    if(CONFIG_ENABLE_AIE)
        target_compile_options(imde_tp_x264_v1 PRIVATE
            -fno-tree-vectorize -flax-vector-conversions)
    endif()

    unset(_x264_sources)
    unset(_x264_aie)
endif()
