
# agent 组件
list(APPEND C_VISUAL_SRC_FILES
    c_agent_image.c
    c_agent_visual.c
)
add_library(c_agent STATIC ${C_VISUAL_SRC_FILES})
target_include_directories(c_agent PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    # 添加第三方库头文件
    ${QWEN_SDK_PATH}/../../mbedtls/mbedtls_code/include
)
target_link_libraries(c_agent PUBLIC
    qwen_sdk
)
