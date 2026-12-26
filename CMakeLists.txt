cmake_minimum_required(VERSION 3.24)

set(SDK_PROJECT_NAME "main")
set(SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT DEFINED SDK_DOT_CONFIG)
    set(SDK_DOT_CONFIG "${SDK_ROOT}/.config")
endif()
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

if((NOT DEFINED SDK_APP_DIR OR SDK_APP_DIR STREQUAL "") AND CONFIG_APP_GIMBAL)
    set(SDK_APP_DIR "app/app_gimbal")
endif()

sdk_resolve_config_file(SDK_SELECTED_TOOLCHAIN_FILE
    CONFIG_SDK_CMAKE_TOOLCHAIN_FILE
    "CMake toolchain file")
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${SDK_SELECTED_TOOLCHAIN_FILE}" CACHE FILEPATH "Toolchain file selected by Kconfig")
endif()

set(_sdk_languages C ASM)
if(CONFIG_THIRD_PARTY_CPP17)
    if(CONFIG_OS_FREERTOS_USE_HEAP4)
        message(FATAL_ERROR
            "CONFIG_THIRD_PARTY_CPP17 requires the SDK newlib heap. "
            "Disable CONFIG_OS_FREERTOS_USE_HEAP4 before enabling C++17.")
    endif()
    list(APPEND _sdk_languages CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()
project(${SDK_PROJECT_NAME} LANGUAGES ${_sdk_languages})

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
