
# 添加源文件
list(APPEND C_CAMERA_SRC_FILES
    c_camera.c
)

add_library(c_camera STATIC ${C_CAMERA_SRC_FILES})

# 添加头文件路径
target_include_directories(c_camera PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_camera PUBLIC
    c_system
    c_visual
)
