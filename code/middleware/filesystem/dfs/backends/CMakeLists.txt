if(CONFIG_DFS_ELMFAT)
    include("${CMAKE_CURRENT_LIST_DIR}/elmfat/CMakeLists.txt")
endif()

if(CONFIG_DFS_YAFFS AND CONFIG_MIDDLEWARE_SFC_NAND)
    include("${CMAKE_CURRENT_LIST_DIR}/yaffs/CMakeLists.txt")
endif()

set(_dfs_root_stub_sources
    "${CMAKE_CURRENT_LIST_DIR}/root_stub/im_dfs_root_stub.c")

imde_component_register(NAME dfs_root_stub
    SRCS ${_dfs_root_stub_sources}
    REQUIRES dfs)
imde_component_register_v0(NAME dfs_root_stub
    SRCS ${_dfs_root_stub_sources}
    REQUIRES dfs)
