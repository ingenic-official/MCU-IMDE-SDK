cmake_minimum_required(VERSION 3.20)

set(SDK_PROJECT_NAME "main")
set(SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(SDK_DOT_CONFIG "${SDK_ROOT}/.config")
set(SDK_SYNC_CONFIG_SCRIPT "${SDK_ROOT}/tools/imde/config/sync_config.py")
set(SDK_GENERATED_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/config")
set(SDK_GENERATED_CONFIG_HEADER "${SDK_GENERATED_CONFIG_DIR}/sdk_config.h")
set(SDK_GENERATED_CONFIG_CMAKE "${SDK_GENERATED_CONFIG_DIR}/sdk_config.cmake")
set(SDK_GENERATED_CONFIG_V0_DIR "${SDK_GENERATED_CONFIG_DIR}/v0")
set(SDK_GENERATED_CONFIG_V1_DIR "${SDK_GENERATED_CONFIG_DIR}/v1")

function(sdk_resolve_config_file output_variable config_variable description)
    if(NOT DEFINED ${config_variable} OR "${${config_variable}}" STREQUAL "")
        message(FATAL_ERROR
            "${config_variable} is not set in ${SDK_DOT_CONFIG}. Run "
            "`python3 tools/imde/imde.py use-defconfig <defconfig>` or "
            "menuconfig before configuring CMake.")
    endif()

    set(_resolved_path "${${config_variable}}")
    if(NOT IS_ABSOLUTE "${_resolved_path}")
        set(_resolved_path "${SDK_ROOT}/${_resolved_path}")
    endif()
    get_filename_component(_resolved_path "${_resolved_path}" ABSOLUTE)

    if(NOT EXISTS "${_resolved_path}")
        message(FATAL_ERROR
            "Kconfig selected a missing ${description}: "
            "${${_resolved_path}}")
    endif()

    set(${output_variable} "${_resolved_path}" PARENT_SCOPE)
endfunction()

function(sdk_track_configure_dependencies)
    # CMake tracks files read through include() automatically. IMDE refreshes
    # the generated config before configure/build, so only track its inputs.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${SDK_DOT_CONFIG}"
        "${SDK_GENERATED_CONFIG_CMAKE}")
endfunction()

if(NOT EXISTS "${SDK_GENERATED_CONFIG_CMAKE}")
    message(FATAL_ERROR "Missing generated config. Run `imde configure` first.")
endif()

include("${SDK_GENERATED_CONFIG_CMAKE}")

sdk_resolve_config_file(SDK_SELECTED_TOOLCHAIN_FILE
    CONFIG_SDK_CMAKE_TOOLCHAIN_FILE
    "CMake toolchain file")
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${SDK_SELECTED_TOOLCHAIN_FILE}" CACHE FILEPATH "Toolchain file selected by Kconfig")
endif()

project(${SDK_PROJECT_NAME} LANGUAGES C ASM)

# Resolve the host Python 3 used by build-time codegen scripts (prefers the
# developer's own interpreter, falls back to the bundled one). Must run before
# the target file (common.cmake) is included, which references Python3_EXECUTABLE.
include("${SDK_ROOT}/cmake/host_python.cmake")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

sdk_track_configure_dependencies()
sdk_resolve_config_file(SDK_TARGET_CMAKE_FILE
    CONFIG_SDK_TARGET_CMAKE_FILE
    "CMake target file")
include("${SDK_TARGET_CMAKE_FILE}")
