if(CONFIG_MIDDLEWARE_SFC_NOR)
    imde_component_register(NAME dfs_mtd
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/im_mtd_block_device.c"
        REQUIRES dfs im_mtd)
endif()

if(CONFIG_MIDDLEWARE_SFC_NAND)
    imde_component_register(NAME dfs_mtd
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/im_mtd_nand_device.c"
        REQUIRES dfs im_mtd)
endif()
