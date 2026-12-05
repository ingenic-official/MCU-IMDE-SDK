set(MICROPY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../micropython")
set(MICROPY_PORT_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(MICROPY_TARGET "imde_micropython_${SDK_TARGET_CORE_NAME}")
set(MICROPY_QSTRDEFS_PORT "${MICROPY_PORT_DIR}/qstrdefsport.h")

include("${MICROPY_DIR}/py/py.cmake")

set(MICROPY_SOURCE_PORT "${MICROPY_PORT_DIR}/micropython_port.c")
if(CONFIG_APPLICATION_MICROPYTHON)
    list(APPEND MICROPY_SOURCE_PORT "${MICROPY_PORT_DIR}/modmpctl.c")
endif()
set(MICROPY_PORT_REQUIRES common os_freertos imsis_console dfs)
if(CONFIG_DRIVER_GPIO)
    list(APPEND MICROPY_SOURCE_PORT "${MICROPY_PORT_DIR}/modgpio.c")
    list(APPEND MICROPY_PORT_REQUIRES g32s10_gpio)
endif()
if(CONFIG_MIDDLEWARE_I2C)
    list(APPEND MICROPY_SOURCE_PORT "${MICROPY_PORT_DIR}/modi2c.c")
    list(APPEND MICROPY_PORT_REQUIRES im_i2c)
endif()
if(CONFIG_IMVF)
    list(APPEND MICROPY_SOURCE_PORT "${MICROPY_PORT_DIR}/modimvf.c")
    list(APPEND MICROPY_PORT_REQUIRES imvf soc_g32s10_cache)
endif()
set(MICROPY_SOURCE_LIB
    "${MICROPY_DIR}/shared/libc/abort_.c"
    "${MICROPY_DIR}/extmod/modtime.c"
    "${MICROPY_DIR}/shared/readline/readline.c"
    "${MICROPY_DIR}/shared/runtime/sys_stdio_mphal.c"
    "${MICROPY_DIR}/shared/runtime/pyexec.c"
    "${MICROPY_DIR}/shared/runtime/stdout_helpers.c"
    "${MICROPY_DIR}/shared/timeutils/timeutils.c")
if(CONFIG_MICROPYTHON_ASYNCIO)
    list(APPEND MICROPY_SOURCE_LIB
        "${MICROPY_DIR}/extmod/modasyncio.c"
        "${MICROPY_DIR}/extmod/modselect.c")
endif()
set(MICROPY_SOURCE_QSTR
    ${MICROPY_SOURCE_PY} ${MICROPY_SOURCE_LIB} ${MICROPY_SOURCE_PORT})

imde_component_register(NAME micropython
    SRCS ${MICROPY_SOURCE_PY} ${MICROPY_SOURCE_LIB} ${MICROPY_SOURCE_PORT}
    INCLUDE_DIRS "${MICROPY_PORT_DIR}"
    PRIV_INCLUDE_DIRS "${MICROPY_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
    PRIV_REQUIRES ${MICROPY_PORT_REQUIRES})
target_compile_definitions(${MICROPY_TARGET} PRIVATE
    CONFIG_MICROPYTHON_HEAP_SIZE=${CONFIG_MICROPYTHON_HEAP_SIZE}
    CONFIG_MICROPYTHON_STACK_LIMIT=${CONFIG_MICROPYTHON_STACK_LIMIT}
    CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE=${CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE})
if(CONFIG_MICROPYTHON_ASYNCIO)
    target_compile_definitions(${MICROPY_TARGET} PRIVATE
        MICROPY_G32S10_ASYNCIO=1)
endif()
target_compile_options(${MICROPY_TARGET} PRIVATE
    -ffunction-sections -fdata-sections -fno-common)

# Adapt only the POSIX reader's errno access; upstream sources stay unchanged.
set_source_files_properties("${MICROPY_DIR}/py/reader.c" PROPERTIES
    COMPILE_OPTIONS "-include;${MICROPY_PORT_DIR}/reader_errno.h")

set(MICROPY_CPP_FLAGS
    "-I${MICROPY_DIR}" "-I${MICROPY_PORT_DIR}" "-I${CMAKE_CURRENT_BINARY_DIR}"
    "-march=${SDK_TARGET_MARCH}" "-mabi=${SDK_TARGET_MABI}")
if(CONFIG_MICROPYTHON_ASYNCIO)
    list(APPEND MICROPY_CPP_FLAGS "-DMICROPY_G32S10_ASYNCIO=1")
endif()
foreach(_imvf_feature CAMERA I2D SCALER)
    if(CONFIG_IMVF_ENABLE_${_imvf_feature})
        list(APPEND MICROPY_CPP_FLAGS "-DCONFIG_IMVF_ENABLE_${_imvf_feature}=1")
    endif()
endforeach()

# This port is a subdirectory, so this assignment does not change the SDK root.
set(CMAKE_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}")
include("${MICROPY_DIR}/py/mkrules.cmake")
add_dependencies(${MICROPY_TARGET} BUILD_VERSION_HEADER)
