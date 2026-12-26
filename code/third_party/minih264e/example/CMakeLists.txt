if(NOT TARGET imde_tp_minih264e_v1 OR NOT CONFIG_MIDDLEWARE_MSC OR
   NOT CONFIG_BSP_BOARD OR
   NOT CONFIG_DFS_ELMFAT OR
   NOT CONFIG_OS_BACKEND_FREERTOS)
    message(FATAL_ERROR
        "Use code/third_party/minih264e/example/minih264e_example_defconfig and a BSP providing board_msc_register_devices() for the minih264e SD-card example")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/minih264_copy_i_encode_example.c")
target_link_libraries(${SDK_FIRMWARE_TARGET} PRIVATE
    imde_tp_minih264e_v1 imde_dfs_v1 imde_im_msc_v1)
