if(NOT DEFINED OBJDUMP OR OBJDUMP STREQUAL "")
    message(FATAL_ERROR "OBJDUMP is required")
endif()

if(NOT DEFINED INPUT OR INPUT STREQUAL "")
    message(FATAL_ERROR "INPUT is required")
endif()

if(NOT DEFINED OUTPUT OR OUTPUT STREQUAL "")
    message(FATAL_ERROR "OUTPUT is required")
endif()

if(NOT DEFINED OBJDUMP_FLAGS)
    set(OBJDUMP_FLAGS -d -S)
endif()

execute_process(
    COMMAND "${OBJDUMP}" ${OBJDUMP_FLAGS} "${INPUT}"
    RESULT_VARIABLE objdump_result
    OUTPUT_FILE "${OUTPUT}"
    ERROR_VARIABLE objdump_error)

if(NOT objdump_result EQUAL 0)
    file(REMOVE "${OUTPUT}")
    message(FATAL_ERROR "objdump failed: ${objdump_error}")
endif()
