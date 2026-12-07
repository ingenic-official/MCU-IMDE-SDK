
# 添加源文件
list(APPEND C_PROTOCOLS_SRC_FILES
    c_api_mbedtls.c
    c_ca_data.c
    c_https_task.c
    c_websocket_task.c
)

add_library(c_protocols STATIC ${C_PROTOCOLS_SRC_FILES})

# 添加头文件路径
target_include_directories(c_protocols PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${QWEN_SDK_PATH}/../../mbedtls/mbedtls_code/include
    #${QWEN_SDK_PATH}/third_party/mbedtls/include
)

target_link_libraries(c_protocols PUBLIC
    qwen_sdk
    cjson
)
