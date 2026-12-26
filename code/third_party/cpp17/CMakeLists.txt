include("${CMAKE_CURRENT_LIST_DIR}/get_cpp17_lib.cmake")

function(imde_cpp17_register_context context march mabi)
    imde_newlib_multilib_for_context("${context}" _expected_multilib)
    imde_cpp17_prepare_lib("${march}" "${mabi}" "${_expected_multilib}" _stdlib)
    set(_runtime
        NAME cpp17
        SRCS "${SDK_ROOT}/code/third_party/cpp17/init.c"
        INCLUDE_DIRS "${SDK_ROOT}/code/third_party/cpp17/include"
        LIBS "${_stdlib}")
    if(context STREQUAL "v0")
        imde_component_register_v0(${_runtime})
    else()
        imde_component_register(${_runtime})
    endif()
    target_link_options(imde_cpp17_${context} INTERFACE
        "LINKER:--wrap=__cxa_throw"
        "LINKER:--wrap=__cxa_rethrow")
endfunction()

function(imde_cpp17_register)
    __imde_compute_contexts()
    if(IMDE_V1_CONTEXT)
        imde_cpp17_register_context(v1 "${SDK_TARGET_MARCH}" "${SDK_TARGET_MABI}")
    endif()
    if(IMDE_V0_CONTEXT OR IMDE_V0_SECONDARY)
        imde_cpp17_register_context(v0 rv32imc ilp32)
    endif()
endfunction()
