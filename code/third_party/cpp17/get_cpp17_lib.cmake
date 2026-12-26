if("${CMAKE_SCRIPT_MODE_FILE}" STREQUAL "${CMAKE_CURRENT_LIST_FILE}")
    cmake_minimum_required(VERSION 3.20)
endif()

function(imde_cpp17_prepare_lib march mabi expected_multilib output_var)
    set(_arch "-march=${march}" "-mabi=${mabi}")
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" ${_arch} -print-multi-directory
        RESULT_VARIABLE _result
        OUTPUT_VARIABLE _multilib
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(CMAKE_HOST_WIN32)
        string(REPLACE "\\" "/" _multilib "${_multilib}")
    endif()
    if(NOT _result STREQUAL "0" OR NOT _multilib STREQUAL expected_multilib)
        message(FATAL_ERROR
            "C++17 requires the ${expected_multilib} multilib for ${march}/${mabi}; "
            "${CMAKE_CXX_COMPILER} selected '${_multilib}'.")
    endif()

    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" ${_arch} -print-file-name=libstdc++.a
        RESULT_VARIABLE _result
        OUTPUT_VARIABLE _archive
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(CMAKE_HOST_WIN32)
        string(REPLACE "\\" "/" _archive "${_archive}")
    endif()
    if(NOT _result STREQUAL "0" OR NOT IS_ABSOLUTE "${_archive}" OR NOT EXISTS "${_archive}")
        message(FATAL_ERROR
            "No libstdc++.a for ${march}/${mabi} in ${CMAKE_CXX_COMPILER}. "
            "Run `imde setup-toolchain` to install the G32S10 C/C++ toolchain.")
    endif()
    get_filename_component(_archive "${_archive}" REALPATH)

    # Separate different toolchain releases even if they use the same multilib name.
    file(SHA256 "${_archive}" _hash)
    set(_cache_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/runtime/${_multilib}/${_hash}")
    set(_cached "${_cache_dir}/libstdc++.a")
    file(LOCK "${_cache_dir}/.prepare.lock" GUARD FUNCTION TIMEOUT 30)
    if(NOT EXISTS "${_cached}")
        message(STATUS "Preparing C++17 ${_multilib}: ${_cached}")
    endif()
    # Keep the cached file's timestamp on a cache hit and track the input for regeneration.
    configure_file("${_archive}" "${_cached}" COPYONLY)
    if(NOT CMAKE_SCRIPT_MODE_FILE)
        # Recreate a deleted cache entry even when running the build directly.
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_cached}")
    endif()
    set(${output_var} "${_cached}" PARENT_SCOPE)
endfunction()

# With cmake -P, prepare the standard libraries for all supported G32S10 images.
if("${CMAKE_SCRIPT_MODE_FILE}" STREQUAL "${CMAKE_CURRENT_LIST_FILE}")
    set(CONFIG_THIRD_PARTY_CPP17 ON)
    include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/toolchains/riscv32-unknown-elf.cmake")
    imde_cpp17_prepare_lib(rv32imc ilp32 "rv32imc/ilp32" _stdlib)
    imde_cpp17_prepare_lib(rv32imac ilp32 "rv32imac/ilp32" _stdlib)
    imde_cpp17_prepare_lib(rv32imafc ilp32f "rv32imafc/ilp32f" _stdlib)
endif()
