if(CONFIG_THIRD_PARTY_FATFS)
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/ff.c"
        PROPERTIES COMPILE_OPTIONS "-Wno-type-limits;-Wno-sign-compare")

    set(_tp_fatfs_sources
        "${CMAKE_CURRENT_LIST_DIR}/ff.c"
        "${CMAKE_CURRENT_LIST_DIR}/ffunicode.c")
    set(_tp_fatfs_include_dirs
        "${CMAKE_CURRENT_LIST_DIR}")

    imde_component_register(NAME tp_fatfs
        SRCS ${_tp_fatfs_sources}
        INCLUDE_DIRS ${_tp_fatfs_include_dirs})
    imde_component_register_v0(NAME tp_fatfs
        SRCS ${_tp_fatfs_sources}
        INCLUDE_DIRS ${_tp_fatfs_include_dirs})
endif()
