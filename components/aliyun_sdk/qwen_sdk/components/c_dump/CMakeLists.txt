
# 添加源文件
list(APPEND C_DUMP_SRC_FILES
    c_dump_audio.c
    util_data_dump.c
)

add_library(c_dump STATIC ${C_DUMP_SRC_FILES})

# 添加头文件路径
target_include_directories(c_dump PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_dump PUBLIC
    c_system
)
