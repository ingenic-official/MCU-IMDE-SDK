
# 添加源文件
list(APPEND C_BUTTON_SRC_FILES
    c_button.c
)

add_library(c_button STATIC ${C_BUTTON_SRC_FILES})

# 添加头文件路径
target_include_directories(c_button PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_button PUBLIC
    qwen_sdk
    c_event
)
