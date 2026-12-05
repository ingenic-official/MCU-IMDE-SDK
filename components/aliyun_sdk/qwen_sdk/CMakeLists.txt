cmake_minimum_required(VERSION 3.10)

# 设置SDK路径
if ("${QWEN_SDK_PATH}" STREQUAL "")
    set(QWEN_SDK_PATH ${CMAKE_SOURCE_DIR})
endif ()
message(STATUS "QWEN_SDK_PATH [${QWEN_SDK_PATH}]")

if(EXISTS "${QWEN_SDK_PATH}/cmake/${PLATFORM}/toolchain.cmake")
    # 优先使用cmake目录下toolchain配置文件
    set(CMAKE_TOOLCHAIN_FILE ${QWEN_SDK_PATH}/cmake/${PLATFORM}/toolchain.cmake)
else()
    # 检查toolchain目录是否有对应平台工具链
    if (NOT EXISTS "${QWEN_SDK_PATH}/toolchain/${PLATFORM}")
        message(WARNING "❌ 工具链 [toolchain/${PLATFORM}] 不存在")
        return ()
    else()
        set(TOOLCHAIN_PATH ${QWEN_SDK_PATH}/toolchain/${PLATFORM})
    endif()

    if (NOT EXISTS "${TOOLCHAIN_PATH}/toolchain.cmake")
        # 拉取工具链
        if(EXISTS "${QWEN_SDK_PATH}/toolchain/.gitmodules")
            file(READ "${QWEN_SDK_PATH}/toolchain/.gitmodules" GITMODULES_CONTENT)
            string(FIND "${GITMODULES_CONTENT}" "path = ${PLATFORM}" FIND_RESULT)
            if(NOT ${FIND_RESULT} EQUAL -1)
                # 拉取工具链
                message(STATUS "get submodule [${PLATFORM}]")
                execute_process(COMMAND git submodule update --init --remote "${PLATFORM}" WORKING_DIRECTORY "${QWEN_SDK_PATH}/toolchain")
                set(TOOLCHAIN_PATH ${QWEN_SDK_PATH}/toolchain/${PLATFORM})
            endif()
        endif()
        if (NOT EXISTS "${TOOLCHAIN_PATH}/toolchain.cmake")
            message(WARNING "❌ 工具链拉取失败")
        endif()
    endif()

    # 检查 toolchain 是否已解压
    file(GLOB TAR_XZ_FILES "${TOOLCHAIN_PATH}/*.tar.xz")
    # 遍历每个 .tar.xz 文件
    foreach(TAR_FILE ${TAR_XZ_FILES})
        # 获取文件名（含路径）和基本名（不含扩展名）
        get_filename_component(FILE_NAME "${TAR_FILE}" NAME)          # foo.tar.xz
        string(REGEX REPLACE "\\.tar\\.xz$" "" BASE_NAME "${FILE_NAME}")  # foo
        # 解压后应存在的目录路径
        set(UNPACK_PATH "${TOOLCHAIN_PATH}/${BASE_NAME}")
        # 检查是否已存在同名目录
        if(EXISTS "${UNPACK_PATH}" AND IS_DIRECTORY "${UNPACK_PATH}")
            message(STATUS "[${TOOLCHAIN_PATH}] 目录下已存在 [${BASE_NAME}]")
        else()
            # 执行解压命令
            message(STATUS "解压工具链: [${TAR_FILE}]")
            execute_process(COMMAND ${CMAKE_COMMAND} -E tar xf "${TAR_FILE}" WORKING_DIRECTORY "${TOOLCHAIN_PATH}" RESULT_VARIABLE TAR_RESULT)
            if(NOT ${TAR_RESULT} EQUAL 0)
                message(WARNING "❌ 解压失败: ${TAR_FILE}")
                return ()
            endif()
        endif()
    endforeach()

    set(TOOLCHAIN ${BASE_NAME})
    set(CMAKE_TOOLCHAIN_FILE ${TOOLCHAIN_PATH}/toolchain.cmake)
endif()

message(STATUS "TOOLCHAIN [${TOOLCHAIN}]")
message(STATUS "CMAKE_TOOLCHAIN_FILE [${CMAKE_TOOLCHAIN_FILE}]")

project(QWEN_SDK LANGUAGES C VERSION ${QWEN_SDK_VERSION})  # 项目名称和语言（C）

# 编译配置
include(${QWEN_SDK_PATH}/cmake/config.cmake)
# 执行编译
include(${QWEN_SDK_PATH}/cmake/build.cmake)

if (CONFIG_VISUAL_ENABLE AND "${PLATFORM}" STREQUAL "mac")
    # 编译hal_camera库
    add_subdirectory(${QWEN_SDK_PATH}/hal/mac/hal_camera)
endif()
