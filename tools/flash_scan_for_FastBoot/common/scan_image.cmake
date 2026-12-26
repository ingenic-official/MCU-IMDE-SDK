# Scan data preparation is local to these apps. SPL selection/concatenation
# remains the SDK's defconfig-controlled pack step.
function(fastboot_scan_append_data)
    get_target_property(_mode ${SDK_FIRMWARE_TARGET} FASTBOOT_SCAN_MEDIUM)
    get_target_property(_seed ${SDK_FIRMWARE_TARGET} FASTBOOT_SCAN_SPL)
    get_target_property(_reference ${SDK_FIRMWARE_TARGET} FASTBOOT_SCAN_REFERENCE)
    get_target_property(_id ${SDK_FIRMWARE_TARGET} FASTBOOT_SCAN_JEDEC)
    get_target_property(_profile ${SDK_FIRMWARE_TARGET} FASTBOOT_SCAN_PSRAM)
    get_target_property(_tool ${SDK_FIRMWARE_TARGET} FASTBOOT_SCAN_TOOL)
    set(_reference_depends "")
    if(NOT _reference STREQUAL "-")
        list(APPEND _reference_depends "${_reference}")
    endif()
    # APPEND after the SDK has declared its packed output. The C helper checks
    # that it received exactly the configured SPL + untouched raw RTOS.
    add_custom_command(OUTPUT "${SDK_TARGET_PACKED_BIN}" APPEND
        COMMAND "${_tool}" "${_mode}" "${_seed}" "${SDK_TARGET_BIN}"
            "$<TARGET_FILE:${SDK_FIRMWARE_TARGET}>" "${SDK_TARGET_PACKED_BIN}"
            "${_reference}" "${_id}" "${_profile}"
        DEPENDS "${_tool}" "${_seed}" ${_reference_depends})
endfunction()

function(fastboot_scan_configure_image medium reference jedec profile)
    if(NOT CONFIG_FIRMWARE_PREPEND_SPL OR NOT CONFIG_SPL_BIN_FILE OR CONFIG_SECURE_IMAGE)
        message(FATAL_ERROR "Scan requires unsigned CONFIG_FIRMWARE_PREPEND_SPL=y and CONFIG_SPL_BIN_FILE")
    endif()
    get_filename_component(_seed "${CONFIG_SPL_BIN_FILE}" ABSOLUTE BASE_DIR "${SDK_ROOT}")
    if(NOT EXISTS "${_seed}")
        message(FATAL_ERROR "Scan SPL not found: ${_seed}")
    endif()
    if(reference)
        get_filename_component(reference "${reference}" ABSOLUTE BASE_DIR "${SDK_ROOT}")
        if(NOT EXISTS "${reference}")
            message(FATAL_ERROR "Scan reference RTOS not found: ${reference}")
        endif()
    else()
        set(reference "-")
    endif()
    # This is a build-host tool, so it must not use the RISC-V cross compiler.
    find_program(FASTBOOT_SCAN_HOST_CC NAMES cc gcc clang NO_CMAKE_FIND_ROOT_PATH)
    if(NOT FASTBOOT_SCAN_HOST_CC)
        message(FATAL_ERROR "Scan image preparation needs a host C compiler (cc, gcc or clang)")
    endif()
    set(_source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/scan_prepare.c")
    set(_tool "${CMAKE_BINARY_DIR}/generated/boot-scan/scan_prepare")
    if(CMAKE_HOST_WIN32)
        string(APPEND _tool ".exe")
    endif()
    add_custom_command(OUTPUT "${_tool}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/generated/boot-scan"
        COMMAND "${FASTBOOT_SCAN_HOST_CC}" -std=c99 -O2 -Wall -Wextra -Werror "${_source}" -o "${_tool}"
        DEPENDS "${_source}" VERBATIM)
    set_target_properties(${SDK_FIRMWARE_TARGET} PROPERTIES
        FASTBOOT_SCAN_MEDIUM "${medium}" FASTBOOT_SCAN_SPL "${_seed}"
        FASTBOOT_SCAN_REFERENCE "${reference}" FASTBOOT_SCAN_JEDEC "${jedec}"
        FASTBOOT_SCAN_PSRAM "${profile}" FASTBOOT_SCAN_TOOL "${_tool}")
    cmake_language(DEFER CALL fastboot_scan_append_data)
endfunction()
