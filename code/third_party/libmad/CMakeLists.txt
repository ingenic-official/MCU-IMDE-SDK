if(CONFIG_THIRD_PARTY_LIBMAD)
    imde_component_register(NAME tp_libmad
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/layer12.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/fixed.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/stream.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/bit.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/version.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/frame.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/timer.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/synth.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/layer3.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/huffman.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}"
            "${CMAKE_CURRENT_LIST_DIR}/src"
        DEFINITIONS HAVE_CONFIG_H ASO_INTERLEAVE2 ASO_ZEROCHECK)
endif()
