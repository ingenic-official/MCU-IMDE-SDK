set(CMAKE_SYSTEM_NAME Generic)
# 仅构建静态库
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# 工具路径设置
#set(TOOLCHAIN_DIR ${CMAKE_SOURCE_DIR}/toolchain/${PLATFORM}/${TOOLCHAIN})
#set(TOOLCHAIN_DIR ${CMAKE_SOURCE_DIR}/toolchain/${PLATFORM}/riscv32-ingenic-g32s10-elf-tools-r1.0.3)
# 工具链位置
#set(TOOL_DIR ${TOOLCHAIN_DIR}/bin)

#set(CMAKE_C_COMPILER ${TOOL_DIR}/riscv32-unknown-elf-gcc)

# 直接指定编译器文件名（CMake 会从 PATH 中查找）
set(CMAKE_C_COMPILER riscv32-unknown-elf-gcc)

# 添加编译选项
add_compile_options(
    -march=rv32imafc_xingenicaie
    -fsigned-char
    -fno-tree-vectorize
    -flax-vector-conversions
    -mabi=ilp32f -Wno-abi
    -g -DDEBUG
    -fpie
    -fno-builtin
    -fomit-frame-pointer
    -Wall
    -Werror-implicit-function-declaration
    -DJZ_FREERTOS
)

add_link_options(
)
