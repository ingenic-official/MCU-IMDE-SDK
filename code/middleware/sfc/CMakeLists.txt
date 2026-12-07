if(CONFIG_MIDDLEWARE_SFC)
    set(_im_sfc_sources)
    if(CONFIG_MIDDLEWARE_SFC_NOR)
        set(_im_sfc_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc_nor.c")
    elseif(CONFIG_MIDDLEWARE_SFC_NAND)
        file(GLOB _im_sfc_chip_sources CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_LIST_DIR}/src/nand_devices/*.c")
        set(_im_sfc_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc_nand.c"
            ${_im_sfc_chip_sources})
    endif()

    file(GLOB _im_sfc_otp_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/src/otp_devices/*.c")
    set(_im_sfc_otp_registry_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/sfc")
    set(_im_sfc_otp_registry "${_im_sfc_otp_registry_dir}/im_sfc_otp_registry.c")
    set(_im_sfc_otp_registry_content "#include \"im_sfc_otp.h\"\n\n")
    set(_im_sfc_otp_registrations "")
    foreach(_im_sfc_otp_source IN LISTS _im_sfc_otp_sources)
        get_filename_component(_im_sfc_otp_name "${_im_sfc_otp_source}" NAME_WE)
        string(APPEND _im_sfc_otp_registry_content
            "extern const im_sfc_otp_driver_t *${_im_sfc_otp_name}_register(void);\n")
        string(APPEND _im_sfc_otp_registrations "    ${_im_sfc_otp_name}_register,\n")
    endforeach()
    string(APPEND _im_sfc_otp_registry_content
        "\nconst im_sfc_otp_registration_t im_sfc_otp_registrations[] = {\n"
        "${_im_sfc_otp_registrations}    NULL,\n};\n")
    file(MAKE_DIRECTORY "${_im_sfc_otp_registry_dir}")
    file(CONFIGURE OUTPUT "${_im_sfc_otp_registry}"
        CONTENT "${_im_sfc_otp_registry_content}" @ONLY)

    imde_component_register(NAME im_sfc
        SRCS ${_im_sfc_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    # im_sfc is a plain driver (no OS-only deps): register it for v0 as well, so
    # that a v1&v0 shared config with SFC + DFS resolves dfs(v0) -> im_mtd(v0)
    # -> im_sfc(v0) instead of erroring on a missing v0 target.
    imde_component_register_v0(NAME im_sfc
        SRCS ${_im_sfc_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")

    imde_component_register(NAME im_sfc_device
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc_device.c"
             "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc_otp.c"
             "${_im_sfc_otp_registry}"
             ${_im_sfc_otp_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_sfc im_mtd)
    imde_component_register_v0(NAME im_sfc_device
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc_device.c"
             "${CMAKE_CURRENT_LIST_DIR}/src/im_sfc_otp.c"
             "${_im_sfc_otp_registry}"
             ${_im_sfc_otp_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_sfc im_mtd)
endif()
