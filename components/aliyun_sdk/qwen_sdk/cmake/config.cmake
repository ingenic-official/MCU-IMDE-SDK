
# 如果没有在 make 指令中指定编译平台，需要在此处配置对应的芯片平台
message(STATUS "PLATFORM:[${PLATFORM}]")
string(TOUPPER "${PLATFORM}" PLATFORM_UPPER)

# license模式
# set(CONFIG_LICENSE_ENABLE 1)
# 视觉模块配置
if("${PLATFORM}" STREQUAL "mac")
    set(CONFIG_VISUAL_ENABLE 1)
endif()

# 生成配置相关宏定义
if (QWEN_SDK_VERSION)
    math(EXPR QWEN_SDK_VERSION_VALUE "${QWEN_SDK_VERSION_MAJOR}*0x10000+${QWEN_SDK_VERSION_MINOR}*0x100+${QWEN_SDK_VERSION_PATCH}")
    add_compile_options(
        -DQWEN_SDK_VERSION="${QWEN_SDK_VERSION}"
        -DQWEN_SDK_VERSION_VALUE=${QWEN_SDK_VERSION_VALUE}
    )
    message(STATUS "QWEN_SDK_VERSION: ${QWEN_SDK_VERSION}")
    message(STATUS "QWEN_SDK_VERSION_VALUE: ${QWEN_SDK_VERSION_VALUE}")
endif()
if (GIT_COMMIT_ID)
    add_compile_options(-DGIT_COMMIT_ID="${GIT_COMMIT_ID}")
else()
    add_compile_options(-DGIT_COMMIT_ID="no git")
endif()
if (TIMESTAMP)
    add_compile_options(-DTIMESTAMP="${TIMESTAMP}")
endif()
add_compile_options(
    -DCONFIG_PLATFORM_${PLATFORM_UPPER}=1
)
execute_process(
    COMMAND whoami
    OUTPUT_VARIABLE USERNAME
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
add_definitions(-DUSERNAME="${USERNAME}")

if ("${PACKAGE_MODE}" STREQUAL "0")
    if("${PLATFORM}" STREQUAL "mac")
        # 内存监测工具
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fsanitize=address")
    endif()
elseif( "${PACKAGE_MODE}" STREQUAL "test" )
    if("${PLATFORM}" STREQUAL "mac")
        add_compile_options(-DCONFIG_MAC_TEST=1)
    endif()
else()
    add_compile_options(-DCONFIG_SDK_RELEASE=1)
endif()

if (CONFIG_LICENSE_ENABLE)
    add_compile_options(-DCONFIG_LICENSE_ENABLE=1)
endif()

if (CONFIG_VISUAL_ENABLE)
    add_compile_options(-DCONFIG_VISUAL_ENABLE=1)
endif()

# add_compile_options(-DCONFIG_ENV_PRE=1)

message(STATUS "CONFIG_SDK_RELEASE:[${CONFIG_SDK_RELEASE}]")
