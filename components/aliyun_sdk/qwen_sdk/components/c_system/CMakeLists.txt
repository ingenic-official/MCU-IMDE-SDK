
# 添加源文件
list(APPEND C_SYSTEM_SRC_FILES 
    util_msg.c
)

# 编译静态库
add_library(c_system STATIC ${C_SYSTEM_SRC_FILES})

# 添加头文件路径
target_include_directories(c_system PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_system PUBLIC
    qwen_sdk
)