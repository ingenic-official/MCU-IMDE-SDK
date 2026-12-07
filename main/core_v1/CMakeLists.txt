target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/init.c")

if(DEFINED SDK_APP_DIR AND NOT "${SDK_APP_DIR}" STREQUAL "")
    set(_sdk_app_dir "${SDK_APP_DIR}")
    if(NOT IS_ABSOLUTE "${_sdk_app_dir}")
        set(_sdk_app_dir "${SDK_ROOT}/${_sdk_app_dir}")
    endif()
    get_filename_component(_sdk_app_dir "${_sdk_app_dir}" ABSOLUTE)

    if(NOT EXISTS "${_sdk_app_dir}/CMakeLists.txt")
        message(FATAL_ERROR
            "SDK_APP_DIR does not contain CMakeLists.txt: ${_sdk_app_dir}")
    endif()

    message(STATUS "SDK application: ${_sdk_app_dir}")
    include("${_sdk_app_dir}/CMakeLists.txt")
else()
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/main.c")
endif()
