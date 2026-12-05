set(_dfs_ramdisk_sources
    "${CMAKE_CURRENT_LIST_DIR}/ramdisk_block_devices.c"
    "${CMAKE_CURRENT_LIST_DIR}/ramdisk_block_partition_ops.c"
    "${CMAKE_CURRENT_LIST_DIR}/ramdisk_device.c"
    "${CMAKE_CURRENT_LIST_DIR}/ramdisk_device_partition.c")

imde_component_register(NAME dfs_ramdisk
    SRCS ${_dfs_ramdisk_sources}
    REQUIRES dfs)
imde_component_register_v0(NAME dfs_ramdisk
    SRCS ${_dfs_ramdisk_sources}
    REQUIRES dfs)
