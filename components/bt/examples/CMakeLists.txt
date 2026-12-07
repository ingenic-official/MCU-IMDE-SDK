set(_bt_example_sources "${CMAKE_CURRENT_LIST_DIR}/main.c")

if(CONFIG_BT_SERVICE_EXAMPLE_SOURCE)
    set(_bt_example_entry im_bt_a2dp_source_example_start)
    list(APPEND _bt_example_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_bt_a2dp_source_example.c")
elseif(CONFIG_BT_SERVICE_EXAMPLE_SINK)
    set(_bt_example_entry im_bt_a2dp_sink_example_start)
    list(APPEND _bt_example_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_bt_a2dp_sink_example.c")
else()
    message(FATAL_ERROR
        "Select BT_SERVICE_EXAMPLE_SINK or BT_SERVICE_EXAMPLE_SOURCE")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_bt_example_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IM_BT_EXAMPLE_ENTRY=${_bt_example_entry}")
