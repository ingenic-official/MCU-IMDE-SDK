if(CONFIG_MIDDLEWARE_SFC_NOR)
    imde_component_register(NAME im_mtd
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd_block.c"
        REQUIRES im_sfc
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
    # Register for v0 too: dfs(v0) requires im_mtd whenever SFC is enabled (a
    # v1&v0 shared config enables DFS + SFC), and the v0 resolver needs an
    # imde_im_mtd_v0 target.
    imde_component_register_v0(NAME im_mtd
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd_block.c"
        REQUIRES im_sfc
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
elseif(CONFIG_MIDDLEWARE_SFC_NAND)
    imde_component_register(NAME im_mtd
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd_raw.c"
        REQUIRES im_sfc
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
    # See the SFC_NOR branch: the v0 resolver needs an imde_im_mtd_v0 target.
    imde_component_register_v0(NAME im_mtd
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_mtd_raw.c"
        REQUIRES im_sfc
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
