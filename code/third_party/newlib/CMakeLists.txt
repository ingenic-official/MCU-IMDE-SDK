# The SDK uses its bundled newlib 4.6.0 instead of the C library in the
# cross-toolchain's target sysroot. Keep the prebuilt archives split by
# multilib so each image links objects built for its own ISA and ABI.

if(COMMAND imde_newlib_libraries_for_context)
    return()
endif()

set(SDK_NEWLIB_ROOT "${CMAKE_CURRENT_LIST_DIR}")
set(SDK_NEWLIB_INCLUDE_DIR "${SDK_NEWLIB_ROOT}/include")
set(SDK_NEWLIB_NANO_INCLUDE_DIR "${SDK_NEWLIB_INCLUDE_DIR}/nano")

if(NOT EXISTS "${SDK_NEWLIB_INCLUDE_DIR}/_newlib_version.h" OR
   NOT EXISTS "${SDK_NEWLIB_INCLUDE_DIR}/stdio.h" OR
   NOT EXISTS "${SDK_NEWLIB_NANO_INCLUDE_DIR}/newlib.h")
    message(FATAL_ERROR
        "Bundled newlib headers are incomplete under "
        "${SDK_NEWLIB_ROOT}")
endif()

function(imde_newlib_multilib_for_context ctx output_var)
    if("${ctx}" STREQUAL "v0")
        set(_multilib "rv32imc/ilp32")
    elseif("${SDK_TARGET_MARCH}" MATCHES "^rv32imafc")
        set(_multilib "rv32imafc/ilp32f")
    elseif("${SDK_TARGET_MARCH}" MATCHES "^rv32imac(_xingenicaie)?$")
        set(_multilib "rv32imac/ilp32")
    else()
        message(FATAL_ERROR
            "No bundled newlib libraries for image ${ctx} with "
            "march=${SDK_TARGET_MARCH}, mabi=${SDK_TARGET_MABI}")
    endif()

    set(${output_var} "${_multilib}" PARENT_SCOPE)
endfunction()

function(imde_newlib_libraries_for_context ctx output_var)
    imde_newlib_multilib_for_context("${ctx}" _multilib)
    set(_libroot "${SDK_ROOT}/code/third_party/newlib/lib")
    if("${ctx}" STREQUAL "v0")
        set(_libdir "${_libroot}/${_multilib}/nano")
    else()
        set(_libdir "${_libroot}/${_multilib}")
    endif()
    set(_libs "${_libdir}/libc.a" "${_libdir}/libm.a")

    foreach(_lib IN LISTS _libs)
        if(NOT EXISTS "${_lib}")
            message(FATAL_ERROR
                "Bundled newlib library is missing: ${_lib}")
        endif()
    endforeach()

    set(${output_var} "${_libs}" PARENT_SCOPE)
endfunction()
