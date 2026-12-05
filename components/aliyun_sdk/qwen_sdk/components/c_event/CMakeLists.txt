
# 添加源文件
list(APPEND C_EVENT_SRC_FILES
    c_event.c
)

add_library(c_event STATIC ${C_EVENT_SRC_FILES})

# 添加头文件路径
target_include_directories(c_event PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_event PUBLIC
    c_system
)
