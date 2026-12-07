if(NOT DEFINED SDK_APP_DIR OR "${SDK_APP_DIR}" STREQUAL "")
    message(FATAL_ERROR
        "Face algorithm sample requires CONFIG_COMPONENT_ALGORITHM_FACE_SAMPLE=y")
endif()

if(NOT CONFIG_COMPONENT_ALGORITHM_FACE)
    message(FATAL_ERROR
        "Face algorithm sample requires CONFIG_COMPONENT_ALGORITHM_FACE=y")
endif()

if(NOT CONFIG_DFS_ELMFAT)
    message(FATAL_ERROR
        "Face algorithm sample requires ELMFAT for the SD-card filesystem")
endif()

if(NOT CONFIG_MIDDLEWARE_MSC)
    message(FATAL_ERROR
        "Face algorithm sample requires CONFIG_MIDDLEWARE_MSC=y for SD-card inputs")
endif()

if(NOT CONFIG_DFS_ROOT_DEVICE_RAMDISK OR NOT CONFIG_RAMDISK_DEVICE_ALLOC)
    message(FATAL_ERROR
        "Face algorithm sample requires an allocated RAM disk")
endif()

set(_face_algo_dir "${SDK_ROOT}/components/algorithm/g32s10/TNPU")
set(_face_sample_root "/mscblk1p0")

option(FACE_SAMPLE_RGB_LIVENESS
       "Build the RGB-liveness sample without IR input" OFF)
option(MODEL_BUFF
       "Embed models into firmware; OFF loads model files from the SD card" OFF)

set(_face_input_dir "${_face_sample_root}/input")
set(_face_rgb_input_dir "${_face_input_dir}/rgb")
set(_face_ir_input_dir "${_face_input_dir}/ir")
set(_face_face_lib_path "${_face_input_dir}/FaceLib.txt")

if(FACE_SAMPLE_RGB_LIVENESS)
    set(_face_sample_source "${CMAKE_CURRENT_LIST_DIR}/face_example_rgb.c")
    set(_face_six_mgk "${_face_algo_dir}/face/model/face_six_models_rgb.mgk")
    set(_face_require_ir_input 0)
else()
    set(_face_sample_source "${CMAKE_CURRENT_LIST_DIR}/face_example_ir.c")
    set(_face_six_mgk "${_face_algo_dir}/face/model/face_six_models_ir.mgk")
    set(_face_require_ir_input 1)
endif()

if(NOT EXISTS "${_face_six_mgk}")
    message(FATAL_ERROR "Face sample asset is missing: ${_face_six_mgk}")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${_face_sample_source}")

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "FACE_SAMPLE_SIX_MGK=\"${_face_six_mgk}\""
    "FACE_SAMPLE_ROOT=\"${_face_sample_root}\""
    "FACE_SAMPLE_MODEL_DIR=\"${_face_sample_root}/model\""
    "FACE_SAMPLE_INPUT_DIR=\"${_face_input_dir}\""
    "FACE_SAMPLE_RGB_INPUT_DIR=\"${_face_rgb_input_dir}\""
    "FACE_SAMPLE_IR_INPUT_DIR=\"${_face_ir_input_dir}\""
    "FACE_SAMPLE_FACE_LIB_PATH=\"${_face_face_lib_path}\""
    FACE_SAMPLE_SD_CONTROLLER=1U
    FACE_SAMPLE_SD_TIMEOUT_MS=10000U
    FACE_SAMPLE_REQUIRE_IR_INPUT=${_face_require_ir_input}
    FACE_SAMPLE_THREAD_STACK=131072U)

if(MODEL_BUFF)
    target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE MODEL_BUFF)
endif()
