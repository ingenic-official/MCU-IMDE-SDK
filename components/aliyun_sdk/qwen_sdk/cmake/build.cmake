
# 加载并编译各模块
#add_subdirectory(${QWEN_SDK_PATH}/application)
add_subdirectory(${QWEN_SDK_PATH}/components)
add_subdirectory(${QWEN_SDK_PATH}/core)
add_subdirectory(${QWEN_SDK_PATH}/hal/dummy)
add_subdirectory(${QWEN_SDK_PATH}/third_party/cJSON)
add_subdirectory(${QWEN_SDK_PATH}/third_party/tinycrypt)

# 开始配置应用编译资源
# 加载基础配置
# include(${QWEN_SDK_PATH}/cmake/cmake_base.cmake)
# # 加载 platform 配置
# include(${QWEN_SDK_PATH}/cmake/cmake_${PLATFORM}.cmake)

# 仅 mac 平台，构建 macos 可执行文件
if("${PLATFORM}" STREQUAL "mac")
    if(NOT EXISTS ${CMAKE_BINARY_DIR}/third_party/mbedtls/library/libmbedtls.a)
        add_subdirectory(${QWEN_SDK_PATH}/third_party/mbedtls)
    endif()

    add_executable(macos ${QWEN_SDK_PATH}/application/mac/main.c)
    target_link_options(macos PRIVATE -Wl,-map,output.map)
    target_link_directories(macos PRIVATE
        ${CMAKE_BINARY_DIR}/third_party/mbedtls/library
        ${CMAKE_BINARY_DIR}/third_party/mbedtls/3rdparty/everest
        ${CMAKE_BINARY_DIR}/third_party/mbedtls/3rdparty/p256-m
    )
    target_include_directories(macos PRIVATE ${APP_INCLUDE_DIRS})
    target_link_libraries(macos PRIVATE ${APP_LINK_LIBS})
endif()
