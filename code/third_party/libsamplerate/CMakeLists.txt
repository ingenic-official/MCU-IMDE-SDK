if(CONFIG_THIRD_PARTY_LIBSAMPLERATE)
    set(_libsamplerate_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/samplerate.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/src_sinc.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/src_zoh.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/src_linear.c")

    set_source_files_properties(${_libsamplerate_sources}
        PROPERTIES COMPILE_OPTIONS
        "-Os;-std=gnu99;-W;-Wstrict-prototypes;-Wmissing-prototypes;-Wall;-Waggregate-return;-Wcast-align;-Wcast-qual;-Wnested-externs;-Wshadow;-Wpointer-arith")

    imde_component_register(NAME tp_libsamplerate
        SRCS ${_libsamplerate_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}"
            "${CMAKE_CURRENT_LIST_DIR}/src"
        DEFINITIONS HAVE_CONFIG_H)

    unset(_libsamplerate_sources)
endif()
