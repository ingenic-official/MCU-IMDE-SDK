if(CONFIG_THIRD_PARTY_MICROPYTHON)
    if(CONFIG_APPLICATION_MICROPYTHON AND
        (NOT DEFINED SDK_APP_DIR OR "${SDK_APP_DIR}" STREQUAL ""))
        message(FATAL_ERROR
            "MicroPython application is enabled but SDK_APP_DIR is not set. "
            "Run: imde -D SDK_APP_DIR=app configure")
    endif()

    set(MICROPYTHON_PACKAGE "" CACHE FILEPATH
        "Offline MicroPython ZIP or TAR.GZ package")
    set(_micropython_prepare_script
        "${CMAKE_CURRENT_LIST_DIR}/get_micropython_lib.py")
    set(_micropython_prepare_args
        --source-dir "${CMAKE_CURRENT_LIST_DIR}/micropython")
    if(NOT "${MICROPYTHON_PACKAGE}" STREQUAL "")
        list(APPEND _micropython_prepare_args
            --package "${MICROPYTHON_PACKAGE}")
    endif()

    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${_micropython_prepare_script}"
                ${_micropython_prepare_args}
        RESULT_VARIABLE _micropython_prepare_result
        OUTPUT_VARIABLE _micropython_prepare_output
        ERROR_VARIABLE _micropython_prepare_error)
    if(NOT _micropython_prepare_result EQUAL 0)
        message(FATAL_ERROR
            "MicroPython source preparation failed.\n"
            "${_micropython_prepare_output}"
            "${_micropython_prepare_error}")
    endif()
    message(STATUS "${_micropython_prepare_output}")

    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/ports/g32s10"
        "${CMAKE_CURRENT_BINARY_DIR}/micropython")
endif()
