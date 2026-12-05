imde_component_register(NAME dfs_yaffs
    SRCS
        "${CMAKE_CURRENT_LIST_DIR}/dfs_yaffs.c"
        "${CMAKE_CURRENT_LIST_DIR}/yaffs_osglue.c"
        "${CMAKE_CURRENT_LIST_DIR}/yaffs_flashif.c"
    INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}"
        "${SDK_ROOT}/code/third_party/yaffs"
        "${SDK_ROOT}/code/third_party/yaffs/direct"
    REQUIRES dfs tp_yaffs im_mtd)
