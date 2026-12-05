set(_dfs_elm_sources
    "${CMAKE_CURRENT_LIST_DIR}/dfs_elm.c")

imde_component_register(NAME dfs_elm
    SRCS ${_dfs_elm_sources}
    REQUIRES dfs tp_fatfs)
imde_component_register_v0(NAME dfs_elm
    SRCS ${_dfs_elm_sources}
    REQUIRES dfs tp_fatfs)
