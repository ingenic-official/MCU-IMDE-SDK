if(NOT CONFIG_TIME_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "Time service examples require CONFIG_TIME_BUILD_EXAMPLES=y")
endif()

set(_time_example_sources
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_time_example.c")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_time_example_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IM_TIME_EXAMPLE_ENTRY=im_time_example_start")
