if(NOT CONFIG_JPEG_INFO_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "JPEG info example application requires "
        "CONFIG_JPEG_INFO_BUILD_EXAMPLES=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/jpeg_info_example_board.c"
    "${CMAKE_CURRENT_LIST_DIR}/jpeg_info_proto_example.c"
    "${CMAKE_CURRENT_LIST_DIR}/pic_store_example.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
