target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/init.c"
    "${CMAKE_CURRENT_LIST_DIR}/main.c")

# The application directory must also be included on the V0 path: the
# application CMakeLists sets SDK_V0_APP_SOURCE (the application's own V0
# entry, e.g. mcu_example.c), and only when it has been included does the
# sdk_target_replace_source() call in common.cmake replace this directory's
# main.c. In a combined build (V0+V1) core_v1 already includes it, so do not
# include it twice.
if(NOT CONFIG_BUILD_CORE_V1 AND DEFINED SDK_APP_DIR AND NOT "${SDK_APP_DIR}" STREQUAL "")
    set(_sdk_v0_app_dir "${SDK_APP_DIR}")
    if(NOT IS_ABSOLUTE "${_sdk_v0_app_dir}")
        set(_sdk_v0_app_dir "${SDK_ROOT}/${_sdk_v0_app_dir}")
    endif()
    get_filename_component(_sdk_v0_app_dir "${_sdk_v0_app_dir}" ABSOLUTE)

    if(NOT EXISTS "${_sdk_v0_app_dir}/CMakeLists.txt")
        message(FATAL_ERROR
            "SDK_APP_DIR does not contain CMakeLists.txt: ${_sdk_v0_app_dir}")
    endif()

    message(STATUS "SDK V0 application dir: ${_sdk_v0_app_dir}")
    include("${_sdk_v0_app_dir}/CMakeLists.txt")
endif()
