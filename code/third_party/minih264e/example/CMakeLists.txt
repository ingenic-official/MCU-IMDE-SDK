if(NOT TARGET imde_tp_minih264e_v1 OR NOT CONFIG_MIDDLEWARE_MSC OR
   NOT CONFIG_BOARD_G32S107_EVB OR
   NOT CONFIG_DFS_ELMFAT OR
   NOT CONFIG_OS_BACKEND_FREERTOS)
    message(FATAL_ERROR
        "Use g32s107_v1_minih264e_defconfig for the minih264e SD-card example")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/minih264_copy_i_encode_example.c")
target_link_libraries(${SDK_FIRMWARE_TARGET} PRIVATE
    imde_tp_minih264e_v1 imde_dfs_v1 imde_im_msc_v1)
