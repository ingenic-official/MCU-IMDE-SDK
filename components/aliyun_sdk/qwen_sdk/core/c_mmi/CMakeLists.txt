
# 添加源文件
list(APPEND MMI_SRC_FILES
    c_mmi_config.c
    c_mmi_msg.c
    c_mmi_ringbuffer.c
    c_mmi_storage.c
    
    c_mmi.c

    c_utils/util_list.c
    c_utils/util_log.c
    c_utils/util_ringbuffer.c
    c_utils/util_string.c
    c_utils/util_type_trans.c

    # c_agent2device
    # c_mmi_cmd
    # c_visual
    # c_wy_music

    interface_before_v110.c
)

if (CONFIG_PLATFORM_AIW626X)
    list(REMOVE_ITEM MMI_SRC_FILES
        c_mmi_storage.c
    )
    list(APPEND MMI_SRC_FILES
        c_mmi_storage_license.c
    )
endif()

add_library(qwen_sdk STATIC ${MMI_SRC_FILES})
add_library(c_no_license STATIC c_mmi_license_dummy.c)

# 添加头文件路径
target_include_directories(qwen_sdk PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    c_utils

    # c_agent2device
    # c_mmi_cmd
    # c_visual
    # c_wy_music

    ${QWEN_SDK_PATH}/core/c_license

    # 添加 hal 头文件
    ${QWEN_SDK_PATH}/hal/include
)

target_link_libraries(qwen_sdk PUBLIC
    c_mmi_cmd

    cjson
)

target_link_libraries(c_no_license PUBLIC
    qwen_sdk
)

add_subdirectory(c_agent)
# 添加 c_mmi_cmd 模块
add_subdirectory(c_mmi_cmd)
add_subdirectory(c_visual)
