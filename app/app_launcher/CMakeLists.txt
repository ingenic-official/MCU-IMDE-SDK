# Shared startup dispatcher; configuration selects MicroPython, UVC or graphical UI.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/launcher.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

# Application shell hook, only when the shell service is built.
if(CONFIG_MIDDLEWARE_SHELL)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/src/shell.c")
endif()
