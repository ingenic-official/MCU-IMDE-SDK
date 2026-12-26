
# visual 组件
list(APPEND C_VISUAL_SRC_FILES
    c_visual.c
    util_double_buffer.c
)
add_library(c_visual STATIC ${C_VISUAL_SRC_FILES})
target_include_directories(c_visual PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${QWEN_SDK_PATH}/../../mbedtls/mbedtls_code/include
)
target_link_libraries(c_visual PUBLIC
    qwen_sdk
    c_camera
)
