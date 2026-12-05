if(CONFIG_DFS_ROOT_DEVICE_RAMDISK)
    include("${CMAKE_CURRENT_LIST_DIR}/ramdisk/CMakeLists.txt")
endif()

if(CONFIG_DFS_MSC_ADAPTER)
    include("${CMAKE_CURRENT_LIST_DIR}/msc/CMakeLists.txt")
endif()

if(CONFIG_DFS AND (CONFIG_MIDDLEWARE_SFC_NOR OR CONFIG_MIDDLEWARE_SFC_NAND))
    include("${CMAKE_CURRENT_LIST_DIR}/mtd/CMakeLists.txt")
endif()
