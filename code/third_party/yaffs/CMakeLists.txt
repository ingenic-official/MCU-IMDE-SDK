if(CONFIG_THIRD_PARTY_YAFFS)
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/yaffs_guts.c"
        "${CMAKE_CURRENT_LIST_DIR}/yaffs_yaffs2.c"
        "${CMAKE_CURRENT_LIST_DIR}/direct/yaffsfs.c"
        PROPERTIES COMPILE_OPTIONS "-Wno-unused-parameter;-Wno-sign-compare")

    imde_component_register(NAME tp_yaffs
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_allocator.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_bitmap.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_checkptrw.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_ecc.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_endian.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_guts.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_nameval.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_nand.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_packedtags1.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_packedtags2.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_summary.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_tagscompat.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_tagsmarshall.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_verify.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_yaffs1.c"
            "${CMAKE_CURRENT_LIST_DIR}/yaffs_yaffs2.c"
            "${CMAKE_CURRENT_LIST_DIR}/direct/yaffs_attribs.c"
            "${CMAKE_CURRENT_LIST_DIR}/direct/yaffs_error.c"
            "${CMAKE_CURRENT_LIST_DIR}/direct/yaffs_hweight.c"
            "${CMAKE_CURRENT_LIST_DIR}/direct/yaffsfs.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}"
            "${CMAKE_CURRENT_LIST_DIR}/direct")
endif()
