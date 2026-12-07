if(CONFIG_MIDDLEWARE_SFC)
    set(_dfs_requires im_sfc_device)
endif()

set(_dfs_sources
    "${CMAKE_CURRENT_LIST_DIR}/dfs.c"
    "${CMAKE_CURRENT_LIST_DIR}/dfs_device.c"
    "${CMAKE_CURRENT_LIST_DIR}/dfs_file.c"
    "${CMAKE_CURRENT_LIST_DIR}/dfs_fs.c"
    "${CMAKE_CURRENT_LIST_DIR}/dfs_posix.c"
    "${CMAKE_CURRENT_LIST_DIR}/filesystem_init.c"
    "${CMAKE_CURRENT_LIST_DIR}/filesystem_partition.c")

set(_dfs_include_dirs
    "${CMAKE_CURRENT_LIST_DIR}/../../include")

# The v0 small-core image shares the newlib port with v1, so both register DFS.
imde_component_register(NAME dfs
    SRCS ${_dfs_sources}
    REQUIRES ${_dfs_requires}
    INCLUDE_DIRS ${_dfs_include_dirs})
imde_component_register_v0(NAME dfs
    SRCS ${_dfs_sources}
    REQUIRES ${_dfs_requires}
    INCLUDE_DIRS ${_dfs_include_dirs})
