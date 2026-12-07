if(NOT CONFIG_COMPONENT_ALGORITHM OR NOT CONFIG_COMPONENT_ALGORITHM_MULTI_OBJ)
    message(FATAL_ERROR
        "multi_obj_det sample requires CONFIG_COMPONENT_ALGORITHM=y and "
        "CONFIG_COMPONENT_ALGORITHM_MULTI_OBJ=y")
endif()

get_filename_component(_multi_obj_sample_dir
    "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
get_filename_component(_multi_obj_component_dir
    "${_multi_obj_sample_dir}/.." ABSOLUTE)

set(_multi_obj_combined_model
    "${_multi_obj_component_dir}/model/s10_multi_person_ges_reid.mgk")
set(_multi_obj_image
    "${_multi_obj_sample_dir}/input_data/nv12/stop_0411.nv12")

foreach(_resource IN ITEMS
        "${_multi_obj_combined_model}"
        "${_multi_obj_image}")
    if(NOT EXISTS "${_resource}")
        message(FATAL_ERROR
            "multi_obj_det sample resource not found: ${_resource}")
    endif()
endforeach()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_multi_obj_sample_dir}/main.c"
    "${_multi_obj_sample_dir}/multi_obj_det_sample.c")
target_link_options(${SDK_FIRMWARE_TARGET} PRIVATE
    "-Wl,--wrap=uranus_network_load_multi"
    "-Wl,--wrap=uranus_network_run"
    "-Wl,--wrap=uranus_network_get_output_by_idx"
    "-Wl,--wrap=get_tensor_bytes_size")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_multi_obj_sample_dir}")

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "MULTI_OBJ_DEMO_COMBINED_MODEL_MGK=\"${_multi_obj_combined_model}\""
    "MULTI_OBJ_DEMO_IMAGE_NV12=\"${_multi_obj_image}\"")
