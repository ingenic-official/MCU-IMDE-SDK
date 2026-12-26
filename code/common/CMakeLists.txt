set(_sdk_common_sources
    "${CMAKE_CURRENT_LIST_DIR}/src/im_check.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/im_heap.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/im_log.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/newlib_port.c")

if(CONFIG_OS_API)
    list(APPEND _sdk_common_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/newlib_lock.c")
endif()

imde_component_register(NAME common SRCS ${_sdk_common_sources})
imde_component_register_v0(NAME common SRCS ${_sdk_common_sources})

if(CONFIG_DFS)
    imde_component_register(NAME common
        PRIV_INCLUDE_DIRS "${SDK_ROOT}/code/middleware/filesystem/include"
        PRIV_REQUIRES dfs)
    imde_component_register_v0(NAME common
        PRIV_INCLUDE_DIRS "${SDK_ROOT}/code/middleware/filesystem/include"
        PRIV_REQUIRES dfs)
endif()

if(CONFIG_SDK_LOG_STORAGE_BACKEND_FS AND NOT CONFIG_DFS)
    message(FATAL_ERROR
        "the log file backend requires CONFIG_DFS=y")
endif()

# The raw storage backend talks to the medium without DFS: im_sfc_device
# brings the flash up and im_sfc does the programming, while eMMC/SD goes
# through the MSC controller and the block device layer.
if(CONFIG_SDK_LOG_STORAGE_BACKEND_RAW)
    if(CONFIG_SDK_LOG_STORAGE_MEDIUM_FLASH)
        imde_component_register(NAME common PRIV_REQUIRES im_sfc_device im_sfc)
        imde_component_register_v0(NAME common PRIV_REQUIRES im_sfc_device im_sfc)
    else()
        imde_component_register(NAME common PRIV_REQUIRES im_msc im_storage)
        imde_component_register_v0(NAME common PRIV_REQUIRES im_msc im_storage)
    endif()
endif()
