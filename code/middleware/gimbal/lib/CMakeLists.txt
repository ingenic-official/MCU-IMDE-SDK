set(_gimbal_package_dir "${CMAKE_CURRENT_LIST_DIR}")
get_filename_component(_imc_default
    "${SDK_ROOT}/../../../imcp/proj/algorithm/imc" ABSOLUTE)
set(GIMBAL_IMC_DIR "${_imc_default}" CACHE PATH "Shared IMC source directory")

if(NOT EXISTS "${GIMBAL_IMC_DIR}/src/imcp_pwmc_curr.c")
    return()
endif()

add_library(gimbal_algorithm_objects OBJECT EXCLUDE_FROM_ALL
    "${GIMBAL_IMC_DIR}/src/imcp_math.c"
    "${GIMBAL_IMC_DIR}/src/imcp_pid.c"
    "${GIMBAL_IMC_DIR}/src/imcp_pwmc_curr.c")
target_include_directories(gimbal_algorithm_objects PRIVATE "${GIMBAL_IMC_DIR}/include")
target_link_libraries(gimbal_algorithm_objects PRIVATE imde_flags_v1)

# Keep the firmware's IMC entry points and their transitive dependencies.
set(_gimbal_algorithm_api
    IMCP_InvPark_Q15
    IMCP_PWMC_UpdateSVM
    IMCP_PID_HandleInit
    IMCP_PI_Controller)
set(_gimbal_algorithm_roots)
set(_gimbal_algorithm_exports)
foreach(_symbol IN LISTS _gimbal_algorithm_api)
    list(APPEND _gimbal_algorithm_roots "-Wl,-u,${_symbol}")
    list(APPEND _gimbal_algorithm_exports "--keep-global-symbol=${_symbol}")
endforeach()

set(_gimbal_algorithm_dir "${CMAKE_CURRENT_BINARY_DIR}/lib/motor_control")
set(_gimbal_algorithm_object "${_gimbal_algorithm_dir}/gimbal_algorithm.o")
add_custom_command(OUTPUT "${_gimbal_algorithm_object}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_gimbal_algorithm_dir}"
    COMMAND "${CMAKE_C_COMPILER}" "-march=${SDK_TARGET_MARCH}" "-mabi=${SDK_TARGET_MABI}"
        -nostdlib -r -Wl,--gc-sections ${_gimbal_algorithm_roots}
        -o "${_gimbal_algorithm_dir}/gimbal_algorithm_unstripped.o" $<TARGET_OBJECTS:gimbal_algorithm_objects>
    COMMAND "${CMAKE_OBJCOPY}" --strip-debug ${_gimbal_algorithm_exports}
        "${_gimbal_algorithm_dir}/gimbal_algorithm_unstripped.o" "${_gimbal_algorithm_object}"
    DEPENDS gimbal_algorithm_objects $<TARGET_OBJECTS:gimbal_algorithm_objects>
    BYPRODUCTS "${_gimbal_algorithm_dir}/gimbal_algorithm_unstripped.o"
    COMMAND_EXPAND_LISTS
    VERBATIM)

set_source_files_properties("${_gimbal_algorithm_object}" PROPERTIES
    GENERATED TRUE EXTERNAL_OBJECT TRUE)
add_library(gimbal_algorithm_build STATIC EXCLUDE_FROM_ALL "${_gimbal_algorithm_object}")
set_target_properties(gimbal_algorithm_build PROPERTIES
    LINKER_LANGUAGE C
    OUTPUT_NAME imc
    ARCHIVE_OUTPUT_DIRECTORY "${_gimbal_algorithm_dir}")

set(_gimbal_package_headers
    "${GIMBAL_IMC_DIR}/include/imcp_iqmath.h"
    "${GIMBAL_IMC_DIR}/include/imcp_math.h"
    "${GIMBAL_IMC_DIR}/include/imcp_pid.h"
    "${GIMBAL_IMC_DIR}/include/imcp_pwmc_curr.h"
    "${GIMBAL_IMC_DIR}/include/imcp_types.h")
add_custom_target(gimbal_algorithm_package
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "${_gimbal_package_dir}/include"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        ${_gimbal_package_headers} "${_gimbal_package_dir}/include"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:gimbal_algorithm_build>" "${_gimbal_package_dir}/libimc.a"
    DEPENDS gimbal_algorithm_build ${_gimbal_package_headers}
    VERBATIM)
