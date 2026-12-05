imde_component_register(NAME dfs_msc
    SRCS "${CMAKE_CURRENT_LIST_DIR}/block_partition_msc_ops.c"
    REQUIRES dfs im_msc im_storage)
