cmake_minimum_required(VERSION 3.10)

set(LIB_DIR "${CMAKE_SOURCE_DIR}/libs")
file(GLOB SRC_FILE "${CMAKE_SOURCE_DIR}/*.c")

# 列出所有静态库
file(GLOB ALL_LIBS_PATH "${LIB_DIR}/lib*.a")

foreach(lib ${ALL_LIBS_PATH})
    # 取文件名（不含前缀和后缀）
    get_filename_component(name "${lib}" NAME_WE)
    # 去除以 "lib" 开头的部分
    string(REGEX REPLACE "^lib" "" name "${name}")
    list(APPEND ALL_LIBS ${name})
endforeach()

list(REMOVE_ITEM ALL_LIBS "c_license")
# 使用license模式，如果不使用注释掉下一行配置
# list(APPEND FORCE_LIBS "SHELL:-Wl,-force_load,${LIB_DIR}/libc_license.a")

# 列出需要强制加载的 cmd 库
foreach(lib IN LISTS ALL_LIBS)
    if(lib MATCHES "^c_mmi_cmd")
        list(REMOVE_ITEM ALL_LIBS "${lib}")
        list(APPEND FORCE_LIBS "SHELL:-Wl,-force_load,${LIB_DIR}/lib${lib}.a")
    endif()
endforeach()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})

# 编译可执行文件
add_executable(macos ${SRC_FILE})

message(WARNING "ALL_LIBS ${ALL_LIBS}")
message(WARNING "FORCE_LIBS ${FORCE_LIBS}")
# 链接
# target_link_options(macos PRIVATE -Wl,-map,output.map)
target_link_directories(macos PRIVATE libs)
target_link_options(macos PRIVATE
    ${FORCE_LIBS}        # 强制加载的库
)
target_link_libraries(macos PRIVATE
    ${ALL_LIBS}             # 普通静态库
    "-framework AudioToolbox"
    "-framework CoreGraphics"
    "-framework AVFoundation"
    "-framework AppKit"
    "-framework CoreImage"
    "-framework CoreVideo"
    "-framework CoreMedia"
    "-framework Foundation"
)

