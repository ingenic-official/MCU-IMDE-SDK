set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv32)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT
    "$ENV{RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}"
    CACHE PATH
    "Root directory of the riscv32-unknown-elf toolchain")

get_filename_component(_riscv32_unknown_elf_repo_root
    "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

if(NOT RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT)
    set(_riscv32_unknown_elf_gcc "riscv32-unknown-elf-gcc")
    if(CMAKE_HOST_WIN32)
        string(APPEND _riscv32_unknown_elf_gcc ".exe")
    endif()
    file(GLOB _riscv32_unknown_elf_root_candidates
        LIST_DIRECTORIES true
        "${_riscv32_unknown_elf_repo_root}/tools/toolchains/*")
    list(SORT _riscv32_unknown_elf_root_candidates)
    foreach(_riscv32_unknown_elf_root_candidate
            IN LISTS _riscv32_unknown_elf_root_candidates)
        if(EXISTS "${_riscv32_unknown_elf_root_candidate}/bin/${_riscv32_unknown_elf_gcc}")
            set(RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT
                "${_riscv32_unknown_elf_root_candidate}"
                CACHE PATH
                "Root directory of the riscv32-unknown-elf toolchain"
                FORCE)
            break()
        endif()
    endforeach()
endif()

# Ensure try_compile checks inherit the selected toolchain root.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES
    RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT)

if(RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT)
    get_filename_component(RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT
        "${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}" ABSOLUTE)
    set(RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT
        "${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}"
        CACHE PATH
        "Root directory of the riscv32-unknown-elf toolchain"
        FORCE)

    # The bundled Windows toolchain keeps runtime DLLs in its top-level bin
    # directory while GCC invokes tools from the target sysroot bin directory.
    # Put the top-level bin directory on PATH for compiler and try_compile
    # child processes.
    if(CMAKE_HOST_WIN32)
        set(ENV{PATH}
            "${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}/bin;$ENV{PATH}")
    else()
        set(ENV{PATH}
            "${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}/bin:$ENV{PATH}")
    endif()
endif()

set(_riscv32_unknown_elf_toolchain_hints "")
if(RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT)
    list(APPEND _riscv32_unknown_elf_toolchain_hints
        "${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}"
        "${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT}/bin")
endif()

find_program(CMAKE_C_COMPILER
    NAMES riscv32-unknown-elf-gcc
    HINTS ${_riscv32_unknown_elf_toolchain_hints}
    REQUIRED)

if(CONFIG_THIRD_PARTY_CPP17)
    get_filename_component(_riscv32_unknown_elf_compiler_dir
        "${CMAKE_C_COMPILER}" DIRECTORY)
    find_program(CMAKE_CXX_COMPILER
        NAMES riscv32-unknown-elf-g++
        PATHS "${_riscv32_unknown_elf_compiler_dir}"
        NO_DEFAULT_PATH)
    if(NOT CMAKE_CXX_COMPILER)
        message(FATAL_ERROR
            "CONFIG_THIRD_PARTY_CPP17 requires riscv32-unknown-elf-g++ alongside "
            "${CMAKE_C_COMPILER}. Install the G32S10 C/C++ toolchain.")
    endif()
endif()

find_program(CMAKE_ASM_COMPILER
    NAMES riscv32-unknown-elf-gcc
    HINTS ${_riscv32_unknown_elf_toolchain_hints}
    REQUIRED)

find_program(CMAKE_AR
    NAMES riscv32-unknown-elf-ar
    HINTS ${_riscv32_unknown_elf_toolchain_hints})

find_program(CMAKE_RANLIB
    NAMES riscv32-unknown-elf-ranlib
    HINTS ${_riscv32_unknown_elf_toolchain_hints})

find_program(CMAKE_OBJCOPY
    NAMES riscv32-unknown-elf-objcopy
    HINTS ${_riscv32_unknown_elf_toolchain_hints}
    REQUIRED)

find_program(CMAKE_OBJDUMP
    NAMES riscv32-unknown-elf-objdump
    HINTS ${_riscv32_unknown_elf_toolchain_hints}
    REQUIRED)

find_program(CMAKE_SIZE
    NAMES riscv32-unknown-elf-size
    HINTS ${_riscv32_unknown_elf_toolchain_hints}
    REQUIRED)
