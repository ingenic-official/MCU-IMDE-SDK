if(CONFIG_THIRD_PARTY_OPUS)
    # Build Opus from source as part of the firmware build. The official
    # CMake project keeps its generated files in this build-tree directory.
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(OPUS_BUILD_SHARED_LIBRARY OFF)
    set(OPUS_BUILD_TESTING OFF)
    set(OPUS_BUILD_PROGRAMS OFF)
    set(OPUS_FIXED_POINT OFF)
    set(OPUS_ENABLE_FLOAT_API ON)
    set(OPUS_CUSTOM_MODES OFF)
    set(OPUS_DRED OFF)
    set(OPUS_OSCE OFF)
    set(OPUS_FLOAT_APPROX OFF)
    set(OPUS_FAST_MATH OFF)
    set(OPUS_ASSERTIONS OFF)
    set(OPUS_HARDENING ON)
    set(OPUS_STACK_PROTECTOR OFF)
    set(OPUS_FORTIFY_SOURCE OFF)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF)

    add_subdirectory(
        "${CMAKE_CURRENT_LIST_DIR}/opus-main"
        "${CMAKE_CURRENT_BINARY_DIR}/opus-build"
        EXCLUDE_FROM_ALL)

    if(CONFIG_THIRD_PARTY_OPUS_FLOAT32)
        target_compile_definitions(opus PRIVATE OPUS_SILK_FLOAT32=1)
        message(STATUS "Opus SILK precision: float32 (optimized)")
    else()
        message(STATUS "Opus SILK precision: double (original)")
    endif()

    # The SDK applies ISA, ABI, freestanding, and optimization options to the
    # image flag contexts. Opus is a separate CMake target, so inherit the
    # same flags from the primary image context explicitly.
    if("${SDK_TARGET_CORE_NAME}" STREQUAL "v0")
        target_link_libraries(opus PRIVATE imde_flags_v0)
    else()
        target_link_libraries(opus PRIVATE imde_flags_v1)
    endif()

    # Opus exposes its public headers through its own PUBLIC include
    # directories; link the real target so they reach the firmware.
    target_link_libraries(${SDK_FIRMWARE_TARGET} PRIVATE opus)

    # Link the archive from inside the SDK component link group as well. The
    # group repeats libgcc and the newlib archives after the components, which
    # the Opus encoder needs: it calls the soft-float double<->float helpers
    # (__extendsfdf2/__truncdfsf2) and libc/libm routines from code that is
    # only pulled in by the archive scan.
    imde_component_register(NAME tp_opus
        LIBS "$<TARGET_FILE:opus>")
endif()
