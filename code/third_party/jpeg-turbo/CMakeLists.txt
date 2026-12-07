if(CONFIG_THIRD_PARTY_JPEG_TURBO)
    # Match the source list of the working FreeRTOS port.  Files such as
    # jccolext.c are included by other translation units and must not be
    # compiled separately.
    set(_jpeg_turbo_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/jaricom.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcapimin.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcapistd.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcarith.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jccoefct.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jccolor.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcdctmgr.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jchuff.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcicc.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcinit.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcmainct.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcmarker.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcmaster.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcomapi.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcparam.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcphuff.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcprepct.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jcsample.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jctrans.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdapimin.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdapistd.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdarith.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdatadst.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdatadst-tj.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdatasrc.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdatasrc-tj.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdcoefct.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdcolor.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jddctmgr.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdhuff.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdicc.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdinput.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdmainct.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdmarker.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdmaster.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdmerge.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdphuff.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdpostct.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdsample.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jdtrans.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jerror.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jfdctflt.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jfdctfst.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jfdctint.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jidctflt.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jidctfst.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jidctint.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jidctred.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jmemmgr.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jmemnobs.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jquant1.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jquant2.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jutils.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/rdbmp.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/rdppm.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/transupp.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/turbojpeg.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/wrbmp.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/wrppm.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/jsimd_none.c"
    )

    set_source_files_properties(${_jpeg_turbo_sources} PROPERTIES
        COMPILE_DEFINITIONS "BMP_SUPPORTED;PPM_SUPPORTED")
    imde_component_register(NAME jpeg_turbo
        SRCS ${_jpeg_turbo_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/src")
    unset(_jpeg_turbo_sources)
endif()
