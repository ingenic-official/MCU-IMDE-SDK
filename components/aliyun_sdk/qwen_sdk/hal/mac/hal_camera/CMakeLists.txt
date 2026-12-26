# 设置 CMake 最低版本要求和项目信息
cmake_minimum_required(VERSION 3.12)
project(CameraLibrary LANGUAGES C OBJC)

# --- 构建静态库 (hal_camera_lib) ---
# 添加静态库目标，源文件为 photo.m
add_library(hal_camera_lib STATIC photo.m)

# 为库设置编译选项，启用 ARC (Automatic Reference Counting)
target_compile_options(hal_camera_lib PRIVATE -fobjc-arc)

# 将当前目录设为公共头文件搜索路径，以便链接此库的目标能找到 photo.h
target_include_directories(hal_camera_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# 链接库所需要的所有 macOS 框架。
# PUBLIC 属性确保任何链接此库的目标也会自动链接这些框架 <sub index="2" url="https://cmake.org/cmake/help/latest/command/target_link_libraries.html" title="target_link_libraries &mdash; CMake 4.1.0-rc2 Documentation" snippet="Object Libraries may be used as the &lt;target&gt; (first) argumentof target_link_libraries to specify dependencies of their sourceson other libraries.  For example, the codeadd_library(A SHARED a.c)target_compile_definitions(A PUBLIC A)add_library(obj OBJECT obj.c)target_compile_definitions(obj PUBLIC OBJ)target_link_libraries(obj PUBLIC A)"></sub>。
target_link_libraries(hal_camera_lib PUBLIC
    "-framework AVFoundation"
    "-framework AppKit"
    "-framework CoreImage"
    "-framework CoreVideo"
    "-framework CoreMedia"
    "-framework Foundation"
)

# 为链接此库的目标程序设置必要的链接器选项。
# INTERFACE 属性将这些选项作为使用要求附加到库上，而不是应用在库本身。
# 任何链接 hal_camera_lib 的可执行文件在链接时都会自动应用这些选项。
target_link_options(hal_camera_lib INTERFACE
    -ObjC
    "-Wl,-sectcreate,__TEXT,__info_plist,${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
)
