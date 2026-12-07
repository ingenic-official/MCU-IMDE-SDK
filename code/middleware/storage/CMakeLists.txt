set(_im_storage_sources
    "${CMAKE_CURRENT_LIST_DIR}/im_storage_block_device.c")

if(CONFIG_STORAGE_PARTITION)
    list(APPEND _im_storage_sources
        "${CMAKE_CURRENT_LIST_DIR}/partition/im_storage_partition_map.c"
        "${CMAKE_CURRENT_LIST_DIR}/partition/im_storage_partition_parse_mbr_gpt.c"
        "${CMAKE_CURRENT_LIST_DIR}/partition/im_storage_partition_publish.c")
endif()

set(_im_storage_include_dirs
    "${CMAKE_CURRENT_LIST_DIR}/include")

imde_component_register(NAME im_storage
    SRCS ${_im_storage_sources}
    INCLUDE_DIRS ${_im_storage_include_dirs})
imde_component_register_v0(NAME im_storage
    SRCS ${_im_storage_sources}
    INCLUDE_DIRS ${_im_storage_include_dirs})
